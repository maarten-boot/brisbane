// obx_voice.h — Bristol - Oberheim OB-X voice core.
//
// Ports the Bristol OB-X voice (bristol/bristolobx.c:
// operateOBXPreops + operateOneOBX + obxController,
// brighton/brightonOBX.c dispatch) as 5 polyphonic voices
// (obxApp emulate.voices = 5) plus the global preops stage
// (noise + LFO, run once per block exactly as Bristol's preops).
// Bristol originals are ground truth; defaults = factory memory
// obx11.mem (memory/obx/obx11.mem, loaded by brightonOBX.c
// obxConfigure at startup: bank 1, location 1), decoded
// device-by-device. ACTIVE_DEVS = 43 (devices 0..42); device 43
// Hold and 44 Master Tune are not stored in memory. Device 42 is
// the Auto button in the locations table, but obxWaveform also
// stores Osc2 pulse width there (mem.param[ACTIVE_DEVS-1]), so
// factory files carry raw PW2 (0..16383) in slot 42 and raw PW1
// in slot 15; obxLoadMemory sends both raw to the DCOs.
//
// Chain (bristolobx.c order):
//   preops (global): noise (algo 4); LFO (algo 16) sine/square/
//     S&H outputs merged into lfo only when at least one wave
//     switch is on (sine*1 + square*1 + sh*0.1); with all three
//     off the lfo buffer keeps its previous contents (verbatim
//     Bristol: the merge block is skipped). S&H samples the noise
//     buffer. The second mod LFO (sound[8]) and its routings
//     (O_MOD1/2_ENABLE, O_MOD_PWM, O_TREM, O_ENV_MOD,
//     O_MULTI_LFO) are never enabled by the OB-X panel (those
//     126,25..29 sends are OB-Xa only), so they are dead here too.
//   operate (per voice): filter ADSR -> Osc1 (freqbuf = note
//     step + LFO FM * d_mod1 * 0.4; PWM scratch = LFO *
//     d_mod2 * 128) -> Osc2 (same freqbuf base; crossmod adds
//     osc1 audio * 0.4 to the step; sync input = osc1) -> mixer
//     switches -> filter2 (B_FILTER2 type 4, pole remix 0.25
//     from obxInit (4,7,4096)) -> amp ADSR -> amplifier.
//   Filter mod scratch = filter env * 1.5 + (FM-Filt ? LFO *
//     d_mod1 * 1.5 : 0); the filter's own Mod amount is the
//     ModLevel knob (filter2 Mod = knob^2 * 0.02, in the engine
//     copy). VCF KBD switch sends (4,3,1): filter2 getcoff(c,1)
//     = 4*cfreq/sr, i.e. cutoff knob drops out of coff when KBD
//     is on (verbatim Bristol); the voice maps that onto the
//     ported filter as keyTrack 1 + cutoff 1.
//   Mixer: Osc1 on/off (x1); Osc2 half/full/both = x0.25/x0.5/
//     x1.0 (both on = full, verbatim bufmerge gains); noise
//     half/full/both = x0.2/x0.4/x0.8 of the Bristol noise
//     buffer (unit noise * 0.21 internal, /24 to port scale).
//   Osc1 transpose knob 0..5 (octaves, DCO param 1); Osc2 tune
//     knob 0..47 semitones up (DCO param 9) plus Osc2 detune
//     knob (DCO param 10, +-1 semitone scaled). Wave buttons:
//     saw (param 4) / pulse (param 6); both off enables triangle
//     (param 5) via obxWaveform. Sync switch is DCO param 7 on
//     Osc2, sync source Osc1. Glide value^2 * 5 s (processor,
//     glidemax default; obxController case 0). Master tune gtune
//     = 1 + (2^(1/12)-1) * (value*2-1) (~+-1 semitone,
//     processor). Bend slider = DCO param 11 (+-12 st factor)
//     per oscillator (processor params bendOsc1/bendOsc2).
//   Bristol init sends (brightonOBX.c obxInit), constants here:
//     Osc1/Osc2 tune (0,2,8192)/(1,2,8192) ~= 0.5, DCO gains max
//     (0,3)/(1,3), filter env gain max (3,4), filter type 4
//     (4,4,4), pole remix 0.25 (4,7,4096).
//
// Deviations (documented):
//   * Levels normalized to port scale (+-1) like the other
//     Bristol voice ports; Bristol's mixer gain (x64 into the
//     filter) and DCO internal levels (/24) are absorbed into
//     the normalization. Relative mixer/noise ratios are kept.
//   * The global LFO/noise is rendered once per block by
//     ObxGlobal and shared by all voices (Bristol preops);
//     noise in the mixer is that same global noise buffer, as
//     in Bristol (noisebuf is global there too).
//   * Postops pan is fixed 0.5 in Bristol OB-X (mono synth), so
//     the processor duplicates mono to stereo.

#pragma once

#include "voice_common.h"
#include "../engines/prophet_dco_engine.h"
#include "../engines/lfo_engine.h"
#include "../engines/adsr_envelope_engine.h"
#include "../engines/filter_engine.h"
#include "../engines/amplifier_engine.h"
#include "../engines/noise_engine.h"

