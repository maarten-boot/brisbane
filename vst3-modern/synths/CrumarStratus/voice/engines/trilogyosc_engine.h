/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// trilogyosc_engine.h - Bristol Trilogy/Stratus divider oscillator
// (bristol/trilogyosc.c, palette algo 33) port, header-only.
// Used by the Stratus organ and string sections (sound[0] and
// sound[2] of bristolTrilogyODCInit).
//
// Params (trilogyosc.c param()): 0..3 = 16'/8'/4'/2' harmonic
// gains, 4 = waveform (buildTrilogySound into wave[0]: PD cosine
// above 0.5, fillsquarewave below), 5 = phase separation
// (value^3*3, multiplied by voice->detune which is 0 unless the
// Bristol detune NRP is set - no Stratus panel control sets it),
// 6 = modulation depth (value^3*3), 7 = waveform selector
// (0 = wave[0] built, 1 = wave[1] BLO ramp), 8 = semitone steps,
// 9 = tune (+-1 semitone), 11 = square gain (rebuilds wave[0],
// same build as param 4; the gain itself is not read in operate),
// 12 = subharmonic (32') gain.
//
// Operate (verbatim structure): ten genWave passes - the four
// harmonics straight (16'->out1, 8'->out2, 4'->out2, 2'->out1),
// the four harmonics again with LFO PWM input and detune offsets
// (16'->out2, 8'->out1, 4'->out1, 2'->out2), and the subharmonic
// from wave[1] into both outputs. Sweeps 2,4,8,16,1; phase step
// ib*0.5*tune + modbuf*inv. Sync input is zerobuf in the ODC
// wiring, so no sync resets occur. Tables are Bristol internal
// +-12; outputs divided by 24 like the other ported DCOs.
// BLO tables (blo.flags on by default) from blo_tables.h.
#pragma once
#include <cmath>
#include "BjWrap.h" // Brisbane G18: bounded phase wrap
#include <cstring>
#include "blo_tables.h"

namespace trilogyosc {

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

    // param 0..3 harmonic gains (16,8,4,2 ft)
    void setHarmonics(float g16, float g8, float g4, float g2)
    {
        p_[0] = g16;
        p_[1] = g8;
        p_[2] = g4;
        p_[3] = g2;
    }
    // param 4 waveform: rebuilds wave[0] (buildTrilogySound)
    void setWaveform(float v)
    {
        if (v == p_[4])
        {
            return;
        }
        p_[4] = v;
        rebuild();
    }
    // param 5 phase separation, param 6 modulation depth:
    // stored value^3*3 exactly as trilogyosc.c param()
    void setPhaseSep(float v) { p_[5] = v * v * v * 3.0f; }
    void setModDepth(float v) { p_[6] = v * v * v * 3.0f; }
    // param 7 selector: int_val = value == 0 ? 0 : 1
    void setSelector(float v) { selector_ = (v == 0.0f) ? 0 : 1; }
    // param 8 semitone steps (note_diff^value, value already int)
    void setSemitone(int steps) { p_[8] = (float) std::pow(std::pow(2.0, 1.0 / 12.0), (double) steps); }
    // param 9 tune +-1 semitone
    void setTune(float v)
    {
        const double nd = std::pow(2.0, 1.0 / 12.0);
        const double tune = (v - 0.5) * 2.0;
        const double notes = tune > 0 ? nd : 1.0 / nd;
        p_[9] = (float) (tune > 0 ? 1.0 + (notes - 1) * tune : 1.0 - (1 - notes) * -tune);
    }
    // param 11 square gain: stored + rebuild (gain not read later)
    void setSquareGain(float v)
    {
        if (v == p_[11])
        {
            return;
        }
        p_[11] = v;
        rebuild();
    }
    // param 12 subharmonic gain
    void setSub(float v) { p_[12] = v; }
    // voice->detune (0 by default in Bristol; see header note)
    void setDetune(float d) { detune_ = d; }
    void noteOn()
    {
        wtppw1_ = wtppw2_ = wtppw3_ = wtppw4_ = wtppw5_ = 0;
        wtppw11_ = wtppw12_ = wtppw13_ = wtppw14_ = wtppw15_ = 0;
    }

