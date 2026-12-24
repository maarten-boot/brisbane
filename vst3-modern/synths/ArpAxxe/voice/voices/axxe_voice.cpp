/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// axxe_voice.cpp — Bristol - ARP Axxe voice.
// See axxe_voice.h. Mod buses in Bristol internal units:
//   ADSR/grooming env: port env * 12 (peak 11 * gain)
//   LFO sine/square:   tables as-is (+-1 / +-2/3)
//   S&H:               sampled from the noise buffer (internal)
//   osc/noise audio:   port * 24
// FM destinations add to the wavetable step (freqbuf bufmerge);
// PWM destination adds wavetable samples; filter mod scratch is
// the sum of internal-unit sources. All Axxe mod/mix gains are
// LINEAR (axxeController), unlike the Odyssey's squared law.

#include "axxe_voice.h"
#include <algorithm>
#include <cmath>

using namespace bristolvoice;

void AxxeVoice::setSampleRate(double sr)
{
    if (sr <= 0.0)
    {
        return;
    }
    sampleRate_ = sr;
    lfo_.setSampleRate(sr);
    adsrEnv_.setSampleRate(sr);
    groomEnv_.setSampleRate(sr);
    dcoRamp_.setSampleRate(sr);
    dcoPulse_.setSampleRate(sr);
    filter_.setSampleRate(sr);
}

void AxxeVoice::update(const Params& p)
{
    params_ = p;

    // Noise (sound[6]): gain reset level (port 0.2, see header);
    // pink switch param 1. Pink amount param 2 is never dispatched
    // by brightonAxxe.c and its reset writes int_val, leaving
    // float_val = 0: Bristol pink is silent. Kept verbatim.
    noise_.setGain(0.2f);
    noise_.setPink(p.noisePink);
    noise_.setPinkAmount(0.0f);

    // LFO (sound[2]): rate param 0; sync to key-on (axxeInit
    // 2,1,16383); min/max Hz are lfo.c reset defaults.
    lfo_.setRate(p.lfoFreq);
    lfo_.setSync(true);
    lfo_.setMinHz(0.1f);
    lfo_.setMaxHz(20.0f);

    // ADSR (sound[4]): gain 1 (axxeInit 4,4,16383), velocity
    // tracking on (envelope reset param 5).
    adsrEnv_.setAttack(p.attack);
    adsrEnv_.setDecay(p.decay);
    adsrEnv_.setSustain(p.sustain);
    adsrEnv_.setRelease(p.release);
    adsrEnv_.setGain(p.velocity);

    // Grooming envelope (sound[7]): axxeInit constants, velocity
    // tracking off (7,5,0), rezero off (7,6,0).
    groomEnv_.setAttack(20.0f / 16384.0f);
    groomEnv_.setDecay(1000.0f / 16384.0f);
    groomEnv_.setSustain(1.0f);
    groomEnv_.setRelease(50.0f / 16384.0f);
    groomEnv_.setGain(1.0f);

    // DCO0 (sound[0]): ramp only (axxeInit 0,4,16383; tri/sine/PWM
    // reset off). Its PW param is never dispatched.
    dcoRamp_.setPulseWidth(0.5f);
    dcoRamp_.setRamp(true);
    dcoRamp_.setTriangle(false);
    dcoRamp_.setSine(false);
    dcoRamp_.setPwm(false);
    dcoRamp_.setSync(false);
    dcoRamp_.setGain(1.0f);

    // DCO1 (sound[1]): PWM square only (axxeInit 1,6,16383;
    // ramp/tri/sine reset off), PW slider = param 0.
    dcoPulse_.setPulseWidth(p.vcoPw);
    dcoPulse_.setRamp(false);
    dcoPulse_.setTriangle(false);
    dcoPulse_.setSine(false);
    dcoPulse_.setPwm(true);
    dcoPulse_.setSync(false);
    dcoPulse_.setGain(1.0f);

    // Filter (sound[3]): type 4 Huovilainen (axxeInit 3,4,4),
    // mod amount 1 (3,2,16383), key tracking slider (3,3).
    filter_.setCutoff(p.cutoff);
    filter_.setResonance(p.resonance);
    filter_.setModAmount(1.0f);
    filter_.setKeyTrack(p.kbdTrack);
    filter_.setType(4);
    filter_.setGain(1.0f);

    amp_.setGain(1.0f);
}

bool AxxeVoice::envelopeDone() const
{
    return adsrEnv_.isDone() && groomEnv_.isDone();
}

