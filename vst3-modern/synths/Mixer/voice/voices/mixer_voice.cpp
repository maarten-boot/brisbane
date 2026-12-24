/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// mixer_voice.cpp — Bristol Mixer finished DSP (see header).
#include "mixer_voice.h"
#include "BjWrap.h" // Brisbane G18: bounded phase wrap
#include <algorithm>
#include <cmath>

namespace {
float clamp01(float v)
{
    return std::clamp(v, 0.0f, 1.0f);
}
bool on(float v)
{
    return v > 0.5f;
}
// Equal-power pan, knob 0=left 0.5=centre 1=right.
void panGains(float pan, float& gl, float& gr)
{
    float a = clamp01(pan) * 1.5707963f;
    gl = std::cos(a);
    gr = std::sin(a);
}
float coeffForTime(float seconds, double sr)
{
    if (seconds <= 0.0f)
    {
        return 0.0f;
    }
    return std::exp(-1.0f / (seconds * (float) sr));
}
} // namespace

float MixerVoice::defaultDevice(int index)
{
    if (index == 0)
    {
        return 0.5f; // master, mixConfigure value; gain law 2*v
    }
    if (index < 253)
    {
        int dev = index - 1;
        if (dev >= 240) // stereo bus: pan centre, faders down
        {
            return (dev % 3 == 0) ? 0.5f : 0.0f;
        }
        int bdev = dev % 30;
        if (bdev < 6)
        {
            return 0.5f; // igain/spd/dpt/m/pan/gain centred
        }
        if (bdev == kBusAlgo)
        {
            return 1.01f; // algorithm 0 = off (factory value)
        }
        if (bdev == kBusOut || bdev == kBusOut + 1)
        {
            return 1.01f; // outputs L/R (factory)
        }
        return 0.0f;
    }
    int chan = (index - 253) / 80;
    int dev = (index - 253) % 80;
    // Routing selections follow Bristol's factory default.mem
    // pattern (input = own channel, pre/post group of 4, FX
    // algorithm pairs, stereo bus 1, outputs L/R).
    if (dev < 16)
    {
        return dev == chan ? 1.01f : 0.0f;
    }
    if (dev >= kPreSelect && dev < kPreSelect + 4)
    {
        return (dev - kPreSelect) == chan / 4 ? 1.0f : 0.0f;
    }
    if (dev >= kDynSelect && dev < kDynSelect + 3)
    {
        return 0.0f; // dynamics off until selected
    }
    if (dev >= kFiltSelect && dev < kFiltSelect + 4)
    {
        return dev == kFiltSelect ? 1.01f : 0.0f; // filter off
    }
    if (dev >= kPostSelect && dev < kPostSelect + 4)
    {
        return (dev - kPostSelect) == chan / 4 ? 1.0f : 0.0f;
    }
    if (dev >= kFxSelect && dev < kFxSelect + 7)
    {
        return (dev - kFxSelect) == std::min(chan / 2, 6) ? 1.01f : 0.0f;
    }
    if (dev >= kGain && dev <= kPan)
    {
        switch (dev)
        {
            case kPreSend:
            case kPostSend:
            case kFxVol:
                return 0.0f; // sends/insert parked
            case kDynAtt:
                return 0.2f;
            case kPan:
                return chan == 0 ? 0.0f : chan == 1 ? 1.0f : 0.5f;
            default:
                return 0.5f; // gain/EQ/dyn/fx centred = unity/flat
        }
    }
    if (dev == kOutSelect || dev == kOutSelect + 1)
    {
        return 1.0f;
    }
    if (dev == kStereoBus)
    {
        return 1.01f;
    }
    if (dev == kVol)
    {
        return chan < 2 ? 1.0f : 0.0f; // strips 1/2 pass stereo
    }
    return 0.0f; // mute/solo/boost, other selects, display slot
}

MixerVoice::MixerVoice()
{
    setSampleRate(44100.0);
}

