/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <array>
#include <cstdint>
#include <vector>
#include "voice_common.h"

// Bristol - Hammond Organ voice core.
// Port of Bristol 0.60.11 bristol/bristolhammond.c
// (bristolHammondInit, operateOneHammondVoice,
// operateHammondPreops/Postops, hammondGlobalController) with
// its operators, in Bristol order:
//   sound[0] algo 5  hammond.c drawbar wavetable oscillator
//                    (+ thesermon.c preacher tonewheel mode)
//   sound[1] algo 1  envelope.c note-conditioning ADSR
//   sound[2] algo 2  dca.c amplifier (main + percussive)
//   sound[3] algo 1  envelope.c key-click env (never operated
//                    by operateOneHammondVoice; init only)
//   sound[4] algo 1  envelope.c percussive ADSR (postops,
//                    triggered by first key, released by last)
//   sound[5] algo 2  dca.c percussive amplifier (postops)
//   sound[6] algo 28 hammondchorus.c vibra/chorus (postops)
//   effect[0] algo 22 reverb.c stereo reverb (always in chain,
//                    reset defaults; panel "reverb" rockers
//                    actually drive the Leslie feedback)
//   effect[1] algo 7  rotary.c Leslie (always in chain;
//                    stopped = very slow rotation, as Bristol)
// Panel dispatch (brightonHammond.c) is reproduced from the
// 51 active devices in memory order: Options 0..26, Harmonics
// sliders 27..35, Modulations 36..49, Volume 50. The do*
// routines' scalings are kept verbatim, including quirks:
//   * doSlider sends cont*8+value but hammond.c
//     buildHammondSound decodes parm/9 (the B3 panel uses
//     cont*9): drawbar levels land on shifted buses exactly
//     as in Bristol. Applied in slider order 0..8, as a
//     memory load dispatches them.
//   * Drawbar sliders run 0..7 (Brighton to=7), not 0..8.
//   * Leslie type is the last Options button 0..2 that is on;
//     none on = flag 0 (stopped), even with Leslie rocker on.
//   * Vibra depth (Modulations 4) sends 6,2,0/1: depth mode 1
//     (atap/btap, depth 0.10) once engaged stays engaged when
//     switched back to 0, as hammondchorus.c param() has no
//     case 0. Before first engagement the chorus taps are
//     NULL and operate() returns the dry signal unchanged.
//   * Oscillator gain = Volume * contcontroller[4] (CC4 foot
//     pedal). Bristol leaves CC4 at 0 until a pedal moves;
//     the plugin defaults it fully open (1.0) so the organ
//     sounds at startup, host CC4 still controls it.
//     contcontroller[1] (CC1) defaults 0.5 (audiothread.c)
//     and offsets the Leslie speed, as in rotary.c.
//   * Preacher damp (hammond.c param 1) is never sent by the
//     panel and stays 0: tonegains are zeroed after the first
//     tap of a wheel in each block (volume stealing).
// Init constants from hammondInit: main env attack grooming,
// decay 3, sustain 16383, release 10, gain 13000, velocity
// tracking off; perc env attack 2, decay panel, sustain 0,
// release 20, gain 13000 (all /16384 engine units).
// Defaults = memory/hammond/hammond1.mem (startup slot 1;
// Bristol ships no hammond0.mem and slot 0 loads FRE/silent,
// so the shim starts at location 1, like Bristol's -load).
// Rendering is chunked at 256 samples (Bristol segment size
// platform choice; Leslie inertia and sermon bus delays step
// per chunk as in Bristol). Output normalised /8192
// (documented platform scaling, measured in the audit).
class HammondVoice
{
public:
    static constexpr int kDevices = 51; // ACTIVE_DEVS
    static constexpr int kVoices = 32;  // BRISTOL_VOICECOUNT

    struct Params
    {
        // Defaults = hammond1.mem devices 0..50.
        float d[kDevices] = {0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.16644924879074097f,
                             0.0006103515625f,
                             0.9828658103942871f,
                             0.6143726110458374f,
                             0.8748332858085632f,
                             0.598297655582428f,
                             0.5634384155273438f,
                             0.6361234784126282f,
                             0.9156011939048767f,
                             0.7296821475028992f,
                             0.8896356225013733f,
                             0.9684203863143921f,
                             0.48422303795814514f,
                             0.09553854912519455f,
                             0.006539424881339073f,
                             0.0f,
                             0.0f,
                             0.0f,
                             7.0f,
                             0.5f,
                             0.28953221440315247f,
                             0.532713770866394f,
                             0.7756195664405823f,
                             7.0f,
                             4.0f,
                             3.0f,
                             7.0f,
                             7.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             7.0f,
                             1.0f,
                             1.0f,
                             0.0f,
                             1.0f,
                             1.0f,
                             1.0f,
                             1.0f,
                             0.0f,
                             1.0f,
                             1.0f,
                             0.0f,
                             1.0f,
                             0.0f,
                             0.0f,
                             0.0791095495223999f};
        float bendSemis = 0.0f;
        float modwheel = 0.5f;  // contcontroller[1] default
        float footPedal = 1.0f; // contcontroller[4], see above
    };

