/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// juno_voice.h — Juno voice core (one-module-per-engine, Option B).
//
// Ports the Bristol Juno voice (bristoljuno.c, operateOneJuno +
// junoPreops) as a single voice: LFO DCO + delay ADSR + main ADSR +
// Juno DCO + Noise + HPF + Filter + Amplifier + Chorus, wired
// internally in the guide's chain order. No SynthEdit dependency.
//
// Chain (synths/Juno/Juno-WIRING.txt):
//   preops:  DCO(LFO, sine) -> Amplifier(mod = ADSR7 delay env)
//   operate: ADSR4 -> Juno DCO (PWM mod = LFO and/or ADSR4) -> Noise
//            -> HPF -> Filter (mod = ADSR4 + LFO) -> Amplifier
//            (mod = ADSR4 + LFO) -> Chorus (effect[0], algo 12)
//
// Deliberate deviations (also in the module README):
//   * The LFO is a plain DCO run at low frequency (Bristol has no LFO
//     operator in the Juno voice; sound[0] IS a DCO). Rate pin maps
//     0..1 -> 0..20 Hz (rate^3 * 20, lfo.c shape, min 0); rate 0 =
//     0 Hz, frozen phase, silent LFO — matching Bristol with the mod
//     wheel at 0 (the LFO frequency table is filled from CC1/2 there).
//   * PWM Source pin (0 MAN / 1 LFO / 2 ENV) replaces the panel
//     routing choice of what feeds the Juno DCO PWM Mod pin.
//   * Chorus is one int pin (0 off, 1/2/3 on) with the Juno preset
//     values (Depth 0.2, Scan 0.2, Gain 0.5); the three panel buttons
//     all drive the same effect in Bristol (junoChorus, mode 0-7).
//   * Filter mod / PWM mod / amp mod buffers are scaled x12 to Bristol
//     internal (VPO) levels before the Filter / Juno DCO inputs, as in
//     Bristol; the Amplifier mod stays in port scale (see
//     voice_common.h).
//   * Arpeggiator, memory buttons, MIDI channel, Hold/Transpose flags:
//     host/panel-side, no pins (per the wiring guide's "Skipped" list).
//   * Noise Level defaults to 0 (field fix: the granular Noise module
//     defaulted Gain to 0.5 and leaked noise through the chain).
//   * HPF defaults to 0 (fully open, as on the Juno panel); 0.5 would
//     nearly silence the fundamental (one-pole LP subtraction).

#pragma once

#include "voice_common.h"
#include "../engines/juno_dco_engine.h"
#include "../engines/dco_engine.h"
#include "../engines/adsr_envelope_engine.h"
#include "../engines/amplifier_engine.h"
#include "../engines/noise_engine.h"
#include "../engines/hpf_engine.h"
#include "../engines/filter_engine.h"

class JunoVoice
{
public:
    struct Params
    {
        // Defaults = Bristol factory memory juno0.mem (memory/juno/
        // juno0.mem, loaded by brightonJuno.c junoConfigure at
        // startup), decoded device-by-device. Fix round 3 aligned
        // these to the Bristol files; earlier defaults were invented.
        // Juno DCO (sound[1]).
        int saw = 0;             // Ramp button
        int pulse = 1;           // Pulse button (PWM square on/off)
        float subLevel = 1.0f;   // SubOsc slider (Square button on)
        float pwmAmount = 1.0f;  // PWM slider (pwmodval)
        float pulseWidth = 1.0f; // DCO width (panel has no knob; default 1.0)
        int pwmSource = 2;       // 0 MAN, 1 LFO, 2 ENV (panel PWM Source)
        int transpose = 2;       // DCO transpose steps 0..5 (default 2 = 1x)
        float tune = 0.5f;       // panel Tuning = Bristol gtune, +-1 st
        float dcoGain = 0.5f;    // DCO gain (Bristol param3=1.0, gain*2;
                                 // halved here for output normalization)
        // LFO (sound[0] DCO + sound[7] ADSR + sound[8] Amplifier).
        // Bristol: panel LFO Rate slider dispatches to sound[0]
        // param 2 (DCO tune factor); the actual rate comes from the
        // mod wheel (contcontroller[1], default 0.5):
        //   step = 0.0025 + modWheel/2, Hz = step*sr/1024*tuneFactor.
        float lfoRate = 0.615f; // panel slider (tune factor input)
        float modWheel = 0.5f;  // CC1 / panel mod wheel (rate)
        float lfoDelay = 0.0f;  // ADSR7 Attack (LFO Delay)
        // Noise (sound[6]).
        float noiseLevel = 0.0f; // default 0: silent unless turned up
        // HPF (sound[2]) + Filter (sound[3]).
        float hpf = 0.0f; // default 0 = fully open
        float cutoff = 0.0f;
        float resonance = 0.962f; // clamped to 0.95 in the engine
        float envAmt = 0.5f;      // FilterEnvMod
        float lfoAmt = 0.327f;    // FilterLFOMod
        float keyTrack = 0.25f;   // Filter KBD
        // Main ADSR (sound[4]).
        float attack = 0.192f, decay = 0.519f, sustain = 0.038f, release = 0.077f;
        // Chorus is global/stereo in the processor (Bristol effect[0]);
        // kept here only for source compatibility, ignored by the voice.
        int chorus = 5;        // I+III bits, as in juno0.mem
        float level = 1.0f;    // Amp Level (Bristol: out *= level * 2)
        float velocity = 1.0f; // scales the main ADSR gain (Bristol: gain*vel)
        // Fix round 2 panel wiring (bristoljuno.c):
        float dcoLfoMod = 0.115f; // DCO-LFO Mod slider (lfo_fgain)
        bool lfoManual = false;   // LFO Manual button (J_LFO_MAN)
        bool lfoAuto = true;      // Man/Auto button (J_LFO_AUTO)
        bool envPolarity = false; // Env +/- button (negenv)
        bool ampGate = true;      // Amp Env/Gate button (envtype)
        float wheelVcfMod = 0.0f; // pitch wheel * VCF Mod amount
    };

    void setSampleRate(double sr);
    void update(const Params& p);
    // gate/trigger/pitch: per-sample buffers (nullptr gate = held low,
    // nullptr trigger = no phase reset). out: mono, frames samples.
    void render(const float* gate, const float* trigger, const float* pitch, int frames, float* out);
    bool envelopeDone() const;

private:
    double sampleRate_ = 44100.0;
    Params params_;

    dco::Dco lfoDco_;
    adsr::AdsrEnvelope lfoDelayEnv_;
    adsr::AdsrEnvelope env_;
    junodco::JunoDco junoDco_;
    noise::Noise noise_;
    bristolhpf::HighPassFilter hpf_;
    bristolfilter::Filter filter_;
    amplifier::Amplifier amp_;

    bristolvoice::Scratch lfoBuf_, lfoPitchBuf_, delayEnvBuf_, envBuf_;
    bristolvoice::Scratch oscBuf_, noiseBuf_, mixBuf_, hpfBuf_, modBuf_;
    bristolvoice::Scratch filtBuf_, ampModBuf_, ampBuf_, pitchModBuf_;
    float ampGateLevel_ = 0.0f;
};
