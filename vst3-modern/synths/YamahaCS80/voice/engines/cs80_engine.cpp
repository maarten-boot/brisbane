/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// cs80_engine.cpp — Yamaha CS-80 oscillator engine.
// Port of bristol-0.60.11/bristol/cs80osc.c + blo.c (GPL v3).
// See cs80_engine.h for the map of Bristol functions to this code.

#include "cs80_engine.h"
#include <cmath>

namespace cs80 {

namespace {
float noteDiff()
{
    return static_cast<float>(std::pow(2.0, 1.0 / 12.0));
}
} // namespace

Cs80Osc::Cs80Osc()
{
    std::memcpy(waveSine_, blo_.sine, sizeof(waveSine_));
    std::memcpy(waveRamp_, blo_.ramp, sizeof(waveRamp_));
}

void Cs80Osc::setTune(float value)
{
    // cs80osc.c param() case 6: "Tuning +/- 1/2 tone" — the code moves
    // one note_diff step up/down (i.e. +/-1 semitone), ported as written.
    if (value < 0.0f)
    {
        value = 0.0f;
    }
    if (value > 1.0f)
    {
        value = 1.0f;
    }
    const float tune = (value - 0.5f) * 2.0f;
    const float notes = (tune > 0) ? noteDiff() : 1.0f / noteDiff();
    tune_ = (tune > 0) ? 1.0f + (notes - 1.0f) * tune : 1.0f - (1.0f - notes) * -tune;
}

void Cs80Osc::setTransposeIndex(int index)
{
    if (index < 0)
    {
        index = 0;
    }
    if (index > 15)
    {
        index = 15;
    }
    transpose_ = kSweeps[index];
}

void Cs80Osc::noteOn()
{
    // cs80osc.c operate(): KEYON resets wtp0..wtp5 ONLY. The sine
    // phases wtp6..wtp8 keep running — ported as written.
    for (int i = 0; i < 6; ++i)
    {
        phase_[i] = 0.0f;
    }
}

// genWave (cs80osc.c:302-357).
float Cs80Osc::genWave(float* out, const float* stepBase, const float* wt, float gain, float tune, float wtp,
                       int frames)
{
    if (gain == 0.0f)
    {
        return wtp;
    }
    // v4 anti-stall guard: fmod wrap terminates for any finite
    // input (while-loop spun forever on huge pitch steps).
    wtp = std::fmod(wtp, kWaveSize);
    if (wtp < 0.0f)
    {
        wtp += kWaveSize;
    }
    for (int obp = 0; obp < frames; ++obp)
    {
        const float frac = wtp - static_cast<float>(static_cast<int>(wtp));
        if (static_cast<int>(wtp) == kWaveMask)
        {
            out[obp] += (wt[0] * frac + wt[static_cast<int>(wtp)] * (1.0f - frac)) * gain;
        }
        else
        {
            out[obp] += (wt[static_cast<int>(wtp) + 1] * frac + wt[static_cast<int>(wtp)] * (1.0f - frac)) * gain;
        }
        wtp += stepBase[obp] * 0.25f * tune;
        // v4 anti-stall guard: fmod wrap terminates for any finite
        // input (while-loop spun forever on huge pitch steps).
        wtp = std::fmod(wtp, kWaveSize);
        if (wtp < 0.0f)
        {
            wtp += kWaveSize;
        }
    }
    return wtp;
}

// genPWM (cs80osc.c:230-300): phased difference of two ramps.
float Cs80Osc::genPWM(float* out, const float* stepBase, const float* pwmMod, const float* ramp, float gain, float tune,
                      float wtp, int frames, int width)
{
    if (gain == 0.0f)
    {
        return wtp;
    }
    // v4 anti-stall guard: fmod wrap terminates for any finite
    // input (while-loop spun forever on huge pitch steps).
    wtp = std::fmod(wtp, kWaveSize);
    if (wtp < 0.0f)
    {
        wtp += kWaveSize;
    }
    for (int obp = 0; obp < frames; ++obp)
    {
        const float frac = wtp - static_cast<float>(static_cast<int>(wtp));
        // Width is a fraction of the wavetable (30..1000), plus the
        // per-sample PWM mod buffer (in step units).
        float wtpSqr = static_cast<float>(width) + (pwmMod ? pwmMod[obp] : 0.0f);
        if (wtpSqr < 30.0f)
        {
            wtpSqr = 30.0f;
        }
        else if (wtpSqr > 1000.0f)
        {
            wtpSqr = 1000.0f;
        }
        wtpSqr += wtp;
        if (wtpSqr >= kWaveSize)
        {
            wtpSqr -= kWaveSize;
        }

        if (static_cast<int>(wtp) == kWaveMask)
        {
            out[obp] += (ramp[static_cast<int>(wtp)] + (ramp[0] - ramp[static_cast<int>(wtp)]) * frac) * gain;
        }
        else
        {
            out[obp] +=
                (ramp[static_cast<int>(wtp)] + (ramp[static_cast<int>(wtp) + 1] - ramp[static_cast<int>(wtp)]) * frac) *
                gain;
        }
        if (static_cast<int>(wtpSqr) == kWaveMask)
        {
            out[obp] -= (ramp[static_cast<int>(wtpSqr)] + (ramp[0] - ramp[static_cast<int>(wtpSqr)]) * frac) * gain;
        }
        else
        {
            out[obp] -= (ramp[static_cast<int>(wtpSqr)] +
                         (ramp[static_cast<int>(wtpSqr) + 1] - ramp[static_cast<int>(wtpSqr)]) * frac) *
                        gain;
        }

        wtp += stepBase[obp] * 0.25f * tune;
        // v4 anti-stall guard: fmod wrap terminates for any finite
        // input (while-loop spun forever on huge pitch steps).
        wtp = std::fmod(wtp, kWaveSize);
        if (wtp < 0.0f)
        {
            wtp += kWaveSize;
        }
    }
    return wtp;
}

// operate() — cs80osc.c:359-463. The 9 voices, in Bristol's order.
// Sine voices go to Bristol's SINEOUT buffer; here they sum into the
// same mono output (see header). keybrill -> brilliance_ pin.
void Cs80Osc::render(const float* pitch, const float* trigger, const float* pwmMod, float* out, int frames,
                     float* sineOut)
{
    if (trigger)
    {
        float prev = 0.0f;
        for (int n = 0; n < frames; ++n)
        {
            if (trigger[n] > 0.5f && prev <= 0.5f)
            {
                noteOn();
                break;
            }
            prev = trigger[n];
        }
    }

    float* stepBase = new float[frames];
    for (int n = 0; n < frames; ++n)
    {
        const double freq = pitchToFreq(pitch[n]);
        stepBase[n] = static_cast<float>(kWaveSize * freq / sampleRate_);
    }
    for (int n = 0; n < frames; ++n)
    {
        out[n] = 0.0f;
    }
    // Bristol SINEOUT: sine voices bypass the filters and are
    // mixed at the VCA (bristolcs80.c operateOneCs80Channel).
    // sineOut == nullptr keeps the devkit mono-sum behaviour.
    float* sineDest = sineOut != nullptr ? sineOut : out;
    if (sineOut != nullptr)
    {
        for (int n = 0; n < frames; ++n)
        {
            sineOut[n] = 0.0f;
        }
    }

    const float transp = tune_ * transpose_;
    const float brill = brilliance_;
    const float dt = detune_;
    const int pwm = pulseWidth_;

    // Base ramp wave.
    phase_[0] = genWave(out, stepBase, waveRamp_, ramp_, kSweeps[0] * transp, phase_[0], frames);
    // First brilliance base ramp wave.
    phase_[1] = genWave(out, stepBase, waveRamp_, brill * ramp_ * brill1_, kSweeps[1] * transp + 0.011f * dt, phase_[1],
                        frames);
    // Second brilliance base ramp wave.
    phase_[2] = genWave(out, stepBase, waveRamp_, brill * ramp_ * brill2_, kSweeps[3] * transp + 0.023f * dt, phase_[2],
                        frames);
    // Base sine wave.
    phase_[6] = genWave(sineDest, stepBase, waveSine_, sine_, kSweeps[0] * transp + 0.005f * dt, phase_[6], frames);
    // First brilliance base sine wave.
    phase_[7] = genWave(sineDest, stepBase, waveSine_, brill * sine_ * brill1_, kSweeps[1] * transp + 0.013f * dt,
                        phase_[7], frames);
    // Second brilliance base sine wave.
    phase_[8] = genWave(sineDest, stepBase, waveSine_, brill * sine_ * brill2_, kSweeps[3] * transp + 0.027f * dt,
                        phase_[8], frames);
    // Square wave (PWM).
    phase_[3] =
        genPWM(out, stepBase, pwmMod, waveRamp_, square_, kSweeps[0] * transp + 0.007f * dt, phase_[3], frames, pwm);
    // First brilliance square wave.
    phase_[4] = genPWM(out, stepBase, pwmMod, waveRamp_, brill * square_ * brill1_, kSweeps[1] * transp + 0.013f * dt,
                       phase_[4], frames, pwm);
    // Second brilliance square wave.
    phase_[5] = genPWM(out, stepBase, pwmMod, waveRamp_, brill * square_ * brill2_, kSweeps[3] * transp + 0.017f * dt,
                       phase_[5], frames, pwm);

    for (int n = 0; n < frames; ++n)
    {
        out[n] *= kOutScale * gain_;
    }
    if (sineOut != nullptr)
    {
        for (int n = 0; n < frames; ++n)
        {
            sineOut[n] *= kOutScale * gain_;
        }
    }

    delete[] stepBase;
}

} // namespace cs80
