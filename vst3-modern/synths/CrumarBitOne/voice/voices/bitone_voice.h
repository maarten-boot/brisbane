// bitone_voice.h - Crumar Bit One voice core: port of Bristol
// bristol/bristolbitone.c operateOneBitone() + bitonePreops() over
// the ported Bristol operator engines (algo 16 LFO x2, algo 1 ADSR
// x4, algo 30 bit1osc DCO x2, algo 3 filter, algo 2 amplifier,
// algo 4 noise; soundCount 11, no integrated effects).
//
// One BitOneVoice = one Bristol voice of one layer. The processor
// owns two layers (lower 6 voices single / 3 split-layer, upper 3)
// and the per-layer global (UNI) LFO/noise rendering of
// bitonePreops via BitOneGlobals.
//
// Scaling (ported engines are normalised, Bristol internal +-12):
//   * DCO output is Bristol/24 (bit1osc_engine.h). Bristol mixes
//     dco2*2048 + dco1*dco1mix(value*2048) + noise*noisegain
//     (value*48, noise peaks ~50*gainOp). Normalised here:
//     mix = dco2 + dco1*addr98 + noise*addr34*0.117
//     (48*50/2048/10 approx, measured in audit; see README).
//   * Filter mod bus: Bristol adsr1buf peak ~11 (env gain ~1),
//     LFO +-1 * gain(0.2 max). Ported ADSR peak 11/12, so the env
//     is scaled *12 entering the bus, LFO gains as Bristol.
//   * VCA mod bus: Bristol adsr2buf 0..11 + LFO*0.5 max; ported
//     amplifier multiplies in port scale, so env stays 0..0.92 and
//     LFO VCA gains are divided by 12 to keep the ratio.
//   * DCO pitch mod: Bristol adds lfo*gain*wheelFactor*0.05 to the
//     freq step (1024*freq/sr). voice_common::modPitch adds
//     stepMod*sr/1024 Hz, so stepMod = lfo*gain*wheelFactor*0.05.
//   * PWM bus: Bristol pwmbuf in wavetable samples, gains value*64
//     for LFO and env (env peak 11 => 704 samples max). Ported:
//     lfo*addr*64 + envPort*12*addr*64.
//   * FM: Bristol adds dco1buf(+-12ish)*value*0.01 to DCO2 freq
//     step; ported dco1 is /24, so stepMod += dco1*24*addr77*0.01.
//   * Pan/postops: Bristol lpan/rpan then lgain/rgain*0.003125
//     into master (internal level ~2048*12). Ported output is
//     normalised: out = voice * pan * layerGain, layerGain from
//     the panel stereo routine (126/5,6) and volume pots (126/3,4
//     applied in processor). Final master trim in processor.
#pragma once

#include "voice_common.h"
#include "../engines/adsr_envelope_engine.h"
#include "../engines/amplifier_engine.h"
#include "../engines/bit1osc_engine.h"
#include "../engines/filter_engine.h"
#include "../engines/lfo_engine.h"
#include "../engines/noise_engine.h"

