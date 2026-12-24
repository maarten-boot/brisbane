/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// jupiter_voice.cpp — Bristol - Roland Jupiter-8 voice (one layer).
// See jupiter_voice.h. Mod-bus coefficients are bristoljupiter.c's
// bufmerge coefficients; envelope buffers are scaled to Bristol
// units (ported ADSR 0..~0.92 * 12) where Bristol adds them into
// freq/filter steps, and DCO audio is port scale (Bristol /24).
#include "jupiter_voice.h"
#include <algorithm>
#include <cmath>

using namespace bristolvoice;

namespace {
// LFO delay ADSR fixed stages (jupiterInit): attack = delay
// slider, decay 16000/16383, sustain 1000/16383, release 1.0,
// gain 12000/16383.
void setupDelayEnv(adsr::AdsrEnvelope& e, float delay)
{
    e.setAttack(delay);
    e.setDecay(16000.0f / 16383.0f);
    e.setSustain(1000.0f / 16383.0f);
    e.setRelease(1.0f);
    e.setGain(12000.0f / 16383.0f);
}
int lfoWaveform(int w) // jupiterLFOwave: tri, ramp, sqr, s&h
{
    switch (w)
    {
        case 1:
            return lfo::kRamp;
        case 2:
            return lfo::kSquare;
        case 3:
            return lfo::kSandH;
        default:
            return lfo::kTri;
    }
}
void setupLfo1(lfo::Lfo& l, const JupiterVoice::Params& p)
{
    l.setRate(p.lfoRate);
    l.setWaveform(lfoWaveform(p.lfoWave));
    l.setSync(false);
    l.setMinHz(0.1f);
    l.setMaxHz(20.0f);
}
} // namespace

// ---------------------------------------------------------------- global
void JupiterGlobal::setSampleRate(double sr)
{
    if (sr <= 0)
    {
        return;
    }
    lfo1_.setSampleRate(sr);
    lfo2_.setSampleRate(sr);
    lfo1Delay_.setSampleRate(sr);
    lfo2Delay_.setSampleRate(sr);
}
void JupiterGlobal::update(const JupiterVoice::Params& p)
{
    params_ = p;
    setupLfo1(lfo1_, p);
    setupDelayEnv(lfo1Delay_, p.lfoDelay);
    // LFO2: sine only, rate = lfo.c reset (3 Hz; no panel device)
    lfo2_.setRate(0.526f);
    lfo2_.setWaveform(lfo::kSine);
    lfo2_.setSync(false);
    lfo2_.setMinHz(0.1f);
    lfo2_.setMaxHz(20.0f);
    setupDelayEnv(lfo2Delay_, p.lfo2Delay);
    noise_.setGain(1.0f);
    noise_.setPink(p.pinkNoise);
    noise_.setPinkAmount(4096.0f / 16383.0f); // jupiterInit (10,2)
}
void JupiterGlobal::render(int frames, bool gateHeld)
{
    if (frames <= 0)
    {
        return;
    }
    float* raw = rawBuf_.get(frames);
    float* delay = delayBuf_.get(frames);
    float* gate = gateBuf_.get(frames);
    float* lfo1 = lfo1Buf_.get(frames);
    float* lfo2 = lfo2Buf_.get(frames);
    float* noise = noiseBuf_.get(frames);
    for (int i = 0; i < frames; ++i)
    {
        gate[i] = gateHeld ? 1.0f : 0.0f;
    }
    noise_.render(noise, frames);
    for (int i = 0; i < frames; ++i)
    {
        noise[i] *= 0.21f / 24.0f;
    }
    // UNI LFO1 (jupiterPreops) + delay envelope
    lfo1_.render(noise, nullptr, raw, frames);
    lfo1Delay_.render(gate, delay, frames);
    for (int i = 0; i < frames; ++i)
    {
        lfo1[i] = raw[i] * delay[i];
    }
    // LFO2 sine through its delay envelope
    lfo2_.render(nullptr, nullptr, raw, frames);
    lfo2Delay_.render(gate, delay, frames);
    for (int i = 0; i < frames; ++i)
    {
        lfo2[i] = raw[i] * delay[i];
    }
}

