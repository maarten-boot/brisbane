/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// axxe_voice.h — Bristol - ARP Axxe voice core.
//
// Ports the Bristol Axxe voice (bristol/bristolaxxe.c: axxePreops +
// operateOneAxxe + axxeController, panel dispatch in
// brighton/brightonAxxe.c) as a single monophonic voice. Bristol
// originals are ground truth; defaults = factory memory axxe11.mem
// (memory/axxe/, loaded by axxeConfigure at startup, initmem = 11),
// decoded device-by-device. The .mem files hold 30 device floats
// (header count 30 = ACTIVE_DEVS). Only axxe11.mem and axxe12.mem
// ship in Bristol 0.60.11.
//
// Operators (bristolAxxeInit sound[] order):
//   0 Prophet DCO (algo 8, ramp on: axxeInit 0,4,16383),
//   1 Prophet DCO (algo 8, PWM square on: axxeInit 1,6,16383;
//     ramp/tri/sine reset off), 2 LFO (16, sync on: 2,1,16383),
//   3 filter (3, type 4 Huovilainen: 3,4,4; mod amount 1: 3,2,16383),
//   4 ADSR (1, gain 1: 4,4,16383), 5 amplifier (2), 6 noise (4),
//   7 grooming envelope (1, axxeInit constants below).
//
// Chain (operateOneAxxe order):
//   preops: noise; LFO sine/square/S&H (S&H input = noise buffer)
//   auto-repeat retrigger timer (lfoAuto, see below)
//   ADSR envelope
//   DCO0 ramp + DCO1 PWM square, same freqbuf: key pitch plus
//     FM mods sine/square/S&H/ADSR (axxeController cases 2..5,
//     LINEAR gains: sine/square value, S&H value/16, ADSR value,
//     added in wavetable step units; trill adds sine * 0.2)
//     PWM mod on DCO1 only: sine * value*512 + ADSR * value*100
//     wavetable samples (cases 6/7)
//   mixer LINEAR (cases 8..10): noise*m_noise + ramp*m_ramp +
//     pulse*mixPulse (Bristol's common x96 absorbed)
//   filter, mod scratch = sine*f_sine + ADSR*f_adsr (cases 11/12)
//   amplifier, control = groomingEnv*a_gain + ADSR*a_adsr
//     (cases 13/14, linear)
//
// Switches:
//   * Device 24 Pink/White -> noise param 1. axxeInit never sets
//     the pink amount (6,2), whose reset writes int_val leaving
//     float_val = 0: Bristol pink is silent. Kept verbatim.
//   * Device 25 LFO S/M -> axxeController case 15: with
//     voicecount == 1 (the Axxe is monophonic) this is MULTITRIG
//     (value nonzero = multitrig on). The A_LFO_MULTI branch is
//     unreachable at voicecount 1 and is not ported.
//   * Device 26 LFO Trig -> axxeAutoTrig: device value 0 enables
//     the auto envelope repeat (126/19 sent with the LFO Freq
//     slider value), value 1 disables it (126/19 sent 0). Params
//     store the musical meaning (lfoAutoRepeat, default off since
//     axxe11 device 26 = 1); processor/editor invert at the seam.
//     Repeat period from axxeController case 19: lfoAuto buffers
//     of 256 samples, low = 0.1/(256/sr), count = low + 100*low*
//     gainTable[(1-value)*16383].gain, and gainTable[i].gain is
//     the exponential table of midihandlers.c (~16384^(i/16384)/
//     16384), so period = 0.1 * (1 + 100 * 16384^-value) seconds
//     (10.1 s at value 0, ~0.1 s at value 1, as the Bristol
//     comment says). Retrigger is BRISTOL_KEYREON while the key
//     is held: both ADSR and grooming envelope restrike.
//   * PPC pads (devices 27/28/29): Flat/Sharp set gtune =
//     1 + (note_diff - 1) * (-2/+2) (cases 16/18), i.e. -/+2
//     semitones (processor applies exact semitones, as the
//     Odyssey port does for its -/+1); Trill adds LFO sine * 0.2
//     to the freq buffer (case 17).
//   * Grooming envelope constants from axxeInit: attack
//     20/16384, decay 1000/16384, sustain 1, release 50/16384,
//     gain 1, velocity tracking off (7,5,0), rezero off (7,6,0).
//
// Deviations (documented): levels normalized to port scale (+-1)
// like the other Bristol voice ports; envelope buffers x12, osc/
// noise audio x24 internal-units convention for mod buses; noise
// gain 0.2 matches Bristol's noise reset level ratio (see
// Odyssey port note). One voice: Bristol voicecount > 1 would run
// the LFO per-voice and turn device 25 into the LFO-multi switch;
// the Axxe is monophonic, voicecount = 1 behaviour is ported.

