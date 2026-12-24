/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// bit1osc_engine.h - Bristol Bitone oscillator (bit1osc.c, palette
// algo 30) port, header-only. Both Bit One DCOs are
// initSoundAlgo(30) in bristolbitone.c. Semitone (param 8) and
// velocity PWM (param 10) setters added for the Bit One panel
// addresses 31/42 and 33/44.
//
// Params (bit1osc.c param()): 0..3 = 16'/8'/4'/2' harmonic gains,
// 4 = tri gain, 5 = ramp gain, 6 = pulse gain (stored *0.7),
// 7 = pulse width (value*1024), 8 = semitone steps, 9 = tune
// (+-1 semitone), 11 = square gain, 12 = sub (32') gain.
// Operate: five genPWM harmonics (sweeps 2,4,8,16,1; step =
// ib*0.25*(sweep*transp + detune)) plus the mixed tri/ramp/square
// wavetable (buildBitoneSound, sweeps*2) and a square sync-out
// table. Sync input zero crossings reset phase and flip the pulse
// sign (ssg), exactly as bit1osc.c.
// Levels: Bristol internal (+-12 tables); output divided by 24
// like the other ported DCOs. BLO tables (blo.flags on by
// default) from blo_tables.h; the sine fallback table is the
// phase-distortion fillPDwave(mem,1024,1.0) verbatim.
#pragma once
#include <cmath>
#include "BjWrap.h" // Brisbane G18: bounded phase wrap
#include <cstring>
#include "blo_tables.h"

namespace bit1osc {

class Bit1Osc
{
public:
    Bit1Osc()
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
    // gains[0..3]=16,8,4,2 ft; tri, ramp, pulse, square, sub
    void setGains(float g16, float g8, float g4, float g2, float tri, float ramp, float pulse, float square, float sub)
    {
        float ng[13] = {g16, g8, g4, g2, tri, ramp, pulse * 0.7f, p_[7], p_[8], p_[9], p_[10], square, sub};
        bool changed = false;
        for (int i = 0; i < 13; ++i)
        {
            if (ng[i] != p_[i])
            {
                changed = true;
            }
        }
        for (int i = 0; i < 13; ++i)
        {
            p_[i] = ng[i];
        }
        if (changed)
        {
            rebuild();
        }
    }
    void setPulseWidth(float v) { p_[7] = v * 1024.0f; }
    void setTune(float v) // param 9, +-1 semitone
    {
        const double nd = std::pow(2.0, 1.0 / 12.0);
        const double tune = (v - 0.5) * 2.0;
        const double notes = tune > 0 ? nd : 1.0 / nd;
        p_[9] = (float) (tune > 0 ? 1.0 + (notes - 1) * tune : 1.0 - (1 - notes) * -tune);
    }
    void noteOn() { wtp_ = wtppw_[0] = wtppw_[1] = wtppw_[2] = wtppw_[3] = wtppw_[4] = 0; }
    // param 8: semitone steps (bit1osc.c: note_diff^value)
    void setSemitone(int steps) { p_[8] = (float) std::pow(std::pow(2.0, 1.0 / 12.0), (double) steps); }
    // param 10: velocity PWM amount; velocity is the mapped voice
    // velocity (bit1osc.c pw += param10 * velocity * 512).
    void setVelPwm(float v) { p_[10] = v; }
    void setVelocity(float v) { velocity_ = v; }

