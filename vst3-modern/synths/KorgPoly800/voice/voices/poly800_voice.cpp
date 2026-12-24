/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// poly800_voice.cpp — see poly800_voice.h for the Bristol mapping.
#include "poly800_voice.h"
#include <algorithm>
#include <cmath>

namespace poly800 {
using namespace bristolvoice;

void Engine::setSampleRate(double sr)
{
    sampleRate_ = sr > 0 ? sr : 44100.0;
    for (auto& v : voices_)
    {
        v.dco1.setSampleRate(sampleRate_);
        v.dco2.setSampleRate(sampleRate_);
        v.deg1.setSampleRate(sampleRate_);
        v.deg2.setSampleRate(sampleRate_);
        v.deg3.setSampleRate(sampleRate_);
        v.filter.setSampleRate(sampleRate_);
        v.lfo.setSampleRate(sampleRate_);
    }
    globalLfo_.setSampleRate(sampleRate_);
    sharedDeg3_.setSampleRate(sampleRate_);
    sharedFilter_.setSampleRate(sampleRate_);
}

int Engine::activeCount() const
{
    int n = 0;
    for (auto& v : voices_)
    {
        n += v.active ? 1 : 0;
    }
    return n;
}
int Engine::gatedCount() const
{
    int n = 0;
    for (auto& v : voices_)
    {
        n += (v.active && v.gate) ? 1 : 0;
    }
    return n;
}

void Engine::noteOn(int note, float velocity, bool doubleMode)
{
    note = std::max(0, std::min(127, note));
    const int limit = doubleMode ? 4 : 8; // P800_DOUBLE voicecount/2
    Voice* target = nullptr;
    for (auto& v : voices_)
    {
        if (v.active && v.gate && v.note == note)
        {
            target = &v;
        }
    }
    if (target == nullptr && activeCount() < limit)
    {
        for (auto& v : voices_)
        {
            if (!v.active)
            {
                target = &v;
                break;
            }
        }
    }
    if (target == nullptr) // steal oldest releasing, else oldest gated
    {
        for (auto& v : voices_)
        {
            if (v.active && !v.gate && (target == nullptr || v.age < target->age))
            {
                target = &v;
            }
        }
    }
    if (target == nullptr)
    {
        target = &voices_[0];
        for (auto& v : voices_)
        {
            if (v.age < target->age)
            {
                target = &v;
            }
        }
    }
    const bool wasActive = target->active;
    const bool firstGate = gatedCount() == 0;
    target->note = note; // kept through release
    target->gate = true;
    target->active = true;
    target->velocity = velocity;
    target->age = ++ageCounter_;
    target->keyOff = false;
    if (wasActive)
    {
        target->reOn = true;
    }
    else
    {
        target->keyOn = true;
    }
    if (firstGate)
    {
        sharedKeyOn_ = true;
        sharedKeyOff_ = false;
    }
    sharedNote_ = std::max(sharedNote_, note);
}

void Engine::noteOff(int note)
{
    for (auto& v : voices_)
    {
        if (v.active && v.gate && v.note == note)
        {
            v.gate = false;
            v.keyOff = true;
        }
    }
    if (gatedCount() == 0)
    {
        sharedKeyOff_ = true;
    }
}

void Engine::allNotesOff(bool soundOff)
{
    for (auto& v : voices_)
    {
        if (v.gate)
        {
            v.keyOff = true;
        }
        v.gate = false;
        if (soundOff)
        {
            v.active = false;
            v.keyOn = v.reOn = v.keyOff = false;
            v.deg1.reset();
            v.deg2.reset();
            v.deg3.reset();
            v.filter.reset();
        }
    }
    sharedKeyOff_ = true;
    if (soundOff)
    {
        sharedDeg3_.reset();
        sharedFilter_.reset();
    }
}

namespace {
void setupDeg(env5::Env5& e, const Params& p, int base, float gain, bool velOn, bool rezero, bool retrigger)
{
    e.setDeg(p.p[base], p.p[base + 1], p.p[base + 2], p.p[base + 3], p.p[base + 4], p.p[base + 5]);
    e.setGain(gain);
    e.setVelocityOn(velOn);
    e.setRezero(rezero);
    e.setRetrigger(retrigger);
}
void setupFilter(bristolfilter::Filter& f, const Params& p)
{
    f.setType(4); // poly800Init (2,4,4)
    f.setCutoff(p.p[41]);
    f.setResonance(p.p[42]);
    f.setModAmount(1.0f);   // (2,2,16383)
    f.setKeyTrack(p.p[43]); // (2,3)
    f.setGain(1.0f);        // (2,5,16383)
    f.setMode(0);           // (2,6,0) LP
}
} // namespace

void Engine::render(const Params& par, float bendSemis, float modWheel, float* out, int frames)
{
    if (frames <= 0)
    {
        return;
    }
    fillZero(out, frames);
    const float* p = par.p;
    const bool dbl = par.doubleMode();
    const bool sync = par.syncOn();
    const bool filtMulti = par.filtMulti();
    const bool lfoMulti = par.lfoMulti();

    float* freq = freq_.get(frames);
    float* freq2 = freq2_.get(frames);
    float* osc = osc_.get(frames);
    float* syncBuf = sync_.get(frames);
    float* env = env_.get(frames);
    float* outbuf = outbuf_.get(frames);
    float* lfoBuf = lfoBuf_.get(frames);
    float* noiseBuf = noiseBuf_.get(frames);
    float* scratch = scratch_.get(frames);
    float* filt = filt_.get(frames);
    float* pwmBuf = pwmBuf_.get(frames);
    float* trig = trig_.get(frames);
    fillZero(outbuf, frames);

    // poly800Controller derived values.
    const float gtune = 1.0f + (std::pow(2.0f, 1.0f / 12.0f) - 1.0f) * (par.tune * 2.0f - 1.0f);
    const float glideSec = p[67] * p[67] * 5.0f; // glidemax 5
    const float vcoMod = p[83] * p[83] * 4.0f;
    const float vcfMod = p[84] * p[84] * 8.0f;
    const float envAmount = (par.stepped(44, 1, 2) != 0 ? 1.0f : -1.0f) * p[45] * 2.0f;
    const float modDepth = 0.1f + (par.bendSteps / 12.0f) * 1.9f;
    float mod2vco = 0.0f, mod2vcf = 0.0f;
    if (modWheel < 0.5f)
    {
        mod2vco = (0.5f - modWheel) * modDepth;
    }
    else
    {
        mod2vcf = (modWheel - 0.5f) * 4.0f;
    }
    const float lfoDelaySamples = p[82] * (float) sampleRate_ * 15.0f;
    const float lfoRate = lfoDelaySamples == 0.0f ? 1.0f : 1.0f / lfoDelaySamples;
    const int velBits = par.stepped(57, 0, 7);

    auto renderLfo = [&](lfo::Lfo& lfo, float& delayLeft, float& gain, bool resetDelay) {
        if (resetDelay)
        {
            delayLeft = lfoDelaySamples;
            gain = 0.0f;
            if (lfoMulti)
            {
                lfo.reset(); // (8,1,1) sync on keyon
            }
        }
        if ((delayLeft -= (float) frames) <= 0.0f)
        {
            delayLeft = 0.0f;
            lfo.setRate(p[81]);
            lfo.setWaveform(3);                        // sine, io[4]
            lfo.setSync(lfoMulti);                     // p800lfo (8,1,v)
            lfo.render(nullptr, nullptr, osc, frames); // osc as temp
            for (int i = 0; i < frames; ++i)
            {
                if ((gain += lfoRate) > 1.0f)
                {
                    gain = 1.0f;
                }
                lfoBuf[i] = (osc[i] + 1.0f) * gain; // DCA (sine+1)*ramp
            }
        }
        else
        {
            fillZero(lfoBuf, frames);
        }
    };

    // Preops (single LFO/noise).
    bool anyKeyOn = false;
    for (auto& v : voices_)
    {
        anyKeyOn = anyKeyOn || v.keyOn || v.reOn;
    }
    if (!lfoMulti)
    {
        renderLfo(globalLfo_, globalLfoDelayLeft_, globalLfoGain_, anyKeyOn && gatedCount() <= 1);
        globalNoise_.setGain(p[33]);
        globalNoise_.render(noiseBuf, frames);
    }

    int maxNote = -1;
    for (auto& v : voices_)
    {
        if (v.active)
        {
            maxNote = std::max(maxNote, v.note);
        }
    }

    for (auto& v : voices_)
    {
        if (!v.active)
        {
            continue; // idle voices not rendered
        }
        if (lfoMulti)
        {
            renderLfo(v.lfo, v.lfoDelayLeft, v.lfoGain, v.keyOn || v.reOn);
            v.noise.setGain(p[33]);
            v.noise.render(noiseBuf, frames);
        }
        // fillFreqBuf + glide (exponential, fillFreqBuf cfreqmult).
        const double target = 440.0 * std::pow(2.0, ((double) v.note + bendSemis - 69.0) / 12.0) * gtune;
        if (v.currentFreq <= 0.0 || glideSec <= 0.0f)
        {
            v.currentFreq = target;
        }
        const double mult = glideSec > 0.0f && v.currentFreq != target
                                ? std::exp(std::log(target / v.currentFreq) / (glideSec * sampleRate_))
                                : 1.0;
        for (int i = 0; i < frames; ++i)
        {
            if (mult != 1.0)
            {
                v.currentFreq *= mult;
                if ((mult > 1.0 && v.currentFreq > target) || (mult < 1.0 && v.currentFreq < target))
                {
                    v.currentFreq = target;
                }
            }
            else
            {
                v.currentFreq = target;
            }
            freq[i] = (float) v.currentFreq;
        }
        // DCO1 freq mods: vcomod only when sync off; mod2vco always.
        for (int i = 0; i < frames; ++i)
        {
            float f = freq[i];
            if (!sync)
            {
                f *= 1.0f + lfoBuf[i] * vcoMod;
            }
            f *= 1.0f + lfoBuf[i] * mod2vco;
            freq2[i] = f; // freq2 = DCO1 freq; freq kept for DCO2 base
        }
        for (int i = 0; i < frames; ++i)
        {
            pwmBuf[i] = lfoBuf[i] * (p[35] * 0.5f); // dco1pwm, both DCOs
        }

        // DCO1
        fillZero(osc, frames);
        fillZero(syncBuf, frames);
        v.dco1.setFineTune(8192.0f / 16383.0f);
        v.dco1.setCoarseTune(8192.0f / 16383.0f);
        v.dco1.setTransposeSemis((float) par.stepped(11, 1, 3) * 12.0f);
        v.dco1.setDetune(p[38]);
        v.dco1.setHarmonics(p[13], p[14], p[15], p[16]);
        v.dco1.setWave(1.0f - p[12], p[12]);
        v.dco1.setPulseWidth(p[34]);
        v.dco1.render(freq2, pwmBuf, nullptr, osc, syncBuf, frames, v.keyOn || v.reOn);
        setupDeg(v.deg1, par, 51, p[17], (velBits & 1) != 0, false, true);
        v.deg1.render(v.keyOn, v.reOn, v.keyOff, v.velocity, env, frames);
        for (int i = 0; i < frames; ++i)
        {
            outbuf[i] += osc[i] * env[i];
        }
        bool done = v.deg1.done();

        // DCO2 (Double only)
        if (dbl)
        {
            for (int i = 0; i < frames; ++i)
            {
                float f = freq[i];
                if (sync)
                {
                    f *= 1.0f + lfoBuf[i] * vcoMod;
                }
                else
                {
                    f = freq2[i];
                }
                if (sync)
                {
                    f *= 1.0f + lfoBuf[i] * mod2vco;
                }
                freq2[i] = f;
            }
            fillZero(osc, frames);
            v.dco2.setFineTune(0.5f);
            // p800detune: (1,0,8192+v/2), v = p[32]*16383
            v.dco2.setCoarseTune((8192.0f + p[32] * 16383.0f / 2.0f) / 16383.0f);
            v.dco2.setTransposeSemis((float) ((int) (p[21] * 2.0f)) * 12.0f + (float) ((int) (p[31] * 12.0f)));
            v.dco2.setDetune(p[38]);
            v.dco2.setHarmonics(p[23], p[24], p[25], p[26]);
            v.dco2.setWave(1.0f - p[22], p[22]);
            v.dco2.setPulseWidth(p[36]);
            v.dco2.render(freq2, pwmBuf, sync ? syncBuf : nullptr, osc, nullptr, frames, v.keyOn || v.reOn);
            setupDeg(v.deg2, par, 61, p[27], (velBits & 2) != 0, false, true);
            v.deg2.render(v.keyOn, v.reOn, v.keyOff, v.velocity, env, frames);
            for (int i = 0; i < frames; ++i)
            {
                outbuf[i] += osc[i] * env[i];
            }
            done = done && v.deg2.done();
        }

        if (filtMulti)
        {
            setupDeg(v.deg3, par, 71, 1.0f, par.stepped(77, 0, 1) != 0 || (velBits & 4) != 0, true, filtMulti);
            v.deg3.render(v.keyOn, v.reOn, v.keyOff, v.velocity, env, frames);
            for (int i = 0; i < frames; ++i)
            {
                scratch[i] = env[i] * 12.0f * envAmount + lfoBuf[i] * (vcfMod + mod2vcf);
                outbuf[i] += noiseBuf[i] * env[i];
            }
            setupFilter(v.filter, par);
            fillZero(trig, frames);
            if (v.keyOn)
            {
                trig[0] = 1.0f;
            }
            // Pitch CV for key tracking (0.5 = A440).
            for (int i = 0; i < frames; ++i)
            {
                freq[i] = 0.5f + ((float) v.note + bendSemis - 69.0f) / 120.0f;
            }
            v.filter.render(outbuf, scratch, freq, trig, filt, frames);
            for (int i = 0; i < frames; ++i)
            {
                out[i] += filt[i];
            }
            fillZero(outbuf, frames);
        }
        if (!v.gate && done)
        {
            v.active = false;
        }
        v.keyOn = v.reOn = v.keyOff = false;
    }

    if (!filtMulti)
    {
        // Postops: shared DEG3 + noise + filter, highest key.
        const bool tail = activeCount() > 0 || !sharedDeg3_.done();
        if (tail)
        {
            setupDeg(sharedDeg3_, par, 71, 1.0f, par.stepped(77, 0, 1) != 0 || (velBits & 4) != 0, true, filtMulti);
            sharedDeg3_.render(sharedKeyOn_, false, sharedKeyOff_, 1.0f, env, frames);
            for (int i = 0; i < frames; ++i)
            {
                scratch[i] = env[i] * 12.0f * envAmount + lfoBuf[i] * (vcfMod + mod2vcf);
                outbuf[i] += noiseBuf[i] * env[i];
            }
            setupFilter(sharedFilter_, par);
            fillZero(trig, frames);
            if (sharedKeyOn_)
            {
                trig[0] = 1.0f;
            }
            const int kn = maxNote >= 0 ? maxNote : sharedNote_;
            for (int i = 0; i < frames; ++i)
            {
                freq[i] = 0.5f + ((float) kn + bendSemis - 69.0f) / 120.0f;
            }
            sharedFilter_.render(outbuf, scratch, freq, trig, filt, frames);
            for (int i = 0; i < frames; ++i)
            {
                out[i] += filt[i];
            }
        }
    }
    sharedKeyOn_ = false;
    sharedKeyOff_ = false;
    if (maxNote >= 0)
    {
        sharedNote_ = maxNote;
    }

    // Postops volume: leftbuf *= volume*4, normalised /4.
    const float vol = par.volume;
    for (int i = 0; i < frames; ++i)
    {
        out[i] *= vol;
    }
}

} // namespace poly800