#pragma once

#include "voice_common.h"
#include "../engines/prophet_dco_engine.h"
#include "../engines/lfo_engine.h"
#include "../engines/adsr_envelope_engine.h"
#include "../engines/filter_engine.h"
#include "../engines/amplifier_engine.h"
#include "../engines/noise_engine.h"

class AxxeVoice
{
public:
    struct Params
    {
        // Defaults = axxe11.mem devices 0..29. Device index in
        // comments. lfoAutoRepeat stores the musical meaning
        // (device 26 value 0 = repeat on; axxe11 has 1 = off).
        float glide = 0.0f;            // 0  value^2 * glidemax (proc)
        int transpose = 0;             // 1  0/1/2 -> panel kbd 36/48/60
        float vcoSineMod = 0.0727273f; // 2  FM sine, linear
        float vcoSquareMod = 0.0f;     // 3  FM square, linear
        float vcoShMod = 0.0f;         // 4  FM S&H, value/16
        float vcoAdsrMod = 0.0f;       // 5  FM ADSR, linear
        float vcoPw = 0.4015748f;      // 6  DCO1 pulse width
        float vcoPwmLfo = 0.9133858f;  // 7  PWM sine *512
        float vcoPwmAdsr = 0.1090909f; // 8  PWM ADSR *100
        float lfoFreq = 0.0787402f;    // 9  also auto-repeat rate
        float mixNoise = 0.0f;         // 10 linear
        float mixRamp = 0.2909091f;    // 11 linear
        float mixPulse = 0.8363637f;   // 12 linear (x96 absorbed)
        float cutoff = 0.0f;           // 13 factory value as shipped
        float resonance = 0.8582677f;  // 14
        float kbdTrack = 0.0727273f;   // 15 filter key tracking
        float vcfSine = 0.1818182f;    // 16 filter mod sine
        float vcfAdsr = 1.0f;          // 17 filter mod ADSR
        float vcaGain = 0.7187938f;    // 18 grooming env level
        float vcaAdsr = 0.4181818f;    // 19 ADSR level
        float attack = 0.1102362f;     // 20
        float decay = 0.527559f;       // 21
        float sustain = 0.2181818f;    // 22
        float release = 0.031496f;     // 23
        bool noisePink = false;        // 24 1 pink (silent) / 0 white
        bool multitrig = true;         // 25 device 1 = multitrig on
        bool lfoAutoRepeat = false;    // 26 device 0 = repeat on
        bool pitchFlat = false;        // 27 PPC flat -2 st
        bool pitchTrill = false;       // 28 PPC trill
        bool pitchSharp = false;       // 29 PPC sharp +2 st
        // Runtime (not panel):
        float velocity = 1.0f;
    };

    void setSampleRate(double sr);
    void update(const Params& p);
    // gate/trigger/pitch per sample; pitch normalized (0.5 = A440),
    // already includes bend, PPC gtune and glide (processor).
    void render(const float* gate, const float* trigger, const float* pitch, int frames, float* out);
    bool envelopeDone() const;

private:
    double sampleRate_ = 44100.0;
    Params params_;
    double autoCount_ = 0.0; // mods->lfoAutoCount, in samples

    noise::Noise noise_;
    lfo::Lfo lfo_;
    adsr::AdsrEnvelope adsrEnv_, groomEnv_;
    prophetdco::ProphetDco dcoRamp_, dcoPulse_;
    bristolfilter::Filter filter_;
    amplifier::Amplifier amp_;

    bristolvoice::Scratch noiseBuf_, noiseIntBuf_, sineBuf_, squareBuf_;
    bristolvoice::Scratch shBuf_, adsrBuf_, groomBuf_, gateBuf_;
    bristolvoice::Scratch rampBuf_, pulseBuf_, mixBuf_, filtModBuf_;
    bristolvoice::Scratch filtBuf_, ampCtlBuf_, pitchModBuf_, pwmBuf_;
};
