/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <array>
#include <cstdint>
#include <vector>
#include "voice_common.h"
#include "../engines/adsr_envelope_engine.h"
#include "../engines/amplifier_engine.h"
#include "../engines/bit1osc_engine.h"
#include "../engines/filter_engine.h"
#include "../engines/lfo_engine.h"
#include "../engines/trilogyosc_engine.h"

// Bristol - Crumar Stratus voice core.
// Port of Bristol 0.60.11 bristol/bristoltrilogy.c: the Stratus is
// TWO Bristol engines driven by one Brighton panel
// (brightonStratus.c stratusInit):
//   * Synth section (bristolTrilogyInit, 6 voices): algo 30
//     bit1osc x2 -> mix (16/16, or 24/0 alternate) -> algo 3
//     filter -> algo 2 amp, algo 1 ADSR, algo 16 LFO (global
//     preops or per-voice MULTI), glide A/B/C/D, sync, trill,
//     alternate/legato, LFO routing osc/filter/amp crossfade.
//   * Organ/string divider section (bristolTrilogyODCInit, 32
//     voices = BRISTOL_VOICECOUNT default): algo 33 trilogyosc
//     organ + grooming ADSR, algo 33 string + grooming ADSR,
//     spatial pan/space merges, global triangle LFO into the
//     oscillators' PWM input (io[1] is triangle in lfo.c despite
//     the "sine" comment in operateTrilogyODCPreops).
// Panel dispatch (brightonStratus.c) is reproduced in update():
// every device 0..69 maps to the same controller/operator the
// panel sends, including the derived routines (stratusWaveform,
// stratusOscHarmonics, trilogyStringHarmonics, trilogyWaveform,
// stratusMod, stratusOrganEnv, stratusEnvelope, stratusFilter,
// stratusAlternate/stratusMono 1-v inversion, stratusMultiLFO).
// Init constants from stratusInit (organ/string osc + env setup,
// filter mod 8192 / tracking 16383 / type 4, synth env gain,
// osc 8' gains 8192) are applied where the panel memory does not
// override them.
// Scaling: ported oscs are Bristol/24, ported ADSR is Bristol/12;
// mod buses are rebuilt at Bristol scale (env*12 into filter,
// step-domain freqbuf for osc LFO/trill/glide). Master volume
// (value*128 in trilogyGlobalController) is normalised /128 at
// the output merges, so the Master knob is a 0..1 gain; relative
// synth/organ/string balance is Bristol's own.
// Bristol quirks kept faithful:
//   * VCF-Pedal (d7) + expression CC11: the pedal value added to
//     scratch is overwritten by the LFO bufmerge (rgain 0) in
//     operateOneTrilogyVoice, so it has no audible effect.
//   * Devices 35..46 are withdrawn dummies dispatching 126/101
//     (no global case): inert.
//   * Phase separation (organ/string mod param 5) is multiplied
//     by voice->detune, which is 0 without the Bristol detune
//     NRP (no panel control): inert; mod depth (param 6) works.
//   * Filter type d59: filter.c forces type 4 unless type 3
//     (or 0 under -lwf), reproduced by the ported filter engine.
class StratusVoice
{
public:
    static constexpr int kDevices = 70; // ACTIVE_DEVS
    static constexpr int kSynthVoices = 6;
    static constexpr int kOdcVoices = 32;

    struct Params
    {
        // Defaults = memory/stratus/stratus11.mem devices 0..69
        // (brightonStratus.c configure loads location 11).
        float d[kDevices] = {1.0f,
                             0.09259258955717087f,
                             0.5185185074806213f,
                             1.0f,
                             0.8700478076934814f,
                             0.10146769136190414f,
                             0.23558677732944489f,
                             0.0f,
                             0.36579781770706177f,
                             0.14063939452171326f,
                             1.0f,
                             2.0f,
                             0.5f,
                             0.0f,
                             12.0f,
                             0.0f,
                             12.0f,
                             0.5460521578788757f,
                             0.5f,
                             1.0f,
                             0.0f,
                             0.17451171576976776f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             1.0f,
                             0.0f,
                             0.5258098244667053f,
                             0.13486699759960175f,
                             0.1697262078523636f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.1950748860836029f,
                             0.5f,
                             0.30098456144332886f,
                             0.6332927346229553f,
                             0.4347427189350128f,
                             0.29861921072006226f,
                             1.0f,
                             0.5f,
                             0.5f,
                             0.5f,
                             0.0f,
                             0.0f,
                             4.0f,
                             0.25019025802612305f,
                             0.5391716957092285f,
                             0.2795430123806f,
                             0.2324145883321762f,
                             0.2142857164144516f,
                             0.2142857164144516f,
                             0.0f,
                             0.2142857313156128f,
                             0.2784916162490845f,
                             0.05977994203567505f};
        float bendSemis = 0.0f;
        float modwheel = 0.0f;   // contcontroller[1] (joystick Y / CC1)
        float expression = 0.0f; // contcontroller[11] (inert, see above)
    };

