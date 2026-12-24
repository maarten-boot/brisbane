/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// bme700_voice.cpp — see bme700_voice.h. Bristol internal
// levels kept (VPO 12, mixscaler 32, filter V2/OV2); one
// output gain-staging constant at the end.
#include "bme700_voice.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr float kPi = 3.14159265358979f;
float clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}
bool on(float v)
{
    return v > 0.5f;
}
// Output gain staging (baudio->gain equivalent): Bristol
// internal level -> plugin level, set by measurement so
// the factory memory sits at a sane RMS/peak.
constexpr float kOutGain = 1.0f / 8192.0f;
} // namespace

void Bme700Voice::setSampleRate(double sr)
{
    sampleRate_ = sr > 0.0 ? sr : 44100.0;
}

void Bme700Voice::noteOn(int note, float velocity)
{
    Voice* slot = nullptr;
    for (auto& v : voices_)
    {
        if (v.active && v.note == note && v.gate)
        {
            slot = &v;
        }
    }
    if (slot == nullptr)
    {
        for (auto& v : voices_)
        {
            if (!v.active)
            {
                slot = &v;
                break;
            }
        }
    }
    if (slot == nullptr)
    {
        // Oldest releasing, else oldest.
        for (auto& v : voices_)
        {
            if (!v.gate && (slot == nullptr || v.age < slot->age))
            {
                slot = &v;
            }
        }
        if (slot == nullptr)
        {
            for (auto& v : voices_)
            {
                if (slot == nullptr || v.age < slot->age)
                {
                    slot = &v;
                }
            }
        }
    }
    const float keepFreq = slot->active && slot->cfreq > 0.0f ? slot->cfreq : lastFreq_;
    *slot = Voice{};
    slot->active = true;
    slot->gate = true;
    slot->note = note;
    slot->velocity = velocity;
    slot->age = ++ageCounter_;
    slot->cfreq = keepFreq; // glide source if reused
    // LFO sync (lfo.c param 1): reset phase on keyon.
    const float* d = params_.d;
    if (on(d[44]) && !on(d[43]))
    {
        lfoPhase_[0] = 0.0f;
    }
    if (on(d[46]) && !on(d[45]))
    {
        lfoPhase_[1] = 0.0f;
    }
    lastFreq_ = 440.0f * std::pow(2.0f, ((float) note - 69.0f) / 12.0f);
}

void Bme700Voice::noteOff(int note)
{
    for (auto& v : voices_)
    {
        if (v.active && v.note == note)
        {
            v.gate = false;
        }
    }
}

void Bme700Voice::allNotesOff(bool soundOff)
{
    for (auto& v : voices_)
    {
        v.gate = false;
        if (soundOff)
        {
            v.active = false;
        }
    }
}

bool Bme700Voice::isActive() const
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

// nro.c genSquareTendency / genSquare2Tendency (sync input
// is zerobuf in bristolbme700.c, so no sync branch).
// fb = samples per half cycle * tr, mb = pwm buffer value.
float Bme700Voice::genSquare(Tendency& t, float fb, float mb, bool sqr2, float drain) const
{
    constexpr float kRamp = 8.0f, kU = 12.0f, kL = -12.0f;
    t.cfc += 1.0f;
    if (t.climit > 0)
    {
        if (t.cfc > fb * mb)
        {
            t.flags = ((t.ls -= kRamp * (t.cfc - fb * mb)) < kL) ? 2 : 1;
            t.climit = kL;
        }
        else
        {
            switch (t.flags)
            {
                case 1:
                    if ((t.ls += kRamp) > kU)
                    {
                        t.flags = 2;
                    }
                    break;
                case 2:
                    t.ls = kU;
                    t.flags = 3;
                    break;
                default:
                    if (sqr2)
                    {
                        t.ls -= (t.climit + t.ls) * drain;
                    }
                    else
                    {
                        t.ls *= drain;
                    }
                    break;
            }
        }
    }
    else
    {
        if (t.cfc > fb)
        {
            t.cfc -= fb;
            t.flags = ((t.ls += kRamp * t.cfc) > kU) ? 2 : 1;
            t.climit = kU;
        }
        else
        {
            switch (t.flags)
            {
                case 1:
                    if ((t.ls -= kRamp) < kL)
                    {
                        t.flags = 2;
                    }
                    break;
                case 2:
                    t.ls = kL;
                    t.flags = 3;
                    break;
                default:
                    if (sqr2)
                    {
                        t.ls -= (t.climit + t.ls) * drain;
                    }
                    else
                    {
                        t.ls *= drain;
                    }
                    break;
            }
        }
    }
    return t.ls;
}