void MixerVoice::FxUnit::prepare(double sr)
{
    size_t n = (size_t) (sr * 2.0) + 16;
    bufL.assign(n, 0.0f);
    bufR.assign(n, 0.0f);
    // Schroeder comb/allpass lengths (samples at 44.1k, scaled).
    static const int combLen[4] = {1116, 1188, 1277, 1356};
    static const int apLen[2] = {556, 441};
    double scale = sr / 44100.0;
    for (int ch = 0; ch < 2; ++ch)
    {
        for (int i = 0; i < 4; ++i)
        {
            combs[ch][i].b.assign((size_t) std::max(16.0, combLen[i] * scale), 0.0f);
        }
        for (int i = 0; i < 2; ++i)
        {
            aps[ch][i].b.assign((size_t) std::max(16.0, apLen[i] * scale), 0.0f);
        }
    }
    clear();
}

void MixerVoice::FxUnit::clear()
{
    std::fill(bufL.begin(), bufL.end(), 0.0f);
    std::fill(bufR.begin(), bufR.end(), 0.0f);
    write = 0;
    lfoPhase = 0;
    lpL = lpR = 0;
    for (auto& ch : combs)
    {
        for (auto& c : ch)
        {
            std::fill(c.b.begin(), c.b.end(), 0.0f);
            c.i = 0;
            c.lp = 0;
        }
    }
    for (auto& ch : aps)
    {
        for (auto& a : ch)
        {
            std::fill(a.b.begin(), a.b.end(), 0.0f);
            a.i = 0;
        }
    }
}

