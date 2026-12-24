/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// filter_engine.h — Bristol DCF (filter.c) engine, no SynthEdit dependency.
//
// A C++ port of the Bristol main filter operator:
//   bristol-0.60.11/bristol/filter.c   (filterinit / operate / param / reset)
//   bristol-0.60.11/bristol/filter.h   (VCF_FREQ_MAX, bristolFILTERlocal)
//   bristol-0.60.11/bristol/midihandlers.c (gainTable build, lines 703-716)
//
// filter.c implements FIVE filter algorithms behind one operator, selected
// by param 4 ("filter type"):
//   0 Chamberlain  — Hal Chamberlin state-variable filter, 2 cascaded
//                    stages, LP/BP/HP select (param 6)
//   1 Rooney       — SLab resonant lowpass + Rooney crossover lowpass
//   2 Moog         — 4-pole ladder-style filter (Stillwell-style poles)
//   3 Simplified Rooney — one-pole lowpass (Leslie crossover style)
//   4 Huovilainen  — Antti Huovilainen's non-linear Moog emulation,
//                    2x oversampled below 88 kHz, direct above
//                    (THIS is what Bristol actually runs by default: see
//                    "Deliberate deviations" below)
//
// Voice inputs from Bristol that this engine needs, and how they arrive:
//   * voice->dFreq  — wavetable step = 1024 * freqHz / sampleRate
//                     (midinote.c:585). Computed here from the Pitch pin.
//   * voice->cfreq  — note frequency in Hz (midinote.c). Same source.
//   * voice->key.key — MIDI note number. Same source (fractional = bend).
//   * voice->flags & BRISTOL_KEYON — note-on reset. Trigger pin here.
//   * mb (mod buffer) — envelope/LFO control signal, Mod pin here.
//   * blo.flags & BRISTOL_LWF / bfiltertype(mixflags) — lightweight-filter
//     selection. Exposed as the Tanh Mode pin (0..3, see below).
//
// Bristol param() mapping (filter.c param(), lines 212-312) — reproduced
// here, driven by the CURRENT type pin value:
//   cutoff (param 0): type 3 -> gainTable(value); type 4 -> value;
//                     type 1 -> max(value, 0.000122); else -> value / 3
//   resonance (param 1): type 1 -> gainTable(1 - value); else -> value
//   mod (param 2), gain (param 5): raw value
//   key track (param 3): raw float value (0..1)
//   LP/BP/HP (param 6): int 0/1/2 (see deviation note — Bristol stores
//                     value * CONTROLLER_RANGE and only 1 and 2 select
//                     BP/HP, so the module takes the int directly)
//
// gainTable (midihandlers.c:703-716): gainTable[i].gain for i in 0..16383,
//   gain_diff = 16384^(1/16384); gainTable[i] =
//   (16384^(i/16384) - 16384^(1/16384)) / 16384, with [0] = [1] and
//   [16383] = [16382]. Computed directly here, no 16384-entry table.
//
// Deliberate deviations from Bristol (all documented where they occur):
//   * Type dispatch: Bristol's operate() FORCES param[4] to 4 (Huovilainen)
//     whenever it is not 3, unless the lightweight-filter flag is set
//     (then 0, Chamberlain) — filter.c:373-381. So in stock Bristol only
//     types 3 and 4 (and 0 under -lwf) are ever reachable. This module
//     dispatches on the Type pin DIRECTLY (0..4) so all five algorithms
//     as written in the source are usable; default 4 = what Bristol
//     actually runs. The panel-style param() remap of cutoff/resonance
//     on type change is NOT applied here — pins are taken as set.
//   * btanhf/btanhfeed mode: Bristol takes it from baudio->mixflags
//     (bfiltertype: bits 48-49). Default mixflags = 0 -> mode 0:
//     TANHF(x) = x (identity), TANHFEED = (x+1e-10)/sqrt(1+x^2).
//     The module exposes it as the Tanh Mode pin (0..3) instead.
//   * Output buffer is written (=), not accumulated (+=) as in Bristol,
//     because a SynthEdit output buffer starts empty.
//   * The Moog algorithm does "*ib /= 12" IN PLACE in Bristol, which
//     corrupts the shared input buffer for downstream operators. Here
//     the /12 is applied to a local copy.
//   * The denormal-noise LFSR (dngx1/dngx2) is file-global in Bristol
//     (shared across voices); here it is per-instance, so polyphonic
//     instances cannot disturb each other.
//   * Key-tracking coefficients (cutoff/Res/BLim/coff) are computed once
//     per block from the first Pitch sample, as in Bristol where they
//     are per-note voice constants; the Mod signal stays per-sample.
//   * oSource (filter.h) is written back but never read in Bristol;
//     it is dropped.
//   * The butter_filter() helper (Leslie crossover, filter.c:315-333)
//     is NOT part of operate() and is not ported.
//
// License: Bristol is GPL v3 (Nick Copeland, 1996-2012). This port is a
// derivative of GPL code and stays GPL v3 — see COPYING note in README.

#pragma once

#include <cmath>
#include <cstddef>

namespace bristolfilter {

// Clamp helper (field fix 2026-12-11): SynthEdit panel knobs default to
// 0..10, so every 0..1 pin is clamped here, in the setter, before use.
inline float clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}
// RESONANCE CLAMP (field fix 2026-12-11, measured): the Huovilainen
// filter (default type 4) self-oscillates unbounded at Resonance 1.0:
// 440 Hz saw in, cutoff 0.5, 44.1 kHz -> res 0.5 rms 0.095 (clean),
// res 0.98 rms 0.086, res 1.0 rms 321 / peak 523, still ringing at
// rms 370 AFTER the input stops (no KEYON reset in Huovilainen).
// A 0..10 knob driving the pin gave res 5.0 -> rms 3844. The clamp
// below (0.95 max, measured clean) is what stops the runaway.

