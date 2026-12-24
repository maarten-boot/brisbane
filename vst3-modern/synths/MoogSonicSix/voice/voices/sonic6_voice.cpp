/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// sonic6_voice.cpp — Bristol - Moog Sonic Six voice. See
// sonic6_voice.h. Chain and scalings follow bristolsonic6.c
// operateSonic6Preops / operateOneSonic6Voice /
// operateSonic6Postops / sonic6GlobalController and
// brightonSonic6.c dispatch routines verbatim; mod buffers
// are kept at Bristol scale where Bristol adds them to the
// wavetable step (freqbuf) or filter mod input.

#include "sonic6_voice.h"
#include <cmath>
#include <algorithm>

using namespace bristolvoice;

namespace {
// Stepped panel value: sonic6Callback sends (int)value for
// to != 1 devices (truncation), engine ivalue likewise.
int stepped(float v, int hi)
{
    return std::clamp((int) v, 0, hi);
}
float clamp01(float v)
{
    return std::clamp(v, 0.0f, 1.0f);
}

// LFO waveform flag -> lfo engine waveform (io selection in
// operateSonic6Preops): X 0 tri(io1) 1 ramp(io5) 2 saw(io6,
// down-ramp) 3 square(io2); Y 0 tri 1 ramp 2 saw 3 rand
// (io3, S&H sampled from noise).
int lfoWaveX(int v)
{
    switch (v)
    {
        case 1:
            return lfo::kRamp;
        case 2:
            return lfo::kDownRamp;
        case 3:
            return lfo::kSquare;
        default:
            return lfo::kTri;
    }
}
int lfoWaveY(int v)
{
    switch (v)
    {
        case 1:
            return lfo::kRamp;
        case 2:
            return lfo::kDownRamp;
        case 3:
            return lfo::kSandH;
        default:
            return lfo::kTri;
    }
}

// sonic6Waveform: 2 triangle, 1 ramp, 0 PWM square.
void setWave(prophetdco::ProphetDco& osc, float v)
{
    const int w = stepped(v, 2);
    osc.setRamp(w == 1);
    osc.setTriangle(w == 2);
    osc.setSine(false);
    osc.setPwm(w == 0);
    osc.setSync(false);
}
} // namespace

void Sonic6Voice::setSampleRate(double sr)
{
    if (sr <= 0.0)
    {
        return;
    }
    sampleRate_ = sr;
    oscA_.setSampleRate(sr);
    oscB_.setSampleRate(sr);
    lfoX_.setSampleRate(sr);
    lfoY_.setSampleRate(sr);
    env_.setSampleRate(sr);
    filt_.setSampleRate(sr);
}

