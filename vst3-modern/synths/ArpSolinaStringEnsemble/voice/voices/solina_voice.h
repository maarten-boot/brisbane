/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <array>
#include <cstdint>
#include <vector>

// Bristol - ARP Solina String Ensemble voice core.
// Port of Bristol 0.60.11 bristol/bristolsolina.c operateOneSolinaVoice:
//   sound[0..2] algo 19 ARP DCO (arpdco.c: PD-sine "ramp" table,
//     square = ramp(phase) - ramp(phase+width), width+PWM clamp 50..975)
//   sound[3] algo 1 ADSR (envelope.c), sound[4] algo 2 DCA (dca.c),
//   sound[5] algo 16 LFO triangle (lfo.c, rate 0.1 + v^3*20 Hz)
//   effect[0] algo 22 reverb (reverb.c), effect[1] algo 12 Dimension
//     chorus (dimensionD.c), chained reverb -> Dimension as in
//     audioEngine.c (Dimension takes the left buffer only).
// Oscillator wiring from brightonSolina.c solinaInit/solinaConfigure:
//   osc0 transpose x1 (16'), gain 1, PW 8192; osc1 transpose x2 (8'),
//   gain 1, PW 4096; osc2 (bass) transpose x0.5, gain = BassGain.
//   Detune routine: osc0 tune centre, osc1/osc2 opposite (arpdco
//   tune case 2, +/-7 semitone law). PulseWidth routine: PW sends
//   v/2, 3v/4, v to osc0/1/2 (overrides the configure constants
//   once the panel/memory dispatches it, as in Bristol).
// Split (solinaConfigure): upper oscs for key >= 35, bass osc for
// key <= 47. Waveform flags SOLINA_OSC{1,2,3}_{SAW,SQR} mix each
// enabled waveform at Bristol gain 12 (normalised here, see .cpp).
// LFO: lfobuf scaled by pwm = value*128 (126/3); vibrato adds
// lfobuf * value/128 to the step buffer; tremelo adds
// lfobuf * value/8 to the envelope buffer. One global LFO phase
// (Bristol re-operates it per voice; documented deviation).
// Polyphony: 64 voices (divide-down string ensemble behaviour;
// Bristol allocates from its voice pool, no Solina-specific cap
// in bristolsolina.c), oldest-releasing then oldest stealing.
// Velocity: Bristol disables env velocity tracking (3/5 = 0).
class SolinaVoice
{
public:
    static constexpr int kDevices = 33; // ACTIVE_DEVS
    static constexpr int kVoices = 64;

    struct Params
    {
        // Defaults = memory/solina/solina0.mem devices 0..32.
        float d[kDevices] = {0.0f,
                             1.0f,
                             1.0f,
                             0.5f,
                             0.171875f,
                             0.1515151560306549f,
                             1.0f,
                             1.0f,
                             0.0f,
                             1.0f,
                             0.9027615785598755f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             1.0f,
                             0.07499998807907104f,
                             0.3999999761581421f,
                             0.07499998807907104f,
                             0.4750000238418579f,
                             0.19999998807907104f,
                             0.5f,
                             0.2749999761581421f,
                             1.0f,
                             1.0f,
                             0.875f,
                             0.375f,
                             0.675000011920929f,
                             0.7749999761581421f,
                             0.2250000238418579f,
                             0.015625f,
                             0.03125f};
        float bendSemis = 0.0f;
    };

    void setSampleRate(double sr);
    void update(const Params& p) { params_ = p; }
    void noteOn(int note, float velocity);
    void noteOff(int note);
    void allNotesOff(bool soundOff);
    bool isActive() const;
    // Adds into zeroed outL/outR.
    void render(int frames, float* outL, float* outR);

private:
    struct Voice
    {
        bool active = false;
        bool gate = false;
        int note = -1;
        uint64_t age = 0;
        float phase[3] = {0, 0, 0}; // wavetable position 0..1024
        // ADSR (envelope.c): cgain 1..12, output (cgain-1)*egain/12
        int envState = 0; // 0 done 1 attack 2 decay 3 sustain 4 release
        float cgain = 1.0f;
        float egain = 0.0f;
    };

    float rampAt(float pos) const; // PD-sine table, linear interp
    void renderFx(int frames, float* mono, float* outL, float* outR);

    Params params_;
    double sampleRate_ = 44100.0;
    std::array<Voice, kVoices> voices_{};
    uint64_t ageCounter_ = 0;
    std::array<float, 1024> rampTable_{};
    bool tableBuilt_ = false;
    float lfoPhase_ = 0.0f; // 0..1024
    std::vector<float> monoBuf_;
    // Reverb (reverb.c): 6 delay lines in one history
    static constexpr int kDMax = 32768;
    std::vector<float> revHist_;
    int revStart_[6] = {0, 0, 0, 0, 0, 0};
    int revEnd_[6] = {0, 0, 0, 0, 0, 0};
    int revPtr_[6] = {0, 0, 0, 0, 0, 0};
    float revDelaySeen_ = -1.0f;
    bool revInit_ = false;
    // Dimension chorus (dimensionD.c)
    static constexpr int kHistSize = 4096;
    std::array<float, kHistSize> dimHist_{};
    int dimIn_ = 0;
    float dimOut_ = 0.0f, dimScanR_ = 0.0f, dimScanP_ = 0.0f;
    float dimCg_ = 0.0f;
    int dimDir_ = 0;
};
