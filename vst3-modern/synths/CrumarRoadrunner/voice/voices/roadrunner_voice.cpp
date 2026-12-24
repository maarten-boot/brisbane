/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "roadrunner_voice.h"
#include "BjWrap.h" // Brisbane G18: bounded phase wrap
#include <algorithm>
#include <cmath>

namespace {
constexpr float kPi = 3.14159265358979323846f;
float clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

// arpdco.c param case 2 (tune): value 0..1, +/-7 semitones law.
float arpTune(float value)
{
    const float noteDiff = std::pow(2.0f, 1.0f / 12.0f);
    const float tune = (value - 0.5f) * 2.0f;
    float notes = 1.0f;
    for (int i = 0; i < 7; ++i)
    {
        notes = tune > 0.0f ? notes * noteDiff : notes / noteDiff;
    }
    return tune > 0.0f ? 1.0f + (notes - 1.0f) * tune : 1.0f - (1.0f - notes) * -tune;
}
float lfoTri(float phase1024)
{
    const float lp = phase1024 / 1024.0f;
    return lp < 0.5f ? -1.0f + lp * 4.0f : 1.0f - (lp - 0.5f) * 4.0f;
}
} // namespace

void RoadrunnerVoice::setSampleRate(double sr)
{
    sampleRate_ = sr > 0.0 ? sr : 44100.0;
    if (!tableBuilt_)
    {
        // arpdco.c fillWave case 3 -> fillPDsine(mem, 1024, 5),
        // normalised by BRISTOL_VPO (12).
        float j = 0.0f;
        const int count = 1024, compress = 5;
        const float inc1 = kPi / (2.0f * (float) compress);
        const float inc2 = kPi / (float) (count - 2 * compress);
        for (int i = 0; i < count; ++i)
        {
            rampTable_[(size_t) i] = std::sin(j);
            if (i < compress)
            {
                j += inc1;
            }
            else if (i > (count - 2 * compress))
            {
                j += inc1;
            }
            else
            {
                j += inc2;
            }
        }
        tableBuilt_ = true;
    }
    if (revHist_.empty())
    {
        revHist_.assign((size_t) kDMax * 6, 0.0f);
    }
}

float RoadrunnerVoice::rampAt(float pos) const
{
    pos = bjWrap(pos, 1024.0f); // G18: bounded
    const int i = (int) pos;
    const float frac = pos - (float) i;
    const float a = rampTable_[(size_t) i];
    const float b = rampTable_[(size_t) ((i + 1) & 1023)];
    return a + (b - a) * frac;
}

void RoadrunnerVoice::noteOn(int note, float velocity)
{
    Voice* v = nullptr;
    for (auto& c : voices_)
    {
        if (c.active && c.note == note)
        {
            v = &c;
            break;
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
            if (!c.gate && (v->gate || c.age < v->age))
            {
                v = &c;
            }
        }
    }
    v->active = true;
    v->gate = true;
    v->note = note;
    v->velocity = velocity;
    v->age = ++ageCounter_;
    v->cgain = 1.0f; // envelope.c KEYON rezero (voicecount > 1)
    v->envState = 1;
    v->lfoPhase = 0.0f; // LFO sync (5/1 = 8092 in Configure)
    if (params_.d[25] <= 0.5f)
    {
        lfoPhase_ = 0.0f; // single LFO also restarts on key-on
    }
}

void RoadrunnerVoice::noteOff(int note)
{
    for (auto& c : voices_)
    {
        if (c.active && c.note == note && c.gate)
        {
            c.gate = false;
            if (c.envState != 0)
            {
                c.envState = 4; // pitch kept through release
            }
        }
    }
}

void RoadrunnerVoice::allNotesOff(bool soundOff)
{
    for (auto& c : voices_)
    {
        if (soundOff)
        {
            c.active = false;
            c.gate = false;
            c.envState = 0;
            c.cgain = 1.0f;
        }
        else if (c.active && c.gate)
        {
            c.gate = false;
            if (c.envState != 0)
            {
                c.envState = 4;
            }
        }
    }
    if (soundOff)
    {
        std::fill(dimHist_.begin(), dimHist_.end(), 0.0f);
        std::fill(revHist_.begin(), revHist_.end(), 0.0f);
        dimCg_ = 0.0f;
    }
}

