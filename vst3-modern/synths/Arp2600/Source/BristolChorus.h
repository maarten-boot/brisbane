/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <array>
#include <cmath>

// Dimension chorus (sound 13 of the ARP 2600, operateArp2600Postops).
//
// Operate math follows Bristol 0.60.11 dimensionD.c: stereo effect
// on the MIX_FX feed, internal sine scan through a 4096-sample
// history, linear interpolation, cross-ramped left/right wet
// gains, and feedback into the history. Panel devices 54..57
// dispatch controller 13 operators 0..3 (speed/depth/scan/gain)
// directly into dimensionD param().
class BristolChorus
{
public:
    void prepare(double sampleRate)
    {
        sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        reset();
    }

    void reset()
    {
        history_.fill(0.0f);
        histIn_ = 0;
        histOut_ = 0.0f;
        scanRead_ = 0.0f;
        scanPos_ = 0.0f;
        cg_ = 0.0f;
        cgDir_ = 0;
    }

    // ARP 2600: dimensionD params dispatched directly from the
    // panel (controller 13, operators 0..3 = speed/depth/scan/
    // gain, dimensionD.c param()): speed = (0.1 + v*20) * 1024
    // / samplerate, depth/scan/gain stored raw.
    void setDimension(float speed, float depth, float scan, float gain)
    {
        auto c01 = [](float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); };
        speed_ = (0.1f + c01(speed) * 20.0f) * 1024.0f / (float) sampleRate_;
        depth_ = c01(depth);
        scan_ = c01(scan);
        gain_ = c01(gain);
    }

    // in: mono dry sum. outL/outR: stereo result.
    void process(const float* in, float* outL, float* outR, int frames)
    {
        if (frames <= 0 || in == nullptr || outL == nullptr || outR == nullptr)
        {
            return;
        }

        // dimensionD always runs in Bristol postops; at gain 0
        // the dry term is source * 1.5, kept verbatim.
        const float speed = speed_;
        const float depth = depth_ * 1024.0f;
        const float gain = gain_ * 1.5f;
        const float scan = scan_ * 0.0005f * gain;

        for (int i = 0; i < frames; ++i)
        {
            const float source = in[i];
            history_[(size_t) histIn_] = source;

            const int outIndex = (int) histOut_;
            const float frac = histOut_ - (float) outIndex;
            const float next = (outIndex + 1 >= kHistorySize) ? history_[0] : history_[(size_t) (outIndex + 1)];
            const float value = history_[(size_t) outIndex] + (next - history_[(size_t) outIndex]) * frac;

            if (cgDir_ == 0)
            {
                if ((cg_ += scan) > gain)
                {
                    cgDir_ = 1;
                }
            }
            else
            {
                if ((cg_ -= scan) < 0.0f)
                {
                    cgDir_ = 0;
                }
            }

            if (scan == 0.0f)
            {
                outR[i] = source * (1.5f - gain) + value * gain;
                outL[i] = source * (1.5f - gain) + value * gain;
            }
            else
            {
                outR[i] = source * (1.5f - gain) + value * (gain - cg_);
                outL[i] = source * (1.5f - gain) + value * cg_;
            }

            history_[(size_t) histIn_] += value * gain * 0.5f;

            if (++histIn_ >= kHistorySize)
            {
                histIn_ = 0;
            }

            histOut_ = (float) histIn_ - scanPos_;
            while (histOut_ < 0.0f)
            {
                histOut_ += (float) kHistorySize;
            }
            while (histOut_ >= (float) kHistorySize)
            {
                histOut_ -= (float) kHistorySize;
            }

            if ((scanRead_ += speed) >= 1024.0f)
            {
                scanRead_ -= 1024.0f;
            }
            const int scanIndex = ((int) scanRead_) & 1023;
            const float sine = std::sin((float) scanIndex * 6.28318530718f / 1024.0f) + 1.0f;
            scanPos_ = sine * depth;
        }
    }

private:
    static constexpr int kHistorySize = 4096;
    std::array<float, kHistorySize> history_{};
    int histIn_ = 0;
    float histOut_ = 0.0f;
    float scanRead_ = 0.0f;
    float scanPos_ = 0.0f;
    float cg_ = 0.0f;
    int cgDir_ = 0;
    float speed_ = 0.0f, depth_ = 0.0f, scan_ = 0.0f, gain_ = 0.0f;
    double sampleRate_ = 44100.0;
};
