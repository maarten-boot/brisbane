/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// sonic6_voice.h — Bristol - Moog Sonic Six voice core.
//
// Ports the Bristol Sonic6 voice (bristol/bristolsonic6.c:
// operateSonic6Preops + operateOneSonic6Voice +
// operateSonic6Postops + sonic6GlobalController, panel dispatch
// in brighton/brightonSonic6.c) as a single monophonic voice
// (sonic6App emulate.voices = 1; Bristol does not implement the
// real Sonic Six duophonic keyboard split — both oscillators
// track the one voice, OscA without glide, OscB with glide).
// Defaults = factory slot 16 clamped to the panel ranges.
// DEVIATION (field fix, documented): Bristol standalone loads
// slot 11 at startup (sonic6Configure, initmem 11,
// BRISTOL_FORCE), but slot 11 is silent in the plugin and in
// Bristol alike: the shipped memory/sonic6/*.mem files are
// Minimoog memories (algo "mini", 42 floats); FORCE bypasses
// Bristol's algo rejection and reads 42 floats into the 60
// active devices, and slot 11's device 41 (VCF-Cutoff) is 0
// with direct outputs (42..59, beyond the file) at 0, so a
// fresh instance makes no sound until the cutoff is raised.
// Bristol's own remedy is its -load N startup option
// (brighton.c: -load sets synth->location, sonic6Init uses it
// as initmem); the plugin equivalent is to start on a
// sounding factory slot. Slot 16 (sonic616.mem, bank 1 loc 6,
// cutoff 1, ASR envelope, attack 0) is that slot: every
// default value below is verbatim factory data clamped/
// rounded exactly as a panel load of slot 16 produces, no
// invented patch values. Slot 11 remains in memory and loads
// dark exactly as Bristol ships it. Devices 42..59 keep
// their prior value on a Bristol load (zero here,
// deterministic). Raw out-of-range values are preserved in
// the seeded memory slots.
//
// Operators (bristolSonic6Init sound[] order): 0/1 Prophet DCO
// (algo 8), 2 ringmod (20), 3 ADSR (1), 4 filter (3),
// 5 amplifier (2), 6 noise (4), 7/8 LFO X/Y (16);
// effect[0] reverb (22, in the processor).
//
// Chain (operateOneSonic6Voice order, verbatim):
//   preops noise + LFO X/Y (unless Multi, same instance mono)
//   -> ADSR (LFO X/Y retrigger) -> LFO tempering (dest:
//   ADSR / mod wheel / master=untempered) -> LFO X/Y mix
//   (genXY) -> OscA (KBD no-glide / LFO step 1.0 / HIGH step
//   10.0, FM from XY + ADSR) -> direct A -> OscB (glide, FM
//   from XY + OscA, PWM from XY) -> direct B -> ringmod
//   (src1 OscA/ext, src2 XY*12/OscB) -> direct RM -> mixer
//   (OscA/B genAB, RM, noise, ext) -> filter (mod ADSR + XY)
//   -> amplifier (ADSR) or Bypass (filter*12) -> master volume
//   (postops) -> reverb (processor, always runs).
//
// Bristol quirks kept verbatim:
//   * OscB FM knobs are swapped in the engine: panel
//     OscB-FM-XY (device 23, controller 126/23) sets modb_a
//     (OscA audio FM, value^3); panel OscB-FM-OscA (device 24,
//     126/24) sets modb_xy (LFO FM, value^2*50).
//   * LFO Y ADSR-tempering accumulates (lfoybuf not zeroed
//     before the amplifier, unlike X): Y = lfo + lfo*0.1*env.
//   * LFO dest 2 ("master") also scales the LFO rate by the
//     LFO-MasterF slider (sonic6LFOFreq); the Y-rate knob path
//     in Bristol checks the X dest instead of Y (documented
//     deviation: rate scaling follows each LFO's own dest, as
//     the master-slider path does).
//   * Waveform rocker (sonic6Waveform): 2 = triangle,
//     1 = ramp, 0 = PWM square. Transpose rocker sends
//     3-value (0 -> +1 octave, 1 -> unity, 2 -> -1 octave).
//   * EnvType (sonic6Envelope): 0 AR (decay=release, sustain
//     0), 1 ASR (decay=release knob, sustain full), 2 ADSD
//     (release=decay), 3 ADSR. Inactive knobs do nothing.
//   * TriggerKBD is ADSR param 6 (rezero on retrigger);
//     Velocity is ADSR param 5 (velocity tracking on/off).
//   * Filter KBD rocker sends key-track 0 / 8192 (0.5);
//     filter mod amount 8192 (0.5), type 4 Huovilainen,
//     gain 1, mode LP (sonic6Init constants).
//   * Noise gain 10024/16383, pink amount 4096/16383;
//     WhitePink rocker is noise param 1. Ringmod gains all
//     8192/16383. LFO sync on (init 7,1 / 8,1 = 16383).
//   * genXY == 1 exactly routes LFO X -> OscA and Y -> OscB
//     instead of the XY mix. RM src rockers: 0 selects
//     OscA / XY, 1 selects ext / OscB (flag set on value 0).
//   * Dummy devices 12/13/21/22/54 and withdrawn dummies
//     59..67 (59 in ACTIVE_DEVS) dispatch to (126,101): no
//     engine effect. Global tune device 60 is outside
//     ACTIVE_DEVS (processor gtune, +-1 semitone).
//
// Deviations (documented, same class as the other Bristol
// ports): levels normalized to port scale (+-1 audio,
// envelope /12, DCO /24); Bristol internal gains (direct
// x128/x64, mixer x4, filter input x96, bypass x12) are
// absorbed into that normalization keeping panel gain laws
// and relative direct/filtered balance. No audio input bus
// in the VST3, so Mix-Ext and RM ext source are silent in
// the host; the voice core takes an external buffer and the
// audit drives it directly. Negative oscillator steps clamp
// to a near-zero frequency. LFO-Multi: mono voice, one LFO
// instance either way. Idle voice is not rendered, so the
// preops LFO/noise phase freezes while idle.
#pragma once

