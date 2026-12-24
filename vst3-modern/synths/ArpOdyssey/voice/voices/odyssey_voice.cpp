/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// odyssey_voice.cpp — Bristol - ARP Odyssey voice.
// See odyssey_voice.h. Mod buses in Bristol internal units:
//   ADSR/AR/grooming env: port env * 12 (peak 11 * gain)
//   LFO sine/square:      tables as-is (+-1 / +-2/3)
//   osc/noise audio:      port * 24; shmix built in internal units
// FM destinations add to the wavetable step; PWM destinations add
// source * value^2 * 512 wavetable samples; filter mod scratch is
// the sum of internal-unit sources * value^2.

#include "odyssey_voice.h"
#include <algorithm>
#include <cmath>

using namespace bristolvoice;

void OdysseyVoice::setSampleRate(double sr)
{
    if (sr <= 0.0)
    {
        return;
    }
    sampleRate_ = sr;
    lfo_.setSampleRate(sr);
    arEnv_.setSampleRate(sr);
    adsrEnv_.setSampleRate(sr);
    groomEnv_.setSampleRate(sr);
    vco1_.setSampleRate(sr);
    vco2_.setSampleRate(sr);
    filter_.setSampleRate(sr);
}

void OdysseyVoice::update(const Params& p)
{
    params_ = p;

    // Noise (sound[6]): gain reset level (port 0.2, see header);
    // pink switch param 1. Pink amount param 2 is never dispatched
    // by brightonOdyssey.c and its reset writes int_val, leaving
    // float_val = 0: Bristol pink is silent. Kept verbatim.
    noise_.setGain(0.2f);
    noise_.setPink(p.noisePink);
    noise_.setPinkAmount(0.0f);

    // LFO (sound[2]): rate param 0; sync off (odysseyInit 2,1,0);
    // min/max Hz are lfo.c reset defaults.
    lfo_.setRate(p.lfoFreq);
    lfo_.setSync(false);
    lfo_.setMinHz(0.1f);
    lfo_.setMaxHz(20.0f);

    // AR envelope (sound[7]): attack slider, decay = release =
    // AR-Release slider (arAutoTrig), sustain ~0 in REPEAT
    // (7,2,100) / 1 in KBD (7,2,16383), gain 1 (7,4,16383).
    arEnv_.setAttack(p.arAttack);
    arEnv_.setDecay(p.arRelease);
    arEnv_.setSustain(p.arRepeat ? 100.0f / 16384.0f : 1.0f);
    arEnv_.setRelease(p.arRelease);
    arEnv_.setGain(p.velocity);

    // ADSR (sound[4]): gain 1 (odysseyInit 4,4,16383), velocity
    // tracking on (envelope reset param 5).
    adsrEnv_.setAttack(p.attack);
    adsrEnv_.setDecay(p.decay);
    adsrEnv_.setSustain(p.sustain);
    adsrEnv_.setRelease(p.release);
    adsrEnv_.setGain(p.velocity);

    // Grooming envelope (sound[10]): odysseyInit constants,
    // velocity tracking off (10,5,0), rezero off (10,6,0).
    groomEnv_.setAttack(20.0f / 16384.0f);
    groomEnv_.setDecay(1000.0f / 16384.0f);
    groomEnv_.setSustain(1.0f);
    groomEnv_.setRelease(50.0f / 16384.0f);
    groomEnv_.setGain(1.0f);

    // VCO1 (sound[0]) / VCO2 (sound[1]), ARP DCO algo 19.
    // Coarse = tune param 2 (+-7 st), fine = param 10. VCO1
    // transpose param 1: KBD case 2 (x1) / LFO case 10 (x0.125).
    vco1_.setPulseWidth(p.vco1Pw);
    vco1_.setTransposeFactor(p.vco1Kbd ? 1.0f : 0.125f);
    vco1_.setTune(p.vco1Coarse);
    vco1_.setFineSemitone(p.vco1Fine);
    vco1_.setSync(false);
    vco1_.setGain(1.0f);

    vco2_.setPulseWidth(p.vco2Pw);
    vco2_.setTransposeFactor(1.0f);
    vco2_.setTune(p.vco2Coarse);
    vco2_.setFineSemitone(p.vco2Fine);
    vco2_.setSync(p.vco2Sync);
    vco2_.setGain(1.0f);

    // Filter (sound[3]): type from panel switch (4 alt / 0 main),
    // mod amount 1 (3,2,16383), key tracking = VCF Mod 1 slider
    // when switch 43 is in KBD position (odysseyFiltOpt).
    filter_.setCutoff(p.cutoff);
    filter_.setResonance(p.resonance);
    filter_.setModAmount(1.0f);
    filter_.setKeyTrack(p.vcfMod1Sh ? 0.0f : p.vcfMod1);
    filter_.setType(p.filterType);
    filter_.setGain(1.0f);

    // HPF (sound[9]): cutoff param 0.
    hpf_.setCutoff(p.hpfCutoff);

    amp_.setGain(1.0f);
}