    void setSampleRate(double sr);
    void update(const Params& p);
    void noteOn(int note, float velocity);
    void noteOff(int note);
    void allNotesOff(bool soundOff);
    bool isActive() const;
    void render(int frames, float* outL, float* outR);

private:
    struct Env
    {
        int state = 4; // 0 attack 1 decay 2 sustain 3 release 4 done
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
    struct Derived
    {
        int wavelevel[9] = {};
        int percussion[9] = {};
        int sineform[9] = {};
        float clickLev = 0.0f;
        float oscGain = 0.0f;
        bool preacher = false;
        bool compress = false;
        bool bright = false;
        float envAttack = 0.0f;
        float percDecay = 0.0f;
        bool vibraOn = false;
        float vibraDelay = 0.0f;  // hammondchorus param 0 value
        float vibraFilter = 0.0f; // hammondchorus param 1 value
        bool chorusEngage = false;
        int leslieFlag = 0;
        int leslieBrake = 0;
        int leslieSpeedInt = 515;
        float leslieInertia = 0.01f;
        int leslieDelayInt = 1;
        float leslieDepth = 0.0f;
        float leslieFeedback = 0.0f;
        float leslieValve = 1.0f;
        float leslieCrossover = 0.01f;
    };

    Derived derive() const;
    void rebuildOscTables(const Derived& d);
    void initSermon(bool compress);
    void sermonChunk(int count, bool bright);
    void preach(float* buf, float* pbuf, int note, const Derived& d, int count, bool keyOn, float velocity);
    void envRender(Env& e, float attack, float decay, float sustain, float release, float gain, bool keyOn, bool keyOff,
                   float* out, int count);
    void chorusOperate(float* buf, int count);
    void reverbOperate(float* left, float* right, int count);
    void leslieOperate(float* left, float* right, int count, const Derived& d);
    void renderChunk(int count, float* outL, float* outR);

    Params params_;
    Derived derived_;
    double sampleRate_ = 44100.0;
    std::array<Voice, kVoices> voices_{};
    uint64_t ageCounter_ = 0;
    int tailLeft_ = 0;
    bool percKeyOn_ = false;
    bool percKeyOff_ = false;
    Env percEnv_;
    float pbHLast_ = 0.0f;
    int clickset_[128] = {};

    // hammond.c wavetables.
    float wave_[8][1024] = {};
    float wave1_[1024] = {};
    float wave2_[1024] = {};
    bool wavesBuilt_ = false;
    int cachedLevel_[9] = {-1, -1, -1, -1, -1, -1, -1, -1, -1};
    int cachedPerc_[9] = {-1, -1, -1, -1, -1, -1, -1, -1, -1};
    int cachedSine_[9] = {-1, -1, -1, -1, -1, -1, -1, -1, -1};

    // thesermon.c state.
    static constexpr int kWheels = 91;
    static constexpr int kChunk = 256;
    std::vector<float> templates_; // [2][91][1024]
    float tonewheel_[kWheels][kChunk] = {};
    float toneindeces_[kWheels] = {};
    float tonegains_[kWheels] = {};
    float gearboxFreq_[kWheels] = {};
    float gearboxStep_[kWheels] = {};
    int xtWheel_[2][kWheels][9] = {};
    float xtGain_[2][kWheels][9] = {};
    int drawOffset_[kWheels] = {};
    int drawTdelay_[9][kWheels] = {};
    int btNote_ = 0;
    int btDelay_ = 0;
    bool sermonReady_ = false;
    bool sermonCompress_ = false;
    double sermonSr_ = 0.0;

    // hammondchorus.c state.
    static constexpr int kChorusMem = 288; // MEMSIZE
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
    float lastVibraDelay_ = -1.0f;
    float lastVibraFilter_ = -1.0f;
    int scanrate_ = 198;
    std::vector<float> upgain_, downgain_;

    // reverb.c state.
    static constexpr int kRevDmax = 32768;
    std::vector<float> revHist_; // 6 * DMAX
    int revStart_[6] = {};
    int revEnd_[6] = {};
    int revLptr_[6] = {};
    bool revInit_ = true;

    // rotary.c state.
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

    std::vector<float> bufL_, bufR_, bufMain_, bufPerc_, bufEnv_;
};
