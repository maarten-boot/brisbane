/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// memorymoog_voice.h — Bristol - Moog Memorymoog voice core.
//
// Ports the Bristol MemoryMoog engine (bristol/bristolmemorymoog.c:
// memorymoogController + memorymoogPreops + operateOneMemoryMoog +
// memorymoogPostops, brighton/brightonMemoryMoog.c dispatch) as
// 6 polyphonic voices (memMoogInit: synth->voices = 6) plus one
// global preops section, exactly as Bristol splits it: noise and
// (unless G-Multi) the LFO run once in memorymoogPreops; each voice
// runs Osc3 -> filter ADSR -> PolyMod scratch -> Osc1 -> Osc2
// (hard-sync from Osc1) -> mixer -> filter -> amp ADSR/amplifier.
// The vibrachorus (effect[0], algo 12 dimensionD) is global/stereo
// in the processor (Source/BristolChorus.h). Bristol originals are
// ground truth; defaults = factory memory memoryMoog0.mem
// (memory/memoryMoog/, algo "memoryMoog", loaded by
// memMoogConfigure at startup) with memMoogConfigure's forced
// values (pedal amounts 74/78 = 1, master 92 = 1, autotune 93
// resetting Osc2/Osc3/Fine tune 13/22/94 = 0.5). ACTIVE_DEVS = 91
// (devices 0..90 in memory); devices 91/92/94 are panel-only
// params (chorus gain / master volume / fine tune), 93 is the
// momentary autotune button (multiTune).
//
// Operators (bristolMemoryMoogInit soundCount = 9):
//   sound[0..2] Prophet DCO (algo 8) = Osc1/Osc2/Osc3
//   sound[3] filter (algo 3, type 4 from memMoogInit (3,4,4),
//            mod amount 1 from (3,2,16383))
//   sound[4] filter ADSR (gain max (4,4,16383), velocity off (4,5,0))
//   sound[5] amplifier, sound[6] amp ADSR (gain = ProgVolume (6,4),
//            velocity tracking default on, ReZero (6,6),
//            Conditional (6,7), Env-KBD velocity-ADR (6,8))
//   sound[7] noise (gain max (7,0,16383)), sound[8] LFO (algo 16)
// Init constants: Osc1 tune 8192 (0,2). No Osc1 tune knob exists.
//
// Panel wiring (brightonMemoryMoog.c dispatch table):
//   Osc transpose radios send DCO transpose steps 0..3
//   (16'/8'/4'/2' = 0.25/0.5/1/2). Osc3-LFO (27) sends transpose
//   10 (factor 0.015, prophetdco.c) and blocks Osc3 transpose
//   changes while on. Osc3-KBD (28) is inverted in Bristol as
//   written: flag SET -> Osc3 freq fixed at 0.1 step, flag clear
//   -> Osc3 tracks the keyboard. Ported verbatim.
//   Wave buttons (Square/Ramp/Tri per osc) are independent.
//   Osc1-Sync (4) dispatches (1,7): Osc2 hard-syncs to Osc1.
//   VCF KBD 1/3+2/3 buttons: keytrack (b40 + 2*b41)/3 (filterTrack).
//   Env-Release (49, jointRelease): on -> amp release 10/16383,
//   off -> VCA-Release knob value; the knob only sends while
//   Env-Release is off. Effective release computed in update().
//   Chorus-Depth (51) is (100,0), Chorus-Gain (91) is (100,1);
//   memorymoogController operator 100 scaling in BristolChorus.
//   LFO waveform radios (53..57) send (126,4) 0..4 =
//   Tri/Saw/Ramp/Square/S&H (preops io[1]/io[5]/io[6]/io[2]/io[3]).
//   Mod routing (58..64) = LFO FM/PWM per osc + filter.
//   PolyMod (65..73): scratch = Osc3*pmOsc3 + filtEnv*pmEnv
//   (x modmode, -1 when Invert), or contour Amp(Osc3, filtEnv)
//   * pmOsc3*pmEnv*modmode; destinations FM (scratch*0.5 step),
//   PWM (scratch*25 samples), Filter (adsrbuf += scratch).
//   Pedals: PEDAL1 = CC7, PEDAL2 = CC11 (bristolmemorymoog.c
//   defines). Pedal1 pitch/filt/vol, Pedal2 mod/osc2, amounts
//   74/78. G-Mono (81) = BRISTOL_V_UNISON, G-Hold (82) =
//   BRISTOL_HOLD key-hold, G-Multi (83) = per-voice LFO.
//   Glide knob (84) only sends while Glide-On (85) is on
//   (memoryGlide); glide = value^2 * glidemax (5 s).
//   Transpose radios (86..88) set the panel keyboard transpose
//   24/36/48 only (memMoogTranspose), not host MIDI.
//   Tuning (89) = (126,47) midi_pitch = value*12 (bend range);
//   the panel pitch wheel is additionally scaled by it in
//   memMoogModCallback, verbatim. ModDepth (90) = lfogain;
//   modval = lfogain * CC1 (default 0.5) + pedal2 term.
//   Fine tune (94) = (126,1) gtune = 1 + (2^(1/12)-1)*(v*2-1),
//   +-1 semitone, applied in the processor pitch.
//   Master (92) = (126,16) postops gain (+ pedal vol term).
//
// Deviations (documented): levels normalized to port scale like
// the other Bristol voice ports; mod buses rebuilt in Bristol
// internal units (env *12, osc audio *24) before Bristol
// bufmerge coefficients. Contour scratch normalized by /12
// (Bristol multiplies internal osc*env raw). S&H output scaled
// 0.1 of unit noise (Bristol samples the internal noise buffer).
// G-Multi gives each voice its own LFO phase; Bristol reuses the
// shared lfolocals per voice (phase advances per voice). Noise
// at 0.2 relative level (Prophet port convention).
#pragma once