    // pitch: normalized (0.5=A440); pwmMod: wavetable samples;
    // syncIn: sync source or nullptr; syncOut: may be nullptr.
    void render(const float* pitch, const float* trigger, const float* pwmMod, const float* syncIn, float* syncOut,
                float* out, int frames)
    {
        ensureBuffers(frames);
        static const float sweeps[5] = {2, 4, 8, 16, 1};
        static const float det[5] = {0.011f, 0.013f, 0.017f, 0.07f, 0.019f};
        // ib: Bristol freqbuf step = 1024*freq/sr
        for (int i = 0; i < frames; ++i)
        {
            const double note = (pitch[i] - 0.5) * 120.0 + 69.0;
            ib_[i] = (float) (1024.0 * 440.0 * std::pow(2.0, (note - 69.0) / 12.0) / sampleRate_);
            out[i] = 0.0f;
            if (syncOut)
            {
                syncOut[i] = 0.0f;
            }
            // genSyncPoints
            const float sb = syncIn ? syncIn[i] : 0.0f;
            sbuf_[i] = (syncIn && lsv_ < 0 && sb >= 0) ? lsv_ / (lsv_ - sb) : 0.0f;
            lsv_ = sb;
            if (trigger && trigger[i] > 0.5f && prevTrig_ <= 0.5f)
            {
                noteOn();
            }
            if (trigger)
            {
                prevTrig_ = trigger[i];
            }
        }
        float ssg = ssg_ >= 0 ? p_[6] : -p_[6];
        const float transp = p_[8] * p_[9];
        const float pw = p_[7] + p_[10] * velocity_ * 512.0f;
        for (int h = 0; h < 5; ++h)
        {
            const float gain0 = (h == 4 ? p_[12] : p_[h]) * ssg;
            wtppw_[h] = genPWM(out, pwmMod, gain0, sweeps[h] * transp + det[h] * detune_, wtppw_[h], frames, pw);
        }
        float wtp = wtp_;
        for (int i = 0; i < frames; ++i)
        {
            const int idx = (int) wtp;
            const float frac = wtp - (float) idx;
            const int nxt = idx >= 1023 ? 0 : idx + 1;
            out[i] += wt1_[idx] * (1.0f - frac) + wt1_[nxt] * frac;
            if (syncOut)
            {
                syncOut[i] = wt2_[idx] * (1.0f - frac) + wt2_[nxt] * frac;
            }
            if (sbuf_[i] != 0)
            {
                ssg = -ssg;
                wtp = sbuf_[i];
                continue;
            }
            wtp += ib_[i] * 0.25f * transp;
            wtp = bjWrap(wtp, 1024.0f); // G18: bounded
        }
        wtp_ = wtp;
        ssg_ = ssg;
        for (int i = 0; i < frames; ++i)
        {
            out[i] /= 24.0f;
        }
        if (syncOut)
        {
            for (int i = 0; i < frames; ++i)
            {
                syncOut[i] /= 24.0f;
            }
        }
    }
    void setDetune(float d) { detune_ = d; }

private:
    float genPWM(float* ob, const float* pwmb, float gain, float tune, float wtp, int count, float width)
    {
        if (gain == 0.0f)
        {
            return wtp;
        }
        wtp = bjWrap(wtp, 1024.0f); // G18: bounded
        for (int i = 0; i < count; ++i)
        {
            float wtpSqr = width + (pwmb ? pwmb[i] : 0.0f);
            if (wtpSqr < 50.0f)
            {
                wtpSqr = 50.0f;
            }
            else if (wtpSqr > 975.0f)
            {
                wtpSqr = 975.0f;
            }
            if ((wtpSqr = wtp + wtpSqr) >= 1024.0f)
            {
                wtpSqr -= 1024.0f;
            }
            const float gd = wtp - (float) (int) wtp;
            const float pd = wtpSqr - (float) (int) wtpSqr;
            const int a = (int) wtp, b = (int) wtpSqr;
            ob[i] += (ramp_[a] + (ramp_[a >= 1023 ? 0 : a + 1] - ramp_[a]) * gd) * gain;
            ob[i] -= (ramp_[b] + (ramp_[b >= 1023 ? 0 : b + 1] - ramp_[b]) * pd) * gain;
            if (sbuf_[i] != 0)
            {
                gain = -gain;
                wtp = sbuf_[i];
                continue;
            }
            wtp += ib_[i] * 0.25f * tune;
            wtp = bjWrap(wtp, 1024.0f); // G18: bounded
        }
        return wtp;
    }
    void buildTables()
    {
        // wave[1]=ramp BLO, wave[2]=tri BLO, wave[4]=square BLO,
        // wave[0]=fillPDwave sine (reach 1.0)
        std::memcpy(ramp_, blo_.ramp(), sizeof(ramp_));
        std::memcpy(tri_, blo_.tri(), sizeof(tri_));
        std::memcpy(square_, blo_.square(), sizeof(square_));
        int recalc1 = 1, recalc2 = 1;
        double j = 0, inc = 1.0;
        const double Count = 1024.0;
        for (int i = 0; i < 1024; ++i)
        {
            sine_[i] = (float) (std::sin(2 * 3.141592653589793 * j / Count) * 12.0);
            if (j > Count * 3 / 4 && recalc2)
            {
                recalc2 = 0;
                inc = (Count / 4) / (Count - i);
            }
            else if (j > Count / 4 && recalc1)
            {
                recalc1 = 0;
                inc = (Count / 4) / (Count / 2 - i);
            }
            j += inc;
        }
    }
    void rebuild() // buildBitoneSound
    {
        static const float sweeps[5] = {2, 4, 8, 16, 1};
        std::memset(wt1_, 0, sizeof(wt1_));
        std::memset(wt2_, 0, sizeof(wt2_));
        int done = 0;
        auto addWave = [&](const float* source, float gainScale, bool countDone) {
            for (int i = 0; i < 5; ++i)
            {
                const float gain = (i == 4 ? p_[12] : p_[i]) * gainScale;
                if (gain == 0)
                {
                    continue;
                }
                if (countDone)
                {
                    ++done;
                }
                float oscindex = 0;
                const float sweep = sweeps[i] * 2.0f; // Bristol buildBitoneSound
                for (int j = 0; j < 1024; ++j)
                {
                    wt1_[j] += source[(int) oscindex] * gain;
                    if ((oscindex += sweep) >= 1024.0f)
                    {
                        oscindex -= 1024.0f;
                    }
                }
            }
        };
        addWave(tri_, p_[4] * 2.0f, true);
        addWave(ramp_, p_[5], true);
        addWave(square_, p_[11] * 0.7f, true);
        { // sync waveform: square, sweep 8, gain 1
            float oscindex = 0;
            for (int j = 0; j < 1024; ++j)
            {
                wt2_[j] += square_[(int) oscindex];
                if ((oscindex += 8.0f) >= 1024.0f)
                {
                    oscindex -= 1024.0f;
                }
            }
        }
        if (done != 0 || p_[6] != 0)
        {
            return;
        }
        addWave(sine_, 1.0f, true);
    }

    bristolblo::BloTables blo_;
    float ramp_[1024], tri_[1024], square_[1024], sine_[1024];
    float wt1_[1024], wt2_[1024];
    // reset() defaults
    float p_[13] = {1.0f, 0.2f, 0.2f, 1.0f, 1.0f, 0.5f, 1.0f, 512.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f};
    float wtp_ = 0, wtppw_[5] = {0, 0, 0, 0, 0};
    float lsv_ = 0, ssg_ = 0, prevTrig_ = 0, detune_ = 0, velocity_ = 0;
    double sampleRate_ = 44100.0;
    // scratch, grown on demand in render via static thread_local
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
    Buf ibBuf_, sbufBuf_;
    float* ib_ = nullptr;
    float* sbuf_ = nullptr;

public:
    void ensureBuffers(int frames)
    {
        ib_ = ibBuf_.get(frames);
        sbuf_ = sbufBuf_.get(frames);
    }
};

} // namespace bit1osc
