/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// obx_voice.cpp — Bristol - Oberheim OB-X voice.
// See obx_voice.h. Mod buses keep Bristol bufmerge coefficients:
//   LFO freq mod:  step += lfo * d_mod1 * 0.4   (step units)
//   LFO PWM mod:   scratch = lfo * d_mod2 * 128 (wavetable samples)
//   Crossmod:      osc2 step += osc1 audio (internal, port*24) * 0.4
//   Filter mod:    scratch = env (internal, port*12) * 1.5
//                          + lfo * d_mod1 * 1.5
//   Noise:         Bristol noisebuf = unit * 0.21 internal,
//                  /24 to port scale in the mixer.

#include "obx_voice.h"
#include <algorithm>
#include <cmath>

using namespace bristolvoice;

// ------------------------------------------------------------------
// ObxGlobal: operateOBXPreops
// ------------------------------------------------------------------
void ObxGlobal::setSampleRate(double sr)
{
    if (sr <= 0.0)
    {
        return;
    }
    sampleRate_ = sr;
    lfo_.setSampleRate(sr);
}

void ObxGlobal::update(const ObxVoice::Params& p)
{
    params_ = p;
    // LFO (sound[2], algo 16): rate param 0; no sync send in
    // obxInit, free-running; min/max Hz are lfo.c reset defaults.
    lfo_.setRate(p.lfoFreq);
    lfo_.setSync(false);
    lfo_.setMinHz(0.1f);
    lfo_.setMaxHz(20.0f);
    noise_.setGain(1.0f);
    noise_.setPink(false);
}

void ObxGlobal::render(int frames)
{
    if (frames <= 0)
    {
        return;
    }
    const ObxVoice::Params& p = params_;
    float* sine = sineBuf_.get(frames);
    float* sqr = sqrBuf_.get(frames);
    float* sh = shBuf_.get(frames);
    float* lfoOut = lfoBuf_.get(frames);
    float* noiseOut = noiseBuf_.get(frames);
    float* shIn = shInBuf_.get(frames);

    // Noise first (preops order); S&H samples the Bristol noise
    // buffer (unit * 0.21 internal).
    noise_.render(noiseOut, frames);
    for (int i = 0; i < frames; ++i)
    {
        shIn[i] = noiseOut[i] * 0.21f;
    }

    lfo_.renderMultiSH(shIn, sine, sqr, sh, frames);

    // Merge only when a wave switch is on; all off keeps the
    // previous lfo buffer contents (verbatim Bristol). A freshly
    // grown buffer reads as the zero-initialized Bristol buffer.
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

// ------------------------------------------------------------------
// ObxVoice: operateOneOBX
// ------------------------------------------------------------------
void ObxVoice::setSampleRate(double sr)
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
}

void ObxVoice::update(const Params& p)
{
    params_ = p;
    // Reset button (obxDecay): releases forced to 20/16383 while
    // on; the knob values are restored by dispatch when it goes
    // off, so only the effective release changes here.
    const float relOverride = 20.0f / 16383.0f;

    // Filter ADSR (sound[3]): gain max (obxInit 3,4,16383).
    filtEnv_.setAttack(p.vcfAttack);
    filtEnv_.setDecay(p.vcfDecay);
    filtEnv_.setSustain(p.vcfSustain);
    filtEnv_.setRelease(p.reset ? relOverride : p.vcfRelease);
    filtEnv_.setGain(p.velocity);

    // Osc1 (sound[0]): transpose knob, tune constant 8192 (~0.5),
    // bend from the Mods slider (0,11), gain max.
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
    osc1_.setBend(p.bendOsc1);
    osc1_.setGain(1.0f);

    // Osc2 (sound[1]): no transpose (param 1 never sent, reset
    // factor 1), tune knob = semitones (param 9), detune knob =
    // fine semitone (param 10), sync switch (param 7).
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
    osc2_.setBend(p.bendOsc2);
    osc2_.setGain(1.0f);

    // Filter (sound[4], B_FILTER2): type 4 (obxInit 4,4,4), pole
    // remix 0.25 (4,7,4096), Mod amount = ModLevel knob (4,2).
    // KBD on sends (4,3,1): getcoff(c,1) = 4*cfreq/sr regardless
    // of cutoff; mapped as keyTrack 1 with cutoff forced 1 in
    // the ported filter's coff formula. KBD off: keyTrack 0,
    // coff = cutoff^2 * 20000/sr (getcoff(c,0)).
    filter_.setCutoff(p.vcfKbd ? 1.0f : p.cutoff);
    filter_.setResonance(p.resonance);
    filter_.setModAmount(p.modLevel);
    filter_.setKeyTrack(p.vcfKbd ? 1.0f : 0.0f);
    filter_.setType(4);
    filter_.setGain(1.0f);
    filter_.setRemix(0.25f);

    // Amp ADSR (sound[5]): gain = Master Volume (param 4).
    ampEnv_.setAttack(p.vcaAttack);
    ampEnv_.setDecay(p.vcaDecay);
    ampEnv_.setSustain(p.vcaSustain);
    ampEnv_.setRelease(p.reset ? relOverride : p.vcaRelease);
    ampEnv_.setGain(p.masterVolume * p.velocity);

    amp_.setGain(1.0f);
}

