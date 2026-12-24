/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// proone_voice.cpp — Bristol - Sequential Pro-One voice.
// See proone_voice.h. Mod buses are kept in Bristol internal units
// (bristolprophet1.c bufmerge arithmetic):
//   filter env adsrbuf: port env * 12 (peak 11 * gain)
//   lfobuf:             port LFO tables * 12
//   osc B audio:        port DCO * 24 (kOutScale inverse)
// Destinations: osc freq step += bus; osc PW += bus * 24 samples;
// filter mod = bus * EnvAmt (wheel bus * 0.5 * EnvAmt).

#include "proone_voice.h"
#include <algorithm>
#include <cmath>

using namespace bristolvoice;

void ProOneVoice::setSampleRate(double sr)
{
    if (sr <= 0.0)
    {
        return;
    }
    sampleRate_ = sr;
    lfo_.setSampleRate(sr);
    filtEnv_.setSampleRate(sr);
    oscA_.setSampleRate(sr);
    oscB_.setSampleRate(sr);
    filter_.setSampleRate(sr);
    ampEnv_.setSampleRate(sr);
}

void ProOneVoice::update(const Params& p)
{
    params_ = p;

    // LFO (sound[2], algo 16): rate param 0; retrigger on keypress
    // (pro1Init sends 2,1,1); min/max Hz are lfo.c reset defaults.
    lfo_.setRate(p.lfoRate);
    lfo_.setSync(true);
    lfo_.setMinHz(0.1f);
    lfo_.setMaxHz(20.0f);

    // Noise (sound[7]): no panel dispatch reaches the noise
    // operator; Bristol reset gain gives RMS ~0.12 internal, then
    // the mixer multiplies by mix_n = knob * 32. Normalized by the
    // same /32 as the osc mixer: uniform port noise (RMS
    // gain/sqrt(3)) at gain 0.2 * knob matches Bristol's ratio.
    noise_.setGain(0.2f * p.mixNoise);
    noise_.setPink(false);

    // Filter ADSR (sound[3]): gain = ModFiltEnv (param 4); velocity
    // tracking off (pro1Init 3,5,0), so gain is not velocity scaled.
    filtEnv_.setAttack(p.filtAttack);
    filtEnv_.setDecay(p.filtDecay);
    filtEnv_.setSustain(p.filtSustain);
    filtEnv_.setRelease(p.filtRelease);
    filtEnv_.setGain(p.modFiltEnv);

    // Osc B (sound[1]) then Osc A (sound[0]), Prophet DCO algo 8.
    oscB_.setTranspose(p.oscBOct);
    oscB_.setTune(p.oscBFine);
    oscB_.setRamp(p.oscBSaw);
    oscB_.setTriangle(p.oscBTri);
    oscB_.setSine(false);
    oscB_.setPwm(p.oscBPulse);
    oscB_.setSync(false);
    oscB_.setPulseWidth(p.oscBPW);
    oscB_.setSemitone(0);
    oscB_.setFineSemitone(0.5f);
    oscB_.setBend(0.5f);
    oscB_.setGain(1.0f);

    oscA_.setTranspose(p.oscAOct);
    oscA_.setTune(p.oscAFine);
    oscA_.setRamp(p.oscASaw);
    oscA_.setTriangle(false);
    oscA_.setSine(false);
    oscA_.setPwm(p.oscAPulse);
    oscA_.setSync(p.oscASync);
    oscA_.setPulseWidth(p.oscAPW);
    oscA_.setSemitone(0);
    oscA_.setFineSemitone(0.5f);
    oscA_.setBend(0.5f);
    oscA_.setGain(1.0f);

    // Filter (sound[4]): type 4 Huovilainen (pro1Init 4,4,4); key
    // tracking = KeyAmt knob (param 3, raw 0..1); mod amount is
    // pre-scaled into the mod buffer (EnvAmt), so amount = 1.
    // Resonance clamped 0.95 in the engine (field fix).
    filter_.setCutoff(p.cutoff);
    filter_.setResonance(p.emphasis);
    filter_.setModAmount(1.0f);
    filter_.setKeyTrack(p.keyAmt);
    filter_.setType(4);
    filter_.setGain(1.0f);

    // Amp ADSR (sound[5]): gain = Master Volume (param 4) *
    // velocity (param 5 default tracking on).
    ampEnv_.setAttack(p.attack);
    ampEnv_.setDecay(p.decay);
    ampEnv_.setSustain(p.sustain);
    ampEnv_.setRelease(p.release);
    ampEnv_.setGain(p.masterVolume * p.velocity);

    amp_.setGain(1.0f);
}

