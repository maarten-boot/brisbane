/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// aks_voice.cpp — see aks_voice.h for the Bristol map and the
// original-vs-finished split. Chain order follows
// operateOneAks() in bristol/bristolaks.c exactly:
//   stick, osc1, osc2, osc3, env+vca, noise, ringmod, filter,
//   reverb, meter, ch1, ch2, pan/monitor routing.
// Bristol ran that chain per audio block, so a matrix source
// computed later in the chain fed its destinations one block
// later. Here the same chain runs per sample with the previous
// sample's outputs for not-yet-computed sources (one-sample
// feedback delay instead of one-block; documented completion).
#include "aks_voice.h"

#include <algorithm>
#include <cmath>

namespace {
// Bristol gainTable[].gain (midihandlers.c initFrequencyTable),
// same closed form as the other Bristol JUCE ports.
float gainTableGain(int i)
{
    if (i < 0)
    {
        i = 0;
    }
    if (i > 16383)
    {
        i = 16383;
    }
    if (i == 0)
    {
        i = 1;
    }
    if (i == 16383)
    {
        i = 16382;
    }
    const double g1 = std::pow(16384.0, 1.0 / 16384.0);
    const double gi = std::pow(16384.0, (double) i / 16384.0);
    return (float) ((gi - g1) / 16384.0);
}

constexpr float kNoteDiff = 1.0594630943592953f; // 2^(1/12)
constexpr float kSineLim = 0.05f;                // aksdco.c SINE_LIM
// Output normalization: Bristol's pan stage merges x16 into the
// engine master mix; 1/128 puts the aks1.mem startup patch at a
// healthy level with headroom for pin feedback.
constexpr float kOutScale = 1.0f / 128.0f;

// Matrix output indices (bristolaks.h AKS_O_*).
enum
{
    O_CH1 = 0,
    O_CH2,
    O_OSC1,
    O_OSC2,
    O_OSC3_SQR,
    O_OSC3_TRI,
    O_NOISE,
    O_INPUT_1,
    O_INPUT_2,
    O_VCF,
    O_ADSR,
    O_VCA,
    O_RM,
    O_REVERB,
    O_H,
    O_V,
    O_METER,
    O_LEFT,
    O_RIGHT,
    O_TRIGGER
};
// Matrix input indices (bristolaks.h AKS_I_*).
enum
{
    I_CH1 = 0,
    I_METER,
    I_CH2,
    I_ENVELOPE,
    I_RM1,
    I_RM2,
    I_REVERB,
    I_FILTER,
    I_OSC1,
    I_OSC2,
    I_OSC3,
    I_DECAY,
    I_REVERBMIX,
    I_VCF,
    I_CH1_LVL,
    I_CH2_LVL
};

// sAksPatchPanel() pin value -> engine matrix gain, through
// aksController() operator 100..115 (value 1.0 -> -1 invert,
// 0 -> 0, else the sent value). Bristol added rand() jitter to
// pins 2 and 4 on every click; the nominal values are used here
// so host state is reproducible (documented completion):
//   2: C_RANGE_MIN_1*98/100 * 19/20  = 0.931
//   3: C_RANGE_MIN_1>>2              = 0.25
//   4: C_RANGE_MIN_1*9/10            = 0.9
float pinGainFor(float pinValue)
{
    switch ((int) std::lround(pinValue))
    {
        case 1:
            return -1.0f;
        case 2:
            return 0.98f * 19.0f / 20.0f;
        case 3:
            return 0.25f;
        case 4:
            return 0.9f;
        default:
            return 0.0f;
    }
}

// aksdco.c param() case 0: coarse factor, 80-semitone span.
float coarseFactor(float value)
{
    const float tune = (value - 0.5f) * 2.0f;
    float notes = 1.0f;
    for (int i = 0; i < 80; ++i)
    {
        notes = tune > 0 ? notes * kNoteDiff : notes / kNoteDiff;
    }
    if (tune > 0)
    {
        return 1.0f + (notes - 1.0f) * tune;
    }
    return 1.0f - (1.0f - notes) * -tune;
}
} // namespace

