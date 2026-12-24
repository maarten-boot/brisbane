/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// arp2600_voice.cpp — Bristol - ARP 2600 voice.
// See arp2600_voice.h. Buffer scales: audio/envelope buffers in
// port scale (+-1 / 0..0.917); KBD CV in wavetable-step units
// (1024*freq/sr, fillFreqTable) and clock = LFO triangle *
// 4*LFO-Level, both as Bristol buffers them. Where Bristol adds
// an internal-level buffer into a step/mod bus, the port buffer
// is scaled back by its internal factor (x12 audio/envelope,
// x1 clock/KBD CV) so modulation depths match.

#include "arp2600_voice.h"
#include <algorithm>
#include <cmath>

using namespace bristolvoice;

namespace {
// Engine output indices (bristolarp2600.h ARP_O_*).
enum
{
    O_PREAMP = 0,
    O_RINGMOD = 1,
    O_ENVFOLLOW = 2,
    O_VCO1_SAW = 3,
    O_VCO1_SQR = 4,
    O_VCO2_TRI = 5,
    O_VCO2_SIN = 6,
    O_VCO2_SAW = 7,
    O_VCO2_SQR = 8,
    O_VCO3_TRI = 9,
    O_VCO3_SIN = 10,
    O_VCO3_SAW = 11,
    O_VCO3_SQR = 12,
    O_VCF = 13,
    O_ADSR = 14,
    O_AR = 15,
    O_VCA = 16,
    O_MIXER = 17,
    O_NOISE = 18,
    O_CLOCK = 19,
    O_SH = 20,
    O_SWITCH = 21,
    O_MIX_OUT1 = 22,
    O_MIX_OUT2 = 23,
    O_MIX_1 = 24,
    O_MIX_2 = 25,
    O_MIX_2_2 = 26,
    O_LAG = 27,
    O_PAN = 28,
    O_IN_1 = 29,
    O_IN_2 = 30,
    O_IN_3 = 31,
    O_IN_4 = 32,
    O_KBD_CV = 33,
    O_ZERO = 34
};
// Engine input indices (ARP_I_*).
enum
{
    I_ENVFOLLOW = 0,
    I_RM1 = 1,
    I_RM2 = 2,
    I_VCO1_KBD = 3,
    I_VCO1_SH = 4,
    I_VCO1_ADSR = 5,
    I_VCO1_VCO2 = 6,
    I_VCO2_KBD = 7,
    I_VCO2_SH = 8,
    I_VCO2_ADSR = 9,
    I_VCO2_VCO1 = 10,
    I_VCO2_NSE = 11,
    I_VCO3_KBD = 12,
    I_VCO3_NSE = 13,
    I_VCO3_ADSR = 14,
    I_VCO3_SIN = 15,
    I_VCO3_TRI = 16,
    I_FILT_RM = 17,
    I_FILT_1SQR = 18,
    I_FILT_2SQR = 19,
    I_FILT_3TRI = 20,
    I_FILT_NSE = 21,
    I_FILT_KBD = 22,
    I_FILT_ADSR = 23,
    I_FILT_2SIN = 24,
    I_ADSR_GATE = 25,
    I_AR_GATE = 26,
    I_VCA_GATE = 27,
    I_VCA_TRIG = 28,
    I_VCA_VCF = 29,
    I_VCA_RM = 30,
    I_VCA_AR = 31,
    I_VCA_ADSR = 32,
    I_MIX_VCF = 33,
    I_MIX_VCA = 34,
    I_MIX_FX = 35,
    I_LEFT_IN = 36,
    I_RIGHT_IN = 37,
    I_SWITCH_1 = 38,
    I_SWITCH_2 = 39,
    I_SH_IN = 40,
    I_CLOCK_IN = 41,
    I_SWITCHCLK = 42,
    I_PAN = 43,
    I_MIX_1_1 = 44,
    I_MIX_1_2 = 45,
    I_MIX_2_1 = 46,
    I_LAG = 47,
    I_MIX_1_3 = 48,
    I_MIX_1_4 = 49,
    I_MIX_2_2 = 50,
    I_OUT_1 = 51,
    I_OUT_2 = 52,
    I_OUT_3 = 53,
    I_OUT_4 = 54
};
// Normalled defaults (abufs.defaults, bristolArp2600Init).
const int kDefaults[Arp2600Voice::kInputs] = {
    O_PREAMP,   O_VCO1_SAW, O_VCO2_SIN, O_KBD_CV, O_SH,       O_ADSR,     O_VCO2_SIN, O_KBD_CV,  O_SH,       O_ADSR,
    O_VCO1_SQR, O_NOISE,    O_KBD_CV,   O_NOISE,  O_ADSR,     O_VCO2_SIN, O_VCO2_TRI, O_RINGMOD, O_VCO1_SQR, O_VCO2_SQR,
    O_VCO3_SAW, O_NOISE,    O_KBD_CV,   O_ADSR,   O_VCO2_SIN, O_VCF,      O_CLOCK,    O_ZERO,    O_ZERO,     O_VCF,
    O_RINGMOD,  O_AR,       O_ADSR,     O_VCF,    O_VCA,      O_MIXER,    O_ZERO,     O_ZERO,    O_ZERO,     O_ZERO,
    O_NOISE,    O_CLOCK,    O_CLOCK,    O_MIXER,  O_ZERO,     O_ZERO,     O_ZERO,     O_ZERO,    O_ZERO,     O_ZERO,
    O_ZERO,     O_ZERO,     O_ZERO,     O_ZERO,   O_ZERO};
// Controller-103 gain per engine input: panel device index, or
// -1 for fixed gain 1 (inputs with no gain slider).
const int kGainDevice[Arp2600Voice::kInputs] = {
    -1, -1, -1,                     // envfollow, ringmod (own gains)
    -1, 5,  6,  7,                  // VCO1 kbd/sh/adsr/vco2
    -1, 13, 14, 15, 16,             // VCO2 kbd/sh/adsr/vco1/pwm
    -1, 22, 23, 24, 25,             // VCO3 kbd/nse/adsr/sin/pwm
    29, 30, 31, 32, 33, 34, 35, 36, // filter mix + mods
    -1, -1, -1, -1,                 // gates
    46, 47, 48, 49,                 // VCA mix + mods
    50, 51, -1, -1, -1,             // mixer, fx, L/R
    -1, -1, -1, -1, -1, -1,         // switch, sh, clock, pan
    72, 73, 74, -1, -1, -1, -1,     // voltage processors
    -1, -1, -1, -1                  // CV/audio outs
};
// Port buffer -> Bristol internal level factor.
float internalScale(int output)
{
    return (output == O_CLOCK || output == O_KBD_CV || output == O_ZERO) ? 1.0f : 12.0f;
}
float clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}
} // namespace

