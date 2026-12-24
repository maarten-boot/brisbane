/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// prophet_dco_engine.cpp — Prophet DCO oscillator engine.
// Port of bristol-0.60.11/bristol/prophetdco.c + blo.c (GPL v3).
// See prophet_dco_engine.h for the map of Bristol functions to this code.

#include "prophet_dco_engine.h"
#include <cmath>

#include <vector>

namespace prophetdco {

namespace {

// Transpose table, pdcoparam() case 1: 0..5 -> 0.25..8.0.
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

// Fine-tune factor, pdcoparam() case 2. tune in [-1, +1]; up/down 7
// semitones (note_diff = 2^(1/12)).
float tuneFactor(float value, int semis)
{
    const double noteDiff = std::pow(2.0, 1.0 / 12.0);
    const double tune = (static_cast<double>(value) - 0.5) * 2.0;
    double notes = 1.0;
    for (int i = 0; i < semis; ++i)
    {
        notes = (tune > 0) ? notes * noteDiff : notes / noteDiff;
    }
    if (tune > 0)
    {
        return static_cast<float>(1.0 + (notes - 1.0) * tune);
    }
    return static_cast<float>(1.0 - (1.0 - notes) * -tune);
}

// Fine-semitone factor, pdcoparam() case 10. tune = value - 0.5, a
// single semitone up/down, scaled.
float fineSemiFactor(float value)
{
    const double noteDiff = std::pow(2.0, 1.0 / 12.0);
    const double tune = static_cast<double>(value) - 0.5;
    const double notes = (tune > 0) ? noteDiff : 1.0 / noteDiff;
    if (tune > 0)
    {
        return static_cast<float>(1.0 + (notes - 1.0) * tune);
    }
    return static_cast<float>(1.0 - (1.0 - notes) * -tune);
}

// Linear interpolation read, exactly as prophetdco.c operate() does it.
float interpRead(const float* wt, float wtp)
{
    const int i = static_cast<int>(wtp);
    const float frac = wtp - static_cast<float>(i);
    if (wtp >= kWaveMask)
    {
        return wt[i] + (wt[0] - wt[i]) * frac;
    }
    return wt[i] + (wt[i + 1] - wt[i]) * frac;
}

} // namespace

ProphetDco::ProphetDco()
{
    for (int i = 0; i < kWaveSize; ++i)
    {
        sineTable_[i] = std::sin(2.0 * M_PI * i / kWaveSize) * kVpo;
    }
    buildWaves(0.0f);
    dirty_ = true;
}

void ProphetDco::setTranspose(int steps)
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

void ProphetDco::setTune(float value)
{
    if (value < 0.0f)
    {
        value = 0.0f;
    }
    if (value > 1.0f)
    {
        value = 1.0f;
    }
    tune_ = tuneFactor(value, 7);
}

void ProphetDco::setSemitone(int steps)
{
    if (steps < 0)
    {
        steps = 0;
    }
    if (steps > 47)
    {
        steps = 47; // OB-X Osc2 tune knob is 0..47
    }
    // pdcoparam() case 9: factor = note_diff ^ semitones.
    const double noteDiff = std::pow(2.0, 1.0 / 12.0);
    double factor = 1.0;
    for (int i = 0; i < steps; ++i)
    {
        factor *= noteDiff;
    }
    semitone_ = static_cast<float>(factor);
}

void ProphetDco::setFineSemitone(float value)
{
    if (value < 0.0f)
    {
        value = 0.0f;
    }
    if (value > 1.0f)
    {
        value = 1.0f;
    }
    fineSemi_ = fineSemiFactor(value);
}

void ProphetDco::setBend(float value)
{
    if (value < 0.0f)
    {
        value = 0.0f;
    }
    if (value > 1.0f)
    {
        value = 1.0f;
    }
    bend_ = tuneFactor(value, 12);
}

// buildProphetWave() + the REWAVE block in operate().
//   mixed_[i] = ramp*rampMix + tri*triMix + sine*sineMix.
// At low notes the components come from the static BLO tables
// (bloramp / blotriangle / analytic sine); at high notes
// (bloCheck(step)) they are regenerated at the note's step.
// The PWM ramp is the BLO ramp in both cases.
// DEVIATION (see header): a single consistent mixed wave — Bristol
// flips between a BLO mix on the KEYON block and a static mix after,
// and its TRI regeneration wipes the ramp component. Both quirks are
// NOT reproduced; the components are added here.
void ProphetDco::buildWaves(float step)
{
    dirty_ = false;
    const bool blo = bristolblo::BloTables::check(step);

    std::memset(mixed_, 0, sizeof(mixed_));
    if (ramp_)
    {
        if (blo)
        {
            std::memset(tmp_, 0, sizeof(tmp_));
            blo_.generate(step, tmp_, bristolblo::kSaw); // BLO_SAW = ramp
            for (int i = 0; i < kWaveSize; ++i)
            {
                mixed_[i] += tmp_[i];
            }
        }
        else
        {
            for (int i = 0; i < kWaveSize; ++i)
            {
                mixed_[i] += blo_.ramp()[i];
            }
        }
    }
    if (tri_)
    {
        if (blo)
        {
            std::memset(tmp_, 0, sizeof(tmp_));
            blo_.generate(step, tmp_, bristolblo::kTri);
            for (int i = 0; i < kWaveSize; ++i)
            {
                mixed_[i] += tmp_[i];
            }
        }
        else
        {
            for (int i = 0; i < kWaveSize; ++i)
            {
                mixed_[i] += blo_.tri()[i];
            }
        }
    }
    if (sine_)
    {
        if (blo)
        {
            std::memset(tmp_, 0, sizeof(tmp_));
            blo_.generate(step, tmp_, bristolblo::kSine);
            for (int i = 0; i < kWaveSize; ++i)
            {
                mixed_[i] += tmp_[i];
            }
        }
        else
        {
            for (int i = 0; i < kWaveSize; ++i)
            {
                mixed_[i] += sineTable_[i];
            }
        }
    }

    // PWM ramp (local->wave2): the BLO ramp, regenerated at high notes.
    if (blo)
    {
        std::memset(pwmRamp_, 0, sizeof(pwmRamp_));
        blo_.generate(step, pwmRamp_, bristolblo::kSaw); // BLO_SAW = ramp
    }
    else
    {
        std::memcpy(pwmRamp_, blo_.ramp(), sizeof(pwmRamp_));
    }
}

// genSyncPoints (prophetdco.c): scan the sync buffer for
// negative-to-positive zero crossings, interpolating the crossing
// position inside the sample. Returns the last sync value (lsv).
// sbuf must hold at least `count` floats.
float genSyncPoints(float* sbuf, const float* sb, float lsv, int count)
{
    for (; count > 0; count--, lsv = *sb++)
    {
        *sbuf++ = ((lsv < 0) && (*sb >= 0)) ? lsv / (lsv - *sb) : 0.0f;
    }
    return lsv;
}

// operate() — prophetdco.c, the per-sample loop, ported line by line.
// Bristol variable names kept in comments (wtp, ib, ob, pwmb, sb, ssg).
void ProphetDco::render(const float* pitch, const float* trigger, const float* pwmMod, const float* syncIn, bool syncOn,
                        float* out, int frames)
{
    const float transp = transpose_ * tune_ * semitone_ * fineSemi_ * bend_;
    const float gain = gain_;
    const float width = width_;
    const bool doSquare = pwm_;
    const float ssgSign = ssg_; // +1 / -1; ssg in Bristol is +/-gain

    // Rebuild the mixed wave if a mix flag changed or on KEYON
    // (Bristol: REWAVE flag or BRISTOL_KEYON|BRISTOL_KEYREON).
    // The step uses the block's first pitch (voice->dFreq * transp).
    const double freq0 = pitchToFreq(pitch[0]);
    const float step0 = static_cast<float>(kWaveSize * freq0 / sampleRate_ * transp);

    bool keyOn = false;
    if (trigger)
    {
        float prev = 0.0f;
        for (int n = 0; n < frames; ++n)
        {
            if (trigger[n] > 0.5f && prev <= 0.5f)
            {
                keyOn = true;
                break;
            }
            prev = trigger[n];
        }
    }
    if (dirty_ || keyOn)
    {
        buildWaves(step0);
    }

    // Sync points for this block (genSyncPoints), if sync is on and a
    // sync signal is cabled. sbuf is a per-render scratch buffer sized
    // to the block (Bristol allocates one per samplecount at init).
    std::vector<float> sbuf;
    const float* sb = nullptr;
    if (syncOn && sync_ && syncIn)
    {
        sbuf.assign(frames, 0.0f);
        lsv_ = genSyncPoints(sbuf.data(), syncIn, lsv_, frames);
        sb = sbuf.data();
    }

    const float* wt = mixed_;
    const float* ramp = pwmRamp_;

    float wtp = phase_; // local->wtp
    float ssg = ssgSign;
    float prevTrigger = 0.0f;

    for (int n = 0; n < frames; ++n)
    {
        // KEYON: reset the phase (Bristol: wtp reset via REWAVE/KEYON
        // handling in the voice; here a rising edge on Trigger).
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

        const float gdelta = wtp - static_cast<float>(static_cast<int>(wtp));

        // Main wave (S1), interpolated, * gain.
        float S1 = interpRead(wt, wtp) * gain;

        // PWM square (S2): phased difference of two ramps.
        // Width is a fraction of the wavetable, 5%..95% duty.
        float S2 = 0.0f;
        float wtpSqr = 0.0f;
        if (doSquare)
        {
            S2 = interpRead(ramp, wtp) * ssg * gain;
            float off = width + (pwmMod ? pwmMod[n] : 0.0f);
            if (off < kPwMin)
            {
                off = kPwMin;
            }
            else if (off > kPwMax)
            {
                off = kPwMax;
            }
            wtpSqr = wtp + off;
            if (wtpSqr > kWaveMask)
            {
                wtpSqr -= kWaveSize;
            }
            S2 -= interpRead(ramp, wtpSqr) * ssg * gain;
        }

        // Sync point: resample back to the new origin (prophetdco.c).
        // Ported as written, including the reuse of the stale gdelta
        // for s1 and of wtp as a 0..1 fraction.
        if (sb && sb[n] != 0.0f)
        {
            float s1, s2;
            ssg = -ssg;
            wtp = sb[n]; // fractional crossing position inside the sample

            float off = width + (pwmMod ? pwmMod[n] : 0.0f) + wtp;
            if (off < kPwMin)
            {
                off = kPwMin;
            }
            else if (off > kPwMax)
            {
                off = kPwMax;
            }
            wtpSqr = off;

            // s1 uses the STALE gdelta from the top of the loop (before
            // wtp was overwritten) — that is Bristol's code, ported as
            // written: (int)wtp is 0 here, so this reads wt[0..1].
            s1 = (wt[0] + (wt[1] - wt[0]) * gdelta) * gain;

            // s2: ramp[0]*(1-wtp) + ramp[1]*wtp is interpRead(ramp, wtp)
            // with the fractional wtp; minus the phased ramp (with the
            // recomputed gdelta — interpRead does that itself).
            s2 = ramp[0] * (1.0f - wtp) + ramp[1] * wtp - interpRead(ramp, wtpSqr);

            out[n] = ((S1 + S2) * (1.0f - wtp) + s1 * wtp + s2 * wtp * ssg * gain) * kOutScale;
            continue;
        }

        out[n] = (S1 + S2) * kOutScale;

        // Advance the phase (prophetdco.c): wtp += ib * transp, wrap.
        // DEVIATION: while-loops instead of Bristol's single if, so an
        // extreme pitch step cannot leave wtp out of range.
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
    ssg_ = (ssg >= 0.0f) ? 1.0f : -1.0f;
}

} // namespace prophetdco