namespace bitonevoice {

// Per-layer engine state, updated from Brighton messages
// (controller/operator/value) by the processor. Defaults are the
// Bristol operator resets + bitoneInit defaults, NOT a memory:
// the processor applies factory slot 0 on top at startup, exactly
// as brightonBitOne.c configure does.
struct Params {
    // LFO1 / LFO2 (sound 0/1, env sound 2/3)
    int   lfo1Wave = 3;      // 0 tri 1 ramp 2 sqr 4 sh, else sine (flags 0)
    int   lfo2Wave = 3;      // ramp = down-ramp for LFO2
    float lfo1Rate = 0.735f; // reset step 3 => ~8.07 Hz
    float lfo2Rate = 0.735f;
    bool  lfo1Sync = false, lfo2Sync = false;       // addr 103/104
    float lfo1VelSens = 0, lfo2VelSens = 0;         // addr 10/62 (0/2,1/2)
    float lfo1WheelSens = 0, lfo2WheelSens = 0;     // addr 84/90 (0/3,1/3)
    float lfo1EnvA = 0, lfo2EnvA = 0;               // addr 8/60
    // init defaults: decay 12000, sustain 16000, release 1000 (/16383)
    float lfoEnvD = 12000.0f / 16383.0f;
    float lfoEnvS = 16000.0f / 16383.0f;
    float lfoEnvR = 1000.0f / 16383.0f;
    float lfo1EnvGain = 1, lfo2EnvGain = 1;         // addr 11/63
    float lfo1EnvVel = 0, lfo2EnvVel = 0;           // addr 85/91 (2/5,3/5)
    bool  lfo1EnvRezero = false, lfo2EnvRezero = false; // 107/108
    bool  lfo1EnvCond = false, lfo2EnvCond = false;     // 134/135
    bool  lfo1Uni = false, lfo2Uni = false;         // addr 86/92
    // LFO depths (126/17..20, 25..28) raw 0..1
    float lfo1Dco1 = 0, lfo1Dco2 = 0, lfo1Vcf = 0, lfo1Vca = 0;
    float lfo2Dco1 = 0, lfo2Dco2 = 0, lfo2Vcf = 0, lfo2Vca = 0;
    float wheelGain = 0;                            // addr 12 (126/12)
    float mwd = 0;                                  // addr 68 (126/43)
    // PWM depths (126/32..37) raw
    float envPwm1 = 0, envPwm2 = 0;
    float lfo1Pwm1 = 0, lfo1Pwm2 = 0, lfo2Pwm1 = 0, lfo2Pwm2 = 0;
    // DCO1 (sound 4) / DCO2 (sound 5): harmonic gains + waveforms
    float dco1Harm[4] = {1, 0.2f, 0.2f, 1};
    float dco2Harm[4] = {1, 0.2f, 0.2f, 1};
    float dco1Tri = 1, dco1Ramp = 0.5f, dco1Pulse = 1;
    float dco2Tri = 1, dco2Ramp = 0.5f, dco2Pulse = 1;
    float dco1Square = 0, dco1Sub = 0;              // addr 140/141
    float dco2Square = 0, dco2Sub = 0;              // addr 142/143
    int   dco1Semi = 0, dco2Semi = 0;               // addr 31/42 stepped
    float dco1Pw = 0.5f, dco2Pw = 0.5f;             // addr 32/43
    float dco1VelPwm = 0, dco2VelPwm = 0;           // addr 33/44 (4/10,5/10)
    float dco2Tune = 0.5f;                          // addr 45 (5/9)
    bool  sync = false;                             // addr 78
    float fm = 0;                                   // addr 77 (126/40)
    float dco1Mix = 0;                              // addr 98 (126/41)
    // Filter (sound 6) + env (sound 7)
    float cutoff = 0.5f, resonance = 0.5f;          // addr 19/20 raw as sent
    float filterMod = 1;                            // addr 21 (6/2)
    float keyTrack = 0;                             // addr 18 (6/3)
    int   filterType = 0;                           // addr 97 -> 0,1,4
    bool  envInv = false;                           // addr 23
    float fEnvA = 0, fEnvD = 0, fEnvS = 0, fEnvR = 0; // addr 13..16
    float fEnvGain = 16000.0f / 16383.0f;           // init (7,4,16000)
    float fEnvVel = 1;                              // addr 17 (7/5), reset 1
    float fEnvVelAdr = 0;                           // addr 22 (7/8)
    bool  fEnvRezero = false, fEnvCond = false;     // 105/132
    // Amp env (sound 9)
    float aEnvA = 0, aEnvD = 0, aEnvS = 0, aEnvR = 0; // addr 49..52
    float aEnvGain = 1;                             // addr 48 (9/4)
    float aEnvVel = 1;                              // addr 46 (9/5), reset 1
    float aEnvVelAdr = 0;                           // addr 47 (9/8)
    bool  aEnvRezero = false, aEnvCond = false;     // 106/133
    // Noise (sound 10)
    float noiseGainOp = 1024.0f / 16383.0f;         // init (10,0,1024)
    bool  noisePink = false;                        // addr 136 (10/1)
    float noisePinkAmt = 0;                         // addr 137 (10/2)
    float noiseMix = 0;                             // addr 34 (126/8)
    bool  noiseUni = false;                         // addr 99
    // Layer gains/pans from panel stereo routine (126/3..6)
    float lGain = 0, rGain = 0;                     // volume pots 206/207
    float lPan = 0, rPan = 0;                       // stereo routine
    bool  unison = false;                           // addr 80 (126/7)
    bool  detuneOn = false; // addr 119 NRP detune (voice detune ~1)
};

// Per-layer global (UNI) sources: bitonePreops renders noise and
// UNI LFOs once per block, through their delay envelopes, gated
// by the layer's held notes (Bristol uses the first voice).
struct Globals {
    lfo::Lfo lfo1, lfo2;
    adsr::AdsrEnvelope env1, env2;
    noise::Noise noise;
    amplifier::Amplifier amp;
    bristolvoice::Scratch scratch, envBuf, lfo1Buf, lfo2Buf, noiseBuf;
    bool gateOn = false;
    float velocity = 1.0f;
    void setSampleRate(double sr);
    // Renders whichever UNI sources are enabled into lfo1Buf /
    // lfo2Buf / noiseBuf (zeroed otherwise). gateBuf is the layer
    // gate (any held note), modwheel 0..1.
    void render(const Params& p, const float* gateBuf, float modwheel,
                int frames, double sampleRate);
};

class Voice {
public:
    void setSampleRate(double sr);
    void reset();
    bool envelopeDone() const { return ampEnv_.isDone(); }
    static float envGainPublic(float g, float vt, float v)
    { return envGain(g, vt, v); }
    static float lfoRateEffPublic(float r, float vs, float ws, float v,
                                  float w, double sr)
    { return lfoRateEff(r, vs, ws, v, w, sr); }