void MixerVoice::FxUnit::tick(float inL, float inR, int algo, float spd, float dpt, float mix, double sr, float& outL,
                              float& outR)
{
    spd = clamp01(spd);
    dpt = clamp01(dpt);
    mix = clamp01(mix);
    float wetL = 0, wetR = 0;
    int n = (int) bufL.size();
    auto read = [&](const std::vector<float>& b, float delaySamp) {
        float pos = (float) write - delaySamp;
        pos = bjWrap(pos, (float) n); // G18: bounded
        int i0 = (int) pos % n;
        int i1 = (i0 + 1) % n;
        float frac = pos - std::floor(pos);
        return b[(size_t) i0] * (1 - frac) + b[(size_t) i1] * frac;
    };
    switch (algo)
    {
        case 0: // reverb: Schroeder combs + allpasses
        {
            float fb = 0.55f + spd * 0.40f;   // SPD = decay
            float damp = 0.15f + dpt * 0.70f; // DPT = damping
            float in[2] = {inL, inR};
            float wet[2] = {0, 0};
            for (int ch = 0; ch < 2; ++ch)
            {
                float sum = 0;
                for (int i = 0; i < 4; ++i)
                {
                    auto& c = combs[ch][i];
                    float y = c.b[(size_t) c.i];
                    c.lp += (1 - damp) * (y - c.lp);
                    c.b[(size_t) c.i] = in[ch] + c.lp * fb;
                    c.i = (c.i + 1) % (int) c.b.size();
                    sum += y;
                }
                float x = sum * 0.25f;
                for (int i = 0; i < 2; ++i)
                {
                    auto& a = aps[ch][i];
                    float y = a.b[(size_t) a.i];
                    float v = x + y * 0.5f;
                    a.b[(size_t) a.i] = v;
                    a.i = (a.i + 1) % (int) a.b.size();
                    x = y - v * 0.5f;
                }
                wet[ch] = x;
            }
            wetL = wet[0];
            wetR = wet[1];
            break;
        }
        case 1:
        case 6: // echo (feedback) / delay (longer, lighter fb)
        {
            float time = algo == 1 ? 0.03f + spd * spd * 0.72f : 0.05f + spd * 0.85f;
            float fb = dpt * (algo == 1 ? 0.85f : 0.45f);
            float d = time * (float) sr;
            wetL = read(bufL, d);
            wetR = read(bufR, d);
            lpL += 0.35f * (wetL - lpL);
            lpR += 0.35f * (wetR - lpR);
            bufL[(size_t) write] = inL + lpL * fb;
            bufR[(size_t) write] = inR + lpR * fb;
            break;
        }
        case 2:
        case 3:
        case 5: // chorus / flanger / vibrato
        {
            float rate = 0.08f + spd * spd * 6.0f; // SPD = LFO rate
            lfoPhase += rate / (float) sr;
            if (lfoPhase >= 1.0f)
            {
                lfoPhase -= 1.0f;
            }
            float lfo = std::sin(lfoPhase * 6.2831853f);
            float baseMs = algo == 2 ? 14.0f : algo == 3 ? 3.0f : 9.0f;
            float depthMs = (algo == 2 ? 9.0f : algo == 3 ? 2.6f : 6.0f) * dpt;
            float dL = (baseMs + depthMs * lfo) * 0.001f * (float) sr;
            float dR = (baseMs - depthMs * lfo) * 0.001f * (float) sr;
            wetL = read(bufL, std::max(1.0f, dL));
            wetR = read(bufR, std::max(1.0f, dR));
            float fb = algo == 3 ? dpt * 0.7f : 0.0f;
            bufL[(size_t) write] = inL + wetL * fb;
            bufR[(size_t) write] = inR + wetR * fb;
            if (algo == 5) // vibrato is fully wet at AMT/M = 1
            {              /* mix below handles it */
            }
            break;
        }
        case 4: // tremolo
        {
            float rate = 0.1f + spd * spd * 14.0f;
            lfoPhase += rate / (float) sr;
            if (lfoPhase >= 1.0f)
            {
                lfoPhase -= 1.0f;
            }
            float lfo = 0.5f + 0.5f * std::sin(lfoPhase * 6.2831853f);
            float g = 1.0f - dpt * lfo;
            wetL = inL * g;
            wetR = inR * g;
            bufL[(size_t) write] = inL;
            bufR[(size_t) write] = inR;
            break;
        }
        default:
            wetL = inL;
            wetR = inR;
            bufL[(size_t) write] = inL;
            bufR[(size_t) write] = inR;
            break;
    }
    if (algo == 0)
    {
        bufL[(size_t) write] = inL;
        bufR[(size_t) write] = inR;
    }
    write = (write + 1) % n;
    outL = inL * (1 - mix) + wetL * mix;
    outR = inR * (1 - mix) + wetR * mix;
}

void MixerVoice::setSampleRate(double sr)
{
    sr_ = sr > 0 ? sr : 44100.0;
    for (auto& s : strips_)
    {
        s.fx.prepare(sr_);
    }
    for (auto& b : buses_)
    {
        b.fx.prepare(sr_);
    }
    update(p_);
}

void MixerVoice::reset()
{
    for (auto& s : strips_)
    {
        s.bass.clear();
        s.mid.clear();
        s.treble.clear();
        s.filt.clear();
        s.fx.clear();
        s.env = 0;
        s.dynGain = 1;
        s.hold = 0;
    }
    for (auto& b : buses_)
    {
        b.fx.clear();
    }
    peak_ = 0;
}

int MixerVoice::radio(int base, int count) const
{
    for (int i = 0; i < count; ++i)
    {
        if (on(dev(base + i)))
        {
            return i;
        }
    }
    return -1;
}

