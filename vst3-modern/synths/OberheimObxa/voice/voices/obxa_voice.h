/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// obxa_voice.h — Bristol - Oberheim OB-Xa voice core.
//
// Ports the Bristol OB-X engine (bristol/bristolobx.c:
// operateOBXPreops + operateOneOBX + operateOBXPostops +
// obxController) as two complete 5-voice layers (brightonOBXa.c
// obxaInit: sid = layer A with 10 voices for Poly mode, sid2 =
// layer B with 5; Poly/Split/Layer routing in obxaSetMode).
// Defaults = factory memory obxa11.mem (loaded by obxaConfigure
// at startup, bank 1 location 1), both layers decoded.
// ACTIVE_DEVS = 45 per layer; the .mem holds layer A at offset
// 72 and the second-layer param image (param[80..159]) at offset
// 320, as obxaLoadMemory/obxaSaveMemory read/write it. Device 15
// carries raw Osc1 PW; Osc2 PW raw lives in param[142]/[143].
// obxa11.mem carries damaged raw PW values (142253584 /
// 253641600); Bristol sends them to the DCOs where pulse width
// saturates, so they clamp to 1.0 here.
//
// Chain (bristolobx.c order, per layer): preops noise + LFO
// (sine/square/S&H merged only when a wave switch is on, else
// previous buffer kept) + Mods-panel second LFO (sound[8] sine;
// rate (8,0), depth wheelmod (126,26), Lower/Upper + Osc1/Osc2/
// PWM enables (126,25/27/29), scaled by mod wheel CC1 default
// 0.5). MULTI LFO (126,22) moves the main LFO into each voice
// and syncs the mod LFO to note-on (8,1). Per voice: filter
// ADSR -> Osc1 (step + LFO FM*d_mod1*0.4 + modLFO*wheelmod*CC1
// *0.6; PWM scratch LFO*d_mod2*128 + modLFO*wheelmod*CC1*512)
// -> Osc2 (Osc1-Env adds filter env*d_mod1 to step, 126,23;
// sync to Osc1) -> mixer switches (Osc1 x1, Osc2 x0.25/0.5/1,
// noise button x0.4 of unit*0.21/24) -> filter2 type 4 (12/24
// button = pole remix 1/0, obxaFilter (4,7); VCF KBD drops the
// cutoff knob, verbatim) -> amp ADSR (+ tremolo LFO*d_mod2*0.4,
// 126,18) -> amplifier. Balance (126,28) postops pan applied
// by the processor: left (1-pan)*2, right pan*2.
// Deviations: port level normalization like the other Bristol
// ports; preops rendered once per block per layer.
#pragma once

#include "voice_common.h"
#include "../engines/prophet_dco_engine.h"
#include "../engines/lfo_engine.h"
#include "../engines/adsr_envelope_engine.h"
#include "../engines/filter_engine.h"
#include "../engines/amplifier_engine.h"
#include "../engines/noise_engine.h"

class ObxaVoice
{
public:
    struct Params
    {
        // Defaults = obxa11.mem layer A (device index in
        // comments); layer B defaults in the processor table.
        float glide = 0.4157f;      // 0
        bool unison = false;        // 1
        float osc2Detune = 0.5371f; // 2
        float lfoFreq = 0.3271f;    // 3
        bool lfoSine = true;        // 4
        bool lfoSquare = false;     // 5
        bool lfoSH = false;         // 6
        float fmDepth = 0.1300f;    // 7 d_mod1
        bool fmOsc1 = true;         // 8
        bool fmOsc2 = false;        // 9
        bool fmFilt = false;        // 10
        float pwmDepth = 0.3984f;   // 11 d_mod2
        bool pwmOsc1 = true;        // 12
        bool pwmOsc2 = true;        // 13
        int osc1Transpose = 1;      // 14
        float osc1PW = 1.0f;        // 15 raw damaged -> clamp
        float osc2PW = 0.2369f;     // param[142] 3881/16383
        float oscPWPanel = 1.0f;    // 15 knob
        int osc2Tune = 8;           // 16
        bool osc1Saw = false;       // 17
        bool osc1Pulse = true;      // 18
        bool osc1Tri = false;
        bool osc1Env = false;  // 19
        bool sync = false;     // 20
        bool osc2Saw = true;   // 21
        bool osc2Pulse = true; // 22
        bool osc2Tri = false;
        bool filter12_24 = false;     // 23
        float cutoff = 0.2853f;       // 24
        float resonance = 0.8840f;    // 25
        float modLevel = 0.8995f;     // 26
        bool mixOsc1 = true;          // 27
        bool vcfKbd = false;          // 28
        bool mixOsc2Half = true;      // 29
        bool mixOsc2Full = true;      // 30
        bool mixNoise = false;        // 31
        float vcfAttack = 0.0f;       // 32
        float vcfDecay = 0.6746f;     // 33
        float vcfSustain = 0.0879f;   // 34
        float vcfRelease = 0.6144f;   // 35
        float vcaAttack = 0.0f;       // 36
        float vcaDecay = 0.6429f;     // 37
        float vcaSustain = 0.4415f;   // 38
        float vcaRelease = 0.1586f;   // 39
        float masterVolume = 0.6429f; // 40 per layer
        bool reset = false;           // 41
        bool tremolo = false;         // 42
        float balance = 0.6070f;      // 43
        float masterTuning = 0.5432f; // 44
        float modLfoRate = 0.7857f;   // Mods 0
        float modLfoDepth = 0.0391f;  // Mods 3 wheelmod
        bool modOsc1 = false;         // Mods 6
        bool modOsc2 = false;         // Mods 7
        bool modPwm = true;           // Mods 8
        bool multiLfo = true;         // Mods 12
        float modWheel = 0.5f;        // CC1 default
        float velocity = 1.0f;
    };

    void setSampleRate(double sr);
    void update(const Params& p);
    void render(const float* gate, const float* trigger, const float* pitch, const float* lfo, const float* noise,
                const float* modSine, int frames, float* out);
    bool envelopeDone() const;

private:
    double sampleRate_ = 44100.0;
    Params params_;
    adsr::AdsrEnvelope filtEnv_;
    prophetdco::ProphetDco osc1_, osc2_;
    bristolfilter::Filter filter_;
    adsr::AdsrEnvelope ampEnv_;
    amplifier::Amplifier amp_;
    lfo::Lfo voiceLfo_;
    bristolvoice::Scratch fenvBuf_, osc1Buf_, osc2Buf_, filtInBuf_;
    bristolvoice::Scratch filtModBuf_, filtBuf_, aenvBuf_;
    bristolvoice::Scratch pitchModBuf_, pwmModBuf_, stepModBuf_;
    bristolvoice::Scratch sineBuf_, sqrBuf_, shBuf_, shInBuf_;
    bristolvoice::Scratch voiceLfoBuf_;
};

class ObxaGlobal
{
public:
    void setSampleRate(double sr);
    void update(const ObxaVoice::Params& p);
    void render(int frames, bool modTrigger);
    const float* lfo() const { return lfoBuf_.buf.data(); }
    const float* noise() const { return noiseBuf_.buf.data(); }
    const float* modSine() const { return modBuf_.buf.data(); }

private:
    ObxaVoice::Params params_;
    lfo::Lfo lfo_;
    lfo::Lfo modLfo_;
    noise::Noise noise_;
    bristolvoice::Scratch sineBuf_, sqrBuf_, shBuf_;
    bristolvoice::Scratch lfoBuf_, noiseBuf_, shInBuf_, modBuf_;
    bristolvoice::Scratch trigBuf_;
};
