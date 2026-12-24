/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// jupiter_voice.h — Bristol - Roland Jupiter-8 voice core (one layer).
//
// Ports bristol/bristoljupiter.c (jupiterController + jupiterPreops
// + operateOneJupiter + jupiterPostops) for one of the two layers
// brightonJupiter.c drives (sid = lower, sid2 = upper; 8 voices in
// All mode, 4+4 in Dual/Split). Operators per voice (initSoundAlgo
// order): LFO1(16) LFO2(16) LFO1-delay ADSR(1) LFO2-delay ADSR(1)
// DCO1(30 bit1osc) DCO2(30) VCF(3) ADSR1(1) amp(2) ADSR2(1)
// noise(4) HPF(10). Defaults = factory slot 11 (lower) / slot 12
// (upper, loaded into the second layer at startup), devices 0..52.
//
// Chain (operateOneJupiter order): noise -> LFO1 (waveform select,
// through delay ADSR) -> ADSR1/ADSR2 (env-invert negates ADSR1) ->
// DCO1 (freq step + xmod from previous block's DCO2 + LFO1/env1 FM
// to selected VCOs + LFO2/bend mods when Mod Enable) -> DCO2 ->
// noise added to DCO2 -> mix (lmix/rmix) -> HPF -> VCF (env1/2 +
// LFO1 + LFO2/bend mods) -> amp (ADSR2*vcaEnv + LFO1*vcaLFO) ->
// layer pan. Master volume/balance gain is applied by the
// processor (jupiterVolume + postops gain value*0.01625, port
// normalised).
// Deviations: port level normalisation like the other Bristol
// ports; LFO1/noise are per-voice unless the Function-key UNI
// flags select the layer-global render; LFO2 is layer-global
// (Bristol renders it once in preops) with its delay envelope
// gated by any held note; LFO2 rate is the lfo.c reset value
// (3 Hz — the panel has no LFO2 rate device).
#pragma once
#include "voice_common.h"
#include "../engines/bit1osc_engine.h"
#include "../engines/lfo_engine.h"
#include "../engines/adsr_envelope_engine.h"
#include "../engines/filter_engine.h"
#include "../engines/hpf_engine.h"
#include "../engines/amplifier_engine.h"
#include "../engines/noise_engine.h"

