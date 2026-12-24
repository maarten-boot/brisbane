/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// prophet_voice.h — Bristol - Prophet-52 voice core (Prophet voice).
//
// Ports the Bristol Prophet voice (bristol/bristolprophet.c:
// operateProphetPreops + operateOneProphet + prophetController,
// brighton/brightonProphet52.c dispatch) as 5 polyphonic voices plus
// the global preops stage (LFO + noise + wheel-mod bus, run once
// per block exactly as Bristol's preops). Bristol originals are
// ground truth; defaults = factory memory prophet5211.mem
// (memory/prophet52/prophet5211.mem, loaded by
// brightonProphet52.c prophet52Configure at startup,
// initmem = 11), decoded device-by-device. Devices 47..50 are
// the Chorus knobs (dimensionD effect, processor); 51 Release /
// 52 A-440 / 53 Tune are not in ACTIVE_DEVS (51).
//
// Chain (bristolprophet.c order):
//   preops (global): LFO (algo 16) -> osc3buf = 12 * (sum of the
//     selected tri/square/ramp tables, or sine when no LFO wave
//     switch is on); noise (algo 4);
//     wmodbuf = noise * WheelMix * CC1 * 0.2
//             + osc3buf * (1 - WheelMix) * CC1
//     (CC1 = contcontroller[1], Bristol default 0.5)
//   operate (per voice): filter ADSR -> Osc B -> Osc A (sync input
//     = osc B) -> mixer -> filter -> amp ADSR -> amplifier.
//   PolyMod sources: filter env * pm_filtenv (knob * 64) and
//     osc B audio * pm_oscb (knob * 64), gated by the three
//     PolyMod destination switches, with Bristol's exact bufmerge
//     coefficients (freq A: env 0.04*pm_filtenv, oscB 0.002*pm_oscb
//     added to the wavetable step; PW A: env pm_filtenv, oscB
//     pm_oscb into the PWM mod buffer; filter: env
//     f_envlevel*pm_filtenv*0.05, oscB pm_oscb*0.001).
//   WheelMod destinations add wmodbuf * 0.025 to osc freq step,
//     wmodbuf * 16 to PWM mod, wmodbuf * 0.1 * CC1 to filter mod
//     (CC1 applied twice on the filter path, verbatim Bristol).
//   Osc B keyboard switch off: osc B freqbuf is the constant 0.1
//   step (fixed low pitch, transpose/tune still apply in the DCO);
//   Osc B LFO switch on: freqbuf *= 0.25 (both verbatim Bristol).
//   Glide into Osc B only when KBD B and the internal P_UNISON
//   flag are set; bristolProphetInit sets P_UNISON and the panel
//   Unison switch drives BRISTOL_V_UNISON (voice allocation), a
//   different flag, so Osc B always glides with KBD B on
//   (verbatim Bristol quirk, kept).
//
// Bristol init sends (brightonProphet52.c prophet52Init), constants
// here: Osc A tune 8192/16383 ~= 0.5 (0,2), filter env gain max
// (3,4), filter type 4 Huovilainen (4,4,4), postops gain max
// (126,36). Filter key tracking is the panel switch through
// keyTracking(): value/2, i.e. 0.5 when on. Master tuning gtune =
// 1 + (2^(1/12)-1) * (value*2-1) (~+-1 semitone, processor).
// Bend range is Bristol's midi_pitch default 2 semitones.
//
// Deviations (documented):
//   * Levels normalized to port scale (+-1) like the other Bristol
//     voice ports; Bristol's mixer gain (knob * 96) and DCO
//     internal levels are absorbed into the normalization (mix
//     knobs are the osc gains; noise gain derived from Bristol
//     noise reset level, see .cpp). The mono voice sum feeds the
//     stereo dimensionD chorus in the processor (effect[0]).
//   * The global LFO/noise/wheel bus is rendered once per block by
//     ProphetGlobal and shared by all voices (Bristol preops);
//     noise in the mixer is that same global noise buffer, as in
//     Bristol (noisebuf is global there too).

#pragma once

#include "voice_common.h"
#include "../engines/prophet_dco_engine.h"
#include "../engines/lfo_engine.h"
#include "../engines/adsr_envelope_engine.h"
#include "../engines/filter_engine.h"
#include "../engines/amplifier_engine.h"
#include "../engines/noise_engine.h"

