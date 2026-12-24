/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// dco_engine.h — generic Bristol DCO oscillator engine (no SynthEdit
// dependency).
//
// A C++ port of the Bristol generic DCO operator:
//   bristol-0.60.11/bristol/dco.c   (dcoinit / operate / param / fillWave)
//   bristol-0.60.11/bristol/blo.c   (band-limited waveform tables)
//   bristol-0.60.11/bristol/midinote.c (phase step 1024*freq/samplerate)
//
// This is the GENERIC dco, palette 0. It is NOT junodco.c — the Juno
// uses its own three-input DCO (already ported as the Juno DCO module).
// The generic DCO has two IOs (freq-step in, audio out) and a
// waveform-select parameter.
//
// What it is, in Bristol terms (dco.c, dcoinit):
//   * a 1024-sample wavetable oscillator, phase stepped per sample by an
//     input "frequency" buffer (step = 1024 * freqHz / sampleRate —
//     midinote.c:585), with LINEAR interpolation between table samples
//     (unlike junodco.c, which reads wt[(int)wtp] directly)
//   * waveform select (dco.c param 0, 0..6):
//       0 sine, 1 square, 2 pulse, 3 ramp (saw), 4 triangle,
//       5 saw + 2nd harmonic, 6 tangent
//   * transpose (param 1, 0..5 -> 0.25..8.0, octaves -2..+3),
//     fine tune (param 2, +-7 semitones), gain (param 3)
//   * band-limited (BLO) tables regenerated per block when the note is
//     high enough: bristolBLOcheck(step) = (step * 31) > 0.8*1024
//
// Deliberate deviations from Bristol (all documented where they occur):
//   * Levels: Bristol works at +-12 V internal levels (BRISTOL_VPO = 12).
//     The output here is divided by 24 so a full saw reads about +-1.0.
//   * Phase wrap uses loops instead of Bristol's single subtract, so an
//     extreme pitch step cannot read past the end of the wavetable.
//   * The output buffer is written (=), not accumulated (+=) as in Bristol,
//     because a SynthEdit output buffer starts empty.
//   * Trigger: Bristol's dco.c has NO KEYON handling — the phase runs
//     free. This module still has a Trigger pin (SynthEdit voice
//     convention, same as the Juno DCO module): a rising edge resets
//     the phase to 0. Leave it unconnected for free-running Bristol
//     behaviour.
//   * Non-BLO analytic wave tables (fillWave fallbacks for square,
//     pulse, ramp, triangle, saw+2nd) are NOT ported: Bristol never uses
//     them with default settings (BLO is on, harmonics = 31) and this
//     module always runs BLO. The tangent wave (case 6) has no BLO
//     version in Bristol either — its analytic table IS ported for
//     low notes; at high notes Bristol's operate() BLO switch
//     regenerates it as BLO_RAMP (a saw — the runtime BLO_SAW /
//     BLO_RAMP names are swapped relative to the static tables).
//     Ported as written.
//   * The "load a filename" waveform (dco.c operate case 7 / fillWave
//     case 7) is dropped: it loads nothing, it is an empty stub.
//
// License: Bristol is GPL v3 (Nick Copeland, 1996-2012). This port is a
// derivative of GPL code and stays GPL v3 — see COPYING note in README.

#pragma once

#include <cmath>
#include <cstddef>
#include <cstring>

#include "blo_tables.h"

namespace dco {

// Clamp helper (field fix 2026-12-11): SynthEdit panel knobs default to
// 0..10, so every 0..1 pin is clamped here, in the setter, before use.
inline float clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

inline constexpr int kWaveSize = 1024; // DCO_WAVE_SZE (dco.h:22)
inline constexpr int kWaveMask = 1023; // DCO_WAVE_SZE - 1
inline constexpr float kVpo = 12.0f;   // BRISTOL_VPO (bristol.h:273)
// Output normalisation: Bristol internal levels are +-12 (VPO), the BLO
// saw peaks near +-20, so divide by 24 for roughly +-1.0 audio.
inline constexpr float kOutScale = 1.0f / 24.0f;

// Waveform select (dco.c param 0 / fillWave types).
enum Waveform
{
    kSine = 0,
    kSquare = 1,
    kPulse = 2,
    kRamp = 3, // ramp = saw in Bristol's naming here
    kTriangle = 4,
    kSaw2nd = 5, // saw layered with its 2nd harmonic
    kTan = 6
};

class Dco
{
public:
    Dco();
    void setSampleRate(double sampleRate) { sampleRate_ = sampleRate; }

    // --- Parameters (dco.c param(), cases 0-3) ---
    // Waveform 0..6 (see Waveform). Default 0 (sine, Bristol reset).
    void setWaveform(int wave);
    // Transpose steps 0..5 -> 0.25, 0.5, 1, 2, 4, 8. Default 2 (= 1.0x).
    void setTranspose(int steps);
    // Fine tune 0..1 (0.5 = in tune), +-7 semitones. Default 0.5.
    void setTune(float value);
    // Gain 0..1 (operate(): out = wave * gain). Default 1.0 (Bristol reset).
    void setGain(float value) { gain_ = clamp01(value); }

    // Trigger: reset the wavetable phase to 0 (SynthEdit convention;
    // Bristol's dco.c has no KEYON handling — see header note).
    void noteOn() { phase_ = 0.0f; }
    void reset() { phase_ = 0.0f; }

    // Render one block.
    //   pitch[]   : normalized 1 V/oct per sample (0.5 = A440, same
    //               convention as the workspace voice_trigger.h:
    //               note = (pitch - 0.5) * 120 + 69, fractional = bend)
    //   trigger[] : per-sample trigger pulse; a rising edge past 0.5
    //               resets the phase. May be nullptr (free-running).
    //   out[]     : mono output, frames samples.
    void render(const float* pitch, const float* trigger, float* out, int frames);

    // Helpers exposed for the test harness (same formulas as the engine).
    static double pitchToFreq(double pitch) // normalized pitch -> Hz
    {
        const double note = (pitch - 0.5) * 120.0 + 69.0;
        return 440.0 * std::pow(2.0, (note - 69.0) / 12.0);
    }

private:
    // Static wavetables (dco.c fillWave, BLO-enabled branches).
    void buildTables();
    // Runtime BLO regeneration into bloBuf_ (dco.c operate BLO branch).
    void buildBloWave(float step);

    double sampleRate_ = 44100.0;

    // Parameters (dco.c param() state).
    int waveform_ = 0;       // param 0
    float transpose_ = 1.0f; // param 1 factor
    float tune_ = 1.0f;      // param 2 factor
    float gain_ = 1.0f;      // param 3

    // Per-voice state (bristolDCOlocal, dco.h).
    float phase_ = 0.0f; // wtp

    // Tables.
    bristolblo::BloTables blo_;
    float staticWave_[7][kWaveSize] = {}; // specs->wave[0..6]
    float bloBuf_[kWaveSize] = {};        // param[0].mem
    float bloTmp_[kWaveSize] = {};        // scratch for case 5 (ws[1024])
    bool tablesBuilt_ = false;
};

} // namespace dco
