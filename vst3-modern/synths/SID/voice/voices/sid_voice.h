/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// sid_voice.h - Bristol - SID voice core.
//
// The sound generator is Bristol's own SID chip emulator,
// libbristolic/sid.c (Bristol 0.60.11), compiled verbatim in
// ../chip/ (two chips, exactly as bristolSidInit creates: one
// audio SID, one modulation SID). This class is the JUCE-side
// transcription of bristol/bristolsid1.c: sidController()
// (operator 126 dispatch), operateOneSid() (Mono / Poly1 /
// Poly2 / Arpeg1 / Arpeg2 note logic, 16-sample mod updates,
// glide, arpeggiator), sidAssignVoice(), sidPoly1/3/4NoteLogic()
// and sidCheckModTrigger(), with Baudio fields replaced by the
// Params/note state below. Register writes, scalings and quirks
// are Bristol's, including:
//   * ModEnv panel Sustain/Decay sliders drive decay/sustain
//     (dispatch operators 94/95 vs controller cases 94/95).
//   * Pitch wheel only acts when the mods-panel Pitch select
//     is on, and then the mod wheel also bends pitch.
//   * V3 Mute is the SID 3-OFF bit; V1/V2 Mute is TEST.
//   * LFO waveform buttons are noise/tri/ramp/square on the
//     mod SID voice 3 (noise = sample & hold of mod output).
#pragma once
#include <array>
#include <cstdint>

class SidVoice
{
public:
    static constexpr int kDevices = 118; // ACTIVE_DEVS

    struct Params
    {
        // Panel devices 0..117 in brightonSID.c locations order,
        // raw Brighton values (buttons 0/1, knobs/sliders to=1
        // devices 0..1, stepped devices 0..15 / transpose 0..24).
        // Defaults = sidney11.mem startup programme verbatim
        // (bank 1 loc 1, Arpeg1), so the plugin sounds on
        // startup.
        std::array<float, kDevices> d{};
        float pitchWheel = 0.0f; // baudio->pitchwheel, -1..1
        float cc1 = 0.5f;        // contcontroller[1] init
        Params();
    };

    SidVoice();
    ~SidVoice();
    SidVoice(const SidVoice&) = delete;
    SidVoice& operator=(const SidVoice&) = delete;

    void setSampleRate(double sr);
    // Apply panel parameters (sidController operator-126 cases).
    // Only changed devices are dispatched, as in Bristol where
    // the GUI sends one message per device change.
    void update(const Params& p);
    void noteOn(int note, float velocity);
    void noteOff(int note);
    void allNotesOff(bool soundOff);
    bool isActive() const;
    // Mono chip output written to both channels (Bristol SID
    // is mono; leftbuf only). Buffers are overwritten.
    void render(int numSamples, float* outL, float* outR);

private:
    void initChips();
    void destroyChips();
    void controller(int oper, float value, int ivalue);
    void clearVoices();
    void assignVoice(int voice, int flags);
    void poly1NoteLogic();
    void poly3NoteLogic();
    void poly4NoteLogic();
    int checkModTrigger() const;
    void operate(int numSamples, float* out);

    double sampleRate_ = 44100.0;
    Params params_;
    bool paramsValid_ = false;

    // sidmods (bristolsid1.h), transcribed.
    int sidid_[2] = {-1, -1};
    unsigned char sidreg_[2][32] = {};
    int pw_[2] = {0, 0}; // smods->pw[id] (chip index, Bristol bug kept)
    float tune_[3] = {1.0f, 1.0f, 1.0f};
    float transpose_[3] = {1.0f, 1.0f, 1.0f};
    int glide_[3] = {0, 0, 0};
    int keymode_ = 0;
    int arpegspeed_ = 0;
    int arpegcount_ = 0;
    int arpegcurrent_ = 0;
    int arpegwave_ = 0;
    unsigned short arpegtable_[16] = {};
    float lfogain_ = 0.0f;
    float envgain_ = 0.0f;
    unsigned int modrouting_ = 0;
    unsigned int flags_ = 0;
    int ccount_ = 0;
    int ckey_[3] = {0, 0, 0};
    float velocity_[3] = {0.0f, 0.0f, 0.0f};
    float lvel_ = 0.0f;
    float cfreq_[3] = {0.0f, 0.0f, 0.0f};
    float dfreq_[3] = {0.0f, 0.0f, 0.0f};
    float gliderate_[3] = {0.0f, 0.0f, 0.0f};
    unsigned char localmap_[128] = {};
    float noisegate_ = 0.0f;
    float noisesample_ = 0.0f;
    float modout_ = 0.0f;

    // Baudio note state the operate function reads.
    bool key_[128] = {};
    float keyVel_[128] = {};
    int lastKey_ = 0; // voice->key.key (mono preference)
    int heldCount_ = 0;
    // Release tail: keep rendering while envelopes decay.
    int tailSamples_ = 0;
    float dcLp_ = 0.0f; // output DC blocker state
};
