/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// ms20_voice.h — Bristol - Korg MS-20 voice core.
//
// Bristol 0.60.11 ships the MS-20 as a PANEL ONLY: brighton/
// brightonMS20.c (865x440, 98 devices, ACTIVE_DEVS 79) with no
// engine at all (no bristolms20.c, palette entry empty, knob
// dispatch controller/operator never assigned, no memory/ms20/
// factory files). What Bristol DOES define, and what this port
// keeps verbatim, is:
//   * the panel + device order (36 knobs 0..35, 4 withdrawn
//     dummies 36..39, 16 patch outputs 40..55, 4 dummy outputs
//     56..59, dummy input 60, 17 patch inputs 61..77, 2 dummy
//     inputs 78..79 -- 79 is MEM_START, so ACTIVE is 0..78);
//   * the patching model of ms20IOSelect: click an output jack,
//     then an input jack; the engine seam messages are
//     controller 100 (link: operator = output 0..15,
//     value = input operator 1..17) and 101 (unlink). The
//     stored memory value of an output device is the input
//     operator it is linked to, 0 = unpatched. One link per
//     output and per input (the panel clears a previous link
//     to the same input);
//   * the memory model (1000 slots x 79 floats, FRE/PRG,
//     load/save/up/down) and the keyboard/mods panels.
//
// The ENGINE is finished here, in the style of the finished
// Bristol synths, from Bristol's own operators/specs:
//   * VCO1/VCO2: Bristol DCO waveforms (dco.c BLO saw/square/
//     pulse/triangle family) as polyBLEP oscillators. VCO1
//     waveform 0..3 = triangle/saw/pulse/PWM (PW knob, PWM
//     modulated by the MG), VCO2 0..3 = ring/saw/square/pulse
//     (ring = VCO1 x VCO2, the MS-20 ring modulator). Scale
//     0..3 = 32'/16'/8'/4' (8' = concert pitch). VCO2 Pitch
//     knob = +/-12 semitones, Master Tune = +/-1 semitone
//     (Bristol gtune law), Portamento knob in the processor.
//   * VC HPF -> VC LPF: Bristol filter.c SVF (stable TPT form)
//     state-variable operator (type 0) for both, resonance
//     from the Peak knobs, tanh drive between stages (the
//     Korg-35 scream), exponential FC law 30 Hz x 2^(9*knob).
//   * EG1 (delay/attack/decay-release) and EG2 (hold/attack/
//     decay/sustain/release): Bristol envelope.c exponential
//     time laws (attack ~10*a^2 s, decay/release ~10*d^3 s).
//   * MG (modulation generator): Bristol lfo.c rate law
//     (0.1 + rate^3*20 Hz); waveform knob morphs the shaped
//     output triangle->pulse, pulse output always available.
//   * Noise: Bristol noise.c xor generator, white + pink
//     (one-pole) outputs. S&H samples its input (normalled
//     to white noise) on the MG pulse / patched clock edge.
//   * External Signal Processor: host audio input (normalled
//     to SIG IN) -> signal level -> bandpass (low/high cut)
//     -> F-V converter (zero-crossing pitch CV), envelope
//     follower and threshold trigger, as labelled on the
//     blueprint. Bristol follower.c never adds the signal
//     (output stuck at 0); here it is finished working.
//   * Normalled path: VCO mixer + EXT IN -> HPF -> LPF ->
//     VCA (EG2) -> Volume. Patching breaks/adds exactly as
//     documented in README.txt. CV scale: 1.0 = 1 octave at
//     pitch inputs, KBD CV OUT = (note-69)/12, envelope/MG
//     outputs are 0..1 / -1..1.
//   * The blueprint's two extra unlabelled input jacks under
//     KBD TRIG IN/OUT (devices 75/76, switch symbols) are
//     finished as AUX TRIG IN (ORs into the EG gate) and
//     AUX CV IN (summed into VCO pitch). Documented, not
//     hidden.
//   * No Bristol factory memories exist, so slots 0..4 are
//     seeded with finished presets (slot 0 = startup default,
//     sounding); every other slot is FRE like Bristol.

#pragma once

#include <array>
#include <cstdint>
#include "voice_common.h"