bool RoadrunnerVoice::isActive() const
{
    for (const auto& c : voices_)
    {
        if (c.active)
        {
            return true;
        }
    }
    for (float s : dimHist_)
    {
        if (s != 0.0f)
        {
            return true;
        }
    }
    return false;
}

void RoadrunnerVoice::render(int frames, float* outL, float* outR)
{
    if (frames <= 0)
    {
        return;
    }
    if ((int) monoBuf_.size() < frames)
    {
        monoBuf_.assign((size_t) frames, 0.0f);
    }
    float* mono = monoBuf_.data();
    std::fill(mono, mono + frames, 0.0f);

    const float* d = params_.d;
    // Tune (126/1): gtune = 1 + (note_diff-1)*(v*2-1), +-1 st.
    const float gtune = 1.0f + (std::pow(2.0f, 1.0f / 12.0f) - 1.0f) * (clamp01(d[0]) * 2.0f - 1.0f);
    const float bend = std::pow(2.0f, params_.bendSemis / 12.0f);
    // Detune (d4): t = 8192 - v*16383 clamped; osc0 centre,
    // osc1 8192+t, osc2 8192-t (arpdco tune values /16384).
    float t = 8192.0f - clamp01(d[4]) * 16383.0f;
    if (t >= 8192.0f)
    {
        t = 8191.0f;
    }
    if (t <= -8191.0f)
    {
        t = -8191.0f;
    }
    const float tuneMul[3] = {arpTune(8192.0f / 16384.0f), arpTune((8192.0f + t) / 16384.0f),
                              arpTune((8192.0f - t) / 16384.0f)};
    // PulseWidth (d5): sends v/2, 3v/4, v; width = value*512.
    const float pwSend = clamp01(d[5]) * 16383.0f;
    const float width[3] = {(pwSend / 2.0f) / 16384.0f * 512.0f, (pwSend * 3.0f / 4.0f) / 16384.0f * 512.0f,
                            pwSend / 16384.0f * 512.0f};
    const float transp[3] = {1.0f, 2.0f, 0.5f};
    // DCO gains: osc0 fixed 1, osc1 = Treble d27, osc2 = Bass d26.
    const float oscGain[3] = {1.0f, clamp01(d[27]), clamp01(d[26])};
    // Mix gains into rightbuf: osc0 1.0, osc1/osc2 12.0.
    const float mixGain[3] = {1.0f, 12.0f, 12.0f};
    // Waveform pairs (roadrunnerMidiWF). Pair order per osc:
    // osc0 Mid (d9,d10), osc1 Treble (d11,d12), osc2 Bass (d7,d8).
    bool sawOn[3], sqrOn[3], triOn[3];
    {
        const bool a[3] = {d[9] > 0.5f, d[11] > 0.5f, d[7] > 0.5f};
        const bool b[3] = {d[10] > 0.5f, d[12] > 0.5f, d[8] > 0.5f};
        for (int o = 0; o < 3; ++o)
        {
            sawOn[o] = a[o];
            sqrOn[o] = b[o];
            // Both off: sine for Treble/Bass, silence for Mid.
            triOn[o] = !a[o] && !b[o] && o != 0;
            if (a[o] && b[o])
            {
                sawOn[o] = true;
                sqrOn[o] = true;
            }
        }
    }

    // Envelope: attack fixed 2/16383, sustain 0 (Configure),
    // decay d13, release d14, gain Volume d3, TouchSense d15.
    const float atk = 2.0f / 16383.0f;
    const float attackRate = std::pow(12.0f, 1.0f / (atk * atk * 10.0f * (float) sampleRate_));
    auto decayRate = [this](float v) {
        return 1.0f / std::pow(13.0f, 1.0f / (2.0f + v * v * v * (float) sampleRate_ * 10.0f));
    };
    const float decRate = decayRate(clamp01(d[13]));
    const float relRate = decayRate(clamp01(d[14]));
    const float sustainLevel = 1.0f; // sustain param 0
    const bool touch = d[15] > 0.5f;

    // LFO (lfo.c): Hz = 0.1 + v^3*20 (d1), triangle amp 1.
    const float lfoHz = 0.1f + std::pow(clamp01(d[1]), 3.0f) * 20.0f;
    const float lfoStep = lfoHz * 1024.0f / (float) sampleRate_;
    const float pwmScale = clamp01(d[6]) * 128.0f; // 126/3
    const float vibScale = clamp01(d[2]) * 0.25f;  // 126/7
    const float tremScale = clamp01(d[16]);        // 126/8
    const bool multiLfo = d[25] > 0.5f;            // 126/4

    // Bristol mix (osc1/osc2 at 12, env peak ~11) normalised.
    constexpr float kMix = 0.015f;

    for (int i = 0; i < frames; ++i)
    {
        const float globalLfo = lfoTri(lfoPhase_);
        lfoPhase_ += lfoStep;
        if (lfoPhase_ >= 1024.0f)
        {
            lfoPhase_ -= 1024.0f;
        }

        float sum = 0.0f;
        for (auto& v : voices_)
        {
            if (!v.active)
            {
                continue;
            }
            switch (v.envState)
            {
                case 1:
                    v.cgain *= attackRate;
                    if (v.cgain >= 12.0f)
                    {
                        v.cgain = 12.0f;
                        v.envState = 2;
                    }
                    break;
                case 2:
                    v.cgain *= decRate;
                    if (v.cgain <= sustainLevel)
                    {
                        v.cgain = sustainLevel;
                        v.envState = 3;
                    }
                    break;
                case 3:
                    break;
                case 4:
                    v.cgain *= relRate;
                    if (v.cgain <= 1.0f)
                    {
                        v.cgain = 1.0f;
                        v.envState = 0;
                        v.active = false;
                    }
                    break;
                default:
                    v.active = false;
                    break;
            }
            if (!v.active)
            {
                continue;
            }
            const float envGain = clamp01(d[3]) * (touch ? v.velocity : 1.0f);
            if (v.egain < envGain)
            {
                v.egain = std::min(envGain, v.egain + 0.01f);
            }
            else if (v.egain > envGain)
            {
                v.egain = std::max(envGain, v.egain - 0.01f);
            }

            float lfo;
            if (multiLfo)
            {
                lfo = lfoTri(v.lfoPhase);
                v.lfoPhase += lfoStep;
                if (v.lfoPhase >= 1024.0f)
                {
                    v.lfoPhase -= 1024.0f;
                }
            }
            else
            {
                lfo = globalLfo;
            }
            const float modBuf = lfo * pwmScale;
            // env buffer + tremelo merge, /12 normalisation
            const float env = ((v.cgain - 1.0f) * v.egain + lfo * tremScale) / 12.0f;

            const float baseFreq = 440.0f * std::pow(2.0f, ((float) v.note - 69.0f) / 12.0f) * gtune * bend;
            const float step = 1024.0f * baseFreq / (float) sampleRate_ + lfo * vibScale;

            float voiceSum = 0.0f;
            for (int o = 0; o < 3; ++o)
            {
                if (sawOn[o] || sqrOn[o] || triOn[o])
                {
                    const float pos = v.phase[o];
                    float osc = 0.0f;
                    if (sawOn[o])
                    {
                        osc += rampAt(pos);
                    }
                    if (sqrOn[o])
                    {
                        float w = width[o] + modBuf;
                        w = w < 50.0f ? 50.0f : (w > 975.0f ? 975.0f : w);
                        osc += rampAt(pos) - rampAt(pos + w);
                    }
                    if (triOn[o]) // io[5] sine, normalised
                    {
                        osc += std::sin(2.0f * kPi * pos / 1024.0f);
                    }
                    voiceSum += osc * oscGain[o] * mixGain[o];
                }
                v.phase[o] += step * transp[o] * tuneMul[o];
                v.phase[o] = bjWrap(v.phase[o], 1024.0f); // G18: bounded
            }
            sum += voiceSum * env * kMix;
        }
        mono[i] = sum;
    }

    renderFx(frames, mono, outL, outR);
}

