/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "vox_voice.h"
#include <algorithm>
#include <cmath>
#include <cstring>

// Port of Bristol 0.60.11 bristol/bristolvox.c + vox.c +
// vibrachorus.c. See vox_voice.h for the mapping and the
// faithful quirks. Math below follows the originals line by
// line where practical.

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr int kWaveSize = 1024;     // VOX_WAVE_SZE
constexpr float kWaveGain = 256.0f; // VOX_WAVE_GAIN
// vox.c sweeps[16]: 16', 8', 4', 5-1/3', 2-2/3', 2', 1-1/3',
// 1-1/5', 1', then zeros.
constexpr float kSweeps[16] = {2, 4, 8, 6, 12, 16, 20, 24, 32, 0, 0, 0, 0, 0, 0, 0};

// vox.c fillpdwave verbatim.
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
} // namespace

void VoxVoice::buildTable(const int level[6], int form)
{
    if (!wavesBuilt_)
    {
        // vox.c fillWave: type 0 falls through to type 1
        // (reach 1.05); type 7 is reach 10.
        fillPdWave(wave0_, kWaveSize, 1.05);
        fillPdWave(wave7_, kWaveSize, 10.0);
        wavesBuilt_ = true;
    }
    // vox.c fillVoxWave verbatim. wavelevel[0..5] =
    // 16', 8', 4', IV, Sine (flute), Ramp (reed).
    std::memset(table_, 0, sizeof(table_));
    const float* tri = blo_.tri();
    for (int i = 0; i < 3; i++)
    {
        // Flute (sine / triangle).
        {
            const float* source = form == 0 ? wave0_ : tri;
            const float gain =
                form == 0 ? ((float) (level[i] * level[4])) / 64.0f : ((float) (level[i] * level[4])) / 3.0f;
            if (gain != 0)
            {
                float oscindex = 0;
                const float sweep = kSweeps[i] * 2;
                for (int j = 0; j < kWaveSize; j++)
                {
                    table_[j] += source[(int) oscindex] * gain;
                    if ((oscindex += sweep) >= kWaveSize)
                    {
                        oscindex -= kWaveSize;
                    }
                }
            }
        }
        // Reed (ramp).
        {
            const float gain = ((float) (level[i] * level[5])) / 64.0f;
            if (gain != 0)
            {
                float oscindex = 0;
                const float sweep = kSweeps[i] * 4;
                for (int j = 0; j < kWaveSize; j++)
                {
                    table_[j] += wave7_[(int) oscindex] * gain;
                    if ((oscindex += sweep) >= kWaveSize)
                    {
                        oscindex -= kWaveSize;
                    }
                }
            }
        }
    }
    // Drawbar IV: sweeps 3,4,5,8 (6 and 7 skipped in vox.c).
    for (int i = 3; i < 9; i++)
    {
        if ((i == 6) || (i == 7))
        {
            continue;
        }
        {
            const float* source = form == 0 ? wave0_ : tri;
            const float gain =
                form == 0 ? ((float) (level[3] * level[4])) / 64.0f : ((float) (level[3] * level[4])) / 3.0f;
            if (gain != 0)
            {
                float oscindex = 0;
                const float sweep = kSweeps[i];
                for (int j = 0; j < kWaveSize; j++)
                {
                    table_[j] += source[(int) oscindex] * gain;
                    if ((oscindex += sweep) >= kWaveSize)
                    {
                        oscindex -= kWaveSize;
                    }
                }
            }
        }
        {
            const float gain = ((float) (level[3] * level[5])) / 64.0f;
            if (gain != 0)
            {
                float oscindex = 0;
                const float sweep = kSweeps[i] * 2;
                for (int j = 0; j < kWaveSize; j++)
                {
                    table_[j] += wave7_[(int) oscindex] * gain;
                    if ((oscindex += sweep) >= kWaveSize)
                    {
                        oscindex -= kWaveSize;
                    }
                }
            }
        }
    }
}

void VoxVoice::rebuildTableIfNeeded()
{
    int level[6];
    for (int i = 0; i < 6; i++)
    {
        level[i] = std::clamp((int) std::lround(params_.d[4 + i]), 0, 8);
    }
    const int form = params_.d[3] > 0.5f ? 1 : 0;
    bool same = form == cachedForm_;
    for (int i = 0; i < 6; i++)
    {
        same = same && level[i] == cachedLevel_[i];
    }
    if (same)
    {
        return;
    }
    buildTable(level, form);
    for (int i = 0; i < 6; i++)
    {
        cachedLevel_[i] = level[i];
    }
    cachedForm_ = form;
}

