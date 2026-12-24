/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// noise_engine.cpp — Noise engine.
// Port of bristol-0.60.11/bristol/noise.c (GPL v3).
// See noise_engine.h for the map of Bristol functions — and for the
// level normalisation and the pink-filter state fix.

#include "noise_engine.h"

namespace noise {

Noise::Noise()
{
    reset();
}

void Noise::setPinkAmount(float value)
{
    if (value < 0.0f)
    {
        value = 0.0f;
    }
    if (value > 1.0f)
    {
        value = 1.0f;
    }
    lpCoeff_ = value;
}

void Noise::reset()
{
    x1_ = 0x67452301u;
    x2_ = 0xefcdab89u;
    lpState_ = 0.0f;
}

// gennoise() — noise.c, per-sample. White first, then the one-pole
// lowpass if Pink is on (Bristol filters the whole buffer in a second
// pass; per-sample sequential filtering is the same math).
void Noise::render(float* out, int frames)
{
    for (int n = 0; n < frames; ++n)
    {
        x1_ ^= x2_;
        // Bristol: *ob += x2 * level, level = gain * 0.0001 with
        // gain = value * 0.00025. Normalised by 2^31 (see header):
        // uniform in -gain..+gain instead of peaks near +-50.
        const auto v = static_cast<int32_t>(x2_);
        float s = static_cast<float>(v) / 2147483648.0f * gain_;
        x2_ += x1_;

        if (pink_)
        {
            lpState_ += (s - lpState_) * lpCoeff_;
            s = lpState_;
        }
        out[n] = s;
    }
}

} // namespace noise
