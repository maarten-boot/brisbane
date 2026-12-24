/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// mixer_voice.h — Bristol Mixer DSP core (finished engine).
//
// Bristol 0.60.11 ships the Mixer unfinished: brightonMixer.c is a
// complete 16-channel panel (16 strips x 80 devices, 8 FX busses
// PRE1-4/POST1-4 x 30, 4 stereo busses, function panel with
// master gain + menus), brightonMixerMemory.h defines the memory
// structure and every parameter name, but bristol/bristolmixer.c
// is an empty stub (mixerController cases 0..23 all break,
// operateOneMixer returns 0) — there is no mixing engine at all.
//
// This core finishes it in the style of the finished Bristol
// synths, using only what the panel/memory/blueprints define:
//   strip: input select (16) -> GAIN -> pre-send tap (SEND knob,
//     4 select buttons to PRE1-4) -> dynamics (3 select buttons,
//     SNS/ATT/DEC/SUST/REL) -> EQ (TREB/FREQ, MID, BASS/FREQ) ->
//     filter select (4) -> FX insert (7 select buttons: reverb,
//     echo, chorus, flanger, tremolo, vibrato, delay — the order
//     in brightonMixer.c's own comment; AMT/SPD/DPT) -> post-send
//     tap (SEND knob, 4 buttons to POST1-4) -> mute/solo/boost ->
//     volume fader -> PAN -> output select (16) + stereo-bus
//     select (4).
//   FX bus: send sum -> input gain -> FX (8 select buttons: off +
//     the same 7 algorithms) SPD/DPT/M -> PAN -> GAIN -> output
//     select (16).
//   stereo bus: strip sum -> pan knob (vBus "vol" field, notch
//     knob) -> left/right faders -> master. Master gain is the
//     function-panel knob (0.5 at startup, mixConfigure).
//
// Stereo plugin mapping (finished, documented in README): input
// select 0 = host left, 1 = host right, 2..15 = Bristol input
// channels with no source in a stereo plugin (silent, assign a
// strip to 0/1 for parallel processing); output select 0 = left,
// 1 = right, 2..15 reserved likewise. Dynamics select assignment
// (Bristol never named them): 0 compressor, 1 gate, 2 limiter.
// Filter select: 0 off, 1 lowpass, 2 highpass, 3 bandpass.
// FX algorithms are Bristol-style operators (feedback delay
// lines as in aksreverb, modulated delay for chorus/flanger/
// vibrato, Schroeder combs for reverb).
//
// Device order (plugin-wide, = APVTS d0..d1532):
//   0            function-panel master gain
//   1..252       bus panel devices 0..251 (8 FX busses x30,
//                then 4 stereo busses x3: pan, left, right)
//   253..1532    channels 0..15 x 80 devices (brightonMixer.c
//                locations order; device 79 is the track-name
//                display, not a parameter — slot 79 here is
//                unused and kept 0 so offsets stay panel-true)
#pragma once

#include <array>
#include <vector>

class MixerVoice
{
public:
    static constexpr int kDevices = 1533;
    static constexpr int kChans = 16;
    static constexpr int kBuses = 8;
    static constexpr int kVbuses = 4;

    static constexpr int masterIndex() { return 0; }
    static constexpr int busIndex(int bus, int dev) { return 1 + bus * 30 + dev; }
    static constexpr int vbusIndex(int vbus, int dev) { return 1 + 240 + vbus * 3 + dev; }
    static constexpr int chanIndex(int chan, int dev) { return 253 + chan * 80 + dev; }
    // Channel device offsets (brightonMixer.c locations / cClear).
    enum ChanDev
    {
        kInSelect = 0,    // 0..15 radio
        kPreSelect = 16,  // 16..19 buttons
        kDynSelect = 20,  // 20..22 radio
        kFiltSelect = 23, // 23..26 radio
        kPostSelect = 27, // 27..30 buttons
        kFxSelect = 31,   // 31..37 radio
        kGain = 38,
        kPreSend = 39,
        kDynSens = 40,
        kDynAtt = 41,
        kDynDec = 42,
        kDynSus = 43,
        kDynRel = 44,
        kTreble = 45,
        kTFreq = 46,
        kMid = 47,
        kBass = 48,
        kBFreq = 49,
        kPostSend = 50,
        kFxVol = 51,
        kFxSpd = 52,
        kFxDpt = 53,
        kPan = 54,
        kMute = 55,
        kSolo = 56,
        kBoost = 57,
        kOutSelect = 58, // 58..73 buttons
        kStereoBus = 74, // 74..77 radio
        kVol = 78
    };
    // Bus device offsets (FXBUS macro / bClear).
    enum BusDev
    {
        kBusIGain = 0,
        kBusSpd = 1,
        kBusDpt = 2,
        kBusM = 3,
        kBusPan = 4,
        kBusGain = 5,
        kBusAlgo = 6, // 6..13 radio: 0=off, 1..7 algorithms
        kBusOut = 14  // 14..29 buttons
    };

    // Finished startup preset (Bristol's factory memories are
    // near-empty test data with every knob at 0; they are seeded
    // verbatim as named memories, but the plugin starts from
    // this sounding preset: strip 1 = left, strip 2 = right,
    // unity through, everything else parked).
    static float defaultDevice(int index);

    struct Params
    {
        std::array<float, kDevices> d{};
        Params()
        {
            for (int i = 0; i < kDevices; ++i)
            {
                d[(size_t) i] = defaultDevice(i);
            }
        }
    };

    MixerVoice();
    void setSampleRate(double sr);
    void update(const Params& p);
    void reset();
    // Process num samples in place (stereo in -> stereo out).
    void process(float* left, float* right, int num);
    float peakLevel() const { return peak_; }

public:
    struct Biquad
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        float tick(float x)
        {
            float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1;
            x1 = x;
            y2 = y1;
            y1 = y;
            return y;
        }
        void clear() { x1 = x2 = y1 = y2 = 0; }
    };

private:
    struct FxUnit
    {
        // Stereo feedback delay line (2 s) + Schroeder reverb.
        std::vector<float> bufL, bufR;
        int write = 0;
        float lfoPhase = 0.0f;
        float lpL = 0, lpR = 0; // feedback damping
        struct Comb
        {
            std::vector<float> b;
            int i = 0;
            float lp = 0;
        };
        Comb combs[2][4];
        struct Allpass
        {
            std::vector<float> b;
            int i = 0;
        };
        Allpass aps[2][2];
        void prepare(double sr);
        void clear();
        // algo 0..6 (reverb echo chorus flanger tremolo vibrato
        // delay); returns wet/dry mix by mix amount.
        void tick(float inL, float inR, int algo, float spd, float dpt, float mix, double sr, float& outL, float& outR);
    };
    struct Strip
    {
        Biquad bass, mid, treble, filt;
        FxUnit fx;
        float env = 0, dynGain = 1, hold = 0;
    };
    struct Bus
    {
        FxUnit fx;
    };

    double sr_ = 44100.0;
    Params p_;
    Strip strips_[kChans];
    Bus buses_[kBuses];
    float peak_ = 0.0f;
    bool anySolo_ = false;

    float dev(int i) const { return p_.d[(size_t) i]; }
    int radio(int base, int count) const; // selected or -1
};
