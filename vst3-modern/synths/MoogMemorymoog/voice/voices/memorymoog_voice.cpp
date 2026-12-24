/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// memorymoog_voice.cpp — Bristol - Moog Memorymoog voice.
// See memorymoog_voice.h. Mod buses in Bristol internal units:
//   filter env adsrbuf: port env * 12 (peak 11 * gain 1)
//   osc audio:          port DCO * 24 (kOutScale inverse)
//   lfobuf:             unit LFO tables (lfo.c +-1, square +-2/3)
// Destinations: osc freq step += Bristol coefficient * source;
// osc PW scratch is wavetable samples; filter mod scratch in
// Bristol units (filter engine mod input).

#include "memorymoog_voice.h"
#include <algorithm>
#include <cmath>

using namespace bristolvoice;

namespace {
// LFO waveform selector (126,4): 0 Tri io[1], 1 Saw io[5],
// 2 Ramp io[6], 3 Square io[2], 4 S&H io[3] (input io[0]).
int lfoWaveIndex(const MemorymoogVoice::Params& p)
{
    for (int i = 0; i < 5; ++i)
    {
        if (p.on(53 + i))
        {
            return i;
        }
    }
    return 4; // postMemory default: last radio
}
void setupLfo(lfo::Lfo& l, const MemorymoogVoice::Params& p)
{
    l.setRate(p.d[52]);
    l.setSync(false);
    l.setMinHz(0.1f);
    l.setMaxHz(20.0f);
    switch (lfoWaveIndex(p))
    {
        case 0:
            l.setWaveform(lfo::kTri);
            break;
        case 1:
            l.setWaveform(lfo::kRamp);
            break; // sawtooth io[5]
        case 2:
            l.setWaveform(lfo::kDownRamp);
            break; // ramp io[6]
        case 3:
            l.setWaveform(lfo::kSquare);
            break;
        default:
            l.setWaveform(lfo::kSandH);
            break;
    }
}
int radioIndex(const MemorymoogVoice::Params& p, int base, int count, int fallback)
{
    for (int i = 0; i < count; ++i)
    {
        if (p.on(base + i))
        {
            return i;
        }
    }
    return fallback; // postMemory: last radio when none set
}
} // namespace

// ------------------------------------------------------------------
// MemorymoogGlobal: memorymoogPreops
// ------------------------------------------------------------------
void MemorymoogGlobal::setSampleRate(double sr)
{
    if (sr <= 0.0)
    {
        return;
    }
    sampleRate_ = sr;
    lfo_.setSampleRate(sr);
}

void MemorymoogGlobal::update(const MemorymoogVoice::Params& p)
{
    params_ = p;
    setupLfo(lfo_, p);
    noise_.setGain(1.0f);
    noise_.setPink(false);
}

void MemorymoogGlobal::render(int frames)
{
    if (frames <= 0)
    {
        return;
    }
    float* raw = rawNoiseBuf_.get(frames);
    float* noiseOut = noiseBuf_.get(frames);
    float* lfoOut = lfoBuf_.get(frames);
    noise_.render(raw, frames);
    for (int i = 0; i < frames; ++i)
    {
        noiseOut[i] = raw[i] * 0.2f; // mixer-ready (Prophet port level)
    }
    if (!params_.on(83)) // G-Multi off: LFO in preops
    {
        // S&H samples the noise buffer; scaled 0.1 of unit noise
        // (Bristol samples internal-level noise, see header).
        float* sh = shBuf_.get(frames);
        for (int i = 0; i < frames; ++i)
        {
            sh[i] = raw[i] * 0.1f;
        }
        lfo_.render(sh, nullptr, lfoOut, frames);
    }
    else
    {
        fillZero(lfoOut, frames); // voices run their own LFO
    }
}

