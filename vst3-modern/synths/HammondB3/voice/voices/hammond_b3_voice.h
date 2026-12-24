/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <array>
#include <cstdint>
#include <vector>
#include "voice_common.h"

// Bristol - Hammond B3 voice core.
// Port of Bristol 0.60.11 bristol/bristolhammond.c dual-manual
// pair: bristolHammondInit (upper manual, sound[0..6] +
// reverb/Leslie effects) and bristolHammondB3Init (lower
// manual + pedalboard, sound[0..3]), operateOneHammondVoice /
// operateOneHammondB3Voice, operateHammondPreops/Postops
// (lower merged into upper leftbuf before vibrachorus and
// percussive DCA, left *= 4), hammondGlobalController.
// Operators in Bristol order: hammond.c drawbar wavetable
// (+ thesermon.c preacher tonewheels), envelope.c, dca.c,
// hammondchorus.c vibra/chorus (all depth modes + VC taps),
// reverb.c (panel 101 params), rotary.c Leslie.
// Panel dispatch (brightonHammondB3.c) reproduced from the
// 77 active devices in memory order: HammondB3 0..34,
// Opts 35..74, volume 75, leslie fast/slow 76. Quirks kept:
//   * Drawbars 0..8, cont*9+value (B3 panel encoding).
//   * Leslie type is stateful (hammondOption radio): last
//     type button dispatched on, default 1; rocker 18 gates
//     it to flag 0. Switch 76 selects high (0) / low (1)
//     speed-depth-phase knob set, as doLeslieSpeed reads it.
//   * Reverb wet (101,3) is stateful: rocker 19 sets it to
//     knob 65 or 0, knob 65 sets it directly; memory load
//     dispatches rocker before knob, so the knob wins.
//   * VibraChorus rotary 20: 0..2 vibra depth 3..1, 3 off,
//     4..6 chorus depth 1..3 (doVibra). Click level is
//     scaled 0.1 while vibra/chorus is engaged (doClick).
//   * Perc Soft (25) selects grooming attack knob 53/54
//     for both manuals (doGrooming); Perc Slow (24) selects
//     percussive decay knob 52/51 (doPerc, upper only).
//   * Bright rocker 21 + form knob 57 drive sineform for
//     upper/lower; pedal sineform/click/damping are never
//     sent by the panel and stay 0, as in Bristol.
//   * Oscillator gain = Volume * contcontroller[4] (CC4).
//     Bristol leaves CC4 at 0 until a pedal moves; plugin
//     defaults it fully open so the organ sounds at startup.
//     contcontroller[1] (CC1) defaults 0.5 and offsets the
//     Leslie speed, as in rotary.c.
// Init constants from hammondB3Init: upper env attack
// grooming, decay 3, sustain 16383, release 400, gain
// 13000; lower env release 1000; perc env attack 2, decay
// panel, sustain 0, release 20, gain 15500 (all /16384).
// Defaults = memory/hammondB3/hammondB30.mem (startup
// slot 0; withdrawn dummy devices 67..74 are NaN in the
// file, seeded 0 here - see BrightonShim.c).
// Rendering chunked at 256 samples (Bristol segment size);
// output normalised /8192 (platform scaling, audit-measured).
// Manuals: 0 = upper (32 voices), 1 = lower+pedal
// (32 voices, notes < 36 are pedal, shifted +36 in engine
// as operateOneHammondB3Voice does).
class HammondB3Voice
{
public:
    static constexpr int kDevices = 77; // ACTIVE_DEVS
    static constexpr int kVoices = 32;  // per manual

