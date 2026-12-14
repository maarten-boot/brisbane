#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>
#include "../engines/dx_engine.h"
#include "dx_programmes.h"

// Bristol - Yamaha DX7 voice core.
// Port of Bristol 0.60.11 bristol/bristoldx.c bristolDXInit:
// 6 DX operators (algo 9, dxop.c), operate = DXalgoN (all 24
// algorithm routings, cases 0..23 with Bristol's shared cases
// 2=19=20, 4=11, 7=18, 21=22), postops = DXalgoNpostops
// (left/right * 8), param = DXGlobalController.
// Panel devices (brightonDX.c memory order, 149 active):
// per operator o (base o*20): +0 input gain (126/o*10:
// igain = value*4), +1 tune (+/-7 st), +2 transpose (raw
// 0..5), +3 output gain, +4 LFO button (126/o*10+1: value
// != 0 clears DX_KEY, operator runs at lfobuf step
// 0.001 + contcontroller[1]/2 instead of the note step),
// +5 attack, +6 decay, +7 sustain, +8 release, +9 touch
// (velocity tracking amount), +10 pan (126/o*10+2),
// +11 IGC button (126/o*10+3: igain *= contcontroller[1]),
// +12 OGC button (dxop param 8: gain *= contcontroller[1]),
// +13 L1, +14 attack2, +15 L2, +16..18 spares (type -1,
// never dispatched), +19 OP picture. Then 120..143 algorithm
// selector buttons (dxAlgo radio: bristolMidiSendMsg
// 126/101/algo; engine mixflags = algo), 144 pitch range
// (126/99: midi_pitch = value*24 semitones), 145 glide
// (126/100: glide = value^2 * glidemax, 5 s), 146 volume
// (126/102: mix[0].vol), 147 tune button (dxTune: all tune
// knobs to 0.5), 148 algorithm picture (dxAlgo sets its
// bitmap). Defaults = dx0.mem, the programme dxConfigure
// loads at startup (algorithm 22, volume 0.0999, sounding).
// Algorithm state follows Bristol: selecting a button sets
// the algorithm; no selector on (button toggled off, dxAlgo
// returns on v == 0) leaves the engine algorithm unchanged.
// Factory programmes each set exactly one selector.
// dxOpOne input mixing: ib = noteStep (or lfobuf) +
// inputBuffer * igain; ported operator output is Bristol
// /1152, so the step-unit mod input is input * 1152 * igain.
// Operator output accumulates into its output buffer
// (dxop operate ob +=), exactly as the DXalgoN routings use.
// Bristol quirk, as shipped: algorithm 13 merges op4buf,
// which no operator writes in that case (stale buffer;
// silence from a fresh start), and algorithm 14 merges
// op4buf into the left channel only. Buffers are zeroed per
// voice render here, so 13 is silent and 14 is right-only,
// matching a fresh Bristol; the stale-buffer drone after
// switching algorithms in Bristol is not reproduced.
// Output normalisation (platform scaling): postops *8 with
// /16 total, so a carrier peaks at volume * pan / 2
// (measured factory peak 1.30 at /8, 0.65 at /16).
// 32-voice polyphonic (BRISTOL_VOICECOUNT), stereo.
class DxVoice
{
public:
    static constexpr int kDevices = 149;
    static constexpr int kVoices = 32;

    struct Params
    {
        float d[kDevices];
        float bendSemis = 0.0f; // wheel * d144 * 24 (processor)
        float cc1 = 0.5f;       // contcontroller[1] init
        Params() { std::memcpy(d, kDxProgrammes[0], sizeof(d)); }
    };

    void setSampleRate(double sr);
    void update(const Params& p);
    void noteOn(int note, float velocity);
    void noteOff(int note);
    void allNotesOff(bool soundOff);
    bool isActive() const;
    void render(int frames, float* outL, float* outR);
    int algorithm() const { return algo_; }

private:
    struct Voice
    {
        bool active = false;
        bool gate = false;
        int note = -1;
        float velocity = 0.0f;
        uint64_t age = 0;
        float pitchSemis = 69.0f; // glide current pitch
        float glideStep = 0.0f;   // semis per sample
        dxop::DxOperator op[6];
    };
    void applyParams(Voice& v) const;
    void renderVoice(Voice& v, int frames, float* left, float* right);

    Params params_;
    float applied_[kDevices] = {};
    bool appliedValid_ = false;
    int algo_ = 22; // dx0.mem selector
    double sampleRate_ = 44100.0;
    std::array<Voice, kVoices> voices_{};
    uint64_t ageCounter_ = 0;
    int lastNote_ = -1;

    std::vector<float> pitchBuf_, buf_[5], tmpBuf_, modBuf_;
};
