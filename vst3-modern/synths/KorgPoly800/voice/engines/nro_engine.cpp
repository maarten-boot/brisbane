/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// nro_engine.cpp — see nro_engine.h. Tendency generators verbatim
// from nro.c genSquareTendency/genSawTendency (ramp 8, drain 0.98,
// ulimit/llimit +-12); output ls*gn normalised by /12 and gn by /4.
#include "nro_engine.h"
#include <algorithm>
#include <cmath>

namespace nro {
namespace {
constexpr float kRamp = 8.0f;            // initNROglobals gt->ramp = 8
constexpr float kDrain = 0.98f;          // gt->drain / reset param 14
constexpr float kU = 12.0f, kL = -12.0f; // BRISTOL_VPO
// dt[] tendency detune table, nro.c verbatim (first 10 used here).
constexpr float kDt[10] = {0.043f, 0.073f, 0.029f, 0.031f, 0.007f, 0.011f, 0.079f, 0.083f, 0.019f, 0.059f};
// Harmonic tr numerators: 16' 8, 8' 4, 4' 2, 2' 1, 32' 16.
constexpr float kTrNum[5] = {8.0f, 4.0f, 2.0f, 1.0f, 16.0f};
} // namespace

void Nro::reset()
{
    for (auto& t : tend_)
    {
        t = Tendency{};
    }
    syncLsv_ = kU;
}

void Nro::setFineTune(float v)
{
    const float tune = (v - 0.5f) * 2.0f;
    const float nd = std::pow(2.0f, 1.0f / 12.0f);
    const float notes = tune > 0 ? nd : 1.0f / nd;
    fine_ = tune > 0 ? 1.0f + (notes - 1.0f) * tune : 1.0f - (1.0f - notes) * -tune;
}

void Nro::setCoarseTune(float v)
{
    const float tune = (v - 0.5f) * 2.0f;
    const float nd = std::pow(2.0f, 1.0f / 12.0f);
    float notes = 1.0f;
    for (int i = 0; i < 11; ++i)
    {
        notes = tune > 0 ? notes * nd : notes / nd;
    }
    coarse_ = tune > 0 ? 1.0f + (notes - 1.0f) * tune : 1.0f - (1.0f - notes) * -tune;
}

void Nro::setTransposeSemis(float semis)
{
    transpose_ = std::pow(2.0f, semis / 12.0f);
}

void Nro::setPulseWidth(float v)
{
    pw_ = v < 0.1f ? 0.1f : (v > 0.9f ? 0.9f : v);
}

void Nro::genSquare(Tendency& t, const float* fb, const float* mb, const float* sb, float* ob, int frames)
{
    for (int i = 0; i < frames; ++i, ++t.cfc)
    {
        if (t.climit > 0)
        {
            if (sb[i] != 0)
            {
                t.cfc = 1.0f - sb[i];
                t.flags = ((t.ls -= kRamp * t.cfc) < kL) ? 2 : 1;
                t.climit = kL;
            }
            else if (t.cfc > fb[i] * t.tr * mb[i])
            {
                t.flags = ((t.ls -= kRamp * (t.cfc - fb[i] * t.tr * mb[i])) < kL) ? 2 : 1;
                t.climit = kL;
            }
            else
            {
                switch (t.flags)
                {
                    case 1:
                        if ((t.ls += kRamp) > kU)
                        {
                            t.flags = 2;
                        }
                        break;
                    case 2:
                        t.ls = kU;
                        t.flags = 3;
                        break;
                    default:
                        t.ls *= kDrain;
                        break;
                }
            }
        }
        else
        {
            if (sb[i] != 0)
            {
                t.cfc = 1.0f - sb[i];
                t.flags = ((t.ls += kRamp * t.cfc) > kU) ? 2 : 1;
                t.climit = kU;
            }
            else if (t.cfc > fb[i] * t.tr)
            {
                t.cfc -= fb[i] * t.tr;
                t.flags = ((t.ls += kRamp * t.cfc) > kU) ? 2 : 1;
                t.climit = kU;
            }
            else
            {
                switch (t.flags)
                {
                    case 1:
                        if ((t.ls -= kRamp) < kL)
                        {
                            t.flags = 2;
                        }
                        break;
                    case 2:
                        t.ls = kL;
                        t.flags = 3;
                        break;
                    default:
                        t.ls *= kDrain;
                        break;
                }
            }
        }
        ob[i] += t.ls * t.gn / 12.0f;
    }
}

void Nro::genSaw(Tendency& t, const float* fb, const float* mb, const float* sb, float* ob, int frames)
{
    (void) mb;
    for (int i = 0; i < frames; ++i, ++t.cfc)
    {
        if (sb[i] != 0)
        {
            t.cfc = 1.0f - sb[i];
            t.flags = ((t.ls += kRamp * t.cfc) > kU) ? 2 : 1;
        }
        else if (t.cfc > fb[i] * t.tr)
        {
            t.cfc -= fb[i] * t.tr;
            t.flags = ((t.ls += kRamp * t.cfc) > kU) ? 2 : 1;
        }
        else
        {
            switch (t.flags)
            {
                case 1:
                    if ((t.ls += kRamp) > kU)
                    {
                        t.flags = 2;
                    }
                    break;
                case 2:
                    t.ls = kU;
                    t.flags = 3;
                    break;
                default:
                    t.ls += (kL - t.ls) * 0.06353f;
                    break; // damp
            }
        }
        ob[i] += t.ls * t.gn / 12.0f;
    }
}

void Nro::render(const float* freqHz, const float* pwmMod, const float* syncIn, float* out, float* syncOut, int frames,
                 bool keyOn)
{
    if (frames <= 0)
    {
        return;
    }
    if ((int) fb_.size() < frames)
    {
        fb_.assign(frames, 0);
        fbm_.assign(frames, 0);
        pwmb_.assign(frames, 0);
        sb_.assign(frames, 0);
    }
    if (keyOn) // initNROlocal on KEYON/REON
    {
        for (auto& t : tend_)
        {
            t.climit = kU;
            t.cfc = 0;
            t.ls = 0;
            t.lsv = kU;
            t.flags = 0;
        }
    }

    // addpwm: pwmb = clamp(pwmIn + PW, max 0.9)
    for (int i = 0; i < frames; ++i)
    {
        float v = (pwmMod ? pwmMod[i] : 0.0f) + pw_;
        pwmb_[i] = v > 0.9f ? 0.9f : v;
    }
    // genSyncPoints
    float lsv = syncLsv_;
    for (int i = 0; i < frames; ++i)
    {
        const float s = syncIn ? syncIn[i] : 0.0f;
        sb_[i] = (lsv < 0 && s >= 0) ? lsv / (lsv - s) : 0.0f;
        lsv = s;
    }
    syncLsv_ = lsv;
    // fb = freq * gtune(already in freqHz) * fine * coarse;
    // fbm = convertF2S: sr / (fb * 2)
    for (int i = 0; i < frames; ++i)
    {
        const float f = std::max(0.01f, freqHz[i]) * fine_ * coarse_;
        fb_[i] = f;
        fbm_[i] = (float) sampleRate_ / (f * 2.0f);
    }
    if (square_ != 0.0f)
    {
        for (int h = 0; h < 5; ++h)
        {
            auto& t = tend_[h];
            if ((t.gn = harm_[h] * square_) == 0.0f)
            {
                continue;
            }
            t.tr = kTrNum[h] / transpose_ + kDt[h] * detune_;
            genSquare(t, fbm_.data(), pwmb_.data(), sb_.data(), out, frames);
        }
    }
    if (saw_ != 0.0f)
    {
        for (int h = 0; h < 5; ++h)
        {
            auto& t = tend_[5 + h];
            if ((t.gn = harm_[h] * saw_) == 0.0f)
            {
                continue;
            }
            t.tr = kTrNum[h] / transpose_ + kDt[5 + h] * detune_;
            genSaw(t, fbm_.data(), pwmb_.data(), sb_.data(), out, frames);
        }
    }
    if (syncOut != nullptr)
    {
        // Sync tendency: square, tr = 4/transpose, gn 1, pwmb 0.5,
        // no sync in; output written into syncbuf (zeroed by caller
        // chain in Bristol: syncbuf bzero before DCO1).
        auto& t = tend_[20];
        t.tr = 4.0f / transpose_;
        t.gn = 1.0f;
        std::fill(pwmb_.begin(), pwmb_.begin() + frames, 0.5f);
        std::fill(sb_.begin(), sb_.begin() + frames, 0.0f);
        genSquare(t, fbm_.data(), pwmb_.data(), sb_.data(), syncOut, frames);
    }
}

} // namespace nro
