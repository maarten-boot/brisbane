/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// prophet_voice.cpp — Bristol - Prophet-52 voice (Prophet voice).
// See prophet_voice.h. Mod buses are kept in Bristol internal units
// (bristolprophet.c bufmerge arithmetic):
//   filter env adsrbuf: port env * 12 (peak 11 * gain 1)
//   osc B audio:        port DCO * 24 (kOutScale inverse)
//   osc3buf (LFO):      port LFO tables * 12
//   noisebuf:           unit noise * 0.21 (Bristol reset level:
//                       param 1e-6 * scale 1e-4 * int32 peak)
// Destinations: osc freq step += Bristol coefficient * source;
// osc PW scratch is wavetable samples (prophetdco.c width + *pwmb);
// filter mod scratch in Bristol units (filter engine mod input).

#include "prophet_voice.h"
#include <algorithm>
#include <cmath>

using namespace bristolvoice;

// ------------------------------------------------------------------
// ProphetGlobal: operateProphetPreops
// ------------------------------------------------------------------
void ProphetGlobal::setSampleRate(double sr)
{
    if (sr <= 0.0)
    {
        return;
    }
    sampleRate_ = sr;
    lfo_.setSampleRate(sr);
}

void ProphetGlobal::update(const ProphetVoice::Params& p)
{
    params_ = p;
    // LFO (sound[2], algo 16): rate param 0. No sync send in
    // prophetInit (unlike Pro-One), so free-running; min/max Hz are
    // lfo.c reset defaults.
    lfo_.setRate(p.lfoFreq);
    lfo_.setSync(false);
    lfo_.setMinHz(0.1f);
    lfo_.setMaxHz(20.0f);
    // Noise (sound[7]): unit white noise; Bristol levels applied
    // where the buffer is consumed (see header).
    noise_.setGain(1.0f);
    noise_.setPink(false);
}

void ProphetGlobal::render(int frames)
{
    if (frames <= 0)
    {
        return;
    }
    const ProphetVoice::Params& p = params_;
    float* tri = triBuf_.get(frames);
    float* sqr = sqrBuf_.get(frames);
    float* sine = sineBuf_.get(frames);
    float* ramp = rampBuf_.get(frames);
    float* osc3 = osc3Buf_.get(frames);
    float* rawNoise = rawNoiseBuf_.get(frames);
    float* wmod = wmodBuf_.get(frames);
    float* noiseOut = noiseBuf_.get(frames);

    // LFO merge: selected tri/square/ramp sum * 12, or sine * 12
    // when no wave switch is on (io[4] sine, bufmerge(tri,0,osc3,12)).
    lfo_.renderMulti(nullptr, tri, sqr, sine, ramp, frames);
    const bool anyWave = p.lfoTri || p.lfoSquare || p.lfoRamp;
    for (int i = 0; i < frames; ++i)
    {
        float v;
        if (anyWave)
        {
            v = (p.lfoTri ? tri[i] : 0.0f) + (p.lfoSquare ? sqr[i] : 0.0f) + (p.lfoRamp ? ramp[i] : 0.0f);
        }
        else
        {
            v = sine[i];
        }
        osc3[i] = v * 12.0f;
    }

    noise_.render(rawNoise, frames);
    for (int i = 0; i < frames; ++i)
    {
        const float internal = rawNoise[i] * 0.21f; // Bristol noisebuf
        // wmodbuf = noise * modmix * CC1 * 0.2
        //         + osc3 * (1 - modmix) * CC1
        wmod[i] = internal * p.wheelMix * p.modWheel * 0.2f + osc3[i] * (1.0f - p.wheelMix) * p.modWheel;
        // Mixer-ready noise (normalized like the Pro-One port:
        // uniform at gain 0.2 * knob; mix_n/mix_a ratio preserved).
        noiseOut[i] = rawNoise[i] * 0.2f * p.mixNoise;
    }
}

// ------------------------------------------------------------------
// ProphetVoice: operateOneProphet
// ------------------------------------------------------------------
void ProphetVoice::setSampleRate(double sr)
{
    if (sr <= 0.0)
    {
        return;
    }
    sampleRate_ = sr;
    filtEnv_.setSampleRate(sr);
    oscA_.setSampleRate(sr);
    oscB_.setSampleRate(sr);
    filter_.setSampleRate(sr);
    ampEnv_.setSampleRate(sr);
}

