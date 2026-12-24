/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <array>
#include <cstdint>
#include <vector>
#include "../engines/dx_engine.h"
#include "rhodes_programmes.h"

// Bristol - Rhodes Stage 73 voice core.
// Port of Bristol 0.60.11 bristol/bristoldx.c bristolRhodesInit:
// 6 DX operators (algo 9, dxop.c) + dimensionD chorus effect[0],
// operate = DXalgoN, postops = DXalgoNpostops (left/right * 8).
// The panel (brightonRhodes.c) is a programme selector: 8 buttons
// load memory/rhodes/rhodes1000..1007.mem (DX memories, forced)
// and dispatch every operator parameter to the engine; all 8
// select DX algorithm 3 (op0+op1 -> op2 carrier, op3+op4 -> op5
// carrier, carriers panned by mix[2].pan / mix[5].pan). This
// voice implements algorithm 3 exactly as DXalgoN case 3, with
// dxOpOne input mixing: ib = noteStep (or lfobuf for non-key
// ops) + modulatorSum * igain, igain = mem[op*20+0] * 4, times
// contcontroller[1] when the operator's IGC flag (mem+11) is set.
// Operator fields per rhodesProgramme dispatch order:
//   +0 igain, +1 tune, +2 transpose (raw int), +3 gain,
//   +4 key flag (0 = DX_KEY set), +5 attack, +6 decay,
//   +7 sustain, +8 release, +9 velocity tracking, +10 pan,
//   +11 IGC flag, +12 L1, +13 attack2, +14 L2, +15 param12
//   (dxop.c has no case 12: ignored, as in Bristol).
// Values > 1 in the .mem files (1.01) are clamped to 1 by
// Bristol's midiSystem adjusted-value clamp; the ported DX
// operator setters clamp the same way.
// Chorus: dimensionD.c operate verbatim (stereo, internal sine
// scan), input = leftbuf only (audioEngine.c effect routing),
// params set directly as float_val by DXGlobalController
// controller 123 (bypassing dimensionD param() conversion):
// speed = d8, depth = d9, scan = d10, gain = d11 in panel
// order; the Mods Chorus knob sends speed and gain together.
// Bass knob = MIDI CC1 (rhodesBoost -> bristolMidiControl
// controller 1, value>>7): contcontroller[1], initial 0.5
// (audiothread.c). Volume knob = 126/102 mix[0].vol; programme
// load also sends volume full (C_RANGE_MIN_1).
// Output normalisation (platform scaling): Bristol internal
// carrier peak ~1 per carrier in ported units, postops *8,
// chorus dry*(1.5-gain)+wet*gain with feedback; divided by
// 16 here so a full programme note peaks below full scale
// (measured peak ~0.68 in audit; /8 peaked at 1.36).
// Carrier transpose in most programmes is 1 (0.5x), so
// programme 1 sounds an octave below the played note, as
// in Bristol (DX transpose table in dxop.c).
class RhodesVoice
{
public:
    static constexpr int kDevices = 16; // panel devices 0..15
    static constexpr int kVoices = 32;  // polyphonic (BRISTOL_VOICECOUNT)

    struct Params
    {
        // Startup panel (brightonRhodes.c rhodesConfigure):
        // programme 0 selected, Opts chorus knobs 0.1/0.1/0.1/0.5,
        // Bass 0.5 = initial contcontroller[1], Volume 1 =
        // programme load sends full volume, panel switch 0,
        // Chorus knob 0 (never set at startup in Bristol).
        float d[kDevices] = {1,    0,    0,    0,    0, 0, 0, 0, // programme 1..8 buttons
                             0.1f, 0.1f, 0.1f, 0.5f,             // chorus speed/depth/scan/gain
                             0.5f, 1.0f, 0.0f, 0.0f};            // Bass, Volume, switch, Chorus
        float bendSemis = 0.0f;
        // Stateful engine programme/volume: programme load
        // sends volume full without moving the Volume knob;
        // the knob dispatch writes engine volume. Last
        // programme button switched on wins (radio dispatch;
        // switching a button off loads nothing).
        int engineProgramme = 0;
        float engineVolume = 1.0f;
        float cc1 = 0.5f; // contcontroller[1] (Bass knob / host CC1)
    };

    void setSampleRate(double sr);
    void update(const Params& p) { params_ = p; }
    void noteOn(int note, float velocity);
    void noteOff(int note);
    void allNotesOff(bool soundOff);
    bool isActive() const;
    void render(int frames, float* outL, float* outR);
    int programme() const;

private:
    struct Voice
    {
        bool active = false;
        bool gate = false;
        int note = -1;
        float velocity = 0.0f;
        uint64_t age = 0;
        dxop::DxOperator op[6];
    };
    void applyProgramme(Voice& v, int prog) const;
    void renderVoice(Voice& v, int frames, float* left, float* right);

    Params params_;
    double sampleRate_ = 44100.0;
    std::array<Voice, kVoices> voices_{};
    uint64_t ageCounter_ = 0;
    int appliedProgramme_ = -1;

    std::vector<float> pitchBuf_, trigBuf_, gateBuf_;
    std::vector<float> bufA_, bufB_, bufC_, bufD_, modBuf_;
    std::vector<float> mixL_, mixR_;

    // dimensionD chorus state (single global effect instance).
    static constexpr int kHistSize = 4096; // HISTSIZE vibrachorus.h
    float history_[kHistSize] = {};
    float sinewave_[1024] = {};
    bool sineBuilt_ = false;
    int histin_ = 0;
    float histout_ = 0.0f, scanr_ = 0.0f, scanp_ = 0.0f;
    float cg_ = 0.0f, dir_ = 0.0f;
};
