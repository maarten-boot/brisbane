/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// prophet_dco_engine.h — Prophet DCO oscillator engine (no SynthEdit
// dependency).
//
// A C++ port of the Bristol Prophet DCO operator:
//   bristol-0.60.11/bristol/prophetdco.c (prophetdcoinit / operate /
//       pdcoparam / buildProphetWave / fillWave / genSyncPoints)
//   bristol-0.60.11/bristol/blo.c       (band-limited waveform tables)
//   bristol-0.60.11/bristol/midinote.c  (phase step 1024*freq/samplerate)
//
// Palette index 8 (prophetdcoinit). Used by the Prophet-5, Prophet-1
// and OBX voices in Bristol.
//
// What it is, in Bristol terms (prophetdco.c):
//   * a 1024-sample wavetable oscillator, phase stepped per sample by an
//     input "frequency" buffer (step = 1024 * freqHz / sampleRate —
//     midinote.c:585), with LINEAR interpolation
//   * a MIXED wave: ramp + triangle + sine, each switchable
//     (buildProphetWave: wave[i] = ramp*rampMix + tri*triMix +
//     sine*sineMix), rebuilt on KEYON or when a mix flag changes
//     (PROPHETDCO_REWAVE)
//   * a PWM square: the phased difference of two ramps
//     (ramp(wtp) - ramp(wtp + width + mod)), with the width clamped
//     to 5%..95% duty (PROPHETDCO_PW_MIN 50, PW_MAX 975)
//   * hard sync: a sync input buffer is scanned for negative-to-
//     positive zero crossings (genSyncPoints) and the phase is reset
//     to the interpolated crossing point, with resampling
//   * transpose (param 1, 0..5 -> 0.25..8.0) PLUS semitone steps
//     (param 9), fine semitone (param 10) and pitch-bend range
//     (param 11, +-12 semitones), fine tune (param 2, +-7 semitones),
//     gain (param 3)
//   * band-limited (BLO) tables regenerated on KEYON at the note's step
//
// Deliberate deviations from Bristol (all documented where they occur):
//   * Levels: Bristol works at +-12 V internal levels (BRISTOL_VPO = 12).
//     The output here is divided by 24 so a full saw reads about +-1.0.
//   * Phase wrap uses loops instead of Bristol's single subtract, so an
//     extreme pitch step cannot read past the end of the wavetable.
//   * The output buffer is written (=), not accumulated (+=) as in Bristol,
//     because a SynthEdit output buffer starts empty.
//   * ONE mixed wave, not two: Bristol rebuilds local->wave1 (BLO mix)
//     on the KEYON block and then uses local->wave0 (static mix) on
//     later blocks — the two mixes even differ (the REWAVE ramp
//     component is a saw, the static one a ramp). This module builds a
//     single consistent mixed wave (static BLO tables at low notes,
//     regenerated BLO at high notes, ramp component a ramp in both)
//     and rebuilds it on trigger or when a mix flag changes.
//   * TRI wipe quirk NOT ported: in Bristol's REWAVE block the TRI
//     regeneration assigns dst = sine first, wiping a ramp component
//     generated just before it when both are on. This module adds the
//     components (the static-mix behaviour), so ramp+triangle sounds
//     as the sum of both.
//   * The "LFO operation" transpose case (param 1 case 10 -> 0.015)
//     is dropped: it is a panel hack that repurposes the transpose
//     value as an LFO rate, and this module has no LFO (user's rule).
//   * The `if (ib[obp] > 10000) printf("Oops")` debug guard in the
//     loop is dropped (it only guarded a Bristol driver bug).
//   * Bristol's param() spec names for params 6/7 are misaligned with
//     what param() actually does (spec says 7 = "Square", code says
//     7 = sync flag, 6 = PWM mix). The pins follow the CODE.
//   * Sync is gated by the Sync On pin AND by the Sync In pin being
//     cabled, like Bristol (param 7 flag + sync buffer present).
//
// License: Bristol is GPL v3 (Nick Copeland, 1996-2012). This port is a
// derivative of GPL code and stays GPL v3 — see COPYING note in README.

#pragma once

#include <cmath>
#include <cstddef>
#include <cstring>

#include "blo_tables.h"

namespace prophetdco {

// Clamp helper (field fix 2026-12-11): SynthEdit panel knobs default to
// 0..10, so every 0..1 pin is clamped here, in the setter, before use.
inline float clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

inline constexpr int kWaveSize = 1024;  // PROPHETDCO_WAVE_SZE
inline constexpr int kWaveMask = 1023;  // PROPHETDCO_WAVE_SZE - 1
inline constexpr float kPwMin = 50.0f;  // PROPHETDCO_PW_MIN (5% duty)
inline constexpr float kPwMax = 975.0f; // PROPHETDCO_PW_MAX (95% duty)
inline constexpr float kVpo = 12.0f;    // BRISTOL_VPO (bristol.h:273)
// Output normalisation: Bristol internal levels are +-12 (VPO), the BLO
// ramp peaks near +-20, so divide by 24 for roughly +-1.0 audio.
inline constexpr float kOutScale = 1.0f / 24.0f;

class ProphetDco
{
public:
    ProphetDco();
    void setSampleRate(double sampleRate) { sampleRate_ = sampleRate; }

