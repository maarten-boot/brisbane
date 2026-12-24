/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// juno_dco_engine.h — Juno DCO oscillator engine (no SynthEdit dependency).
//
// A C++ port of the Bristol Juno DCO operator:
//   bristol-0.60.11/bristol/junodco.c  ("Juno Digitally Controlled Oscillator")
//   bristol-0.60.11/bristol/blo.c     (band-limited waveform tables)
//   bristol-0.60.11/bristol/bristoljuno.c (how the Juno voice drives the DCO)
//
// NOTE: the Juno does NOT use the generic dco.c operator. The Juno voice
// (bristoljuno.c, bristolJunoInit) loads sound[1] with THREE inputs
// (freq / PWM-mod / out) — dco.c only has TWO (in/out). The three-input
// operator is junodco.c, so that is what is ported here.
//
// What the Juno DCO is, in Bristol terms (junodco.c, junodcoinit):
//   * a 1024-sample wavetable oscillator, phase stepped per sample by an
//     input "frequency" buffer (step = 1024 * freqHz / sampleRate —
//     midinote.c:585: dFreq = 1024.0 * dfreq / samplerate)
//   * the wave is a MIX of a ramp (saw) and a triangle, built by
//     buildJunoWave(): wave[i] = ramp[i]*rampMix + tri[i]*triMix
//   * plus a sub-oscillator square one octave down (subw toggles +-8 at
//     every wavetable wrap, decaying *0.98 per sample)
//   * plus a PWM square: while the phase is past (width - mod) the output
//     gets a +-8 square (cpwm), i.e. the pulse wave is the difference of
//     two phased ramps, done here as a comparator like the original
//   * band-limited (BLO) tables are regenerated per block when the note
//     is high enough: bristolBLOcheck(step) = (step * 31) > 0.8*1024
//
// Bristol's own param() cases (junodco.c) map to the setters below:
//   param 0 "Pulse"     pulse width: value * 1024/2, minimum 25
//   param 1 "Transpose" 0..5 -> 0.25, 0.5, 1.0, 2.0, 4.0, 8.0 (octaves -2..+3)
//   param 2 "Tune"      fine tune, +-7 semitones around 1.0
//   param 3 "gain"      output gain (operate() uses param3 * 2)
//   param 4 "Ramp"      ramp mix: value * 2 (Juno panel Ramp button: 0 or 2)
//   param 5 "Triangle"  tri mix: value * 2 — NEVER driven by the Juno panel
//                       in Bristol (no dispatch entry in brightonJuno.c),
//                       so it stays 0 here; the mixed wave is ramp-only.
//   param 6 "Square"    sub mix: value * 4 (Juno panel Square button +
//                       SubOsc slider, via junoSublevel in brightonJuno.c)
//   param 7 "PWM"       PWM square on/off (Juno panel Pulse button)
//
// Deliberate deviations from Bristol (all documented where they occur):
//   * Levels: Bristol works at +-12 V internal levels (BRISTOL_VPO = 12).
//     The output here is divided by 24 so a full saw reads about +-1.0.
//   * Phase wrap uses a loop instead of Bristol's single subtract, so an
//     extreme pitch input cannot read past the end of the wavetable.
//   * The output buffer is written (=), not accumulated (+=) as in Bristol,
//     because a SynthEdit output buffer starts empty.
//   * No interpolation: junodco.c reads wt[(int)wtp] directly (unlike the
//     generic dco.c, which interpolates). Ported as written.
//   * The BLO triangle quirk is ported as written (see generateBloTri):
//     its roll-off test multiplies by 1024, so it effectively never
//     rolls off. That is Bristol's code, not a typo in this port.
//
// License: Bristol is GPL v3 (Nick Copeland, 1996-2012). This port is a
// derivative of GPL code and stays GPL v3 — see COPYING note in README.

#pragma once

#include <cmath>
#include <cstddef>
#include <cstring>

namespace junodco {

// Clamp helper (field fix 2026-12-11): SynthEdit panel knobs default to
// 0..10, so every 0..1 pin is clamped here, in the setter, before use.
inline float clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

// --- Constants, all from the Bristol source (file:line in comments) ---
inline constexpr int kWaveSize = 1024;   // JUNODCO_WAVE_SZE (junodco.h:25)
inline constexpr int kWaveMask = 1023;   // JUNODCO_WAVE_SZE - 1
inline constexpr float kVpo = 12.0f;     // BRISTOL_VPO (bristol.h:273)
inline constexpr float kSqr = 8.0f;      // BRISTOL_SQR (junodco.c:33)
inline constexpr int kBloSize = 1024;    // BRISTOL_BLO_SIZE (bristolblo.h:29)
inline constexpr int kBloHarmonics = 31; // harmonics default (bristol.c:173)
// blo.fraction = fraction * 1024, fraction default 0.8 (bristol.c:176,
// blo.c:62)
inline constexpr float kBloFraction = 0.8f * 1024.0f;
// BLO wave ids (bristolblo.h:34-40)
enum BloWave
{
    kBloRamp = 1,
    kBloSaw = 2,
    kBloTri = 3,
    kBloSquare = 4,
    kBloPulse = 7
};

// Output normalisation: Bristol internal levels are +-12 (VPO), the mixed
// wave peaks near +-24 at full ramp mix, so divide by 24 for +-1.0 audio.
inline constexpr float kOutScale = 1.0f / 24.0f;

class JunoDco
{
public:
    JunoDco();
    void setSampleRate(double sampleRate) { sampleRate_ = sampleRate; }

