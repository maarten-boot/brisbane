/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// explorer_dco_engine.h — Explorer DCO oscillator engine (no SynthEdit
// dependency).
//
// A C++ port of the Bristol Explorer DCO operator:
//   bristol-0.60.11/bristol/expdco.c (expdcoinit / operate / param /
//       fillWave / genSyncPoints)
//   bristol-0.60.11/bristol/blo.c    (band-limited waveform tables)
//   bristol-0.60.11/bristol/midinote.c (phase step 1024*freq/samplerate)
//
// Palette index 15 (expdcoinit). Used by the Explorer voice in Bristol
// (a Minimoog-style synth with a waveform-morph oscillator).
//
// What it is, in Bristol terms (expdco.c):
//   * a 1024-sample wavetable oscillator, phase stepped per sample by an
//     input "frequency" buffer (step = 1024 * freqHz / sampleRate —
//     midinote.c:585), with LINEAR interpolation
//   * a WAVEFORM MORPH: one Waveform control (0..1) crossfades, with a
//     per-sample mod signal added (wform = wave + mod):
//       0.00..0.33  triangle -> ramp crossfade
//       0.33..0.66  ramp -> square crossfade (the square is the phased
//                   difference of two ramps, via ssg)
//       0.66..1.00  variable pulse width (comparator on the phase,
//                   threshold 512 - (wform-0.66)*1380)
//   * hard sync: a sync input buffer is scanned for negative-to-
//     positive zero crossings (genSyncPoints); on a sync point the
//     phase is reset and the square sign (ssg) flips
//   * transpose (param 1, 0..5 -> 0.25..8.0), fine tune (param 2,
//     +-7 semitones), gain (param 3)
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
//   * Sync-out restored for the Voyager port: expdco.c io[4] writes
//     wave[7] (a +-8 square at the osc phase); bristolexplorer.c
//     feeds osc1's sync-out into osc2's sync input (Sync-1/2), so
//     render() takes an optional syncOut buffer written exactly as
//     expdco.c writes sob[].
//   * Sync flag: expdco.c param 4 sets a sync flag that operate()
//     NEVER reads — sync is active whenever a sync input buffer is
//     connected. This module does the same: no Sync On pin, sync
//     happens when Sync In is cabled.
//   * Wave Mod unconnected = 0: Bristol returns silence from the
//     whole operator if no mod buffer is connected (operate() bails
//     out). Here an unconnected Wave Mod pin means no modulation
//     (wform = wave), so the oscillator still sounds.
//   * Trigger: Bristol's expdco.c has NO KEYON handling — the phase
//     runs free. This module still has a Trigger pin (SynthEdit voice
//     convention, same as the Juno DCO module): a rising edge resets
//     the phase to 0. Leave it unconnected for free-running Bristol
//     behaviour.
//   * The BLO-regenerated ramp is a true ramp in both paths: Bristol
//     regenerates it with BLO_RAMP (which, because the runtime BLO
//     names are swapped, is a saw) at high notes but uses the static
//     bloramp (a ramp) at low notes. This module uses the ramp
//     polarity in both cases, so the morph does not flip polarity
//     with pitch.
//
// License: Bristol is GPL v3 (Nick Copeland, 1996-2012). This port is a
// derivative of GPL code and stays GPL v3 — see COPYING note in README.

#pragma once

#include <cmath>
#include <cstddef>
#include <cstring>

#include "blo_tables.h"

namespace expdco {

inline constexpr int kWaveSize = 1024; // EXPDCO_WAVE_SZE
inline constexpr int kWaveMask = 1023; // EXPDCO_WAVE_SZE - 1
inline constexpr float kSqr = 8.0f;    // BRISTOL_SQR (expdco.h:30)
// Output normalisation: Bristol internal levels are +-12 (VPO), the BLO
// ramp peaks near +-20, so divide by 24 for roughly +-1.0 audio.
inline constexpr float kOutScale = 1.0f / 24.0f;

inline float clamp01f(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

class ExplorerDco
{
public:
    ExplorerDco();
    void setSampleRate(double sampleRate) { sampleRate_ = sampleRate; }

    // --- Parameters (expdco.c param(), cases 0-3) ---
    // Waveform 0..1 (param 0). Default 0 (triangle).
    void setWaveform(float value);
    // Transpose steps 0..5 -> 0.25, 0.5, 1, 2, 4, 8. Default 2 (= 1.0x).
    void setTranspose(int steps);
    // Fine tune 0..1 (0.5 = in tune), +-7 semitones. Default 0.5.
    void setTune(float value);
    // Gain 0..1. Default 1.0 (Bristol reset).
    void setGain(float value) { gain_ = clamp01f(value); } // CLAMPED [0,1].

    // Trigger: reset the wavetable phase to 0 (SynthEdit convention;
    // Bristol's expdco.c has no KEYON handling — see header note).
    void noteOn() { phase_ = 0.0f; }
    void reset()
    {
        phase_ = 0.0f;
        ssg_ = 1.0f;
        cpwm_ = 0;
        lsv_ = 0.0f;
    }

    // Render one block.
    //   pitch[]   : normalized 1 V/oct per sample (0.5 = A440:
    //               note = (pitch - 0.5) * 120 + 69, fractional = bend)
    //   trigger[] : per-sample trigger pulse; a rising edge past 0.5
    //               resets the phase. May be nullptr (free-running).
    //   waveMod[] : per-sample waveform-mod signal, added to Waveform
    //               (wform = wave + mod). May be nullptr (= 0).
    //   syncIn[]  : per-sample sync source signal. May be nullptr, in
    //               which case no sync happens.
    //   out[]     : mono output, frames samples.
    void render(const float* pitch, const float* trigger, const float* waveMod, const float* syncIn, float* out,
                int frames, float* syncOut = nullptr);

    // Helpers exposed for the test harness (same formulas as the engine).
    static double pitchToFreq(double pitch) // normalized pitch -> Hz
    {
        const double note = (pitch - 0.5) * 120.0 + 69.0;
        return 440.0 * std::pow(2.0, (note - 69.0) / 12.0);
    }

private:
    // (Re)build the square / ramp / tri tables at the given step
    // (the BLO branch at the top of operate()).
    void buildWaves(float step);

    double sampleRate_ = 44100.0;

    // Parameters (expdco.c param() state).
    float waveform_ = 0.0f;  // param 0
    float transpose_ = 1.0f; // param 1 factor
    float tune_ = 1.0f;      // param 2 factor
    float gain_ = 1.0f;      // param 3

    // Per-voice state (bristolEXPDCOlocal, expdco.h).
    float phase_ = 0.0f; // wtp
    int cpwm_ = 0;       // pulse comparator state, +-8
    float ssg_ = 1.0f;   // square sign, +1/-1 (local->ssg >= 0 ? gain : -gain)
    float lsv_ = 0.0f;   // last sync value, for genSyncPoints

    // Tables.
    bristolblo::BloTables blo_;
    float square_[kWaveSize] = {}; // param[1].mem
    float ramp_[kWaveSize] = {};   // param[3].mem
    float tri_[kWaveSize] = {};    // param[4].mem
};

} // namespace expdco
