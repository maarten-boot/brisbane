/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// poly800_voice.h — Bristol - Korg Poly-800 voice core.
//
// Ports the Bristol Poly-800 engine (bristol/bristolpoly800.c:
// poly800Controller + poly800Preops + operateOnePoly800 +
// poly800PostOps, brighton/brightonPoly800.c poly800Range table)
// as 8 voices (poly800App resources voices=8; DCO Mode Double
// halves voicecount to 4 and enables DCO2, single mode is DCO1
// only — operateOnePoly800 verbatim). Operators: 2x NRO DCO
// (algo 35), filter (algo 3, type 4, mod 1, gain 1, LP from
// poly800Init), noise, 3x ENV5S DEG (algo 34), DCA, sine LFO
// (algo 16 io[4], unipolar (sine+1)*delay-gain-ramp), dimensionD
// chorus (effect[0] algo 12, global/stereo in the processor).
// Filter is shared (postops, highest key) unless Env Trigger
// (param 46) selects FILTMULTI per-voice filter. LFO is single
// unless param 85 selects LFOMULTI per-voice LFO/noise.
// ACTIVE_DEVS = 89 (params 11..88 are the 64 real parameters;
// the rest are withdrawn dummies in locations[121]).
// Defaults = factory memory poly80011.mem (algo "poly800",
// loaded by poly800Configure bank 1 location 1).
//
// Deviations (documented): levels normalised to port scale like
// the other Bristol ports (NRO ls/12, env without *12, filter mod
// rebuilt *12); operateOnePoly800's per-voice outbuf bufmerge
// (outbuf = outbuf*7 + outbuf, i.e. x8 compounding per voice) is
// not reproduced — voices sum plainly; param 38 global detune
// drives the NRO tendency detune (0,3)/(1,3) but not Bristol's
// NRP random detune (value/50 scaling is unusable as written);
// DCO2 PWM depth (param 37) is inert exactly as in Bristol (the
// pwmbuf recompute happens after DCO2 operates).
#pragma once

#include "voice_common.h"
#include "../engines/nro_engine.h"
#include "../engines/env5_engine.h"
#include "../engines/filter_engine.h"
#include "../engines/lfo_engine.h"
#include "../engines/noise_engine.h"
#include <array>