AksVoice::AksVoice()
{
    // sAksInit(): osc2 index 1, osc3 index 2 (aksdco param 5);
    // osc1 stays type 0. Pink noise source on (6,1,1).
    osc_[0].type = 0;
    osc_[1].type = 1;
    osc_[2].type = 2;
    Params d;
    update(d);
}

void AksVoice::setSampleRate(double sr)
{
    sampleRate_ = sr > 0.0 ? sr : 44100.0;
}

void AksVoice::rebuildOsc(Osc& o, float waveform, float gain1, float gain2)
{
    // aksdco.c param() cases 2/3/4 rebuild both wavetables.
    if (waveform == o.waveform && gain1 == o.gain1 && gain2 == o.gain2)
    {
        return;
    }
    o.waveform = waveform;
    o.gain1 = gain1;
    o.gain2 = gain2;
    const float count = 1024.0f;
    float distort = waveform;
    if (distort <= kSineLim)
    {
        distort = kSineLim;
    }
    else if (distort >= 1.0f - kSineLim)
    {
        distort = 1.0f - kSineLim;
    }
    if (o.type == 0)
    {
        // fillSineWave(wave1, distort, gain1)
        float j = 0.0f;
        const float inc1 = (float) M_PI / (distort * count);
        const float inc2 = (float) M_PI / (count - distort * count);
        for (int i = 0; i < 1024; ++i)
        {
            o.wave1[(size_t) i] = std::sin(j) * gain1;
            j += j < (float) M_PI ? inc1 : inc2;
        }
        // fillTriWave(wave2, SINE_LIM, gain2)
        float t = -1.0f;
        const float offset = kSineLim * count;
        const float tinc1 = 2.0f / offset;
        const float tinc2 = -2.0f / (count - offset);
        for (int i = 0; i < 1024; ++i)
        {
            o.wave2[(size_t) i] = t * gain2;
            t += i < offset ? tinc1 : tinc2;
        }
    }
    else
    {
        // fillPulseWave(wave1, distort, gain1)
        float j = 1.0f;
        for (int i = 0; i < 1024; ++i)
        {
            o.wave1[(size_t) i] = j * gain1;
            if (i > distort * count)
            {
                j = -1.0f;
            }
        }
        // fillTriWave(wave2, distort, gain2)
        float t = -1.0f;
        const float offset = distort * count;
        const float tinc1 = 2.0f / offset;
        const float tinc2 = -2.0f / (count - offset);
        for (int i = 0; i < 1024; ++i)
        {
            o.wave2[(size_t) i] = t * gain2;
            t += i < offset ? tinc1 : tinc2;
        }
    }
}

void AksVoice::update(const Params& p)
{
    p_ = p;
    // Pin matrix: device 59 + out*16 + in (brightonSAks.c
    // PATCHBUS rows, dispatch controller=in, operator=out).
    for (int out = 0; out < kOuts; ++out)
    {
        for (int in = 0; in < kIns; ++in)
        {
            matrix_[in][out] = pinGainFor(p.d[(size_t) (59 + out * 16 + in)]);
        }
    }
    // Oscillators: devices 4..8 / 15..19 / 22..26 =
    // coarse, fine, waveform, gain1, gain2 (dispatch op 0..4).
    const int oscBase[3] = {4, 15, 22};
    for (int k = 0; k < 3; ++k)
    {
        const int b = oscBase[k];
        osc_[k].coarse = coarseFactor(p.d[(size_t) b]);
        // aksdco param() case 1: fine = 1 + note_diff*value/8.
        osc_[k].fine = 1.0f + kNoteDiff * p.d[(size_t) (b + 1)] / 8.0f;
        rebuildOsc(osc_[k], p.d[(size_t) (b + 2)], p.d[(size_t) (b + 3)], p.d[(size_t) (b + 4)]);
    }
    // Filter: device 0 cutoff (aksfilter param 0: gainTable +
    // fine/512), 39 fine (param 2), 1 resonance (param 1),
    // 2 gain (param 5).
    {
        const int intvalue = (int) (p.d[0] * 16384.0f);
        const float base = intvalue == 0 ? gainTableGain(0) : gainTableGain(intvalue - 1);
        filtCutoff_ = base + p.d[39] / 512.0f;
        filtEmphasis_ = p.d[1];
        filtGain_ = p.d[2];
    }
}

void AksVoice::triggerEnvelope()
{
    envGain_ = 0.0f;
    envState_ = kAttack;
}