#include <array>
#include "voice_common.h"
#include "../engines/prophet_dco_engine.h"
#include "../engines/ringmod_engine.h"
#include "../engines/lfo_engine.h"
#include "../engines/adsr_envelope_engine.h"
#include "../engines/filter_engine.h"
#include "../engines/amplifier_engine.h"
#include "../engines/noise_engine.h"

class Sonic6Voice
{
public:
    static constexpr int kDevices = 60; // ACTIVE_DEVS

    struct Params
    {
        // Panel devices 0..59 in locations-table order.
        // Defaults = sonic616.mem clamped (see header).
        // Stepped devices rounded (d6 raw 0.5000, d11 0.9731,
        // d16 0.3904, d20 0.0739 in sonic616.mem).
        std::array<float, kDevices> d = {0.5127116441726685f,
                                         0.0f,
                                         0.0f,
                                         1.0f,
                                         1.0f,
                                         3.0f,
                                         1.0f,
                                         0.49957966804504395f,
                                         1.0f,
                                         1.0f,
                                         2.0f,
                                         1.0f,
                                         0.0f,
                                         0.9851393103599548f,
                                         0.0f,
                                         0.9216674566268921f,
                                         0.0f,
                                         0.41566649079322815f,
                                         0.48864656686782837f,
                                         0.0f,
                                         0.0f,
                                         0.793976366519928f,
                                         0.0f,
                                         0.0492023266851902f,
                                         0.90443354845047f,
                                         0.9126567840576172f,
                                         1.0f,
                                         0.0f,
                                         1.0f,
                                         0.0f,
                                         1.0f,
                                         0.0f,
                                         1.0f,
                                         1.0f,
                                         0.0f,
                                         0.0f,
                                         1.0f,
                                         1.0f,
                                         1.0f,
                                         1.0f,
                                         0.0f,
                                         1.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f};
        float glide = 0.1f;  // Mods panel (sonic6Configure)
        float volume = 0.5f; // Mods panel (sonic6Configure)
        float velocity = 1.0f;
        float modWheel = 12.0f / 127.0f; // configure mod 0.1
        float dev(int i) const { return d[(size_t) i]; }
    };

    void setSampleRate(double sr);
    void update(const Params& p);
    void resetEnvelopes();
    bool envelopeDone() const;

    // gate/trigger per sample; pitch = target pitch (OscA,
    // normalized 0.5 = A440, incl. gtune/bend), pitchGlide =
    // gliding pitch (OscB). extIn may be nullptr (silence).
    // Mono output duplicated to outL/outR by the caller via
    // render() writing both (reverb stereo in processor).
    void render(const float* gate, const float* trigger, const float* pitch, const float* pitchGlide,
                const float* extIn, int frames, float* outL, float* outR);

private:
    double sampleRate_ = 44100.0;
    Params params_;

    prophetdco::ProphetDco oscA_, oscB_;
    ringmod::RingMod ring_;
    adsr::AdsrEnvelope env_;
    bristolfilter::Filter filt_;
    amplifier::Amplifier amp_;
    noise::Noise noise_;
    lfo::Lfo lfoX_, lfoY_;

    float xtrigState_ = 0.0f, ytrigState_ = 0.0f;

    bristolvoice::Scratch noiseBuf_, lfoxBuf_, lfoyBuf_, lfoxyBuf_;
    bristolvoice::Scratch envBuf_, envGateBuf_, oscABuf_, oscBBuf_;
    bristolvoice::Scratch rmBuf_, mixBuf_, filtBuf_, pitchBuf_;
    bristolvoice::Scratch modBuf_, pwmBuf_, extBuf_, directBuf_;
    bristolvoice::Scratch pitchNormBuf_;
};