    struct Params
    {
        // Defaults = hammondB30.mem devices 0..76.
        float d[kDevices] = {8.0f,
                             4.0f,
                             8.0f,
                             0.0f,
                             4.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             4.0f,
                             8.0f,
                             8.0f,
                             8.0f,
                             0.0f,
                             8.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             4.0f,
                             1.0f,
                             1.0f,
                             6.0f,
                             0.0f,
                             1.0f,
                             1.0f,
                             0.0f,
                             0.0f,
                             5.0f,
                             8.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             1.0f,
                             0.0f,
                             1.0f,
                             1.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.3262616693973541f,
                             6.103515625e-05f,
                             0.977854311466217f,
                             0.41566649079322815f,
                             0.30785995721817017f,
                             0.014446339569985867f,
                             0.3678300380706787f,
                             0.3479020893573761f,
                             0.6428571343421936f,
                             0.37469059228897095f,
                             0.9425355792045593f,
                             0.38490843772888184f,
                             0.0625f,
                             0.6841098666191101f,
                             0.015625f,
                             0.015625f,
                             1.0f,
                             0.0f,
                             1.0f,
                             0.0f,
                             0.8131826519966125f,
                             0.6629847288131714f,
                             0.20359854400157928f,
                             0.598297655582428f,
                             0.8241103291511536f,
                             0.8491527438163757f,
                             0.11182335019111633f,
                             0.8481073975563049f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.48864656686782837f,
                             0.0f};
        float bendSemis = 0.0f;
        float modwheel = 0.5f;
        float footPedal = 1.0f;
    };

    void setSampleRate(double sr);
    void update(const Params& p);
    void noteOn(int manual, int note, float velocity);
    void noteOff(int manual, int note);
    void allNotesOff(bool soundOff);
    bool isActive() const;
    void render(int frames, float* outL, float* outR);

private:
    struct Env
    {
        int state = 4;
        float cgain = 1.0f;
        float egain = 0.0f;
    };
    struct Voice
    {
        bool active = false;
        bool gate = false;
        bool keyOn = false;
        bool keyOff = false;
        int note = -1;
        float velocity = 0.0f;
        uint64_t age = 0;
        double wtp = 0.0;
        Env env;
    };
    struct ManualDerived
    {
        int wavelevel[9] = {};
        int percussion[9] = {};
        int sineform[9] = {};
        float clickLev = 0.0f;
        float damp = 0.0f;
    };
    struct Derived
    {
        ManualDerived upper, lower, pedal;
        float oscGain = 0.0f;
        bool preacher = false;
        bool compress = false;
        bool bright = false;
        float envAttack = 0.0f;
        float percDecay = 0.0f;
        bool vibraOn = false;
        bool chorusVC = false;
        int chorusMode = 0;        // 0 off/unchanged, 1..3 depth
        float chorusPhase = 0.0f;  // 6,0 knob
        float chorusFilter = 0.0f; // 6,1 knob
        float chorusGain = 0.8f;   // 6,3, reset default
        float chorusRate = 0.0f;   // 6,5 knob
        int leslieFlag = 0;
        int leslieBrake = 0;
        int leslieSpeedInt = 515;
        float leslieInertia = 0.01f;
        int leslieDelayInt = 1;
        float leslieDepth = 0.0f;
        float leslieFeedback = 0.0f;
        float leslieValve = 1.0f;
        float leslieCrossover = 0.01f;
        float revDelay = 0.3f;
        float revFeedback = 0.6f;
        float revCrossover = 0.5f;
        float revGain = 1.0f;
    };

    Derived derive() const;
    void rebuildOscTables(const Derived& d);
    void initSermon(bool compress);
    void sermonChunk(int count, bool bright);
    void preach(float* buf, float* pbuf, int note, const ManualDerived& md, bool bright, float oscGain, int count,
                bool keyOn, float velocity);
    void envRender(Env& e, float attack, float decay, float sustain, float release, float gain, bool keyOn, bool keyOff,
                   float* out, int count);
    void chorusOperate(float* buf, int count);
    void reverbOperate(float* left, float* right, int count);
    void leslieOperate(float* left, float* right, int count, const Derived& d);
    void renderChunk(int count, float* outL, float* outR);
    void renderManual(int manual, const ManualDerived& md, float* mainBuf, float* percBuf, int count);

    Params params_;
    Derived derived_;
    bool paramsInit_ = false;
    int leslieType_ = 1;  // hammondOption other1 default
    float revWet_ = 0.5f; // reverb reset default
    double sampleRate_ = 44100.0;
    std::array<Voice, kVoices> voices_[2];
    uint64_t ageCounter_ = 0;
    int tailLeft_ = 0;
    bool percKeyOn_ = false;
    bool percKeyOff_ = false;
    Env percEnv_;
    float pbHLast_ = 0.0f;
    int clickset_[2][128] = {};