void Arp2600Voice::setSampleRate(double sr)
{
    if (sr <= 0.0)
    {
        return;
    }
    sampleRate_ = sr;
    for (auto& v : vco_)
    {
        v.setSampleRate(sr);
    }
    filter_.setSampleRate(sr);
    lag_.setSampleRate(sr);
    adsrEnv_.setSampleRate(sr);
    arEnv_.setSampleRate(sr);
    lfo_.setSampleRate(sr);
}

void Arp2600Voice::update(const Params& p)
{
    params_ = p;
    auto d = [&p](int i) { return p.dev(i); };

    // Patch table: normalled defaults, then stored links
    // (device 82+o = engine input + 1). Dummy outputs 33..39
    // and out-of-range inputs are ignored, as the panel
    // withdraws those jacks.
    for (int i = 0; i < kInputs; ++i)
    {
        inSource_[(size_t) i] = kDefaults[i];
    }
    for (int o = 0; o < kOutputs; ++o)
    {
        const int connect = (int) std::lround(d(82 + o));
        if (connect >= 1 && connect <= kInputs)
        {
            inSource_[(size_t) (connect - 1)] = o;
        }
    }

    // Oscillators (sound 0/1/2, ARP DCO): transpose steps
    // 0..4 -> 0.25/0.5/1/2/4 (arpdco param 1), coarse tune
    // param 2 (+-7 st), fine param 10. VCO1 PW forced 1.0 by
    // arp2600LoadMemory; VCO2 sync flag is device 8 (1,7).
    const float transp[5] = {0.25f, 0.5f, 1.0f, 2.0f, 4.0f};
    auto setupOsc = [&](int osc, int transposeDev, int coarseDev, int fineDev, float pw) {
        int step = (int) std::lround(d(transposeDev));
        step = std::max(0, std::min(4, step));
        vco_[osc].setTransposeFactor(transp[step]);
        vco_[osc].setTune(clamp01(d(coarseDev)));
        vco_[osc].setFineSemitone(clamp01(d(fineDev)));
        vco_[osc].setPulseWidth(pw);
        vco_[osc].setGain(1.0f);
        vco_[osc].setSync(false);
    };
    setupOsc(0, 3, 9, 10, 1.0f);
    setupOsc(1, 11, 17, 18, clamp01(d(19)));
    setupOsc(2, 20, 26, 27, clamp01(d(28)));
    vco_[1].setSync(d(8) > 0.5f);

    // Filter (sound 3, filter2 type 4): cutoff/resonance
    // sliders, mod amount 1, key track 0, remix 0.25.
    filter_.setCutoff(clamp01(d(37)));
    filter_.setResonance(clamp01(d(38)));
    filter_.setModAmount(1.0f);
    filter_.setKeyTrack(0.0f);
    filter_.setType(4);
    filter_.setGain(1.0f);
    filter_.setRemix(0.25f);

    // Lag processor (sound 12, filter type 3 simplified
    // Rooney, arp2600Init 12,4,3): cutoff = Lag Rate slider.
    lag_.setCutoff(clamp01(d(75)));
    lag_.setResonance(0.0f);
    lag_.setModAmount(0.0f);
    lag_.setKeyTrack(0.0f);
    lag_.setType(3);
    lag_.setGain(1.0f);
    lag_.setRemix(0.0f);

    // ADSR (sound 4) and AR (sound 7: decay/sustain = 1).
    adsrEnv_.setAttack(clamp01(d(39)));
    adsrEnv_.setDecay(clamp01(d(40)));
    adsrEnv_.setSustain(clamp01(d(41)));
    adsrEnv_.setRelease(clamp01(d(42)));
    adsrEnv_.setGain(clamp01(p.velocity));
    arEnv_.setAttack(clamp01(d(43)));
    arEnv_.setDecay(1.0f);
    arEnv_.setSustain(1.0f);
    arEnv_.setRelease(clamp01(d(44)));
    arEnv_.setGain(clamp01(p.velocity));

    // Noise (sound 6): pink on, amount = White/Pink slider,
    // gain = Level slider.
    noise_.setPink(true);
    noise_.setPinkAmount(clamp01(d(63)));
    noise_.setGain(clamp01(d(64)));

    // LFO (sound 9): rate slider, sync switch.
    lfo_.setRate(clamp01(d(66)));
    lfo_.setSync(d(67) > 0.5f);
    lfo_.setMinHz(0.1f);
    lfo_.setMaxHz(20.0f);

    amp_.setGain(1.0f);
}

