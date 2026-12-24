/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// polysix_voice.cpp — see polysix_voice.h for the Bristol mapping.
#include "polysix_voice.h"
#include <algorithm>
#include <cmath>

using namespace bristolvoice;

void PolysixGlobal::setSampleRate(double sr)
{
    sampleRate_ = sr > 0.0 ? sr : 44100.0;
    mgLfo_.setSampleRate(sampleRate_);
    pwmLfo_.setSampleRate(sampleRate_);
    lfoEnv_.setSampleRate(sampleRate_);
}

void PolysixGlobal::update(const PolysixVoice::Params& p)
{
    params_ = p;
    mgLfo_.setRate(p.lfoFreq);
    mgLfo_.setWaveform(0);        // tri, io[1]
    pwmLfo_.setRate(p.oscTuning); // (10,0) verbatim, see header
    pwmLfo_.setWaveform(0);       // tri, io[1]
    // LFO delay ADSR (sound[8]): attack = LFO-Delay, decay
    // 12000/16383 and sustain 1 (poly6Init), release = amp
    // Release knob (poly6Gain (8,3,v)), gain = LFO-Level (8,4).
    lfoEnv_.setAttack(p.lfoDelay);
    lfoEnv_.setDecay(12000.0f / 16383.0f);
    lfoEnv_.setSustain(1.0f);
    lfoEnv_.setRelease(p.lfoEnvRelease);
    lfoEnv_.setGain(p.lfoLevel);
    noise_.setGain(p.noise);
}

void PolysixGlobal::render(bool anyGate, int frames)
{
    float* lfo = lfoBuf_.get(frames);
    float* env = envBuf_.get(frames);
    float* mg = mgBuf_.get(frames);
    float* nz = noiseBuf_.get(frames);
    float* pmod = pmodBuf_.get(frames);
    float* gate = gateBuf_.get(frames);
    fillConst(gate, anyGate ? 1.0f : 0.0f, frames);

    // poly6Preops: LFO ADSR, LFO, amplifier (MG = LFO * env).
    lfoEnv_.render(gate, env, frames);
    mgLfo_.render(nullptr, nullptr, lfo, frames);
    mgAmp_.setGain(1.0f);
    mgAmp_.render(lfo, env, mg, frames);

    noise_.render(nz, frames);

    // PWM LFO: pmodbuf = tri * pwmlevel (pwm = value * 300),
    // only connected when P6_PWM (waveform 3); otherwise the OSC
    // PWM input is the silent rightbuf in Bristol.
    pwmLfo_.render(nullptr, nullptr, pmod, frames);
    const float depth = params_.wave == 3 ? params_.pwm * 300.0f : 0.0f;
    for (int i = 0; i < frames; ++i)
    {
        pmod[i] *= depth;
    }
}

void PolysixVoice::setSampleRate(double sr)
{
    sampleRate_ = sr > 0.0 ? sr : 44100.0;
    osc_.setSampleRate(sampleRate_);
    sub_.setSampleRate(sampleRate_);
    filtEnv_.setSampleRate(sampleRate_);
    ampEnv_.setSampleRate(sampleRate_);
    filter_.setSampleRate(sampleRate_);
}

