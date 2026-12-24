/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// dx_engine.h — DX FM operator engine (no SynthEdit dependency).
//
// A C++ port of the Bristol DX operator:
//   bristol-0.60.11/bristol/dxop.c       (dxopinit, param, operate, fillWave)
//   bristol-0.60.11/bristol/midihandlers.c (gainTable build, lines 694-724)
//   bristol-0.60.11/include/bristol/bristolmidiapi.h (CONTROLLER_RANGE 16384)
//
// What the DX operator is, in Bristol terms (dxop.c):
//   * ONE sine wavetable (wave[0], amplitude BRISTOL_DPO = 96 = 8 * VPO),
//     read with linear interpolation — operate() ALWAYS uses wave[0];
//     the other 7 fillWave() tables (square/pulse/ramp/tri/jagged/tan)
//     are built in dxopinit but never read by operate().
//   * a 7-stage envelope built into the operator (ATTACK -> ATTACK2 ->
//     DECAY -> SUSTAIN -> RELEASE -> DONE), with levels L1 / L2 / Sustain
//     and exponential rates taken from Bristol's gainTable. The envelope
//     variable is cgain (starts at 1.0, levels are 1.0 + level, so the
//     audible envelope is (cgain - 1) * egain, 0..12 in Bristol units).
//   * FM: the phase step per sample is the input buffer * transp, where
//     the input buffer in Bristol is the frequency step PLUS the summed
//     outputs of the modulator operators (bristoldx.c algorithm). The
//     modulator signal therefore arrives as an ADDITIVE step offset, in
//     wavetable-step units, clamped to +-4096 by buffermax().
//   * egain smooths velocity-gain changes at +-0.01/sample toward the
//     target gain (velocity tracking optional, param 7).
//
// Bristol param() cases (dxop.c:126-283) mapped to the setters below:
//   param 0 Transpose  0..5 -> 0.25, 0.5, 1, 2, 4, 8
//   param 1 Tune       +/-7 semitones
//   param 2 Attack     rate = gainTable[value^2 * 16383 + 1].rate
//   param 3 Decay      rate = gainTable[value * 16383 + 1].rate
//   param 4 Sustain    level = value * 12 (BRISTOL_VPO)
//   param 5 Release    rate = 1 / gainTable[value * 16383 + 1].rate
//   param 6 Gain       gain = gainTable[value * 16383 + 1].gain
//   param 7 Velocity   velocity tracking on/off (float_val = value)
//   param 8 OGC        output-gain-control flag (needs the voice's CC1 —
//                      dropped, see below)
//   param 9 L1         level = value * 12; 0 = ADSR compat mode
//   param 10 Attack2   rate = gainTable[value^2 * 16383 + 1].rate
//   param 11 L2        level = value * 12
//
// gainTable (midihandlers.c:694-724), with BRISTOL_RAMP_RATE = 10
// (configure.ac default, BRR=${BRISTOL_RAMP_RATE:-10}):
//   gain[i] = (prod_{k<=i} 16384^(1/16384)) / 16384 - gain[0],
//             i.e. exponential from ~0 to ~1
//   rate[i] = 12^(1 / (i * 10 * samplerate / 16383)), i >= 1
// The rate table depends on the sample rate and is rebuilt in
// setSampleRate(). Reset defaults (dxop.c:105-121): attack =
// gainTable[100].rate, decay = 1/gainTable[1000].rate, sustain =
// gainTable[13000].gain * 12, release = 1/gainTable[1000].rate.
//
// Deliberate deviations from Bristol:
//   * Output scale: Bristol output is wt(+-96) * (cgain-1)(0..12) * egain.
//     Here out = (wt/96) * ((cgain-1)/12) * egain, so a full envelope
//     reads as a +-1.0 sine. No extra master gain pin — param 6 IS the gain.
//   * The per-sample envelope stepping is equivalent to Bristol's
//     per-state while loops (same multiplies, same state transitions),
//     just advanced one sample at a time instead of draining the block
//     inside each state.
//   * OGC (param 8): gain *= contcontroller[1] (CC1) when set
//     (dxop.c operate); setOgc/setCc1 below.
//   * Gate pin added: Bristol knows KEYOFF from the voice flags. Here
//     Gate < 0.5 starts RELEASE; Trigger rising edge starts ATTACK.
//   * KEYREON / note-offset handling dropped (SynthEdit block boundaries
//     are the trigger points).
//
// License: Bristol is GPL v3 (Nick Copeland, 1996-2012). This port is a
// derivative of GPL code and stays GPL v3 — see COPYING note in README.

#pragma once

#include <cmath>
#include <cstddef>

namespace dxop {

inline constexpr int kWaveSize = 1024; // DXOP_WAVE_SZE (dxop.h)
inline constexpr int kWaveMask = 1023;
inline constexpr int kTableSize = 16384;  // CONTROLLER_RANGE
inline constexpr float kVpo = 12.0f;      // BRISTOL_VPO (bristol.h:273)
inline constexpr float kDpo = 96.0f;      // BRISTOL_DPO = 8 * VPO (dxop.c:1160)
inline constexpr float kRampRate = 10.0f; // BRISTOL_RAMP_RATE default

enum EnvState
{
    kDone = 4,
    kRelease = 2,
    kAttack = 11,
    kAttack2 = 14,
    kDecay = 12,
    kSustain = 13
};

inline float clamp01f(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}
class DxOperator
{
public:
    DxOperator();
    void setSampleRate(double sampleRate);

