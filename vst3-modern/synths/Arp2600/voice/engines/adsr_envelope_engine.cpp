/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// adsr_envelope_engine.cpp — ADSR envelope engine.
// Port of bristol-0.60.11/bristol/envelope.c (GPL v3).
// See adsr_envelope_engine.h for the map of Bristol functions to this code.

#include "adsr_envelope_engine.h"

namespace adsr {

namespace {

float clamp01(float v)
{
    if (v < 0.0f)
    {
        return 0.0f;
    }
    if (v > 1.0f)
    {
        return 1.0f;
    }
    return v;
}

// gainTable[i].rate, built in midihandlers.c initFrequencyTable():
//   gainTable[i].rate = 12^(1 / (i * BRISTOL_RAMP_RATE * sr / 16383))
//                     = 12^(16383 / (i * 10 * sr))
float gainTableRate(int i, double sr)
{
    if (i < 1)
    {
        i = 1;
    }
    if (i > 16383)
    {
        i = 16383;
    }
    return std::pow(12.0f, static_cast<float>(16383.0 / (i * 10.0 * sr)));
}

// Decay / release multiplier (envelope.c param() cases 1 and 3):
//   1 / 13^(1 / (2 + value^3 * samplerate * duration)), duration = 10.
float decayReleaseRate(float value, double sr)
{
    const float v = clamp01(value);
    return 1.0f / std::pow(13.0f, 1.0f / (2.0f + v * v * v * static_cast<float>(sr) * 10.0f));
}

} // namespace

AdsrEnvelope::AdsrEnvelope()
{
    setAttack(0.1f);
    setDecay(0.3f);
    setSustain(0.7f);
    setRelease(0.3f);
}

void AdsrEnvelope::setSampleRate(double sampleRate)
{
    if (sampleRate > 0.0)
    {
        sampleRate_ = sampleRate;
        recomputeAttack();
        decayRate_ = decayReleaseRate(decay_, sampleRate_);
        releaseRate_ = decayReleaseRate(release_, sampleRate_);
    }
}

void AdsrEnvelope::recomputeAttack()
{
    if (linear_)
    {
        // envelope.c operate(), LINEAR_ATTACK branch:
        //   attack = 12 / (sr*0.0005 + duration*sr*a^3), duration = 10.
        const float a = clamp01(attack_);
        attackStep_ = 12.0f / static_cast<float>(sampleRate_ * 0.0005 + 10.0 * sampleRate_ * a * a * a);
    }
    else
    {
        // envelope.c operate(): attack = gainTable[16383 * a^2].rate
        const float a = clamp01(attack_);
        const int idx = static_cast<int>(16383.0f * a * a);
        attackRate_ = gainTableRate(idx, sampleRate_);
    }
}

void AdsrEnvelope::setAttack(float value)
{
    attack_ = clamp01(value);
    recomputeAttack();
}
void AdsrEnvelope::setDecay(float value)
{
    decay_ = clamp01(value);
    decayRate_ = decayReleaseRate(decay_, sampleRate_);
}
void AdsrEnvelope::setSustain(float value)
{
    sustain_ = clamp01(value);
    sustainLevel_ = 1.0f + sustain_ * 12.0f;
}
void AdsrEnvelope::setRelease(float value)
{
    release_ = clamp01(value);
    releaseRate_ = decayReleaseRate(release_, sampleRate_);
}

void AdsrEnvelope::reset()
{
    state_ = State::Done;
    cgain_ = 1.0f;
    egain_ = 0.0f;
    gateOn_ = false;
    keyoffing_ = false;
}

// operate() — envelope.c, rewritten per-sample (Bristol works on whole
// blocks with KEYON/KEYOFF flags; here the Gate CV carries the edges).
void AdsrEnvelope::render(const float* gate, float* out, int frames)
{
    for (int n = 0; n < frames; ++n)
    {
        const bool on = gate && gate[n] > 0.5f;

        if (on && !gateOn_)
        {
            // KEYON (envelope.c): rezero if asked, or if cgain < 1.
            gateOn_ = true;
            keyoffing_ = false;
            if (rezero_ || cgain_ < 1.0f)
            {
                cgain_ = 1.0f;
            }
            state_ = State::Attack;
        }
        else if (!on && gateOn_)
        {
            // KEYOFF: conditional (param 7) holds the attack through.
            gateOn_ = false;
            keyoffing_ = true;
            if (!conditional_ || state_ != State::Attack)
            {
                state_ = State::Release;
                keyoffing_ = false;
            }
        }
        // KEYOFFING + conditional: release once the attack is over.
        if (keyoffing_ && state_ != State::Attack)
        {
            state_ = State::Release;
            keyoffing_ = false;
        }

        // egain slew toward gain, 0.01/sample (envelope.c operate()).
        if (egain_ < gain_)
        {
            egain_ += 0.01f;
            if (egain_ > gain_)
            {
                egain_ = gain_;
            }
        }
        else if (egain_ > gain_)
        {
            egain_ -= 0.01f;
            if (egain_ < gain_)
            {
                egain_ = gain_;
            }
        }

        float s = 0.0f;
        switch (state_)
        {
            case State::Attack:
                if (linear_)
                {
                    cgain_ += attackStep_;
                }
                else
                {
                    cgain_ *= attackRate_;
                }
                s = (cgain_ - 1.0f) * egain_ / 12.0f;
                if (cgain_ >= 12.0f)
                {
                    state_ = State::Decay;
                }
                break;
            case State::Decay:
                cgain_ *= decayRate_;
                s = (cgain_ - 1.0f) * egain_ / 12.0f;
                if (cgain_ <= sustainLevel_)
                {
                    state_ = State::Sustain;
                }
                break;
            case State::Sustain:
                cgain_ = sustainLevel_;
                s = (sustainLevel_ - 1.0f) * egain_ / 12.0f;
                break;
            case State::Release:
                cgain_ *= releaseRate_;
                if (cgain_ <= 1.0f)
                {
                    cgain_ = 1.0f;
                    state_ = State::Done;
                    s = 0.0f;
                }
                else
                {
                    s = (cgain_ - 1.0f) * egain_ / 12.0f;
                }
                break;
            case State::Done:
                s = 0.0f;
                break;
        }
        out[n] = s;
    }
}

} // namespace adsr