bool OdysseyVoice::envelopeDone() const
{
    return adsrEnv_.isDone() && arEnv_.isDone() && groomEnv_.isDone();
}

void OdysseyVoice::render(const float* gate, const float* trigger, const float* pitch, const float* pitch2, int frames,
                          float* out)
{
    if (frames <= 0 || !out || !pitch)
    {
        return;
    }
    const Params& p = params_;
    auto sq = [](float v) { return v * v; };

    float* noiseBuf = noiseBuf_.get(frames);
    float* shmixBuf = shmixBuf_.get(frames);
    float* sineBuf = sineBuf_.get(frames);
    float* squareBuf = squareBuf_.get(frames);
    float* shBuf = shBuf_.get(frames);
    float* arBuf = arBuf_.get(frames);
    float* adsrBuf = adsrBuf_.get(frames);
    float* groomBuf = groomBuf_.get(frames);
    float* osc1Ramp = osc1Ramp_.get(frames);
    float* osc1Puls = osc1Puls_.get(frames);
    float* osc2Ramp = osc2Ramp_.get(frames);
    float* osc2Puls = osc2Puls_.get(frames);
    float* ringBuf = ringBuf_.get(frames);
    float* mixBuf = mixBuf_.get(frames);
    float* filtModBuf = filtModBuf_.get(frames);
    float* filtBuf = filtBuf_.get(frames);
    float* hpfBuf = hpfBuf_.get(frames);
    float* ampCtlBuf = ampCtlBuf_.get(frames);
    float* pitchModBuf = pitchModBuf_.get(frames);
    float* pwmBuf = pwmBuf_.get(frames);
    float* gateArBuf = gateArBuf_.get(frames);
    float* gateAdsrBuf = gateAdsrBuf_.get(frames);

    // --- Preops: noise + S/H mixer + LFO --------------------------
    noise_.render(noiseBuf, frames);

    // shmix (internal units) from previous block's osc buffers and
    // fresh noise, as Bristol's global buffers order it:
    // bufmerge(mod6.buf, gain6, shmix, 0) + bufmerge(mod7.buf,
    // gain7, shmix, 1). First block: osc buffers are zero.
    const float* prev1R = prevOsc1Ramp_.get(frames);
    const float* prev1P = prevOsc1Puls_.get(frames);
    const float* prev2P = prevOsc2Puls_.get(frames);
    if (prevFrames_ < frames)
    {
        // Scratch grew: zero the tail beyond the previous block.
        for (int i = prevFrames_; i < frames; ++i)
        {
            prevOsc1Ramp_.buf[(size_t) i] = 0.0f;
            prevOsc1Puls_.buf[(size_t) i] = 0.0f;
            prevOsc2Puls_.buf[(size_t) i] = 0.0f;
        }
    }
    for (int i = 0; i < frames; ++i)
    {
        const float src1 = (p.shMix1Ramp ? prev1R[i] : prev1P[i]) * 24.0f;
        const float src2 = (p.shMix2Noise ? noiseBuf[i] : prev2P[i]) * 24.0f;
        shmixBuf[i] = src1 * sq(p.shMix1) + src2 * sq(p.shMix2);
    }

    lfo_.renderSH(shmixBuf, trigger, sineBuf, squareBuf, shBuf, frames);

    // S/H trigger KBD: lfosh holds the value sampled at key-on
    // (odysseyPreops mod[8].buf == NULL branch).
    if (p.shTrigKbd)
    {
        bool keyOn = false;
        if (trigger)
        {
            for (int i = 0; i < frames; ++i)
            {
                if (trigger[i] > 0.5f)
                {
                    keyOn = true;
                }
            }
        }
        if (keyOn && frames > 0)
        {
            shKbd_ = shBuf[0];
        }
        for (int i = 0; i < frames; ++i)
        {
            shBuf[i] = shKbd_;
        }
    }

    // --- Envelopes (auto-repeat on LFO square rising edge) -------
    // Bristol checks *lfosquare once per block; per-sample edge
    // here, same restrike mechanism as the Pro-One Repeat port:
    // a brief forced-low gate pulse so the ADSR sees KEYREON.
    auto envGate = [&](bool repeat, float* dst) -> const float* {
        if (!repeat || !gate)
        {
            return gate;
        }
        int cross = -1;
        for (int i = 0; i < frames; ++i)
        {
            if (cross < 0 && arAutoTransit_ < 0.0f && squareBuf[i] > 0.0f && gate[i] > 0.5f)
            {
                cross = i;
            }
            arAutoTransit_ = squareBuf[i];
            dst[i] = gate[i];
        }
        if (cross >= 0)
        {
            const int low = std::min(frames - cross, 32);
            for (int i = 0; i < low; ++i)
            {
                dst[cross + i] = 0.0f;
            }
            return dst;
        }
        return gate;
    };
    // arAutoTransit is shared in Bristol (one transit detector for
    // both envelopes); update it once per block here.
    const float transitIn = arAutoTransit_;
    const float* arGate = envGate(p.arRepeat, gateArBuf);
    arAutoTransit_ = transitIn;
    const float* adsrGate = envGate(p.adsrRepeat, gateAdsrBuf);
    if (frames > 0)
    {
        arAutoTransit_ = squareBuf[frames - 1];
    }

    arEnv_.render(arGate, arBuf, frames);
    adsrEnv_.render(adsrGate, adsrBuf, frames);
    groomEnv_.render(gate, groomBuf, frames);

    // Mod sources in internal units.
    auto srcAt = [&](int which, int i) -> float {
        // 0 sine, 1 square, 2 lfosh, 3 adsr, 4 ar, 5 shmix
        switch (which)
        {
            case 0:
                return sineBuf[i];
            case 1:
                return squareBuf[i];
            case 2:
                return shBuf[i];
            case 3:
                return adsrBuf[i] * 12.0f;
            case 4:
                return arBuf[i] * 12.0f;
            default:
                return shmixBuf[i];
        }
    };
    // FM: add mod step-units to the pitch (bufmerge into freqbuf).
    auto applyFm = [&](const float* basePitch, int srcA, float amtA, int srcB, float amtB, float* outPitch) {
        for (int i = 0; i < frames; ++i)
        {
            float stepMod = 0.0f;
            if (p.pitchTrill)
            {
                stepMod += sineBuf[i] * 0.2f;
            }
            stepMod += srcAt(srcA, i) * sq(amtA);
            stepMod += srcAt(srcB, i) * sq(amtB);
            if (stepMod == 0.0f)
            {
                outPitch[i] = basePitch[i];
                continue;
            }
            const double freq = pitchToFreq(basePitch[i]);
            const double step = 1024.0 * freq / sampleRate_;
            const double ratio = 1.0 + (double) stepMod / step;
            outPitch[i] = basePitch[i] + (float) (std::log2(std::max(0.01, ratio)) / 10.0);
        }
    };

    // --- VCO1 ------------------------------------------------------
    applyFm(pitch, p.vco1Mod1Sin ? 0 : 1, p.vco1Fm1, p.vco1Mod2Sh ? 2 : 3, p.vco1Fm2, pitchModBuf);
    for (int i = 0; i < frames; ++i)
    {
        pwmBuf[i] = srcAt(p.vco1PwmSine ? 0 : 3, i) * sq(p.vco1Pwm) * 512.0f;
    }
    vco1_.render(pitchModBuf, pwmBuf, nullptr, false, osc1Ramp, osc1Puls, frames);

    // --- VCO2 (sync from VCO1 ramp, io[3] = osc1ramp) -------------
    applyFm(pitch2 ? pitch2 : pitch, p.vco2Mod1Sin ? 0 : 5, p.vco2Fm1, p.vco2Mod2Sh ? 2 : 3, p.vco2Fm2, pitchModBuf);
    for (int i = 0; i < frames; ++i)
    {
        pwmBuf[i] = srcAt(p.vco2PwmSine ? 0 : 3, i) * sq(p.vco2Pwm) * 512.0f;
    }
    vco2_.render(pitchModBuf, pwmBuf, osc1Ramp, p.vco2Sync, osc2Ramp, osc2Puls, frames);

    copyBuf(prevOsc1Ramp_.get(frames), osc1Ramp, frames);
    copyBuf(prevOsc1Puls_.get(frames), osc1Puls, frames);
    copyBuf(prevOsc2Puls_.get(frames), osc2Puls, frames);
    prevFrames_ = frames;

    // --- Ringmod (square x square, port gain 0.25) ----------------
    for (int i = 0; i < frames; ++i)
    {
        ringBuf[i] = osc1Puls[i] * osc2Puls[i] * 0.25f;
    }

    // --- Mixer ------------------------------------------------------
    for (int i = 0; i < frames; ++i)
    {
        const float s1 = p.mixNoise ? noiseBuf[i] : ringBuf[i];
        const float s2 = p.mixVco1Ramp ? osc1Ramp[i] : osc1Puls[i];
        const float s3 = p.mixVco2Ramp ? osc2Ramp[i] : osc2Puls[i];
        mixBuf[i] = s1 * sq(p.mix1) + s2 * sq(p.mix2) + s3 * sq(p.mix3);
    }

    // --- VCF + mods -------------------------------------------------
    for (int i = 0; i < frames; ++i)
    {
        float mod = 0.0f;
        if (p.vcfMod1Sh)
        {
            mod += shmixBuf[i] * sq(p.vcfMod1);
        }
        mod += srcAt(p.vcfMod2Sh ? 2 : 0, i) * sq(p.vcfMod2);
        mod += srcAt(p.vcfMod3Adsr ? 3 : 4, i) * sq(p.vcfMod3);
        filtModBuf[i] = mod;
    }
    filter_.render(mixBuf, filtModBuf, pitch, trigger, filtBuf, frames);

    // --- HPF + S/H gain feed (post-HPF, verbatim) ------------------
    hpf_.render(filtBuf, trigger, hpfBuf, frames);
    for (int i = 0; i < frames; ++i)
    {
        hpfBuf[i] += (shmixBuf[i] / 24.0f) * sq(p.shGain);
    }

    // --- Amplifier --------------------------------------------------
    for (int i = 0; i < frames; ++i)
    {
        const float env = p.vcaAr ? arBuf[i] : adsrBuf[i];
        ampCtlBuf[i] = groomBuf[i] * p.vcaGain + env * sq(p.vcaEnvLvl);
    }
    amp_.render(hpfBuf, ampCtlBuf, out, frames);
}