void PolysixVoice::update(const Params& p)
{
    params_ = p;
    // Main OSC (sound[0]): waveform switches (0,4 ramp / 0,5 tri /
    // 0,6 pulse), pulse width (0,0), transpose (0,1).
    osc_.setTriangle(p.wave == 0);
    osc_.setRamp(p.wave == 1);
    osc_.setPwm(p.wave >= 2);
    osc_.setSine(false);
    osc_.setPulseWidth(p.pwm);
    osc_.setTranspose(p.transpose);
    osc_.setTune(0.5f);
    osc_.setFineSemitone(0.5f);
    osc_.setBend(0.5f);
    osc_.setGain(1.0f);
    // SUBOSC (sound[1]): pulse width max + pulse on (poly6Init),
    // transpose step 0 (-2 oct) / 1 (-1 oct), off at subwave 2.
    sub_.setTriangle(false);
    sub_.setRamp(false);
    sub_.setPwm(p.subwave < 2);
    sub_.setSine(false);
    sub_.setPulseWidth(1.0f);
    sub_.setTranspose(p.subwave == 1 ? 1 : 0);
    sub_.setTune(0.5f);
    sub_.setFineSemitone(0.5f);
    sub_.setBend(0.5f);
    sub_.setGain(1.0f);
    // Filter (sound[3], type 4) + filter ADSR (sound[4], gain max).
    filter_.setType(4);
    filter_.setCutoff(p.cutoff);
    filter_.setResonance(p.resonance);
    filter_.setModAmount(p.vcfEnv);
    filter_.setKeyTrack(p.vcfKbd);
    filter_.setGain(1.0f);
    filtEnv_.setAttack(p.vcfAttack);
    filtEnv_.setDecay(p.vcfDecay);
    filtEnv_.setSustain(p.vcfSustain);
    filtEnv_.setRelease(p.vcfRelease);
    filtEnv_.setGain(1.0f);
    // Amp ADSR (sound[6]): gain = MasterVolume * Amp-Gain
    // (poly6Gain), velocity scaled like the other Bristol ports.
    // Env/Gate switch replaces the shape (poly6Gain case 100).
    if (p.ampGate)
    {
        ampEnv_.setAttack(512.0f / 16383.0f);
        ampEnv_.setDecay(1.0f);
        ampEnv_.setSustain(1.0f);
        ampEnv_.setRelease(512.0f / 16383.0f);
    }
    else
    {
        ampEnv_.setAttack(p.vcaAttack);
        ampEnv_.setDecay(p.vcaDecay);
        ampEnv_.setSustain(p.vcaSustain);
        ampEnv_.setRelease(p.vcaRelease);
    }
    ampEnv_.setGain(std::min(1.0f, p.masterVolume * p.ampGain) * p.velocity);
    amp_.setGain(1.0f);
}

bool PolysixVoice::envelopeDone() const
{
    return ampEnv_.isDone();
}

void PolysixVoice::render(const float* gate, const float* trigger, const float* pitch, const float* mg,
                          const float* noise, const float* pmod, int frames, float* out)
{
    const Params& p = params_;
    float* osc = oscBuf_.get(frames);
    float* sub = subBuf_.get(frames);
    float* mix = mixBuf_.get(frames);
    float* fenv = fenvBuf_.get(frames);
    float* filtMod = filtModBuf_.get(frames);
    float* filt = filtBuf_.get(frames);
    float* aenv = aenvBuf_.get(frames);
    float* ampMod = ampModBuf_.get(frames);
    float* pitchMod = pitchModBuf_.get(frames);

    // OSC, with MG to freqbuf when dest = VCO:
    // bufmerge(mgbuf, cc1 * 1.0, freqbuf, 1.0) in step units;
    // mg internal scale = port * 12.
    const float* oscPitch = pitch;
    if (p.lfoDest == 2)
    {
        for (int i = 0; i < frames; ++i)
        {
            pitchMod[i] = mg[i] * 12.0f * p.modWheel;
        }
        modPitch(pitch, pitchMod, pitchMod, frames, sampleRate_);
        oscPitch = pitchMod;
    }
    osc_.render(oscPitch, trigger, pmod, nullptr, false, osc, frames);
    // SUBOSC shares freqbuf in Bristol (same pitch, no PWM mod).
    sub_.render(oscPitch, trigger, nullptr, nullptr, false, sub, frames);
    // Noise merge bufmerge(noisebuf, 48, oscabuf, 96): noise at
    // 0.5 relative; osc+sub at 0.5 each for port-scale headroom.
    for (int i = 0; i < frames; ++i)
    {
        mix[i] = (osc[i] + sub[i]) * 0.5f + noise[i] * 0.5f;
    }

    // Filter ADSR + filter; MG to adsrbuf when dest = VCF:
    // bufmerge(mgbuf, cc1, adsrbuf, 1.0), internal scale x12.
    filtEnv_.render(gate, fenv, frames);
    for (int i = 0; i < frames; ++i)
    {
        filtMod[i] = fenv[i] * 12.0f + (p.lfoDest == 1 ? mg[i] * 12.0f * p.modWheel : 0.0f);
    }
    filter_.render(mix, filtMod, pitch, trigger, filt, frames);

    // Amp ADSR + amplifier; adsrbuf = adsrbuf * 0.5 plus MG when
    // dest = VCA: bufmerge(mgbuf, cc1 * 0.20, adsrbuf, 0.5).
    // Port scale: env * 0.5 + mg * cc1 * 0.2.
    ampEnv_.render(gate, aenv, frames);
    for (int i = 0; i < frames; ++i)
    {
        float m = aenv[i] * 0.5f + (p.lfoDest == 0 ? mg[i] * p.modWheel * 0.2f : 0.0f);
        ampMod[i] = m < 0.0f ? 0.0f : m;
    }
    amp_.render(filt, ampMod, out, frames);
}
