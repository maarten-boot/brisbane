/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// filter_engine.cpp — Bristol DCF (filter.c) engine.
// See filter_engine.h for the port notes and the deliberate deviations.
#include "filter_engine.h"

namespace bristolfilter {

Filter::Filter() = default;

void Filter::reset()
{
    bout_ = 0.0f;
    output_ = 0.0f;
    velocity_ = 0.0f;
    delay1_ = delay2_ = delay3_ = delay4_ = 0.0f;
    out1_ = out2_ = out3_ = out4_ = 0.0f;
    az1_ = az2_ = az3_ = az4_ = az5_ = 0.0f;
    ay1_ = ay2_ = ay3_ = ay4_ = 0.0f;
    amf_ = 0.0f;
    dngx1_ = 0x67452301;
    dngx2_ = 0xefcdab89;
    lastTrigger_ = 0.0f;
}

float Filter::effectiveCutoff() const
{
    // filter.c param() case 0.
    switch (type_)
    {
        case 3: // gainTable[value * (CONTROLLER_RANGE - 1)]
            return gainTableGain(static_cast<int>(cutoffRaw_ * 16383.0f));
        case 4: // raw value
            return cutoffRaw_;
        case 1: // value, floored at 0.000122
            return cutoffRaw_ < 0.000122f ? 0.000122f : cutoffRaw_;
        default: // Chamberlain / Moog: value / 3
            return cutoffRaw_ / 3.0f;
    }
}

float Filter::effectiveResonance() const
{
    // filter.c param() case 1: type 1 uses the reversed gainTable.
    if (type_ == 1)
    {
        return gainTableGain(16383 - static_cast<int>(resonanceRaw_ * 16383.0f));
    }
    return resonanceRaw_;
}

float Filter::btanhf(float v) const
{
    // filter.c btanhf(), mode = bfiltertype(mixflags).
    switch (tanhMode_)
    {
        case 0:
            return v;
        default:
        case 2:
            return (v + 1e-10f) / std::sqrt(1.0f + v * v);
        case 3:
            return std::tanh(v);
    }
}

float Filter::btanhfeed(float v) const
{
    // filter.c btanhfeed().
    switch (tanhMode_)
    {
        default:
        case 0:
        case 2:
            return (v + 1e-10f) / std::sqrt(1.0f + v * v);
        case 3:
            return std::tanh(v);
    }
}

void Filter::noteOn()
{
    // KEYON resets, per algorithm (filter.c operate() KEYON branches).
    // Huovilainen (type 4) has NO KEYON reset in Bristol — its state
    // is deliberately left alone here too.
    switch (type_)
    {
        case 0: // Chamberlain
            delay1_ = delay2_ = delay3_ = delay4_ = 0.0f;
            break;
        case 1: // Rooney
            output_ = 0.0f;
            velocity_ = 0.0f;
            bout_ = 0.0f;
            break;
        case 2: // Moog
            delay1_ = delay2_ = delay3_ = delay4_ = 0.0f;
            out1_ = out2_ = out3_ = out4_ = 0.0f;
            break;
        case 3: // Simplified Rooney
            bout_ = 0.0f;
            break;
        default: // Huovilainen: no reset in Bristol
            break;
    }
}

void Filter::render(const float* in, const float* mod, const float* pitch, const float* trigger, float* out, int frames)
{
    if (frames <= 0 || !in || !out)
    {
        return;
    }

    const float sr = static_cast<float>(sampleRate_);
    // Key-tracking voice constants, from pitch[0] (Bristol: per-note
    // voice constants, not per-sample).
    const double pitch0 = pitch ? static_cast<double>(pitch[0]) : 0.5;
    const double freqHz = pitchToFreq(pitch0);            // voice->cfreq
    const double dFreq = 1024.0 * freqHz / sampleRate_;   // voice->dFreq
    const double keyNote = (pitch0 - 0.5) * 120.0 + 69.0; // voice->key.key

    const float effCut = effectiveCutoff();
    const float effRes = effectiveResonance();
    const float modAmt = mod_;
    const float keyTrk = keyTrack_;

    // Rising-edge detector for the Trigger pin (Bristol KEYON).
    auto trigEdge = [&](int i) -> bool {
        if (!trigger)
        {
            return false;
        }
        const float t = trigger[i];
        const bool edge = (t > 0.5f) && (lastTrigger_ <= 0.5f);
        lastTrigger_ = t;
        return edge;
    };

    switch (type_)
    {
        case 0:
        { // --- Chamberlain (filter.c else-branch) ---
            const float qres = 2.0f - effRes * 1.97f;
            float cutoff = effCut;
            const float gain = gain_ * 0.02513f;
            // filter.c: cutoff += param[3] * voice->key.key / 512.
            cutoff += keyTrk * static_cast<float>(keyNote) / 512.0f;
            for (int i = 0; i < frames; ++i)
            {
                if (trigEdge(i))
                {
                    noteOn();
                }
                float freqcut = cutoff * 2.0f + (mod ? mod[i] : 0.0f) * modAmt / 12.0f;
                if (freqcut > kVcfFreqMax)
                {
                    freqcut = kVcfFreqMax;
                }
                else if (freqcut <= 0.000001f)
                {
                    freqcut = 0.000001f;
                }
                // delay2/4 = lowpass output
                delay2_ = delay2_ + freqcut * delay1_;
                float highpass = in[i] * 16.0f - delay2_ - qres * delay1_;
                // delay1/3 = bandpass output
                delay1_ = freqcut * highpass + delay1_;
                delay4_ = delay4_ + freqcut * delay3_;
                highpass = delay2_ - delay4_ - qres * delay3_;
                delay3_ = freqcut * highpass + delay3_;
                switch (mode_)
                {
                    default:
                        out[i] = delay4_ * gain;
                        break; // LP
                    case 1:
                        out[i] = delay3_ * gain;
                        break; // BP
                    case 2:
                        out[i] = highpass * gain;
                        break; // HP
                }
            }
            break;
        }
        case 1:
        { // --- Rooney (filter.c param[4] == 1) ---
            float cutoff, blim, res;
            if (keyTrk > 0.0f)
            {
                blim = effCut + static_cast<float>(dFreq) / (128.0f * keyTrk + 1.0f);
                if (blim > 1.0f)
                {
                    blim = 1.0f;
                }
                cutoff = effCut * static_cast<float>(dFreq) / (8.0f * keyTrk + 1.0f);
                res = effRes * static_cast<float>(dFreq) / (8.0f * keyTrk + 1.0f);
                if (res == 0.0f)
                {
                    res = 0.000030f;
                }
                if (res > 1.0f)
                {
                    res = 1.0f;
                }
            }
            else
            {
                cutoff = blim = effCut;
                res = effRes;
            }
            for (int i = 0; i < frames; ++i)
            {
                if (trigEdge(i))
                {
                    noteOn();
                }
                const float mb = mod ? mod[i] : 0.0f;
                const float cvdelta = cutoff * res;
                float ccut = cutoff * (1.0f - modAmt) + mb * modAmt;
                if (ccut < 0.001f)
                {
                    ccut = 0.001f;
                }
                velocity_ += (in[i] - output_) * cvdelta;
                if (velocity_ > ccut)
                {
                    velocity_ = ccut;
                }
                if (velocity_ < -ccut)
                {
                    velocity_ = -ccut;
                }
                output_ += velocity_;
                float g = blim * (1.0f - modAmt) + mb * modAmt;
                if (g > 1.0f)
                {
                    g = 1.0f;
                }
                else if (g < 0.0f)
                {
                    g = 0.0f;
                }
                out[i] = ((bout_ += (in[i] - bout_) * g) * res + output_ * (1.0f - res) * 4.0f) * (1.25f - blim) * 4.0f;
            }
            break;
        }
        case 2:
        { // --- Moog ladder (filter.c param[4] == 2) ---
            const float res = effRes * 3.92f;
            const float fc = effCut;
            for (int i = 0; i < frames; ++i)
            {
                if (trigEdge(i))
                {
                    noteOn();
                }
                float f = fc * 1.16f + (mod ? mod[i] : 0.0f) * modAmt;
                if (f > 1.0f)
                {
                    f = 1.0f;
                }
                if (f < 0.0f)
                {
                    f = 0.000001f;
                }
                const float fb = res * (1.0f - 0.15f * f * f);
                // Bristol does "*ib /= 12" in place; here on a local copy.
                float x = in[i] / 12.0f;
                x -= out4_ * fb;
                x *= 0.35013f * (f * f) * (f * f);
                out1_ = x + 0.3f * delay1_ + (1.0f - f) * out1_; // Pole 1
                delay1_ = x;
                out2_ = out1_ + 0.3f * delay2_ + (1.0f - f) * out2_; // Pole 2
                delay2_ = out1_;
                out3_ = out2_ + 0.3f * delay3_ + (1.0f - f) * out3_; // Pole 3
                delay3_ = out2_;
                out4_ = out3_ + 0.3f * delay4_ + (1.0f - f) * out4_; // Pole 4
                delay4_ = out3_;
                out[i] = out4_ * 12.0f;
            }
            break;
        }
        case 3:
        { // --- Simplified Rooney (filter.c param[4] == 3) ---
            const float blim = effCut;
            for (int i = 0; i < frames; ++i)
            {
                if (trigEdge(i))
                {
                    noteOn();
                }
                out[i] = (bout_ += (in[i] - bout_) * blim);
            }
            break;
        }
        default:
        { // --- Huovilainen (filter.c param[4] == 4) ---
            float coff;
            if (keyTrk == 0.0f)
            {
                coff = effCut * effCut * 20000.0f / sr;
            }
            else
            {
                coff = keyTrk * effCut * 4.0f * static_cast<float>(freqHz) / sr;
            }
            const float resonance = effRes;
            const float lim = 20000.0f / sr; // _f_lim
            if (sampleRate_ >= kFResample)
            {
                // Direct (no oversampling) branch.
                const float mod2 = modAmt * modAmt * 0.02f; // filter2.c huovilainen24 Mod
                for (int i = 0; i < frames; ++i)
                {
                    if (trigEdge(i))
                    {
                        noteOn(); // no-op for Huovilainen, kept for symmetry
                    }
                    float kfc = coff + (mod ? mod[i] : 0.0f) * mod2;
                    if (kfc > lim)
                    {
                        kfc = lim;
                    }
                    else if (kfc < 1e-10f)
                    {
                        kfc = 1e-10f;
                    }
                    const float kfcr = kfc * (kfc * (1.8730f * kfc + 0.4955f) - 0.6490f) + 0.9988f;
                    const float kacr = kfc * (-3.9364f * kfc + 1.8409f) + 0.9968f;
                    const float k2vg = 1.0f - std::exp(-2.0f * static_cast<float>(M_PI) * kfcr * kfc);
                    // Cascade with denormal noise injection.
                    dngx1_ ^= dngx2_;
                    const float noisy = (in[i] + static_cast<float>(dngx2_) * kDenormScale) * kOv2;
                    dngx2_ += dngx1_;
                    ay1_ = az1_ + k2vg * (btanhfeed(noisy - 4.0f * resonance * amf_ * kacr) - btanhf(az1_));
                    az1_ = ay1_;
                    ay2_ = az2_ + k2vg * (btanhf(ay1_) - btanhf(az2_));
                    az2_ = ay2_;
                    ay3_ = az3_ + k2vg * (btanhf(ay2_) - btanhf(az3_));
                    az3_ = ay3_;
                    ay4_ = az4_ + k2vg * (btanhf(ay3_) - btanhf(az4_));
                    az4_ = ay4_;
                    amf_ = ay4_;
                    out[i] = (amf_ + (-ay3_ - az4_ + ay2_ + az3_ - ay1_ - az2_) * remix_) * kV2;
                }
            }
            else
            {
                // 2x-oversampled branch (sample rates below 88 kHz).
                const float mod2 = modAmt * modAmt * 0.02f;
                for (int i = 0; i < frames; ++i)
                {
                    if (trigEdge(i))
                    {
                        noteOn();
                    }
                    float kfc = coff + (mod ? mod[i] : 0.0f) * mod2;
                    if (kfc > 0.5f)
                    {
                        kfc = 0.5f;
                    }
                    else if (kfc < 1e-10f)
                    {
                        kfc = 1e-10f;
                    }
                    const float kfcr = kfc * (kfc * (1.8730f * kfc + 0.4955f) - 0.6490f) + 0.9988f;
                    const float kacr = kfc * (-3.9364f * kfc + 1.8409f) + 0.9968f;
                    const float k2vg = 1.0f - std::exp(-2.0f * static_cast<float>(M_PI) * kfcr * kfc * 0.5f);
                    // Pass 1 (no noise).
                    ay1_ = az1_ + k2vg * (btanhfeed(in[i] * kOv2 - 4.0f * resonance * amf_ * kacr) - btanhf(az1_));
                    az1_ = ay1_;
                    ay2_ = az2_ + k2vg * (btanhf(ay1_) - btanhf(az2_));
                    az2_ = ay2_;
                    ay3_ = az3_ + k2vg * (btanhf(ay2_) - btanhf(az3_));
                    az3_ = ay3_;
                    ay4_ = az4_ + k2vg * (btanhf(ay3_) - btanhf(az4_));
                    az4_ = ay4_;
                    amf_ = (ay4_ + az5_) * 0.5f;
                    az5_ = ay4_;
                    // Pass 2 (same sample, denormal noise injected).
                    dngx1_ ^= dngx2_;
                    const float noisy = (in[i] + static_cast<float>(dngx2_) * kDenormScale) * kOv2;
                    dngx2_ += dngx1_;
                    ay1_ = az1_ + k2vg * (btanhfeed(noisy - 4.0f * resonance * amf_ * kacr) - btanhf(az1_));
                    az1_ = ay1_;
                    ay2_ = az2_ + k2vg * (btanhf(ay1_) - btanhf(az2_));
                    az2_ = ay2_;
                    ay3_ = az3_ + k2vg * (btanhf(ay2_) - btanhf(az3_));
                    az3_ = ay3_;
                    ay4_ = az4_ + k2vg * (btanhf(ay3_) - btanhf(az4_));
                    az4_ = ay4_;
                    amf_ = (ay4_ + az5_) * 0.5f;
                    az5_ = ay4_;
                    out[i] = (amf_ + (-ay3_ - az4_ + ay2_ + az3_ - ay1_ - az2_) * remix_) * kV2 * 0.5f;
                }
            }
            break;
        }
    }
}

} // namespace bristolfilter
