/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// monopoly_voice.h — Bristol - Korg Mono/Poly voice core.
//
// Ports the Bristol Mono/Poly engine (bristol/bristolpoly.c:
// polyController + polyNoteOn/polyNoteOff + operatePolyPreops +
// operateOnePoly + operatePolyPostops, brighton/brightonPoly.c
// dispatch) as ONE Bristol voice (polyInit: synth->voices = 1)
// whose four oscillators are assigned by the Mono/Poly key
// assigner, through a single filter + two envelopes. Bristol
// originals are ground truth; defaults = factory memory
// monopoly11.mem (memory/monopoly/monopoly11.mem, algo "mono",
// loaded by polyConfigure at startup), decoded device-by-device.
// ACTIVE_DEVS = 56 (devices 0..55). The memory/poly/poly*.mem
// files (algo "poly") are rejected by Bristol's algo check
// (brightonPoly.c asks loadMemory for "mono") and are not seeded.
//
// Operators (bristolPolyInit soundCount = 11):
//   sound[0,1,2,8] Prophet DCO (algo 8) = Osc1..Osc4
//   sound[3] filter ADSR, sound[4] filter (type 4, polyInit
//   (4,4,4)), sound[5] amp ADSR (gain = Volume knob, param 4),
//   sound[6] amplifier, sound[7] noise (gain = Noise knob),
//   sound[9] MG1 LFO, sound[10] MG2 LFO (both algo 16).
// Init constants (polyInit): DCO sync on (osc,7,8192), DCO gain
// max (osc,3,16383), filter env gain max (3,4,16383), MG2 LFO
// param 2 = 8192 (velocity sensitivity; dropped by the ported
// LFO engine, documented deviation).
//
// Key assigner (polyNoteOn/polyNoteOff, verbatim logic):
//   Mono (P_UNISON): all 4 osc to the note, detune spread
//     +d,-d,+2d,-2d step units (d = detune knob / 4).
//   Poly: first free osc, else round-robin steal (nextosc).
//     Note-off frees the osc (unless Damp on: osc key kept,
//     P_DAMP) and only the last note releases the envelopes.
//   Share: 1 note = unison, 2 notes = osc pairs, 3-4 = one osc
//     each, with Bristol's redistribution on note-off.
//   Hold (P_CHORD, device 52 -> 126,27): chord memory. First 4
//     notes load the oscillators; further notes transpose the
//     chord (Mono/Share) or rotate one osc (Poly), and the
//     oscillator arpeggiator steps through the 4 osc buffers
//     (Arpeg Mode down/up-down/up; rate from the MG2 knob via
//     polyMG2 -> 126,26: arpegtotal = 10 + (1-value)*300 blocks;
//     Bristol block = segment, here counted in 512-sample
//     segments). In Mono+Hold all 4 osc sound (no arp mix).
//     Multi-trigger (Trigger switch) retriggers the envelopes
//     on each arp step / new note; single-trigger does not.
//   Effects (FX on/off) forces Mono mode from the panel
//     (polyEffect paramChanges device 53) and enables the mod
//     routings: X-Mod (osc audio into freq step), Sync (osc
//     sync source), Mod-Freq env->freq (Mod-Source switch:
//     0 = env, 1 = MG1 wheel path), Single (Osc1 mods 2/3/4)
//     vs Double (Osc1->2, Osc3->4).
//   PWM: PW knob sets all osc pulse widths (polyWaveform c=34);
//     waveform knob 2 = pulse+PWM applied, 3 = pulse without
//     PWM (126,22..25 flags); PWM source MG2/MG1/filter env,
//     depth knob, scratch = source * depth * 128 wavetable
//     samples (env source is adsrbuf scale, x12, verbatim).
//   Wheels: bend/mod destinations Filter/Pitch/VCO (0/1/2);
//     depth knobs; mod wheel amount is host CC1 / panel wheel
//     (contcontroller[1]), bend is pitch wheel (contcontroller
//     [2], 0.5 centre). Bristol's bend-to-VCO double-mode
//     condition (o_act==1 && o_act==3) can never fire; kept
//     verbatim (bend VCO in Double+FX does nothing).
//   Glide value^2 * 5 s (glidemax), per oscillator pitch.
//   Master tuning gtune = 1 + (2^(1/12)-1) * (value*2-1).
//   Transpose switch sets the panel keyboard octave only
//     (36/48/60), as in Bristol; host MIDI is unaffected.
//
// Deviations (documented):
//   * Levels normalized to port scale (+-1) like the other
//     Bristol voice ports; Bristol's x192 filter drive and DCO
//     internal levels (/24) are absorbed into the normalization
//     (osc gains kept relative, noise 0.2 * knob like the
//     Prophet/Pro-One ports). Mod-bus coefficients keep Bristol
//     bufmerge values with internal-scale conversions (osc
//     audio x24, env x12) where Bristol adds them to freqbuf /
//     adsrbuf.
//   * Arpeggiator rate counts 512-sample segments (Bristol
//     segment size is driver-dependent; 512 is the Bristol
//     default segment).
//   * MG2 velocity sensitivity (10,2,8192) not ported (ported
//     LFO has no velocity input).
//   * Postops pan is fixed in Bristol (mono synth), so the
//     processor duplicates mono to stereo.

#pragma once

#include "voice_common.h"
#include "../engines/prophet_dco_engine.h"
#include "../engines/lfo_engine.h"
#include "../engines/adsr_envelope_engine.h"
#include "../engines/filter_engine.h"
#include "../engines/amplifier_engine.h"
#include "../engines/noise_engine.h"
#include <array>