void AxxeVoice::render(const float* gate, const float* trigger, const float* pitch, int frames, float* out)
{
    if (frames <= 0 || !out || !pitch)
    {
        return;
    }
    const Params& p = params_;

    float* noiseBuf = noiseBuf_.get(frames);
    float* noiseIntBuf = noiseIntBuf_.get(frames);
    float* sineBuf = sineBuf_.get(frames);
    float* squareBuf = squareBuf_.get(frames);
    float* shBuf = shBuf_.get(frames);
    float* adsrBuf = adsrBuf_.get(frames);
    float* groomBuf = groomBuf_.get(frames);
    float* gateBuf = gateBuf_.get(frames);
    float* rampBuf = rampBuf_.get(frames);
    float* pulseBuf = pulseBuf_.get(frames);
    float* mixBuf = mixBuf_.get(frames);
    float* filtModBuf = filtModBuf_.get(frames);
    float* filtBuf = filtBuf_.get(frames);
    float* ampCtlBuf = ampCtlBuf_.get(frames);
    float* pitchModBuf = pitchModBuf_.get(frames);
    float* pwmBuf = pwmBuf_.get(frames);

    // --- Preops: noise + LFO (S&H input = noise buffer) ----------
    noise_.render(noiseBuf, frames);
    for (int i = 0; i < frames; ++i)
    {
        noiseIntBuf[i] = noiseBuf[i] * 24.0f;
    }
    lfo_.renderSH(noiseIntBuf, trigger, sineBuf, squareBuf, shBuf, frames);

    // --- Auto envelope repeat (lfoAuto) ---------------------------
    // Bristol counts 256-sample buffers in axxePreops and sets
    // KEYREON in operateOneAxxe when the count wraps, while the
    // key is held. Per-sample equivalent: a brief forced-low gate
    // pulse so both envelopes see the restrike edge. Period from
    // axxeController case 19 (see header): rate value is the LFO
    // Freq slider (axxeAutoTrig sends mem.param[9]).
    const float* envGate = gate;
    if (p.lfoAutoRepeat && gate)
    {
        const double period = sampleRate_ * 0.1 * (1.0 + 100.0 * std::pow(16384.0, -(double) p.lfoFreq));
        bool pulsed = false;
        for (int i = 0; i < frames; ++i)
        {
            gateBuf[i] = gate[i];
            if (gate[i] > 0.5f)
            {
                if (++autoCount_ >= period)
                {
                    autoCount_ = 0.0;
                    pulsed = true;
                    const int low = std::min(frames - i, 32);
                    for (int j = 0; j < low; ++j)
                    {
                        gateBuf[i + j] = 0.0f;
                    }
                }
            }
            else
            {
                autoCount_ = 0.0;
            }
        }
        if (pulsed)
        {
            envGate = gateBuf;
        }
    }
    else
    {
        autoCount_ = 0.0;
    }

    // --- Envelopes -------------------------------------------------
    adsrEnv_.render(envGate, adsrBuf, frames);
    groomEnv_.render(envGate, groomBuf, frames);

    // --- VCO FM (freqbuf bufmerge, linear gains) -------------------
    for (int i = 0; i < frames; ++i)
    {
        float stepMod = 0.0f;
        if (p.pitchTrill)
        {
            stepMod += sineBuf[i] * 0.2f;
        }
        stepMod += sineBuf[i] * p.vcoSineMod;
        stepMod += squareBuf[i] * p.vcoSquareMod;
        stepMod += shBuf[i] * (p.vcoShMod / 16.0f);
        stepMod += (adsrBuf[i] * 12.0f) * p.vcoAdsrMod;
        if (stepMod == 0.0f)
        {
            pitchModBuf[i] = pitch[i];
            continue;
        }
        const double freq = pitchToFreq(pitch[i]);
        const double step = 1024.0 * freq / sampleRate_;
        const double ratio = 1.0 + (double) stepMod / step;
        pitchModBuf[i] = pitch[i] + (float) (std::log2(std::max(0.01, ratio)) / 10.0);
    }

    // --- DCO0 ramp (io[1] = 0: no PWM mod) --------------------------
    dcoRamp_.render(pitchModBuf, trigger, nullptr, nullptr, false, rampBuf, frames);

    // --- DCO1 PWM square --------------------------------------------
    // scratch = sine * (pwmLfo*512) + adsrInternal * (pwmAdsr*100)
    for (int i = 0; i < frames; ++i)
    {
        pwmBuf[i] = sineBuf[i] * (p.vcoPwmLfo * 512.0f) + (adsrBuf[i] * 12.0f) * (p.vcoPwmAdsr * 100.0f);
    }
    dcoPulse_.render(pitchModBuf, trigger, pwmBuf, nullptr, false, pulseBuf, frames);

    // --- Mixer (linear; Bristol x96 common factor absorbed) --------
    for (int i = 0; i < frames; ++i)
    {
        mixBuf[i] = noiseBuf[i] * p.mixNoise + rampBuf[i] * p.mixRamp + pulseBuf[i] * p.mixPulse;
    }

    // --- Filter + mods ----------------------------------------------
    for (int i = 0; i < frames; ++i)
    {
        filtModBuf[i] = sineBuf[i] * p.vcfSine + (adsrBuf[i] * 12.0f) * p.vcfAdsr;
    }
    filter_.render(mixBuf, filtModBuf, pitch, trigger, filtBuf, frames);

    // --- Amplifier ----------------------------------------------------
    // control = groomingEnv * a_gain + ADSR * a_adsr (linear)
    for (int i = 0; i < frames; ++i)
    {
        ampCtlBuf[i] = groomBuf[i] * p.vcaGain + adsrBuf[i] * p.vcaAdsr;
    }
    amp_.render(filtBuf, ampCtlBuf, out, frames);
}