// ------------------------------------------------------------------
// MemorymoogVoice: operateOneMemoryMoog
// ------------------------------------------------------------------
void MemorymoogVoice::setSampleRate(double sr)
{
    if (sr <= 0.0)
    {
        return;
    }
    sampleRate_ = sr;
    osc1_.setSampleRate(sr);
    osc2_.setSampleRate(sr);
    osc3_.setSampleRate(sr);
    filtEnv_.setSampleRate(sr);
    ampEnv_.setSampleRate(sr);
    filter_.setSampleRate(sr);
    lfo_->setSampleRate(sr);
}

void MemorymoogVoice::update(const Params& p)
{
    params_ = p;
    const auto& d = p.d;

    auto setupOsc = [](prophetdco::ProphetDco& osc, int transpose, float tune, float pw, bool square, bool ramp,
                       bool tri) {
        osc.setTranspose(transpose);
        osc.setTune(tune);
        osc.setPulseWidth(pw);
        osc.setPwm(square);
        osc.setRamp(ramp);
        osc.setTriangle(tri);
        osc.setSine(false);
        osc.setSync(false);
        osc.setSemitone(0);
        osc.setFineSemitone(0.5f);
        osc.setBend(0.5f);
        osc.setGain(1.0f);
    };
    // Osc1 tune is the memMoogInit constant 8192 (~0.5).
    setupOsc(osc1_, radioIndex(p, 0, 4, 3), 0.5f, d[5], p.on(6), p.on(7), p.on(8));
    setupOsc(osc2_, radioIndex(p, 9, 4, 3), d[13], d[14], p.on(15), p.on(16), p.on(17));
    osc2_.setSync(p.on(4)); // Osc1-Sync dispatch (1,7)
    // Osc3-LFO: DCO transpose 10 (0.015) replaces the radio
    // transpose; applied as pitch offset in render(), so the
    // DCO transpose itself is neutral (step 2 = 1.0x) while on.
    setupOsc(osc3_, p.on(27) ? 2 : radioIndex(p, 18, 4, 3), d[22], d[23], p.on(24), p.on(25), p.on(26));

    // Filter ADSR (sound[4]): gain max, velocity off (memMoogInit).
    filtEnv_.setAttack(d[36]);
    filtEnv_.setDecay(d[37]);
    filtEnv_.setSustain(d[38]);
    filtEnv_.setRelease(d[39]);
    filtEnv_.setGain(1.0f);
    filtEnv_.setRezero(false);
    filtEnv_.setConditional(false);

    // Filter (sound[3]): type 4, mod amount 1 (memMoogInit);
    // keytrack (b40 + 2*b41)/3 (filterTrack).
    filter_.setCutoff(d[33]);
    filter_.setResonance(d[34]);
    filter_.setModAmount(1.0f);
    filter_.setKeyTrack(((p.on(40) ? 1.0f : 0.0f) + (p.on(41) ? 2.0f : 0.0f)) / 3.0f);
    filter_.setType(4);
    filter_.setGain(1.0f);

    // Amp ADSR (sound[6]): gain = ProgVolume * velocity
    // (velocity tracking default on). Env-Release jointRelease:
    // on -> release 10/16383. Env-KBD (6,8): attack scaled by
    // (1 - velocity) (envelope.c MM_PARAM, exponential attack).
    ampEnv_.setAttack(p.on(48) ? d[42] * (1.0f - p.velocity) : d[42]);
    ampEnv_.setDecay(d[43]);
    ampEnv_.setSustain(d[44]);
    ampEnv_.setRelease(p.on(49) ? 10.0f / 16383.0f : d[45]);
    ampEnv_.setGain(d[50] * p.velocity);
    ampEnv_.setRezero(p.on(46));
    ampEnv_.setConditional(p.on(47));
    amp_.setGain(1.0f);
    ampPoly_.setGain(1.0f);

    setupLfo(*lfo_, p); // G-Multi per-voice LFO
}

bool MemorymoogVoice::envelopeDone() const
{
    return ampEnv_.isDone();
}

