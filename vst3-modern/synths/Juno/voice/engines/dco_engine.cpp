/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// dco_engine.cpp — generic Bristol DCO oscillator engine.
// Port of bristol-0.60.11/bristol/dco.c + blo.c (GPL v3).
// See dco_engine.h for the map of Bristol functions to this code.

#include "dco_engine.h"
#include <cmath>

namespace dco {

namespace {

// Transpose table, dco.c param() case 1: 0..5 -> 0.25..8.0.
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

// Fine-tune factor, dco.c param() case 2 (shared by all Bristol DCOs).
// tune in [-1, +1]; up/down 7 semitones (note_diff = 2^(1/12)).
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

// Linear interpolation read, exactly as dco.c operate() does it:
//   wt[i+1] * frac + wt[i] * (1 - frac), with the wtp >= 1023 edge case
//   reading wt[0] instead of wt[i+1].
float interpRead(const float* wt, float wtp)
{
    const int i = static_cast<int>(wtp);
    const float frac = wtp - static_cast<float>(i);
    if (wtp >= kWaveMask)
    {
        return wt[0] * frac + wt[i] * (1.0f - frac);
    }
    return wt[i + 1] * frac + wt[i] * (1.0f - frac);
}

} // namespace

Dco::Dco()
{
    buildTables();
}

void Dco::setWaveform(int wave)
{
    if (wave < 0)
    {
        wave = 0;
    }
    if (wave > 6)
    {
        wave = 6;
    }
    waveform_ = wave;
}

void Dco::setTranspose(int steps)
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

void Dco::setTune(float value)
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

// fillWave (dco.c), BLO-enabled branches (Bristol runs with BLO on by
// default, harmonics = 31). wave[0] sine is analytic (sin * VPO);
// wave[1] square = blosquare; wave[2] pulse = blopulse; wave[3] ramp =
// bloramp; wave[4] triangle = blotriangle; wave[5] saw+2nd =
// (blosaw[i] + blosaw[2i]) * 0.5; wave[6] tan is analytic (dco.c: "This
// should be dropped" — ported as written).
void Dco::buildTables()
{
    if (tablesBuilt_)
    {
        return;
    }
    tablesBuilt_ = true;

    for (int i = 0; i < kWaveSize; ++i)
    {
        staticWave_[kSine][i] = std::sin(2.0 * M_PI * i / kWaveSize) * kVpo;
        staticWave_[kSquare][i] = blo_.square()[i];
        staticWave_[kPulse][i] = blo_.pulse()[i];
        staticWave_[kRamp][i] = blo_.ramp()[i];
        staticWave_[kTriangle][i] = blo_.tri()[i];
        staticWave_[kSaw2nd][i] = (blo_.saw()[i] + blo_.saw()[(i * 2) & 1023]) * 0.5f;
        // Tangent (dco.c fillWave case 6), clamped as written.
        float tanv = std::tan(M_PI * i / kWaveSize) * kVpo / 16.0f;
        if (tanv > kVpo * 8.0f)
        {
            tanv = kVpo * 6.0f;
        }
        if (tanv < -kVpo * 6.0f)
        {
            tanv = -kVpo * 6.0f;
        }
        staticWave_[kTan][i] = tanv;
    }
}

// Runtime BLO regeneration (dco.c operate BLO branch, param[0].mem).
void Dco::buildBloWave(float step)
{
    std::memset(bloBuf_, 0, sizeof(bloBuf_));
    switch (waveform_)
    {
        case kSine:
            // Sine cannot be band-limited: use the static table.
            std::memcpy(bloBuf_, staticWave_[kSine], sizeof(bloBuf_));
            return;
        case kSquare:
            blo_.generate(step, bloBuf_, bristolblo::kSquare);
            return;
        case kPulse:
            blo_.generate(step, bloBuf_, bristolblo::kPulse);
            return;
        case kRamp:
            // dco.c case 3 is BLO_SAW ("saw"); case 6 is BLO_RAMP.
            blo_.generate(step, bloBuf_, bristolblo::kSaw);
            return;
        case kTriangle:
            blo_.generate(step, bloBuf_, bristolblo::kTri);
            return;
        case kSaw2nd:
        {
            std::memset(bloTmp_, 0, sizeof(bloTmp_));
            blo_.generate(step, bloTmp_, bristolblo::kSaw);
            for (int i = 0; i < kWaveSize; ++i)
            {
                bloBuf_[i] = (bloTmp_[i] + bloTmp_[(i * 2) & 1023]) * 0.5f;
            }
            return;
        }
        case kTan:
        default:
            // Tan has no BLO version in Bristol; the operate() BLO switch
            // (dco.c) falls through to BLO_RAMP for it — which, because
            // the runtime BLO_SAW/BLO_RAMP names are swapped relative to
            // the static tables, generates a SAW. Ported as written.
            blo_.generate(step, bloBuf_, bristolblo::kRamp);
            return;
    }
}

// operate() — dco.c, the per-sample loop, ported line by line.
// Bristol variable names kept in comments (wtp, ib, ob, gain, transp).
void Dco::render(const float* pitch, const float* trigger, float* out, int frames)
{
    const float transp = transpose_ * tune_; // param1 * param2
    const float gain = gain_;                // param3

    // BLO decision uses the block's first pitch (Bristol uses the voice's
    // note frequency for the whole block: voice->cFreq * transp, where
    // cFreq = dFreq = 1024 * freq / samplerate, midinote.c:585).
    const double freq0 = pitchToFreq(pitch[0]);
    const float step0 = static_cast<float>(kWaveSize * freq0 / sampleRate_ * transp);

    const float* wt = nullptr;
    if (bristolblo::BloTables::check(step0))
    {
        buildBloWave(step0);
        wt = bloBuf_;
    }
    else
    {
        wt = staticWave_[waveform_];
    }

    float wtp = phase_; // local->wtp
    float prevTrigger = 0.0f;

    for (int n = 0; n < frames; ++n)
    {
        // Trigger: rising edge resets the phase (SynthEdit convention;
        // Bristol's dco.c has no KEYON handling — see header).
        if (trigger)
        {
            const float t = trigger[n];
            if (t > 0.5f && prevTrigger <= 0.5f)
            {
                wtp = 0.0f;
            }
            prevTrigger = t;
        }

        // Per-sample phase step (fillFreqTable: step = 1024*freq/sr).
        const double freq = pitchToFreq(pitch[n]);
        const float step = static_cast<float>(kWaveSize * freq / sampleRate_ * transp);

        // Main output (dco.c): ob += interp(wt, wtp) * gain.
        // Divided by 24 (kOutScale) — see header: Bristol +-12 V levels.
        out[n] = interpRead(wt, wtp) * gain * kOutScale;

        // Advance the phase (dco.c): wtp += ib * transp, wrap at 1024.
        // DEVIATION: while-loops instead of Bristol's single if, so an
        // extreme pitch step cannot leave wtp out of range (out-of-bounds
        // table read in the original if step > 1024).
        wtp += step;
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

} // namespace dco
