/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// arp_dco_engine.cpp — ARP DCO oscillator engine.
// Port of bristol-0.60.11/bristol/arpdco.c + blo.c (GPL v3).
// See arp_dco_engine.h.

#include "arp_dco_engine.h"
#include <algorithm>
#include <cmath>

namespace arpdco {

namespace {

float tuneFactor(float value, int semis)
{
    const double noteDiff = std::pow(2.0, 1.0 / 12.0);
    const double tune = (static_cast<double>(value) - 0.5) * 2.0;
    double notes = 1.0;
    for (int i = 0; i < semis; ++i)
    {
        notes = (tune > 0) ? notes * noteDiff : notes / noteDiff;
    }
    if (tune > 0)
    {
        return static_cast<float>(1.0 + (notes - 1.0) * tune);
    }
    return static_cast<float>(1.0 - (1.0 - notes) * -tune);
}

float fineSemiFactor(float value)
{
    const double noteDiff = std::pow(2.0, 1.0 / 12.0);
    const double tune = static_cast<double>(value) - 0.5;
    const double notes = (tune > 0) ? noteDiff : 1.0 / noteDiff;
    if (tune > 0)
    {
        return static_cast<float>(1.0 + (notes - 1.0) * tune);
    }
    return static_cast<float>(1.0 - (1.0 - notes) * -tune);
}

float interpRead(const float* wt, float wtp)
{
    const int i = static_cast<int>(wtp);
    const float frac = wtp - static_cast<float>(i);
    if (wtp >= kWaveMask)
    {
        return wt[i] + (wt[0] - wt[i]) * frac;
    }
    return wt[i] + (wt[i + 1] - wt[i]) * frac;
}

} // namespace

ArpDco::ArpDco() = default;

void ArpDco::setTune(float value)
{
    tune_ = tuneFactor(clamp01(value), 7);
}
void ArpDco::setFineSemitone(float value)
{
    fineSemi_ = fineSemiFactor(clamp01(value));
}

void ArpDco::render(const float* pitch, const float* pwmMod, const float* syncIn, bool syncOn, float* rampOut,
                    float* squareOut, int frames)
{
    renderAll(pitch, pwmMod, syncIn, syncOn, rampOut, squareOut, nullptr, nullptr, frames);
}

void ArpDco::renderAll(const float* pitch, const float* pwmMod, const float* syncIn, bool syncOn, float* rampOut,
                       float* squareOut, float* sineOut, float* triOut, int frames)
{
    if (frames <= 0 || !pitch)
    {
        return;
    }
    const float transp = transpose_ * tune_ * fineSemi_;
    const float gain = gain_;

    // Ramp table: static bloramp, or regenerated BLO_SAW at high
    // notes (arpdco.c operate() bristolBLOcheck branch; step uses
    // the block's first pitch, voice->dFreq * transp).
    const double freq0 = pitchToFreq(pitch[0]);
    const float step0 = static_cast<float>(kWaveSize * freq0 / sampleRate_ * transp);
    const float* ramp = blo_.ramp();
    const float* tri = blo_.tri();
    if (bristolblo::BloTables::check(step0))
    {
        std::memset(rampBlo_, 0, sizeof(rampBlo_));
        std::memset(triBlo_, 0, sizeof(triBlo_));
        blo_.generate(step0, rampBlo_, bristolblo::kSaw);
        // arpdco.c passes voice->cFreq*transp (Hz, not step) here.
        blo_.generate((float) (freq0 * transp), triBlo_, bristolblo::kTri);
        ramp = rampBlo_;
        tri = triBlo_;
    }
    const float* sine = blo_.sine();

    // Sync points (genSyncPoints) when sync flag + buffer present.
    const float* sb = nullptr;
    if (syncOn && sync_ && syncIn)
    {
        float lsv = lsv_;
        const int n = std::min(frames, 8192);
        for (int i = 0; i < n; ++i)
        {
            const float cur = syncIn[i];
            syncBuf_[i] = (lsv < 0.0f && cur >= 0.0f) ? lsv / (lsv - cur) : 0.0f;
            lsv = cur;
        }
        lsv_ = lsv;
        sb = syncBuf_;
    }

    float wtp = phase_;
    float ssg = ssg_ >= 0.0f ? gain : -gain;

    for (int n = 0; n < frames; ++n)
    {
        if (rampOut)
        {
            rampOut[n] = interpRead(ramp, wtp) * gain * kOutScale;
        }
        if (sineOut)
        {
            sineOut[n] = interpRead(sine, wtp) * gain * kOutScale;
        }
        if (triOut)
        {
            triOut[n] = interpRead(tri, wtp) * gain * kOutScale;
        }

        if (squareOut)
        {
            float off = width_ + (pwmMod ? pwmMod[n] : 0.0f);
            if (off < kPwMin)
            {
                off = kPwMin;
            }
            else if (off > kPwMax)
            {
                off = kPwMax;
            }
            float wtpSqr = wtp + off;
            if (wtpSqr > kWaveMask)
            {
                wtpSqr -= kWaveSize;
            }
            squareOut[n] = (interpRead(ramp, wtp) - interpRead(ramp, wtpSqr)) * ssg * kOutScale;
        }

        if (sb && n < 8192 && sb[n] != 0.0f)
        {
            // Sync point: phase to crossing fraction, sign flips,
            // sample not advanced (arpdco.c continue).
            wtp = sb[n];
            ssg = -ssg;
            continue;
        }

        const double freq = pitchToFreq(pitch[n]);
        const float step = static_cast<float>(kWaveSize * freq / sampleRate_ * transp);
        wtp = std::fmod(wtp + step, (float) kWaveSize);
        if (wtp < 0.0f)
        {
            wtp += kWaveSize;
        }
    }

    phase_ = wtp;
    ssg_ = ssg >= 0.0f ? 1.0f : -1.0f;
}

} // namespace arpdco