// --- Constants from the Bristol source (file:line in comments) ---
inline constexpr float kVcfFreqMax = 0.825f;          // VCF_FREQ_MAX (filter.h:25)
inline constexpr float kV2 = 40000.0f;                // V2 (filter.c:335-ish)
inline constexpr float kOv2 = 0.000025f;              // OV2 = 1/V2 (filter.c)
inline constexpr float kFResample = 88000.0f;         // F_RESAMPLE (filter.c)
inline constexpr float kDenormScale = 0.00000000001f; // scale (filter.c:335)

// gainTable gain for index i in [0, 16383] (midihandlers.c:703-716).
// gainTable[0] = gainTable[1]; gainTable[16383] = gainTable[16382].
inline float gainTableGain(int i)
{
    if (i < 0)
    {
        i = 0;
    }
    if (i > 16383)
    {
        i = 16383;
    }
    if (i == 0)
    {
        i = 1;
    }
    if (i == 16383)
    {
        i = 16382;
    }
    const double g1 = std::pow(16384.0, 1.0 / 16384.0);
    const double gi = std::pow(16384.0, static_cast<double>(i) / 16384.0);
    return static_cast<float>((gi - g1) / 16384.0);
}

// Normalized pitch (0.5 = A440, note = (pitch - 0.5) * 120 + 69) -> Hz.
inline double pitchToFreq(double pitch)
{
    const double note = (pitch - 0.5) * 120.0 + 69.0;
    return 440.0 * std::pow(2.0, (note - 69.0) / 12.0);
}

class Filter
{
public:
    Filter();
    void setSampleRate(double sampleRate) { sampleRate_ = sampleRate; }

    // --- Parameters (filter.c param() cases 0-6) ---
    void setCutoff(float value) { cutoffRaw_ = clamp01(value); }
    void setResonance(float value) { resonanceRaw_ = value < 0.0f ? 0.0f : (value > 0.95f ? 0.95f : value); }
    void setModAmount(float value) { mod_ = clamp01(value); }
    void setKeyTrack(float value) { keyTrack_ = clamp01(value); }
    // 0 Chamberlain, 1 Rooney, 2 Moog, 3 Simplified Rooney, 4 Huovilainen.
    // Default 4 = what Bristol actually runs (see header notes).
    void setType(int type) { type_ = type < 0 ? 0 : (type > 4 ? 4 : type); }
    void setGain(float value) { gain_ = clamp01(value); }
    // filter2.c pole remix (param 7): out += V2*(amf +
    // (-ay3-az4+ay2+az3-ay1-az2)*mix)*0.5, mix = value*0.5.
    // OB-X init sends (4,7,4096) = 0.25. Default 0 = filter.c.
    void setRemix(float value) { remix_ = clamp01(value) * 0.5f; }
    // Chamberlain output select: 0 LP, 1 BP, 2 HP.
    void setMode(int mode) { mode_ = mode < 0 ? 0 : (mode > 2 ? 2 : mode); }
    // btanhf/btanhfeed mode (bfiltertype): 0 identity/sqrt, 1 lightweight,
    // 2 sqrt, 3 real tanhf. Default 0 = Bristol default (mixflags 0).
    void setTanhMode(int mode) { tanhMode_ = mode < 0 ? 0 : (mode > 3 ? 3 : mode); }

    // KEYON: reset all filter state (filter.c operate() KEYON branches).
    void noteOn();
    void reset();

    // Render one block. in/mod/pitch/trigger are per-sample buffers
    // (trigger may be nullptr = no reset). out is mono, frames samples.
    // Pitch is the normalized 1 V/oct CV (0.5 = A440); key tracking is
    // taken from pitch[0] (Bristol: per-note voice constants).
    void render(const float* in, const float* mod, const float* pitch, const float* trigger, float* out, int frames);

    // Effective (param-mapped) cutoff/resonance for the current type —
    // exposed for the test harness.
    float effectiveCutoff() const;
    float effectiveResonance() const;

private:
    // btanhf / btanhfeed (filter.c:95-126), mode = tanhMode_.
    float btanhf(float v) const;
    float btanhfeed(float v) const;

    double sampleRate_ = 44100.0;

    // Raw pin values.
    float cutoffRaw_ = 0.5f;
    float resonanceRaw_ = 0.5f;
    float mod_ = 1.0f;
    float keyTrack_ = 0.0f;
    int type_ = 4;
    float gain_ = 1.0f;
    float remix_ = 0.0f;
    int mode_ = 0;
    int tanhMode_ = 0;

    // State (bristolFILTERlocal, filter.h).
    float bout_ = 0.0f;     // Bout
    float output_ = 0.0f;   // Rooney output
    float velocity_ = 0.0f; // Rooney velocity
    float delay1_ = 0.0f, delay2_ = 0.0f, delay3_ = 0.0f, delay4_ = 0.0f;
    float out1_ = 0.0f, out2_ = 0.0f, out3_ = 0.0f, out4_ = 0.0f; // Moog
    float az1_ = 0.0f, az2_ = 0.0f, az3_ = 0.0f, az4_ = 0.0f, az5_ = 0.0f;
    float ay1_ = 0.0f, ay2_ = 0.0f, ay3_ = 0.0f, ay4_ = 0.0f;
    float amf_ = 0.0f;

    // Denormal-noise LFSR (per-instance here; file-global in Bristol).
    int dngx1_ = 0x67452301;
    int dngx2_ = 0xefcdab89;

    float lastTrigger_ = 0.0f;
};

} // namespace bristolfilter
