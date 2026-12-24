/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "vox_voice.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

// Port of Bristol 0.60.11 bristolvox.c (dual manual) + vox.c
// (fillVoxWave / fillVoxM2Wave / operate) + envelope.c +
// dca.c + vibrachorus.c. See vox_voice.h.

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr int kWaveSize = 1024;
constexpr float kWaveGain = 256.0f;
constexpr float kSweeps[16] = {2, 4, 8, 6, 12, 16, 20, 24, 32, 0, 0, 0, 0, 0, 0, 0};

void fillPdWave(float* mem, int count, double reach)
{
    int i, recalc1 = 1, recalc2 = 1;
    double j = 0, Count = (double) count, inc = reach;
    for (i = 0; i < count; i++)
    {
        mem[i] = (float) (std::sin((2 * kPi * j) / Count) * kWaveGain);
        if ((j > (count * 3 / 4)) && recalc2)
        {
            recalc2 = 0;
            inc = ((float) (count / 4)) / (((float) count) - i);
        }
        else if ((j > (count / 4)) && recalc1)
        {
            recalc1 = 0;
            inc = ((float) (count / 4)) / (((float) (count / 2)) - i);
        }
        j += inc;
    }
}
int lvl(float v)
{
    return std::clamp((int) std::lround(v), 0, 8);
}
float clamp01(float v)
{
    return std::clamp(v, 0.0f, 1.0f);
}
} // namespace

// envelope.c operate(), per sample. Output (cgain-1)*egain,
// cgain 1..12 (BRISTOL_VPO), egain slews 0.01/sample to the
// gain target after the output sample, as in the original
// loops. Attack: cgain *= gainTable[16383*a^2].rate,
// rate = 12^(16383/(idx*10*sr)) (midihandlers.c,
// BRISTOL_RAMP_RATE 10). Decay/release multiplier
// 1/13^(1/(2+v^3*sr*10)) (param cases 1/3, duration 10).
// Sustain level 1 + s*12 (param case 2).
float VoxM2Voice::Env::step(float attackVal, float decayVal, float sustainVal, float releaseVal, float gainTarget,
                            double sr)
{
    if (state == 0)
    {
        return 0.0f;
    }
    const float a = clamp01(attackVal);
    int idx = (int) (16383.0f * a * a);
    if (idx < 1)
    {
        idx = 1;
    }
    const float attackRate = std::pow(12.0f, (float) (16383.0 / (idx * 10.0 * sr)));
    auto drRate = [sr](float v) {
        v = clamp01(v);
        return 1.0f / std::pow(13.0f, 1.0f / (2.0f + v * v * v * (float) sr * 10.0f));
    };
    const float sustain = 1.0f + clamp01(sustainVal) * 12.0f;
    float out = 0.0f;
    switch (state)
    {
        case 1: // attack
            cgain *= attackRate;
            out = (cgain - 1.0f) * egain;
            if (cgain >= 12.0f)
            {
                state = 2;
            }
            break;
        case 2: // decay
            if (cgain > sustain)
            {
                cgain *= drRate(decayVal);
                out = (cgain - 1.0f) * egain;
            }
            if (cgain <= sustain)
            {
                cgain = sustain;
                state = 3;
                out = (sustain - 1.0f) * egain;
            }
            break;
        case 3: // sustain
            cgain = sustain;
            out = (sustain - 1.0f) * egain;
            break;
        case 4: // release
            cgain *= drRate(releaseVal);
            if (cgain <= 1.0f)
            {
                cgain = 1.0f;
                state = 0;
                out = 0.0f;
            }
            else
            {
                out = (cgain - 1.0f) * egain;
            }
            break;
        default:
            state = 0;
            break;
    }
    if (egain < gainTarget)
    {
        egain = std::min(gainTarget, egain + 0.01f);
    }
    else if (egain > gainTarget)
    {
        egain = std::max(gainTarget, egain - 0.01f);
    }
    return out;
}