class Ms20Voice
{
public:
    static constexpr int kDevices = 79; // ACTIVE_DEVS
    static constexpr int kOutputs = 16; // devices 40..55
    static constexpr int kInputs = 17;  // devices 61..77 (op 1..17)

    struct Params
    {
        // Panel devices 0..78 in locations-table order.
        // Defaults = finished preset slot 0 (see header).
        std::array<float, kDevices> d = {
            1.0f,  0.5f,  2.0f, 0.0f,                         // VCO1 wave/PW/scale, port
            1.0f,  0.5f,  2.0f, 0.5f,                         // VCO2 wave/pitch/scale, tune
            0.8f,  0.5f,  0.0f, 0.0f,                         // mix1, mix2, FM MG, FM EG1
            0.0f,  0.0f,  0.0f, 0.0f,                         // HPF FC/peak/FcM MG/FcM EG2
            0.75f, 0.3f,  0.0f, 0.0f,                         // LPF FC/peak/FcM MG/FcM EG2
            0.0f,  0.35f,                                     // MG waveform/freq
            0.0f,  0.0f,  0.4f,                               // EG1 delay/attack/decay
            0.0f,  0.0f,  0.4f, 0.7f, 0.3f,                   // EG2 H/A/D/S/R
            0.5f,  0.0f,  1.0f, 0.5f, 0.5f,                   // ESP level/low/high/CV/thr
            0.8f,                                             // volume (device 35)
            0.0f,  0.0f,  0.0f, 0.0f,                         // dummies 36..39
            0.0f,  0.0f,  0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, // out 40..47
            0.0f,  0.0f,  0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, // out 48..55
            0.0f,  0.0f,  0.0f, 0.0f,                         // dummy out 56..59
            0.0f,                                             // dummy in 60
            0.0f,  0.0f,  0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, // in 61..68
            0.0f,  0.0f,  0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, // in 69..76
            0.0f,  0.0f                                       // in 77, dummy 78
        };
        float velocity = 1.0f;
        float modWheel = 0.0f;
        float dev(int i) const { return d[(size_t) i]; }
    };

    void setSampleRate(double sr);
    void update(const Params& p);
    void resetEnvelopes();
    bool envelopeDone() const;

    // gate/trigger/pitch per sample; pitch normalized
    // (0.5 = A440, bend+glide already applied). extIn: host
    // audio input mono (may be nullptr = silence), normalled
    // to ESP SIG IN. out: mono audio.
    void render(const float* gate, const float* trigger, const float* pitch, const float* extIn, int frames,
                float* out);

    // Audit access: last value of each patch output / the
    // input each output is linked to (0 = unpatched).
    float outputValue(int output) const
    {
        return (output >= 0 && output < kOutputs) ? lastOut_[(size_t) output] : 0.0f;
    }
    int linkOf(int output) const { return (output >= 0 && output < kOutputs) ? link_[(size_t) output] : 0; }

private:
    struct Env
    {
        int stage = 0; // 0 idle,1 delay/hold,2 attack,3 hold2,4 decay,5 sustain,6 release
        float level = 0.0f;
        double timer = 0.0;
        bool gate = false;
    };
    struct Svf
    {
        float low = 0.0f, band = 0.0f;
    };

    double sampleRate_ = 44100.0;
    Params params_;
    std::array<int, kInputs + 1> inSource_; // input op -> output or -1
    std::array<int, kOutputs> link_{};
    std::array<float, kOutputs> lastOut_{};
    std::array<float, kOutputs> prevOut_{};

    double phase1_ = 0.0, phase2_ = 0.0, mgPhase_ = 0.0;
    Env eg1_, eg2_;
    Svf hpf_, lpf_;
    float shValue_ = 0.0f, shClockPrev_ = 0.0f;
    uint32_t noiseX1_ = 0x67452301u, noiseX2_ = 0xefcdab89u;
    float pinkState_ = 0.0f;
    // ESP state
    float espLp_ = 0.0f, espHp_ = 0.0f, espEnv_ = 0.0f;
    float espPrev_ = 0.0f, espCv_ = 0.0f;
    double espSinceCross_ = 0.0;
};
