/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <array>
#include <cstdint>
#include "voice_common.h"
#include "../engines/blo_tables.h"

// Bristol - Vox Continental voice core.
// Port of Bristol 0.60.11 bristol/bristolvox.c (bristolVoxInit,
// operateOneVoxVoice, operateVoxPostops) with its operators:
//   sound[0] algo 17 vox.c wavetable oscillator (drawbars),
//   sound[1] algo 13 vibrachorus.c (global postops vibrato),
//   sound[2] algo 17 bass oscillator + sound[3] algo 1 env +
//   sound[4] algo 2 amp for notes below 36.
// Panel dispatch (brightonVox.c voxInit): devices in memory
// order 0..10 = Opts panel (volume rotary -> operator 0 param 1
// gain; vibrato speed rotary -> operator 1 param 0; vibrato
// depth rotary -> operator 1 param 1; waveform rocker ->
// operator 0 param 5 form) then Mods panel drawbars 16/8/4/IV/
// Sine/Ramp (operator 0 param 0, byte = drawbar*16 + level
// 0..8) and the rocker at device 10 (operator 126 param 0 =
// voxGlobalController VOX_VIBRA on/off). Device 11 is the
// panelSwitch rocker (OPT label, shows/hides Opts+Mem
// panels, GUI only, not in memory: ACTIVE_DEVS = 11).
// Device 10 is the VIB rocker. Location names in
// brightonVox.c are swapped versus blueprint labels;
// dispatch is kept verbatim.
// Init constants from voxInit: vibra speed 550, depth 1600,
// chorus flag 0 (vibra only, no dry mix), in CONTROLLER_RANGE
// units; the factory memory (vox0.mem, loaded at startup,
// location 0) overrides speed/depth/volume/drawbars.
// Wavetable build is vox.c fillVoxWave verbatim: phase-
// distortion waves (fillpdwave, wave[0] reach 1.05 via the
// case-0 fallthrough, wave[7] reach 10, VOX_WAVE_GAIN 256),
// sweeps {2,4,8,6,12,16,20,24,32}, flute gain
// level*Sine/64 (or blotriangle level*Sine/3 when form != 0),
// reed gain level*Ramp/64, Drawbar IV = sweeps 3,4,5,8.
// Playback is vox.c operate verbatim: phase += dFreq * 0.25
// with dFreq = 1024 * freq / samplerate (midihandlers.c
// defnote), linear interpolation, phase reset on key-on.
// Consequences kept faithful: the 16' drawbar sounds at concert
// pitch, 8' one octave up, 4' two octaves up.
// Postops: outbuf * 4 (bufmerge rgain 4.0), then vibrachorus
// when VOX_VIBRA, else straight through; mono to both channels
// (Bristol leftbuf). Output normalised /4096 (documented
// platform scaling: Bristol internal table peak ~891 for
// vox0.mem, * volume 0.47 * 4 / 4096 = ~0.41 peak).
// Bristol quirks kept faithful:
//   * Notes below 36 run the bass oscillator sound[2], but no
//     panel message ever reaches it (drawbars/volume go to
//     operator 0 only), so its wavetable stays zero and low
//     notes are silent, exactly as in Bristol. The bass env/amp
//     chain therefore has nothing to amplify.
//   * Velocity is ignored by operateOneVoxVoice.
//   * Key-off truncates at the quietest sample (click cut),
//     no release envelope on the manual voices.
class VoxVoice
{
public:
    static constexpr int kDevices = 11; // ACTIVE_DEVS
    static constexpr int kVoices = 32;  // BRISTOL_VOICECOUNT

    struct Params
    {
        // Defaults = memory/vox/vox0.mem devices 0..10
        // (brightonVox.c voxConfigure loads location 0).
        float d[kDevices] = {0.4707586467266083f,  // volume
                             0.03649669513106346f, // vibrato speed
                             0.1126813217997551f,  // vibrato depth
                             0.0f,                 // waveform form rocker
                             8.0f,
                             0.0f,
                             0.0f,
                             8.0f,
                             8.0f,
                             1.0f,  // drawbars
                             0.0f}; // vibrato on/off rocker
        float bendSemis = 0.0f;
        float modwheel = 0.0f; // no vox panel/engine use
    };

    void setSampleRate(double sr) { sampleRate_ = sr > 0 ? sr : 44100.0; }
    void update(const Params& p) { params_ = p; }
    void noteOn(int note, float velocity);
    void noteOff(int note);
    void allNotesOff(bool soundOff);
    bool isActive() const;
    void render(int frames, float* outL, float* outR);

private:
    struct Voice
    {
        bool active = false;
        bool gate = false;
        bool releasing = false;
        int note = -1;
        uint64_t age = 0;
        double phase = 0.0; // wtp, 0..1024
        int releaseLeft = 0;
    };
    void rebuildTableIfNeeded();
    void buildTable(const int level[6], int form);

    Params params_;
    double sampleRate_ = 44100.0;
    std::array<Voice, kVoices> voices_{};
    uint64_t ageCounter_ = 0;

    // vox.c wavetable (param[1].mem) + source waves.
    float table_[1024] = {};
    float wave0_[1024] = {}; // fillpdwave reach 1.05
    float wave7_[1024] = {}; // fillpdwave reach 10
    bool wavesBuilt_ = false;
    int cachedLevel_[6] = {-1, -1, -1, -1, -1, -1};
    int cachedForm_ = -1;
    bristolblo::BloTables blo_;

    // vibrachorus.c state (single global instance, postops).
    static constexpr int kHistSize = 4096; // HISTSIZE
    static constexpr int kTabSize = 720;   // TABSIZE
    int history_[kHistSize] = {};
    float vibraTable_[kTabSize] = {};
    bool vibraTableBuilt_ = false;
    float freq1_ = 0.0f;
    int histin_ = 0;
    float histout_ = 0.0f;
    float scanp_ = 0.0f;
    float scanr_ = 0.0f;
};