class MonoPolyVoice
{
public:
    struct Params
    {
        // Defaults = monopoly11.mem devices 0..55.
        int oscWave[4] = {2, 2, 2, 2};                           // 0,4,8,12 0 tri 1 ramp 2/3 pulse
        int oscTranspose[4] = {1, 1, 3, 2};                      // 1,5,9,13 DCO transpose 0..3
        float oscGain[4] = {0.4587f, 0.5530f, 0.6366f, 0.5425f}; // 2,6,10,14
        float oscTune[4] = {0.5f, 0.5207f, 0.5040f, 0.5098f};    // -,3,7,11 fine
        float cutoff = 0.1490f;                                  // 15
        float resonance = 0.8363f;                               // 16
        float vcfEnv = 0.5f;                                     // 17 filter Mod amount
        float vcfKbd = 0.2225f;                                  // 18 key track amount
        float vcfAttack = 0.0f;                                  // 19
        float vcfDecay = 0.07915f;                               // 20
        float vcfSustain = 0.1508f;                              // 21
        float vcfRelease = 0.0f;                                 // 22
        float vcaAttack = 0.0f;                                  // 23
        float vcaDecay = 0.2532f;                                // 24
        float vcaSustain = 0.4554f;                              // 25
        float vcaRelease = 0.0f;                                 // 26
        float volume = 0.8247f;                                  // 27 amp env gain
        int arpegMode = 1;                                       // 28 0 down 1 up-down 2 up
        float mg1Rate = 0.1718f;                                 // 29 MG1 LFO rate
        int mg1Wave = 0;                                         // 30 0 tri 1 sqr 2 ramp 3 dramp*
        float mg2Rate = 0.09084f;                                // 31 MG2 rate + arp rate
        int pwSource = 0;                                        // 32 0 MG2 1 MG1 2 env
        float pwmDepth = 0.1508f;                                // 33
        float pw = 0.7412f;                                      // 34 all osc pulse width
        float xmod = 0.7165f;                                    // 35
        float modFreq = 0.8888f;                                 // 36
        int modSource = 1;                                       // 37 0 env 1 MG1 (P_MOD_ENV inv)
        int modMode = 0;                                         // 38 0 XMod 1 XMod+Sync 2 Sync
        int modSingle = 1;                                       // 39 0 single 1 double (inv)
        float glide = 0.1650f;                                   // 40
        float detune = 0.01857f;                                 // 41
        int transpose = 1;                                       // 42 panel kbd octave
        float noise = 0.0f;                                      // 43
        bool multiTrigger = true;                                // 44 Trigger switch
        bool damp = false;                                       // 45 Damp switch (inv in Bristol)
        bool fx = true;                                          // 46 Effects on/off
        float masterTuning = 0.5091f;                            // 47
        float bendDepth = 0.2143f;                               // 48
        int bendDest = 1;                                        // 49 0 Flt 1 Pitch 2 VCO
        float modDepth = 0.07143f;                               // 50
        int modDest = 2;                                         // 51 0 Flt 1 Pitch 2 VCO
        bool hold = false;                                       // 52 chord/hold
        bool modeMono = true;                                    // 53
        bool modePoly = false;                                   // 54
        bool modeShare = false;                                  // 55
        // Runtime (not panel):
        float velocity = 1.0f;
        float pitchWheel = 0.0f; // -1..1
        float modWheel = 0.0f;   // 0..1 (CC1)
    };
    // * MG1 wave dispatch (126,3) sets mixflags bits 0..1; preops
    //   selects LFO io: 0 tri, 1 ramp, 2 dramp, 3 square.

    void setSampleRate(double sr);
    void update(const Params& p);
    // Key assigner (polyNoteOn/polyNoteOff). Returns nothing;
    // gate/trigger state is internal. Note numbers are MIDI.
    void noteOn(int note, float velocity);
    void noteOff(int note);
    void allNotesOff(bool soundOff);
    void render(int frames, float* out);
    bool envelopeDone() const;
    bool gateOn() const { return gate_; }
    int oscKey(int i) const { return keydata_[i].key; }

private:
    struct KeyData
    {
        int key = -1;
        float curNote = 69.0f; // gliding pitch (semitones)
        bool hasCur = false;
        float detuneStep = 0.0f; // step-unit detune offset
        float glideStep = 0.0f;  // semitones/sample (cFreqmult)
    };
    void assignOsc(int osc, int note, float detuneStep);
    void retrigger();
    int keysOn() const;

    double sampleRate_ = 44100.0;
    Params params_;

    std::array<prophetdco::ProphetDco, 4> osc_;
    adsr::AdsrEnvelope filtEnv_, ampEnv_;
    bristolfilter::Filter filter_;
    amplifier::Amplifier amp_;
    noise::Noise noise_;
    lfo::Lfo mg1_, mg2_;

    std::array<KeyData, 4> keydata_;
    int nextosc_ = 0;
    bool gate_ = false;
    bool triggerPending_ = false; // env (re)trigger at next render
    bool oscTriggerPending_ = false;
    float velocity_ = 1.0f;
    int firstchord_ = -1;
    int lastchord_ = -1;
    bool reon_ = false; // P_REON
    int arpegcount_ = 0;
    int arpegstep_ = 0;
    int arpegdir_ = 1;   // P_ARPEG_* (mutated by up-down)
    int segmentPos_ = 0; // 512-sample segment counter

    bristolvoice::Scratch gateBuf_, trigBuf_, fenvBuf_, mg1Buf_, mg2Buf_;
    bristolvoice::Scratch oscBuf_[4];
    bristolvoice::Scratch pitchBuf_, pwmBuf_, mixBuf_, filtModBuf_;
    bristolvoice::Scratch filtBuf_, aenvBuf_, noiseBuf_;
};