void VoxM2Voice::buildLowerTable(const int level[6], float* dest)
{
    // vox.c fillVoxWave verbatim, form 0 (no panel form
    // control on the dual manual; param[5] never sent).
    std::memset(dest, 0, sizeof(float) * kWaveSize);
    auto addGroup = [&](const float* source, float gain, float sweep) {
        if (gain == 0)
        {
            return;
        }
        float oscindex = 0;
        for (int j = 0; j < kWaveSize; j++)
        {
            dest[j] += source[(int) oscindex] * gain;
            if ((oscindex += sweep) >= kWaveSize)
            {
                oscindex -= kWaveSize;
            }
        }
    };
    for (int i = 0; i < 3; i++)
    {
        addGroup(wave0_, (float) (level[i] * level[4]) / 64.0f, kSweeps[i] * 2);
        addGroup(wave7_, (float) (level[i] * level[5]) / 64.0f, kSweeps[i] * 4);
    }
    for (int i = 3; i < 9; i++)
    {
        if (i == 6 || i == 7)
        {
            continue;
        }
        addGroup(wave0_, (float) (level[3] * level[4]) / 64.0f, kSweeps[i]);
        addGroup(wave7_, (float) (level[3] * level[5]) / 64.0f, kSweeps[i] * 2);
    }
}

void VoxM2Voice::buildUpperTables(const int level[8], int percI, int percII)
{
    // vox.c fillVoxM2Wave verbatim: wave1 = main, wave2 =
    // percussive. level[3] unused here (II is level[6],
    // III is level[7]).
    std::memset(upperTable_, 0, sizeof(upperTable_));
    std::memset(percTable_, 0, sizeof(percTable_));
    auto addGroup = [](float* dest, const float* source, float gain, float sweep) {
        if (gain == 0)
        {
            return;
        }
        float oscindex = 0;
        for (int j = 0; j < kWaveSize; j++)
        {
            dest[j] += source[(int) oscindex] * gain;
            if ((oscindex += sweep) >= kWaveSize)
            {
                oscindex -= kWaveSize;
            }
        }
    };
    for (int i = 0; i < 3; i++)
    {
        float* dest = (i == 2 && percI) ? percTable_ : upperTable_;
        addGroup(dest, wave0_, (float) (level[i] * level[4]) / 64.0f, kSweeps[i] * 2);
        addGroup(dest, wave7_, (float) (level[i] * level[5]) / 64.0f, kSweeps[i] * 4);
    }
    // Draw-II: sweeps[3] and sweeps[7], flute then reed
    // (reed sweeps doubled, verbatim).
    {
        float* dest = percII ? percTable_ : upperTable_;
        const float gf = (float) (level[6] * level[4]) / 64.0f;
        addGroup(dest, wave0_, gf, kSweeps[3]);
        addGroup(dest, wave0_, gf, kSweeps[7]);
        const float gr = (float) (level[6] * level[5]) / 64.0f;
        addGroup(dest, wave7_, gr, kSweeps[3] * 2);
        addGroup(dest, wave7_, gr, kSweeps[7] * 2);
    }
    // Draw-III: sweeps[4], [5], [8]; reed sweeps NOT doubled
    // in fillVoxM2Wave (verbatim difference from Draw-II).
    {
        const float gf = (float) (level[7] * level[4]) / 64.0f;
        addGroup(upperTable_, wave0_, gf, kSweeps[4]);
        addGroup(upperTable_, wave0_, gf, kSweeps[5]);
        addGroup(upperTable_, wave0_, gf, kSweeps[8]);
        const float gr = (float) (level[7] * level[5]) / 64.0f;
        addGroup(upperTable_, wave7_, gr, kSweeps[4]);
        addGroup(upperTable_, wave7_, gr, kSweeps[5]);
        addGroup(upperTable_, wave7_, gr, kSweeps[8]);
    }
}

void VoxM2Voice::rebuildTablesIfNeeded()
{
    if (!wavesBuilt_)
    {
        fillPdWave(wave0_, kWaveSize, 1.05);
        fillPdWave(wave7_, kWaveSize, 10.0);
        wavesBuilt_ = true;
    }
    const float* d = params_.d;
    const int percI = d[15] > 0.5f ? 1 : 0;
    const int percII = d[16] > 0.5f ? 1 : 0;
    // voxM2Waves / voxM2Drawbar: with Perc-I on, the upper
    // 4' group is forced to level 8 in the engine; with
    // Perc-II on, II is forced to 8. Off restores drawbar.
    int key[24] = {lvl(d[0]),
                   lvl(d[1]),
                   lvl(d[2]),
                   lvl(d[3]),
                   lvl(d[4]),
                   lvl(d[5]),
                   lvl(d[6]),
                   lvl(d[7]),
                   percI ? 8 : lvl(d[8]),
                   percII ? 8 : lvl(d[9]),
                   lvl(d[10]),
                   lvl(d[11]),
                   lvl(d[12]),
                   lvl(d[13]),
                   lvl(d[14]),
                   percI,
                   percII,
                   d[19] > 0.5f ? 8 : 0,
                   0,
                   0,
                   0,
                   0,
                   0,
                   0};
    if (cacheValid_ && std::memcmp(key, cachedKey_, sizeof(key)) == 0)
    {
        return;
    }
    std::memcpy(cachedKey_, key, sizeof(key));
    cacheValid_ = true;
    const int lower[6] = {key[0], key[1], key[2], key[3], key[4], key[5]};
    buildLowerTable(lower, lowerTable_);
    const int bass[6] = {0, key[17], 8, 0, key[13], key[14]};
    buildLowerTable(bass, bassTable_);
    const int upper[8] = {key[6], key[7], key[8], 0, key[11], key[12], key[9], key[10]};
    buildUpperTables(upper, percI, percII);
}