// envelope.c operate(), per sample. Output (cgain-1)*egain
// in Bristol units (peak ~11*gain, sustain max 12*gain).
float Bme700Voice::runEnv(Env& e, bool gate, float velocity, float attack, float decay, bool sustainMax, float gain,
                          float velTrack, bool rezero) const
{
    if (gate && !e.gateOn)
    {
        e.gateOn = true;
        // Polyphonic (voicecount > 1): rezero on keyon.
        e.cgain = 1.0f;
        (void) rezero;
        e.state = 1;
    }
    else if (!gate && e.gateOn)
    {
        e.gateOn = false;
        e.state = 4;
    }
    // Gain: param4 * velocity * param5 + (1-param5) when
    // velocity tracking int is on (param5 float != 0).
    float target = gain;
    if (velTrack != 0.0f)
    {
        target = gain * velocity * velTrack + (1.0f - velTrack);
    }
    if (e.egain < target)
    {
        e.egain = std::min(target, e.egain + 0.01f);
    }
    else if (e.egain > target)
    {
        e.egain = std::max(target, e.egain - 0.01f);
    }

    const float sr = (float) sampleRate_;
    switch (e.state)
    {
        case 1: // attack: gainTable[16383*a^2].rate
        {
            const float a = clamp01(attack);
            int idx = (int) (16383.0f * a * a);
            if (idx < 1)
            {
                idx = 1;
            }
            const float rate = std::pow(12.0f, 16383.0f / ((float) idx * 10.0f * sr));
            e.cgain *= rate;
            if (e.cgain >= 12.0f)
            {
                e.state = 2;
            }
            break;
        }
        case 2: // decay to sustain (1 or 13)
        {
            const float v = clamp01(decay);
            const float rate = 1.0f / std::pow(13.0f, 1.0f / (2.0f + v * v * v * sr * 10.0f));
            e.cgain *= rate;
            const float sustain = sustainMax ? 13.0f : 1.0f;
            if (e.cgain <= sustain)
            {
                e.state = 3;
            }
            break;
        }
        case 3:
            e.cgain = sustainMax ? 13.0f : 1.0f;
            break;
        case 4: // release (same rate law, decay knob)
        {
            const float v = clamp01(decay);
            const float rate = 1.0f / std::pow(13.0f, 1.0f / (2.0f + v * v * v * sr * 10.0f));
            e.cgain *= rate;
            if (e.cgain <= 1.0f)
            {
                e.cgain = 1.0f;
                e.state = 0;
            }
            break;
        }
        default:
            return 0.0f;
    }
    return (e.cgain - 1.0f) * e.egain;
}