void VoxVoice::noteOn(int note, float /*velocity*/)
{
    // Retrigger same note, else free voice, else steal oldest.
    Voice* v = nullptr;
    for (auto& c : voices_)
    {
        if (c.active && c.note == note)
        {
            v = &c;
        }
    }
    if (v == nullptr)
    {
        for (auto& c : voices_)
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
        v = &voices_[0];
        for (auto& c : voices_)
        {
            if (c.age < v->age)
            {
                v = &c;
            }
        }
    }
    v->active = true;
    v->gate = true;
    v->releasing = false;
    v->note = note;
    v->age = ++ageCounter_;
    v->phase = 0.0; // vox.c operate: KEYON resets wtp
}

void VoxVoice::noteOff(int note)
{
    for (auto& v : voices_)
    {
        if (v.active && v.note == note && v.gate)
        {
            v.gate = false;
            // bristolvox.c KEYOFF: play to the quietest sample
            // in the block, then KEYDONE. Bounded here to a
            // short click-cut tail.
            v.releasing = true;
            v.releaseLeft = 256;
        }
    }
}

void VoxVoice::allNotesOff(bool soundOff)
{
    for (auto& v : voices_)
    {
        if (soundOff)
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
        }
    }
}

bool VoxVoice::isActive() const
{
    for (const auto& v : voices_)
    {
        if (v.active)
        {
            return true;
        }
    }
    return false;
}

void VoxVoice::render(int frames, float* outL, float* outR)
{
    rebuildTableIfNeeded();
    const float gain = params_.d[0];         // operator 0 param 1
    const bool vibra = params_.d[10] > 0.5f; // VOX_VIBRA

    // operateOneVoxVoice per voice into outbuf (mono).
    // Notes < 36: bass oscillator wavetable is never built in
    // Bristol (see header), so they contribute silence but
    // still occupy a voice until key-off.
    std::vector<float> outbuf((size_t) frames, 0.0f);
    for (auto& v : voices_)
    {
        if (!v.active)
        {
            continue;
        }
        if (v.note < 36)
        {
            if (v.releasing && --v.releaseLeft <= 0)
            {
                v.active = false;
            }
            continue;
        }
        const double freq = 440.0 * std::pow(2.0, (v.note + params_.bendSemis - 69.0) / 12.0);
        // dFreq = 1024*freq/sr; wtp += dFreq * 0.25 (vox.c).
        const double inc = 256.0 * freq / sampleRate_;
        double wtp = v.phase;
        for (int i = 0; i < frames; i++)
        {
            const int idx = (int) wtp;
            const float frac = (float) (wtp - idx);
            float s;
            if (wtp >= kWaveSize - 1)
            {
                s = table_[0] * frac + table_[idx] * (1.0f - frac);
            }
            else
            {
                s = table_[idx + 1] * frac + table_[idx] * (1.0f - frac);
            }
            outbuf[(size_t) i] += s * gain;
            if ((wtp += inc) >= kWaveSize)
            {
                wtp -= kWaveSize;
            }
            if (v.releasing)
            {
                // Click cut: stop at a near-zero sample.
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

    // operateVoxPostops: bufmerge(outbuf, 0, outbuf, 4.0).
    for (int i = 0; i < frames; i++)
    {
        outbuf[(size_t) i] *= 4.0f;
    }

    std::vector<float> dest((size_t) frames, 0.0f);
    if (vibra)
    {
        if (!vibraTableBuilt_)
        {
            // vibrachorus.c buildSineTable verbatim.
            for (int i = 260; i < (kTabSize + 260); i++)
            {
                vibraTable_[i - 260] = (float) std::sin(2 * kPi * ((double) i) / kTabSize);
            }
            vibraTableBuilt_ = true;
        }
        // vibrachorus.c param: int_val = value * 256, min 1.
        int speed = (int) (params_.d[1] * 256.0f);
        if (speed <= 0)
        {
            speed = 1;
        }
        int depth = (int) (params_.d[2] * 256.0f);
        if (depth <= 0)
        {
            depth = 1;
        }
        const int chorus = 0; // voxInit sends (1,2,0): vibra only
        float freq1 = freq1_;
        int histin = histin_;
        float histout = histout_;
        float scanp = scanp_;
        float scanr = scanr_;
        for (int i = 0; i < frames; i++)
        {
            const float source = outbuf[(size_t) i];
            history_[histin] = (int) source; // int history, as Bristol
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

    // Documented output normalisation (see header).
    constexpr float kOutScale = 1.0f / 4096.0f;
    for (int i = 0; i < frames; i++)
    {
        const float s = dest[(size_t) i] * kOutScale;
        outL[i] += s;
        outR[i] += s;
    }
}