void VoxM2Voice::noteOn(int manual, int note, float velocity)
{
    manual = std::clamp(manual, 0, 1);
    Voice* v = nullptr;
    for (auto& c : voices_[manual])
    {
        if (c.active && c.note == note)
        {
            v = &c;
        }
    }
    if (v == nullptr)
    {
        for (auto& c : voices_[manual])
        {
            if (!c.active)
            {
                v = &c;
                break;
            }
        }
    }
    if (v == nullptr)
    {
        v = &voices_[manual][0];
        for (auto& c : voices_[manual])
        {
            if (c.age < v->age)
            {
                v = &c;
            }
        }
    }
    const bool wasGate = v->active && v->gate;
    v->active = true;
    v->gate = true;
    v->releasing = false;
    v->note = note;
    v->velocity = velocity;
    v->age = ++ageCounter_;
    v->phase = 0.0;
    if (manual == 0 && note < 36)
    {
        v->bassEnv.trigger();
    }
    if (manual == 1 && !wasGate)
    {
        // operateVoxM2Preops: perc env KEYON only when no
        // upper voices were sounding.
        if (upperHeld_ == 0)
        {
            percEnv_.trigger();
            percVelocity_ = velocity;
        }
        ++upperHeld_;
    }
}

void VoxM2Voice::noteOff(int manual, int note)
{
    manual = std::clamp(manual, 0, 1);
    for (auto& v : voices_[manual])
    {
        if (v.active && v.note == note && v.gate)
        {
            v.gate = false;
            if (manual == 1)
            {
                v.active = false; // KEYDONE, no click cut
                if (--upperHeld_ <= 0)
                {
                    upperHeld_ = 0;
                    percEnv_.release();
                }
            }
            else
            {
                v.releasing = true; // click cut, bounded
                v.releaseLeft = 256;
                v.bassEnv.release();
            }
        }
    }
}

void VoxM2Voice::allNotesOff(int manual, bool soundOff)
{
    if (manual < 0)
    {
        allNotesOff(0, soundOff);
        allNotesOff(1, soundOff);
        return;
    }
    manual = std::clamp(manual, 0, 1);
    for (auto& v : voices_[manual])
    {
        if (soundOff || manual == 1)
        {
            v.active = false;
            v.gate = false;
            v.releasing = false;
        }
        else if (v.active && v.gate)
        {
            v.gate = false;
            v.releasing = true;
            v.releaseLeft = 256;
            v.bassEnv.release();
        }
    }
    if (manual == 1)
    {
        upperHeld_ = 0;
        percEnv_.release();
        if (soundOff)
        {
            percEnv_.state = 0;
        }
    }
}

bool VoxM2Voice::isActive() const
{
    for (int m = 0; m < 2; m++)
    {
        for (auto& v : voices_[m])
        {
            if (v.active)
            {
                return true;
            }
        }
    }
    return false;
}

