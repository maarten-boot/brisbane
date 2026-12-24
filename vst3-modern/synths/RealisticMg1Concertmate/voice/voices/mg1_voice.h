/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// mg1_voice.h — Bristol - Realistic MG-1 Concertmate voice core.
//
// Ports the Bristol MG-1 voice (bristol/bristolrealistic.c:
// mg1Preops + operateOneMg1 + mg1Postops + mg1Controller, panel
// dispatch in brighton/brightonRealistic.c) exactly as Bristol
// structures it: a MONOPHONIC synth section (2 DCOs + noise +
// ringmod "bell" + filter + contour envelope, run once per
// block in preops/postops) plus a POLYPHONIC organ section
// (one DCO + grooming ADSR per voice, operateOneMg1; the panel
// app declares 32 voices). Both sections are mixed into the
// same scratch buffer before the filter, as in Bristol.
// Defaults = factory memory realistic0.mem (slot 0, loaded by
// realisticConfigure with BRISTOL_FORCE; see BrightonShim.c).
//
// Operators (bristolMg1Init sound[] order): 0/1 Prophet DCO
// (algo 8), 2 LFO (16), 3 filter (3), 4 ADSR (1), 5 amplifier
// (2), 6 noise (4), 7 poly DCO (8), 8 poly grooming ADSR (1),
// 9 ringmod (20). No effects.
//
// Chain (verbatim order):
//   preops: ringmod(prev-block osc1, prev-block osc2) -> scratch
//           (the "bell"; Bristol operates it before the oscs are
//           re-rendered, so it hears the previous block), noise,
//           LFO tri/square/S&H (S&H samples noise), lfoselect
//           0=S&H 1=square 2=tri (Mod-Shape)
//   poly per voice: grooming ADSR -> DCO (no glide) -> amp ->
//           scratch (accumulates over voices)
//   postops: mono freq (glide) + tone mod (modbuf*tonemod^2,
//           step units) -> osc1, osc2 (sync flag on osc2, sync
//           source osc1) -> mono ADSR (LFO-square env trigger)
//           -> mix osc1/osc2/noise into scratch -> filter
//           (mod = monoEnv*filterenv + modbuf*filtermod^2)
//           -> amplifier (mono ADSR) or gate bypass (filter
//           straight through) -> master volume.
//
// Panel dispatch (brightonRealistic.c, verbatim):
//   d0 SynthTuning -> DCO param 10 (fine, +-1 st) on osc1+osc2
//   d1 PolyTuning  -> DCO param 10 on poly osc
//   d2 Mod-Tone    -> 126/4 tonemod = value^2
//   d3 Mod-Filter  -> 126/5 filtermod = value^2
//   d4 Mod-Glide   -> 126/0 glide = value^2 * glidemax (5 s)
//   d5 Mod-LFO-Rate-> LFO param 0; LFO sync on (init 2,1,1)
//   d6 Mod-Shape   -> 126/6 lfoselect (0 S&H, 1 square, 2 tri)
//   d7 Mod-EnvTrig -> 126/9 M_TRIG set when value == 0
//   d8 Osc1-Sync   -> (1,7) sync flag on OSC2 (source osc1)
//   d9 Osc1-Transpose 0/1/2 -> transpose steps 2/1/0 (x1/x.5/x.25)
//   d10 Osc1-Waveform 0 = PWM square, 1 = triangle (ramp/sine
//       never enabled: DCO reset leaves them off)
//   d11 Osc2-Detune -> DCO param 2 tune (+-7 st)
//   d12 Osc2-Transpose 0/1/2 -> steps 3/2/1 (x2/x1/x.5)
//   d13 Osc2-Waveform as d10
//   d14 Env-AR/ASR + d17 Env-Release (realisticDecay): decay =
//       release = d17; sustain = full only when d14 == 0
//   d15 Env-Trigger (realisticGate) -> 126/10 gated:
//       0 = continuous (key-off ignored by mono section),
//       1 = gate (amp bypassed, sound while held),
//       2 = envelope (normal contour amp)
//   d16 Env-Attack -> ADSR param 0
//   d18 VCF-KeyTrack 0/1/2 -> key track 1.0 / 0.25 / 0
//   d19 VCF-Cutoff, d20 VCF-Emphasis -> filter params 0/1
//       (type 4 Huovilainen init 3,4,4; mod amount 1.0 reset)
//   d21 VCF-Env    -> 126/11 filterenv = value
//   d22/d23 Mix-Osc1/Osc2 -> 126/2,3 gain = value*64
//   d24 Mix-Noise  -> 126/7 gain = value*32
//   d25 Mix-Bell   -> ringmod param 2 gain (init gains 9,0/9,1
//       full)
//   d26 Mix-Poly   -> poly DCO param 3 gain (init PW full,
//       PWM square on)
//   d27 MasterVolume -> 126/8 master = value
// Init constants (realisticInit): poly grooming ADSR
// attack/decay/release 10/16383, sustain 8192/16383, gain full;
// poly DCO gain full then d26, PWM on, PW full; gtune centre
// (126,1,8192, unused by panel); osc1 PW full, osc2 PW half,
// osc gains full, osc1 sync off; ringmod gains full; noise
// gain full; mono ADSR sustain/gain full (sustain then set by
// realisticDecay on memory load); LFO sync on; filter type 4.
//
// Deviations (documented, same class as the other Bristol
// ports): levels normalized to port scale (+-1 audio,
// envelope /12, DCO /24); Bristol internal gains (mix x64/x32,
// poly x12, gate bypass x12, master) are absorbed into that
// normalization keeping panel gain laws and relative balance.
// Mono note allocation is last-note priority over the held
// stack (Bristol's 32 voices each run the poly section; the
// mono postops use the current voice — last-note is the
// playable reading). LFO env-trigger gate follows the square
// sign per sample (Bristol checks the first sample of each
// segment). Idle voice is not rendered, so LFO/noise phase
// freezes while idle. Pitch bend +-2 st (host convention; the
// panel has no bend wheel) applies to mono + poly.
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

