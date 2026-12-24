/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// mini_voice.cpp — Bristol - Minimoog voice. See mini_voice.h.

#include "mini_voice.h"
#include <cmath>
#include <algorithm>

using namespace bristolvoice;

void MiniVoice::setSampleRate(double sr)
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
    filter_.setSampleRate(sr);
    ampEnv_.setSampleRate(sr);
}

void MiniVoice::update(const Params& p)
{
    params_ = p;

    osc1_.setWaveform(p.osc1Wave);
    osc1_.setTranspose(p.osc1Transpose);
    osc1_.setTune(0.5f); // miniInit: bristolMidiSendMsg(0, 2, 8192)
    osc1_.setGain(p.osc1Mix);

    osc2_.setWaveform(p.osc2Wave);
    osc2_.setTranspose(p.osc2Transpose);
    osc2_.setTune(p.osc2Tune);
    osc2_.setGain(p.osc2Mix);

    osc3_.setWaveform(p.osc3Wave);
    osc3_.setTranspose(p.osc3Transpose);
    osc3_.setTune(p.osc3Tune);
    osc3_.setGain(p.osc3Mix);

    // Noise gain is the mix knob; the Mix Noise switch gates it into
    // the scratch. Noise always runs (S&H source for the mod bus).
    noise_.setGain(1.0f);
    noise_.setPink(p.noisePink);
    noise_.setPinkAmount(4096.0f / 16383.0f); // miniInit (7,2,4096)

    // Filter ADSR (sound[3]): sustain = "Filter Release" knob;
    // release = decay if Release switch, else 1024/16383
    // (miniDualFilterDecay). Gain: miniInit sends (3,4,16383).
    filtEnv_.setAttack(p.filtAttack);
    filtEnv_.setDecay(p.filtDecay);
    filtEnv_.setSustain(p.filtSustain);
    filtEnv_.setRelease(p.releaseSwitch ? p.filtDecay : 1024.0f / 16383.0f);
    filtEnv_.setGain(1.0f);

    // Filter (sound[4]): contour = mod amount (param 2), type 4
    // Huovilainen (miniInit sends (4,4,4)), key tracking = "Filter
    // Velocity" button (param 3, 0/1). Resonance clamped 0.95 in
    // the engine (Huovilainen self-oscillation field fix).
    filter_.setCutoff(p.cutoff);
    filter_.setResonance(p.emphasis);
    filter_.setModAmount(p.contour);
    filter_.setKeyTrack(p.filterVelocity ? 1.0f : 0.0f);
    filter_.setType(4);
    filter_.setGain(1.0f);

    // Amp ADSR (sound[5]): sustain = "Release" knob; release = decay
    // if Release switch, else 1024/16383 (miniDualDecay). Gain =
    // master volume, velocity-scaled only if "Filter KBD" (velocity
    // tracking, envelope param 5) is on.
    ampEnv_.setAttack(p.attack);
    ampEnv_.setDecay(p.decay);
    ampEnv_.setSustain(p.sustain);
    ampEnv_.setRelease(p.releaseSwitch ? p.decay : 1024.0f / 16383.0f);
    ampEnv_.setGain(p.masterVolume * (p.filterKbd ? p.velocity : 1.0f));

    amp_.setGain(1.0f);
}

bool MiniVoice::envelopeDone() const
{
    return ampEnv_.isDone();
}

