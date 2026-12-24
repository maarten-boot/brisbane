/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// cs80_envelope_engine.cpp — CS-80 envelope engine.
// Port of bristol-0.60.11/bristol/cs80env.c (GPL v3).
// See cs80_envelope_engine.h for the map of Bristol functions — and for
// the one deliberate fix (attack += rate changed to *= rate).

#include "cs80_envelope_engine.h"

namespace cs80 {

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

// gainTable[i].rate (midihandlers.c initFrequencyTable):
//   12^(16383 / (i * 10 * sr)), BRISTOL_RAMP_RATE = 10.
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

} // namespace

Cs80Envelope::Cs80Envelope()
{
    setAttack(0.1f);
    setDecay(0.1f);
    setRelease(0.1f);
}

void Cs80Envelope::setSampleRate(double sampleRate)
{
    if (sampleRate > 0.0)
    {
        sampleRate_ = sampleRate;
        setAttack(attackRaw_);
        setDecay(decayRaw_);
        setRelease(releaseRaw_);
    }
}

void Cs80Envelope::setInitialLevel(float value)
{
    il_ = clamp01(value);
}
void Cs80Envelope::setAttackLevel(float value)
{
    al_ = clamp01(value);
}

// cs80env.c param() case 2 stores the raw value; operate() looks up
// gainTable[16383 * param2].rate, where param2 = 5/(value*sr).
// (param() itself stores 5/(value*sr) for cases 2,3,4 — the Attack
// lookup then multiplies by 16383 again. Ported as written, with the
// index clamped to the table size; see the header.)
void Cs80Envelope::setAttack(float value)
{
    attackRaw_ = clamp01(value);
    float v = attackRaw_;
    if (v <= 0.0f)
    {
        v = 1.0f / 16384.0f;
    }
    const float param = 5.0f / (v * static_cast<float>(sampleRate_));
    int idx = static_cast<int>(16383.0f * param);
    if (idx < 1)
    {
        idx = 1;
    }
    if (idx > 16383)
    {
        idx = 16383; // original reads out of bounds here
    }
    attackRate_ = gainTableRate(idx, sampleRate_);
    if (attackRate_ == 0.0f)
    {
        attackRate_ = 1.0f / 16384.0f;
    }
}

// cs80env.c param() cases 3, 4: linear step 5/(value*sr) per sample.
void Cs80Envelope::setDecay(float value)
{
    decayRaw_ = clamp01(value);
    float v = decayRaw_;
    if (v <= 0.0f)
    {
        v = 1.0f / 16384.0f;
    }
    decayStep_ = 5.0f / (v * static_cast<float>(sampleRate_));
}

void Cs80Envelope::setRelease(float value)
{
    releaseRaw_ = clamp01(value);
    float v = releaseRaw_;
    if (v <= 0.0f)
    {
        v = 1.0f / 16384.0f;
    }
    releaseStep_ = 5.0f / (v * static_cast<float>(sampleRate_));
}

void Cs80Envelope::reset()
{
    state_ = State::Done;
    cgain_ = 0.0f;
    gateOn_ = false;
}

// operate() — cs80env.c, rewritten per-sample (Bristol works on whole
// blocks with KEYON/KEYOFF flags; here the Gate CV carries the edges).
// Attack uses *= (see the header: the original += is a bug).
void Cs80Envelope::render(const float* gate, float* out, int frames)
{
    for (int n = 0; n < frames; ++n)
    {
        const bool on = gate && gate[n] > 0.5f;

        if (on && !gateOn_)
        {
            // KEYON: state = ATTACK, cgain = IL.
            gateOn_ = true;
            cgain_ = il_;
            state_ = State::Attack;
        }
        else if (!on && gateOn_)
        {
            // KEYOFF: state = RELEASE.
            gateOn_ = false;
            state_ = State::Release;
        }

        float s = 0.0f;
        switch (state_)
        {
            case State::Attack:
                // Ramp toward AL (up or down), then DECAY.
                if (cgain_ < al_)
                {
                    cgain_ *= attackRate_;
                    if (cgain_ >= al_)
                    {
                        state_ = State::Decay;
                    }
                }
                else if (cgain_ > al_)
                {
                    cgain_ /= attackRate_;
                    if (cgain_ <= al_)
                    {
                        state_ = State::Decay;
                    }
                }
                else
                {
                    state_ = State::Decay;
                }
                s = cgain_;
                break;
            case State::Decay:
                // Ramp toward IL (up or down), then SUSTAIN.
                if (cgain_ > il_)
                {
                    cgain_ -= decayStep_;
                    if (cgain_ <= il_)
                    {
                        state_ = State::Sustain;
                    }
                }
                else if (cgain_ < il_)
                {
                    cgain_ += decayStep_;
                    if (cgain_ >= il_)
                    {
                        state_ = State::Sustain;
                    }
                }
                else
                {
                    state_ = State::Sustain;
                }
                s = cgain_;
                break;
            case State::Sustain:
                cgain_ = il_;
                s = il_;
                break;
            case State::Release:
                cgain_ -= releaseStep_;
                if (cgain_ <= 0.0f)
                {
                    cgain_ = 0.0f;
                    state_ = State::Done;
                }
                s = cgain_;
                break;
            case State::Done:
                s = 0.0f;
                break;
        }
        out[n] = s;
    }
}

} // namespace cs80
