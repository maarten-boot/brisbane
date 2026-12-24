/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// arp2600_voice.h — Bristol - ARP 2600 voice core.
//
// Ports the Bristol ARP 2600 voice (bristol/bristolarp2600.c:
// arp2600Preops + operateOneArp2600 + operateArp2600Postops +
// arp2600Controller, panel dispatch in brighton/brightonArp2600.c)
// as a single monophonic voice (arp2600App emulate.voices = 1).
// Bristol originals are ground truth; defaults = factory memory
// arp26000.mem (memory/arp2600/, loaded by arp2600Configure at
// startup, location 0), 122 device floats in locations-table
// order (ACTIVE_DEVS = 82 + 40 patch outputs).
//
// Semi-modular patching, exactly as Bristol implements it:
//   * 35 engine outputs (bristolarp2600.h ARP_O_*) and 55 engine
//     inputs (ARP_I_*), each input normalled to a default output
//     (abufs.defaults table in bristolArp2600Init).
//   * Panel patch jacks: output devices 82..121 select engine
//     output (device-82); input devices 122..181 select engine
//     input (device-123, the panel's +1 offset). Clicking an
//     output then an input (arp2600IOSelect) sends engine
//     controller 100 (add patch: from=output, to=input);
//     re-clicking a connected output sends 101 (clear to
//     normalled default); memory load sends 102 (clear all) then
//     re-adds the stored links. One link per output and per
//     input (the GUI clears any previous link to that input).
//   * Stored memory value for output device 82+o is the input
//     device operator (engine input + 1), 0 = unpatched.
//   * Input gains are controller 103 with operator = engine
//     input index (abufs.gains[]), linear (no squaring).
//
// Operators (bristolArp2600Init sound[] order):
//   0/1/2 ARP DCO (algo 19) x3, 3 filter2 (14, type 4),
//   4 ADSR (1), 5 amplifier (2), 6 noise (4), 7 AR envelope (1),
//   8 ringmod (20), 9 LFO/S&H (16), 10 electroswitch (21),
//   11 envelope follower (23), 12 lag filter (3, type 3),
//   13 dimension chorus (12, postops, in the processor),
//   effect[0] reverb (22, in the processor).
//
// Bristol quirks kept verbatim:
//   * VCO1 FM Mod3 reads the VCO2 sine OUTPUT buffer directly,
//     not its patch input (operateOneArp2600 bug); patching
//     input 6 therefore does not change VCO1 FM3.
//   * Envelope follower (follower.c) multiplies its state by
//     attack/decay rates and never adds the signal; starting
//     from the zeroed local state its output stays 0 forever.
//   * Inputs 25 (ADSR gate), 27/28 (VCA gate/trig) and 41
//     (clock in) are never read by operateOneArp2600; patching
//     them has no audible effect, as in Bristol.
//   * AR envelope: decay = 1 and sustain = 1 (arp2600Init
//     7,1/7,2 = 16383), attack/release are the panel sliders.
//     AR Gate switch (device 45): value 1 = keyboard gate,
//     value 0 = A_AR_MULTI, retriggering from the AR-gate
//     input buffer (default clock).
//   * Oscillator tracking switches (4/12/21, three-way):
//     0 = keyboard tracking, 1 = fixed ~220 Hz (step 5.25),
//     2 = LFO-rate fixed (step ~0.105); the fixed step is
//     scaled by mod wheel (contcontroller[1]) only while the
//     KBD input is still normalled to KBD CV.
//   * VCO1 pulse width has no panel device; arp2600LoadMemory
//     forces it to 1.0 (0,0,16383) after every memory load.
//   * Filter init constants: mod amount 1 (3,2), key track 0
//     (3,3, emulated via the KBD mod input), type 4 (3,4),
//     pole remix 0.25 (3,7,4096), denormal 100/16384 (3,8).
//   * Clock output is the LFO triangle (lfo.c io[1]) scaled
//     by 4 * LFO Level (device 65); S&H samples its input
//     (default noise) at the LFO wrap.
//   * Noise: pink always on (6,1,1), White/Pink slider is the
//     pink lowpass amount (6,2), Level is gain (6,0).
//   * Ringmod DC mode: RM in2 level = 0 gates input 1 by the
//     sign of input 2 (ringmod.c), instead of multiplying.
//
// Deviations (documented, same class as the other Bristol
// ports): levels normalized to port scale (+-1 audio, envelope
// /12); Bristol's internal gains (filter mix x96/x48, filter
// out x0.016, VCA out x0.07, volume x256, L/R in x128, preamp
// x16) are absorbed into that normalization, keeping every
// panel gain law linear as Bristol has it. No audio input bus
// in the VST3 (synth-only, like the other Bristol plugins), so
// the preamp / envelope-follower input is silent in the host;
// the voice core still takes an external input buffer and the
// audit drives it directly. Jack CV/audio IO (IN_1..4 outputs,
// OUT_1..4 inputs) is absent, as in Bristol without -multi.
// Negative oscillator steps (patched CV below zero) clamp to
// a near-zero frequency instead of running backwards.