void ProphetVoice::update(const Params& p)
{
    params_ = p;

    // Filter ADSR (sound[3]): gain max (prophetInit 3,4,16383);
    // velocity tracking is the ADSR default (no 3,5 send), so the
    // gain is velocity scaled like the amp env.
    filtEnv_.setAttack(p.vcfAttack);
    filtEnv_.setDecay(p.vcfDecay);
    filtEnv_.setSustain(p.vcfSustain);
    filtEnv_.setRelease(p.vcfRelease);
    filtEnv_.setGain(p.velocity);

    // Osc B (sound[1]) then Osc A (sound[0]), Prophet DCO algo 8.
    // Osc A tune is the prophetInit constant 8192 (~0.5); Osc B
    // tune is the panel knob. No sine switch on either osc.
    oscB_.setTranspose(p.oscBTranspose);
    oscB_.setTune(p.oscBTune);
    oscB_.setRamp(p.oscBRamp);
    oscB_.setTriangle(p.oscBTri);
    oscB_.setSine(false);
    oscB_.setPwm(p.oscBPulse);
    oscB_.setSync(false);
    oscB_.setPulseWidth(p.oscBPW);
    oscB_.setSemitone(0);
    oscB_.setFineSemitone(0.5f);
    oscB_.setBend(0.5f);
    oscB_.setGain(1.0f);

    oscA_.setTranspose(p.oscATranspose);
    oscA_.setTune(0.5f);
    oscA_.setRamp(p.oscARamp);
    oscA_.setTriangle(false);
    oscA_.setSine(false);
    oscA_.setPwm(p.oscAPulse);
    oscA_.setSync(p.oscASync);
    oscA_.setPulseWidth(p.oscAPW);
    oscA_.setSemitone(0);
    oscA_.setFineSemitone(0.5f);
    oscA_.setBend(0.5f);
    oscA_.setGain(1.0f);

    // Filter (sound[4]): type 4 Huovilainen (prophetInit 4,4,4);
    // key tracking = panel switch / 2 (keyTracking sends v/2);
    // mod amount is pre-scaled into the mod buffer, so amount = 1.
    // Resonance clamped 0.95 in the engine (field fix).
    filter_.setCutoff(p.cutoff);
    filter_.setResonance(p.resonance);
    filter_.setModAmount(1.0f);
    filter_.setKeyTrack(p.vcfKbd ? 0.5f : 0.0f);
    filter_.setType(4);
    filter_.setGain(1.0f);

    // Amp ADSR (sound[5]): gain = Master Volume (param 4) *
    // velocity (param 5 default tracking on).
    ampEnv_.setAttack(p.vcaAttack);
    ampEnv_.setDecay(p.vcaDecay);
    ampEnv_.setSustain(p.vcaSustain);
    ampEnv_.setRelease(p.vcaRelease);
    ampEnv_.setGain(p.masterVolume * p.velocity);

    amp_.setGain(1.0f);
}

bool ProphetVoice::envelopeDone() const
{
    return ampEnv_.isDone();
}