    float wave_[8][1024] = {};
    // Per-manual wavetables: [0] upper main, [1] upper perc,
    // [2] lower main, [3] pedal main.
    float waveTab_[4][1024] = {};
    bool wavesBuilt_ = false;
    int cachedLevel_[3][9] = {{-1, -1, -1, -1, -1, -1, -1, -1, -1},
                              {-1, -1, -1, -1, -1, -1, -1, -1, -1},
                              {-1, -1, -1, -1, -1, -1, -1, -1, -1}};
    int cachedPerc_[9] = {-1, -1, -1, -1, -1, -1, -1, -1, -1};
    int cachedSine_[3][9] = {{-1, -1, -1, -1, -1, -1, -1, -1, -1},
                             {-1, -1, -1, -1, -1, -1, -1, -1, -1},
                             {-1, -1, -1, -1, -1, -1, -1, -1, -1}};

    static constexpr int kWheels = 91;
    static constexpr int kChunk = 256;
    std::vector<float> templates_;
    float tonewheel_[kWheels][kChunk] = {};
    float toneindeces_[kWheels] = {};
    float tonegains_[kWheels] = {};
    float gearboxFreq_[kWheels] = {};
    float gearboxStep_[kWheels] = {};
    int xtWheel_[2][kWheels][9] = {};
    float xtGain_[2][kWheels][9] = {};
    int drawOffset_[128] = {}; // thesermon global, shared manuals
    int drawTdelay_[9][128] = {};
    int btNote_ = 0;
    int btDelay_ = 0;
    bool sermonReady_ = false;
    bool sermonCompress_ = false;
    double sermonSr_ = 0.0;

    static constexpr int kChorusMem = 288;
    float chorusHist_[kChorusMem] = {};
    float chorusPhaseOut_[10] = {};
    int chorusMcur_[10] = {};
    int chorusMstart_[10] = {};
    int chorusMend_[10] = {};
    float tapfilt_[10] = {0.99f, 0.98f, 0.97f, 0.96f, 0.95f, 0.94f, 0.93f, 0.92f, 0.91f, 0.90f};
    int chorusTap_ = 0;
    int chorusTcount_ = 0;
    float chorusG_[6] = {};
    float chorusPh_ = 0.0f;
    bool chorusTapsSet_ = false;
    bool chorusReDelay_ = false;
    int chorusDelayInt_ = 1024;
    float chorusDelayFloat_ = 0.0f;
    int chorusModeApplied_ = 0;
    float lastChorusPhase_ = -1.0f;
    float lastChorusFilter_ = -1.0f;
    float lastChorusRate_ = -1.0f;
    int scanrate_ = 198;
    std::vector<float> upgain_, downgain_;

    static constexpr int kRevDmax = 32768;
    std::vector<float> revHist_;
    int revStart_[6] = {};
    int revEnd_[6] = {};
    int revLptr_[6] = {};
    bool revInit_ = true;
    float lastRevDelay_ = -1.0f;

    struct LeslieLocal
    {
        float vol1 = 0.0f, vol2 = 0.0f, freq1 = 0.0f;
        int histin = 0;
        float histout = 0.0f;
        int revout = 0;
        float scanp = 0.0f, scanr = 0.0f;
        float a[8] = {};
        float crossover = 0.0f;
        int toff = 0;
    };
    LeslieLocal leslie_[2];
    float leslieHist_[2][8192] = {};
    float leslieTable_[360] = {};
    bool leslieTableBuilt_ = false;
    int leslieNSpeed_ = 0;
    int leslieInertiaCount_ = 0;
    float leslieTinc_ = 0.0f;
    bool leslieStopped_ = false;
    float valvifyLpf_ = 0.0f;

    std::vector<float> bufL_, bufR_, bufMain_, bufPerc_, bufEnv_, bufLower_;
};
