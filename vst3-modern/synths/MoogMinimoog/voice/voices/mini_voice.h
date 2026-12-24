/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// mini_voice.h — Bristol - Minimoog voice core.
//
// Ports the Bristol Mini voice (bristol/bristolmm.c
// operateOneMMVoiceFinal + bristolGlobalController) as a single
// monophonic voice: 3 x DCO + Noise + 2 x ADSR + Filter + Amplifier.
// Bristol originals are ground truth; defaults = factory memory
// mini0.mem (memory/mini/mini0.mem, loaded by brightonMini.c
// miniConfigure at startup), decoded device-by-device.
//
// Chain (bristolmm.c order):
//   osc3 (tracking or LFO-rate) -> [mix osc3] -> noise -> [mix noise]
//   -> mod bus = CC1 * (S&H(noise @ osc3 zero-cross) * mixmod
//                       + osc3 * (1 - mixmod))
//   -> osc1 [mix] (+ mod bus into freq if Osc Mod 1)
//   -> osc2 [mix] (+ mod bus into freq if Osc Mod 2)
//   -> filter ADSR (+ mod bus * 0.5 if Filter Mod)
//   -> filter (contour = mod amount, Huovilainen type 4)
//   -> amp ADSR -> amplifier
//
// Bristol quirks kept verbatim:
//   * "Filter Release" knob is the filter ADSR *sustain* (dispatch
//     3,2); filter release = decay knob if Release switch on, else
//     1024/16383 (miniDualFilterDecay).
//   * Amp "Release" knob is amp sustain (dispatch 5,2); amp release
//     = decay knob if Release switch on, else 1024/16383
//     (miniDualDecay).
//   * "Filter Velocity" button is filter key tracking (filter
//     param 3, 0/1); "Filter KBD" button is amp-envelope velocity
//     tracking on/off (envelope param 5). Labels are Bristol's.
//   * Osc3 LFO switch OFF = keyboard tracking ON (OSC3_TRACKING);
//     switch ON = osc3 at fixed low rate 0.001 + CC1*0.03125 in
//     normalized pitch units (bristolmm.c), rate from mod wheel.
//   * A-440 switch: reference tone (see processor; Bristol generates
//     it in the audio thread, s440holder).
//
// Deviations (documented):
//   * Ext input: no external audio input in the plugin, so Mix Ext /
//     Ext Mix lvl have no signal to mix (Bristol: startbuf *
//     extgain * 2). Knobs/switch still dispatch and save in memory.
//   * Levels normalized to port scale (+-1) like the other Bristol
//     voice ports; Bristol's scratch *= 256 gain staging is absorbed
//     into the normalization (osc gains are the mix knobs).
//   * Pressure (voice->press + chanpressure) = 0: osc mod depth
//     factor is Bristol's 0.5 base term.

#pragma once

#include "voice_common.h"
#include "../engines/dco_engine.h"
#include "../engines/adsr_envelope_engine.h"
#include "../engines/filter_engine.h"
#include "../engines/amplifier_engine.h"
#include "../engines/noise_engine.h"

class MiniVoice
{
public:
    struct Params
    {
        // Defaults = mini0.mem device values (see header note).
        float tune = 0.504f;  // gtune, +-1 semitone (controller 10,0)
        float glide = 0.102f; // value^2 * 5 s (processor applies)
        float modMix = 0.0f;  // Mod knob = mixmod (controller 11)
        int osc1Transpose = 2, osc2Transpose = 2, osc3Transpose = 4;
        float osc2Tune = 0.482f, osc3Tune = 0.526f;   // +-7 st (dco param2)
        int osc1Wave = 3, osc2Wave = 3, osc3Wave = 0; // 0..5 panel
        float osc1Mix = 0.673f, extMix = 0.0f, osc2Mix = 0.813f;
        float noiseMix = 0.0f, osc3Mix = 0.569f;
        float cutoff = 0.479f, emphasis = 0.272f, contour = 0.963f;
        float filtAttack = 0.0f, filtDecay = 0.099f;
        float filtSustain = 0.0f; // "Filter Release" knob
        float attack = 0.013f, decay = 0.391f;
        float sustain = 0.122f; // amp "Release" knob
        float masterVolume = 0.507f;
        bool power = true; // MASTER_ONOFF
        bool a440 = false;
        bool mixOsc1 = true, mixExt = false, mixOsc2 = true;
        bool mixNoise = false, mixOsc3 = false;
        bool noisePink = false; // White/Pink
        bool oscMod1 = false, oscMod2 = false;
        bool osc3Lfo = true; // mini0 device 36 = 0: tracking OFF, LFO rate
        bool releaseSwitch = false;
        bool multitrig = false;
        bool filterMod = true;
        bool filterVelocity = true; // filter key tracking (param 3)
        bool filterKbd = false;     // amp env velocity tracking
        // Runtime (not panel):
        float modWheel = 0.5f; // CC1, Bristol contcontroller[1]
        float velocity = 1.0f;
    };

    void setSampleRate(double sr);
    void update(const Params& p);
    // gate/trigger/pitch per sample; pitch normalized (0.5 = A440),
    // already includes gtune, bend and glide (processor).
    void render(const float* gate, const float* trigger, const float* pitch, int frames, float* out);
    bool envelopeDone() const;

private:
    double sampleRate_ = 44100.0;
    Params params_;
    float shSample_ = 0.0f;   // S&H held noise value (mMods csample)
    float shLastOsc3_ = 0.0f; // mMods lsample

    dco::Dco osc1_, osc2_, osc3_;
    noise::Noise noise_;
    adsr::AdsrEnvelope filtEnv_, ampEnv_;
    bristolfilter::Filter filter_;
    amplifier::Amplifier amp_;

    bristolvoice::Scratch osc3Buf_, noiseBuf_, modBuf_, scratchBuf_;
    bristolvoice::Scratch pitchBuf_, oscBuf_, fenvBuf_, filtBuf_, aenvBuf_;
};