void MiniVoice::render(const float* gate, const float* trigger, const float* pitch, int frames, float* out)
{
    if (frames <= 0 || !out || !pitch)
    {
        return;
    }
    const Params& p = params_;
    if (!p.power)
    {
        fillZero(out, frames);
        return;
    }

    float* osc3Buf = osc3Buf_.get(frames);
    float* noiseBuf = noiseBuf_.get(frames);
    float* modBuf = modBuf_.get(frames);
    float* scratch = scratchBuf_.get(frames);
    float* pitchBuf = pitchBuf_.get(frames);
    float* oscBuf = oscBuf_.get(frames);
    float* fenvBuf = fenvBuf_.get(frames);
    float* filtBuf = filtBuf_.get(frames);
    float* aenvBuf = aenvBuf_.get(frames);

    // --- Osc3: keyboard tracking, or fixed LFO rate from CC1 -------
    if (p.osc3Lfo)
    {
        // bristolmm.c: freqbuf = 0.001 + contcontroller[1] * 0.03125
        // (normalized pitch units; transpose/tune still apply in DCO)
        fillConst(pitchBuf, 0.001f + p.modWheel * 0.03125f, frames);
        osc3_.render(pitchBuf, trigger, osc3Buf, frames);
    }
    else
    {
        osc3_.render(pitch, trigger, osc3Buf, frames);
    }

    noise_.render(noiseBuf, frames);

    fillZero(scratch, frames);
    if (p.mixOsc3)
    {
        addInto(scratch, osc3Buf, frames);
    }
    if (p.mixNoise)
    {
        addScaledInto(scratch, noiseBuf, p.noiseMix, frames);
    }
    // Mix Ext: no external input in the plugin (documented deviation).

    // --- Mod bus (bristolmm.c): S&H of noise on osc3 rising zero
    // crossing, blended with osc3 by mixmod, scaled by CC1. --------
    for (int i = 0; i < frames; ++i)
    {
        if (shLastOsc3_ < 0.0f && osc3Buf[i] >= 0.0f)
        {
            shSample_ = noiseBuf[i];
        }
        shLastOsc3_ = osc3Buf[i];
        modBuf[i] = p.modWheel * (shSample_ * p.modMix + osc3Buf[i] * (1.0f - p.modMix));
    }

    // --- Osc1 / Osc2, optional mod bus into frequency --------------
    // Bristol: freqbuf += modbuf * (0.5 + press + chanpressure),
    // pressure = 0 here (step-domain conversion in renderOsc).
    auto renderOsc = [&](dco::Dco& osc, bool modOn, bool mixOn) {
        if (!mixOn)
        {
            return;
        }
        if (modOn)
        {
            // Bristol freqbuf is step units (1024*freq/sr) and its
            // audio internal scale is 24x our port scale (kOutScale):
            // freqbuf += modbuf * (0.5 + pressure), pressure = 0.
            for (int i = 0; i < frames; ++i)
            {
                const float note = (pitch[i] - 0.5f) * 120.0f + 69.0f;
                const float freq = 440.0f * std::pow(2.0f, (note - 69.0f) / 12.0f);
                const float step = 1024.0f * freq / (float) sampleRate_;
                const float ratio = 1.0f + modBuf[i] * 24.0f * 0.5f / step;
                pitchBuf[i] = pitch[i] + std::log2(std::max(0.01f, ratio)) / 10.0f;
            }
            osc.render(pitchBuf, trigger, oscBuf, frames);
        }
        else
        {
            osc.render(pitch, trigger, oscBuf, frames);
        }
        addInto(scratch, oscBuf, frames);
    };
    renderOsc(osc1_, p.oscMod1, p.mixOsc1);
    renderOsc(osc2_, p.oscMod2, p.mixOsc2);

    // --- Filter envelope (+ mod bus if Filter Mod) -> filter -------
    filtEnv_.render(gate, fenvBuf, frames);
    // Filter mod input scale: Bristol adsrbuf peaks ~11 (our env
    // peaks 0.917 = Bristol/12); contour is the filter mod amount.
    // Feed env*12 so contour behaves as in Bristol (Juno scaling).
    for (int i = 0; i < frames; ++i)
    {
        float m = fenvBuf[i] * 12.0f;
        if (p.filterMod)
        {
            m += modBuf[i] * 12.0f; // bufmerge(modbuf,0.5,adsrbuf,1), 24x port scale
        }
        fenvBuf[i] = m;
    }
    filter_.render(scratch, fenvBuf, pitch, trigger, filtBuf, frames);

    // --- Amp envelope -> amplifier ----------------------------------
    ampEnv_.render(gate, aenvBuf, frames);
    amp_.render(filtBuf, aenvBuf, out, frames);
}