bool ObxVoice::envelopeDone() const
{
    return ampEnv_.isDone();
}

void ObxVoice::render(const float* gate, const float* trigger, const float* pitch, const float* lfo, const float* noise,
                      int frames, float* out)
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

    // --- Filter envelope -------------------------------------------
    filtEnv_.render(gate, fenvBuf, frames);
    for (int i = 0; i < frames; ++i)
    {
        fenvBuf[i] *= 12.0f; // adsrbuf Bristol units
    }

    // Apply a step-domain freq mod to a pitch buffer (Bristol
    // bufmerge into freqbuf, step = 1024 * freq / sr).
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

    // --- Osc1 --------------------------------------------------------
    bool freqMod1 = false;
    for (int i = 0; i < frames; ++i)
    {
        float step = 0.0f;
        if (p.fmOsc1 && lfo)
        {
            step = lfo[i] * p.fmDepth * 0.4f;
        }
        stepModBuf[i] = step;
        freqMod1 = freqMod1 || step != 0.0f;
        pwmModBuf[i] = (p.pwmOsc1 && lfo) ? lfo[i] * p.pwmDepth * 128.0f : 0.0f;
    }
    const float* pitch1 = pitch;
    if (freqMod1)
    {
        applyStepMod(pitch, stepModBuf, pitchModBuf);
        pitch1 = pitchModBuf;
    }
    osc1_.render(pitch1, trigger, pwmModBuf, nullptr, false, osc1Buf, frames);

    // --- Osc2 (sync source Osc1, crossmod from Osc1 audio) ----------
    bool freqMod2 = false;
    for (int i = 0; i < frames; ++i)
    {
        float step = 0.0f;
        if (p.fmOsc2 && lfo)
        {
            step += lfo[i] * p.fmDepth * 0.4f;
        }
        if (p.crossMod)
        {
            step += osc1Buf[i] * 24.0f * 0.4f; // internal osc1 * 0.4
        }
        stepModBuf[i] = step;
        freqMod2 = freqMod2 || step != 0.0f;
        pwmModBuf[i] = (p.pwmOsc2 && lfo) ? lfo[i] * p.pwmDepth * 128.0f : 0.0f;
    }
    const float* pitch2 = pitch;
    if (freqMod2)
    {
        applyStepMod(pitch, stepModBuf, pitchModBuf);
        pitch2 = pitchModBuf;
    }
    osc2_.render(pitch2, trigger, pwmModBuf, osc1Buf, p.sync, osc2Buf, frames);

    // --- Mixer switches -> filter -------------------------------------
    // Osc2 half/full/both gains 0.25/0.5/1.0; noise 0.2/0.4/0.8 of
    // the Bristol noise buffer (unit*0.21 internal, /24 port).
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
    float noiseGain = 0.0f;
    if (p.mixNoiseHalf && p.mixNoiseFull)
    {
        noiseGain = 0.8f;
    }
    else if (p.mixNoiseHalf)
    {
        noiseGain = 0.2f;
    }
    else if (p.mixNoiseFull)
    {
        noiseGain = 0.4f;
    }
    noiseGain *= 0.21f / 24.0f;

    for (int i = 0; i < frames; ++i)
    {
        filtInBuf[i] = (p.mixOsc1 ? osc1Buf[i] : 0.0f) + osc2Buf[i] * osc2Gain + (noise ? noise[i] * noiseGain : 0.0f);
    }

    // Filter mod scratch: env * 1.5 + LFO FM-Filt * d_mod1 * 1.5.
    for (int i = 0; i < frames; ++i)
    {
        float scratch = fenvBuf[i] * 1.5f;
        if (p.fmFilt && lfo)
        {
            scratch += lfo[i] * p.fmDepth * 1.5f;
        }
        filtModBuf[i] = scratch;
    }
    filter_.render(filtInBuf, filtModBuf, pitch, trigger, filtBuf, frames);

    // --- Amp envelope -> amplifier -------------------------------------
    ampEnv_.render(gate, aenvBuf, frames);
    amp_.render(filtBuf, aenvBuf, out, frames);
}