bool ProOneVoice::envelopeDone() const
{
    return ampEnv_.isDone();
}

void ProOneVoice::render(const float* gate, const float* trigger, const float* pitch, int frames, float* out)
{
    if (frames <= 0 || !out || !pitch)
    {
        return;
    }
    const Params& p = params_;

    float* lfoBuf = lfoBuf_.get(frames);
    float* fenvBuf = fenvBuf_.get(frames);
    float* noiseBuf = noiseBuf_.get(frames);
    float* oscbBuf = oscbBuf_.get(frames);
    float* prevOscbBuf = prevOscbBuf_.get(frames);
    float* oscaBuf = oscaBuf_.get(frames);
    float* filtInBuf = filtInBuf_.get(frames);
    float* dmodBuf = dmodBuf_.get(frames);
    float* wmodBuf = wmodBuf_.get(frames);
    float* filtModBuf = filtModBuf_.get(frames);
    float* filtBuf = filtBuf_.get(frames);
    float* aenvBuf = aenvBuf_.get(frames);
    float* pitchModBuf = pitchModBuf_.get(frames);
    float* pwmModBuf = pwmModBuf_.get(frames);
    float* gateBuf = gateBuf_.get(frames);

    // --- Preops: LFO merge (operatePro1Preops) -------------------
    // lfobuf = 12 * (selected tri/square/ramp sum), or 12 * sine
    // when no wave switch is on. Rendered into scratch reuse:
    // tri -> pitchModBuf, square -> pwmModBuf, sine -> filtModBuf,
    // ramp -> filtInBuf (all overwritten later).
    lfo_.renderMulti(trigger, pitchModBuf, pwmModBuf, filtModBuf, filtInBuf, frames);
    const bool anyWave = p.lfoTri || p.lfoPulse || p.lfoSaw;
    for (int i = 0; i < frames; ++i)
    {
        float v;
        if (anyWave)
        {
            v = (p.lfoTri ? pitchModBuf[i] : 0.0f) + (p.lfoPulse ? pwmModBuf[i] : 0.0f) +
                (p.lfoSaw ? filtInBuf[i] : 0.0f);
        }
        else
        {
            v = filtModBuf[i]; // sine
        }
        lfoBuf[i] = v * 12.0f;
    }

    // --- Noise + filter envelope ---------------------------------
    noise_.render(noiseBuf, frames);
    filtEnv_.render(gate, fenvBuf, frames);
    for (int i = 0; i < frames; ++i)
    {
        fenvBuf[i] *= 12.0f; // adsrbuf Bristol units
    }

    // Mod bus builder: sources routed direct or wheel (x CC1).
    // oscBSource is port-scale osc B audio (x24 inside).
    auto buildBuses = [&](const float* oscBSource) {
        for (int i = 0; i < frames; ++i)
        {
            float d = 0.0f, w = 0.0f;
            if (p.filtEnvWheel)
            {
                w += fenvBuf[i] * p.modWheel;
            }
            else
            {
                d += fenvBuf[i];
            }
            const float lfoSrc = lfoBuf[i] * p.modLfo;
            if (p.lfoWheel)
            {
                w += lfoSrc * p.modWheel;
            }
            else
            {
                d += lfoSrc;
            }
            const float oscBSrc = oscBSource[i] * 24.0f * p.modOscB;
            if (p.oscBWheel)
            {
                w += oscBSrc * p.modWheel;
            }
            else
            {
                d += oscBSrc;
            }
            dmodBuf[i] = d;
            wmodBuf[i] = w;
        }
    };
    auto destBus = [&](int dest, int i) -> float {
        // Slider: 0 = direct, 1 = off, 2 = wheel.
        return dest == 0 ? dmodBuf[i] : dest == 2 ? wmodBuf[i] : 0.0f;
    };
    // Apply a freq-dest bus to a pitch buffer: Bristol adds the bus
    // to the wavetable step (step = 1024 * freq / sr).
    auto applyFreqMod = [&](const float* basePitch, int dest, float* outPitch) {
        for (int i = 0; i < frames; ++i)
        {
            const float bus = destBus(dest, i);
            if (bus == 0.0f)
            {
                outPitch[i] = basePitch[i];
                continue;
            }
            const double freq = pitchToFreq(basePitch[i]);
            const double step = 1024.0 * freq / sampleRate_;
            const double ratio = 1.0 + (double) bus / step;
            outPitch[i] = basePitch[i] + (float) (std::log2(std::max(0.01, ratio)) / 10.0);
        }
    };

    // --- Osc B (previous block's osc B in its own mod bus) -------
    buildBuses(prevOscbBuf);
    // Base pitch for osc B: keyboard tracking, or Bristol's fixed
    // freqbuf constant 0.1 step; LFO switch scales step by 0.25.
    // Convert step to normalized pitch: freq = step * sr / 1024.
    // (Transpose/tune inside the DCO still apply, as in Bristol.)
    const float* pitchB = pitch;
    if (!p.oscBKey || p.oscBLfo)
    {
        for (int i = 0; i < frames; ++i)
        {
            double step;
            if (p.oscBKey)
            {
                step = 1024.0 * pitchToFreq(pitch[i]) / sampleRate_;
            }
            else
            {
                step = 0.1;
            }
            if (p.oscBLfo)
            {
                step *= 0.25;
            }
            pitchModBuf[i] = freqToPitch(step * sampleRate_ / 1024.0);
        }
        pitchB = pitchModBuf;
    }
    // Freq mod into a second buffer (filtInBuf scratch).
    applyFreqMod(pitchB, p.modOscBFreq, filtInBuf);
    for (int i = 0; i < frames; ++i)
    {
        pwmModBuf[i] = destBus(p.modOscBPW, i) * 24.0f;
    }
    oscB_.render(filtInBuf, trigger, pwmModBuf, nullptr, false, oscbBuf, frames);

    // --- Osc A (fresh osc B in its mod bus; sync from osc B) -----
    buildBuses(oscbBuf);
    applyFreqMod(pitch, p.modOscAFreq, pitchModBuf);
    for (int i = 0; i < frames; ++i)
    {
        pwmModBuf[i] = destBus(p.modOscAPW, i) * 24.0f;
    }
    oscA_.render(pitchModBuf, trigger, pwmModBuf, oscbBuf, p.oscASync, oscaBuf, frames);
    copyBuf(prevOscbBuf, oscbBuf, frames);

    // --- Mixer -> filter ------------------------------------------
    for (int i = 0; i < frames; ++i)
    {
        filtInBuf[i] = oscaBuf[i] * p.mixA + oscbBuf[i] * p.mixB + noiseBuf[i];
    }
    for (int i = 0; i < frames; ++i)
    {
        // Wheel destination is halved in Bristol:
        // bufmerge(wmodbuf, 0.5 * f_envlevel, scratch, 0).
        if (p.modFilter == 2)
        {
            filtModBuf[i] = wmodBuf[i] * 0.5f * p.envAmt;
        }
        else if (p.modFilter == 0)
        {
            filtModBuf[i] = dmodBuf[i] * p.envAmt;
        }
        else
        {
            filtModBuf[i] = 0.0f;
        }
    }
    filter_.render(filtInBuf, filtModBuf, pitch, trigger, filtBuf, frames);

    // --- Amp envelope (+ Repeat retrigger) -> amplifier ----------
    // Repeat: KEYREON on LFO falling zero crossing. The ported
    // ADSR retriggers on a gate rising edge, so force a brief
    // gate-low pulse at the crossing (same restrike the processor
    // uses for multitrig). Bristol checks lfobuf[0] per block;
    // here per sample, same edge.
    const float* ampGate = gate;
    if (p.repeat && gate)
    {
        int cross = -1;
        for (int i = 0; i < frames; ++i)
        {
            if (cross < 0 && lfoHist_ > 0.0f && lfoBuf[i] <= 0.0f)
            {
                cross = i;
            }
            lfoHist_ = lfoBuf[i];
            gateBuf[i] = gate[i];
        }
        if (cross >= 0 && gate[cross] > 0.5f)
        {
            const int low = std::min(frames - cross, 32);
            for (int i = 0; i < low; ++i)
            {
                gateBuf[cross + i] = 0.0f;
            }
            ampGate = gateBuf;
        }
    }
    else if (frames > 0)
    {
        lfoHist_ = lfoBuf[frames - 1];
    }

    ampEnv_.render(ampGate, aenvBuf, frames);
    amp_.render(filtBuf, aenvBuf, out, frames);
}
