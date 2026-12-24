/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// adsr_envelope_engine.h — ADSR envelope engine (no SynthEdit dependency).
//
// A C++ port of the Bristol ADSR envelope operator:
//   bristol-0.60.11/bristol/envelope.c  (envinit / operate / param)
//   bristol-0.60.11/bristol/midihandlers.c (gainTable[].rate build)
//   bristol-0.60.11/include/bristol/bristolmidiapi.h (CONTROLLER_RANGE 16384)
//
// Bristol's envelope in one paragraph (envelope.c operate()):
//   * Internal level cgain runs 1..12 (BRISTOL_VPO). Output is
//     (cgain - 1) * egain, so peak output is 11 * gain. Here the output
//     is divided by 12, so a full attack peaks at 11/12 = 0.917 and the
//     Sustain pin maps exactly: sustain out = sustain * gain.
//   * Attack (exponential): cgain *= gainTable[idx].rate per sample,
//     idx = 16383 * attack^2. gainTable[i].rate =
//     12^(16383 / (i * 10 * samplerate)) (midihandlers.c:721, with
//     BRISTOL_RAMP_RATE = 10, the configure.ac default). Attack time
//     1 -> 12 is therefore ~10 * attack^2 seconds.
//     Linear attack (param 10, LINEAR_ATTACK flag): cgain +=
//     12 / (sr*0.0005 + 10*sr*attack^3) per sample.
//   * Decay / Release (param cases 1, 3): cgain *=
//     1 / 13^(1 / (2 + value^3 * samplerate * 10)) per sample.
//   * Sustain (param case 2): internal level = 1 + sustain * 12.
//   * egain slews toward the gain target by 0.01/sample (smoothing
//     over velocity/retrigger gain jumps in Bristol; here gain is a
//     plain pin, so it is just a ~100-sample fade-in from 0).
//   * Rezero (param 6): retrigger restarts cgain at 1.0. Conditional
//     (param 7): a key-off during Attack does NOT cut to Release until
//     the attack has finished (the envelope still reaches full gain).
//
// Deliberate deviations (all documented in the README too):
//   * Output divided by 12 (see above) instead of raw (cgain-1).
//   * No velocity: Bristol's gain = param4 * velocity * param5 (+...)
//     needs MIDI velocity, and modules have no MIDI pins. Gain is the
//     pin value, period. Params 5 (velocity tracking) and 8 (velocity
//     ADR, MM_PARAM) are dropped.
//   * No Jack sample-accurate trigger offset (voice->offset): the Gate
//     pin is per-sample, so edges are already sample-accurate.
//   * Output buffer is written (=), not accumulated (+=) as in Bristol,
//     because a SynthEdit output buffer starts empty.
//
// License: Bristol is GPL v3 (Nick Copeland, 1996-2012). This port is a
// derivative of GPL code and stays GPL v3 — see README.

#pragma once

#include <cmath>

namespace adsr {

inline constexpr float kVpo = 12.0f;           // BRISTOL_VPO (bristol.h:273)
inline constexpr float kRampRate = 10.0f;      // BRISTOL_RAMP_RATE default (configure.ac:161)
inline constexpr int kControllerRange = 16384; // CONTROLLER_RANGE (bristolmidiapi.h:46)

inline float gainClamp(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

class AdsrEnvelope
{
public:
    AdsrEnvelope();
    void setSampleRate(double sampleRate);

    // Parameters (envelope.c param() cases 0-4, 10, 6, 7). All 0..1
    // except the int flags.
    void setAttack(float value);                            // param 0
    void setDecay(float value);                             // param 1
    void setSustain(float value);                           // param 2
    void setRelease(float value);                           // param 3
    void setGain(float value) { gain_ = gainClamp(value); } // param 4 -- CLAMPED [0,1].
    void setLinearAttack(bool on)
    {
        linear_ = on;
        recomputeAttack();
    } // param 10
    void setRezero(bool on) { rezero_ = on; }           // param 6
    void setConditional(bool on) { conditional_ = on; } // param 7

    void reset();

    // Render one block. gate[]: per-sample gate CV (>0.5 = key down);
    // nullptr = gate held low. Rising edge = KEYON, falling = KEYOFF.
    void render(const float* gate, float* out, int frames);

    bool isDone() const { return state_ == State::Done; }

private:
    enum class State
    {
        Done,
        Attack,
        Decay,
        Sustain,
        Release
    };
    void recomputeAttack();

    double sampleRate_ = 44100.0;
    float attack_ = 0.1f, decay_ = 0.3f, sustain_ = 0.7f, release_ = 0.3f;
    float gain_ = 1.0f;
    bool linear_ = false, rezero_ = false, conditional_ = false;

    float attackRate_ = 1.0f;   // exponential attack multiplier / sample
    float attackStep_ = 0.0f;   // linear attack increment / sample
    float decayRate_ = 1.0f;    // decay multiplier / sample
    float releaseRate_ = 1.0f;  // release multiplier / sample
    float sustainLevel_ = 1.0f; // internal cgain at sustain (1 + sustain*12)

    State state_ = State::Done;
    float cgain_ = 1.0f; // Bristol local->cgain (1..12)
    float egain_ = 0.0f; // Bristol local->egain (slews to gain_)
    bool gateOn_ = false;
    bool keyoffing_ = false;
};

} // namespace adsr
