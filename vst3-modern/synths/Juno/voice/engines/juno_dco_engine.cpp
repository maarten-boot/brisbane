/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// juno_dco_engine.cpp — Juno DCO oscillator engine.
// Port of bristol-0.60.11/bristol/junodco.c + blo.c (GPL v3).
// See juno_dco_engine.h for the map of Bristol functions to this code.

#include "juno_dco_engine.h"
#include <cmath>

namespace junodco {

namespace {

// Transpose table, junodco.c param() case 1: 0..5 -> 0.25..8.0.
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

// Fine-tune factor, junodco.c param() case 2 (shared with dco.c).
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

} // namespace

JunoDco::JunoDco()
{
    buildTables();
    buildMixedWave();
}

void JunoDco::setPulseWidth(float value)
{
    // junodco.c param() case 0: value * JUNODCO_WAVE_SZE / 2, min 25.
    // Field fix 2026-12-11: clamp the 0..1 pin (0..10 knob defence).
    if (value < 0.0f)
    {
        value = 0.0f;
    }
    if (value > 1.0f)
    {
        value = 1.0f;
    }
    width_ = value * (kWaveSize / 2.0f);
    if (width_ < 25.0f)
    {
        width_ = 25.0f;
    }
}

void JunoDco::setTranspose(int steps)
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

void JunoDco::setTune(float value)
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

void JunoDco::setSaw(bool on)
{
    // junodco.c param() case 4: float_val = value * 2.
    rampMix_ = on ? 2.0f : 0.0f;
    buildMixedWave();
}

// buildJunoWave (junodco.c): wave[i] = rampw[i]*ramp + triw[i]*tri.
// "Put the ramp and tri in twice - they should be an octave above the
// square wave" — the comment is Bristol's; the code just sums the two.
void JunoDco::buildMixedWave()
{
    for (int i = 0; i < kWaveSize; ++i)
    {
        mixedStatic_[i] = waveRamp_[i] * rampMix_ + waveTri_[i] * triMix_;
    }
}

// --- Static tables -------------------------------------------------------
// generateBLOwaveforms (blo.c:57-186) with Bristol's defaults
// (harmonics 31, gn = BRISTOL_VPO = 12, cutin 84, cutoff 1.5, min 3,
// fraction 0.8, samplerate). Only the tables the Juno DCO uses are kept:
// blosine/blocosine, bloramp, blotriangle.
void JunoDco::buildTables()
{
    if (tablesBuilt_)
    {
        return;
    }
    tablesBuilt_ = true;

    const int harmonics = kBloHarmonics;
    const float gn = kVpo;

    for (int i = 0; i < kBloSize; ++i)
    {
        bloSine_[i] = std::sin(2.0f * static_cast<float>(M_PI) * i / kBloSize) * gn;
        bloCosine_[i] = std::cos(2.0f * static_cast<float>(M_PI) * i / kBloSize) * gn;
    }

    // Square (blo.c:101-110) — not used by the Juno DCO, kept out.
    // Pulse (blo.c:112-131) — not used by the Juno DCO, kept out.

    // Saw (blo.c:134-155): sum odd harmonics +1/j, even harmonics -1/j.
    float saw[kBloSize] = {};
    for (int j = 1; j <= harmonics; ++j)
    {
        int k = 0;
        const float gain = 1.0f / static_cast<float>(j);
        for (int i = 0; i < kBloSize; ++i)
        {
            if (j & 1)
            {
                saw[i] += bloSine_[k] * gain;
            }
            else
            {
                saw[i] -= bloSine_[k] * gain;
            }
            if ((k += j) >= kBloSize)
            {
                k -= kBloSize;
            }
        }
    }
    // Ramp is the inverted saw (blo.c:158-159).
    for (int i = 0; i < kBloSize; ++i)
    {
        bloRamp_[i] = -saw[i];
    }

    // Triangle (blo.c:162-185): sine + odd cosine harmonics, gain 1/j^2.
    for (int i = 0; i < kBloSize; ++i)
    {
        bloTriangle_[i] = bloSine_[i];
    }
    for (int j = 3; j <= harmonics; j += 2)
    {
        int k = 0;
        const float gain = 1.0f / static_cast<float>(j * j);
        for (int i = 0; i < kBloSize; ++i)
        {
            bloTriangle_[i] += bloCosine_[k] * gain;
            if ((k += j) >= kBloSize)
            {
                k -= kBloSize;
            }
        }
    }

    // junodco.c fillWave, BLO-enabled branches (Bristol runs with BLO on
    // by default, harmonics = 31): wave[3] = bloramp, wave[4] = blotriangle.
    // (Non-BLO analytic fallbacks in fillWave cases 3/4 are NOT ported:
    // Bristol never uses them with default settings, and the module always
    // runs BLO. Noted in the README.)
    std::memcpy(waveRamp_, bloRamp_, sizeof(waveRamp_));
    std::memcpy(waveTri_, bloTriangle_, sizeof(waveTri_));
}

// Runtime BLO regeneration, blo.c generateBLOwaveformF (203+).
// Only BLO_RAMP and BLO_TRI are used by junodco.c; other ids are ignored,
// exactly like the original switch (no default case).
void JunoDco::generateBlo(float step, float* dst, int wave)
{
    switch (wave)
    {
        case kBloRamp:
        {
            // "Ramp and saw ... sum all odd and subtract all even
            // harmonics, gain is reciprocal of h" (blo.c:268-296).
            for (int j = 1; j <= kBloHarmonics; ++j)
            {
                int k = 0;
                const float gain = 1.0f / static_cast<float>(j);
                if (step * j > kBloFraction)
                {
                    break;
                }
                for (int i = 0; i < kBloSize; ++i)
                {
                    if (j & 1)
                    {
                        dst[i] += bloSine_[k] * gain;
                    }
                    else
                    {
                        dst[i] -= bloSine_[k] * gain;
                    }
                    if ((k += j) >= kBloSize)
                    {
                        k -= kBloSize;
                    }
                }
            }
            return;
        }
        case kBloTri:
        {
            // "Tri: sum odd cosine harmonics, gain is reciprocal of
            // square of harmonic" (blo.c:323-...).
            // NOTE — Bristol quirk, ported as written: the roll-off test
            // is (step * j) > 1024 * blo.fraction, i.e. > 838860, so it
            // effectively never triggers. The triangle is never rolled off.
            int k = 0;
            for (int i = 0; i < kBloSize; ++i)
            {
                dst[i] = bloSine_[i];
            }
            for (int j = 3; j <= kBloHarmonics; j += 2)
            {
                if (step * j > 1024.0f * kBloFraction)
                {
                    return;
                }
                k = 0;
                const float gain = 1.0f / static_cast<float>(j * j);
                for (int i = 0; i < kBloSize; ++i)
                {
                    dst[i] += bloCosine_[k] * gain;
                    if ((k += j) >= kBloSize)
                    {
                        k -= kBloSize;
                    }
                }
            }
            return;
        }
        default:
            return;
    }
}

// operate() — junodco.c, the per-sample loop, ported line by line.
// Bristol variable names kept in comments (wtp, subw, cpwm, ib, mb, ob).
void JunoDco::render(const float* pitch, const float* trigger, const float* pwmMod, float pwmAmount, float* out,
                     int frames)
{
    const float transp = transpose_ * tune_; // param1 * param2
    const float gain = gain_;                // param3 * 2 (setGain did the *2)
    const float subGain = subGain_;          // param6
    const float width = width_;              // param0
    const bool doSquare = pwmOn_;            // param7

    // BLO decision uses the block's first pitch (Bristol uses the voice's
    // note frequency for the whole block: voice->dFreq * transp).
    const double freq0 = pitchToFreq(pitch[0]);
    const float step0 = static_cast<float>(kWaveSize * freq0 / sampleRate_ * transp);

    const float* wt = nullptr;
    if (bloCheck(step0))
    {
        // junodco operate(): rebuild the mixed wave from band-limited
        // ramp + tri into param[1].mem (mixedBlo_).
        std::memset(bloRampBuf_, 0, sizeof(bloRampBuf_));
        std::memset(bloTriBuf_, 0, sizeof(bloTriBuf_));
        generateBlo(step0, bloRampBuf_, kBloRamp);
        generateBlo(step0, bloTriBuf_, kBloTri);
        for (int i = 0; i < kWaveSize; ++i)
        {
            mixedBlo_[i] = bloRampBuf_[i] * rampMix_ + bloTriBuf_[i] * triMix_;
        }
        wt = mixedBlo_;
    }
    else
    {
        wt = mixedStatic_;
    }

    float wtp = phase_; // local->wtp
    float subw = subw_; // local->subw
    float cpwm = cpwm_; // local->cpwm
    float prevTrigger = 0.0f;

    for (int n = 0; n < frames; ++n)
    {
        // KEYON: reset the phase (junodco: if (voice->flags & BRISTOL_KEYON)
        // wtp = 0). Here a rising edge on the Trigger pin.
        if (trigger)
        {
            const float t = trigger[n];
            if (t > 0.5f && prevTrigger <= 0.5f)
            {
                wtp = 0.0f;
            }
            prevTrigger = t;
        }

        // Per-sample phase step (fillFreqTable: step = 1024*freq/sr,
        // bristoljuno.c merges LFO/aftertouch into it upstream — in
        // SynthEdit that vibrato comes through the Pitch pin itself).
        const double freq = pitchToFreq(pitch[n]);
        const float step = static_cast<float>(kWaveSize * freq / sampleRate_ * transp);

        // PWM mod for this sample (bristoljuno.c operateOneJuno):
        //   MAN (default): mod = pwmodval * 500
        //   LFO:           mod = lfo * pwmodval * 3
        float mod;
        if (pwmMod)
        {
            mod = pwmMod[n] * pwmAmount * 3.0f;
        }
        else
        {
            mod = pwmAmount * 500.0f;
        }

        // Main output (junodco): ob += (wt[wtp] + subw * subgain) * gain.
        // No interpolation in junodco (unlike generic dco.c).
        // Divided by 24 (kOutScale) — see header: Bristol +-12 V levels.
        float sample = (wt[static_cast<int>(wtp)] + subw * subGain) * gain;

        // PWM square (junodco): "The PWM wave should actually be twice the
        // running frequency... This should be redone" — ported as written.
        if (doSquare)
        {
            if (wtp > width - mod)
            {
                if (cpwm <= 0.0f)
                {
                    cpwm = kSqr;
                }
                sample += (cpwm * 0.98f) * gain * 4.0f;
            }
            else
            {
                if (cpwm > 0.0f)
                {
                    cpwm = -kSqr;
                }
                sample += (cpwm * 0.98f) * gain * 4.0f;
            }
        }

        out[n] = sample * kOutScale;

        subw *= 0.98f; // sub square decays every sample (junodco)

        // Advance the phase (junodco): wtp += ib * transp, wrap at 1024.
        // On wrap the sub-osc toggles: 0 -> +8, else flips sign.
        // DEVIATION: while-loops instead of Bristol's single if, so an
        // extreme pitch step cannot leave wtp out of range (out-of-bounds
        // table read in the original if step > 1024).
        wtp += step;
        // v4 anti-stall guard: fmod wrap terminates for any finite step
        // (the old while-loop spun forever when a huge pitch step made
        // wtp so large that subtracting kWaveSize was a float32 no-op).
        // Sub-osc toggle parity per wrap is preserved exactly.
        if (wtp >= kWaveSize || wtp < 0.0f)
        {
            const double wraps = std::floor(static_cast<double>(wtp) / static_cast<double>(kWaveSize));
            wtp = std::fmod(wtp, kWaveSize);
            if (wtp < 0.0f)
            {
                wtp += kWaveSize;
            }
            if (wraps >= 1.0)
            {
                const bool oddWraps = (static_cast<long long>(wraps) & 1LL) != 0;
                // Bristol junodco.c resets magnitude on every toggle:
                //   if (subw == 0) subw = BRISTOL_SQR;
                //   else if (subw > 0) subw = -BRISTOL_SQR;
                //   else subw = BRISTOL_SQR;
                // (Flipping the decayed value instead would let the
                // sub decay to silence after the first cycles.)
                if (subw == 0.0f)
                {
                    subw = oddWraps ? kSqr : -kSqr;
                }
                else
                {
                    subw = ((subw > 0.0f) != oddWraps) ? kSqr : -kSqr;
                }
            }
        }
    }

    phase_ = wtp;
    subw_ = subw;
    cpwm_ = cpwm;
}

} // namespace junodco