class ProphetVoice
{
public:
    struct Params
    {
        // Defaults = prophet5211.mem devices 0..46. Device index
        // in comments (brightonProphet52.c locations table).
        float polyModFilt = 1.0f;        // 0  pm_filtenv = knob * 64
        float polyModOscB = 0.0f;        // 1  pm_oscb = knob * 64
        bool pmFreqA = false;            // 2
        bool pmPwA = true;               // 3
        bool pmFilter = true;            // 4
        float lfoFreq = 0.2204724f;      // 5
        bool lfoRamp = false;            // 6
        bool lfoTri = true;              // 7
        bool lfoSquare = false;          // 8
        float wheelMix = 0.01092792f;    // 9  noise vs LFO in wmodbuf
        bool wmFreqA = false;            // 10
        bool wmFreqB = true;             // 11
        bool wmPwA = false;              // 12
        bool wmPwB = true;               // 13
        bool wmFilter = true;            // 14
        int oscATranspose = 1;           // 15 step (1 = 0.5x)
        bool oscARamp = false;           // 16
        bool oscAPulse = true;           // 17
        float oscAPW = 0.3140621f;       // 18
        bool oscASync = false;           // 19
        int oscBTranspose = 1;           // 20 step (2 = 1x)
        float oscBTune = 0.9930176f;     // 21 +-7 st
        bool oscBRamp = false;           // 22
        bool oscBTri = true;             // 23
        bool oscBPulse = true;           // 24
        float oscBPW = 0.6629847f;       // 25
        bool oscBLfo = false;            // 26 freqbuf *= 0.25
        bool oscBKbd = true;             // 27 keyboard tracking
        float glide = 0.0f;              // 28 value^2 * 5 s (processor)
        bool unison = false;             // 29 allocation (processor)
        float mixA = 1.0f;               // 30
        float mixB = 0.7705916f;         // 31
        float mixNoise = 0.0f;           // 32
        float cutoff = 0.0f;             // 33
        float resonance = 0.9448819f;    // 34
        float vcfEnv = 1.0f;             // 35 f_envlevel
        bool vcfKbd = true;              // 36 key track 0.5 when on
        float vcfAttack = 0.0f;          // 37
        float vcfDecay = 0.8141988f;     // 38
        float vcfSustain = 0.0f;         // 39
        float vcfRelease = 0.1021866f;   // 40
        float vcaAttack = 0.0006103516f; // 41
        float vcaDecay = 1.0f;           // 42
        float vcaSustain = 0.4893128f;   // 43
        float vcaRelease = 0.1073331f;   // 44
        float masterTuning = 0.5f;       // 45 gtune ~+-1 st (processor)
        float masterVolume = 0.9543813f; // 46 amp ADSR gain
        // Runtime (not panel):
        float modWheel = 0.5f; // CC1; Bristol contcontroller[1] = 0.5
        float velocity = 1.0f;
    };

    void setSampleRate(double sr);
    void update(const Params& p);
    // gate/trigger/pitch per sample; pitch normalized (0.5 = A440),
    // already includes gtune, bend and glide (processor). pitchB is
    // the un-glided pitch for Osc B when KBD B is on but glide does
    // not apply to it; pass pitch for both in the normal case (see
    // header: P_UNISON is always set, so Osc B glides too and the
    // processor passes the same buffer). wmod/noise are the global
    // preops buffers (Bristol units / port scale, see ProphetGlobal).
    void render(const float* gate, const float* trigger, const float* pitch, const float* wmod, const float* noise,
                int frames, float* out);
    bool envelopeDone() const;

private:
    double sampleRate_ = 44100.0;
    Params params_;

    adsr::AdsrEnvelope filtEnv_;
    prophetdco::ProphetDco oscA_, oscB_;
    bristolfilter::Filter filter_;
    adsr::AdsrEnvelope ampEnv_;
    amplifier::Amplifier amp_;

    bristolvoice::Scratch fenvBuf_, oscbBuf_, oscaBuf_, filtInBuf_;
    bristolvoice::Scratch filtModBuf_, filtBuf_, aenvBuf_;
    bristolvoice::Scratch pitchModBuf_, pwmModBuf_;
};

// Global preops stage (operateProphetPreops): LFO + noise + wheel
// mod bus, rendered once per block and shared by every voice.
class ProphetGlobal
{
public:
    void setSampleRate(double sr);
    void update(const ProphetVoice::Params& p);
    // Renders wmod (Bristol internal units) and noise (port scale,
    // mixer-ready) for frames samples. Buffers stay valid until the
    // next render call.
    void render(int frames);
    const float* wmod() const { return wmodBuf_.buf.data(); }
    const float* noise() const { return noiseBuf_.buf.data(); }

private:
    double sampleRate_ = 44100.0;
    ProphetVoice::Params params_;
    lfo::Lfo lfo_;
    noise::Noise noise_;
    bristolvoice::Scratch triBuf_, sqrBuf_, sineBuf_, rampBuf_;
    bristolvoice::Scratch osc3Buf_, rawNoiseBuf_, wmodBuf_, noiseBuf_;
};