namespace {
// RBJ biquad coefficient helpers.
void shelf(MixerVoice::Biquad& q, double sr, float freq, float gainDb, bool high)
{
    float A = std::pow(10.0f, gainDb / 40.0f);
    float w = 6.2831853f * freq / (float) sr;
    float cw = std::cos(w), sw = std::sin(w);
    float alpha = sw / 2.0f * std::sqrt(2.0f);
    float sq = 2.0f * std::sqrt(A) * alpha;
    float b0, b1, b2, a0, a1, a2;
    if (!high)
    {
        b0 = A * ((A + 1) - (A - 1) * cw + sq);
        b1 = 2 * A * ((A - 1) - (A + 1) * cw);
        b2 = A * ((A + 1) - (A - 1) * cw - sq);
        a0 = (A + 1) + (A - 1) * cw + sq;
        a1 = -2 * ((A - 1) + (A + 1) * cw);
        a2 = (A + 1) + (A - 1) * cw - sq;
    }
    else
    {
        b0 = A * ((A + 1) + (A - 1) * cw + sq);
        b1 = -2 * A * ((A - 1) + (A + 1) * cw);
        b2 = A * ((A + 1) + (A - 1) * cw - sq);
        a0 = (A + 1) - (A - 1) * cw + sq;
        a1 = 2 * ((A - 1) - (A + 1) * cw);
        a2 = (A + 1) - (A - 1) * cw - sq;
    }
    q.b0 = b0 / a0;
    q.b1 = b1 / a0;
    q.b2 = b2 / a0;
    q.a1 = a1 / a0;
    q.a2 = a2 / a0;
}
void peak(MixerVoice::Biquad& q, double sr, float freq, float gainDb, float Q)
{
    float A = std::pow(10.0f, gainDb / 40.0f);
    float w = 6.2831853f * freq / (float) sr;
    float cw = std::cos(w);
    float alpha = std::sin(w) / (2.0f * Q);
    float b0 = 1 + alpha * A, b1 = -2 * cw, b2 = 1 - alpha * A;
    float a0 = 1 + alpha / A, a1 = -2 * cw, a2 = 1 - alpha / A;
    q.b0 = b0 / a0;
    q.b1 = b1 / a0;
    q.b2 = b2 / a0;
    q.a1 = a1 / a0;
    q.a2 = a2 / a0;
}
void filter(MixerVoice::Biquad& q, double sr, float freq, float Q, int type) // 1 LP 2 HP 3 BP
{
    freq = std::clamp(freq, 20.0f, (float) sr * 0.45f);
    float w = 6.2831853f * freq / (float) sr;
    float cw = std::cos(w);
    float alpha = std::sin(w) / (2.0f * Q);
    float b0, b1, b2;
    if (type == 1)
    {
        b0 = (1 - cw) / 2;
        b1 = 1 - cw;
        b2 = b0;
    }
    else if (type == 2)
    {
        b0 = (1 + cw) / 2;
        b1 = -(1 + cw);
        b2 = b0;
    }
    else
    {
        b0 = alpha;
        b1 = 0;
        b2 = -alpha;
    }
    float a0 = 1 + alpha, a1 = -2 * cw, a2 = 1 - alpha;
    q.b0 = b0 / a0;
    q.b1 = b1 / a0;
    q.b2 = b2 / a0;
    q.a1 = a1 / a0;
    q.a2 = a2 / a0;
}
} // namespace