void Sonic6Voice::update(const Params& p)
{
    params_ = p;
    const auto& d = p.d;

    // LFO X/Y (sound[7]/[8]): rate scaled by LFO-MasterF when
    // dest == 2 (sonic6LFOFreq); sync on (sonic6Init).
    const int destX = stepped(d[3], 2);
    const int destY = stepped(d[6], 2);
    lfoX_.setRate(clamp01(destX == 2 ? d[0] * d[2] : d[2]));
    lfoY_.setRate(clamp01(destY == 2 ? d[0] * d[4] : d[4]));
    lfoX_.setWaveform(lfoWaveX(stepped(d[1], 3)));
    lfoY_.setWaveform(lfoWaveY(stepped(d[5], 3)));
    lfoX_.setSync(true);
    lfoY_.setSync(true);

    // Oscillators (sound[0]/[1], Prophet DCO): PW param 0,
    // transpose param 1 = 3 - rocker, tune param 2, gain 1
    // (init 0,3 / 1,4 waveform sends cover the mix flags).
    oscA_.setPulseWidth(d[9]);
    oscA_.setTranspose(3 - stepped(d[10], 2));
    oscA_.setTune(d[8]);
    oscA_.setGain(1.0f);
    setWave(oscA_, d[11]);
    oscB_.setPulseWidth(d[18]);
    oscB_.setTranspose(3 - stepped(d[19], 2));
    oscB_.setTune(d[17]);
    oscB_.setGain(1.0f);
    setWave(oscB_, d[20]);

    // Noise (sound[6]): gain 10024/16383, pink amount
    // 4096/16383, WhitePink rocker = param 1 (sonic6Init).
    noise_.setGain(10024.0f / 16383.0f);
    noise_.setPinkAmount(4096.0f / 16383.0f);
    noise_.setPink(d[29] != 0.0f);

    // Ringmod (sound[2]): gains 8192/16383 (sonic6Init).
    ring_.setGain1(8192.0f / 16383.0f);
    ring_.setGain2(8192.0f / 16383.0f);
    ring_.setGain(8192.0f / 16383.0f);

    // ADSR (sound[3]) with EnvType mapping (sonic6Envelope).
    const int envType = stepped(d[39], 3);
    env_.setAttack(d[35]);
    switch (envType)
    {
        case 0: // AR
            env_.setDecay(d[36]);
            env_.setSustain(0.0f);
            env_.setRelease(d[36]);
            break;
        case 1: // ASR
            env_.setDecay(d[38]);
            env_.setSustain(1.0f);
            env_.setRelease(d[38]);
            break;
        case 2: // ADSD
            env_.setDecay(d[36]);
            env_.setSustain(d[37]);
            env_.setRelease(d[36]);
            break;
        default: // ADSR
            env_.setDecay(d[36]);
            env_.setSustain(d[37]);
            env_.setRelease(d[38]);
            break;
    }
    // Velocity rocker (param 5) gates velocity tracking;
    // TriggerKBD (param 6) is rezero.
    env_.setGain(d[40] != 0.0f ? p.velocity : 1.0f);
    env_.setRezero(d[46] != 0.0f);
    env_.setConditional(false);

    // Filter (sound[4]): cutoff/res panel, mod amount 0.5,
    // key-track 0 / 0.5 (sonic6Filter), type 4, gain 1.
    filt_.setCutoff(d[41]);
    filt_.setResonance(d[42]);
    filt_.setModAmount(8192.0f / 16383.0f);
    filt_.setKeyTrack(d[50] != 0.0f ? 8192.0f / 16383.0f : 0.0f);
    filt_.setType(4);
    filt_.setMode(0);
    filt_.setGain(1.0f);
    amp_.setGain(1.0f);
}

void Sonic6Voice::resetEnvelopes()
{
    env_.reset();
    xtrigState_ = ytrigState_ = 0.0f;
}

bool Sonic6Voice::envelopeDone() const
{
    return env_.isDone();
}

