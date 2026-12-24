/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// trilogy_voice.h - Crumar Trilogy voice core: port of Bristol
// bristol/bristoltrilogy.c (operateOneTrilogyVoice synth section +
// operateOneTrilogyODCVoice organ/string divider section +
// operateTrilogyPreops / operateTrilogyODCPreops LFO +
// trilogyGlobalController) over the ported Bristol operator
// engines: algo 30 bit1osc DCO x2, algo 1 ADSR, algo 3 filter,
// algo 2 amplifier, algo 16 LFO (synth, 6 voices as stratusInit
// sets), and algo 33 trilogyosc x2 + algo 1 ADSR x2 + amp + LFO
// (ODC, BRISTOL_VOICECOUNT 32 voices). Dispatch/routines are
// brightonStratus.c stratusInit/stratusCallback/stratusModCallback
// (shared with Stratus, panel brightonTrilogy.c).
//
// Params are the 70 active panel devices in memory order
// (DEVICE_COUNT 87, ACTIVE_DEVS 70, MEM_START 70): main panel
// 0..34, withdrawn dummies 35..46 (inert, dispatch 126/101),
// options shadows 47..65 (real controls on Options panel),
// synth envelope shadows 66..69 (real sliders on Mods panel).
// Defaults = trilogy11.mem (initmem 11 in stratusInit), the
// factory slot stratusConfigure loads at startup.
//
// Scaling: ported engines are normalised (Bristol internal +-12,
// DCO/trilogyosc output /24, ADSR peak 11/12). The chain below
// rebuilds Bristol-scale buffers (osc*24, env*12) and applies
// Bristol's own merge gains verbatim (osc merge 16/24 alternate,
// env2filter, lfoRoute gains, mixorgan*6 / mixstring*2.8 /
// mixsynth*1.5, mastervolume=value*128, pan/space merges), then
// one master trim (kTrim) into +-1. LFO buffer: Bristol lfobuf
// is (wave+1)*gainEnv via amp operator, i.e. 0..2*gain, and the
// freq/filter/amp merges use it as-is; reproduced here.
#pragma once
#include <array>
#include "BjWrap.h" // Brisbane G18: bounded phase wrap
#include <cmath>
#include <cstring>
#include <vector>
#include "voice_common.h"
#include "../engines/adsr_envelope_engine.h"
#include "../engines/amplifier_engine.h"
#include "../engines/bit1osc_engine.h"
#include "../engines/filter_engine.h"
#include "../engines/lfo_engine.h"
#include "../engines/blo_tables.h"

namespace trilogyvoice {

// ---- trilogyosc (algo 33) port, trilogyosc.c verbatim logic ----
// Params: 0..3 harmonic gains (sweeps 2,4,8,16), 4 waveform build
// (buildTrilogySound into wave[0]), 5 phase separation
// (value^3*3), 6 modulation depth (value^3*3), 7 waveform
// selector int (0=wave[0] built, 1=ramp BLO), 8 semitone steps,
// 9 tune +-1 semitone, 11 square gain (rebuild trigger only,
// value unused by buildTrilogySound - Bristol bug kept),
// 12 subharmonic gain (sweep 1, wave[1] ramp, both outputs).
// Operate: 4 harmonics to alternating outputs, then the same 4
// detuned (voice detune * param5) with PWM-buffer phase mod
// (inv coefficients), then subharmonic to both. Output /24.
class TrilogyOsc
{
public:
    TrilogyOsc()
    {
        buildTables();
        rebuild();
    }
    void setSampleRate(double sr)
    {
        if (sr > 0)
        {
            sampleRate_ = sr;
        }
    }
    void setHarmonic(int i, float v) { p_[i] = v; }
    void setWaveBuild(float v)
    {
        if (v != p_[4])
        {
            p_[4] = v;
            rebuild();
        }
    }
    void setPhaseSep(float v) { p_[5] = v * v * v * 3.0f; }
    void setModDepth(float v) { p_[6] = v * v * v * 3.0f; }
    void setWaveSel(float v) { p_[7] = (v == 0.0f ? 0.0f : 1.0f); }
    void setSemitone(int steps) { p_[8] = (float) std::pow(std::pow(2.0, 1.0 / 12.0), (double) steps); }
    void setTune(float v)
    {
        const double nd = std::pow(2.0, 1.0 / 12.0);
        const double tune = (v - 0.5) * 2.0;
        const double notes = tune > 0 ? nd : 1.0 / nd;
        p_[9] = (float) (tune > 0 ? 1.0 + (notes - 1) * tune : 1.0 - (1 - notes) * -tune);
    }
    void setSquareGain(float v)
    {
        if (v != p_[11])
        {
            p_[11] = v;
            rebuild();
        }
    }
    void setSub(float v) { p_[12] = v; }
    void noteOn()
    {
        for (auto& w : wtp_)
        {
            w = 0;
        }
    }

