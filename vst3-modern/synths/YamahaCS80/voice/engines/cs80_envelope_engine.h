/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// cs80_envelope_engine.h — CS-80 envelope engine (no SynthEdit dependency).
//
// A C++ port of the Bristol CS-80 envelope operator:
//   bristol-0.60.11/bristol/cs80env.c (cs80envinit / operate / param)
//   bristol-0.60.11/bristol/midihandlers.c (gainTable[].rate build)
//
// The CS-80 envelope is governed by 4 levels selected by state
// (cs80env.c operate() header comment):
//   * IL — initial level, set at KEYON and held as the sustain level
//   * AL — attack level, the level the attack ramps to (up or down)
//   * 0  — decay level on KEYOFF (release ramps to 0)
// Attack ramps toward AL, Decay ramps toward IL, Sustain holds IL,
// Release ramps toward 0. Decay and Release are linear steps:
//   step = 5 / (value * samplerate) per sample (param cases 3, 4),
//   so a 1.0 traverse takes value/5 seconds (0.2 s max at value 1).
// Attack uses the gainTable rate (param case 2 stores the raw value,
// operate() looks up gainTable[16383 * param2].rate).
//
// *** DELIBERATE FIX — READ THIS ***
// In cs80env.c operate(), the attack is written as an ADDITION:
//   attack = gainTable[...].rate;  *ob++ = (cgain += attack);
// gainTable[].rate values are per-sample MULTIPLIERS, all ~= 1.0
// (1.0000056 .. 1.0966). Adding ~1.0 per sample makes the attack
// complete in a single sample no matter what the Attack knob says —
// the knob does nothing. The sister operator envelope.c uses the same
// table as a multiplier (cgain *= attack). This port uses
// cgain *= attackRate (and /= on the downward branch), which is the
// evident intent and makes the Attack pin work. The fix is flagged
// here and in the README; everything else is ported as written.
//
// Other deliberate deviations:
//   * Gain (param 5) is DROPPED: param() stores it, but operate()
//     never uses it — the output is the raw cgain. A dead pin would
//     only confuse; the module has no Gain pin.
//   * No velocity: the CS-80 envelope is not touch sensitive
//     ("The envelope is not touch sensitive", cs80env.c operate()).
//   * No Jack trigger offset (voice->offset); the Gate pin is per-sample.
//   * Output buffer written (=), not accumulated (+=).
//   * gainTable index clamped to 16383: with a tiny Attack value the
//     index 16383 * 5/(value*sr) can exceed the 16384-entry table,
//     which the original reads out of bounds. Clamped, not faked.
//
// License: Bristol is GPL v3 (Nick Copeland, 1996-2012). This port is a
// derivative of GPL code and stays GPL v3 — see README.

#pragma once

#include <cmath>

namespace cs80 {

class Cs80Envelope
{
public:
    Cs80Envelope();
    void setSampleRate(double sampleRate);

    // Parameters (cs80env.c param() cases 0-4). All 0..1.
    void setInitialLevel(float value); // param 0, IL
    void setAttackLevel(float value);  // param 1, AL
    void setAttack(float value);       // param 2
    void setDecay(float value);        // param 3
    void setRelease(float value);      // param 4

    void reset();

    // Render one block. gate[]: per-sample gate CV (>0.5 = key down);
    // nullptr = gate held low. Rising edge = KEYON (cgain = IL,
    // state = ATTACK), falling edge = KEYOFF (state = RELEASE).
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

    double sampleRate_ = 44100.0;
    float il_ = 0.5f, al_ = 1.0f; // reset() defaults
    float attackRaw_ = 0.1f, decayRaw_ = 0.1f, releaseRaw_ = 0.1f;
    float attackRate_ = 1.0f; // gainTable multiplier / sample
    float decayStep_ = 0.0f;  // linear step / sample
    float releaseStep_ = 0.0f;

    State state_ = State::Done;
    float cgain_ = 0.0f;
    bool gateOn_ = false;
};

} // namespace cs80