void Sonic6Voice::render(const float* gate, const float* trigger, const float* pitch, const float* pitchGlide,
                         const float* extIn, int frames, float* outL, float* outR)
{
    if (frames <= 0 || !outL || !outR || !pitch || !pitchGlide)
    {
        return;
    }
    const Params& p = params_;
    const auto& d = p.d;
    fillZero(outL, frames);
    fillZero(outR, frames);

    float* noiseBuf = noiseBuf_.get(frames);
    float* lfoxBuf = lfoxBuf_.get(frames);
    float* lfoyBuf = lfoyBuf_.get(frames);
    float* lfoxyBuf = lfoxyBuf_.get(frames);
    float* envBuf = envBuf_.get(frames);
    float* envGate = envGateBuf_.get(frames);
    float* oscABuf = oscABuf_.get(frames);
    float* oscBBuf = oscBBuf_.get(frames);
    float* rmBuf = rmBuf_.get(frames);
    float* mixBuf = mixBuf_.get(frames);
    float* filtBuf = filtBuf_.get(frames);
    float* pitchBuf = pitchBuf_.get(frames);
    float* modBuf = modBuf_.get(frames);
    float* pwmBuf = pwmBuf_.get(frames);
    float* extBuf = extBuf_.get(frames);
    float* directBuf = directBuf_.get(frames);
    fillZero(directBuf, frames);
    if (extIn)
    {
        copyBuf(extBuf, extIn, frames);
    }
    else
    {
        fillZero(extBuf, frames);
    }

    // Preops: noise, then LFO X/Y (S&H samples noise).
    // Bristol adds 1.0 to each LFO buffer (bufadd).
    noise_.render(noiseBuf, frames);
    lfoX_.render(noiseBuf, trigger, lfoxBuf, frames);
    lfoY_.render(noiseBuf, trigger, lfoyBuf, frames);
    for (int i = 0; i < frames; ++i)
    {
        lfoxBuf[i] += 1.0f;
        lfoyBuf[i] += 1.0f;
    }

    // ADSR with LFO retrigger (X_TRIGGER / Y_TRIGGER): first
    // sample of the block, rising past 0.5 (verbatim check).
    const bool keyOn = trigger && trigger[0] > 0.5f;
    if (keyOn)
    {
        xtrigState_ = ytrigState_ = 0.0f;
    }
    bool retrig = false;
    if (d[47] != 0.0f)
    {
        if (xtrigState_ < 0.5f && lfoxBuf[0] > 0.5f)
        {
            retrig = true;
        }
        xtrigState_ = lfoxBuf[0];
    }
    if (d[48] != 0.0f)
    {
        if (ytrigState_ < 0.5f && lfoyBuf[0] > 0.5f)
        {
            retrig = true;
        }
        ytrigState_ = lfoyBuf[0];
    }
    for (int i = 0; i < frames; ++i)
    {
        envGate[i] = gate ? gate[i] : 0.0f;
    }
    if (retrig && envGate[0] > 0.5f && !keyOn)
    {
        // KEYREON restrike: brief forced-low gate pulse so the
        // envelope sees a new KEYON edge (program recipe).
        for (int i = 0; i < std::min(frames, 32); ++i)
        {
            envGate[i] = 0.0f;
        }
    }
    env_.render(envGate, envBuf, frames);
    // Bristol adsrbuf scale (peak ~11): port env * 12.
    // envPort[] is envBuf before scaling; keep both uses
    // explicit below via envBristol = envBuf[i] * 12.

    // LFO tempering by dest (0 ADSR, 1 wheel, 2 master).
    const int destX = stepped(d[3], 2);
    const int destY = stepped(d[6], 2);
    for (int i = 0; i < frames; ++i)
    {
        const float envB = envBuf[i] * 12.0f;
        if (destX == 0)
        {
            lfoxBuf[i] = lfoxBuf[i] * 0.1f * envB;
        }
        else if (destX == 1)
        {
            lfoxBuf[i] *= p.modWheel;
        }
        if (destY == 0)
        {
            // Y accumulates (buffer not zeroed, verbatim).
            lfoyBuf[i] += lfoyBuf[i] * 0.1f * envB;
        }
        else if (destY == 1)
        {
            lfoyBuf[i] *= p.modWheel;
        }
    }
    const float genXY = clamp01(d[7]);
    for (int i = 0; i < frames; ++i)
    {
        lfoxyBuf[i] = lfoxBuf[i] * (1.0f - genXY) + lfoyBuf[i] * genXY;
    }

    auto pitchWithStep = [&](float basePitch, float stepAdd) {
        double f = pitchToFreq(basePitch) + (double) stepAdd * sampleRate_ / 1024.0;
        if (f < 0.1)
        {
            f = 0.1;
        }
        return freqToPitch(f);
    };

    // --- OscA -------------------------------------------------
    const int modeA = stepped(d[16], 2); // 0 HIGH, 1 KBD, 2 LFO
    const float* lfoForA = genXY == 1.0f ? lfoxBuf : lfoxyBuf;
    const float modaXy = d[14] * d[14] * 50.0f;
    const float modaAdsr = d[15] * 4.0f;
    for (int i = 0; i < frames; ++i)
    {
        float base = pitch[i];
        if (modeA != 1)
        {
            const float step = modeA == 2 ? 1.0f : 10.0f;
            base = freqToPitch((double) step * sampleRate_ / 1024.0);
        }
        const float add = lfoForA[i] * modaXy + envBuf[i] * 12.0f * modaAdsr;
        pitchBuf[i] = pitchWithStep(base, add);
    }
    fillZero(pwmBuf, frames); // OscA PWM mod = zerobuf
    oscA_.render(pitchBuf, trigger, pwmBuf, nullptr, false, oscABuf, frames);
    // Direct A: oscA * directA (value*128, normalized).
    addScaledInto(directBuf, oscABuf, clamp01(d[43]) * 0.5f, frames);

    // --- OscB -------------------------------------------------
    // Engine swap: device 23 -> modb_a (value^3, OscA audio),
    // device 24 -> modb_xy (value^2*50, LFO).
    const float* lfoForB = genXY == 1.0f ? lfoyBuf : lfoxyBuf;
    const float modbA = d[23] * d[23] * d[23];
    const float modbXy = d[24] * d[24] * 50.0f;
    const float modbPwm = d[25] * 512.0f;
    for (int i = 0; i < frames; ++i)
    {
        const float add = lfoForB[i] * modbXy + oscABuf[i] * 24.0f * modbA;
        pitchBuf[i] = pitchWithStep(pitchGlide[i], add);
        pwmBuf[i] = lfoxyBuf[i] * modbPwm;
    }
    oscB_.render(pitchBuf, trigger, pwmBuf, nullptr, false, oscBBuf, frames);
    addScaledInto(directBuf, oscBBuf, clamp01(d[44]) * 0.5f, frames);

    // --- Ring modulator ---------------------------------------
    // Src1 rocker 0 = OscA, 1 = ext; src2 0 = XY*12, 1 = OscB.
    const float* rmIn1 = d[27] == 0.0f ? oscABuf : extBuf;
    for (int i = 0; i < frames; ++i)
    {
        modBuf[i] = lfoxyBuf[i] * 0.5f; // XY*12 at port scale
    }
    const float* rmIn2 = d[28] == 0.0f ? modBuf : oscBBuf;
    ring_.render(rmIn1, rmIn2, rmBuf, frames);
    // Direct RM: rm * directRM (value*64, half of direct A/B).
    addScaledInto(directBuf, rmBuf, clamp01(d[45]) * 0.25f, frames);

    // --- Mixer --------------------------------------------------
    const float genAB = clamp01(d[26]);
    for (int i = 0; i < frames; ++i)
    {
        const float oscAB = oscABuf[i] * (1.0f - genAB) + oscBBuf[i] * genAB;
        mixBuf[i] = oscAB * clamp01(d[30]) * 4.0f * 0.25f + rmBuf[i] * clamp01(d[31]) * 0.5f +
                    noiseBuf[i] * clamp01(d[33]) + extBuf[i] * clamp01(d[32]);
    }

    // --- Filter -------------------------------------------------
    const float fmodAdsr = d[49] * 2.0f;
    const float fmodXy = d[51] * d[51] * 24.0f;
    for (int i = 0; i < frames; ++i)
    {
        modBuf[i] = envBuf[i] * 12.0f * fmodAdsr + lfoxyBuf[i] * fmodXy;
    }
    // Filter engine pitch pin is Bristol normalized pitch
    // (0.5 = note 69), not Hz.
    float* pitchNormBuf = pitchNormBuf_.get(frames);
    const double hz0 = pitch && pitch[0] > 1.0f ? pitch[0] : 440.0;
    const float pitchNorm = static_cast<float>(0.5 + std::log2(hz0 / 440.0) / 10.0);
    for (int i = 0; i < frames; ++i)
    {
        pitchNormBuf[i] = pitchNorm;
    }
    filt_.render(mixBuf, modBuf, pitchNormBuf, trigger, filtBuf, frames);

    // --- Amplifier / Bypass + direct + master volume ----------
    const bool bypass = d[34] != 0.0f;
    for (int i = 0; i < frames; ++i)
    {
        const float ampOut = bypass ? filtBuf[i] * 1.0f : filtBuf[i] * envBuf[i];
        const float out = (ampOut + directBuf[i]) * clamp01(p.volume);
        outL[i] = out;
        outR[i] = out;
    }
}
