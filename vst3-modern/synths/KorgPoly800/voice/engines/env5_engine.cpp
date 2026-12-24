/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// env5_engine.cpp — see env5_engine.h; stage math verbatim from
// env5stage.c operate().
#include "env5_engine.h"

namespace env5 {

float Env5::rate(float v) const
{
    float r = v * v;
    if (r == 0.0f)
    {
        r = 1.0f / (16384.0f * 16384.0f);
    }
    r = 1.0f / (r * (float) sampleRate_ * 10.0f);
    return r > 0.5f ? 0.5f : r;
}

void Env5::setDeg(float attack, float decay, float breakLevel, float slope, float sustain, float release)
{
    rate_[0] = rate(attack);
    rate_[1] = rate(decay);
    level_[2] = breakLevel;
    rate_[2] = rate(slope);
    level_[3] = sustain;
    rate_[3] = rate(release);
}

void Env5::render(bool keyOn, bool reOn, bool keyOff, float velocity, float* out, int frames)
{
    if (keyOff)
    {
        state_ = 4; // RELEASE_STAGE
    }
    const float gain = velocityOn_ ? gain_ * velocity : gain_;
    if (reOn)
    {
        if (retrigger_)
        {
            if (rezero_)
            {
                current_ = level_[0];
            }
            state_ = 0;
        }
    }
    else if (keyOn)
    {
        cgain_ = gain;
        current_ = level_[0];
        state_ = 0;
    }
    for (int i = 0; i < frames; ++i)
    {
        switch (state_)
        {
            case 0:
            case 1:
            case 2:
            case 4:
            {
                const int s = state_ == 4 ? 3 : state_;
                const float target = level_[s + 1];
                if (current_ > target)
                {
                    if ((out[i] = (current_ -= rate_[s])) < target)
                    {
                        state_++;
                    }
                }
                else
                {
                    if ((out[i] = (current_ += rate_[s])) >= target)
                    {
                        state_++;
                    }
                }
                break;
            }
            case 3: // sustain
                if (current_ > level_[3])
                {
                    if ((out[i] = (current_ -= rate_[2])) < level_[3])
                    {
                        current_ = level_[3];
                    }
                }
                else if (current_ < level_[3])
                {
                    if ((out[i] = (current_ += rate_[2])) >= level_[3])
                    {
                        current_ = level_[3];
                    }
                }
                else
                {
                    out[i] = current_;
                }
                break;
            default:
                out[i] = level_[4];
                break;
        }
        if (cgain_ > gain)
        {
            if ((cgain_ -= 0.067f) < gain)
            {
                cgain_ = gain;
            }
        }
        else if (cgain_ < gain)
        {
            if ((cgain_ += 0.067f) > gain)
            {
                cgain_ = gain;
            }
        }
        out[i] *= cgain_;
    }
}

} // namespace env5