// ---------------------------------------------------------------- voice
void JupiterVoice::setSampleRate(double sr)
{
    if (sr <= 0)
    {
        return;
    }
    sampleRate_ = sr;
    lfo1_.setSampleRate(sr);
    lfoDelayEnv_.setSampleRate(sr);
    adsr1_.setSampleRate(sr);
    adsr2_.setSampleRate(sr);
    osc1_.setSampleRate(sr);
    osc2_.setSampleRate(sr);
    filter_.setSampleRate(sr);
}
void JupiterVoice::update(const Params& p)
{
    params_ = p;
    setupLfo1(lfo1_, p);
    setupDelayEnv(lfoDelayEnv_, p.lfoDelay);
    adsr1_.setAttack(p.adsr1A);
    adsr1_.setDecay(p.adsr1D);
    adsr1_.setSustain(p.adsr1S);
    adsr1_.setRelease(p.adsr1R);
    adsr1_.setGain(p.adsr1Kbd != 0.0f ? p.velocity : 1.0f);
    adsr1_.setRezero(p.env1Rezero || p.adsr1Kbd != 0.0f);
    adsr1_.setConditional(p.env1Cond);
    adsr2_.setAttack(p.adsr2A);
    adsr2_.setDecay(p.adsr2D);
    adsr2_.setSustain(p.adsr2S);
    adsr2_.setRelease(p.adsr2R);
    adsr2_.setGain(p.adsr2Kbd != 0.0f ? p.velocity : 1.0f);
    adsr2_.setRezero(p.env2Rezero || p.adsr2Kbd != 0.0f);
    adsr2_.setConditional(p.env2Cond);
    osc1_.setGains(p.osc1_16 ? 1.0f : 0.0f, p.osc1_8 ? 1.0f : 0.0f, p.osc1_4 ? 1.0f : 0.0f, p.osc1_2 ? 1.0f : 0.0f,
                   p.osc1Tri ? 1.0f : 0.0f, p.osc1Ramp ? 1.0f : 0.0f, p.osc1Pulse ? 1.0f : 0.0f,
                   p.osc1Square ? 1.0f : 0.0f, 0.0f);
    osc1_.setPulseWidth(p.pw);
    osc1_.setTune(0.5f);
    osc2_.setGains(p.osc2_16 ? 1.0f : 0.0f, p.osc2_8 ? 1.0f : 0.0f, p.osc2_4 ? 1.0f : 0.0f, p.osc2_2 ? 1.0f : 0.0f,
                   p.osc2Tri ? 1.0f : 0.0f, p.osc2Ramp ? 1.0f : 0.0f, p.osc2Pulse ? 1.0f : 0.0f, 0.0f,
                   p.osc2Sub ? 1.0f : 0.0f);
    osc2_.setPulseWidth(p.pw);
    osc2_.setTune(p.osc2Tune);
    hpf_.setCutoff(p.hpf);
    filter_.setCutoff(p.cutoff);
    filter_.setResonance(p.resonance);
    filter_.setModAmount(1.0f); // jupiterInit (6,2) = 16383
    filter_.setKeyTrack(p.vcfKbd);
    // jupiterFilter: LP24 = type4/mode0, HP = type0/mode1, BP = type0/mode2
    filter_.setType(p.vcfMode == 0 ? 4 : 0);
    filter_.setMode(p.vcfMode);
    filter_.setGain(1.0f);
    amp_.setGain(1.0f);
    noise_.setGain(1.0f);
    noise_.setPink(p.pinkNoise);
    noise_.setPinkAmount(4096.0f / 16383.0f);
}
bool JupiterVoice::envelopeDone() const
{
    return adsr2_.isDone();
}

