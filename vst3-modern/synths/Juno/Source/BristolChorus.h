/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <array>
#include <cmath>

// Global stereo Bristol Dimension chorus.
//
// Operate math follows Bristol 0.60.11 dimensionD.c: one stereo effect
// after all voices are summed (Bristol effect[0]), internal sine scan
// through a 4096-sample history, linear interpolation, cross-ramped
// left/right wet gains, and feedback into the history. Juno mode values
// are the table from bristoljuno.c junoController() operator 100,
// indexed by Brighton chorus button bits (I=1, II=2, III=4).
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

    void setMode(int mode) { mode_ = mode < 0 ? 0 : (mode > 7 ? 7 : mode); }

    int mode() const { return mode_; }

    // in: mono dry sum. outL/outR: stereo result.
    void process(const float* in, float* outL, float* outR, int frames)
    {
        if (frames <= 0 || in == nullptr || outL == nullptr || outR == nullptr)
        {
            return;
        }

        if (mode_ == 0)
        {
            for (int i = 0; i < frames; ++i)
            {
                const float v = in[i];
                outL[i] = v;
                outR[i] = v;
            }
            return;
        }

        // bristoljuno.c operator 100: [speed, depth, scan, gain]
        static constexpr float kPresets[8][4] = {
            {0.2f, 0.2f, 0.2f, 0.0f},      {0.005f, 0.0168f, 0.02f, 0.65f}, {0.008f, 0.016f, 0.070f, 0.65f},
            {0.015f, 0.015f, 0.2f, 0.65f}, {0.030f, 0.014f, 0.3f, 0.65f},   {0.1f, 0.013f, 0.4f, 0.65f},
            {0.02f, 0.012f, 0.5f, 0.75f},  {0.333f, 0.011f, 0.62f, 0.75f},
        };
        const float speed = kPresets[mode_][0];
        const float depth = kPresets[mode_][1] * 1024.0f;
        const float gain = kPresets[mode_][3] * 1.5f;
        const float scan = kPresets[mode_][2] * 0.0005f * gain;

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
    int mode_ = 0;
    double sampleRate_ = 44100.0;
};