#pragma once

#include <array>
#include "voice_common.h"
#include "../engines/arp_dco_engine.h"
#include "../engines/lfo_engine.h"
#include "../engines/adsr_envelope_engine.h"
#include "../engines/filter_engine.h"
#include "../engines/amplifier_engine.h"
#include "../engines/noise_engine.h"

class Arp2600Voice
{
public:
    static constexpr int kDevices = 122; // ACTIVE_DEVS
    static constexpr int kOutputs = 35;  // ARP_OUTCNT
    static constexpr int kInputs = 55;   // ARP_INCOUNT

    struct Params
    {
        // Panel devices 0..121 in locations-table order.
        // Defaults = arp26000.mem (see header). Devices 82..121
        // are patch outputs: value = engine input + 1, 0 = none.
        std::array<float, kDevices> d = {0.0f,
                                         1.0f,
                                         0.3500000238418579f,
                                         1.0f,
                                         0.0f,
                                         0.0f,
                                         0.0023193359375f,
                                         0.0f,
                                         0.0f,
                                         0.5f,
                                         0.47681158781051636f,
                                         2.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.5f,
                                         0.7405796647071838f,
                                         0.7681159377098083f,
                                         3.0f,
                                         0.0f,
                                         1.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.5f,
                                         0.7840579748153687f,
                                         0.47826087474823f,
                                         0.7833333015441895f,
                                         0.4833333492279053f,
                                         0.0f,
                                         0.0f,
                                         0.25f,
                                         0.3999999761581421f,
                                         1.0f,
                                         0.0f,
                                         0.028985507786273956f,
                                         0.8840579986572266f,
                                         0.07818603515625f,
                                         0.9333333373069763f,
                                         0.0f,
                                         0.550000011920929f,
                                         0.00030517578125f,
                                         0.18333333730697632f,
                                         1.0f,
                                         1.0f,
                                         0.0f,
                                         1.0f,
                                         0.0f,
                                         0.0f,
                                         1.0f,
                                         0.8166666626930237f,
                                         0.8666666746139526f,
                                         0.25f,
                                         0.18333333730697632f,
                                         0.3500000238418579f,
                                         0.8166666626930237f,
                                         0.23333334922790527f,
                                         1.0f,
                                         0.7166666984558105f,
                                         0.7666666507720947f,
                                         0.0f,
                                         0.8166666626930237f,
                                         0.6333333253860474f,
                                         0.625f,
                                         0.0625f,
                                         1.0f,
                                         0.4637681245803833f,
                                         0.5f,
                                         0.0f,
                                         0.03125f,
                                         0.15942029654979706f,
                                         1.0f,
                                         1.0f,
                                         0.03125f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         14.0f,
                                         0.0f,
                                         0.0f,
                                         19.0f,
                                         0.0f,
                                         0.0f,
                                         2.0f,
                                         0.0f,
                                         0.0f,
                                         18.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         46.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         0.0f,
                                         47.0f,
                                         3.0f,
                                         24.0f,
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
        float globalVolume = 0.8f; // device 198 (arp2600Configure)
        float velocity = 1.0f;
        float modWheel = 0.5f; // contcontroller[1] default
        float dev(int i) const { return d[(size_t) i]; }
    };

    void setSampleRate(double sr);
    void update(const Params& p);
    void resetEnvelopes();
    bool envelopeDone() const;

    // gate/trigger/pitch per sample; pitch normalized
    // (0.5 = A440), already includes bend and glide
    // (processor). extIn: preamp input (may be nullptr =
    // silence). Outputs (each frames long, may be nullptr):
    // fxIn = MIX_FX input buffer (chorus feed), pan = PAN
    // input buffer, leftIn/rightIn = LEFT_IN/RIGHT_IN buffers.
    void render(const float* gate, const float* trigger, const float* pitch, const float* extIn, int frames,
                float* fxIn, float* pan, float* leftIn, float* rightIn);

    // Test/audit access to the last rendered patch buffers.
    const float* outputBuffer(int output) const
    {
        return (output >= 0 && output < kOutputs) ? outBuf_[(size_t) output].buf.data() : nullptr;
    }
    int inputSource(int input) const { return (input >= 0 && input < kInputs) ? inSource_[(size_t) input] : -1; }

private:
    double sampleRate_ = 44100.0;
    Params params_;
    float followerEnv_ = 0.0f; // follower.c local envelope
    std::array<int, kInputs> inSource_ = {};

    arpdco::ArpDco vco_[3];
    bristolfilter::Filter filter_, lag_;
    adsr::AdsrEnvelope adsrEnv_, arEnv_;
    noise::Noise noise_;
    lfo::Lfo lfo_;
    amplifier::Amplifier amp_;

    std::array<bristolvoice::Scratch, kOutputs> outBuf_;
    bristolvoice::Scratch pitchModBuf_, pwmBuf_, mixBuf_, modBuf_;
    bristolvoice::Scratch gateArBuf_, zeroBuf_;
};