void MixerVoice::update(const Params& p)
{
    p_ = p;
    anySolo_ = false;
    for (int c = 0; c < kChans; ++c)
    {
        if (on(dev(chanIndex(c, kSolo))))
        {
            anySolo_ = true;
        }
    }
    for (int c = 0; c < kChans; ++c)
    {
        auto& s = strips_[c];
        float bassDb = (clamp01(dev(chanIndex(c, kBass))) - 0.5f) * 30.0f;
        float midDb = (clamp01(dev(chanIndex(c, kMid))) - 0.5f) * 30.0f;
        float trebDb = (clamp01(dev(chanIndex(c, kTreble))) - 0.5f) * 30.0f;
        float bFreq = 40.0f * std::pow(25.0f, clamp01(dev(chanIndex(c, kBFreq))));   // 40..1000
        float tFreq = 1000.0f * std::pow(16.0f, clamp01(dev(chanIndex(c, kTFreq)))); // 1k..16k
        shelf(s.bass, sr_, bFreq, bassDb, false);
        peak(s.mid, sr_, 1000.0f, midDb, 1.0f);
        shelf(s.treble, sr_, tFreq, trebDb, true);
        int f = radio(chanIndex(c, kFiltSelect), 4);
        if (f == 1)
        {
            filter(s.filt, sr_, 100.0f * std::pow(160.0f, clamp01(dev(chanIndex(c, kTFreq)))), 0.707f, 1);
        }
        else if (f == 2)
        {
            filter(s.filt, sr_, 20.0f * std::pow(100.0f, clamp01(dev(chanIndex(c, kBFreq)))), 0.707f, 2);
        }
        else if (f == 3)
        {
            filter(s.filt, sr_, 100.0f * std::pow(80.0f, clamp01(dev(chanIndex(c, kTFreq)))),
                   0.5f + clamp01(dev(chanIndex(c, kMid))) * 8.0f, 3);
        }
        else
        {
            s.filt.b0 = 1;
            s.filt.b1 = s.filt.b2 = 0;
            s.filt.a1 = s.filt.a2 = 0;
        }
    }
}

