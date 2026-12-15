// bitone_voice.cpp - see bitone_voice.h. Operate order follows
// bristolbitone.c operateOneBitone(): noise, LFO1+env, LFO2+env,
// filter ADSR, amp ADSR, env invert, DCO1, DCO2 (sync/FM), mix
// dco2 + dco1*mix + noise, filter (env+LFO mod), VCA (env+LFO
// mod), pan. Globals follow bitonePreops() UNI rendering.
#include "bitone_voice.h"
#include <cmath>

namespace bitonevoice {
namespace {
using namespace bristolvoice;

int lfoWaveform(int wave, bool second)
{
    // Params wave: 0 tri, 1 ramp, 2 sqr, 4 sh, else sine.
    // LFO2 ramp is the down-ramp (io[6] in bristolbitone.c).
    switch (wave) {
        case 0: return lfo::kTri;
        case 1: return second ? lfo::kDownRamp : lfo::kRamp;
        case 2: return lfo::kSquare;
        case 4: return lfo::kSandH;
        default: return lfo::kSine;
    }
}

void setupLfoEnv(adsr::AdsrEnvelope& e, const Params& p, bool second,
                 float velocity)
{
    e.setAttack(second ? p.lfo2EnvA : p.lfo1EnvA);
    e.setDecay(p.lfoEnvD);
    e.setSustain(p.lfoEnvS);
    e.setRelease(p.lfoEnvR);
    e.setGain(Voice::envGainPublic(
        second ? p.lfo2EnvGain : p.lfo1EnvGain,
        second ? p.lfo2EnvVel : p.lfo1EnvVel, velocity));
    e.setRezero(second ? p.lfo2EnvRezero : p.lfo1EnvRezero);
    e.setConditional(second ? p.lfo2EnvCond : p.lfo1EnvCond);
}
} // namespace

void Globals::setSampleRate(double sr)
{
    lfo1.setSampleRate(sr);
    lfo2.setSampleRate(sr);
    env1.setSampleRate(sr);
    env2.setSampleRate(sr);
}

void Globals::render(const Params& p, const float* gateBuf, float modwheel,
                     int frames, double sampleRate)
{
    float* nb = noiseBuf.get(frames);
    float* s1 = lfo1Buf.get(frames);
    float* s2 = lfo2Buf.get(frames);
    fillZero(s1, frames);
    fillZero(s2, frames);
    if (p.noiseUni) {
        noise.setGain(p.noiseGainOp);
        noise.setPink(p.noisePink);
        noise.setPinkAmount(p.noisePinkAmt);
        noise.render(nb, frames);
    } else {
        fillZero(nb, frames);
    }
    // S&H input scaled to +-1 (Bristol noisebuf peaks ~3.3 at the
    // init noise gain; ported noise peaks at gainOp).
    float* sh = scratch.get(frames);
    for (int i = 0; i < frames; ++i) sh[i] = nb[i] * 16.0f;
    float* eb = envBuf.get(frames);
    if (p.lfo1Uni) {
        lfo1.setWaveform(lfoWaveform(p.lfo1Wave, false));
        lfo1.setSync(p.lfo1Sync);
        lfo1.setRate(Voice::lfoRateEffPublic(p.lfo1Rate, p.lfo1VelSens,
                                             p.lfo1WheelSens, velocity,
                                             modwheel, sampleRate));
        lfo1.render(sh, gateBuf, s1, frames);
        setupLfoEnv(env1, p, false, velocity);
        env1.render(gateBuf, eb, frames);
        mulBuf(s1, s1, eb, frames);
    }
    if (p.lfo2Uni) {
        lfo2.setWaveform(lfoWaveform(p.lfo2Wave, true));
        lfo2.setSync(p.lfo2Sync);
        lfo2.setRate(Voice::lfoRateEffPublic(p.lfo2Rate, p.lfo2VelSens,
                                             p.lfo2WheelSens, velocity,
                                             modwheel, sampleRate));
        lfo2.render(sh, gateBuf, s2, frames);
        setupLfoEnv(env2, p, true, velocity);
        env2.render(gateBuf, eb, frames);
        mulBuf(s2, s2, eb, frames);
    }
}

void Voice::setSampleRate(double sr)
{
    sampleRate_ = sr;
    lfo1_.setSampleRate(sr);
    lfo2_.setSampleRate(sr);
    lfo1Env_.setSampleRate(sr);
    lfo2Env_.setSampleRate(sr);
    filtEnv_.setSampleRate(sr);
    ampEnv_.setSampleRate(sr);
    dco1_.setSampleRate(sr);
    dco2_.setSampleRate(sr);
    filter_.setSampleRate(sr);
}

void Voice::reset()
{
    lfo1_.reset();
    lfo2_.reset();
    lfo1Env_.reset();
    lfo2Env_.reset();
    filtEnv_.reset();
    ampEnv_.reset();
    filter_.reset();
    noise_.reset();
}

void Voice::update(const Params& p, float velocity, float modwheel)
{
    lfo1_.setWaveform(lfoWaveform(p.lfo1Wave, false));
    lfo2_.setWaveform(lfoWaveform(p.lfo2Wave, true));
    lfo1_.setSync(p.lfo1Sync);
    lfo2_.setSync(p.lfo2Sync);
    lfo1_.setRate(lfoRateEff(p.lfo1Rate, p.lfo1VelSens, p.lfo1WheelSens,
                             velocity, modwheel, sampleRate_));
    lfo2_.setRate(lfoRateEff(p.lfo2Rate, p.lfo2VelSens, p.lfo2WheelSens,
                             velocity, modwheel, sampleRate_));
    setupLfoEnv(lfo1Env_, p, false, velocity);
    setupLfoEnv(lfo2Env_, p, true, velocity);

    filtEnv_.setAttack(envAttack(p.fEnvA, p.fEnvVelAdr, velocity));
    filtEnv_.setDecay(p.fEnvD);
    filtEnv_.setSustain(p.fEnvS);
    filtEnv_.setRelease(p.fEnvR);
    filtEnv_.setGain(envGain(p.fEnvGain, p.fEnvVel, velocity));
    filtEnv_.setRezero(p.fEnvRezero);
    filtEnv_.setConditional(p.fEnvCond);

    ampEnv_.setAttack(envAttack(p.aEnvA, p.aEnvVelAdr, velocity));
    ampEnv_.setDecay(p.aEnvD);
    ampEnv_.setSustain(p.aEnvS);
    ampEnv_.setRelease(p.aEnvR);
    ampEnv_.setGain(envGain(p.aEnvGain, p.aEnvVel, velocity));
    ampEnv_.setRezero(p.aEnvRezero);
    ampEnv_.setConditional(p.aEnvCond);

    dco1_.setGains(p.dco1Harm[0], p.dco1Harm[1], p.dco1Harm[2],
                   p.dco1Harm[3], p.dco1Tri, p.dco1Ramp, p.dco1Pulse,
                   p.dco1Square, p.dco1Sub);
    dco2_.setGains(p.dco2Harm[0], p.dco2Harm[1], p.dco2Harm[2],
                   p.dco2Harm[3], p.dco2Tri, p.dco2Ramp, p.dco2Pulse,
                   p.dco2Square, p.dco2Sub);
    dco1_.setPulseWidth(p.dco1Pw);
    dco2_.setPulseWidth(p.dco2Pw);
    dco1_.setSemitone(p.dco1Semi);
    dco2_.setSemitone(p.dco2Semi);
    dco1_.setVelPwm(p.dco1VelPwm);
    dco2_.setVelPwm(p.dco2VelPwm);
    dco1_.setVelocity(velocity);
    dco2_.setVelocity(velocity);
    dco2_.setTune(p.dco2Tune);
    dco1_.setDetune(p.detuneOn ? 1.0f : 0.0f);
    dco2_.setDetune(p.detuneOn ? 1.0f : 0.0f);

    // Bristol filter operate forces the Huovilainen algorithm
    // (type 4) unless type==3; the panel sends 0, 1 or 4. The
    // param() mapping depends on the type current when cutoff /
    // resonance were sent: type 0 stores cutoff/3, type 1 stores
    // resonance through the reversed gain table. Processor keeps
    // cutoff/resonance raw-as-sent plus filterType, so apply the
    // mapping here and always render type 4.
    filter_.setType(4);
    filter_.setCutoff(p.filterType == 0 ? p.cutoff / 3.0f : p.cutoff);
    filter_.setResonance(p.filterType == 1
        ? bristolfilter::gainTableGain(
              (int) ((1.0f - p.resonance) * 16383.0f))
        : p.resonance);
    filter_.setModAmount(p.filterMod);
    filter_.setKeyTrack(p.keyTrack);
    filter_.setGain(1.0f);
    filter_.setMode(0);

    noise_.setGain(p.noiseGainOp);
    noise_.setPink(p.noisePink);
    noise_.setPinkAmount(p.noisePinkAmt);
    amp_.setGain(1.0f);
}

void Voice::render(const Params& p, const float* pitch, const float* gate,
                   float velocity, float modwheel,
                   const float* gLfo1, const float* gLfo2,
                   const float* gNoise,
                   float lg, float rg, float* outL, float* outR, int frames)
{
    update(p, velocity, modwheel);
    const float wheel = modwheel * p.mwd; // contcontroller[1] * mwd
    const float wheelFactor = (1.0f - p.wheelGain) + wheel * p.wheelGain;

    float* nb = noiseBuf_.get(frames);
    if (gNoise) copyBuf(nb, gNoise, frames);
    else noise_.render(nb, frames);
    float* sh = scratch_.get(frames);
    for (int i = 0; i < frames; ++i) sh[i] = nb[i] * 16.0f;

    float* lfo1 = lfo1Buf_.get(frames);
    float* lfo2 = lfo2Buf_.get(frames);
    float* eb = envBuf_.get(frames);
    if (gLfo1) {
        copyBuf(lfo1, gLfo1, frames);
    } else {
        lfo1_.render(sh, gate, lfo1, frames);
        lfo1Env_.render(gate, eb, frames);
        mulBuf(lfo1, lfo1, eb, frames);
    }
    if (gLfo2) {
        copyBuf(lfo2, gLfo2, frames);
    } else {
        lfo2_.render(sh, gate, lfo2, frames);
        lfo2Env_.render(gate, eb, frames);
        mulBuf(lfo2, lfo2, eb, frames);
    }

    float* fEnv = filtEnvBuf_.get(frames);
    float* aEnv = ampEnvBuf_.get(frames);
    filtEnv_.render(gate, fEnv, frames);
    ampEnv_.render(gate, aEnv, frames);
    if (p.envInv)
        for (int i = 0; i < frames; ++i) fEnv[i] = -fEnv[i];

    // DCO1: pitch step mod + PWM bus (wavetable samples).
    float* step = stepBuf_.get(frames);
    float* pwm = pwmBuf_.get(frames);
    float* pitchMod = mixBuf_.get(frames);
    for (int i = 0; i < frames; ++i) {
        step[i] = (lfo1[i] * p.lfo1Dco1 + lfo2[i] * p.lfo2Dco1)
                  * wheelFactor * 0.05f;
        pwm[i] = lfo1[i] * p.lfo1Pwm1 * 64.0f
               + fEnv[i] * 12.0f * p.envPwm1 * 64.0f
               + lfo2[i] * p.lfo2Pwm1 * 64.0f;
    }
    modPitch(pitch, step, pitchMod, frames, sampleRate_);
    float* dco1 = dco1Buf_.get(frames);
    float* sync = syncBuf_.get(frames);
    dco1_.render(pitchMod, gate, pwm, nullptr, sync, dco1, frames);

    // DCO2: pitch mod + FM from DCO1, PWM, sync from DCO1.
    for (int i = 0; i < frames; ++i) {
        step[i] = (lfo1[i] * p.lfo1Dco2 + lfo2[i] * p.lfo2Dco2)
                  * wheelFactor * 0.05f
                + dco1[i] * 24.0f * p.fm * 0.01f;
        pwm[i] = fEnv[i] * 12.0f * p.envPwm2 * 64.0f
               + lfo1[i] * p.lfo1Pwm2 * 64.0f
               + lfo2[i] * p.lfo2Pwm2 * 64.0f;
    }
    modPitch(pitch, step, pitchMod, frames, sampleRate_);
    float* dco2 = dco2Buf_.get(frames);
    dco2_.render(pitchMod, gate, pwm, p.sync ? sync : nullptr,
                 nullptr, dco2, frames);

    // Mix: dco2 + dco1*mix + noise (see header scaling note).
    float* mix = dco2;
    for (int i = 0; i < frames; ++i)
        mix[i] += dco1[i] * p.dco1Mix + nb[i] * p.noiseMix * 0.052f;

    // Filter mod: env*12 + LFO VCF gains (Bristol value*0.2).
    float* mod = modBuf_.get(frames);
    for (int i = 0; i < frames; ++i)
        mod[i] = fEnv[i] * 12.0f + lfo1[i] * p.lfo1Vcf * 0.2f
               + lfo2[i] * p.lfo2Vcf * 0.2f;
    float* filt = outBuf_.get(frames);
    filter_.render(mix, mod, pitch, gate, filt, frames);

    // VCA mod: amp env + LFO VCA gains /12 (ratio preserved).
    for (int i = 0; i < frames; ++i)
        mod[i] = aEnv[i] + (lfo1[i] * p.lfo1Vca + lfo2[i] * p.lfo2Vca)
                           * 0.5f / 12.0f;
    float* out = mixBuf_.get(frames);
    amp_.render(filt, mod, out, frames);

    if (lg != 0.0f) addScaledInto(outL, out, lg, frames);
    if (rg != 0.0f) addScaledInto(outR, out, rg, frames);
}

} // namespace bitonevoice