class ObxVoice {
public:
    struct Params {
        // Defaults = obx11.mem devices 0..42 (+ 44 master tune
        // 0.5 from multiTune at configure). Device index in
        // comments (brightonOBX.c locations table).
        float glide = 0.0f;           // 0  value^2 * 5 s (processor)
        bool unison = false;          // 1  allocation (processor)
        float osc2Detune = 0.5488f;   // 2  DCO param 10
        float lfoFreq = 0.0129f;      // 3
        bool lfoSine = true;          // 4
        bool lfoSquare = false;       // 5
        bool lfoSH = false;           // 6
        float fmDepth = 0.9458f;      // 7  d_mod1
        bool fmOsc1 = false;          // 8
        bool fmOsc2 = false;          // 9
        bool fmFilt = true;           // 10
        float pwmDepth = 0.8442f;     // 11 d_mod2
        bool pwmOsc1 = true;          // 12
        bool pwmOsc2 = true;          // 13
        int osc1Transpose = 1;        // 14 step (1 = 0.5x)
        float osc1PW = 0.7514f;       // 15 raw 12311/16383
        float osc2PW = 0.6934f;       // 42 raw 11361/16383
        float oscPWPanel = 0.7514f;   // 15 knob position
        int osc2Tune = 24;            // 16 semitones 0..47
        bool osc1Saw = true;          // 17
        bool osc1Pulse = true;        // 18
        bool osc1Tri = false;         // obxWaveform tri fallback
        bool crossMod = false;        // 19
        bool sync = false;            // 20 Osc2 sync to Osc1
        bool osc2Saw = false;         // 21
        bool osc2Pulse = true;        // 22
        bool osc2Tri = false;         // obxWaveform tri fallback
        float cutoff = 0.1481f;       // 23
        float resonance = 0.7736f;    // 24
        float modLevel = 0.1902f;     // 25 filter Mod amount
        bool mixOsc1 = true;          // 26
        bool vcfKbd = true;           // 27 key track (4,3,1)
        bool mixOsc2Half = false;     // 28
        bool mixOsc2Full = true;      // 29
        bool mixNoiseHalf = false;    // 30
        bool mixNoiseFull = false;    // 31
        float vcfAttack = 0.0916f;    // 32
        float vcfDecay = 0.2143f;     // 33
        float vcfSustain = 0.0787f;   // 34
        float vcfRelease = 0.1730f;   // 35
        float vcaAttack = 0.0f;       // 36
        float vcaDecay = 0.2022f;     // 37
        float vcaSustain = 0.2461f;   // 38
        float vcaRelease = 0.2143f;   // 39
        float masterVolume = 1.0f;    // 40 amp ADSR gain
        bool reset = false;           // 41 release override
        bool hold = false;            // 43 (processor)
        float masterTuning = 0.5f;    // 44 gtune ~+-1 st (processor)
        float bendOsc1 = 0.5f;        // Mods slider -> (0,11)
        float bendOsc2 = 0.5f;        // Mods slider -> (1,11)
        // Runtime (not panel):
        float velocity = 1.0f;
    };

    void setSampleRate(double sr);
    void update(const Params& p);
    // gate/trigger/pitch per sample; pitch normalized (0.5 = A440),
    // already includes gtune, host bend and glide (processor).
    // lfo/noise are the global preops buffers (LFO unit scale,
    // noise unit white; Bristol internal scalings applied here).
    void render(const float* gate, const float* trigger,
                const float* pitch, const float* lfo,
                const float* noise, int frames, float* out);
    bool envelopeDone() const;

private:
    double sampleRate_ = 44100.0;
    Params params_;

    adsr::AdsrEnvelope filtEnv_;
    prophetdco::ProphetDco osc1_, osc2_;
    bristolfilter::Filter filter_;
    adsr::AdsrEnvelope ampEnv_;
    amplifier::Amplifier amp_;

    bristolvoice::Scratch fenvBuf_, osc1Buf_, osc2Buf_, filtInBuf_;
    bristolvoice::Scratch filtModBuf_, filtBuf_, aenvBuf_;
    bristolvoice::Scratch pitchModBuf_, pwmModBuf_, stepModBuf_;
};

// Global preops stage (operateOBXPreops): noise + LFO merge,
// rendered once per block and shared by every voice.
class ObxGlobal {
public:
    void setSampleRate(double sr);
    void update(const ObxVoice::Params& p);
    // Renders lfo (unit scale merge) and noise (unit white) for
    // frames samples. Buffers stay valid until the next render.
    void render(int frames);
    const float* lfo() const { return lfoBuf_.buf.data(); }
    const float* noise() const { return noiseBuf_.buf.data(); }

private:
    double sampleRate_ = 44100.0;
    ObxVoice::Params params_;
    lfo::Lfo lfo_;
    noise::Noise noise_;
    bristolvoice::Scratch sineBuf_, sqrBuf_, shBuf_;
    bristolvoice::Scratch lfoBuf_, noiseBuf_, shInBuf_;
};
