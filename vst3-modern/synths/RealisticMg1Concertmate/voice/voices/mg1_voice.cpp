/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// mg1_voice.cpp — Bristol - Realistic MG-1 Concertmate voice.
// See mg1_voice.h. Chain and scalings follow
// bristolrealistic.c mg1Preops / operateOneMg1 / mg1Postops /
// mg1Controller and brightonRealistic.c dispatch routines
// verbatim; mod buffers are kept at Bristol scale where
// Bristol adds them to the wavetable step (freqbuf) or the
// filter mod input.

#include "mg1_voice.h"
#include <cmath>
#include <algorithm>

using namespace bristolvoice;

namespace {
// Stepped panel value: realisticCallback sends (int)value for
// to != 1 devices (truncation), engine ivalue likewise.
int stepped(float v, int hi)
{
    return std::clamp((int) v, 0, hi);
}
float clamp01(float v)
{
    return std::clamp(v, 0.0f, 1.0f);
}

// realisticOscWave: 0 = PWM square (tri off), 1 = triangle
// (PWM off). Ramp/sine are never enabled (DCO reset off).
void setWave(prophetdco::ProphetDco& osc, float v)
{
    const bool tri = v != 0.0f;
    osc.setRamp(false);
    osc.setTriangle(tri);
    osc.setSine(false);
    osc.setPwm(!tri);
}
} // namespace

void Mg1Voice::setSampleRate(double sr)
{
    if (sr <= 0.0)
    {
        return;
    }
    sampleRate_ = sr;
    osc1_.setSampleRate(sr);
    osc2_.setSampleRate(sr);
    lfo_.setSampleRate(sr);
    env_.setSampleRate(sr);
    filt_.setSampleRate(sr);
    for (auto& v : poly_)
    {
        v.osc.setSampleRate(sr);
        v.env.setSampleRate(sr);
    }
}

void Mg1Voice::update(const Params& p)
{
    params_ = p;
    paramsValid_ = true;
    const auto& d = p.d;

    // LFO (sound[2]): rate d5, sync on (realisticInit 2,1,1).
    lfo_.setRate(clamp01(d[5]));
    lfo_.setSync(true);

    // Osc1 (sound[0]): PW full (init 0,0,16383), transpose
    // d9 -> steps 2/1/0, fine d0, gain full, sync off (0,7,0).
    osc1_.setPulseWidth(1.0f);
    osc1_.setTranspose(2 - stepped(d[9], 2));
    osc1_.setFineSemitone(clamp01(d[0]));
    osc1_.setTune(0.5f);
    osc1_.setGain(1.0f);
    osc1_.setSync(false);
    setWave(osc1_, d[10]);

    // Osc2 (sound[1]): PW half (init 1,0,8192), transpose
    // d12 -> steps 3/2/1, detune d11 (param 2, +-7 st), fine
    // d0, gain full, sync flag d8 (dispatch 1,7).
    osc2_.setPulseWidth(0.5f);
    osc2_.setTranspose(3 - stepped(d[12], 2));
    osc2_.setTune(clamp01(d[11]));
    osc2_.setFineSemitone(clamp01(d[0]));
    osc2_.setGain(1.0f);
    osc2_.setSync(d[8] != 0.0f);
    setWave(osc2_, d[13]);

    // Poly osc (sound[7], per voice): PW full, PWM square on
    // (init 7,0,16383 / 7,6,1), gain d26 (dispatch 7,3), fine
    // d1 (dispatch 7,10), transpose unity.
    for (auto& v : poly_)
    {
        v.osc.setPulseWidth(1.0f);
        v.osc.setTranspose(2);
        v.osc.setTune(0.5f);
        v.osc.setFineSemitone(clamp01(d[1]));
        v.osc.setGain(clamp01(d[26]));
        v.osc.setSync(false);
        v.osc.setRamp(false);
        v.osc.setTriangle(false);
        v.osc.setSine(false);
        v.osc.setPwm(true);
        // Grooming ADSR (sound[8], realisticInit constants):
        // attack/decay/release 10, sustain 8192, gain full
        // (velocity tracking param 5 = 1 reset default).
        v.env.setAttack(10.0f / 16383.0f);
        v.env.setDecay(10.0f / 16383.0f);
        v.env.setSustain(8192.0f / 16383.0f);
        v.env.setRelease(10.0f / 16383.0f);
        v.env.setGain(v.velocity);
        v.env.setRezero(false);
        v.env.setConditional(false);
    }

    // Noise (sound[6]): gain full (init 6,0,16383), white.
    noise_.setGain(1.0f);
    noise_.setPink(false);

    // Ringmod (sound[9]): gains full (init 9,0/9,1,16383),
    // output gain = Mix-Bell d25 (dispatch 9,2).
    ring_.setGain1(1.0f);
    ring_.setGain2(1.0f);
    ring_.setGain(clamp01(d[25]));

    // Mono contour ADSR (sound[4]): attack d16; decay =
    // release = d17 and sustain full only when d14 == 0
    // (realisticDecay); gain = velocity (init 4,4,16383 with
    // velocity tracking), rezero/conditional off (reset).
    env_.setAttack(clamp01(d[16]));
    env_.setDecay(clamp01(d[17]));
    env_.setSustain(stepped(d[14], 2) == 0 ? 1.0f : 0.0f);
    env_.setRelease(clamp01(d[17]));
    env_.setGain(monoVelocity_);
    env_.setRezero(false);
    env_.setConditional(false);

    // Filter (sound[3]): cutoff d19, emphasis d20, key track
    // d18 -> 1.0/0.25/0 (realisticFiltKey), mod amount 1.0
    // (reset), type 4 (init 3,4,4), gain 1 (reset), LP.
    filt_.setCutoff(clamp01(d[19]));
    filt_.setResonance(clamp01(d[20]));
    const int kt = stepped(d[18], 2);
    filt_.setKeyTrack(kt == 0 ? 1.0f : (kt == 1 ? 4096.0f / 16383.0f : 0.0f));
    filt_.setModAmount(1.0f);
    filt_.setType(4);
    filt_.setMode(0);
    filt_.setGain(1.0f);
    amp_.setGain(1.0f);
}