    void setSampleRate(double sr);
    void update(const Params& p) { params_ = p; }
    void noteOn(int note, float velocity);
    void noteOff(int note);
    void allNotesOff(bool soundOff);
    bool isActive() const;
    void render(int frames, float* outL, float* outR);

private:
    struct SynthVoice
    {
        bool active = false;
        bool gate = false;
        bool justStarted = false;
        int note = -1;
        float velocity = 0.9f;
        uint64_t age = 0;
        bit1osc::Bit1Osc osc1, osc2;
        adsr::AdsrEnvelope env;
        bristolfilter::Filter filter;
        amplifier::Amplifier amp;
        lfo::Lfo lfo;         // MULTI_LFO per-voice
        double lfoDelay = 0;  // samples remaining
        float lfoGainCur = 0; // fillLFOgainTable state
        float glideCur[2] = {0, 0};
    };
    struct OdcVoice
    {
        bool active = false;
        bool gate = false;
        bool justStarted = false;
        int note = -1;
        float velocity = 0.9f;
        uint64_t age = 0;
        trilogyosc::TrilogyOsc organOsc, stringOsc;
        adsr::AdsrEnvelope organEnv, stringEnv;
        amplifier::Amplifier amp;
    };

    // Derived globals from params (trilogyGlobalController +
    // panel dispatch routines), recomputed each render block.
    struct Derived
    {
        float master = 0; // d47 (value*128/128)
        float mixSynth = 0, mixOrgan = 0, mixString = 0;
        float panSynth = 0.5f, panOrgan = 0.5f, panString = 0.5f;
        float spaceOrgan = 0.5f, spaceString = 0.5f;
        float env2filter = 0;
        float routeO = 0, routeF = 0, routeA = 0;
        float lfoGain = 0, lfoSlope = 0;
        double lfoDelay = 0; // samples
        float glideDepth = 1;
        double glideRate = 0; // samples
        bool glideLegato = false;
        int glideDir = 0; // 0 A 1 B 2 C 3 D
        bool sync = false, trill = false;
        bool alternate = false, legato = false;
        bool multiLfo = false;
        int lfoShape = 0; // 0 tri 1 ramp 2 saw(dramp) 3 square
        bool filterPedal = false;
        bool touchSense = false; // TOUCH_SENSE flag (amp velocity)
        float gtuneSynth = 1, gtuneOdc = 1;
    };
    Derived derive() const;
    void renderSynthLfo(const Derived& g, int frames, float* scratch, float* lfobuf, double& delay, float& gainCur,
                        lfo::Lfo& lfo, bool resetEnv);
    float stepForNote(int note, float gtune) const;

    Params params_;
    double sampleRate_ = 44100.0;
    std::array<SynthVoice, kSynthVoices> synth_{};
    std::array<OdcVoice, kOdcVoices> odc_{};
    uint64_t ageCounter_ = 0;
    int synthHeld_ = 0;
    bool alternateA_ = false; // ALTERNATE_A/B flags
    float glideScaler_ = 1.0f;
    // Global LFOs (synth preops + ODC preops)
    lfo::Lfo globalLfo_, odcLfo_;
    double globalLfoDelay_ = 0;
    float globalLfoGainCur_ = 0;
    bool globalLfoResetPending_ = false;
    bristolvoice::Scratch scratch_, lfobuf_, gScratch_, gLfobuf_, odcLfobuf_, gateBuf_, trigBuf_, freqBuf_, pitchBuf_,
        oscA_, oscB_, syncBuf_, envBuf_, modBuf_, filtBuf_, ampBuf_, out1_, out2_;
};
