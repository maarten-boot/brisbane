/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// aks_voice.h — Bristol EMS Synthi AKS voice core.
//
// Port of the Bristol 0.60.11 AKS engine, which is PARTIAL in
// Bristol itself (bristol/bristolaks.c header: "Revermix to reverb
// (Needs another reverb). Need another filter. Ramp signal is
// noisy. Input streams broken. VU Meter does not operate...
// Frequency range too small..."). What exists is ported verbatim
// in structure and scalings; what was missing is finished with
// existing Bristol operators / the panel's own dispatch, in the
// style of the finished Bristol synths. See README.txt
// "Original vs finished" for the exact split.
//
// Original Bristol code followed:
//   bristol/bristolaks.c  operateOneAks() chain order, aksController()
//                         scalings, 16x16 pin matrix (matrix[in][out],
//                         fillmodbuf), output stage (chan gains x8,
//                         tof() output filters, pan x16, monitor
//                         switch routing), joystick H/V outputs.
//   bristol/aksdco.c      algo 24 x3: coarse (80-semitone span) /
//                         fine tuning, sine/pulse/tri wavetables
//                         (1024, fillSineWave/fillPulseWave/
//                         fillTriWave), osc type from sAksInit
//                         (osc1 type 0 sine+tri, osc2/3 pulse+tri;
//                         osc1/2 outputs folded, osc3 separate).
//   bristol/aksfilter.c   algo 27: gainTable cutoff + fine/512,
//                         one-pole + roc/Eout emphasis network.
//   bristol/aksenv.c      algo 25: trapezoid attack/on/decay/off,
//                         decay input buffer, trigger input buffer,
//                         auto-retrigger unless off == 1.0.
//   bristol/aksreverb.c   algo 26: two delay lines (HISTSIZE 2048,
//                         delay2 = delay1*25/28), feedback/crossover
//                         scaled by the revermix mod buffer.
//   bristol/dca.c         algo 2 amplifier: out = in * mod.
//   bristol/noise.c       algo 4: x1/x2 generator, pink one-pole.
//   bristol/ringmod.c     algo 20: in1*in2*gain, gain from param 2
//                         (panel device 3, value*4) with the
//                         0.0833*2*2 factor of param().
//   brighton/brightonSAks.c dispatch table (device -> controller/
//                         operator), sAksPatchPanel pin values
//                         0..4 -> matrix gains {0, -1, ~0.931, 0.25,
//                         ~0.9}, sAksReverb compound knob.
//
// Finished here (documented in README): host audio input into the
// INPUT_1/2 matrix outputs through the existing input gains
// (Bristol never wrote those buffers); sample-accurate trigger
// feed (Bristol read only buf[0] per block); deterministic pin
// gains (Bristol added rand() jitter per click); output
// normalization 1/128 (Bristol internal pan stage is x16 into a
// master mix this plugin does not have).
//
// Matrix indices are Bristol's (bristol/bristolaks.h):
//   outputs (columns, pin device = 59 + out*16 + in):
//     0 CH1 1 CH2 2 OSC1 3 OSC2 4 OSC3_SQR 5 OSC3_TRI 6 NOISE
//     7 INPUT_1 8 INPUT_2 9 VCF 10 ADSR(trapezoid) 11 VCA 12 RM
//     13 REVERB 14 H(joystick) 15 V(joystick)
//   inputs (rows):
//     0 CH1 1 METER 2 CH2 3 ENVELOPE(VCA in) 4 RM1 5 RM2 6 REVERB
//     7 FILTER 8 OSC1 9 OSC2 10 OSC3 11 DECAY 12 REVERBMIX
//     13 VCF(cutoff mod) 14 CH1_LVL 15 CH2_LVL
#pragma once

#include <array>
#include <cstddef>

class AksVoice
{
public:
    static constexpr int kDevices = 319; // d0..d318 panel devices
    static constexpr int kPins = 256;    // devices 59..314
    static constexpr int kOuts = 16;
    static constexpr int kIns = 16;

    struct Params
    {
        // Panel device values in brightonSAks.c locations order:
        // 0..39 knobs, 40..58 withdrawn dummies, 59..314 pins
        // (0..4), 315/316 joystick, 317/318 monitor switches.
        // Defaults = aks1.mem (see PluginProcessor: aks0.mem has
        // no pin to either output channel and is silent, so the
        // startup defaults are the first sounding factory memory;
        // slot 0 still loads from the panel exactly as Bristol).
        std::array<float, kDevices> d = {{
#include "aks_defaults.inc"
            0.5f, 0.5f, 0.0f, 0.0f}};
    };

    AksVoice();
    void setSampleRate(double sr);
    void update(const Params& p);
    // KEYON: Bristol aksenv operate() BRISTOL_KEYON branch
    // (cgain = 0, state = ATTACK). Manual Start / MIDI note on.
    void triggerEnvelope();
    // Panic / CC120: envelope to OFF (auto-retrigger resumes as
    // Bristol's trapezoid does), filter/reverb state cleared.
    void resetEnvelopes();
    // Render num samples. pitchHz = keyboard base frequency
    // (freqbuf step = 1024*freq/sr, Bristol initFrequencyTable).
    // inL/inR may be nullptr (no host input connected).
    void render(float pitchHz, const float* inL, const float* inR, float* outL, float* outR, int num);

    // For audit: current matrix gain for pin (out,in).
    float pinGain(int out, int in) const { return matrix_[in][out]; }
    float envelopeValue() const { return envGain_; }

private:
    struct Osc
    {
        float wtp = 0.0f;
        float coarse = 1.0f; // aksdco param[0] factor
        float fine = 1.0f;   // aksdco param[1] factor
        float waveform = -1.0f, gain1 = -1.0f, gain2 = -1.0f;
        std::array<float, 1024> wave1{};
        std::array<float, 1024> wave2{};
        int type = 0;
    };
    void rebuildOsc(Osc& o, float waveform, float gain1, float gain2);
    float fillInput(int input, const std::array<float, 20>& outs) const;

    double sampleRate_ = 44100.0;
    Params p_{};
    float matrix_[kIns][kOuts] = {};

    Osc osc_[3];
    // aksfilter locals
    float filtBout_ = 0.0f, filtEout_ = 0.0f, filtRoc_ = 0.0f;
    float filtCutoff_ = 0.5f, filtEmphasis_ = 0.0f, filtGain_ = 1.0f;
    // aksenv locals
    enum EnvState
    {
        kAttack,
        kOn,
        kDecay,
        kOff
    };
    EnvState envState_ = kAttack; // startup: trapezoid running
    float envGain_ = 0.0f;
    float envOnCount_ = 0.0f;
    int envEstate_ = 0;
    float triggerPrev_ = 0.0f;
    // noise locals (noise.c x1/x2, coff)
    unsigned int noiseX1_ = 0x67452301u, noiseX2_ = 0xefcdab89u;
    float noiseLp_ = 0.0f;
    // aksreverb history (param[0].mem / param[1].mem, HISTSIZE)
    std::array<float, 2048> revHistL_{}, revHistR_{};
    int revIn1_ = 0, revIn2_ = 0;
    // aksmods output filter state (fs1/fs2)
    float fs1_ = 0.0f, fs2_ = 0.0f;
    // Previous-sample matrix outputs (20 Bristol output buffers;
    // 16..19 = METER/LEFT/RIGHT/TRIGGER internal).
    std::array<float, 20> outs_{};
};
