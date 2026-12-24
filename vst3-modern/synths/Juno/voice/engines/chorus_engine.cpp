/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// chorus_engine.cpp — Dimension chorus engine.
// Port of bristol-0.60.11/bristol/dimensionD.c operate() (GPL v3).
// See chorus_engine.h for the port map and the Mod-In deviation.
#include "chorus_engine.h"
#include <cmath>

namespace dimension {

Chorus::Chorus()
{
    reset();
}

void Chorus::reset()
{
    for (int i = 0; i < kHistSize; ++i)
    {
        history_[i] = 0.0f;
    }
    histin_ = 0;
    histout_ = 0.0f;
    cg_ = 0.0f;
    dir_ = 0.0f;
}

void Chorus::render(const float* in, const float* mod, float* out, int frames)
{
    const float gain = gain_;
    const float scanStep = scan_ * 0.0005f * gain; // dimensionD operate()
    const float dryFactor = 1.5f - gain;
    for (int n = 0; n < frames; ++n)
    {
        const float src = in[n];
        history_[histin_] = src;

        // Interpolated read at histout (dimensionD operate()).
        float value;
        if ((histout_ + 1.0f) >= kHistSize)
        {
            const int i0 = (int) histout_;
            const float frac = histout_ - (float) i0;
            value = history_[i0] + (history_[0] - history_[i0]) * frac;
        }
        else
        {
            const int i0 = (int) histout_;
            const float frac = histout_ - (float) i0;
            value = history_[i0] + (history_[i0 + 1] - history_[i0]) * frac;
        }

        // Stereo-pan ramp (dimensionD operate()): cg walks 0..gain.
        if (dir_ == 0.0f)
        {
            if ((cg_ += scanStep) > gain)
            {
                dir_ = 1.0f;
            }
        }
        else
        {
            if ((cg_ -= scanStep) < 0.0f)
            {
                dir_ = 0.0f;
            }
        }

        // Mono = Bristol left channel.
        if (scanStep == 0.0f)
        {
            out[n] = src * dryFactor + value * gain;
        }
        else
        {
            out[n] = src * dryFactor + value * cg_;
        }

        history_[histin_] += value * gain * 0.5f;

        if (++histin_ >= kHistSize)
        {
            histin_ = 0;
        }

        // Scan position: external Mod In replaces the internal sine LFO.
        // mod -1..+1 -> scanp 0..depth; uncabled -> depth/2 (static).
        const float scanp = mod ? (mod[n] * 0.5f + 0.5f) * depth_ : depth_ * 0.5f;
        histout_ = (float) histin_ - scanp;
        // v4 anti-stall guard: fmod wrap terminates for any finite
        // input (while-loop spun forever on huge pitch steps).
        histout_ = std::fmod(histout_, kHistSize);
        if (histout_ < 0.0f)
        {
            histout_ += kHistSize;
        }
    }
}

} // namespace dimension