    // pitch: normalized (0.5=A440); pwmMod: LFO buffer (lfobuf,
    // triangle +-1 in the ODC wiring) or nullptr; out1/out2 are
    // the two spatial outputs, written (not accumulated).
    void render(const float* pitch, const float* trigger, const float* pwmMod, float* out1, float* out2, int frames)
    {
        ensureBuffers(frames);
        static const float sweeps[5] = {2, 4, 8, 16, 1};
        for (int i = 0; i < frames; ++i)
        {
            const double note = (pitch[i] - 0.5) * 120.0 + 69.0;
            ib_[i] = (float) (1024.0 * 440.0 * std::pow(2.0, (note - 69.0) / 12.0) / sampleRate_);
            out1[i] = 0.0f;
            out2[i] = 0.0f;
            if (trigger && trigger[i] > 0.5f && prevTrig_ <= 0.5f)
            {
                noteOn();
            }
            if (trigger)
            {
                prevTrig_ = trigger[i];
            }
        }
        const float* wave = selector_ ? ramp_ : wave0_;
        const float transp = p_[8] * p_[9];
        const float* zero = nullptr;
        // Straight harmonics (modbuf zerobuf, inv 0)
        wtppw11_ = genWave(out1, zero, wave, p_[0], sweeps[0] * transp, wtppw11_, frames, 0.0f);
        wtppw12_ = genWave(out2, zero, wave, p_[1], sweeps[1] * transp, wtppw12_, frames, 0.0f);
        wtppw13_ = genWave(out2, zero, wave, p_[2], sweeps[2] * transp, wtppw13_, frames, 0.0f);
        wtppw14_ = genWave(out1, zero, wave, p_[3], sweeps[3] * transp, wtppw14_, frames, 0.0f);
        // PWM harmonics (modbuf lfobuf, detune offsets, inv coefs)
        wtppw1_ = genWave(out2, pwmMod, wave, p_[0], sweeps[0] * transp - 0.11f * detune_ * p_[5], wtppw1_, frames,
                          0.195f * p_[6]);
        wtppw2_ = genWave(out1, pwmMod, wave, p_[1], sweeps[1] * transp + 0.13f * detune_ * p_[5], wtppw2_, frames,
                          -0.19f * p_[6]);
        wtppw3_ = genWave(out1, pwmMod, wave, p_[2], sweeps[2] * transp - 0.5f * detune_ * p_[5], wtppw3_, frames,
                          0.18f * p_[6]);
        wtppw4_ = genWave(out2, pwmMod, wave, p_[3], sweeps[3] * transp + 0.7f * detune_ * p_[5], wtppw4_, frames,
                          -0.21f * p_[6]);
        // Subharmonic from wave[1] (BLO ramp) into both outputs
        wtppw5_ = genWave(out1, zero, ramp_, p_[12], sweeps[4] * transp, wtppw5_, frames, 0.0f);
        wtppw15_ = genWave(out2, zero, ramp_, p_[12], sweeps[4] * transp, wtppw15_, frames, 0.0f);
        for (int i = 0; i < frames; ++i)
        {
            out1[i] /= 24.0f;
            out2[i] /= 24.0f;
        }
    }

private:
    // genWave verbatim (sync buffer is zerobuf in this wiring, so
    // the lsv/sb sync branch never fires and is omitted).
    float genWave(float* ob, const float* modbuf, const float* wt1, float gain, float tune, float wtp, int count,
                  float inv)
    {
        if (gain == 0.0f)
        {
            return wtp;
        }
        wtp = bjWrap(wtp, 1024.0f); // G18: bounded
        for (int i = 0; i < count; ++i)
        {
            const float frac = wtp - (float) (int) wtp;
            if ((int) wtp == 1023)
            {
                ob[i] += (wt1[0] * frac + wt1[(int) wtp] * (1.0f - frac)) * gain;
            }
            else
            {
                ob[i] += (wt1[(int) wtp + 1] * frac + wt1[(int) wtp] * (1.0f - frac)) * gain;
            }
            wtp += ib_[i] * 0.5f * tune + (modbuf ? modbuf[i] : 0.0f) * inv;
            wtp = bjWrap(wtp, 1024.0f); // G18: bounded
        }
        return wtp;
    }
    void buildTables()
    {
        // wave[1] = BLO ramp (fillWave type 1)
        std::memcpy(ramp_, blo_.ramp(), sizeof(ramp_));
    }
    // buildTrilogySound: wave[0] from param 4
    void rebuild()
    {
        if (p_[4] > 0.5f)
        {
            fillPDcos(wave0_, 1024, 1.0f - (p_[4] - 0.5f) * 2.0f);
        }
        else
        {
            fillsquarewave(wave0_, 1024, p_[4] * 2.0f);
        }
    }
    static void fillsquarewave(float* mem, int count, float reach)
    {
        if (reach < 0.025f)
        {
            reach = 0.025f;
        }
        const int newcount = (int) (reach * count);
        reach = 2.0f / (float) newcount;
        float increment = 0.0f;
        int i;
        for (i = 0; i < newcount; ++i)
        {
            mem[i] = std::cos(3.141592653589793f * (increment += reach)) * 12.0f;
        }
        for (; i < count; ++i)
        {
            mem[i] = 12.0f;
        }
    }
    static void fillPDcos(float* mem, int count, float compress)
    {
        float j = 0;
        int comp = (int) (compress * count / 4);
        if (comp < 1)
        {
            comp = 1;
        }
        const float inc1 = 3.141592653589793f / (2.0f * comp);
        const float inc2 = 3.141592653589793f / (float) (count - 2 * comp);
        for (int i = 0; i < count; ++i)
        {
            *mem++ = std::cos(j) * 12.0f;
            j += (i < comp * 2) ? inc1 : inc2;
        }
    }

    bristolblo::BloTables blo_;
    float ramp_[1024], wave0_[1024];
    // reset() defaults: harm 1/.2/.2/1, wave 1, phase .5, mod 1,
    // selector 0, semi 1, tune 1, square 0, sub 0
    float p_[13] = {1.0f, 0.2f, 0.2f, 1.0f, 1.0f, 0.5f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f};
    int selector_ = 0;
    float detune_ = 0.0f;
    float wtppw1_ = 0, wtppw2_ = 0, wtppw3_ = 0, wtppw4_ = 0, wtppw5_ = 0;
    float wtppw11_ = 0, wtppw12_ = 0, wtppw13_ = 0, wtppw14_ = 0, wtppw15_ = 0;
    float prevTrig_ = 0;
    double sampleRate_ = 44100.0;
    struct Buf
    {
        float* p = nullptr;
        int n = 0;
        float* get(int f)
        {
            if (n < f)
            {
                delete[] p;
                p = new float[f];
                n = f;
            }
            return p;
        }
    };
    Buf ibBuf_;
    float* ib_ = nullptr;

public:
    void ensureBuffers(int frames) { ib_ = ibBuf_.get(frames); }
};

} // namespace trilogyosc