void VoxM2Voice::render(int frames, float* outL, float* outR)
{
    rebuildTablesIfNeeded();
    const float* d = params_.d;
    const float volume = d[23];
    std::vector<float> outbuf((size_t) frames, 0.0f);

    // Global percussive envelope, once per block
    // (operateVoxM2Preops), stateful decay/gain registers.
    std::vector<float> percEnvBuf((size_t) frames, 0.0f);
    {
        const float decayVal = params_.percDecay;
        const float gainVal = params_.percGain * percVelocity_;
        for (int i = 0; i < frames; i++)
        {
            percEnvBuf[(size_t) i] = percEnv_.step(5.0f / 16383.0f, decayVal, 0.0f, 0.0f, gainVal, sampleRate_);
        }
    }

    for (int manual = 0; manual < 2; manual++)
    {
        for (auto& v : voices_[manual])
        {
            if (!v.active)
            {
                continue;
            }
            const bool bass = manual == 0 && v.note < 36;
            const float* table = manual == 1 ? upperTable_ : bass ? bassTable_ : lowerTable_;
            const float gain = bass ? 1.0f : volume;
            const double freq = 440.0 * std::pow(2.0, (v.note + params_.bendSemis[manual] - 69.0) / 12.0);
            const double inc = 256.0 * freq / sampleRate_;
            double wtp = v.phase;
            for (int i = 0; i < frames; i++)
            {
                const int idx = (int) wtp;
                const float frac = (float) (wtp - idx);
                auto interp = [&](const float* t) {
                    return wtp >= kWaveSize - 1 ? t[0] * frac + t[idx] * (1.0f - frac)
                                                : t[idx + 1] * frac + t[idx] * (1.0f - frac);
                };
                float s = interp(table) * gain;
                if (manual == 1)
                {
                    s += interp(percTable_) * gain * percEnvBuf[(size_t) i];
                }
                if (bass)
                {
                    s *= v.bassEnv.step(100.0f / 16383.0f, 100.0f / 16383.0f, 1.0f, d[20],
                                        v.velocity * (12000.0f / 16383.0f), sampleRate_);
                }
                outbuf[(size_t) i] += s;
                if ((wtp += inc) >= kWaveSize)
                {
                    wtp -= kWaveSize;
                }
                if (v.releasing)
                {
                    if (std::abs(s) < 1.0f || --v.releaseLeft <= 0)
                    {
                        v.active = false;
                        v.releasing = false;
                        break;
                    }
                }
            }
            v.phase = wtp;
        }
    }

    for (int i = 0; i < frames; i++)
    {
        outbuf[(size_t) i] *= 4.0f;
    }

    std::vector<float> dest((size_t) frames, 0.0f);
    if (d[21] > 0.5f)
    {
        if (!vibraTableBuilt_)
        {
            for (int i = 260; i < (kTabSize + 260); i++)
            {
                vibraTable_[i - 260] = (float) std::sin(2 * kPi * ((double) i) / kTabSize);
            }
            vibraTableBuilt_ = true;
        }
        int speed = (int) (d[24] * 256.0f);
        if (speed <= 0)
        {
            speed = 1;
        }
        int depth = (int) (d[25] * 256.0f);
        if (depth <= 0)
        {
            depth = 1;
        }
        const int chorus = d[26] > 0.5f ? 1 : 0;
        float freq1 = freq1_;
        int histin = histin_;
        float histout = histout_, scanp = scanp_, scanr = scanr_;
        for (int i = 0; i < frames; i++)
        {
            const float source = outbuf[(size_t) i];
            history_[histin] = (int) source;
            float value;
            if ((histout + 1) >= kHistSize)
            {
                value = history_[0] * (histout - (float) (int) histout) +
                        history_[(int) histout] * (1.0f - (histout - (float) (int) histout));
            }
            else
            {
                value = history_[(int) histout + 1] * (histout - (float) (int) histout) +
                        history_[(int) histout] * (1.0f - (histout - (float) (int) histout));
            }
            dest[(size_t) i] = chorus ? source + value : value;
            if (++histin >= kHistSize)
            {
                histin = 0;
            }
            if ((histout += freq1) >= kHistSize)
            {
                histout -= kHistSize;
            }
            if (histout < 0)
            {
                histout = 0;
            }
            if ((scanr -= 1) <= 0)
            {
                scanr = (float) speed;
                freq1 = depth -
                        vibraTable_[(int) ((scanp + 100) >= kTabSize ? scanp + 100 - kTabSize : scanp + 100)] * depth;
                const float delay = histin + speed - histout < 0 ? (float) histin + speed - histout + kHistSize
                                                                 : (float) histin + speed - histout;
                freq1 = (delay - freq1) / speed;
                if (++scanp >= kTabSize)
                {
                    scanp = 0;
                }
            }
        }
        freq1_ = freq1;
        histin_ = histin;
        histout_ = histout;
        scanp_ = scanp;
        scanr_ = scanr;
    }
    else
    {
        dest = outbuf;
    }

    constexpr float kOutScale = 1.0f / 4096.0f;
    for (int i = 0; i < frames; i++)
    {
        const float s = dest[(size_t) i] * kOutScale;
        outL[i] += s;
        outR[i] += s;
    }
}
