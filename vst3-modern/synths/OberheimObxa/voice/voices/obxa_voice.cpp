/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// obxa_voice.cpp — Bristol - Oberheim OB-Xa voice (one layer).
// See obxa_voice.h. Mod buses keep Bristol bufmerge coefficients.
#include "obxa_voice.h"
#include <algorithm>
#include <cmath>

using namespace bristolvoice;

// ------------------------------------------------------------------
// ObxaGlobal: operateOBXPreops (per layer)
// ------------------------------------------------------------------
void ObxaGlobal::setSampleRate(double sr)
{
    if (sr <= 0.0)
    {
        return;
    }
    lfo_.setSampleRate(sr);
    modLfo_.setSampleRate(sr);
}

void ObxaGlobal::update(const ObxaVoice::Params& p)
{
    params_ = p;
    lfo_.setRate(p.lfoFreq);
    lfo_.setSync(false);
    lfo_.setMinHz(0.1f);
    lfo_.setMaxHz(20.0f);
    // Mod LFO (sound[8]): sine output only; sync = MULTI button.
    modLfo_.setRate(p.modLfoRate);
    modLfo_.setSync(p.multiLfo);
    modLfo_.setMinHz(0.1f);
    modLfo_.setMaxHz(20.0f);
    noise_.setGain(1.0f);
    noise_.setPink(false);
}

void ObxaGlobal::render(int frames, bool modTrigger)
{
    if (frames <= 0)
    {
        return;
    }
    const ObxaVoice::Params& p = params_;
    float* sine = sineBuf_.get(frames);
    float* sqr = sqrBuf_.get(frames);
    float* sh = shBuf_.get(frames);
    float* lfoOut = lfoBuf_.get(frames);
    float* noiseOut = noiseBuf_.get(frames);
    float* shIn = shInBuf_.get(frames);
    float* modOut = modBuf_.get(frames);
    float* trig = trigBuf_.get(frames);

    noise_.render(noiseOut, frames);
    for (int i = 0; i < frames; ++i)
    {
        shIn[i] = noiseOut[i] * 0.21f;
    }

    // Main LFO global only when MULTI is off (operateOBXPreops);
    // with MULTI on each voice renders its own (operateOneOBX).
    if (!p.multiLfo)
    {
        lfo_.renderMultiSH(shIn, sine, sqr, sh, frames);
        if (p.lfoSine || p.lfoSquare || p.lfoSH)
        {
            for (int i = 0; i < frames; ++i)
            {
                float v = 0.0f;
                if (p.lfoSine)
                {
                    v += sine[i];
                }
                if (p.lfoSquare)
                {
                    v += sqr[i];
                }
                if (p.lfoSH)
                {
                    v += sh[i] * 0.1f;
                }
                lfoOut[i] = v;
            }
        }
    }

    // Mod LFO sine (io[4] = modsine). Trigger resets phase when
    // sync is on (MULTI); trigger is a one-sample pulse on
    // note-on, supplied by the processor.
    for (int i = 0; i < frames; ++i)
    {
        trig[i] = (modTrigger && i == 0) ? 1.0f : 0.0f;
    }
    modLfo_.renderMulti(trig, nullptr, nullptr, modOut, nullptr, frames);
}

// ------------------------------------------------------------------
// ObxaVoice: operateOneOBX
// ------------------------------------------------------------------
void ObxaVoice::setSampleRate(double sr)
{
    if (sr <= 0.0)
    {
        return;
    }
    sampleRate_ = sr;
    filtEnv_.setSampleRate(sr);
    osc1_.setSampleRate(sr);
    osc2_.setSampleRate(sr);
    filter_.setSampleRate(sr);
    ampEnv_.setSampleRate(sr);
    voiceLfo_.setSampleRate(sr);
}