class Mg1Voice
{
public:
    static constexpr int kDevices = 28;    // ACTIVE_DEVS
    static constexpr int kPolyVoices = 32; // realisticApp voices

    struct Params
    {
        // Panel devices 0..27 in locations-table order.
        // Defaults = realistic0.mem verbatim.
        std::array<float, kDevices> d = {0.5f,
                                         0.4510815739631653f,
                                         0.06060606241226196f,
                                         0.06060606241226196f,
                                         0.0f,
                                         0.7575757503509521f,
                                         2.0f,
                                         1.0f,
                                         0.0f,
                                         2.0f,
                                         0.0f,
                                         0.596969723701477f,
                                         2.0f,
                                         0.0f,
                                         2.0f,
                                         0.0f,
                                         0.030303001403808594f,
                                         0.15151512622833252f,
                                         1.0f,
                                         0.0f,
                                         0.939393937587738f,
                                         0.42424243688583374f,
                                         0.42424243688583374f,
                                         1.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.7978224754333496f};
        float velocity = 1.0f;  // mono contour gain (Bristol env
                                // velocity tracking, param 5 = 1)
        float bendSemis = 0.0f; // host pitch wheel, +-2 st
        float dev(int i) const { return d[(size_t) i]; }
    };

    void setSampleRate(double sr);
    void update(const Params& p);
    // Mono + poly note handling. The processor owns the held
    // stack / pedal and calls these; monoNoteOn also starts a
    // poly voice for the same note.
    void noteOn(int note, float velocity, bool monoRetrigger);
    void noteOff(int note);                      // poly gate off only
    void monoGateOff();                          // mono contour release
    void monoFallback(int note, float velocity); // legato return
    void allNotesOff(bool soundOff);             // CC123 / CC120+panic
    bool isActive() const;
    bool monoGateHeld() const { return monoGate_; }

    // Render one segment (events already split by processor).
    // Mono output duplicated to outL/outR.
    void render(int frames, float* outL, float* outR);

private:
    struct PolyVoice
    {
        prophetdco::ProphetDco osc;
        adsr::AdsrEnvelope env;
        int note = -1;
        bool gate = false;
        bool triggerPending = false;
        float velocity = 1.0f;
        unsigned long age = 0;
    };

    double sampleRate_ = 44100.0;
    Params params_;
    bool paramsValid_ = false;

    prophetdco::ProphetDco osc1_, osc2_;
    ringmod::RingMod ring_;
    lfo::Lfo lfo_;
    adsr::AdsrEnvelope env_;
    bristolfilter::Filter filt_;
    amplifier::Amplifier amp_;
    noise::Noise noise_;
    std::array<PolyVoice, kPolyVoices> poly_;
    unsigned long ageCounter_ = 0;

    int monoNote_ = -1;
    bool monoGate_ = false;
    bool monoTriggerPending_ = false;
    float monoVelocity_ = 1.0f;
    float currentPitch_ = 0.5f; // normalized, gliding
    float glideTarget_ = 0.5f;
    float glideStep_ = 0.0f;
    bool havePitch_ = false;
    float prevSquare_ = 0.0f; // arAutoTransit

    bristolvoice::Scratch noiseBuf_, triBuf_, squareBuf_, shBuf_;
    bristolvoice::Scratch modBuf_, scratchBuf_, osc1Buf_, osc2Buf_;
    bristolvoice::Scratch prevOsc1Buf_, prevOsc2Buf_, envBuf_;
    bristolvoice::Scratch gateBuf_, trigBuf_, pitchBuf_, filtBuf_;
    bristolvoice::Scratch polyOscBuf_, polyEnvBuf_, zeroBuf_;
    int prevFrames_ = 0;
};