void Mg1Voice::noteOn(int note, float velocity, bool monoRetrigger)
{
    // Poly voice: reuse same-note voice, else free, else steal
    // oldest (32 voices, realisticApp).
    PolyVoice* slot = nullptr;
    for (auto& v : poly_)
    {
        if (v.note == note)
        {
            slot = &v;
            break;
        }
    }
    if (!slot)
    {
        for (auto& v : poly_)
        {
            if (v.note < 0 || (v.env.isDone() && !v.gate))
            {
                slot = &v;
                break;
            }
        }
    }
    if (!slot)
    {
        slot = &poly_[0];
        for (auto& v : poly_)
        {
            if (v.age < slot->age)
            {
                slot = &v;
            }
        }
    }
    slot->note = note;
    slot->gate = true;
    slot->triggerPending = true;
    slot->velocity = velocity;
    slot->age = ++ageCounter_;
    slot->env.setGain(velocity);

    // Mono section: last-note priority (processor stack).
    monoNote_ = note;
    monoGate_ = true;
    monoVelocity_ = velocity;
    if (monoRetrigger)
    {
        monoTriggerPending_ = true;
    }
    if (!havePitch_)
    {
        currentPitch_ = 0.5f + ((float) note - 69.0f) / 120.0f;
        havePitch_ = true;
    }
}

void Mg1Voice::noteOff(int note)
{
    for (auto& v : poly_)
    {
        if (v.note == note)
        {
            v.gate = false;
        }
    }
}

void Mg1Voice::monoGateOff()
{
    // gated == 0 (continuous): Bristol clears KEYOFF flags in
    // mg1Postops, so the mono contour ignores note-off. The
    // processor still forces release on CC123/panic via
    // allNotesOff().
    if (paramsValid_ && stepped(params_.d[15], 2) == 0)
    {
        return;
    }
    monoGate_ = false;
}

void Mg1Voice::monoFallback(int note, float velocity)
{
    monoNote_ = note;
    monoGate_ = true;
    monoVelocity_ = velocity;
    monoTriggerPending_ = true;
}

void Mg1Voice::allNotesOff(bool soundOff)
{
    for (auto& v : poly_)
    {
        v.gate = false;
        if (soundOff)
        {
            v.note = -1;
            v.env.reset();
        }
    }
    monoGate_ = false;
    if (soundOff)
    {
        monoNote_ = -1;
        monoTriggerPending_ = false;
        env_.reset();
        filt_.reset();
    }
}

bool Mg1Voice::isActive() const
{
    if (monoGate_ || monoTriggerPending_)
    {
        return true;
    }
    if (!env_.isDone())
    {
        return true;
    }
    for (const auto& v : poly_)
    {
        if (v.gate || v.triggerPending || (v.note >= 0 && !v.env.isDone()))
        {
            return true;
        }
    }
    return false;
}

