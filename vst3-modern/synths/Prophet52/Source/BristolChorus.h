/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <array>
#include <cmath>

// Global stereo Bristol Dimension chorus (Prophet-52 effect[0]).
//
// Bristol Prophet-52 (bristolprophet52.c) is the Prophet voice plus
// one effect: initSoundAlgo(12, 0, ...) = chorusinit, the stereo
// dimensionD.c operator. Operate math below follows dimensionD.c
// verbatim: mono input summed from all voices, 4096-sample history
// (HISTSIZE, vibrachorus.h), sine scan table (sin+1, 1024 entries)
// through the history at the given depth, linear interpolation,
// cross-ramped left/right wet gains (cg), and feedback of the wet
// sample into the history (value * gain * 0.5). There is no bypass
// in Bristol: the effect is always in the chain, and with Gain at
// zero the output is source * 1.5 on both channels (dimensionD
// dry coefficient 1.5 - gain).
//
// Panel knobs reach the operator through prophetController
// (bristolprophet.c, "The following are from the Prophet52 only"):
//   Chorus-Phase (126,30) -> param[0] SPEED
//       = (0.1 + value^2 * 20) * 1024 / samplerate
//   Chorus-Depth (126,31) -> param[1] DEPTH = value^2
//       (operate: depth = param[1] * 1024 samples)
//   Chorus-Speed (126,32) -> param[2] SCAN = value^2
//       (operate: scan = param[2] * 0.0005 * gain; this is the
//        stereo cross-ramp rate, despite the panel label)
//   Chorus-Gain  (126,33) -> param[3] GAIN = value^2
//       (operate: gain = param[3] * 1.5)
// The label/operator mismatch (Speed knob = scan, Phase knob =
// speed) is Bristol's own dispatch, kept verbatim.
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

    // Panel knob values 0..1 (devices 47..50).
    void setParams(float speedKnob, float depthKnob, float phaseKnob, float gainKnob)
    {
        speed_ = (0.1f + phaseKnob * phaseKnob * 20.0f) * 1024.0f / (float) sampleRate_;
        depth_ = depthKnob * depthKnob * 1024.0f;
        scanParam_ = speedKnob * speedKnob;
        gain_ = gainKnob * gainKnob * 1.5f;
    }

    // in: mono dry sum. outL/outR: stereo result (may alias in
    // only via separate buffers; caller uses distinct buffers).
    void process(const float* in, float* outL, float* outR, int frames)
    {
        if (frames <= 0 || in == nullptr || outL == nullptr || outR == nullptr)
        {
            return;
        }

        const float scan = scanParam_ * 0.0005f * gain_;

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
                if ((cg_ += scan) > gain_)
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
                outR[i] = source * (1.5f - gain_) + value * gain_;
                outL[i] = source * (1.5f - gain_) + value * gain_;
            }
            else
            {
                outR[i] = source * (1.5f - gain_) + value * (gain_ - cg_);
                outL[i] = source * (1.5f - gain_) + value * cg_;
            }

            history_[(size_t) histIn_] += value * gain_ * 0.5f;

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

            if ((scanRead_ += speed_) >= 1024.0f)
            {
                scanRead_ -= 1024.0f;
            }
            const int scanIndex = ((int) scanRead_) & 1023;
            const float sine = std::sin((float) scanIndex * 6.28318530718f / 1024.0f) + 1.0f;
            scanPos_ = sine * depth_;
        }
    }

private:
    static constexpr int kHistorySize = 4096; // HISTSIZE
    std::array<float, kHistorySize> history_{};
    int histIn_ = 0;
    float histOut_ = 0.0f;
    float scanRead_ = 0.0f;
    float scanPos_ = 0.0f;
    float cg_ = 0.0f;
    int cgDir_ = 0;
    float speed_ = 0.0f;
    float depth_ = 0.0f;
    float scanParam_ = 0.0f;
    float gain_ = 0.0f;
    double sampleRate_ = 44100.0;
};
