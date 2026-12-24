/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// amplifier_engine.cpp — Amplifier (DCA) engine.
// Port of bristol-0.60.11/bristol/dca.c (GPL v3).
// See amplifier_engine.h for the map of Bristol functions to this code.

#include "amplifier_engine.h"

namespace amplifier {

void Amplifier::render(const float* in, const float* mod, float* out, int frames)
{
    // dca.c operate(): *ob++ += *ib++ * *mb++ (unrolled x16).
    // Written (=) here, and multiplied by gain_ (see the header:
    // Bristol reads its gain param but never uses it).
    for (int n = 0; n < frames; ++n)
    {
        const float s = in ? in[n] : 0.0f;
        const float m = mod ? mod[n] : 1.0f;
        out[n] = s * m * gain_;
    }
}

} // namespace amplifier