void ObxaVoice::update(const Params& p)
{
    params_ = p;
    const float relOverride = 20.0f / 16383.0f; // Reset (obxaDecay)

    filtEnv_.setAttack(p.vcfAttack);
    filtEnv_.setDecay(p.vcfDecay);
    filtEnv_.setSustain(p.vcfSustain);
    filtEnv_.setRelease(p.reset ? relOverride : p.vcfRelease);
    filtEnv_.setGain(p.velocity);

    osc1_.setTranspose(p.osc1Transpose);
    osc1_.setTune(0.5f);
    osc1_.setRamp(p.osc1Saw);
    osc1_.setTriangle(p.osc1Tri);
    osc1_.setSine(false);
    osc1_.setPwm(p.osc1Pulse);
    osc1_.setSync(false);
    osc1_.setPulseWidth(p.osc1PW);
    osc1_.setSemitone(0);
    osc1_.setFineSemitone(0.5f);
    osc1_.setBend(0.5f); // bend is pitch-wheel event, not DCO bend
    osc1_.setGain(1.0f);

    osc2_.setTranspose(2);
    osc2_.setTune(0.5f);
    osc2_.setRamp(p.osc2Saw);
    osc2_.setTriangle(p.osc2Tri);
    osc2_.setSine(false);
    osc2_.setPwm(p.osc2Pulse);
    osc2_.setSync(p.sync);
    osc2_.setPulseWidth(p.osc2PW);
    osc2_.setSemitone(p.osc2Tune);
    osc2_.setFineSemitone(p.osc2Detune);
    osc2_.setBend(0.5f);
    osc2_.setGain(1.0f);

    filter_.setCutoff(p.vcfKbd ? 1.0f : p.cutoff);
    filter_.setResonance(p.resonance);
    filter_.setModAmount(p.modLevel);
    filter_.setKeyTrack(p.vcfKbd ? 1.0f : 0.0f);
    filter_.setType(4);
    filter_.setGain(1.0f);
    filter_.setRemix(p.filter12_24 ? 1.0f : 0.0f); // obxaFilter

    ampEnv_.setAttack(p.vcaAttack);
    ampEnv_.setDecay(p.vcaDecay);
    ampEnv_.setSustain(p.vcaSustain);
    ampEnv_.setRelease(p.reset ? relOverride : p.vcaRelease);
    ampEnv_.setGain(p.masterVolume * p.velocity);
    amp_.setGain(1.0f);

    voiceLfo_.setRate(p.lfoFreq);
    voiceLfo_.setSync(false);
    voiceLfo_.setMinHz(0.1f);
    voiceLfo_.setMaxHz(20.0f);
}

bool ObxaVoice::envelopeDone() const
{
    return ampEnv_.isDone();
}