    // --- Parameters (dxop.c param()) ---
    void setTranspose(int steps);                                          // 0..5 -> 0.25..8. Default 2 (1.0x).
    void setTune(float value);                                             // 0..1, 0.5 = in tune, +/-7 semitones.
    void setAttack(float value);                                           // 0..1, rate from gainTable.
    void setDecay(float value);                                            // 0..1, rate from gainTable.
    void setSustain(float value);                                          // 0..1, level = value * 12.
    void setRelease(float value);                                          // 0..1, rate = 1/gainTable.
    void setGain(float value);                                             // 0..1, gain = gainTable.gain.
    void setVelocityTracking(float value) { velTrack_ = clamp01f(value); } // CLAMPED [0,1].
    void setVelocity(float value) { velocity_ = clamp01f(value); }         // CLAMPED [0,1].
    void setL1(float value);                                               // 0..1, level = value * 12 (0 = ADSR mode).
    void setAttack2(float value);                                          // 0..1, rate from gainTable.
    void setL2(float value);                                               // 0..1, level = value * 12.
    // Bristol DX_KEY flag (bristoldx.c dxOpOne): key-tracking ops take
    // the note step buffer as base; non-key ops take lfobuf
    // (0.001 + contcontroller[1]/2 step units) instead.
    void setKeyTracking(bool k) { keyTracking_ = k; }
    void setOgc(bool o) { ogc_ = o; } // param 8: gain *= CC1
    void setCc1(float v) { cc1_ = clamp01f(v); }
    void setLfoStep(float s) { lfoStep_ = s; }

    void noteOn(); // KEYON: cgain=1, egain=1, wtp=0, state=ATTACK.
    void noteOff()
    {
        if (state_ != kDone)
        {
            state_ = kRelease;
        }
    }
    void reset()
    {
        phase_ = 0.0f;
        cgain_ = 1.0f;
        egain_ = 1.0f;
        state_ = kDone;
    }

    // Render one block.
    //   pitch[]   : normalized 1 V/oct per sample (0.5 = A440)
    //   trigger[] : rising edge past 0.5 = note on. May be nullptr.
    //   gate[]    : < 0.5 = released (starts RELEASE). May be nullptr
    //               (then only trigger re-attacks; no release).
    //   modIn[]   : FM input, additive wavetable-step units (Bristol's
    //               ib buffer: step + summed modulator outputs, clamped
    //               to +-4096). May be nullptr (no FM).
    //   out[]     : mono output, frames samples.
    void render(const float* pitch, const float* trigger, const float* gate, const float* modIn, float* out,
                int frames);

    static double pitchToFreq(double pitch)
    {
        const double note = (pitch - 0.5) * 120.0 + 69.0;
        return 440.0 * std::pow(2.0, (note - 69.0) / 12.0);
    }

    // Exposed for the test harness.
    bool isDone() const { return state_ == kDone; }
    float envelopeLevel() const { return (cgain_ - 1.0f) / kVpo; } // 0..1

private:
    void buildGainTable();
    float tableRate(int offset) const
    {
        if (offset < 1)
        {
            offset = 1;
        }
        if (offset >= kTableSize)
        {
            offset = kTableSize - 1;
        }
        return rateTable_[offset];
    }
    float tableGain(int offset) const
    {
        if (offset < 0)
        {
            offset = 0;
        }
        if (offset >= kTableSize)
        {
            offset = kTableSize - 1;
        }
        return gainTable_[offset];
    }
    void stepEnvelope(float targetGain);

    double sampleRate_ = 44100.0;
    float rateTable_[kTableSize] = {};
    float gainTable_[kTableSize] = {};

    float transpose_ = 1.0f;
    float tune_ = 1.0f;
    float attack_ = 1.0f, decay_ = 1.0f, sustain_ = 2.62f, release_ = 1.0f;
    float gainParam_ = 1.0f;
    // Raw pin values, so a sample-rate change can re-derive the
    // gainTable-based rates instead of resetting them to defaults.
    float attackValue_ = 0.0f, decayValue_ = 0.0f, releaseValue_ = 0.0f;
    float attack2Value_ = 0.0f;
    float gainValue_ = 1.0f;
    float velTrack_ = 0.0f, velocity_ = 1.0f;
    float l1_ = 12.0f, attack2_ = 1.0f, l2_ = 12.0f;
    bool keyTracking_ = true;
    bool ogc_ = false;
    float cc1_ = 0.5f;       // contcontroller[1] init
    float lfoStep_ = 0.251f; // 0.001 + 0.5/2 (cc1 init 0.5)

    float phase_ = 0.0f;         // wtp
    float cgain_ = 1.0f;         // envelope variable (1.0 = silent)
    float egain_ = 1.0f;         // velocity-gain smoother
    int state_ = kDone;          // cstate
    float wave_[kWaveSize] = {}; // wave[0]: sine * 96
};

} // namespace dxop
