/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// dx_engine.cpp — DX FM operator engine.
// Port of bristol-0.60.11/bristol/dxop.c + gainTable (midihandlers.c).
// See dx_engine.h for the map of Bristol functions to this code.

#include "dx_engine.h"
#include <cmath>

namespace dxop {

namespace {

float transposeFactor(int steps)
{
    switch (steps)
    {
        case 0:
            return 0.25f;
        case 1:
            return 0.50f;
        case 2:
            return 1.0f;
        case 3:
            return 2.0f;
        case 4:
            return 4.0f;
        case 5:
            return 8.0f;
        default:
            return 1.0f;
    }
}

// Fine-tune factor, dxop.c param() case 1 (shared with dco.c/junodco.c).
float tuneFactor(float value)
{
    const double noteDiff = std::pow(2.0, 1.0 / 12.0);
    const double tune = (static_cast<double>(value) - 0.5) * 2.0;
    double notes = 1.0;
    for (int i = 0; i < 7; ++i)
    {
        notes = (tune > 0) ? notes * noteDiff : notes / noteDiff;
    }
    if (tune > 0)
    {
        return static_cast<float>(1.0 + (notes - 1.0) * tune);
    }
    return static_cast<float>(1.0 - (1.0 - notes) * -tune);
}

} // namespace

DxOperator::DxOperator()
{
    for (int i = 0; i < kWaveSize; ++i)
    {
        wave_[i] = std::sin(2.0 * M_PI * i / kWaveSize) * kDpo;
    }
    buildGainTable();
    // Bristol reset defaults (dxop.c:105-121).
    attack_ = tableRate(100);
    decay_ = 1.0f / tableRate(1000);
    sustain_ = 1.0f + tableGain(13000) * kVpo;
    release_ = 1.0f / tableRate(1000);
}

void DxOperator::setSampleRate(double sampleRate)
{
    if (sampleRate > 0.0 && sampleRate != sampleRate_)
    {
        sampleRate_ = sampleRate;
        buildGainTable();
        // Re-derive the rate-based params from the stored pin values.
        setAttack(attackValue_);
        setAttack2(attack2Value_);
        setDecay(decayValue_);
        setRelease(releaseValue_);
        setGain(gainValue_);
    }
}

// gainTable build (midihandlers.c:694-724).
void DxOperator::buildGainTable()
{
    const double gainDiff = std::pow(16384.0, 1.0 / 16384.0);
    double accum = 1.0;
    gainTable_[0] = static_cast<float>((accum *= gainDiff) / 16384.0);
    for (int i = 1; i < kTableSize; ++i)
    {
        gainTable_[i] = static_cast<float>((accum *= gainDiff) / 16384.0 - gainTable_[0]);
    }
    gainTable_[0] = gainTable_[1];
    gainTable_[kTableSize - 1] = gainTable_[kTableSize - 2];

    for (int i = 1; i < kTableSize; ++i)
    {
        rateTable_[i] = std::pow(12.0f, static_cast<float>(1.0 / (i * kRampRate * sampleRate_ / (kTableSize - 1))));
    }
    rateTable_[0] = rateTable_[1];
}

void DxOperator::setTranspose(int steps)
{
    if (steps < 0)
    {
        steps = 0;
    }
    if (steps > 5)
    {
        steps = 5;
    }
    transpose_ = transposeFactor(steps);
}

void DxOperator::setTune(float value)
{
    if (value < 0.0f)
    {
        value = 0.0f;
    }
    if (value > 1.0f)
    {
        value = 1.0f;
    }
    tune_ = tuneFactor(value);
}

void DxOperator::setAttack(float value)
{
    value = clamp01f(value); // CLAMPED [0,1].
    attackValue_ = value;
    // dxop.c param() case 2: offset = value^2 * 16383 + 1.
    int offset = static_cast<int>(value * value * (kTableSize - 1)) + 1;
    if (offset >= kTableSize)
    {
        offset = kTableSize - 1;
    }
    attack_ = tableRate(offset);
}

void DxOperator::setDecay(float value)
{
    value = clamp01f(value); // CLAMPED [0,1].
    decayValue_ = value;
    // dxop.c param() case 3: offset = value * 16383 + 1.
    int offset = static_cast<int>(value * (kTableSize - 1)) + 1;
    if (offset >= kTableSize)
    {
        offset = kTableSize - 1;
    }
    decay_ = tableRate(offset);
}

void DxOperator::setSustain(float value)
{
    value = clamp01f(value);
    sustain_ = 1.0f + value * kVpo;
} // CLAMPED [0,1].

void DxOperator::setRelease(float value)
{
    value = clamp01f(value); // CLAMPED [0,1].
    releaseValue_ = value;
    // dxop.c param() case 5: release = 1 / gainTable[offset].rate.
    int offset = static_cast<int>(value * (kTableSize - 1)) + 1;
    if (offset >= kTableSize)
    {
        offset = kTableSize - 1;
    }
    release_ = 1.0f / tableRate(offset);
}

void DxOperator::setGain(float value)
{
    value = clamp01f(value); // CLAMPED [0,1].
    gainValue_ = value;
    // dxop.c param() case 6: gain = gainTable[offset].gain.
    int offset = static_cast<int>(value * (kTableSize - 1)) + 1;
    if (offset >= kTableSize)
    {
        offset = kTableSize - 1;
    }
    gainParam_ = tableGain(offset);
}

void DxOperator::setL1(float value)
{
    value = clamp01f(value);
    l1_ = value * kVpo;
} // CLAMPED [0,1].

void DxOperator::setAttack2(float value)
{
    value = clamp01f(value); // CLAMPED [0,1].
    attack2Value_ = value;
    int offset = static_cast<int>(value * value * (kTableSize - 1)) + 1;
    if (offset >= kTableSize)
    {
        offset = kTableSize - 1;
    }
    attack2_ = tableRate(offset);
}

void DxOperator::setL2(float value)
{
    value = clamp01f(value);
    l2_ = value * kVpo;
} // CLAMPED [0,1].

void DxOperator::noteOn()
{
    cgain_ = 1.0f;
    egain_ = 1.0f;
    phase_ = 0.0f;
    state_ = kAttack;
}

// One envelope step per sample. Equivalent to Bristol's per-state while
// loops (dxop.c operate(), STATE_* cases): same multiplies, same
// transitions, advanced one sample at a time.
void DxOperator::stepEnvelope(float targetGain)
{
    // egain smoothing (dxop.c: rampup, +-0.01/sample toward gain).
    if (egain_ < targetGain)
    {
        egain_ += 0.01f;
        if (egain_ > targetGain)
        {
            egain_ = targetGain;
        }
    }
    else if (egain_ > targetGain)
    {
        egain_ -= 0.01f;
        if (egain_ < targetGain)
        {
            egain_ = targetGain;
        }
    }

    // Compat mode (dxop.c operate()): L1 == 0 -> ADSR.
    float l1 = l1_, a2 = attack2_, l2 = l2_;
    if (l1 == 0.0f)
    {
        l1 = kVpo;
        a2 = decay_;
        l2 = sustain_;
    }

    switch (state_)
    {
        case kAttack:
            if (cgain_ <= l1)
            {
                cgain_ *= attack_;
                if (cgain_ >= l1)
                {
                    state_ = kAttack2;
                }
            }
            else
            {
                cgain_ *= 1.0f / attack_;
                if (cgain_ <= l1)
                {
                    state_ = kAttack2;
                }
            }
            break;
        case kAttack2:
            if (cgain_ <= l2)
            {
                cgain_ *= a2;
                if (cgain_ >= l2)
                {
                    state_ = kDecay;
                }
            }
            else
            {
                cgain_ *= 1.0f / a2;
                if (cgain_ <= l2)
                {
                    state_ = kDecay;
                }
            }
            break;
        case kDecay:
            if (cgain_ >= sustain_)
            {
                cgain_ *= 1.0f / decay_;
                if (cgain_ <= sustain_)
                {
                    state_ = kSustain;
                }
            }
            else
            {
                cgain_ *= decay_;
                if (cgain_ >= sustain_)
                {
                    state_ = kSustain;
                }
            }
            break;
        case kSustain:
            cgain_ = sustain_;
            break;
        case kRelease:
            cgain_ *= release_;
            if (cgain_ <= 1.0f)
            {
                cgain_ = 1.0f;
                state_ = kDone;
            }
            break;
        case kDone:
        default:
            cgain_ = 1.0f;
            break;
    }
}

void DxOperator::render(const float* pitch, const float* trigger, const float* gate, const float* modIn, float* out,
                        int frames)
{
    const float transp = transpose_ * tune_;
    // Target gain (dxop.c operate()): velocity tracking blend.
    float targetGain = velTrack_ * velocity_ * gainParam_ + (1.0f - velTrack_) * gainParam_;
    if (ogc_) // dxop.c: gain *= contcontroller[1]
    {
        targetGain *= cc1_;
    }

    float wtp = phase_;
    float prevTrigger = 0.0f;
    bool gateWasHigh = true;

    for (int n = 0; n < frames; ++n)
    {
        if (trigger)
        {
            const float t = trigger[n];
            if (t > 0.5f && prevTrigger <= 0.5f)
            {
                noteOn();
            }
            prevTrigger = t;
        }
        if (gate)
        {
            const bool high = gate[n] >= 0.5f;
            if (!high && gateWasHigh)
            {
                noteOff();
            }
            gateWasHigh = high;
        }

        stepEnvelope(targetGain);

        // Interpolated sine read (dxop.c operate() inner loops).
        const float frac = wtp - static_cast<float>(static_cast<int>(wtp));
        float s;
        if (wtp >= kWaveMask)
        {
            s = wave_[0] * frac + wave_[static_cast<int>(wtp)] * (1.0f - frac);
        }
        else
        {
            s = wave_[static_cast<int>(wtp) + 1] * frac + wave_[static_cast<int>(wtp)] * (1.0f - frac);
        }

        // Bristol: ob += wt * ((cgain-1) * egain). Normalised by 96*12.
        out[n] = (s / kDpo) * ((cgain_ - 1.0f) / kVpo) * egain_;

        // Phase step: ib[obp] * transp, ib = step + modulator sum,
        // clamped to +-4096 by buffermax() (dxop.c:285-304, 336).
        const double freq = pitchToFreq(pitch[n]);
        float step = keyTracking_ ? static_cast<float>(kWaveSize * freq / sampleRate_) : lfoStep_;
        if (modIn)
        {
            step += modIn[n];
        }
        if (step > 4096.0f)
        {
            step = 4096.0f;
        }
        if (step < -4096.0f)
        {
            step = -4096.0f;
        }
        wtp += step * transp;
        // v4 anti-stall guard: fmod wrap terminates for any finite
        // input (while-loop spun forever on huge pitch steps).
        wtp = std::fmod(wtp, kWaveSize);
        if (wtp < 0.0f)
        {
            wtp += kWaveSize;
        }
    }

    phase_ = wtp;
}

} // namespace dxop