void ObxaVoice::render(const float* gate, const float* trigger, const float* pitch, const float* lfo,
                       const float* noise, const float* modSine, int frames, float* out)
{
    if (frames <= 0 || !out || !pitch)
    {
        return;
    }
    const Params& p = params_;

    float* fenvBuf = fenvBuf_.get(frames);
    float* osc1Buf = osc1Buf_.get(frames);
    float* osc2Buf = osc2Buf_.get(frames);
    float* filtInBuf = filtInBuf_.get(frames);
    float* filtModBuf = filtModBuf_.get(frames);
    float* filtBuf = filtBuf_.get(frames);
    float* aenvBuf = aenvBuf_.get(frames);
    float* pitchModBuf = pitchModBuf_.get(frames);
    float* pwmModBuf = pwmModBuf_.get(frames);
    float* stepModBuf = stepModBuf_.get(frames);

    // MULTI LFO: per-voice main LFO (operateOneOBX branch).
    const float* lfoBuf = lfo;
    if (p.multiLfo)
    {
        float* sine = sineBuf_.get(frames);
        float* sqr = sqrBuf_.get(frames);
        float* sh = shBuf_.get(frames);
        float* shIn = shInBuf_.get(frames);
        float* vlfo = voiceLfoBuf_.get(frames);
        for (int i = 0; i < frames; ++i)
        {
            shIn[i] = noise ? noise[i] * 0.21f : 0.0f;
        }
        voiceLfo_.renderMultiSH(shIn, sine, sqr, sh, frames);
        if (p.lfoSine || p.lfoSquare || p.lfoSH)
        {
            for (int i = 0; i < frames; ++i)
            {
                float v = 0.0f;
                if (p.lfoSine)
                {
                    v += sine[i];
                }
                if (p.lfoSquare)
                {
                    v += sqr[i];
                }
                if (p.lfoSH)
                {
                    v += sh[i] * 0.1f;
                }
                vlfo[i] = v;
            }
        }
        lfoBuf = vlfo;
    }

    filtEnv_.render(gate, fenvBuf, frames);
    for (int i = 0; i < frames; ++i)
    {
        fenvBuf[i] *= 12.0f; // adsrbuf Bristol units
    }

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

    const float wheel = p.modLfoDepth * p.modWheel; // wheelmod*CC1

    // --- Osc1 ----------------------------------------------------
    bool freqMod1 = false;
    for (int i = 0; i < frames; ++i)
    {
        float step = 0.0f;
        if (p.fmOsc1 && lfoBuf)
        {
            step += lfoBuf[i] * p.fmDepth * 0.4f;
        }
        if (p.modOsc1 && modSine)
        {
            step += modSine[i] * wheel * 0.6f;
        }
        stepModBuf[i] = step;
        freqMod1 = freqMod1 || step != 0.0f;
        float pwm = (p.pwmOsc1 && lfoBuf) ? lfoBuf[i] * p.pwmDepth * 128.0f : 0.0f;
        if (p.modPwm && modSine)
        {
            pwm += modSine[i] * wheel * 512.0f;
        }
        pwmModBuf[i] = pwm;
    }
    const float* pitch1 = pitch;
    if (freqMod1)
    {
        applyStepMod(pitch, stepModBuf, pitchModBuf);
        pitch1 = pitchModBuf;
    }
    osc1_.render(pitch1, trigger, pwmModBuf, nullptr, false, osc1Buf, frames);

    // --- Osc2 ----------------------------------------------------
    bool freqMod2 = false;
    for (int i = 0; i < frames; ++i)
    {
        float step = 0.0f;
        if (p.fmOsc2 && lfoBuf)
        {
            step += lfoBuf[i] * p.fmDepth * 0.4f;
        }
        if (p.osc1Env)
        {
            step += fenvBuf[i] * p.fmDepth; // adsrbuf * d_mod1
        }
        if (p.modOsc2 && modSine)
        {
            step += modSine[i] * wheel * 0.6f;
        }
        stepModBuf[i] = step;
        freqMod2 = freqMod2 || step != 0.0f;
        float pwm = (p.pwmOsc2 && lfoBuf) ? lfoBuf[i] * p.pwmDepth * 128.0f : 0.0f;
        if (p.modPwm && modSine)
        {
            pwm += modSine[i] * wheel * 512.0f;
        }
        pwmModBuf[i] = pwm;
    }
    const float* pitch2 = pitch;
    if (freqMod2)
    {
        applyStepMod(pitch, stepModBuf, pitchModBuf);
        pitch2 = pitchModBuf;
    }
    osc2_.render(pitch2, trigger, pwmModBuf, osc1Buf, p.sync, osc2Buf, frames);

    // --- Mixer ---------------------------------------------------
    float osc2Gain = 0.0f;
    if (p.mixOsc2Half && p.mixOsc2Full)
    {
        osc2Gain = 1.0f;
    }
    else if (p.mixOsc2Half)
    {
        osc2Gain = 0.25f;
    }
    else if (p.mixOsc2Full)
    {
        osc2Gain = 0.5f;
    }
    const float noiseGain = p.mixNoise ? 0.4f * 0.21f / 24.0f : 0.0f;

    for (int i = 0; i < frames; ++i)
    {
        filtInBuf[i] = (p.mixOsc1 ? osc1Buf[i] : 0.0f) + osc2Buf[i] * osc2Gain + (noise ? noise[i] * noiseGain : 0.0f);
    }

    for (int i = 0; i < frames; ++i)
    {
        float scratch = fenvBuf[i] * 1.5f;
        if (p.fmFilt && lfoBuf)
        {
            scratch += lfoBuf[i] * p.fmDepth * 1.5f;
        }
        filtModBuf[i] = scratch;
    }
    filter_.render(filtInBuf, filtModBuf, pitch, trigger, filtBuf, frames);

    // --- Amp envelope (+ tremolo) --------------------------------
    ampEnv_.render(gate, aenvBuf, frames);
    if (p.tremolo && lfoBuf)
    {
        for (int i = 0; i < frames; ++i)
        {
            aenvBuf[i] += lfoBuf[i] * p.pwmDepth * 0.4f;
        }
    }
    amp_.render(filtBuf, aenvBuf, out, frames);
}
