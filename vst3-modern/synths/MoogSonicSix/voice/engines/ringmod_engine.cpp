/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// ringmod_engine.cpp — Ring Modulator engine.
// Port of bristol-0.60.11/bristol/ringmod.c operate() (GPL v3).
// See ringmod_engine.h for the map of Bristol functions to this code.

#include "ringmod_engine.h"

namespace ringmod {

void RingMod::render(const float* in1, const float* in2, float* out, int frames)
{
    // ringmod.c operate(): "See if we have a gain configured on the
    // second input. If we do then take that as the ringmod input. If
    // not then take that as the input selector - ib1 if +ve, otherwise
    // zero."
    if (gain2_ > 0.0f)
    {
        const float gain = 0.0833f * gain1_ * gain2_ * gain_;
        for (int n = 0; n < frames; ++n)
        {
            out[n] = in1[n] * in2[n] * gain;
        }
    }
    else
    {
        // DEVIATION: Bristol's else-branch loop processes only one
        // sample per 8-count iteration and only advances ib1 when
        // in2 >= 0. Both are bugs in the original (stale output tail,
        // drifting inputs). Here every sample is processed and both
        // inputs advance every sample.
        const float gain = gain1_;
        for (int n = 0; n < frames; ++n)
        {
            out[n] = (in2[n] >= 0.0f) ? in1[n] * gain : 0.0f;
        }
    }
}

} // namespace ringmod
