/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// proone_voice.h — Bristol - Sequential Pro-One voice core.
//
// Ports the Bristol Pro-One voice (bristol/bristolprophet1.c:
// operatePro1Preops + operateOnePro1 + pro1Controller) as a single
// monophonic voice: LFO + Noise + 2 x Prophet DCO + 2 x ADSR +
// Filter + Amplifier. Bristol originals are ground truth; defaults
// = factory memory pro111.mem (memory/pro1/pro111.mem, loaded by
// brightonProOne.c pro1Configure at startup, initmem = 11), decoded
// device-by-device. Tune (device 52) = 0.5 and Master Volume
// (device 53) = 0.9 are set by pro1Configure, not stored in memory.
//
// Chain (bristolprophet1.c order):
//   preops: LFO (algo 16) -> lfobuf = 12 * (sine, or the sum of the
//           selected tri/square/ramp tables when any LFO wave
//           switch is on)
//   operate: Noise -> filter ADSR -> mod buses -> Osc B -> Osc A
//           (sync input = osc B) -> mixer -> filter -> amp ADSR ->
//           amplifier
//   Mod buses (Bristol internal units; see proone_voice.cpp):
//     sources: filter env (gain = ModFiltEnv knob, ADSR param 4),
//              LFO * ModLfo, osc B * ModOscB; each source goes to
//              the direct bus, or to the wheel bus scaled by CC1
//              when its wheel switch is on (P1_FE_WHEEL etc.)
//     destinations (3-position sliders): 0 = direct bus, 1 = off,
//              2 = wheel bus (P1_*_DM / P1_*_WM flags)
//     osc freq dest adds the bus to the wavetable step; osc PW dest
//     adds bus * 24 wavetable samples; filter dest adds
//     bus * EnvAmt (wheel bus halved: 0.5 * wmod * f_envlevel).
//   Osc B keyboard switch off: osc B freqbuf is the constant 0.1
//   step (fixed low pitch, transpose/tune still apply in the DCO);
//   Osc B LFO switch on: freqbuf *= 0.25 (both verbatim Bristol).
//   Repeat: amp envelope retriggers on LFO falling zero crossing
//   (BRISTOL_KEYREON in operateOnePro1). Drone is handled in the
//   processor (gate forced open, BRISTOL_HOLD).
//
// Bristol quirks kept verbatim:
//   * Metro (multitrig, controller 126 op 27) falls through to
//     op 28 in pro1Controller (no break): Metro on also sets Drone.
//     The processor applies both; see PluginProcessor.
//   * Filter env velocity tracking is off (pro1Init sends 3,5,0);
//     LFO retriggers on keypress (2,1,1); filter type 4
//     Huovilainen (4,4,4).
//   * Amp env gain = Master Volume * velocity (envelope param 4/5
//     defaults; no panel velocity switch on the Pro-One).
//
// Deviations (documented):
//   * Levels normalized to port scale (+-1) like the other Bristol
//     voice ports; Bristol's mixer gain (value * 32) and DCO
//     internal levels are absorbed into the normalization (mix
//     knobs are the osc gains; noise gain derived from Bristol
//     noise reset level, see .cpp).
//   * Osc B mod source uses the previous render block's osc B for
//     osc B's own bus and the fresh osc B for osc A's bus, exactly
//     as Bristol's buffer order does (voicecount == 1 branch).

#pragma once

#include "voice_common.h"
#include "../engines/prophet_dco_engine.h"
#include "../engines/lfo_engine.h"
#include "../engines/adsr_envelope_engine.h"
#include "../engines/filter_engine.h"
#include "../engines/amplifier_engine.h"
#include "../engines/noise_engine.h"

class ProOneVoice
{
public:
    struct Params
    {
        // Defaults = pro111.mem devices 0..51 + pro1Configure
        // tune/volume. Device index in comments.
        float modFiltEnv = 0.8303f; // 0  filter ADSR gain
        bool filtEnvWheel = true;   // 1
        float modOscB = 0.0f;       // 2
        bool oscBWheel = false;     // 3
        float modLfo = 0.9121f;     // 4
        bool lfoWheel = false;      // 5
        int modOscAFreq = 1;        // 6  0 direct 1 off 2 wheel
        int modOscAPW = 0;          // 7
        int modOscBFreq = 1;        // 8
        int modOscBPW = 0;          // 9
        int modFilter = 2;          // 10
        float oscAFine = 0.5f;      // 11 +-7 st
        int oscAOct = 1;            // 12 transpose step (1 = 0.5x)
        bool oscASaw = true;        // 13
        bool oscAPulse = true;      // 14
        float oscAPW = 0.2052f;     // 15
        bool oscASync = false;      // 16
        float oscBFine = 0.5f;      // 17
        int oscBOct = 2;            // 18 (2 = 1x)
        bool oscBSaw = true;        // 19
        bool oscBTri = false;       // 20
        bool oscBPulse = true;      // 21
        float oscBPW = 0.6366f;     // 22
        bool oscBLfo = false;       // 23 freqbuf *= 0.25
        bool oscBKey = true;        // 24 keyboard tracking
        float lfoRate = 0.2728f;    // 25 (also arp/seq rate)
        bool lfoSaw = false;        // 26 ramp table
        bool lfoTri = true;         // 27
        bool lfoPulse = false;      // 28 square table
        // 29 SEQ 1/2, 30 Rec/Play, 31 Up/Down: processor sequencer
        bool metro = false;          // 32 multitrig (+ drone quirk)
        bool repeat = false;         // 33 LFO env retrigger
        bool drone = false;          // 34 gate forced open
        float mixA = 0.7272f;        // 35
        float mixB = 0.9764f;        // 36
        float mixNoise = 0.0f;       // 37
        float glide = 0.0469f;       // 38 value^2 * 5 s (processor)
        bool glideAuto = false;      // 39 no glide on first note
        float cutoff = 0.0269f;      // 40
        float emphasis = 0.6558f;    // 41
        float envAmt = 0.4879f;      // 42 f_envlevel
        float keyAmt = 0.0182f;      // 43 filter key tracking 0..1
        float filtAttack = 0.1349f;  // 44
        float filtDecay = 0.2047f;   // 45
        float filtSustain = 0.1917f; // 46
        float filtRelease = 0.0950f; // 47
        float attack = 0.0178f;      // 48
        float decay = 0.3313f;       // 49
        float sustain = 0.7520f;     // 50
        float release = 0.0896f;     // 51
        float tune = 0.5f;           // 52 gtune +-1 st (processor)
        float masterVolume = 0.9f;   // 53 amp ADSR gain
        // Runtime (not panel):
        float modWheel = 0.2f; // CC1; pro1Configure sets wheel 0.2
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
    float lfoHist_ = 0.0f; // pmods lfohist (Repeat edge detect)

    lfo::Lfo lfo_;
    noise::Noise noise_;
    adsr::AdsrEnvelope filtEnv_;
    prophetdco::ProphetDco oscA_, oscB_;
    bristolfilter::Filter filter_;
    adsr::AdsrEnvelope ampEnv_;
    amplifier::Amplifier amp_;

    bristolvoice::Scratch lfoBuf_, fenvBuf_, noiseBuf_;
    bristolvoice::Scratch oscbBuf_, prevOscbBuf_, oscaBuf_, filtInBuf_;
    bristolvoice::Scratch dmodBuf_, wmodBuf_, filtModBuf_, filtBuf_;
    bristolvoice::Scratch aenvBuf_, pitchModBuf_, pwmModBuf_, gateBuf_;
};
