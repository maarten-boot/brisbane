/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <array>
#include <cmath>

// Global stereo Bristol Dimension chorus (vibrachorus).
//
// Operate math follows Bristol 0.60.11 dimensionD.c: one stereo effect
// after all voices are summed (Bristol effect[0]), internal sine scan
// through a 4096-sample history, linear interpolation, cross-ramped
// left/right wet gains, and feedback into the history. Parameters are
// set from bristolpoly6.c poly6Controller() operator 100: the
// Chorus-Mode knob (stepped 0..3) gives v = 0.1 + mode/3*0.9, then
// speed = (0.1 + v*v*8) * 1024 / samplerate, depth = scan = v * 0.2;
// the Chorus-Depth knob is the dimensionD gain directly.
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

    // poly6Controller operator 100, verbatim formula.
    void setPolysix(int chorusMode, float chorusDepth)
    {
        const float mode = chorusMode < 0 ? 0.0f : (chorusMode > 3 ? 3.0f : (float) chorusMode);
        const float v = 0.1f + mode / 3.0f * 0.9f;
        speed_ = (0.1f + v * v * 8.0f) * 1024.0f / (float) sampleRate_;
        depth_ = v * 0.2f;
        scan_ = v * 0.2f;
        gain_ = chorusDepth < 0.0f ? 0.0f : (chorusDepth > 1.0f ? 1.0f : chorusDepth);
    }

    // poly800Controller operator 100: effect param float_vals are
    // set directly (dimensionD param() conversion bypassed):
    // speed = DE58, depth = DE68, scan = DE78, gain = param 47
    // when Chorus On/Off (48) is on, else 0 (p800chorus).
    void setPoly800(float speed, float depth, float scan, float gain)
    {
        speed_ = speed;
        depth_ = depth;
        scan_ = scan;
        gain_ = gain < 0.0f ? 0.0f : (gain > 1.0f ? 1.0f : gain);
    }

    // in: mono dry sum. outL/outR: stereo result.
    void process(const float* in, float* outL, float* outR, int frames)
    {
        if (frames <= 0 || in == nullptr || outL == nullptr || outR == nullptr)
        {
            return;
        }

        // dimensionD always runs in Bristol (effect[0]); at gain 0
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
