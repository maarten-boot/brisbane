/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// bassmaker_voice.cpp — see bassmaker_voice.h. Fixed bass
// patch (panel has no synth knobs): saw 0.55 + square 0.30 +
// sub square 0.45, SVF lowpass base 160 Hz, env amount
// ~2.6 octaves, resonance 0.55, amp ADSR 3ms/0.22s/0.55/
// 0.09s, filter env decay 0.16s. Bristol operator laws:
// envelope.c exponential segments, filter.c Chamberlain SVF,
// dco.c polyBLEP saw/square.
#include "bassmaker_voice.h"
#include <algorithm>
#include <cmath>

namespace {
double polyBlep(double phase, double dt)
{
    if (phase < dt)
    {
        double t = phase / dt;
        return t + t - t * t - 1.0;
    }
    if (phase > 1.0 - dt)
    {
        double t = (phase - 1.0) / dt;
        return t * t + t + t + 1.0;
    }
    return 0.0;
}
// One exponential envelope segment step toward target with
// Bristol envelope.c time law (seconds -> per-sample coeff).
float envStep(float level, float target, double seconds, double sr)
{
    if (seconds <= 0.0)
    {
        return target;
    }
    const double coeff = 1.0 - std::exp(-1.0 / (seconds * sr));
    return level + (float) ((target - level) * coeff);
}
} // namespace

void BassMakerVoice::render(const float* gate, const float* trigger, const float* pitch, int frames, float* out)
{
    const float vel = std::clamp(params_.velocity, 0.0f, 1.0f);
    const float cont = std::clamp(params_.cont, 0.0f, 1.0f);
    for (int i = 0; i < frames; ++i)
    {
        const bool g = gate[i] > 0.5f;
        if (trigger[i] > 0.5f || (g && !gate_))
        {
            ampStage_ = 1;
            filtStage_ = 1;
        }
        else if (!g && gate_)
        {
            if (ampStage_ != 0)
            {
                ampStage_ = 4;
            }
            if (filtStage_ != 0)
            {
                filtStage_ = 4;
            }
        }
        gate_ = g;

        // Amp envelope (Bristol laws: a=0.017 -> ~3ms attack
        // via 10*a^2, d=0.28 -> 10*d^3 = 0.22s decay).
        switch (ampStage_)
        {
            case 1:
                ampLevel_ = envStep(ampLevel_, 1.0f, 0.003, sampleRate_);
                if (ampLevel_ > 0.99f)
                {
                    ampLevel_ = 1.0f;
                    ampStage_ = 2;
                }
                break;
            case 2:
                ampLevel_ = envStep(ampLevel_, 0.55f, 0.22, sampleRate_);
                if (std::abs(ampLevel_ - 0.55f) < 0.002f)
                {
                    ampStage_ = 3;
                }
                break;
            case 3:
                ampLevel_ = 0.55f;
                break;
            case 4:
                ampLevel_ = envStep(ampLevel_, 0.0f, 0.03, sampleRate_);
                if (ampLevel_ < 0.001f)
                {
                    ampLevel_ = 0.0f;
                    ampStage_ = 0;
                }
                break;
            default:
                ampLevel_ = 0.0f;
                break;
        }
        // Filter envelope: fast attack, decay to 0.25 sustain.
        switch (filtStage_)
        {
            case 1:
                filtLevel_ = envStep(filtLevel_, 1.0f, 0.002, sampleRate_);
                if (filtLevel_ > 0.99f)
                {
                    filtLevel_ = 1.0f;
                    filtStage_ = 2;
                }
                break;
            case 2:
                filtLevel_ = envStep(filtLevel_, 0.25f, 0.16, sampleRate_);
                if (std::abs(filtLevel_ - 0.25f) < 0.002f)
                {
                    filtStage_ = 3;
                }
                break;
            case 3:
                filtLevel_ = 0.25f;
                break;
            case 4:
                filtLevel_ = envStep(filtLevel_, 0.0f, 0.03, sampleRate_);
                if (filtLevel_ < 0.001f)
                {
                    filtLevel_ = 0.0f;
                    filtStage_ = 0;
                }
                break;
            default:
                filtLevel_ = 0.0f;
                break;
        }

        const double freq = bristolvoice::pitchToFreq(pitch[i]);
        const double dt = freq / sampleRate_;
        phase_ += dt;
        if (phase_ >= 1.0)
        {
            phase_ -= std::floor(phase_);
        }
        subPhase_ += dt * 0.5;
        if (subPhase_ >= 1.0)
        {
            subPhase_ -= std::floor(subPhase_);
        }

        double saw = 2.0 * phase_ - 1.0 - polyBlep(phase_, dt);
        double square = (phase_ < 0.5 ? 1.0 : -1.0) + polyBlep(phase_, dt) - polyBlep(std::fmod(phase_ + 0.5, 1.0), dt);
        double sub = subPhase_ < 0.5 ? 1.0 : -1.0;
        double osc = 0.55 * saw + 0.30 * square + 0.45 * sub;

        // Cutoff: base + filter env (accented by velocity) +
        // CONT amount + mod wheel, exponential law.
        const double octaves =
            2.6 * filtLevel_ * (0.35 + 0.65 * vel) + 2.0 * params_.contCutoff * (cont - 0.5) + 1.5 * params_.modWheel;
        double cutoff = 160.0 * std::pow(2.0, octaves);
        cutoff = std::clamp(cutoff, 40.0, sampleRate_ * 0.42);

        // Bristol filter.c Chamberlain SVF (type 0 lowpass),
        // resonance 0.55 -> damping, tanh drive for the
        // Bristol ladder-ish saturation.
        const double f = 2.0 * std::sin(3.14159265358979 * cutoff / sampleRate_);
        const double damp = 2.0 * (1.0 - 0.55);
        double in = std::tanh(osc * 1.4);
        double low = svfLow_ + f * svfBand_;
        double high = in - low - damp * svfBand_;
        double band = f * high + svfBand_;
        svfLow_ = (float) low;
        svfBand_ = (float) band;

        out[i] = (float) (low * ampLevel_ * (0.25 + 0.75 * vel) * 0.9);
    }
}
