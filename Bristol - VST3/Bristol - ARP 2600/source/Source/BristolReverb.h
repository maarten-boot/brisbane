// BristolReverb.h — Bristol reverb operator (bristol/reverb.c,
// palette 22, effect[0] of the ARP 2600) ported verbatim:
// 6 delay lines (primes 2999/2331/1893/1097/1051/337, lengths
// primes[j] * (int)(k_j * delay), k = 11/13/7/19/23/29),
// 4 primary lines with feedback, 2 output lines with crossover.
// Panel dispatch: controller 99, operators 0..5 = delay,
// feedback, crossover, wet, FX Return Left (param 4 = RIGHT),
// FX Return Right (param 5 = LEFT). Changing delay re-inits
// the line lengths/pointers (int_val flag in arp2600Controller)
// without clearing history. Reset defaults (reverb reset()):
// delay 0.3, feedback 0.6, crossover 0.5, wet 0.5, L/R 1.
// Guards (host protection only): line length clamped to
// [1, DMAX] (Bristol overruns into the next line at delay 1
// and divides by a zero length at delay 0).

#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

class BristolReverb {
public:
    void prepare(double /*sampleRate*/)
    {
        history_.assign((size_t) kDmax * kLines, 0.0f);
        needInit_ = true;
    }

    void reset()
    {
        std::fill(history_.begin(), history_.end(), 0.0f);
        needInit_ = true;
    }

    // Panel values 0..1 (devices 52/53 are the return gains).
    void setParams(float delay, float feedback, float crossover,
                   float wet, float returnLeft, float returnRight)
    {
        auto c01 = [](float v) {
            return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
        };
        delay = c01(delay);
        if (std::abs(delay - delay_) > 1.0e-6f)
            needInit_ = true;
        delay_ = delay;
        feedback_ = c01(feedback);
        crossover_ = c01(crossover);
        wet_ = c01(wet);
        rgain_ = c01(returnLeft);  // param 4 (RIGHT) <- device 52
        lgain_ = c01(returnRight); // param 5 (LEFT)  <- device 53
    }

    // In-place stereo, reverb.c operate(): source is the left
    // buffer, dest = left (rgain), dest2 = right (lgain).
    void process(float* left, float* right, int frames)
    {
        if (history_.empty())
            prepare(44100.0);
        if (needInit_)
        {
            needInit_ = false;
            static const int primes[kLines] =
                {2999, 2331, 1893, 1097, 1051, 337};
            static const int k[kLines] = {11, 13, 7, 19, 23, 29};
            for (int j = 0; j < kLines; ++j)
            {
                start_[j] = lptr_[j] = j * kDmax;
                int len = primes[j] * (int) ((float) k[j] * delay_);
                len = std::max(1, std::min(kDmax, len));
                end_[j] = start_[j] + len;
            }
        }
        const float feedback = feedback_ * 0.5f;
        const float crossover = crossover_ * 0.5f;
        for (int i = 0; i < frames; ++i)
        {
            const float source = left[i];
            float linedata = 0.0f;
            const float wet = (history_[(size_t) lptr_[4]]
                               + history_[(size_t) lptr_[5]]) * 0.5f;
            for (int j = 0; j < 4; ++j)
            {
                linedata += history_[(size_t) lptr_[j]];
                history_[(size_t) lptr_[j]] =
                    source * wet_
                    + (wet + history_[(size_t) lptr_[j]]) * feedback;
                if (++lptr_[j] >= end_[j])
                    lptr_[j] = start_[j];
            }
            right[i] = right[i] * 0.5f
                       + (history_[(size_t) lptr_[5]]
                          - linedata * 0.25f) * lgain_;
            left[i] = left[i] * 0.5f
                      + (history_[(size_t) lptr_[4]]
                         - linedata * 0.25f) * rgain_;
            history_[(size_t) lptr_[5]] = linedata * 0.25f
                                          - wet * crossover;
            if (++lptr_[5] >= end_[5])
                lptr_[5] = start_[5];
            history_[(size_t) lptr_[4]] = linedata * 0.25f
                                          - wet * crossover;
            if (++lptr_[4] >= end_[4])
                lptr_[4] = start_[4];
        }
    }

private:
    static constexpr int kDmax = 32768; // DMAX
    static constexpr int kLines = 6;    // DLINES
    std::vector<float> history_;
    int start_[kLines] = {};
    int end_[kLines] = {};
    int lptr_[kLines] = {};
    bool needInit_ = true;
    float delay_ = 0.3f, feedback_ = 0.6f, crossover_ = 0.5f;
    float wet_ = 0.5f, lgain_ = 1.0f, rgain_ = 1.0f;
};