class JupiterVoice
{
public:
    struct Params
    {
        float lfoRate = 0.6481f;                                                      // 0
        float lfoDelay = 0.2593f;                                                     // 1 (delay ADSR attack)
        int lfoWave = 0;                                                              // 2: 0 tri 1 ramp 2 sqr 3 s&h
        float modLfoLvl = 0.0f;                                                       // 3
        float modEnvLvl = 0.0f;                                                       // 4
        int modOscSel = 2;                                                            // 5: 0 VCO2 1 both 2 VCO1
        float pwmLvl = 1.0f;                                                          // 6
        int pwmSrc = 2;                                                               // 7: 0 env1 1 LFO1 2 manual
        float xmodLvl = 0.0f;                                                         // 8
        bool osc1_2 = true, osc1_4 = false, osc1_8 = false, osc1_16 = false;          // 9-12
        bool osc1Tri = true, osc1Ramp = false, osc1Pulse = true, osc1Square = false;  // 13-16
        int sync = 1;                                                                 // 17: 0 1->2, 1 off, 2 2->1
        bool osc2Sub = false;                                                         // 18
        bool osc2_2 = false, osc2_4 = true, osc2_8 = false, osc2_16 = false;          // 19-22
        float osc2Tune = 0.4229f;                                                     // 23
        bool osc2Tri = false, osc2Ramp = true, osc2Pulse = true;                      // 24-26
        bool noiseOn = false;                                                         // 27
        float mix = 0.4976f;                                                          // 28
        float hpf = 0.0f;                                                             // 29
        float cutoff = 0.3889f;                                                       // 30
        float resonance = 0.5741f;                                                    // 31
        int vcfMode = 0;                                                              // 32: 0 LP24 1 HP 2 BP
        float vcfEnvLvl = 0.2593f;                                                    // 33
        bool vcfEnvSel = false;                                                       // 34: 0 env1, 1 env2
        float vcfLfo = 0.0f;                                                          // 35
        float vcfKbd = 0.6111f;                                                       // 36
        float vcaEnv = 1.0f;                                                          // 37
        float vcaLfo = 0.0f;                                                          // 38
        float adsr1A = 0.0556f, adsr1D = 0.2407f, adsr1S = 0.2778f, adsr1R = 0.1481f; // 39-42
        float adsr1Kbd = 1.0f;                                                        // 43 velocity tracking
        bool envInv = false;                                                          // 44
        float adsr2A = 0.0017f, adsr2D = 0.4074f, adsr2S = 0.3889f, adsr2R = 0.2407f; // 45-48
        float adsr2Kbd = 1.0f;                                                        // 49
        float pw = 0.5926f;                                                           // 50
        bool xmodEnv = false;                                                         // 51
        float layerPan = 0.4915f;                                                     // 52
        // Mods panel / function keys (global, per-layer enables)
        float bendVcoDepth = 0.35f, bendVcfDepth = 0.45f;
        float lfo2VcoDepth = 0.05f, lfo2VcfDepth = 0.5f;
        bool bendVco1En = true, bendVco2En = false;
        bool bendVcfEn = true, lfo2VcoEn = true, lfo2VcfEn = true;
        float lfo2Delay = 0.5458f;
        bool modEnable = true;  // Mod Layer 1/2 button
        float bendWheel = 0.5f; // CC1 (bend slider)
        bool lfoUni = false, noiseUni = false, pinkNoise = false;
        bool env1Rezero = false, env1Cond = false;
        bool env2Rezero = false, env2Cond = false;
        float velocity = 1.0f;
    };
    void setSampleRate(double sr);
    void update(const Params& p);
    // lfo1Global/noiseGlobal/lfo2: layer-global buffers (UNI modes
    // and LFO2); may be nullptr when not rendered.
    void render(const float* gate, const float* trigger, const float* pitch, const float* lfo1Global,
                const float* noiseGlobal, const float* lfo2, int frames, float* out);
    bool envelopeDone() const;

private:
    double sampleRate_ = 44100.0;
    Params params_;
    lfo::Lfo lfo1_;
    adsr::AdsrEnvelope lfoDelayEnv_, adsr1_, adsr2_;
    bit1osc::Bit1Osc osc1_, osc2_;
    bristolhpf::HighPassFilter hpf_;
    bristolfilter::Filter filter_;
    amplifier::Amplifier amp_;
    noise::Noise noise_;
    bristolvoice::Scratch lfoRaw_, lfo1Buf_, delayBuf_, noiseBuf_;
    bristolvoice::Scratch adsr1Buf_, adsr2Buf_, pwmBuf_, stepBuf_;
    bristolvoice::Scratch pitch1Buf_, pitch2Buf_, osc1Buf_, osc2Buf_;
    bristolvoice::Scratch syncBuf_, mixBuf_, filtModBuf_, filtBuf_;
    bristolvoice::Scratch ampModBuf_, prevDco2_;
};

class JupiterGlobal
{
public:
    void setSampleRate(double sr);
    void update(const JupiterVoice::Params& p);
    // gate: any-note-held gate for the LFO2 delay envelope.
    void render(int frames, bool gateHeld);
    const float* lfo1() const { return lfo1Buf_.buf.data(); }
    const float* noise() const { return noiseBuf_.buf.data(); }
    const float* lfo2() const { return lfo2Buf_.buf.data(); }

private:
    JupiterVoice::Params params_;
    lfo::Lfo lfo1_, lfo2_;
    adsr::AdsrEnvelope lfo1Delay_, lfo2Delay_;
    noise::Noise noise_;
    bristolvoice::Scratch rawBuf_, delayBuf_, gateBuf_;
    bristolvoice::Scratch lfo1Buf_, lfo2Buf_, noiseBuf_;
};