// filter2.c huovilainen24R (rob2=false, resonator type 4)
// and huovilainen24ROB2 (rob2=true, main type 3), mode 0
// (bfiltertype default): TANH(v)=v, TANHFEED = sqrt form.
float Bme700Voice::runFilter(Filter& f, bool rob2, float in, float mod, float cutoff, float resonance, float modAmt,
                             float tracking, float remix, float cfreq) const
{
    const float sr = (float) sampleRate_;
    const float res = rob2 ? resonance * 0.30f : resonance;
    const float modCoeff = modAmt * modAmt * 0.02f;
    const float mix = rob2 ? remix : remix * 0.5f;
    const float coff = ((cutoff * cutoff) * (1.0f - tracking) * 20000.0f + tracking * 4.0f * cfreq) / sr;
    float kfc = coff + mod * modCoeff;
    const float lim = 20000.0f / (sr * 2.0f);
    if (kfc > lim)
    {
        kfc = lim;
    }
    else if (kfc < 0.0f)
    {
        kfc = 0.0f;
    }
    const float kfcr = kfc * (kfc * (1.8730f * kfc + 0.4955f) - 0.6490f) + 0.9988f;
    const float kacr = kfc * (-3.9364f * kfc + 1.8409f) + 0.9968f;
    const float k2vg = 1.0f - std::exp(-2.0f * kPi * kfcr * kfc * 0.5f);
    constexpr float kV2 = 40000.0f, kOV2 = 0.000025f;
    auto tanhFeed = [](float v) { return (v + 1e-10f) / std::sqrt(1.0f + v * v); };
    // Denormal noise injection (filter2.c dngx, param8=0.1).
    const float dng = 0.1f * 0.0000001f;
    for (int os = 0; os < 2; ++os)
    {
        float input = in;
        if (os == 1)
        {
            dngx1_ ^= dngx2_;
            input = in + (float) dngx2_ * dng;
            dngx2_ += dngx1_;
        }
        f.ay1 = f.az1 + k2vg * (tanhFeed(input * kOV2 - 4.0f * res * f.amf * kacr) - f.az1);
        f.az1 = f.ay1;
        f.ay2 = f.az2 + k2vg * (f.ay1 - f.az2);
        f.az2 = f.ay2;
        f.ay3 = f.az3 + k2vg * (f.ay2 - f.az3);
        f.az3 = f.ay3;
        f.ay4 = f.az4 + k2vg * (f.ay3 - f.az4);
        f.az4 = f.ay4;
        if (rob2)
        {
            f.amf = (f.ay4 + f.az5 + (-f.ay1 - f.az2 + f.ay3 + f.az4 - f.ay2 - f.az3) * mix) * 0.5f;
        }
        else
        {
            f.amf = (f.ay4 + f.az5) * 0.5f;
        }
        f.az5 = f.ay4;
    }
    if (rob2)
    {
        return f.amf * kV2;
    }
    return kV2 * (f.amf + (-f.ay3 - f.az4 + f.ay2 + f.az3 - f.ay1 - f.az2) * mix) * 0.5f;
}