    // --- Parameters (junodco.c param(), cases 0-7) ---
    // Pulse width 0..1 -> width = max(value * 512, 25). Default 1.0
    // (= 512, Bristol's reset value — the Juno panel has no width knob).
    void setPulseWidth(float value);
    // Transpose steps 0..5 -> 0.25, 0.5, 1, 2, 4, 8. Default 2 (= 1.0x).
    void setTranspose(int steps);
    // Fine tune 0..1 (0.5 = in tune), +-7 semitones. Default 0.5.
    // NOTE: this is junodco param 2, which the Juno panel does NOT
    // drive -- panel Tuning is bristoljuno.c gtune (+-1 semitone),
    // applied via setTuneFactor below (fix round 4).
    void setTune(float value);
    // Direct tune factor (transp multiplier). Panel Tuning:
    // gtune = 1 + (note_diff - 1) * (value * 2 - 1), bristoljuno.c
    // controller 126 case 1 -- +-1 semitone at the extremes.
    void setTuneFactor(float factor) { tune_ = factor; }
    // Gain 0..1 (internal gain = value * 2, junodco operate()). Default 0.5.
    void setGain(float value) { gain_ = clamp01(value) * 2.0f; }
    // Saw (ramp) on/off — Juno panel Ramp button. Default on.
    void setSaw(bool on);
    // Sub-osc level 0..1 (subgain = value * 4). 0 = off, same as the Juno
    // panel Square button off. Default 0.
    void setSubLevel(float value) { subGain_ = clamp01(value) * 4.0f; }
    // PWM square on/off — Juno panel Pulse button. Default off.
    void setPulse(bool on) { pwmOn_ = on; }

    // KEYON: reset the wavetable phase to 0 (junodco operate()).
    void noteOn() { phase_ = 0.0f; }
    void reset()
    {
        phase_ = 0.0f;
        subw_ = 0.0f;
        cpwm_ = 0.0f;
    }

    // Render one block.
    //   pitch[]    : normalized 1 V/oct per sample (0.5 = A440, same
    //                convention as the workspace voice_trigger.h:
    //                note = (pitch - 0.5) * 120 + 69, fractional = bend)
    //   trigger[]  : per-sample trigger pulse; a rising edge past 0.5
    //                resets the phase (KEYON). May be nullptr (no reset).
    //   pwmMod[]   : per-sample PWM mod in wavetable samples. May be
    //                nullptr, in which case the mod is the manual amount.
    //   pwmAmount  : 0..1. MAN mode (no pwmMod): mod = amount * 500.
    //                With pwmMod: mod = pwmMod * amount * 3 (LFO mode).
    //                Both match bristoljuno.c operateOneJuno() PWM cases.
    //   out[]      : mono output, frames samples.
    void render(const float* pitch, const float* trigger, const float* pwmMod, float pwmAmount, float* out, int frames);

    // Helpers exposed for the test harness (same formulas as the engine).
    static double pitchToFreq(double pitch) // normalized pitch -> Hz
    {
        const double note = (pitch - 0.5) * 120.0 + 69.0;
        return 440.0 * std::pow(2.0, (note - 69.0) / 12.0);
    }

private:
    // --- Static wavetables (junodco.c fillWave, BLO-enabled versions) ---
    // Built once: blosine/blocosine (gain 12), then bloramp/blotriangle
    // via generateBLOwaveforms() (blo.c:57-186) with the Bristol defaults.
    void buildTables();
    void buildMixedWave(); // buildJunoWave() into mixedStatic_
    // Runtime BLO regeneration (blo.c generateBLOwaveformF).
    void generateBlo(float step, float* dst, int wave);
    // bristolBLOcheck (blo.c:191): (step * harmonics) > fraction.
    static bool bloCheck(float step) { return (step * kBloHarmonics) > kBloFraction; }

    double sampleRate_ = 44100.0;

    // Parameters (junodco param() state).
    float width_ = 256.0f;   // param 0, in wavetable samples (min 25)
    float transpose_ = 1.0f; // param 1 factor
    float tune_ = 1.0f;      // param 2 factor
    float gain_ = 1.0f;      // param 3 * 2 (operate(): gain = param3 * 2)
    float rampMix_ = 2.0f;   // param 4 (Saw on: 2.0, off: 0.0)
    float triMix_ = 0.0f;    // param 5 — never driven by the Juno panel
    float subGain_ = 0.0f;   // param 6 (sub level * 4)
    bool pwmOn_ = false;     // param 7

    // Per-voice state (bristolJUNODCOlocal, junodco.h).
    float phase_ = 0.0f; // wtp
    float subw_ = 0.0f;  // sub-osc square value, decays *0.98/sample
    float cpwm_ = 0.0f;  // PWM square value, +-8

    // Tables.
    float bloSine_[kBloSize] = {};
    float bloCosine_[kBloSize] = {};
    float bloRamp_[kBloSize] = {};      // bloramp (startup BLO table)
    float bloTriangle_[kBloSize] = {};  // blotriangle (startup BLO table)
    float waveRamp_[kWaveSize] = {};    // specs->wave[3]
    float waveTri_[kWaveSize] = {};     // specs->wave[4]
    float mixedStatic_[kWaveSize] = {}; // param[0].mem: static mixed wave
    float mixedBlo_[kWaveSize] = {};    // param[1].mem: BLO mixed wave
    float bloRampBuf_[kWaveSize] = {};  // param[2].mem
    float bloTriBuf_[kWaveSize] = {};   // param[3].mem
    bool tablesBuilt_ = false;
};

} // namespace junodco