void MixerVoice::process(float* left, float* right, int num)
{
    float master = clamp01(dev(0)) * 2.0f;
    float peak = peak_ * 0.999f;
    for (int i = 0; i < num; ++i)
    {
        float inL = left[i], inR = right[i];
        float busIn[kBuses] = {};
        float vbusL[kVbuses] = {}, vbusR[kVbuses] = {};
        float outL = 0, outR = 0;

        for (int c = 0; c < kChans; ++c)
        {
            int base = chanIndex(c, 0);
            int input = radio(base + kInSelect, 16);
            float src = input == 0 ? inL : input == 1 ? inR : 0.0f;
            auto& s = strips_[c];
            float x = src * clamp01(dev(base + kGain)) * 2.0f;

            // Pre-send tap (before dynamics/EQ/FX).
            float pre = x * clamp01(dev(base + kPreSend));
            for (int b = 0; b < 4; ++b)
            {
                if (on(dev(base + kPreSelect + b)))
                {
                    busIn[b] += pre;
                }
            }

            // Dynamics.
            int dyn = radio(base + kDynSelect, 3);
            if (dyn >= 0)
            {
                float sens = clamp01(dev(base + kDynSens));
                float thr = 0.9f - sens * 0.85f; // SNS: higher = lower thr
                float attT = 0.0001f + std::pow(clamp01(dev(base + kDynAtt)), 2.0f) * 0.25f;
                float decT = 0.01f + std::pow(clamp01(dev(base + kDynDec)), 2.0f) * 1.0f;
                float sus = clamp01(dev(base + kDynSus));
                float relT = 0.01f + std::pow(clamp01(dev(base + kDynRel)), 2.0f) * 1.5f;
                float level = std::abs(x);
                float ca = coeffForTime(attT, sr_);
                float cd = coeffForTime(decT, sr_);
                s.env = level > s.env ? ca * s.env + (1 - ca) * level : cd * s.env + (1 - cd) * level;
                float target = 1.0f;
                if (dyn == 0) // compressor, SUST = ratio amount
                {
                    if (s.env > thr && s.env > 0.0f)
                    {
                        float ratio = 1.0f + sus * 11.0f;
                        target = std::pow(thr / s.env, 1.0f - 1.0f / ratio);
                    }
                }
                else if (dyn == 1) // gate, SUST = floor, DEC = hold
                {
                    if (s.env > thr)
                    {
                        s.hold = decT * (float) sr_;
                    }
                    else if (s.hold > 0)
                    {
                        s.hold -= 1.0f;
                    }
                    target = (s.env > thr || s.hold > 0) ? 1.0f : sus * 0.5f;
                }
                else // limiter, SUST = makeup gain
                {
                    if (s.env > thr && s.env > 0.0f)
                    {
                        target = thr / s.env;
                    }
                    target *= 1.0f + sus;
                }
                float cr = coeffForTime(target < s.dynGain ? attT : relT, sr_);
                s.dynGain = cr * s.dynGain + (1 - cr) * target;
                x *= s.dynGain;
            }

            // EQ + filter select.
            x = s.bass.tick(x);
            x = s.mid.tick(x);
            x = s.treble.tick(x);
            x = s.filt.tick(x);

            // FX insert (mono; AMT = wet mix).
            int fx = radio(base + kFxSelect, 7);
            float fxAmt = clamp01(dev(base + kFxVol));
            if (fx >= 0 && fxAmt > 0.0f)
            {
                float oL, oR;
                s.fx.tick(x, x, fx, dev(base + kFxSpd), dev(base + kFxDpt), fxAmt, sr_, oL, oR);
                x = oL;
            }
            else
            {
                float oL, oR; // keep delay lines fed for tails
                s.fx.tick(x, x, fx >= 0 ? fx : 6, dev(base + kFxSpd), dev(base + kFxDpt), 0.0f, sr_, oL, oR);
            }

            // Post-send tap.
            float post = x * clamp01(dev(base + kPostSend));
            for (int b = 0; b < 4; ++b)
            {
                if (on(dev(base + kPostSelect + b)))
                {
                    busIn[4 + b] += post;
                }
            }

            bool muted = on(dev(base + kMute)) || (anySolo_ && !on(dev(base + kSolo)));
            if (muted)
            {
                continue;
            }
            float y = x * clamp01(dev(base + kVol));
            if (on(dev(base + kBoost)))
            {
                y *= 2.0f;
            }
            float gl, gr;
            panGains(dev(base + kPan), gl, gr);
            float yL = y * gl, yR = y * gr;
            if (on(dev(base + kOutSelect)))
            {
                outL += yL;
            }
            if (on(dev(base + kOutSelect + 1)))
            {
                outR += yR;
            }
            int vb = radio(base + kStereoBus, 4);
            if (vb >= 0)
            {
                vbusL[vb] += yL;
                vbusR[vb] += yR;
            }
        }

        // FX busses PRE1-4 / POST1-4.
        for (int b = 0; b < kBuses; ++b)
        {
            int base = busIndex(b, 0);
            float x = busIn[b] * clamp01(dev(base + kBusIGain)) * 2.0f;
            int algo = radio(base + kBusAlgo, 8); // 0=off, 1..7 fx
            float oL, oR;
            buses_[b].fx.tick(x, x, algo > 0 ? algo - 1 : 6, dev(base + kBusSpd), dev(base + kBusDpt),
                              algo > 0 ? dev(base + kBusM) : 0.0f, sr_, oL, oR);
            float gl, gr;
            panGains(dev(base + kBusPan), gl, gr);
            float g = clamp01(dev(base + kBusGain)) * 2.0f;
            if (on(dev(base + kBusOut)))
            {
                outL += oL * gl * g;
            }
            if (on(dev(base + kBusOut + 1)))
            {
                outR += oR * gr * g;
            }
        }

        // Stereo busses: pan knob (balance) + L/R faders.
        for (int v = 0; v < kVbuses; ++v)
        {
            float pan = clamp01(dev(vbusIndex(v, 0)));
            float bl = pan <= 0.5f ? 1.0f : 1.0f - (pan - 0.5f) * 2.0f;
            float br = pan >= 0.5f ? 1.0f : pan * 2.0f;
            outL += vbusL[v] * bl * clamp01(dev(vbusIndex(v, 1)));
            outR += vbusR[v] * br * clamp01(dev(vbusIndex(v, 2)));
        }

        outL *= master;
        outR *= master;
        left[i] = outL;
        right[i] = outR;
        peak = std::max(peak, std::max(std::abs(outL), std::abs(outR)));
    }
    peak_ = peak;
}