namespace poly800 {

struct ParamDef
{
    int index;
    const char* id;
    const char* name;
};
// The 64 real parameters (brightonPoly800.c locations + DE
// entries from the file header comment), in index order.
inline constexpr ParamDef kParamDefs[] = {
    {11, "dco1Octave", "DCO1 Octave"},
    {12, "dco1Wave", "DCO1 Wave"},
    {13, "dco1_16", "DCO1 16'"},
    {14, "dco1_8", "DCO1 8'"},
    {15, "dco1_4", "DCO1 4'"},
    {16, "dco1_2", "DCO1 2'"},
    {17, "dco1Level", "DCO1 Level"},
    {18, "dcoMode", "DCO Mode (Double)"},
    {21, "dco2Octave", "DCO2 Octave"},
    {22, "dco2Wave", "DCO2 Wave"},
    {23, "dco2_16", "DCO2 16'"},
    {24, "dco2_8", "DCO2 8'"},
    {25, "dco2_4", "DCO2 4'"},
    {26, "dco2_2", "DCO2 2'"},
    {27, "dco2Level", "DCO2 Level"},
    {28, "dco2Sync", "DCO2 Sync"},
    {31, "dco2Interval", "DCO2 Interval"},
    {32, "dco2Detune", "DCO2 Detune"},
    {33, "noise", "Noise"},
    {34, "dco1Pw", "DCO1 PW"},
    {35, "dco1Pwm", "DCO1 PWM"},
    {36, "dco2Pw", "DCO2 PW"},
    {37, "dco2Pwm", "DCO2 PWM"},
    {38, "globalDetune", "Global Detune"},
    {41, "vcfCutoff", "VCF Cutoff"},
    {42, "vcfResonance", "VCF Resonance"},
    {43, "vcfKbd", "VCF KBD Track"},
    {44, "vcfEnvPolarity", "VCF Env Polarity"},
    {45, "vcfEnvAmount", "VCF Env Amount"},
    {46, "vcfEnvTrigger", "VCF Env Trigger (Multi)"},
    {47, "chorusAmount", "Chorus Amount"},
    {48, "chorusOnOff", "Chorus On/Off"},
    {51, "deg1Attack", "DEG1 Attack"},
    {52, "deg1Decay", "DEG1 Decay"},
    {53, "deg1Break", "DEG1 Break"},
    {54, "deg1Slope", "DEG1 Slope"},
    {55, "deg1Sustain", "DEG1 Sustain"},
    {56, "deg1Release", "DEG1 Release"},
    {57, "envVelocity", "Env Velocity"},
    {58, "chorusSpeed", "Chorus Speed"},
    {61, "deg2Attack", "DEG2 Attack"},
    {62, "deg2Decay", "DEG2 Decay"},
    {63, "deg2Break", "DEG2 Break"},
    {64, "deg2Slope", "DEG2 Slope"},
    {65, "deg2Sustain", "DEG2 Sustain"},
    {66, "deg2Release", "DEG2 Release"},
    {67, "glide", "Glide"},
    {68, "chorusDepth", "Chorus Depth"},
    {71, "deg3Attack", "DEG3 Attack"},
    {72, "deg3Decay", "DEG3 Decay"},
    {73, "deg3Break", "DEG3 Break"},
    {74, "deg3Slope", "DEG3 Slope"},
    {75, "deg3Sustain", "DEG3 Sustain"},
    {76, "deg3Release", "DEG3 Release"},
    {77, "deg3Velocity", "DEG3 Velocity"},
    {78, "chorusScan", "Chorus Scan"},
    {81, "lfoFreq", "LFO Freq"},
    {82, "lfoDelay", "LFO Delay"},
    {83, "lfoDco", "LFO DCO"},
    {84, "lfoVcf", "LFO VCF"},
    {85, "lfoMulti", "LFO Multi"},
    {86, "midiChannel", "MIDI Channel"},
    {87, "progEnable", "Prog Enable"},
    {88, "omni", "Omni On/Off"},
};
inline constexpr int kNumParamDefs = (int) (sizeof(kParamDefs) / sizeof(kParamDefs[0]));

// poly80011.mem devices 0..88, decoded verbatim.
inline constexpr float kDefaultParams[89] = {
    0, 0,           0,           0,           0,           0,           0,           0,           0,           0,
    0, 0.5f,        0.19166662f, 0.22337271f, 0.63558537f, 0.40328398f, 0.83633459f, 0.62773448f, 1.0f,        0,
    0, 0.5f,        0.60695261f, 0.94755745f, 0.36002979f, 0.63495380f, 1.0f,        0.25631911f, 0,           0,
    0, 0.0f,        0.09315166f, 0.0f,        0.51184571f, 0.0f,        0.49556449f, 0.53930402f, 0.13668586f, 0,
    0, 0.16748075f, 0.10982463f, 0.0f,        1.0f,        0.47291821f, 1.0f,        0.42963064f, 0.59644169f, 0,
    0, 0.0f,        0.21428572f, 0.55203027f, 0.52580982f, 0.25405970f, 0.21428572f, 0.0f,        0.10414237f, 0,
    0, 0.0f,        0.09919417f, 0.24009556f, 0.21428572f, 0.54237694f, 0.12995222f, 0.0f,        0.71348894f, 0,
    0, 0.43474272f, 0.52012759f, 0.44147635f, 0.67134166f, 0.10146769f, 0.20293227f, 0.0f,        0.15955092f, 0,
    0, 0.87870276f, 0.11598808f, 0.0f,        0.0f,        0.0f,        0.0f,        0.0f,        0.0f,
};

struct Params
{
    float p[89];
    float volume = 0.822646f; // Mods MasterVolume (poly800Configure)
    float tune = 0.5f;        // Mods Tune
    float bendSteps = 2.0f;   // Mods bend slider 0..11 (configure 2)
    Params()
    {
        for (int i = 0; i < 89; ++i)
        {
            p[i] = kDefaultParams[i];
        }
    }
    // Stepped value as poly800EntryPot computes it (decimal, rezeroed).
    int stepped(int index, float mn, float mx) const
    {
        int decimal = (int) (0.5f + mn + (p[index] + 0.00001f) * (mx - mn));
        return decimal - (int) mn;
    }
    bool doubleMode() const { return stepped(18, 1, 2) != 0; }
    bool syncOn() const { return stepped(28, 0, 1) != 0; }
    bool filtMulti() const { return stepped(46, 1, 2) != 0; }
    bool lfoMulti() const { return stepped(85, 0, 1) != 0; }
};

class Engine
{
public:
    void setSampleRate(double sr);
    void noteOn(int note, float velocity, bool doubleMode);
    void noteOff(int note);
    void allNotesOff(bool soundOff);
    // Mono out overwritten. bendSemis from pitch wheel/joystick,
    // modWheel = contcontroller[1] (0.5 centre default).
    void render(const Params& params, float bendSemis, float modWheel, float* out, int frames);
    int activeCount() const;
    int gatedCount() const;
    bool voiceActive(int i) const { return voices_[i].active; }
    int voiceNote(int i) const { return voices_[i].note; }

private:
    struct Voice
    {
        nro::Nro dco1, dco2;
        env5::Env5 deg1, deg2, deg3;
        bristolfilter::Filter filter;
        lfo::Lfo lfo;
        noise::Noise noise;
        int note = -1;
        bool gate = false, active = false;
        bool keyOn = false, reOn = false, keyOff = false;
        float velocity = 1.0f;
        double currentFreq = 0.0;
        int age = 0;
        float lfoDelayLeft = 0.0f, lfoGain = 0.0f;
    };
    std::array<Voice, 8> voices_;
    // Global (single LFO / shared filter) state.
    lfo::Lfo globalLfo_;
    noise::Noise globalNoise_;
    env5::Env5 sharedDeg3_;
    bristolfilter::Filter sharedFilter_;
    float globalLfoDelayLeft_ = 0.0f, globalLfoGain_ = 0.0f;
    bool sharedKeyOn_ = false, sharedKeyOff_ = false;
    int sharedNote_ = 60;
    int ageCounter_ = 0;
    double sampleRate_ = 44100.0;
    bristolvoice::Scratch freq_, freq2_, osc_, sync_, env_, outbuf_;
    bristolvoice::Scratch lfoBuf_, noiseBuf_, scratch_, filt_, pwmBuf_;
    bristolvoice::Scratch trig_;
};

} // namespace poly800