void RoadrunnerVoice::renderFx(int frames, float* mono, float* outL, float* outR)
{
    const float* d = params_.d;

    // ---- effect[0] reverb (reverb.c) ----
    // DELAY d21 (resync on change), FEEDBACK reset 0.6 (d22's
    // routine is MidiNull in Bristol), CROSSOVER d23, WET d24,
    // LEFT/RIGHT gain 1.
    if (!revInit_ || revDelaySeen_ != d[21])
    {
        static const int primes[6] = {2999, 2331, 1893, 1097, 1051, 337};
        static const int mult[6] = {11, 13, 7, 19, 23, 29};
        for (int j = 0; j < 6; ++j)
        {
            revStart_[j] = revPtr_[j] = j * kDMax;
            int len = primes[j] * (int) ((float) mult[j] * clamp01(d[21]));
            if (len < 1)
            {
                len = 1;
            }
            if (len > kDMax)
            {
                len = kDMax;
            }
            revEnd_[j] = revStart_[j] + len;
        }
        revDelaySeen_ = d[21];
        revInit_ = true;
    }
    const float feedback = 0.6f * 0.5f;
    const float crossover = clamp01(d[23]) * 0.5f;
    const float wetDry = clamp01(d[24]);
    float* hist = revHist_.data();
    for (int i = 0; i < frames; ++i)
    {
        const float source = mono[i];
        float linedata = 0.0f;
        const float wet = (hist[revPtr_[4]] + hist[revPtr_[5]]) * 0.5f;
        for (int j = 0; j < 4; ++j)
        {
            linedata += hist[revPtr_[j]];
            hist[revPtr_[j]] = source * wetDry + (wet + hist[revPtr_[j]]) * feedback;
            if (++revPtr_[j] >= revEnd_[j])
            {
                revPtr_[j] = revStart_[j];
            }
        }
        mono[i] = source * 0.5f + (hist[revPtr_[4]] - linedata * 0.25f);
        hist[revPtr_[5]] = linedata * 0.25f - wet * crossover;
        if (++revPtr_[5] >= revEnd_[5])
        {
            revPtr_[5] = revStart_[5];
        }
        hist[revPtr_[4]] = linedata * 0.25f - wet * crossover;
        if (++revPtr_[4] >= revEnd_[4])
        {
            revPtr_[4] = revStart_[4];
        }
    }

    // ---- effect[1] Dimension chorus (dimensionD.c) ----
    // SPEED d17 (raw), DEPTH d18, SCAN d19, GAIN d20.
    const float speed = clamp01(d[17]);
    const float depth = clamp01(d[18]) * 1024.0f;
    const float gain = clamp01(d[20]) * 1.5f;
    const float scan = clamp01(d[19]) * 0.0005f * gain;
    for (int i = 0; i < frames; ++i)
    {
        const float source = mono[i];
        dimHist_[(size_t) dimIn_] = source;
        const int oi = (int) dimOut_;
        const float frac = dimOut_ - (float) oi;
        const float next = dimHist_[(size_t) ((oi + 1) & (kHistSize - 1))];
        const float value = dimHist_[(size_t) oi] + (next - dimHist_[(size_t) oi]) * frac;
        if (dimDir_ == 0)
        {
            if ((dimCg_ += scan) > gain)
            {
                dimDir_ = 1;
            }
        }
        else if ((dimCg_ -= scan) < 0.0f)
        {
            dimDir_ = 0;
        }
        if (scan == 0.0f)
        {
            outR[i] += source * (1.5f - gain) + value * gain;
            outL[i] += source * (1.5f - gain) + value * gain;
        }
        else
        {
            outR[i] += source * (1.5f - gain) + value * (gain - dimCg_);
            outL[i] += source * (1.5f - gain) + value * dimCg_;
        }
        dimHist_[(size_t) dimIn_] += value * gain * 0.5f;
        if (++dimIn_ >= kHistSize)
        {
            dimIn_ = 0;
        }
        dimOut_ = (float) dimIn_ - dimScanP_;
        dimOut_ = bjWrap(dimOut_, (float) kHistSize); // G18: bounded
        if ((dimScanR_ += speed) >= 1024.0f)
        {
            dimScanR_ -= 1024.0f;
        }
        dimScanP_ = (std::sin((float) ((int) dimScanR_) * 2.0f * kPi / 1024.0f) + 1.0f) * depth;
    }
}