    // pitch normalized (0.5=A440); mod = lfobuf (Bristol PWM buf);
    // detune = voice detune (Bristol voice->detune, ~1 default
    // per-voice spread; here fixed 1.0, see README).
    void render(const float* pitch, const float* mod, float detune, float* out1, float* out2, int frames)
    {
        if ((int) ib_.size() < frames)
        {
            ib_.assign((size_t) frames, 0.0f);
        }
        for (int i = 0; i < frames; ++i)
        {
            const double note = (pitch[i] - 0.5) * 120.0 + 69.0;
            ib_[i] = (float) (1024.0 * 440.0 * std::pow(2.0, (note - 69.0) / 12.0) / sampleRate_);
            out1[i] = 0.0f;
            out2[i] = 0.0f;
        }
        const float* wave = p_[7] != 0.0f ? ramp_ : wave0_;
        const float transp = p_[8] * p_[9];
        static const float sweeps[5] = {2, 4, 8, 16, 1};
        // plain harmonics: out1,out2,out2,out1
        float* outs[4] = {out1, out2, out2, out1};
        for (int h = 0; h < 4; ++h)
        {
            wtp_[h] = genWave(outs[h], nullptr, wave, p_[h], sweeps[h] * transp, wtp_[h], frames, 0.0f);
        }
        // detuned/modulated harmonics: out2,out1,out1,out2
        float* outs2[4] = {out2, out1, out1, out2};
        static const float detC[4] = {-0.11f, 0.13f, -0.5f, 0.7f};
        static const float invC[4] = {0.195f, -0.19f, 0.18f, -0.21f};
        for (int h = 0; h < 4; ++h)
        {
            wtp_[4 + h] = genWave(outs2[h], mod, wave, p_[h], sweeps[h] * transp + detC[h] * detune * p_[5],
                                  wtp_[4 + h], frames, invC[h] * p_[6]);
        }
        wtp_[8] = genWave(out1, nullptr, ramp_, p_[12], sweeps[4] * transp, wtp_[8], frames, 0.0f);
        wtp_[9] = genWave(out2, nullptr, ramp_, p_[12], sweeps[4] * transp, wtp_[9], frames, 0.0f);
        for (int i = 0; i < frames; ++i)
        {
            out1[i] /= 24.0f;
            out2[i] /= 24.0f;
        }
    }

private:
    float genWave(float* ob, const float* modbuf, const float* wt, float gain, float tune, float wtp, int count,
                  float inv)
    {
        if (gain == 0.0f)
        {
            return wtp;
        }
        wtp = bjWrap(wtp, 1024.0f); // G18: bounded
        for (int i = 0; i < count; ++i)
        {
            const int idx = (int) wtp;
            const float frac = wtp - (float) idx;
            const int nxt = idx >= 1023 ? 0 : idx + 1;
            ob[i] += (wt[nxt] * frac + wt[idx] * (1.0f - frac)) * gain;
            wtp += ib_[i] * 0.5f * tune + (modbuf ? modbuf[i] * inv : 0.0f);
            wtp = bjWrap(wtp, 1024.0f); // G18: bounded
        }
        return wtp;
    }
    void buildTables()
    {
        static const bristolblo::BloTables blo;
        std::memcpy(ramp_, blo.ramp(), sizeof(ramp_));
    }
    // buildTrilogySound: wave[0] from param[4]
    void rebuild()
    {
        if (p_[4] > 0.5f)
        { // fillPDcos, compress = 1-(v-0.5)*2
            float compress = 1.0f - (p_[4] - 0.5f) * 2.0f;
            int comp = (int) (compress * 1024 / 4);
            if (comp < 1)
            {
                comp = 1;
            }
            const float inc1 = (float) M_PI / (2.0f * comp);
            const float inc2 = (float) M_PI / (float) (1024 - 2 * comp);
            float j = 0;
            for (int i = 0; i < 1024; ++i)
            {
                wave0_[i] = std::cos(j) * 12.0f;
                j += (i < comp * 2) ? inc1 : inc2;
            }
        }
        else
        { // fillsquarewave, reach = v*2
            float reach = p_[4] * 2.0f;
            if (reach < 0.025f)
            {
                reach = 0.025f;
            }
            const int newcount = (int) (reach * 1024);
            const float r = 2.0f / (float) newcount;
            float increment = 0.0f;
            int i = 0;
            for (; i < newcount && i < 1024; ++i)
            {
                wave0_[i] = std::cos((float) M_PI * (increment += r)) * 12.0f;
            }
            for (; i < 1024; ++i)
            {
                wave0_[i] = 12.0f;
            }
        }
    }
    float ramp_[1024] = {}, wave0_[1024] = {};
    float p_[13] = {1, 0.2f, 0.2f, 1, 1, 0.5f, 1, 0, 1, 1, 0, 0, 0};
    float wtp_[10] = {};
    double sampleRate_ = 44100.0;
    std::vector<float> ib_;
};

struct Params
{
    static constexpr int kDevices = 70;
    // trilogy11.mem verbatim (72-byte header algo "trilogy",
    // count 87, active 70, then 70 floats).
    float d[kDevices] = {1.0f,
                         0.09259259700775146f,
                         0.5185185074806213f,
                         1.0f,
                         0.7857142686843872f,
                         0.08853749930858612f,
                         0.8765411376953125f,
                         0.0f,
                         0.2692365050315857f,
                         0.10733311623334885f,
                         1.0f,
                         1.0f,
                         0.5f,
                         0.0f,
                         0.0f,
                         0.0f,
                         12.0f,
                         0.42589253187179565f,
                         0.5f,
                         1.0f,
                         0.0f,
                         0.7736061215400696f,
                         0.0f,
                         0.0f,
                         0.825488269329071f,
                         0.5843334794044495f,
                         0.046875f,
                         0.12444204837083817f,
                         0.8241103291511536f,
                         1.0f,
                         0.0f,
                         0.5258098244667053f,
                         0.13486699759960175f,
                         0.1697262078523636f,
                         0.7857142686843872f,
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
                         1.0f,
                         4.0f,
                         0.2142857164144516f,
                         0.44937968254089355f,
                         0.05551392585039139f,
                         0.3146269917488098f,
                         0.348487913608551f,
                         0.3692510426044464f,
                         0.0f,
                         0.2142857313156128f,
                         0.2378774881362915f,
                         0.05977994203567505f};
    float bendSemis = 0.0f;
    float modWheel = 0.0f;   // CC1 / joystick Y (contcontroller[1])
    float expression = 0.0f; // CC11 filter pedal (contcontroller[11])
};

class TrilogyVoice
{
public:
    void setSampleRate(double sr);
    void update(const Params& p) { params_ = p; }
    void noteOn(int note, float velocity);
    void noteOff(int note);
    void allNotesOff(bool soundOff);
    bool isActive() const;
    // Adds into outL/outR (zeroed by caller segment).
    void render(int frames, float* outL, float* outR);

private:
    struct SynthVoice
    {
        bool active = false, gate = false;
        int note = -1, index = 0;
        float velocity = 0.9f;
        double glideCur[2] = {440, 440}; // Hz, Bristol glideCurrent
        bool glideInit = false;
        bit1osc::Bit1Osc osc1, osc2;
        adsr::AdsrEnvelope env;
        bristolfilter::Filter filter;
        lfo::Lfo lfo; // multi-LFO mode
        float lfoGain = 0;
        double lfoDelayLeft = 0;
        bool keyOnPending = false;
    };
    struct OdcVoice
    {
        bool active = false, gate = false;
        int note = -1;
        float velocity = 0.9f;
        TrilogyOsc organ, string;
        adsr::AdsrEnvelope organEnv, stringEnv;
        bool keyOnPending = false;
    };
    void renderSynthVoice(SynthVoice& v, const float* lfoBuf, int frames, float* outL, float* outR);
    void renderOdcVoice(OdcVoice& v, const float* lfoBuf, int frames, float* outL, float* outR);
    // Global (single) LFOs: synth preops + ODC preops (sine).
    void renderGlobalLfos(int frames);
    float lfoWaveValue(int waveSel, float tri, float sqr, float ramp, float saw) const;

    Params params_;
    double sampleRate_ = 44100.0;
    std::array<SynthVoice, 6> synth_;
    std::array<OdcVoice, 32> odc_;
    int heldCount_ = 0;
    bool alternateA_ = true; // ALTERNATE_A/B flip state
    // global LFO state (operateTrilogyPreops / ODCPreops)
    lfo::Lfo gLfo_, gOdcLfo_;
    float gLfoGain_ = 0;
    double gLfoDelayLeft_ = 0;
    bool gKeyOnPending_ = false;
    bristolvoice::Scratch lfoBuf_, odcLfoBuf_, scratch_, pitchBuf_, gateBuf_, oscA_, oscB_, syncBuf_, envBuf_, modBuf_,
        filtBuf_, out1_, out2_;
};

} // namespace trilogyvoice
