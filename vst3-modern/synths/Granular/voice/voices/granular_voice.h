/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <array>
#include <cstdint>

// Bristol - Granular voice core.
// Port + completion of Bristol 0.60.11 bristol/bristolgranular.c
// (operateOneGranularVoice) and bristol/granulardco.c (operator 29,
// "Digitally Controlled Granular Oscillator"), with the operators
// Bristol wires into it: sound[1..3] algo 1 ADSR (envelope.c),
// sound[4] algo 16 LFO (lfo.c, triangle, BRISTOL_LFO amp 1,
// 0.1 + v^3*20 Hz, sync + multi-LFO set in brightonGranular.c
// granularInit), sound[5] algo 4 noise (noise.c). Internal
// wavetable grain source (8 Bristol fillWave tables, 1024 samples,
// quantumgain Hann window + quantumrand table verbatim from
// granulardco.h) -- NOT an audio-input granular effect; Bristol's
// design has no audio input. Stereo sympathetic grain pairs
// (MAX_GRAIN_THREAD 16), grain duration 2..100 ms, delay, gain /
// frequency / delay / duration value+scatter, transpose octaves,
// grain threads, glide. Five modulation sources (Env1/2/3, LFO,
// Noise) route through the panel button matrices to 9 buses:
// 1 gain, 2 gain scatter, 3 frequency, 4 frequency scatter,
// 5 delay, 6 delay scatter, 7 duration, 8 duration scatter,
// 9 output gain (completed, see below). Key tracking merges the
// note step (1024*freq/sr, fillFreqTable) into bus 3, as Bristol.
// LFO depth is the mod wheel (bristolgranular.c merges lfobuf
// scaled by contcontroller[1]); panel knob 62 is LFO rate.
// Env1/Env3 gain is velocity tracked (envelope.c reset), Env2 is
// not (granularInit "velocity tracking to zero on second
// envelope"). Envelope output normalised (cgain-1)/12 like the
// other Bristol JUCE ports, so buses are ~0..1.
//
// COMPLETED vs original Bristol (Granular was unfinished):
//  * quantuminit() shadowed the global samplerate
//    ("samplerate = samplerate"), so delay was always 0 and
//    duration clamped; the real sample rate is used.
//  * granulardco param() GDCO_THREADS fell through into
//    GDCO_TRANSPOSE, so the threads knob also transposed; fixed.
//  * GAIN_SCATTERBUS (bus 2) was never read in regrain(); gain
//    scatter is now gainScatter*(1+bus2). Delay/duration scatter
//    multiplied scatter*scatterBus, so those knobs were dead
//    unless a source was routed; they are now scatter*(1+bus),
//    matching the additive frequency-scatter design.
//  * Bus 9 (io[11]) was wired but never read, and its routing
//    button is BRIGHTON_WITHDRAWN on the panel; completed as
//    output-gain modulation (1+bus9, clamped >= 0), reachable
//    via host automation / memory slots.
//  * Env2 velocity-off sent raw 1, which envelope.c reads as
//    tracking on with gain ~1 (gain knob inert); completed as
//    intended: no velocity tracking, gain knob works.
//  * Grain pairs all seeded with the same delay at note-on
//    (synchronised bursts); initial delays are staggered evenly
//    across pairs, later regrains keep Bristol timing.
//  * Bristol shipped no memory/granular/*.mem and the reset
//    defaults are silent (nothing routed to the gain bus);
//    8 completed factory presets are seeded (slot 0 = startup,
//    Env1 routed to gain bus) in BrightonShim.c.
//  * brightonGranular.c declares nresources=4 but defines
//    only 3 panels; the zeroed 4th segfaults
//    brightonInterface. Platform layer sets 3 (panel
//    verbatim).
//  * Devices 82..128 are withdrawn panel dummies in Bristol
//    ("Dummies for later implementation"); kept withdrawn and
//    inert, stored in memories like Bristol.
// Polyphony 16 voices (Bristol voice pool, no Granular-specific
// cap; grains are the CPU cost), oldest-releasing stealing.
class GranularVoice
{
public:
    static constexpr int kDevices = 129; // ACTIVE_DEVS (150-21)
    static constexpr int kVoices = 16;

    struct Params
    {
        // Defaults = completed factory slot 0 (startup sounding).
        float d[kDevices] = {
            0.05f, 0.4f,  0.8f,  0.35f, 1.0f, 0.3f, 0.5f, 0.4f, 0.5f, 0.5f,  0.6f, 0.6f,  0.5f, 0.6f, 0.5f, 0.55f, 0.5f,
            0.05f, 0.75f, 0.25f, 0.3f,  0.4f, 0.4f, 6.0f, 3.0f, 0.0f, 1.01f, 0.0f, 0.0f,  0.0f, 0.0f, 0.0f, 0.0f,  0.0f,
            0.0f,  0.0f,  0.0f,  0.0f,  2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,  0.0f, 0.0f,  0.0f, 0.0f, 0.0f, 0.0f,  0.0f,
            6.0f,  0.0f,  1.01f, 0.0f,  0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,  0.0f, 0.35f, 0.0f, 0.0f, 0.0f, 2.0f,  0.0f,
            0.0f,  0.0f,  0.0f,  0.0f,  0.3f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,  8.0f, 0.0f,  0.0f, 0.0f, 0.0f, 0.0f,  0.0f,
            0.0f,  0.0f,  0.0f,  0.0f,  0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,  0.0f, 0.0f,  0.0f, 0.0f, 0.0f, 0.0f,  0.0f,
            0.0f,  0.0f,  0.0f,  0.0f,  0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,  0.0f, 0.0f,  0.0f, 0.0f, 0.0f, 0.0f,  0.0f,
            0.0f,  0.0f,  0.0f,  0.0f,  0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
        float bendSemis = 0.0f;
        float modWheel = 0.0f; // LFO depth (contcontroller[1])
    };

    void setSampleRate(double sr);
    void update(const Params& p) { params_ = p; }
    void noteOn(int note, float velocity);
    void noteOff(int note);
    void allNotesOff(bool soundOff);
    bool isActive() const;
    void render(int frames, float* outL, float* outR);

private:
    struct Env
    {
        float cgain = 1.0f;
        float egain = 0.0f;
        int state = 0;
    };
    struct Grain
    {
        float gtp = 1024.0f; // gain-table pointer
        float gts = 1.0f;    // gain-table step
        float wtp = 0.0f;    // wave-table pointer
        float wtr = 1.0f;    // wave rate scatter factor
        float cdt = 0.0f;    // delay countdown
        float gain = 1.0f;
        int cri = 0; // quantumrand index
        int wave = 0;
    };
    struct Voice
    {
        bool active = false;
        bool gate = false;
        int note = -1;
        float velocity = 0.9f;
        uint64_t age = 0;
        Env env[3];
        float lfoPhase = 0.0f;
        float curFreq = 440.0f; // glide state
        Grain grains[16];
        uint32_t noiseX1 = 0x67452301u, noiseX2 = 0xefcdab89u;
        int releaseSamples = 0;
    };

    void regrain(Voice& v, int channel, const float* bus);
    float envStep(Voice& v, int e, float a, float dec, float sus, float rel, float gainKnob, bool velTrack);

    Params params_;
    double sampleRate_ = 44100.0;
    std::array<Voice, kVoices> voices_{};
    uint64_t ageCounter_ = 0;
    float lastFreq_ = 0.0f;
    std::array<std::array<float, 1024>, 8> waves_{};
    bool tablesBuilt_ = false;
};
