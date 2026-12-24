/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// bristol_blo.h — band-limited wavetables, ported from Bristol blo.c.
//
// generateBLOwaveforms() (blo.c:57-186) with Bristol's defaults
// (harmonics 31, gn = BRISTOL_VPO = 12, fraction 0.8 — bristol.c:173-177).
// Only the startup tables are ported here (no runtime regeneration:
// the trilogy/bit1/cs80 operators use the static tables only, unlike
// junodco.c which regenerates them per block).
//
//   blosine / blocosine : sine / cosine, gain 12
//   blosquare : sum of odd sine harmonics, gain 1/j
//   blosaw    : odd harmonics +1/j, even harmonics -1/j
//   bloramp   : -blosaw
//   blotriangle : sine + odd cosine harmonics, gain 1/j^2
//
// License: Bristol is GPL v3 (Nick Copeland, 1996-2012).

#pragma once

#include <cmath>

namespace bristol_blo {

inline constexpr int kBloSize = 1024;
inline constexpr int kBloHarmonics = 31;
inline constexpr float kVpo = 12.0f;

struct BloTables
{
    float sine[kBloSize] = {};
    float cosine[kBloSize] = {};
    float square[kBloSize] = {};
    float ramp[kBloSize] = {};
    float triangle[kBloSize] = {};

    BloTables() { build(); }

    void build()
    {
        for (int i = 0; i < kBloSize; ++i)
        {
            sine[i] = std::sin(2.0f * static_cast<float>(M_PI) * i / kBloSize) * kVpo;
            cosine[i] = std::cos(2.0f * static_cast<float>(M_PI) * i / kBloSize) * kVpo;
        }
        // Square (blo.c:101-110).
        for (int j = 1; j <= kBloHarmonics; j += 2)
        {
            int k = 0;
            const float gain = 1.0f / static_cast<float>(j);
            for (int i = 0; i < kBloSize; ++i)
            {
                square[i] += sine[k] * gain;
                if ((k += j) >= kBloSize)
                {
                    k -= kBloSize;
                }
            }
        }
        // Saw (blo.c:134-155), then ramp = -saw (blo.c:158-159).
        float saw[kBloSize] = {};
        for (int j = 1; j <= kBloHarmonics; ++j)
        {
            int k = 0;
            const float gain = 1.0f / static_cast<float>(j);
            for (int i = 0; i < kBloSize; ++i)
            {
                if (j & 1)
                {
                    saw[i] += sine[k] * gain;
                }
                else
                {
                    saw[i] -= sine[k] * gain;
                }
                if ((k += j) >= kBloSize)
                {
                    k -= kBloSize;
                }
            }
        }
        for (int i = 0; i < kBloSize; ++i)
        {
            ramp[i] = -saw[i];
        }
        // Triangle (blo.c:162-185).
        for (int i = 0; i < kBloSize; ++i)
        {
            triangle[i] = sine[i];
        }
        for (int j = 3; j <= kBloHarmonics; j += 2)
        {
            int k = 0;
            const float gain = 1.0f / static_cast<float>(j * j);
            for (int i = 0; i < kBloSize; ++i)
            {
                triangle[i] += cosine[k] * gain;
                if ((k += j) >= kBloSize)
                {
                    k -= kBloSize;
                }
            }
        }
    }
};

} // namespace bristol_blo