void Bme700Voice::render(int frames, float* outL, float* outR)
{
    const float* d = params_.d;
    const float sr = (float) sampleRate_;
    const float gtune = 1.0f + (std::pow(2.0f, 1.0f / 12.0f) - 1.0f) * (clamp01(d[75]) * 2.0f - 1.0f);
    const float bendMul = std::pow(2.0f, params_.bendSemis / 12.0f);
    const float glideSec = on(d[12]) ? clamp01(d[8]) * clamp01(d[8]) * 5.0f : 0.0f;
    // LFO rates (lfofreq inverted, lfo.c param 0/4/5).
    auto lfoHz = [&](int which) {
        const float rate = 1.0f - clamp01(d[which == 0 ? 1 : 2]);
        const float lower = which == 0 ? 0.01f + 0.5f * clamp01(d[47]) : 0.035f;
        const float upper = 5.0f + 195.0f * 0.5f;
        return lower + rate * rate * rate * upper;
    };
    const float lfoStep[2] = {lfoHz(0) / sr, lfoHz(1) / sr};
    auto lfoTri = [](float phase) {
        const float p = phase - std::floor(phase);
        return p < 0.5f ? -1.0f + 4.0f * p : 3.0f - 4.0f * p;
    };
    auto lfoSqr = [](float phase) {
        const float p = phase - std::floor(phase);
        return p < 0.5f ? 2.0f / 3.0f : -2.0f / 3.0f;
    };
    // Footage (brightonBME700.c footage()).
    float harm[3] = {0.0f, 0.0f, 0.0f}; // H16 H8 H4 levels
    float transposeSemis = 12.0f, detune = 0.0f;
    if (on(d[49]))
    {
        harm[1] = 1.0f;
        if (!on(d[15]))
        {
            detune = clamp01(d[48]) * clamp01(d[48]);
            if (!on(d[16]))
            {
                harm[2] = 1.0f; // 4'
            }
            else
            {
                harm[0] = 1.0f; // 16'
            }
        }
    }
    else
    {
        harm[1] = 1.0f;
        transposeSemis = 12.0f;
        if (!on(d[15]))
        {
            transposeSemis = on(d[16]) ? 0.0f : 24.0f;
        }
    }
    const float transpose = std::pow(2.0f, transposeSemis / 12.0f);
    // PWM (pwm()): pw param, mod amount, man/env flags.
    const bool pwmMan = on(d[13]);
    const bool pwmEnv = on(d[14]);
    const float pwParam = pwmMan ? clamp01(d[9]) * 0.5f : 0.5f;
    const float pwmAmt = clamp01(d[9]) * 0.9f * 0.5f; // 126/29 -> *0.5
    const float drain = 1.0f - clamp01(d[11]);        // Shape -> DRAIN
    // Resonator (resFilter()).
    const float resCut =
        0.10f + 0.80f * ((on(d[19]) ? 0.0312500f : 0.0f) + (on(d[20]) ? 0.062500f : 0.0f) +
                         (on(d[21]) ? 0.12500f : 0.0f) + (on(d[22]) ? 0.2500f : 0.0f) + (on(d[23]) ? 0.500f : 0.0f));
    const float resRes = clamp01(on(d[18]) ? d[52] : d[54]);
    const float resMixRemix = clamp01(on(d[18]) ? d[53] : d[55]);
    const float oscmix = clamp01(d[17]) * 32.0f;
    const float resmix = clamp01(d[39]) * 32.0f;
    const float vibra = clamp01(d[10]) * clamp01(d[10]) * 96.0f;
    const float vibramix = clamp01(d[5]);
    const float fModmix = clamp01(d[35]) * 3.0f;
    const float aModmix = clamp01(d[40]);
    const float volume = clamp01(d[76]) * 0.025625f;

    for (int i = 0; i < frames; ++i)
    {
        // Global LFOs / noise (preops) advance once.
        float gTri[2], gSqr[2];
        for (int w = 0; w < 2; ++w)
        {
            gTri[w] = lfoTri(lfoPhase_[w]);
            gSqr[w] = lfoSqr(lfoPhase_[w]);
            if (!on(d[w == 0 ? 43 : 45]))
            {
                lfoPhase_[w] += lfoStep[w];
            }
        }
        float gNoise = 0.0f;
        if (!on(d[64]))
        {
            nx1_ ^= nx2_;
            gNoise = (float) nx2_ * (1e-6f * 0.0001f);
            nx2_ += nx1_;
            if (on(d[50]))
            {
                gNoise = (noiseCoff_ += (gNoise - noiseCoff_) * clamp01(d[51]));
            }
        }

        float sum = 0.0f;
        for (auto& v : voices_)
        {
            if (!v.active)
            {
                continue;
            }
            float tri[2], sqr[2];
            for (int w = 0; w < 2; ++w)
            {
                if (on(d[w == 0 ? 43 : 45]))
                {
                    tri[w] = lfoTri(v.lfoPhase[w]);
                    sqr[w] = lfoSqr(v.lfoPhase[w]);
                    v.lfoPhase[w] += lfoStep[w];
                }
                else
                {
                    tri[w] = gTri[w];
                    sqr[w] = gSqr[w];
                }
            }
            const float env1 = runEnv(v.env[0], v.gate, v.velocity, d[25], d[26], on(d[24]), clamp01(d[58]),
                                      clamp01(d[56]), on(d[57]));
            const float env2 = runEnv(v.env[1], v.gate, v.velocity, d[28], d[29], on(d[27]), clamp01(d[61]),
                                      clamp01(d[59]), on(d[60]));
            // Frequency + glide + vibrato (Hz, bufmerge).
            const float dfreq = 440.0f * std::pow(2.0f, ((float) v.note - 69.0f) / 12.0f) * gtune * bendMul;
            if (v.cfreq <= 0.0f || glideSec <= 0.0f)
            {
                v.cfreq = dfreq;
            }
            else if (v.cfreq != dfreq)
            {
                const float mult = std::exp(std::log(dfreq / v.cfreq) / (glideSec * sr));
                v.cfreq *= mult;
                if ((mult > 1.0f && v.cfreq > dfreq) || (mult < 1.0f && v.cfreq < dfreq))
                {
                    v.cfreq = dfreq;
                }
            }
            float freq = v.cfreq;
            const float vibSrc1 = !on(d[4]) ? env1 // 126/10 inverted
                                            : (on(d[0]) ? tri[0] : sqr[0]);
            const float vibSrc2 = on(d[3]) ? tri[1] : sqr[1];
            freq += vibSrc1 * (1.0f - vibramix) * vibra + vibSrc2 * vibramix * vibra;
            if (freq < 1.0f)
            {
                freq = 1.0f;
            }
            // PWM buffer.
            float pwmMod = 0.0f;
            if (!pwmMan)
            {
                if (pwmEnv)
                {
                    pwmMod = env1 * pwmAmt;
                }
                else
                {
                    pwmMod = (on(d[7]) ? tri[0] : sqr[0]) * pwmAmt;
                    if (!on(d[6])) // PWM_DOUBLE inverted (126/14)
                    {
                        pwmMod += (on(d[7]) ? tri[1] : sqr[1]) * pwmAmt;
                    }
                }
            }
            float pwmb = pwmMod + std::min(0.9f, std::max(0.1f, pwParam));
            if (pwmb > 0.9f)
            {
                pwmb = 0.9f;
            }
            // NRO tendencies: fb = sr/(freq*2), tr per harm.
            const float fb = sr / (freq * 2.0f);
            static constexpr float kTrNum[3] = {8.0f, 4.0f, 2.0f};
            static constexpr float kDt[3] = {0.043f, 0.073f, 0.029f};
            float osc = 0.0f;
            for (int h = 0; h < 3; ++h)
            {
                const float gn = harm[h] * 4.0f; // *4, square level 1
                if (gn == 0.0f)
                {
                    continue;
                }
                const float tr = kTrNum[h] / transpose + kDt[h] * detune;
                osc += genSquare(v.tend[h], fb * tr, pwmb, h == 0, drain) * gn;
            }
            float noise = gNoise;
            if (on(d[64]))
            {
                nx1_ ^= nx2_;
                noise = (float) nx2_ * (1e-6f * 0.0001f);
                nx2_ += nx1_;
                if (on(d[50]))
                {
                    noise = (v.noiseCoff += (noise - v.noiseCoff) * clamp01(d[51]));
                }
            }
            const float oscbuf = osc * oscmix + noise * (32.0f - oscmix) * 32.0f;
            const float resbuf =
                runFilter(v.filt[0], false, oscbuf, 0.0f, resCut, resRes, 1.0f, 0.0f, resMixRemix, v.cfreq);
            // Filter mod scratch.
            float fScratch = env1 * (1.0f - clamp01(d[30])) * fModmix + env2 * clamp01(d[30]) * fModmix;
            if (!on(d[38]))
            {
                const float src = on(d[37]) ? (on(d[36]) ? tri[0] : sqr[0]) : (on(d[36]) ? tri[1] : sqr[1]);
                fScratch += src * (3.0f - fModmix);
            }
            const float tracking = on(d[38]) ? clamp01(d[62]) : 0.0f;
            float filtbuf = runFilter(v.filt[1], true, oscbuf, fScratch, clamp01(d[33]), clamp01(d[32]), clamp01(d[34]),
                                      tracking, clamp01(d[63]), v.cfreq);
            filtbuf = filtbuf * (32.0f - resmix) + resbuf * resmix;
            // Amp mod scratch + DCA.
            float aScratch = env1 * (1.0f - clamp01(d[31])) * aModmix + env2 * clamp01(d[31]) * aModmix;
            const float tremSrc = on(d[41]) ? (on(d[42]) ? tri[0] : sqr[0]) : (on(d[42]) ? tri[1] : sqr[1]);
            aScratch += tremSrc * (1.0f - aModmix) * 4.0f;
            sum += filtbuf * aScratch;
            if (!v.gate && v.env[0].state == 0 && v.env[1].state == 0)
            {
                v.active = false;
            }
        }
        const float out = sum * volume * kOutGain;
        outL[i] = out;
        outR[i] = out;
    }
}