void MemorymoogVoice::render(const float* gate, const float* trigger, const float* pitch, const float* lfoIn,
                             const float* noise, int frames, float* out)
{
    if (frames <= 0 || !out || !pitch)
    {
        return;
    }
    const Params& p = params_;
    const auto& d = p.d;

    // modval = lfogain * CC1 (+ pedal2 mod term)
    float modval = d[90] * p.modWheel;
    if (p.on(79))
    {
        modval += p.pedal2 * d[78];
    }
    const float modmode = p.on(68) ? -1.0f : 1.0f; // PolyMod-Invert

    // LFO buffer: global preops, or per-voice when G-Multi.
    const float* lfo = lfoIn;
    if (p.on(83))
    {
        float* buf = lfoBuf_.get(frames);
        // S&H input is the noise buffer (mixer scale / 2 = 0.1 unit).
        float* sh = shBuf_.get(frames);
        for (int i = 0; i < frames; ++i)
        {
            sh[i] = noise ? noise[i] * 0.5f : 0.0f;
        }
        lfo_->render(sh, nullptr, buf, frames);
        lfo = buf;
    }

    float* pitchMod = pitchMod_.get(frames);
    float* stepMod = stepMod_.get(frames);
    float* pwmMod = pwmMod_.get(frames);
    float* osc1Buf = osc1Buf_.get(frames);
    float* osc2Buf = osc2Buf_.get(frames);
    float* osc3Buf = osc3Buf_.get(frames);
    float* scratch = scratch_.get(frames);
    float* fenvBuf = fenvBuf_.get(frames);
    float* mixBuf = mixBuf_.get(frames);
    float* filtModBuf = filtModBuf_.get(frames);
    float* filtBuf = filtBuf_.get(frames);
    float* aenvBuf = aenvBuf_.get(frames);

    auto applyStepMod = [&](const float* base, const float* step, float* dst) {
        for (int i = 0; i < frames; ++i)
        {
            if (step[i] == 0.0f)
            {
                dst[i] = base[i];
                continue;
            }
            const double freq = pitchToFreq(base[i]);
            const double st = 1024.0 * freq / sampleRate_;
            const double ratio = 1.0 + (double) step[i] / st;
            dst[i] = base[i] + (float) (std::log2(std::max(0.01, ratio)) / 10.0);
        }
    };
    const float pedalPitchStep = p.on(75) ? d[74] * p.pedal1 * 12.0f : 0.0f;

    // --- Osc3 first (PolyMod source) -------------------------------
    {
        // Osc3-KBD inverted as written: flag set -> fixed 0.1 step.
        const float fixedPitch = freqToPitch(0.1 * sampleRate_ / 1024.0);
        const float lfoOff = p.on(27) ? (float) (std::log2(0.015) / 10.0) : 0.0f;
        for (int i = 0; i < frames; ++i)
        {
            pitchMod[i] = (p.on(28) ? fixedPitch : pitch[i]) + lfoOff;
        }
        for (int i = 0; i < frames; ++i)
        {
            float step = pedalPitchStep;
            if (p.on(60) && lfo) // Mod-FM3: freq += lfo * modval
            {
                step += lfo[i] * modval;
            }
            stepMod[i] = step;
            pwmMod[i] = (p.on(63) && lfo) // Mod-PW3
                            ? lfo[i] * 512.0f * modval
                            : 0.0f;
        }
        applyStepMod(pitchMod, stepMod, pitchMod);
        osc3_.render(pitchMod, trigger, pwmMod, nullptr, false, osc3Buf, frames);
    }

    // --- Filter ADSR + PolyMod scratch ------------------------------
    filtEnv_.render(gate, fenvBuf, frames);
    for (int i = 0; i < frames; ++i)
    {
        fenvBuf[i] *= 12.0f; // adsrbuf Bristol units
    }
    if (p.on(67)) // PolyMod-Cont: Amp(osc3, env) * pmOsc3*pmEnv
    {
        // Port amp (osc3 * env/12), scaled back to internal units.
        for (int i = 0; i < frames; ++i)
        {
            scratch[i] = osc3Buf[i] * 24.0f * (fenvBuf[i] / 12.0f) * d[65] * d[66] * modmode;
        }
    }
    else
    {
        for (int i = 0; i < frames; ++i)
        {
            scratch[i] = (osc3Buf[i] * 24.0f * d[65] + fenvBuf[i] * d[66]) * modmode;
        }
    }

    // --- Osc1 ---------------------------------------------------------
    {
        for (int i = 0; i < frames; ++i)
        {
            float step = pedalPitchStep;
            if (p.on(58) && lfo) // Mod-FM1
            {
                step += lfo[i] * modval;
            }
            if (p.on(69)) // PolyMod-FM1: freq += scratch * 0.5
            {
                step += scratch[i] * 0.5f;
            }
            stepMod[i] = step;
            float pwm = (p.on(61) && lfo) // Mod-PW1
                            ? lfo[i] * 512.0f * modval
                            : 0.0f;
            if (p.on(71)) // PolyMod-PM1: modbuf += scratch * 25
            {
                pwm += scratch[i] * 25.0f;
            }
            pwmMod[i] = pwm;
        }
        applyStepMod(pitch, stepMod, pitchMod);
        osc1_.render(pitchMod, trigger, pwmMod, nullptr, false, osc1Buf, frames);
    }

    // --- Osc2 (hard-sync from Osc1 when Osc1-Sync on) -----------------
    {
        const float pedalOsc2Step = p.on(80) ? d[78] * p.pedal2 * 12.0f : 0.0f;
        for (int i = 0; i < frames; ++i)
        {
            float step = pedalPitchStep + pedalOsc2Step;
            if (p.on(59) && lfo) // Mod-FM2
            {
                step += lfo[i] * modval;
            }
            if (p.on(70)) // PolyMod-FM2
            {
                step += scratch[i] * 0.5f;
            }
            stepMod[i] = step;
            float pwm = (p.on(62) && lfo) // Mod-PW2
                            ? lfo[i] * 512.0f * modval
                            : 0.0f;
            if (p.on(72)) // PolyMod-PM2
            {
                pwm += scratch[i] * 25.0f;
            }
            pwmMod[i] = pwm;
        }
        applyStepMod(pitch, stepMod, pitchMod);
        osc2_.render(pitchMod, trigger, pwmMod, p.on(4) ? osc1Buf : nullptr, p.on(4), osc2Buf, frames);
    }

    // --- Mixer ----------------------------------------------------------
    for (int i = 0; i < frames; ++i)
    {
        mixBuf[i] = osc1Buf[i] * d[29] + osc2Buf[i] * d[30] + osc3Buf[i] * d[31] + (noise ? noise[i] * d[32] : 0.0f);
    }

    // --- Filter -----------------------------------------------------------
    // adsrbuf = env * fenvgain (+ lfo*modval*2 Mod-Filter;
    // + scratch PolyMod-Filt; + pedal filt amount*pedal*8)
    const float pedalFilt = p.on(76) ? d[74] * p.pedal1 * 8.0f : 0.0f;
    for (int i = 0; i < frames; ++i)
    {
        float m = fenvBuf[i] * d[35] + pedalFilt;
        if (p.on(64) && lfo)
        {
            m += lfo[i] * modval * 2.0f;
        }
        if (p.on(73))
        {
            m += scratch[i];
        }
        filtModBuf[i] = m;
    }
    filter_.render(mixBuf, filtModBuf, pitch, trigger, filtBuf, frames);

    // --- Amp ADSR + amplifier ----------------------------------------------
    ampEnv_.render(gate, aenvBuf, frames);
    amp_.render(filtBuf, aenvBuf, out, frames);
}