void JupiterVoice::render(const float* gate, const float* trigger, const float* pitch, const float* lfo1Global,
                          const float* noiseGlobal, const float* lfo2, int frames, float* out)
{
    if (frames <= 0 || !out || !pitch)
    {
        return;
    }
    const Params& p = params_;
    float* lfoRaw = lfoRaw_.get(frames);
    float* lfo1Buf = lfo1Buf_.get(frames);
    float* delayBuf = delayBuf_.get(frames);
    float* noiseBuf = noiseBuf_.get(frames);
    float* adsr1Buf = adsr1Buf_.get(frames);
    float* adsr2Buf = adsr2Buf_.get(frames);
    float* pwmBuf = pwmBuf_.get(frames);
    float* stepBuf = stepBuf_.get(frames);
    float* pitch1 = pitch1Buf_.get(frames);
    float* pitch2 = pitch2Buf_.get(frames);
    float* osc1Buf = osc1Buf_.get(frames);
    float* osc2Buf = osc2Buf_.get(frames);
    float* syncBuf = syncBuf_.get(frames);
    float* mixBuf = mixBuf_.get(frames);
    float* filtMod = filtModBuf_.get(frames);
    float* filtBuf = filtBuf_.get(frames);
    float* ampMod = ampModBuf_.get(frames);
    float* prevDco2 = prevDco2_.get(frames);

    // Noise (per voice unless UNI)
    const float* noise = noiseBuf;
    if (p.noiseUni && noiseGlobal)
    {
        noise = noiseGlobal;
    }
    else
    {
        noise_.render(noiseBuf, frames);
        for (int i = 0; i < frames; ++i)
        {
            noiseBuf[i] *= 0.21f / 24.0f;
        }
    }
    // LFO1 (per voice unless UNI), through delay envelope
    const float* lfo1 = lfo1Buf;
    if (p.lfoUni && lfo1Global)
    {
        lfo1 = lfo1Global;
    }
    else
    {
        lfo1_.render(noise, nullptr, lfoRaw, frames);
        lfoDelayEnv_.render(gate, delayBuf, frames);
        for (int i = 0; i < frames; ++i)
        {
            lfo1Buf[i] = lfoRaw[i] * delayBuf[i];
        }
    }
    // ADSRs; env-invert negates ADSR1 (operateOneJupiter)
    adsr1_.render(gate, adsr1Buf, frames);
    adsr2_.render(gate, adsr2Buf, frames);
    if (p.envInv)
    {
        for (int i = 0; i < frames; ++i)
        {
            adsr1Buf[i] = -adsr1Buf[i];
        }
    }

    // PWM buffer: pw = pwmLvl*100 (126,16); env1/LFO1/manual source
    const float pwAmt = p.pwmLvl * 100.0f;
    for (int i = 0; i < frames; ++i)
    {
        if (pwAmt == 0.0f)
        {
            pwmBuf[i] = 0.0f;
        }
        else if (p.pwmSrc == 0)
        {
            pwmBuf[i] = adsr1Buf[i] * 12.0f * pwAmt;
        }
        else if (p.pwmSrc == 1)
        {
            pwmBuf[i] = lfo1[i] * pwAmt;
        }
        else
        {
            pwmBuf[i] = pwAmt;
        }
    }
    auto applyStepMod = [&](const float* stepMod, float* outPitch) {
        for (int i = 0; i < frames; ++i)
        {
            if (stepMod[i] == 0.0f)
            {
                outPitch[i] = pitch[i];
                continue;
            }
            const double freq = pitchToFreq(pitch[i]);
            const double step = 1024.0 * freq / sampleRate_;
            const double ratio = 1.0 + (double) stepMod[i] / step;
            outPitch[i] = pitch[i] + (float) (std::log2(std::max(0.01, ratio)) / 10.0);
        }
    };
    const float bend = (p.bendWheel - 0.5f) * 2.0f;
    // --- DCO1 -----------------------------------------------------
    for (int i = 0; i < frames; ++i)
    {
        float step = 0.0f;
        if (p.xmodLvl != 0.0f)
        {
            if (p.xmodEnv)
            {
                prevDco2[i] *= 0.05f; // in place, as Bristol
                step += prevDco2[i] * 24.0f * adsr1Buf[i] * 12.0f;
            }
            else
            {
                step += prevDco2[i] * 24.0f * (p.xmodLvl * 0.4f);
            }
        }
        if (p.modOscSel != 0) // FREQ_MOD_VCO1
        {
            step += lfo1[i] * (p.modLfoLvl * 0.05f) + adsr1Buf[i] * 12.0f * p.modEnvLvl;
        }
        if (p.modEnable)
        {
            if (p.lfo2VcoEn && lfo2)
            {
                step += lfo2[i] * (p.lfo2VcoDepth * 0.1f);
            }
            if (p.bendVco1En)
            {
                step += bend * (p.bendVcoDepth * 2.0f);
            }
        }
        stepBuf[i] = step;
    }
    applyStepMod(stepBuf, pitch1);
    // Sync: 0 = osc1 syncs to osc2 (previous block sync-out),
    // 2 = osc2 syncs to osc1 (this block), 1 = off. Bristol
    // renders DCO1 first with syncbuf from DCO2's last block.
    const float* syncIn1 = (p.sync == 2) ? syncBuf : nullptr;
    osc1_.render(pitch1, trigger, pwmBuf, syncIn1, p.sync == 0 ? syncBuf : nullptr, osc1Buf, frames);
    // --- DCO2 -----------------------------------------------------
    for (int i = 0; i < frames; ++i)
    {
        float step = 0.0f;
        if (p.modOscSel != 2) // FREQ_MOD_VCO2
        {
            step += lfo1[i] * (p.modLfoLvl * 0.05f) + adsr1Buf[i] * 12.0f * p.modEnvLvl;
        }
        if (p.modEnable)
        {
            if (p.lfo2VcoEn && lfo2)
            {
                step += lfo2[i] * (p.lfo2VcoDepth * 0.1f);
            }
            if (p.bendVco2En)
            {
                step += bend * (p.bendVcoDepth * 2.0f);
            }
        }
        stepBuf[i] = step;
    }
    applyStepMod(stepBuf, pitch2);
    const float* syncIn2 = (p.sync == 0) ? syncBuf : nullptr;
    osc2_.render(pitch2, trigger, pwmBuf, syncIn2, p.sync == 2 ? syncBuf : nullptr, osc2Buf, frames);
    for (int i = 0; i < frames; ++i)
    {
        prevDco2[i] = osc2Buf[i];
    }
    if (p.noiseOn)
    {
        for (int i = 0; i < frames; ++i)
        {
            osc2Buf[i] += noise[i];
        }
    }
    // Mix: lmix=(1-mix)*5, rmix=mix*5 (port: /5)
    for (int i = 0; i < frames; ++i)
    {
        mixBuf[i] = osc1Buf[i] * (1.0f - p.mix) + osc2Buf[i] * p.mix;
    }
    hpf_.render(mixBuf, trigger, mixBuf, frames);
    // --- VCF ------------------------------------------------------
    for (int i = 0; i < frames; ++i)
    {
        float mod = 0.0f;
        if (p.vcfEnvLvl != 0.0f)
        {
            mod += (p.vcfEnvSel ? adsr2Buf[i] : adsr1Buf[i]) * 12.0f * p.vcfEnvLvl;
        }
        mod += lfo1[i] * (p.vcfLfo * 0.7f) * 12.0f;
        if (p.modEnable)
        {
            if (p.lfo2VcfEn && lfo2)
            {
                mod += lfo2[i] * (p.lfo2VcfDepth * 0.5f) * 12.0f;
            }
            if (p.bendVcfEn)
            {
                mod += bend * (p.bendVcfDepth * 2.0f) * 12.0f;
            }
        }
        filtMod[i] = mod;
    }
    filter_.render(mixBuf, filtMod, pitch, trigger, filtBuf, frames);
    // --- VCA ------------------------------------------------------
    for (int i = 0; i < frames; ++i)
    {
        ampMod[i] = adsr2Buf[i] * p.vcaEnv + lfo1[i] * p.vcaLfo;
    }
    amp_.render(filtBuf, ampMod, out, frames);
}
