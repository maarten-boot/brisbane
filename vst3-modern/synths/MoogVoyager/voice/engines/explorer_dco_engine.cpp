/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// explorer_dco_engine.cpp — Explorer DCO oscillator engine.
// Port of bristol-0.60.11/bristol/expdco.c + blo.c (GPL v3).
// See explorer_dco_engine.h for the map of Bristol functions to this code.

#include "explorer_dco_engine.h"
#include <cmath>

#include <vector>

namespace expdco {

namespace {

// Transpose table, expdco.c param() case 1: 0..5 -> 0.25..8.0.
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

// Fine-tune factor, expdco.c param() case 2 (shared by all Bristol DCOs).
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

// Linear interpolation read, exactly as expdco.c operate() does it.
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

ExplorerDco::ExplorerDco()
{
    buildWaves(0.0f);
}

void ExplorerDco::setWaveform(float value)
{
    if (value < 0.0f)
    {
        value = 0.0f;
    }
    if (value > 1.0f)
    {
        value = 1.0f;
    }
    waveform_ = value;
}

void ExplorerDco::setTranspose(int steps)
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

void ExplorerDco::setTune(float value)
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

// The BLO branch at the top of expdco.c operate(): at high notes the
// square / ramp / tri tables are regenerated at the note's step; at
// low notes they are the static BLO tables (blosquare / bloramp /
// blotriangle). DEVIATION (see header): the ramp is a true ramp in
// both paths — Bristol regenerates it with BLO_RAMP (a saw, because
// the runtime BLO names are swapped).
void ExplorerDco::buildWaves(float step)
{
    if (bristolblo::BloTables::check(step))
    {
        std::memset(square_, 0, sizeof(square_));
        std::memset(ramp_, 0, sizeof(ramp_));
        std::memset(tri_, 0, sizeof(tri_));
        blo_.generate(step, square_, bristolblo::kSquare);
        blo_.generate(step, ramp_, bristolblo::kSaw); // BLO_SAW = ramp
        blo_.generate(step, tri_, bristolblo::kTri);
    }
    else
    {
        std::memcpy(square_, blo_.square(), sizeof(square_));
        std::memcpy(ramp_, blo_.ramp(), sizeof(ramp_));
        std::memcpy(tri_, blo_.tri(), sizeof(tri_));
    }
}

// genSyncPoints (expdco.c): scan the sync buffer for
// negative-to-positive zero crossings, interpolating the crossing
// position inside the sample. Returns the last sync value (lsv).
float genSyncPoints(float* sbuf, const float* sb, float lsv, int count)
{
    for (; count > 0; count--, lsv = *sb++)
    {
        *sbuf++ = ((lsv < 0) && (*sb >= 0)) ? lsv / (lsv - *sb) : 0.0f;
    }
    return lsv;
}

// operate() — expdco.c, the per-sample loop, ported line by line.
// Bristol variable names kept in comments (wtp, ib, ob, mb, sb, ssg).
void ExplorerDco::render(const float* pitch, const float* trigger, const float* waveMod, const float* syncIn,
                         float* out, int frames, float* syncOut)
{
    const float transp = transpose_ * tune_; // param1 * param2
    const float gain = gain_;
    const float wave = waveform_;

    // BLO decision uses the block's first pitch (Bristol uses the voice's
    // note frequency for the whole block: voice->dFreq * transp).
    const double freq0 = pitchToFreq(pitch[0]);
    const float step0 = static_cast<float>(kWaveSize * freq0 / sampleRate_ * transp);
    buildWaves(step0);

    // Sync points for this block (genSyncPoints), if a sync signal is
    // cabled. sbuf is a per-render scratch buffer sized to the block.
    std::vector<float> sbuf;
    const float* sb = nullptr;
    if (syncIn)
    {
        sbuf.assign(frames, 0.0f);
        lsv_ = genSyncPoints(sbuf.data(), syncIn, lsv_, frames);
        sb = sbuf.data();
    }

    float wtp = phase_; // local->wtp
    int cpwm = cpwm_;   // local->cpwm, +-8
    float ssg = ssg_;   // +1 / -1; ssg in Bristol is +/-gain
    float prevTrigger = 0.0f;

    for (int n = 0; n < frames; ++n)
    {
        // Trigger: rising edge resets the phase (SynthEdit convention;
        // Bristol's expdco.c has no KEYON handling — see header).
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

        // Waveform morph: wform = wave + mod, clamped below at 0 only.
        float wform = wave + (waveMod ? waveMod[n] : 0.0f);
        if (wform < 0.0f)
        {
            wform = 0.0f;
        }

        float sample = 0.0f;
        if (wform <= 0.33f)
        {
            // Crossfade triangle into ramp.
            const float gain2 = wform * 3.0f;
            const float gain1 = (1.0f - gain2) * gain;
            sample = interpRead(tri_, wtp) * gain1 + interpRead(ramp_, wtp) * (gain2 * gain);
        }
        else if (wform <= 0.66f)
        {
            // Crossfade ramp into square (square via ssg sign).
            const float gain2 = (wform - 0.33f) * 3.0f;
            const float gain1 = (1.0f - gain2) * gain;
            sample = interpRead(ramp_, wtp) * gain1 + interpRead(square_, wtp) * (gain2 * ssg * gain);
        }
        else
        {
            // Variable pulse width (comparator on the phase).
            // gain1 is reused as the width threshold (expdco.c).
            const float threshold = (kWaveSize / 2.0f) - (wform - 0.66f) * 1380.0f;
            if (wtp >= threshold)
            {
                if (cpwm > 0)
                {
                    cpwm = -static_cast<int>(kSqr);
                }
                sample = cpwm * ssg * gain;
            }
            else
            {
                if (cpwm <= 0)
                {
                    cpwm = static_cast<int>(kSqr);
                }
                sample = cpwm * ssg * gain;
            }
        }

        out[n] = sample * kOutScale;

        // Sync-out (expdco.c sob[]): wave[7] is a +-BRISTOL_SQR
        // square, +8 for phase < 512, -8 after, linearly
        // interpolated at the phase exactly as expdco.c does.
        if (syncOut)
        {
            const auto sqrAt = [](float p) { return p < kWaveSize / 2.0f ? kSqr : -kSqr; };
            const int wi = static_cast<int>(wtp);
            const float gdelta = wtp - static_cast<float>(wi);
            if (wtp >= kWaveMask)
            {
                syncOut[n] = sqrAt(static_cast<float>(wi)) + (sqrAt(0.0f) - sqrAt(static_cast<float>(wi))) * gdelta;
            }
            else
            {
                syncOut[n] = sqrAt(static_cast<float>(wi)) +
                             (sqrAt(static_cast<float>(wi + 1)) - sqrAt(static_cast<float>(wi))) * gdelta;
            }
        }

        // Sync point: flip the square sign, reset the phase to the
        // interpolated crossing point, skip the phase advance.
        if (sb && sb[n] != 0.0f)
        {
            ssg = -ssg;
            wtp = sb[n];
            continue;
        }

        // Advance the phase (expdco.c): wtp += ib * transp, wrap at 1024.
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
    cpwm_ = cpwm;
    ssg_ = (ssg >= 0.0f) ? 1.0f : -1.0f;
}

} // namespace expdco