    // pitch: normalized pitch buffer (0.5 = A440) incl. glide/bend/
    // transpose; gate: 1 while held (sustain pedal applied by
    // processor); velocity: mapped velocity 0..1; modwheel 0..1.
    // gLfo1/gLfo2/gNoise: UNI buffers from Globals or nullptr.
    // Adds into outL/outR with pan gains lg/rg (already resolved
    // incl. single-mode voice-index parity swap by processor).
    void render(const Params& p, const float* pitch, const float* gate,
                float velocity, float modwheel,
                const float* gLfo1, const float* gLfo2, const float* gNoise,
                float lg, float rg, float* outL, float* outR, int frames);

private:
    void update(const Params& p, float velocity, float modwheel);
    static float envGain(float gain, float velTrack, float velocity)
    {
        // envelope.c: if param5 int != 0
        //   gain = param4 * (velocity*param5 + (1-param5))
        if (velTrack == 0.0f) return gain;
        return gain * (velocity * velTrack + (1.0f - velTrack));
    }
    static float envAttack(float attack, float velAdr, float velocity)
    {
        // envelope.c MM_PARAM: attack^2 scaled by (1-vel*param8)^2
        if (velAdr == 0.0f) return attack;
        float f = 1.0f - velocity * velAdr;
        if (f < 0.0f) f = 0.0f;
        return attack * f;
    }
    static float lfoRateEff(float rate, float velSens, float wheelSens,
                            float velocity, float modwheel, double sr)
    {
        // lfo.c: step += velocity*param2*15 + wheel*param3*15
        // (param2/3 stored value*15); step = 16384*freq/sr.
        if (velSens == 0.0f && wheelSens == 0.0f) return rate;
        double freq = 0.1 + (double) rate * rate * rate * 20.0;
        freq += (velocity * velSens + modwheel * wheelSens) * 15.0
                * sr / 16384.0;
        double r = std::cbrt((freq - 0.1) / 20.0);
        if (r < 0.0) r = 0.0;
        if (r > 2.0) r = 2.0;
        return (float) r;
    }

    lfo::Lfo lfo1_, lfo2_;
    adsr::AdsrEnvelope lfo1Env_, lfo2Env_, filtEnv_, ampEnv_;
    bit1osc::Bit1Osc dco1_, dco2_;
    bristolfilter::Filter filter_;
    amplifier::Amplifier amp_;
    noise::Noise noise_;
    double sampleRate_ = 44100.0;
    bristolvoice::Scratch noiseBuf_, scratch_, lfo1Buf_, lfo2Buf_,
        envBuf_, filtEnvBuf_, ampEnvBuf_, stepBuf_, pwmBuf_,
        dco1Buf_, dco2Buf_, syncBuf_, mixBuf_, modBuf_, outBuf_;
};

} // namespace bitonevoice
