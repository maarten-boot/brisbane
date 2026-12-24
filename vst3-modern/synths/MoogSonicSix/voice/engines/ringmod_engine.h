/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// ringmod_engine.h — Ring Modulator engine (no SynthEdit dependency).
//
// A C++ port of the Bristol ring modulator operator:
//   bristol-0.60.11/bristol/ringmod.c  (ringmodinit, palette index 20)
//   bristol-0.60.11/bristol/palette.h  (ringmodinit is entry 20)
//
// What the operator is, in Bristol terms (ringmod.c):
//   * two audio inputs, one audio output
//   * multiply mode (param[1] "gain 2" > 0):
//       out = in1 * in2 * gain,
//       gain = 0.0833 * param0 * param1 * param2
//     where param() scales the panel values: param0 = value*2,
//     param1 = value*2, param2 = value*4 (ringmod.c param(), lines ~90-105).
//     The 0.0833 (= 1/12) compensates one factor of Bristol's +-12 V
//     internal levels (BRISTOL_VPO = 12, bristol.h:273).
//   * gate mode (param[1] <= 0): the second input becomes a sign gate —
//     out = in1 * param0 when in2 >= 0, else 0. This emulates the DC
//     capabilities of the original ring modulator (ringmod.c operate()
//     comment). param0 is still the value*2 scaling.
//
// Deliberate deviations from Bristol (all documented where they occur):
//   * Gate mode loop bug NOT ported: Bristol's else-branch loop does
//     ONE sample per 8-count iteration (count -= 8 with a single
//     *ob++), so it only writes count/8 samples and leaves the rest of
//     the output buffer stale. Here every sample is processed.
//   * Gate mode pointer bug NOT ported: in Bristol's else branch, ib1 is
//     only advanced when in2 >= 0, so the two input buffers drift out
//     of sync. Here both inputs advance every sample.
//   * Output buffer is written (=), not accumulated (+=) as in Bristol,
//     because a SynthEdit output buffer starts empty.
//   * Levels: Bristol works at +-12 V; SynthEdit signals are +-1. The
//     0.0833 factor is kept exactly as written, so at the same panel
//     settings this module's output is 1/12 of Bristol's internal level
//     (with all gains at 1.0 the output peaks at 0.0833*2*2*4 = 1.333).
//
// License: Bristol is GPL v3 (Nick Copeland, 1996-2012). This port is a
// derivative of GPL code and stays GPL v3 — see COPYING note in README.

#pragma once

namespace ringmod {

inline float clamp01f(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

class RingMod
{
public:
    RingMod() = default;

    // --- Parameters (ringmod.c param(), cases 0-2) ---
    // Gain 1, 0..1 -> internal param0 = value * 2. Default 0.5 (= 1.0,
    // the value ringmod.c reset() writes directly).
    void setGain1(float value) { gain1_ = clamp01f(value) * 2.0f; } // CLAMPED [0,1] before scaling.
    // Gain 2, 0..1 -> internal param1 = value * 2. Default 0.5 (= 1.0).
    // At 0 the operator switches to gate mode (see render()).
    void setGain2(float value) { gain2_ = clamp01f(value) * 2.0f; } // CLAMPED [0,1] before scaling.
    // Output gain, 0..1 -> internal param2 = value * 4. Default 0.5.
    void setGain(float value) { gain_ = clamp01f(value) * 4.0f; } // CLAMPED [0,1] before scaling.
    // ringmod.c reset(): all three internal params to 1.0.
    void reset()
    {
        gain1_ = 1.0f;
        gain2_ = 1.0f;
        gain_ = 1.0f;
    }

    // Render one block (ringmod.c operate()).
    //   in1[], in2[] : the two audio inputs, frames samples each.
    //   out[]        : mono output, frames samples.
    // Multiply mode (gain2 > 0): out = in1 * in2 * 0.0833*g1*g2*g.
    // Gate mode (gain2 <= 0):    out = in2 >= 0 ? in1 * g1 : 0.
    void render(const float* in1, const float* in2, float* out, int frames);

    // Helpers exposed for the test harness.
    float gain1() const { return gain1_; }
    float gain2() const { return gain2_; }
    float gain() const { return gain_; }
    float multiplyGain() const { return 0.0833f * gain1_ * gain2_ * gain_; }

private:
    float gain1_ = 1.0f; // param 0 (value * 2)
    float gain2_ = 1.0f; // param 1 (value * 2)
    float gain_ = 2.0f;  // param 2 (value * 4); default pin 0.5 -> 2.0
};

} // namespace ringmod