void AksVoice::resetEnvelopes()
{
    envState_ = kOff;
    envGain_ = 0.0f;
    envOnCount_ = 0.0f;
    envEstate_ = 0;
    filtBout_ = filtEout_ = filtRoc_ = 0.0f;
    revHistL_.fill(0.0f);
    revHistR_.fill(0.0f);
    fs1_ = fs2_ = 0.0f;
    outs_.fill(0.0f);
}

float AksVoice::fillInput(int input, const std::array<float, 20>& outs) const
{
    // fillmodbuf(): sum of matrix[input][i] * outputs[i].
    float s = 0.0f;
    for (int i = 0; i < kOuts; ++i)
    {
        if (matrix_[input][i] != 0.0f)
        {
            s += outs[(size_t) i] * matrix_[input][i];
        }
    }
    return s;
}

void AksVoice::render(float pitchHz, const float* inL, const float* inR, float* outL, float* outR, int num)
{
    const auto& d = p_.d;
    const float rate = (float) sampleRate_;
    // freqbuf step (initFrequencyTable: 1024*freq/sr).
    const float freqStep = 1024.0f * pitchHz / rate;
    // aksController(126) scalings.
    const float lingain = d[27] * 8.0f;               // case 2
    const float ringain = d[28] * 8.0f;               // case 3
    const float loutfilt = d[31];                     // case 4
    const float routfilt = d[32];                     // case 5
    const float hrange = d[33] * 8.0f;                // case 6
    const float vrange = d[34] * 8.0f;                // case 7
    const float chan1gain = d[35];                    // case 8
    const float chan1pan = d[36];                     // case 9
    const float chan2pan = d[37];                     // case 10
    const float chan2gain = d[38];                    // case 11
    const float trapezoid = d[13] * 4.0f;             // case 16
    const float signal = d[14];                       // case 17
    const int chan1route = (int) std::lround(d[317]); // case 14
    const int chan2route = (int) std::lround(d[318]); // case 15
    // Envelope params (aksenv param()).
    const float envAttackVal = std::max(d[9], 0.002f);
    const float attackInc = 1.0f / (envAttackVal * rate);
    const float onSamples = d[10] * rate * 2.5f;
    const float offSamples = std::max(d[12] * rate * 5.0f, 440.0f);
    const bool envAuto = d[12] != 1.0f; // param 3 int_val
    // Reverb params: sAksReverb compound knob d20 ->
    // delay/feedback = v/2, crossover = v/4; d21 = line1 gain.
    int delay1 = (int) (d[20] * 0.5f * 2048.0f);
    if (delay1 < 2)
    {
        delay1 = 2;
    }
    if (delay1 > 2048)
    {
        delay1 = 2048;
    }
    const int delay2 = std::max(1, delay1 * 25 / 28);
    const float revFb = 0.5f - d[20] * 0.5f;
    const float revCo = 0.5f - d[20] * 0.25f;
    const float revLine1 = d[21];
    // Ringmod gain: param2 = d3*4, params 0/1 default 1*2 each
    // (ringmod reset/param), gain = 0.0833*p0*p1*p2.
    const float rmGain = 0.0833f * 2.0f * 2.0f * (d[3] * 4.0f);
    // Noise: level param0 = d30*0.00025, gennoise scale 0.0001,
    // x2 as int32; operateOneAks then scales the buffer by 0.05.
    // Normalized by 2^31 like the other Bristol ports, keeping
    // Bristol's relative level: peak = d30 * 0.05 * 53.7.
    const float noiseLevel = d[30] * 0.05f * 53.6870912f;
    const float noiseLpCoeff = d[29]; // param 2, pink on (init)

    for (int n = 0; n < num; ++n)
    {
        auto outs = outs_; // previous sample for later sources
        // Stick (operateOneAks): H = hrange*cont[12],
        // V = vrange*cont[13]; cont from joystick devices
        // 315/316 (dispatch 126/12, 126/13).
        outs[O_H] = hrange * d[315];
        outs[O_V] = vrange * d[316];
        // Input streams (finished: Bristol never wrote these;
        // host input through the existing input gains).
        outs[O_INPUT_1] = (inL ? inL[n] : 0.0f) * lingain;
        outs[O_INPUT_2] = (inR ? inR[n] : (inL ? inL[n] : 0.0f)) * ringain;

        // Osc 1/2/3 (aksdco operate): input = freqbuf + patch,
        // wtp += input * coarse * fine; linear-interp wavetable.
        const int oscIn[3] = {I_OSC1, I_OSC2, I_OSC3};
        for (int k = 0; k < 3; ++k)
        {
            Osc& o = osc_[k];
            const float ib = freqStep + fillInput(oscIn[k], outs);
            float wtp = o.wtp;
            const float gdelta = wtp - (float) (int) wtp;
            const int idx = (int) wtp & 1023;
            const int nxt = (idx + 1) & 1023;
            const float s1 = o.wave1[(size_t) idx] + (o.wave1[(size_t) nxt] - o.wave1[(size_t) idx]) * gdelta;
            const float s2 = o.wave2[(size_t) idx] + (o.wave2[(size_t) nxt] - o.wave2[(size_t) idx]) * gdelta;
            if (k == 0)
            {
                outs[O_OSC1] = s1 + s2; // folded (bufmerge tmpbuf)
            }
            else if (k == 1)
            {
                outs[O_OSC2] = s1 + s2;
            }
            else
            {
                outs[O_OSC3_SQR] = s1;
                outs[O_OSC3_TRI] = s2;
            }
            wtp += ib * o.coarse * o.fine;
            // Bounded wrap (P4.2, S-V8): matrix feedback can drive wtp to
            // inf or beyond 2^24, where "while (wtp >= 1024) wtp -= 1024"
            // never ends and freezes the audio thread.
            if (!(wtp >= 0.0f && wtp < 1024.0f))
            {
                wtp = std::isfinite(wtp) ? wtp - 1024.0f * std::floor(wtp / 1024.0f) : 0.0f;
                if (!(wtp >= 0.0f && wtp < 1024.0f))
                {
                    wtp = 0.0f;
                }
            }
            o.wtp = wtp;
        }

        // Env (aksenv operate): decay modifier from DECAY input,
        // trigger from TRIGGER buffer (previous sample here;
        // Bristol read buf[0] of the block).
        {
            float cgain = fillInput(I_DECAY, outs) * 0.01f + d[11];
            if (cgain < 3.0f / 15000.0f)
            {
                cgain = 3.0f / 15000.0f;
            }
            const float decayDec = 1.0f / (cgain * rate * 15.0f);
            if (envEstate_ == 0)
            {
                if (triggerPrev_ > 0.0f)
                {
                    envState_ = kAttack;
                    envEstate_ = 1;
                }
            }
            else if (triggerPrev_ <= 0.0f)
            {
                envEstate_ = 0;
            }
            switch (envState_)
            {
                case kAttack:
                    envGain_ += attackInc;
                    if (envGain_ >= 1.0f)
                    {
                        envGain_ = 1.0f;
                        envState_ = kOn;
                        envOnCount_ = onSamples;
                    }
                    break;
                case kOn:
                    envGain_ = 1.0f;
                    if (--envOnCount_ <= 0.0f)
                    {
                        envState_ = kDecay;
                    }
                    break;
                case kDecay:
                    envGain_ -= decayDec;
                    if (envGain_ <= 0.0f)
                    {
                        envGain_ = 0.0f;
                        envState_ = kOff;
                        envOnCount_ = offSamples;
                    }
                    break;
                case kOff:
                    envGain_ = 0.0f;
                    if (--envOnCount_ <= 0.0f && envAuto)
                    {
                        envState_ = kAttack;
                    }
                    break;
            }
            // VCA (dca): ENVELOPE input * env, scaled by signal;
            // ADSR output scaled by trapezoid (bufmerge scalings
            // in operateOneAks).
            outs[O_VCA] = fillInput(I_ENVELOPE, outs) * envGain_ * signal;
            outs[O_ADSR] = envGain_ * trapezoid;
        }

        // Noise (noise.c gennoise + pink one-pole, x0.05).
        {
            noiseX1_ ^= noiseX2_;
            float s = (float) (int) noiseX2_ / 2147483648.0f * noiseLevel;
            noiseX2_ += noiseX1_;
            noiseLp_ += (s - noiseLp_) * noiseLpCoeff;
            outs[O_NOISE] = noiseLp_;
        }

        // Ring Mod (ringmod.c operate).
        outs[O_RM] = fillInput(I_RM1, outs) * fillInput(I_RM2, outs) * rmGain;

        // Filter (aksfilter operate): freq = cutoff + mod*0.1
        // clamped 0..1, one-pole + roc/Eout emphasis.
        {
            float freq = filtCutoff_ + fillInput(I_VCF, outs) * 0.1f;
            if (freq < 0.0f)
            {
                freq = 0.00001f;
            }
            else if (freq > 1.0f)
            {
                freq = 1.0f;
            }
            const float ib = fillInput(I_FILTER, outs);
            float ob = (filtBout_ += (ib - filtBout_) * freq);
            if ((filtRoc_ += (ob - filtEout_) * freq) > 8.1f)
            {
                filtRoc_ = 8.1f;
            }
            filtEout_ += filtRoc_;
            // Host-safety completion: Bristol lets Eout grow
            // without bound while roc stays positive; clamp to
            // Bristol's own E_LIM so raising resonance later
            // cannot explode the host mix.
            if (filtEout_ > 8.1f)
            {
                filtEout_ = 8.1f;
            }
            else if (filtEout_ < -8.1f)
            {
                filtEout_ = -8.1f;
            }
            ob += filtEout_ * filtEmphasis_ * 10.25f;
            outs[O_VCF] = ob * filtGain_;
        }

        // Reverb (aksreverb operate): mono in, revermix mod
        // buffer scales feedback/crossover per sample.
        {
            const float source = fillInput(I_REVERB, outs);
            const float mod = fillInput(I_REVERBMIX, outs);
            const float feedback = revFb * mod;
            const float crossover = revCo * mod;
            revHistL_[(size_t) revIn1_] =
                revHistL_[(size_t) revIn1_] * feedback + revHistR_[(size_t) revIn2_] * crossover + source;
            revHistR_[(size_t) revIn2_] =
                revHistR_[(size_t) revIn2_] * feedback + revHistL_[(size_t) revIn1_] * crossover + source;
            if (++revIn1_ >= delay1)
            {
                revIn1_ = 0;
            }
            if (++revIn2_ >= delay2)
            {
                revIn2_ = 0;
            }
            outs[O_REVERB] = (revHistL_[(size_t) revIn1_] + revHistR_[(size_t) revIn2_]) * revLine1;
        }

        // Output stage (operateOneAks): meter, ch1, ch2 through
        // the amplifier with lvl patch + gain*8, tof() filters.
        outs[O_METER] = fillInput(I_METER, outs);
        {
            const float lvl = fillInput(I_CH1_LVL, outs) + chan1gain * 8.0f;
            float ch = fillInput(I_CH1, outs) * lvl;
            fs1_ = ch = fs1_ + (ch - fs1_) * loutfilt; // tof()
            outs[O_CH1] = ch;
        }
        {
            const float lvl = fillInput(I_CH2_LVL, outs) + chan2gain * 8.0f;
            float ch = fillInput(I_CH2, outs) * lvl;
            fs2_ = ch = fs2_ + (ch - fs2_) * routfilt;
            outs[O_CH2] = ch;
        }

        // Pan / monitor routing (operateOneAks tail).
        float left = 0.0f, right = 0.0f;
        if (chan1route == 0)
        {
            left += outs[O_CH1] * (1.0f - chan1pan) * 16.0f;
            right += outs[O_CH1] * chan1pan * 16.0f;
        }
        else if (chan1route == 2)
        {
            left += outs[O_METER] * 16.0f;
        }
        if (chan2route == 0)
        {
            left += outs[O_CH2] * (1.0f - chan2pan) * 16.0f;
            right += outs[O_CH2] * chan2pan * 16.0f;
        }
        else if (chan2route == 2)
        {
            outs[O_TRIGGER] = outs[O_CH2];
        }
        triggerPrev_ = outs[O_TRIGGER];
        outs_ = outs;
        // Host-safety clamp for pin-feedback patches.
        outL[n] = std::max(-2.0f, std::min(2.0f, left * kOutScale));
        outR[n] = std::max(-2.0f, std::min(2.0f, right * kOutScale));
    }
}