void Arp2600Voice::resetEnvelopes()
{
    adsrEnv_.reset();
    arEnv_.reset();
}

bool Arp2600Voice::envelopeDone() const
{
    return adsrEnv_.isDone() && arEnv_.isDone();
}

void Arp2600Voice::render(const float* gate, const float* trigger, const float* pitch, const float* extIn, int frames,
                          float* fxIn, float* pan, float* leftIn, float* rightIn)
{
    if (frames <= 0 || !pitch)
    {
        return;
    }
    const Params& p = params_;
    auto d = [&p](int i) { return p.dev(i); };

    float* out[kOutputs];
    for (int i = 0; i < kOutputs; ++i)
    {
        out[i] = outBuf_[(size_t) i].get(frames);
    }
    // Buffers persist between blocks (Bristol global abufs):
    // the S&H input reads the previous block when patched to a
    // source rendered later in the chain. Only the never-
    // written buffers are zeroed.
    for (int o : {O_IN_1, O_IN_2, O_IN_3, O_IN_4, O_ZERO, O_PAN})
    {
        fillZero(out[o], frames);
    }
    auto in = [&](int input) -> const float* { return out[inSource_[(size_t) input]]; };
    auto gain = [&](int input) -> float {
        const int dev = kGainDevice[input];
        return dev >= 0 ? d(dev) : 1.0f;
    };
    float* zero = zeroBuf_.get(frames);
    fillZero(zero, frames);

    // --- Preamp (arp2600Preops: startbuf * preamp gain) ------
    // Bristol gain is device70 * 16; normalized to device70.
    for (int i = 0; i < frames; ++i)
    {
        out[O_PREAMP][i] = (extIn ? extIn[i] : 0.0f) * clamp01(d(70));
    }

    // --- Envelope follower (sound 11, follower.c verbatim) ---
    {
        const float* src = in(I_ENVFOLLOW);
        const int offset = (int) (clamp01(d(0)) * 16383.0f) + 1;
        const float rate = std::pow(12.0f, 1.0f / ((float) offset * 10.0f * (float) sampleRate_ / 16383.0f));
        const float attack = rate;
        const float decay = 1.0f / (rate * 4.0f);
        float env = followerEnv_;
        for (int i = 0; i < frames; ++i)
        {
            float signal = std::abs(src[i]);
            if (signal > env)
            {
                env *= attack;
            }
            else if (signal < env)
            {
                env *= decay;
            }
            out[O_ENVFOLLOW][i] = env;
        }
        followerEnv_ = env;
    }

    // --- Noise (sound 6) --------------------------------------
    noise_.render(out[O_NOISE], frames);

    // --- LFO clock + S&H (sound 9) ----------------------------
    // S&H input is read from the previous block's buffer for
    // patched sources rendered later in the chain (Bristol's
    // global buffers do the same); normalled noise is fresh.
    lfo_.renderClockSH(in(I_SH_IN), trigger, out[O_CLOCK], out[O_SH], frames);
    for (int i = 0; i < frames; ++i)
    {
        out[O_CLOCK][i] *= 4.0f * clamp01(d(65)); // LFO Level
    }

    // --- Envelopes (sound 7 AR, then sound 4 ADSR) ------------
    {
        const bool multi = d(45) <= 0.5f; // A_AR_MULTI
        const float* arGate = gate;
        if (multi)
        {
            float* g = gateArBuf_.get(frames);
            const float* src = in(I_AR_GATE);
            for (int i = 0; i < frames; ++i)
            {
                g[i] = (gate && gate[i] > 0.5f && src[i] > 0.0f) ? 1.0f : 0.0f;
            }
            arGate = g;
        }
        arEnv_.render(arGate, out[O_AR], frames);
        adsrEnv_.render(gate, out[O_ADSR], frames);
    }

    // --- KBD CV (fillFreqTable step units) --------------------
    for (int i = 0; i < frames; ++i)
    {
        out[O_KBD_CV][i] = (float) (1024.0 * pitchToFreq(pitch[i]) / sampleRate_);
    }

    // --- Oscillators ------------------------------------------
    float* pitchMod = pitchModBuf_.get(frames);
    float* pwm = pwmBuf_.get(frames);
    struct OscCfg
    {
        int trackingDev;
        int kbdIn, fm1In, fm2In, fm3In; // fm3In -1 = direct buf
        int sawOut, sqrOut, sinOut, triOut;
        int pwmIn; // -1 = none
    };
    const OscCfg cfg[3] = {
        {4, I_VCO1_KBD, I_VCO1_SH, I_VCO1_ADSR, -1, O_VCO1_SAW, O_VCO1_SQR, -1, -1, -1},
        {12, I_VCO2_KBD, I_VCO2_SH, I_VCO2_ADSR, I_VCO2_VCO1, O_VCO2_SAW, O_VCO2_SQR, O_VCO2_SIN, O_VCO2_TRI,
         I_VCO2_NSE},
        {21, I_VCO3_KBD, I_VCO3_NSE, I_VCO3_ADSR, I_VCO3_SIN, O_VCO3_SAW, O_VCO3_SQR, O_VCO3_SIN, O_VCO3_TRI,
         I_VCO3_TRI},
    };
    for (int osc = 0; osc < 3; ++osc)
    {
        const OscCfg& c = cfg[osc];
        const int tracking = (int) std::lround(d(c.trackingDev));
        const float* kbd = in(c.kbdIn);
        const bool kbdNormalled = inSource_[(size_t) c.kbdIn] == O_KBD_CV;
        const float* fmSrc[3] = {in(c.fm1In), in(c.fm2In), c.fm3In >= 0 ? in(c.fm3In) : out[O_VCO2_SIN]};
        const int fmIn[3] = {c.fm1In, c.fm2In, c.fm3In >= 0 ? c.fm3In : I_VCO1_VCO2};
        const int fmOut[3] = {inSource_[(size_t) c.fm1In], inSource_[(size_t) c.fm2In],
                              c.fm3In >= 0 ? inSource_[(size_t) c.fm3In] : O_VCO2_SIN};
        for (int i = 0; i < frames; ++i)
        {
            float step;
            if (tracking == 0)
            {
                // Keyboard tracking: fmbuf = KBD input buffer.
                step = kbdNormalled ? kbd[i] : kbd[i] * internalScale(inSource_[(size_t) c.kbdIn]);
            }
            else
            {
                // Fixed / LFO-rate: step constant, mod wheel
                // scales it only while normalled (verbatim).
                float mult = tracking == 2 ? 0.10f : 0.25f;
                const float value = tracking == 2 ? 0.005f : 5.0f;
                if (kbdNormalled)
                {
                    mult *= p.modWheel;
                }
                step = mult + value;
            }
            for (int m = 0; m < 3; ++m)
            {
                const float g = gain(fmIn[m]);
                if (g != 0.0f)
                {
                    step += fmSrc[m][i] * internalScale(fmOut[m]) * g;
                }
            }
            if (step < 0.001f)
            {
                step = 0.001f;
            }
            pitchMod[i] = freqToPitch(step * sampleRate_ / 1024.0);
        }
        const float* pwmPtr = nullptr;
        if (c.pwmIn >= 0)
        {
            // scratch = PWM input * gain * 48 (Bristol);
            // normalized to wavetable samples (x256 port).
            const float* src = in(c.pwmIn);
            const float g = gain(c.pwmIn);
            for (int i = 0; i < frames; ++i)
            {
                pwm[i] = src[i] * g * 256.0f;
            }
            pwmPtr = pwm;
        }
        const float* syncIn = osc == 1 ? out[O_VCO1_SQR] : nullptr;
        vco_[osc].renderAll(pitchMod, pwmPtr, syncIn, osc == 1 && d(8) > 0.5f, out[c.sawOut], out[c.sqrOut],
                            c.sinOut >= 0 ? out[c.sinOut] : nullptr, c.triOut >= 0 ? out[c.triOut] : nullptr, frames);
    }

    // --- Ring modulator (sound 8) -----------------------------
    {
        const float* in1 = in(I_RM1);
        const float* in2 = in(I_RM2);
        const float g1 = clamp01(d(1)), g2 = clamp01(d(2));
        for (int i = 0; i < frames; ++i)
        {
            out[O_RINGMOD][i] = g2 > 0.0f ? in1[i] * in2[i] * g1 * g2 : (in2[i] >= 0.0f ? in1[i] * g1 : 0.0f);
        }
    }

    // --- Voltage processors + lag -----------------------------
    for (int i = 0; i < frames; ++i)
    {
        out[O_MIX_1][i] = -(in(I_MIX_1_1)[i] * gain(I_MIX_1_1) * 2.0f + in(I_MIX_1_2)[i] * gain(I_MIX_1_2) * 2.0f +
                            in(I_MIX_1_3)[i] + in(I_MIX_1_4)[i]);
        out[O_MIX_2][i] = -(in(I_MIX_2_1)[i] * gain(I_MIX_2_1) * 2.0f + in(I_MIX_2_2)[i]);
        out[O_MIX_2_2][i] = out[O_MIX_2][i];
    }
    lag_.render(in(I_LAG), zero, pitch, nullptr, out[O_LAG], frames);

    // --- Electronic switch (sound 10) -------------------------
    for (int i = 0; i < frames; ++i)
    {
        out[O_SWITCH][i] = in(I_SWITCHCLK)[i] >= 0.0f ? in(I_SWITCH_1)[i] : in(I_SWITCH_2)[i];
    }

    // --- Filter mixer + VCF (sound 3) -------------------------
    float* mix = mixBuf_.get(frames);
    float* mod = modBuf_.get(frames);
    for (int i = 0; i < frames; ++i)
    {
        mix[i] = in(I_FILT_RM)[i] * gain(I_FILT_RM) + in(I_FILT_1SQR)[i] * gain(I_FILT_1SQR) +
                 in(I_FILT_2SQR)[i] * gain(I_FILT_2SQR) + in(I_FILT_3TRI)[i] * gain(I_FILT_3TRI) +
                 in(I_FILT_NSE)[i] * gain(I_FILT_NSE) * 0.5f;
    }
    // KBD CV buffer is overwritten with the filter key-track
    // constant before the mod sum (verbatim order): if the
    // filter KBD input is normalled it reads this constant.
    {
        const float cfreq = (float) pitchToFreq(pitch[0]);
        const float g = gain(I_FILT_KBD) * cfreq * 1024.0f / (float) sampleRate_;
        // Only overwrite after oscillators used it (above).
        for (int i = 0; i < frames; ++i)
        {
            out[O_KBD_CV][i] = g;
        }
    }
    for (int i = 0; i < frames; ++i)
    {
        float m = 0.0f;
        const int modIns[3] = {I_FILT_KBD, I_FILT_ADSR, I_FILT_2SIN};
        const float modScale[3] = {1.0f, 0.25f, 0.25f};
        for (int k = 0; k < 3; ++k)
        {
            const int srcOut = inSource_[(size_t) modIns[k]];
            m += in(modIns[k])[i] * internalScale(srcOut) * gain(modIns[k]) * modScale[k];
        }
        mod[i] = m;
    }
    filter_.render(mix, mod, pitch, trigger, out[O_VCF], frames);

    // --- VCA (sound 5) ----------------------------------------
    for (int i = 0; i < frames; ++i)
    {
        mix[i] = in(I_VCA_VCF)[i] * gain(I_VCA_VCF) + in(I_VCA_RM)[i] * gain(I_VCA_RM);
        mod[i] =
            in(I_VCA_AR)[i] * gain(I_VCA_AR) + in(I_VCA_ADSR)[i] * gain(I_VCA_ADSR) + clamp01(d(76)); // VCA Initial Vol
    }
    amp_.render(mix, mod, out[O_VCA], frames);

    // --- Mixer -------------------------------------------------
    for (int i = 0; i < frames; ++i)
    {
        out[O_MIX_OUT1][i] = in(I_MIX_VCF)[i] * gain(I_MIX_VCF);
        out[O_MIX_OUT2][i] = in(I_MIX_VCA)[i] * gain(I_MIX_VCA);
        out[O_MIXER][i] = out[O_MIX_OUT1][i] + out[O_MIX_OUT2][i];
    }

    // --- Postops feeds -----------------------------------------
    if (fxIn)
    {
        copyBuf(fxIn, in(I_MIX_FX), frames);
    }
    if (pan)
    {
        copyBuf(pan, in(I_PAN), frames);
    }
    if (leftIn)
    {
        copyBuf(leftIn, in(I_LEFT_IN), frames);
    }
    if (rightIn)
    {
        copyBuf(rightIn, in(I_RIGHT_IN), frames);
    }
}