    // --- Parameters (prophetdco.c pdcoparam(), cases 0-11) ---
    // Pulse width 0..1 -> width = value * 512. Default 0.5 (= 256).
    void setPulseWidth(float value)
    {
        width_ = clamp01(value) * (kWaveSize / 2.0f);
        dirty_ = true;
    }
    // Ramp / triangle / sine mix on/off (params 4/5/8). Default ramp on.
    void setRamp(bool on)
    {
        ramp_ = on;
        dirty_ = true;
    }
    void setTriangle(bool on)
    {
        tri_ = on;
        dirty_ = true;
    }
    void setSine(bool on)
    {
        sine_ = on;
        dirty_ = true;
    }
    // PWM square on/off (param 6). Default off.
    void setPwm(bool on) { pwm_ = on; }
    // Sync on/off (param 7). Default off.
    void setSync(bool on) { sync_ = on; }
    // Transpose steps 0..5 -> 0.25, 0.5, 1, 2, 4, 8. Default 2 (= 1.0x).
    void setTranspose(int steps);
    // Fine tune 0..1 (0.5 = in tune), +-7 semitones. Default 0.5.
    void setTune(float value);
    // Semitone steps up (param 9; OB-X knob 0..47). Default 0.
    void setSemitone(int steps);
    // Fine semitone 0..1 (0.5 = in tune, param 10, +-1 semitone
    // scaled). Default 0.5.
    void setFineSemitone(float value);
    // Pitch bend 0..1 (0.5 = centre, param 11, +-12 semitones).
    // Default 0.5.
    void setBend(float value);
    // Gain 0..1. Default 1.0 (Bristol reset).
    void setGain(float value) { gain_ = clamp01(value); }

    // KEYON: reset the wavetable phase to 0 and rebuild the mixed wave.
    void noteOn()
    {
        phase_ = 0.0f;
        dirty_ = true;
    }
    void reset()
    {
        phase_ = 0.0f;
        ssg_ = 1.0f;
        lsv_ = 0.0f;
        dirty_ = true;
    }

    // Render one block.
    //   pitch[]   : normalized 1 V/oct per sample (0.5 = A440:
    //               note = (pitch - 0.5) * 120 + 69, fractional = bend)
    //   trigger[] : per-sample trigger pulse; a rising edge past 0.5
    //               resets the phase (KEYON). May be nullptr.
    //   pwmMod[]  : per-sample PWM mod in wavetable samples. May be
    //               nullptr, in which case the mod is 0 (Bristol always
    //               has a mod buffer connected; unconnected = 0 here).
    //   syncIn[]  : per-sample sync source signal. May be nullptr, in
    //               which case no sync happens (also needs Sync On).
    //   syncOn    : sync enabled (param 7).
    //   out[]     : mono output, frames samples.
    void render(const float* pitch, const float* trigger, const float* pwmMod, const float* syncIn, bool syncOn,
                float* out, int frames);

    // Helpers exposed for the test harness (same formulas as the engine).
    static double pitchToFreq(double pitch) // normalized pitch -> Hz
    {
        const double note = (pitch - 0.5) * 120.0 + 69.0;
        return 440.0 * std::pow(2.0, (note - 69.0) / 12.0);
    }

private:
    // (Re)build the mixed wave + PWM ramp at the given step
    // (buildProphetWave + the REWAVE block in operate()).
    void buildWaves(float step);

    double sampleRate_ = 44100.0;

    // Parameters (pdcoparam() state).
    float width_ = 256.0f;   // param 0, in wavetable samples
    bool ramp_ = true;       // param 4
    bool tri_ = false;       // param 5
    bool sine_ = false;      // param 8
    bool pwm_ = false;       // param 6
    bool sync_ = false;      // param 7
    float transpose_ = 1.0f; // param 1 factor
    float tune_ = 1.0f;      // param 2 factor
    float semitone_ = 1.0f;  // param 9 factor
    float fineSemi_ = 1.0f;  // param 10 factor
    float bend_ = 1.0f;      // param 11 factor
    float gain_ = 1.0f;      // param 3

    // Per-voice state (bristolPROPHETDCOlocal, prophetdco.h).
    float phase_ = 0.0f; // wtp
    float ssg_ = 1.0f;   // square sign, +1/-1 (local->ssg >= 0 ? gain : -gain)
    float lsv_ = 0.0f;   // last sync value, for genSyncPoints

    // Tables.
    bristolblo::BloTables blo_;
    float sineTable_[kWaveSize] = {}; // specs->wave[7], analytic sine
    float mixed_[kWaveSize] = {};     // local->wave0 (mixed wave)
    float pwmRamp_[kWaveSize] = {};   // local->wave2 (PWM ramp)
    float tmp_[kWaveSize] = {};       // scratch for BLO regeneration
    bool dirty_ = true;               // PROPHETDCO_REWAVE
};

} // namespace prophetdco