void Mg1Voice::render(int frames, float* outL, float* outR)
{
    if (frames <= 0 || !outL || !outR)
    {
        return;
    }
    fillZero(outL, frames);
    fillZero(outR, frames);
    if (!paramsValid_)
    {
        update(Params());
    }
    const auto& d = params_.d;

    float* noiseBuf = noiseBuf_.get(frames);
    float* triBuf = triBuf_.get(frames);
    float* squareBuf = squareBuf_.get(frames);
    float* shBuf = shBuf_.get(frames);
    float* modBuf = modBuf_.get(frames);
    float* scratch = scratchBuf_.get(frames);
    float* osc1Buf = osc1Buf_.get(frames);
    float* osc2Buf = osc2Buf_.get(frames);
    float* prevOsc1 = prevOsc1Buf_.get(frames);
    float* prevOsc2 = prevOsc2Buf_.get(frames);
    float* envBuf = envBuf_.get(frames);
    float* gateBuf = gateBuf_.get(frames);
    float* trigBuf = trigBuf_.get(frames);
    float* pitchBuf = pitchBuf_.get(frames);
    float* filtBuf = filtBuf_.get(frames);
    float* polyOsc = polyOscBuf_.get(frames);
    float* polyEnv = polyEnvBuf_.get(frames);
    float* zeroBuf = zeroBuf_.get(frames);
    fillZero(zeroBuf, frames);
    if (prevFrames_ < frames)
    {
        // Previous-block osc buffers start silent (Bristol
        // bristolmalloc0); only the new tail needs zeroing.
        for (int i = prevFrames_; i < frames; ++i)
        {
            prevOsc1[i] = prevOsc2[i] = 0.0f;
        }
    }

    // Mono trigger pulse (KEYON): gate pulse + trigger sample
    // so envelopes/LFO/DCO phase restrike even legato.
    fillZero(trigBuf, frames);
    const bool monoTrig = monoTriggerPending_;
    if (monoTrig)
    {
        trigBuf[0] = 1.0f;
        monoTriggerPending_ = false;
    }

    // --- mg1Preops: ringmod (prev-block oscs) -> scratch ----
    ring_.render(prevOsc1, prevOsc2, scratch, frames);
    // Noise, then LFO tri/square/S&H (S&H samples noise).
    noise_.render(noiseBuf, frames);
    lfo_.renderTriSquareSH(noiseBuf, trigBuf, triBuf, squareBuf, shBuf, frames);
    const int lfoSelect = stepped(d[6], 2);
    const float* lfoBuf = lfoSelect == 0 ? shBuf : (lfoSelect == 1 ? squareBuf : triBuf);
    copyBuf(modBuf, lfoBuf, frames);

    // --- operateOneMg1 per poly voice -> scratch ------------
    for (auto& v : poly_)
    {
        if (v.note < 0)
        {
            continue;
        }
        if (!v.gate && v.env.isDone() && !v.triggerPending)
        {
            v.note = -1; // idle poly voice not rendered
            continue;
        }
        for (int i = 0; i < frames; ++i)
        {
            gateBuf[i] = v.gate ? 1.0f : 0.0f;
        }
        const bool polyTrig = v.triggerPending;
        if (polyTrig)
        {
            for (int i = 0; i < std::min(frames, 32); ++i)
            {
                gateBuf[i] = 0.0f;
            }
            v.triggerPending = false;
        }
        v.env.render(gateBuf, polyEnv, frames);
        const float pp = 0.5f + ((float) v.note + params_.bendSemis - 69.0f) / 120.0f;
        fillConst(pitchBuf, pp, frames);
        // Poly DCO trigger = its own KEYON gate pulse above;
        // phase reset via trigger buffer on first sample.
        fillZero(trigBuf, frames);
        if (polyTrig)
        {
            trigBuf[0] = 1.0f;
        }
        v.osc.render(pitchBuf, trigBuf, zeroBuf, nullptr, false, polyOsc, frames);
        // Bristol: oscp * 12 -> amplifier (grooming env) ->
        // scratch. Normalized (see header).
        for (int i = 0; i < frames; ++i)
        {
            scratch[i] += polyOsc[i] * polyEnv[i];
        }
    }
    // Restore mono trigger for osc/filter KEYON below.
    fillZero(trigBuf, frames);
    if (monoTrig)
    {
        trigBuf[0] = 1.0f;
    }

    // --- mg1Postops: mono oscs ------------------------------
    // Glide: glide = d4^2 * glidemax (5 s), linear in pitch
    // (fillFreqTable glide), tone mod added in step units:
    // freq += modbuf * tonemod^2 * samplerate/1024.
    const float glideSec = clamp01(d[4]) * clamp01(d[4]) * 5.0f;
    const float targetPitch = monoNote_ >= 0 ? 0.5f + ((float) monoNote_ - 69.0f) / 120.0f : currentPitch_;
    const float toneMod = clamp01(d[2]) * clamp01(d[2]);
    if (targetPitch != glideTarget_)
    {
        glideTarget_ = targetPitch;
        glideStep_ = glideSec > 0.0f ? std::abs(targetPitch - currentPitch_) / (glideSec * (float) sampleRate_) : 0.0f;
    }
    const float glideStep = glideStep_;
    for (int i = 0; i < frames; ++i)
    {
        if (glideSec > 0.0f && havePitch_)
        {
            const float step = glideStep;
            const float diff = targetPitch - currentPitch_;
            if (std::abs(diff) <= step)
            {
                currentPitch_ = targetPitch;
            }
            else
            {
                currentPitch_ += diff > 0.0f ? step : -step;
            }
        }
        else
        {
            currentPitch_ = targetPitch;
        }
        const double f = pitchToFreq(currentPitch_ + params_.bendSemis / 120.0f) +
                         (double) modBuf[i] * toneMod * sampleRate_ / 1024.0;
        pitchBuf[i] = freqToPitch(std::max(0.1, f));
    }
    osc1_.render(pitchBuf, trigBuf, zeroBuf, nullptr, false, osc1Buf, frames);
    // Osc2 sync source is osc1 (io[3] left as osc1buf).
    osc2_.render(pitchBuf, trigBuf, zeroBuf, osc1Buf, d[8] != 0.0f, osc2Buf, frames);

    // --- Mono contour ADSR ----------------------------------
    // Env trigger (d7 == 0 -> M_TRIG): LFO square sign gates
    // the contour (KEYREON on rise, KEYOFF on fall in
    // Bristol's per-segment check; per-sample here).
    const bool envTrig = d[7] == 0.0f;
    for (int i = 0; i < frames; ++i)
    {
        bool g = monoGate_;
        if (envTrig && monoGate_)
        {
            g = squareBuf[i] > 0.0f;
        }
        gateBuf[i] = g ? 1.0f : 0.0f;
    }
    if (monoTrig && monoGate_)
    {
        // KEYON/REON restrike: brief forced-low gate pulse so
        // the contour sees a new edge even legato.
        for (int i = 0; i < std::min(frames, 32); ++i)
        {
            gateBuf[i] = 0.0f;
        }
    }
    env_.render(gateBuf, envBuf, frames);
    prevSquare_ = squareBuf[0];

    // --- Mix into scratch -----------------------------------
    // Bristol gains osc value*64, noise value*32; normalized.
    addScaledInto(scratch, osc1Buf, clamp01(d[22]), frames);
    addScaledInto(scratch, osc2Buf, clamp01(d[23]), frames);
    addScaledInto(scratch, noiseBuf, clamp01(d[24]) * 0.5f, frames);

    // --- Filter ---------------------------------------------
    // modbuf = modbuf*filtermod^2 + monoEnv(Bristol scale,
    // port*12)*filterenv; filter mod amount 1.0.
    const float filterMod = clamp01(d[3]) * clamp01(d[3]);
    const float filterEnv = clamp01(d[21]);
    for (int i = 0; i < frames; ++i)
    {
        modBuf[i] = modBuf[i] * filterMod + envBuf[i] * 12.0f * filterEnv;
    }
    const float pitchNorm = currentPitch_ + params_.bendSemis / 120.0f;
    fillConst(pitchBuf, pitchNorm, frames);
    filt_.render(scratch, modBuf, pitchBuf, trigBuf, filtBuf, frames);

    // --- Amplifier / gate bypass + master -------------------
    const bool gated = stepped(d[15], 2) == 1;
    const float master = clamp01(d[27]);
    for (int i = 0; i < frames; ++i)
    {
        float out;
        if (gated)
        {
            // M_GATE: filter straight through (Bristol x12,
            // normalized), only while the mono gate is held.
            out = monoGate_ ? filtBuf[i] : 0.0f;
        }
        else
        {
            out = filtBuf[i] * envBuf[i];
        }
        out *= master;
        outL[i] = out;
        outR[i] = out;
    }

    // Save osc buffers for next block's ringmod (preops).
    copyBuf(prevOsc1, osc1Buf, frames);
    copyBuf(prevOsc2, osc2Buf, frames);
    prevFrames_ = frames;
}
