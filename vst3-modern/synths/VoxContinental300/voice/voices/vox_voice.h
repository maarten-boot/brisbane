/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <array>
#include <cstdint>
#include "voice_common.h"
#include "../engines/blo_tables.h"

// Bristol - Vox Continental 300 voice core.
// Port of Bristol 0.60.11 bristol/bristolvox.c dual-manual
// operation: lower manual = bristolVoxInit engine (sound[0]
// algo 17 vox.c wavetable osc, sound[1] algo 13 vibrachorus,
// sound[2] algo 17 bass osc + sound[3] algo 1 bass env +
// sound[4] algo 2 amp for notes below 36); upper manual =
// bristolVoxM2Init engine (sound[0] algo 17 Mark-II osc with
// second percussive wavetable, sound[1] vibrachorus,
// sound[2] algo 1 percussive env, sound[3] algo 2 amp).
// brightonVoxM2.c connects sid (lower, MIDI channel N) and
// sid2 (upper, channel N+1); both sum into the same static
// outbuf and postops run once (vibraDone): outbuf * 4, then
// vibrachorus when VOX_VIBRA (device 21), mono to both
// channels, normalised /4096 as in the single-manual port
// (documented platform scaling).
//
// Panel devices (brightonVoxM2.c, ACTIVE_DEVS 37, memory
// order): 0..5 lower drawbars 8'/4'/2'/IV/Flute/Reed
// (voxM2Drawbar op 0 -> lower wavelevel[0..5], fillVoxWave),
// 6..12 upper 16'/8'/4'/II/III/Flute/Reed (op 1 -> upper
// wavelevel[0,1,2,6,7,4,5], fillVoxM2Wave; Perc-I/II route
// the 4' / II groups to the percussive table), 13/14 bass
// Flute/Reed (voxM2Bass -> bass wavelevel[4]/[5];
// wavelevel[2]=8 from voxM2Init, wavelevel[1]=0/8 from
// device 19), 15 Perc-I, 16 Perc-II (voxM2Waves), 17
// Perc-L, 18 Perc-S (voxM2Perc), 19 bass harmonics (Opts 0),
// 20 bass sustain (Opts 1 -> bass env release 3/3), 21
// vibrato (Opts 2, operator 126 both engines), 22 panel
// switch (Opts 3, GUI only: callback returns before storing
// it, memFix never sends it; in memory slots, no host
// parameter), 23 volume (Vars 0, voxM2Volume: lower gain,
// upper gain, and verbatim upper operator 2 param 1 = perc
// env decay), 24 vibrato speed, 25 depth, 26 vibra chorus
// (Vars 3 -> vibrachorus param 2), 27..30 perc decay
// short/long, gain soft/loud (voxM2Option), 31..33 withdrawn
// reverb knobs (controller 99; no reverb effect is created
// in bristolVoxM2Init, so no DSP effect, faithful), 34..36
// withdrawn dummies (dispatch 100/100, no engine function).
//
// Perc env is global (operateVoxM2Preops): triggered by the
// first upper note-on, released by the last note-off, no
// retrigger while held. Init: attack 5, decay 2048, sustain
// 0, release 0, gain 16383 (CONTROLLER units). Panel decay/
// gain addressing is order-dependent in Bristol and modelled
// statefully in the processor (Params percDecay/percGain):
// Perc-L dispatch sends (d27 or d28)/4 to env decay (2/1),
// Perc-S sends (d30 or d29) to env gain (2/4), and the
// Volume dispatch also writes env decay = volume (2/1).
// The Vars perc knobs d27..d30 dispatch to upper sound[3]
// (the DCA, dca.c param() ignores indices 1/4), so they are
// dead until a Perc-L/S toggle reads them. Memory load
// (memFix order: drawbars, options, vars) therefore ends
// with decay = volume, gain = selected soft/loud. Gain is
// multiplied by triggering velocity (envelope.c velocity
// tracking defaults). Bass env per voice: attack
// 100, decay 100, sustain 16383, release d20, gain =
// velocity * 12000/16383 (voxM2Init bass env gain param);
// lower key-off truncates at the quietest sample
// + KEYDONE (both branches), so bass release is effectively
// unheard ("not quite implemented" in Bristol). Upper
// key-off is KEYDONE, no click cut. Manual velocity ignored.
// 32 voices per manual. Phase += 256*freq/sr (vox.c), first
// drawbar of each manual at concert pitch.
class VoxM2Voice
{
public:
    static constexpr int kDevices = 37;
    static constexpr int kVoices = 32;
    struct Params
    {
        float d[kDevices] = {8.0f,
                             0.0f,
                             2.0f,
                             7.0f,
                             4.0f,
                             8.0f,
                             8.0f,
                             4.0f,
                             0.0f,
                             0.0f,
                             1.0f,
                             8.0f,
                             5.0f,
                             8.0f,
                             4.0f,
                             1.0f,
                             0.0f,
                             1.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             1.0f,
                             0.0f,
                             0.6629847288131714f,
                             0.03125f,
                             0.0558035746216774f,
                             0.0f,
                             0.23336192965507507f,
                             0.7936176061630249f,
                             0.2142857164144516f,
                             0.7743608355522156f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f};
        float bendSemis[2] = {0.0f, 0.0f};
        // Stateful perc env registers (see above): startup
        // memFix ends with decay = slot0 volume, gain = loud
        // (Perc-S off) d30.
        float percDecay = 0.6629847288131714f;
        float percGain = 0.7743608355522156f;
    };
    void setSampleRate(double sr) { sampleRate_ = sr > 0 ? sr : 44100.0; }
    void update(const Params& p) { params_ = p; }
    void noteOn(int manual, int note, float velocity);
    void noteOff(int manual, int note);
    void allNotesOff(int manual, bool soundOff);
    bool isActive() const;
    void render(int frames, float* outL, float* outR);

private:
    struct Env
    {
        float cgain = 1.0f;
        float egain = 0.0f;
        int state = 0; // 0 done 1 attack 2 decay 3 sustain 4 release
        void trigger()
        {
            cgain = 1.0f;
            state = 1;
        }
        void release()
        {
            if (state != 0)
            {
                state = 4;
            }
        }
        float step(float attackVal, float decayVal, float sustainVal, float releaseVal, float gainTarget, double sr);
    };
    struct Voice
    {
        bool active = false, gate = false, releasing = false;
        int note = -1;
        float velocity = 0.0f;
        uint64_t age = 0;
        double phase = 0.0;
        int releaseLeft = 0;
        Env bassEnv;
    };
    void rebuildTablesIfNeeded();
    void buildLowerTable(const int level[6], float* dest);
    void buildUpperTables(const int level[8], int percI, int percII);
    Params params_;
    double sampleRate_ = 44100.0;
    std::array<Voice, kVoices> voices_[2];
    uint64_t ageCounter_ = 0;
    int upperHeld_ = 0;
    Env percEnv_;
    float percVelocity_ = 0.0f;
    float lowerTable_[1024] = {}, bassTable_[1024] = {};
    float upperTable_[1024] = {}, percTable_[1024] = {};
    float wave0_[1024] = {}, wave7_[1024] = {};
    bool wavesBuilt_ = false;
    int cachedKey_[24] = {};
    bool cacheValid_ = false;
    static constexpr int kHistSize = 4096, kTabSize = 720;
    int history_[kHistSize] = {};
    float vibraTable_[kTabSize] = {};
    bool vibraTableBuilt_ = false;
    float freq1_ = 0.0f, histout_ = 0.0f, scanp_ = 0.0f, scanr_ = 0.0f;
    int histin_ = 0;
};