void ProphetVoice::render(const float* gate, const float* trigger, const float* pitch, const float* wmod,
                          const float* noise, int frames, float* out)
{
    if (frames <= 0 || !out || !pitch)
    {
        return;
    }
    const Params& p = params_;
    const float pmFiltEnv = p.polyModFilt * 64.0f; // pm_filtenv
    const float pmOscB = p.polyModOscB * 64.0f;    // pm_oscb

    float* fenvBuf = fenvBuf_.get(frames);
    float* oscbBuf = oscbBuf_.get(frames);
    float* oscaBuf = oscaBuf_.get(frames);
    float* filtInBuf = filtInBuf_.get(frames);
    float* filtModBuf = filtModBuf_.get(frames);
    float* filtBuf = filtBuf_.get(frames);
    float* aenvBuf = aenvBuf_.get(frames);
    float* pitchModBuf = pitchModBuf_.get(frames);
    float* pwmModBuf = pwmModBuf_.get(frames);

    // --- Filter envelope (PolyMod source) -------------------------
    filtEnv_.render(gate, fenvBuf, frames);
    for (int i = 0; i < frames; ++i)
    {
        fenvBuf[i] *= 12.0f; // adsrbuf Bristol units
    }

    // Apply a step-domain freq mod to a pitch buffer: Bristol adds
    // the mod to the wavetable step (step = 1024 * freq / sr).
    auto applyStepMod = [&](const float* basePitch, const float* stepMod, float* outPitch) {
        for (int i = 0; i < frames; ++i)
        {
            if (stepMod[i] == 0.0f)
            {
                outPitch[i] = basePitch[i];
                continue;
            }
            const double freq = pitchToFreq(basePitch[i]);
            const double step = 1024.0 * freq / sampleRate_;
            const double ratio = 1.0 + (double) stepMod[i] / step;
            outPitch[i] = basePitch[i] + (float) (std::log2(std::max(0.01, ratio)) / 10.0);
        }
    };

    // --- Osc B ------------------------------------------------------
    // Base pitch: keyboard tracking, or Bristol's fixed freqbuf
    // constant 0.1 step; LFO switch scales the step by 0.25.
    // (Transpose/tune inside the DCO still apply, as in Bristol.)
    const float* pitchB = pitch;
    if (!p.oscBKbd || p.oscBLfo)
    {
        for (int i = 0; i < frames; ++i)
        {
            double step;
            if (p.oscBKbd)
            {
                step = 1024.0 * pitchToFreq(pitch[i]) / sampleRate_;
            }
            else
            {
                step = 0.1;
            }
            if (p.oscBLfo)
            {
                step *= 0.25;
            }
            pitchModBuf[i] = freqToPitch(step * sampleRate_ / 1024.0);
        }
        pitchB = pitchModBuf;
    }
    // WheelMod freq B: freqbuf += wmodbuf * 0.025. The step mod is
    // staged in filtInBuf scratch (overwritten by the mixer below).
    if (p.wmFreqB && wmod)
    {
        for (int i = 0; i < frames; ++i)
        {
            filtInBuf[i] = wmod[i] * 0.025f;
        }
        applyStepMod(pitchB, filtInBuf, filtModBuf);
        pitchB = filtModBuf;
    }
    // WheelMod PW B: scratch = wmodbuf * 16 (wavetable samples).
    for (int i = 0; i < frames; ++i)
    {
        pwmModBuf[i] = (p.wmPwB && wmod) ? wmod[i] * 16.0f : 0.0f;
    }
    oscB_.render(pitchB, trigger, pwmModBuf, nullptr, false, oscbBuf, frames);

    // --- Osc A (sync from osc B) ------------------------------------
    // PolyMod freq A: freqbuf += adsr * 0.04 * pm_filtenv
    //                          + oscb * 0.002 * pm_oscb (internal oscb)
    // WheelMod freq A: freqbuf += wmodbuf * 0.025
    bool freqModA = false;
    for (int i = 0; i < frames; ++i)
    {
        float step = 0.0f;
        if (p.pmFreqA)
        {
            step += fenvBuf[i] * 0.04f * pmFiltEnv + oscbBuf[i] * 24.0f * 0.002f * pmOscB;
        }
        if (p.wmFreqA && wmod)
        {
            step += wmod[i] * 0.025f;
        }
        filtInBuf[i] = step;
        freqModA = freqModA || step != 0.0f;
    }
    const float* pitchA = pitch;
    if (freqModA)
    {
        applyStepMod(pitch, filtInBuf, pitchModBuf);
        pitchA = pitchModBuf;
    }
    // PolyMod PW A: scratch = adsr * pm_filtenv + oscb * pm_oscb.
    // WheelMod PW A then OVERWRITES scratch with wmodbuf * 16
    // (bufmerge gain2 = 0), verbatim Bristol.
    for (int i = 0; i < frames; ++i)
    {
        float scratch = 0.0f;
        if (p.pmPwA)
        {
            scratch = fenvBuf[i] * pmFiltEnv + oscbBuf[i] * 24.0f * pmOscB;
        }
        if (p.wmPwA && wmod)
        {
            scratch = wmod[i] * 16.0f;
        }
        pwmModBuf[i] = scratch;
    }
    oscA_.render(pitchA, trigger, pwmModBuf, oscbBuf, p.oscASync, oscaBuf, frames);

    // --- Mixer -> filter ----------------------------------------------
    for (int i = 0; i < frames; ++i)
    {
        filtInBuf[i] = oscaBuf[i] * p.mixA + oscbBuf[i] * p.mixB + (noise ? noise[i] : 0.0f);
    }
    // Filter mod scratch: PolyMod filter (env scaled by f_envlevel)
    // + WheelMod filter (wmodbuf * 0.1 * CC1, CC1 twice verbatim).
    // With PolyMod-Filt off the filter envelope does not reach the
    // cutoff at all in Bristol; VCF-Env only scales this path.
    for (int i = 0; i < frames; ++i)
    {
        float scratch = 0.0f;
        if (p.pmFilter)
        {
            scratch += fenvBuf[i] * p.vcfEnv * pmFiltEnv * 0.05f + oscbBuf[i] * 24.0f * pmOscB * 0.001f;
        }
        if (p.wmFilter && wmod)
        {
            scratch += wmod[i] * 0.1f * p.modWheel;
        }
        filtModBuf[i] = scratch;
    }
    filter_.render(filtInBuf, filtModBuf, pitch, trigger, filtBuf, frames);

    // --- Amp envelope -> amplifier ------------------------------------
    ampEnv_.render(gate, aenvBuf, frames);
    amp_.render(filtBuf, aenvBuf, out, frames);
}