#include "voice_common.h"
#include "../engines/prophet_dco_engine.h"
#include "../engines/lfo_engine.h"
#include "../engines/adsr_envelope_engine.h"
#include "../engines/filter_engine.h"
#include "../engines/amplifier_engine.h"
#include "../engines/noise_engine.h"
#include <array>
#include <memory>

class MemorymoogVoice
{
public:
    struct Params
    {
        // Panel devices 0..94 (93 autotune unused), defaults =
        // memoryMoog0.mem + memMoogConfigure forcing (see header).
        std::array<float, 95> d = {
            0.0f,         1.0f,         0.0f,         0.0f,         0.0f, 0.973130941f, 1.0f, 0.0f, 0.0f, // 0-8 Osc1
            1.0f,         0.0f,         0.0f,         0.0f,         0.5f, 0.588122368f, 0.0f, 0.0f, 1.0f, // 9-17 Osc2
            1.0f,         0.0f,         0.0f,         0.0f,         0.5f, 0.844237924f, 0.0f, 0.0f, 1.0f, // 18-26 Osc3
            0.0f,         0.0f,                                                 // 27-28 Osc3 LFO/KBD
            0.817485631f, 0.252027482f, 0.990285814f, 0.0f,                     // 29-32 mixer
            0.0f,         0.838727772f, 1.0f,                                   // 33-35 VCF
            0.000610352f, 0.687416673f, 0.122048877f, 0.32123831f,              // 36-39 VCF env
            1.0f,         0.0f,                                                 // 40-41 VCF KBD
            0.0f,         0.973130941f, 0.03017582f,  0.229408384f,             // 42-45 VCA env
            0.0f,         0.0f,         0.0f,         0.0f,                     // 46-49 env options
            0.887318671f, 0.474897891f,                                         // 50-51 prog vol, chorus depth
            0.078700349f, 1.0f,         0.0f,         0.0f,         0.0f, 0.0f, // 52-57 LFO
            0.0f,         1.0f,         0.0f,         1.0f,         0.0f, 1.0f,         0.0f, // 58-64 mod routing
            0.5f,         0.20032157f,  1.0f,         0.0f,                                   // 65-68 polymod
            0.0f,         0.0f,         1.0f,         0.0f,         1.0f,                     // 69-73 polymod routing
            1.0f,         1.0f,         0.0f,         1.0f, // 74-77 pedal1 (amt forced 1)
            1.0f,         0.0f,         1.0f,               // 78-80 pedal2 (amt forced 1)
            0.0f,         0.0f,         0.002624512f,       // 81-83 mono/hold/multi
            1.0f,         0.0f,                             // 84-85 glide
            0.0f,         0.0f,         1.0f,               // 86-88 transpose
            0.228249863f, 0.337015271f,                     // 89-90 tuning/mod depth
            0.0f,         1.0f,         0.5f,         0.5f, // 91-94 chorus gain/master/autotune/fine
        };
        // Runtime (not panel):
        float velocity = 1.0f;
        float modWheel = 0.5f; // contcontroller[1] default
        float pedal1 = 0.0f;   // CC7
        float pedal2 = 0.0f;   // CC11
        bool on(int i) const { return d[(size_t) i] > 0.0001f; }
    };

    void setSampleRate(double sr);
    void update(const Params& p);
    // gate/trigger/pitch per-sample; lfo/noise from
    // MemorymoogGlobal preops (lfo ignored when G-Multi, the
    // voice runs its own). out overwritten, mono.
    void render(const float* gate, const float* trigger, const float* pitch, const float* lfo, const float* noise,
                int frames, float* out);
    bool envelopeDone() const;
    void resetEnvelopes()
    {
        filtEnv_.reset();
        ampEnv_.reset();
    }

private:
    double sampleRate_ = 44100.0;
    Params params_;
    prophetdco::ProphetDco osc1_, osc2_, osc3_;
    adsr::AdsrEnvelope filtEnv_, ampEnv_;
    bristolfilter::Filter filter_;
    amplifier::Amplifier amp_, ampPoly_;
    // G-Multi per-voice LFO, heap-allocated: lfo::Lfo carries
    // 5x16384-float tables, 6 voices would overflow the stack.
    std::unique_ptr<lfo::Lfo> lfo_ = std::make_unique<lfo::Lfo>();
    bristolvoice::Scratch lfoBuf_, pitchMod_, stepMod_, pwmMod_, shBuf_;
    bristolvoice::Scratch osc1Buf_, osc2Buf_, osc3Buf_, scratch_;
    bristolvoice::Scratch fenvBuf_, mixBuf_, filtModBuf_, filtBuf_;
    bristolvoice::Scratch aenvBuf_;
};

// Global preops (memorymoogPreops): noise + LFO (unless G-Multi).
// Runs every block (LFO free-runs, as in Bristol).
class MemorymoogGlobal
{
public:
    void setSampleRate(double sr);
    void update(const MemorymoogVoice::Params& p);
    void render(int frames);
    const float* lfo() const { return lfoBuf_.buf.data(); }
    const float* noise() const { return noiseBuf_.buf.data(); }

private:
    double sampleRate_ = 44100.0;
    MemorymoogVoice::Params params_;
    lfo::Lfo lfo_;
    noise::Noise noise_;
    bristolvoice::Scratch lfoBuf_, noiseBuf_, rawNoiseBuf_, shBuf_;
};
