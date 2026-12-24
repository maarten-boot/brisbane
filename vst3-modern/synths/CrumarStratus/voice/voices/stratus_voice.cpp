/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "stratus_voice.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
float clamp01(float v)
{
    return v < 0 ? 0 : (v > 1 ? 1 : v);
}
} // namespace

void StratusVoice::setSampleRate(double sr)
{
    sampleRate_ = sr > 0 ? sr : 44100.0;
    for (auto& v : synth_)
    {
        v.osc1.setSampleRate(sampleRate_);
        v.osc2.setSampleRate(sampleRate_);
        v.env.setSampleRate(sampleRate_);
        v.filter.setSampleRate(sampleRate_);
        v.lfo.setSampleRate(sampleRate_);
    }
    for (auto& v : odc_)
    {
        v.organOsc.setSampleRate(sampleRate_);
        v.stringOsc.setSampleRate(sampleRate_);
        v.organEnv.setSampleRate(sampleRate_);
        v.stringEnv.setSampleRate(sampleRate_);
    }
    globalLfo_.setSampleRate(sampleRate_);
    odcLfo_.setSampleRate(sampleRate_);
}

float StratusVoice::stepForNote(int note, float gtune) const
{
    const double freq = 440.0 * std::pow(2.0, (note + params_.bendSemis - 69.0) / 12.0) * gtune;
    return (float) (1024.0 * freq / sampleRate_);
}

StratusVoice::Derived StratusVoice::derive() const
{
    const float* d = params_.d;
    Derived g;
    g.master = clamp01(d[47]); // value*128, normalised /128
    g.mixSynth = d[21] * 1.5f;
    g.mixOrgan = d[22] * 6.0f;
    g.mixString = d[23] * 2.8f;
    g.panOrgan = clamp01(d[48]);
    g.spaceOrgan = clamp01(d[50]);
    g.panSynth = clamp01(d[55]);
    g.panString = clamp01(d[61]);
    g.spaceString = clamp01(d[63]);
    g.env2filter = (clamp01(d[4]) - 0.5f) * 4.0f;
    const float routing = clamp01(d[18]);
    if (routing < 0.5f)
    {
        g.routeO = (0.5f - routing) * 2.0f;
        g.routeF = routing * 2.0f;
        g.routeA = 0.0f;
    }
    else
    {
        g.routeO = 0.0f;
        g.routeF = (1.0f - routing) * 2.0f;
        g.routeA = (routing - 0.5f) * 2.0f;
    }
    g.lfoGain = clamp01(d[34]);
    double slopeV = (double) clamp01(d[32]) * sampleRate_ * 10.0;
    if (slopeV <= 0)
    {
        slopeV = 64.0; // Bristol: baudio->samplecount
    }
    g.lfoSlope = (float) (g.lfoGain / slopeV);
    const double delayV = clamp01(d[33]);
    g.lfoDelay = delayV * delayV * sampleRate_ * 10.0;
    const double amt = clamp01(d[8]);
    g.glideDepth = (float) (1.0 + amt * amt * 7.0);
    const double spd = clamp01(d[9]);
    g.glideRate = spd * spd * sampleRate_ * 10.0;
    if (g.glideRate < 64.0)
    {
        g.glideRate = 63.0; // samplecount-1
    }
    g.glideLegato = (d[10] == 0.0f);
    g.glideDir = std::min(3, std::max(0, (int) std::lround(d[11])));
    g.sync = (d[13] != 0.0f);
    g.trill = (d[15] != 0.0f);
    g.alternate = (d[29] == 0.0f); // stratusAlternate sends 1-v
    g.legato = (d[30] == 0.0f);    // stratusMono sends 1-v
    g.multiLfo = (d[19] != 0.0f);
    g.lfoShape = std::min(3, std::max(0, (int) std::lround(d[20])));
    g.filterPedal = (d[7] != 0.0f);
    g.touchSense = (d[58] == 0.0f); // case 27: ivalue 0 -> flag on
    const double nd = std::pow(2.0, 1.0 / 12.0);
    g.gtuneOdc = (float) (1.0 + (nd - 1.0) * (clamp01(d[54]) * 2 - 1));
    g.gtuneSynth = (float) (1.0 + (nd - 1.0) * (clamp01(d[56]) * 2 - 1));
    return g;
}

void StratusVoice::noteOn(int note, float velocity)
{
    const Derived g = derive();
    const int heldBefore = synthHeld_;
    // Alternate legato: toggle selection on first note
    if (g.alternate && g.legato && heldBefore == 0)
    {
        alternateA_ = !alternateA_;
    }
    if (!g.multiLfo && heldBefore == 0)
    {
        globalLfoResetPending_ = true;
    }

    auto alloc = [](auto& pool) -> int {
        int best = -1;
        for (int i = 0; i < (int) pool.size(); ++i)
        {
            if (!pool[i].active)
            {
                best = i;
                break;
            }
        }
        if (best < 0)
        { // oldest releasing
            uint64_t age = UINT64_MAX;
            for (int i = 0; i < (int) pool.size(); ++i)
            {
                if (!pool[i].gate && pool[i].age < age)
                {
                    age = pool[i].age;
                    best = i;
                }
            }
        }
        if (best < 0)
        { // oldest
            uint64_t age = UINT64_MAX;
            for (int i = 0; i < (int) pool.size(); ++i)
            {
                if (pool[i].age < age)
                {
                    age = pool[i].age;
                    best = i;
                }
            }
        }
        return best;
    };

    {
        const int i = alloc(synth_);
        auto& v = synth_[(size_t) i];
        v.active = true;
        v.gate = true;
        v.justStarted = true;
        v.note = note;
        v.velocity = velocity;
        v.age = ++ageCounter_;
        // Glide reload (operateOneTrilogyVoice KEYON branch)
        const float dFreq = stepForNote(note, g.gtuneSynth);
        if (g.glideRate != 0 && g.glideDepth != 1.0f)
        {
            if ((g.glideLegato && heldBefore == 0) || !g.glideLegato)
            {
                switch (g.glideDir)
                {
                    case 0: // A
                        v.glideCur[0] = v.glideCur[1] = dFreq / g.glideDepth;
                        break;
                    case 1: // B
                        v.glideCur[0] = dFreq;
                        v.glideCur[1] = dFreq / g.glideDepth;
                        break;
                    case 2: // C
                        v.glideCur[0] = dFreq;
                        v.glideCur[1] = dFreq * g.glideDepth;
                        break;
                    default: // D
                        v.glideCur[0] = v.glideCur[1] = dFreq * g.glideDepth;
                        break;
                }
                glideScaler_ = (float) std::exp(std::log(dFreq / v.glideCur[1]) / g.glideRate);
            }
            else
            {
                v.glideCur[0] = v.glideCur[1] = dFreq;
            }
        }
        else
        {
            v.glideCur[0] = v.glideCur[1] = dFreq;
        }
    }
    {
        const int i = alloc(odc_);
        auto& v = odc_[(size_t) i];
        v.active = true;
        v.gate = true;
        v.justStarted = true;
        v.note = note;
        v.velocity = velocity;
        v.age = ++ageCounter_;
    }
    synthHeld_ = 0;
    for (auto& v : synth_)
    {
        if (v.active && v.gate)
        {
            ++synthHeld_;
        }
    }
}

void StratusVoice::noteOff(int note)
{
    for (auto& v : synth_)
    {
        if (v.active && v.note == note)
        {
            v.gate = false;
        }
    }
    for (auto& v : odc_)
    {
        if (v.active && v.note == note)
        {
            v.gate = false;
        }
    }
    synthHeld_ = 0;
    for (auto& v : synth_)
    {
        if (v.active && v.gate)
        {
            ++synthHeld_;
        }
    }
}

void StratusVoice::allNotesOff(bool soundOff)
{
    for (auto& v : synth_)
    {
        v.gate = false;
        if (soundOff)
        {
            v.active = false;
        }
    }
    for (auto& v : odc_)
    {
        v.gate = false;
        if (soundOff)
        {
            v.active = false;
        }
    }
    synthHeld_ = 0;
}

bool StratusVoice::isActive() const
{
    for (auto& v : synth_)
    {
        if (v.active)
        {
            return true;
        }
    }
    for (auto& v : odc_)
    {
        if (v.active)
        {
            return true;
        }
    }
    return false;
}

void StratusVoice::renderSynthLfo(const Derived& g, int frames, float* scratch, float* lfobuf, double& delay,
                                  float& gainCur, lfo::Lfo& lfo, bool resetEnv)
{
    static const int kWave[4] = {lfo::kTri, lfo::kRamp, lfo::kDownRamp, lfo::kSquare};
    lfo.setRate(clamp01(params_.d[31]));
    lfo.setWaveform(kWave[g.lfoShape]);
    lfo.setSync(g.multiLfo); // stratusMultiLFO sends (5,1,v)
    float* trig = trigBuf_.get(frames);
    // trigBuf_ holds the current voice trigger (justStarted edge)
    lfo.render(nullptr, trig, scratch, frames);
    for (int i = 0; i < frames; ++i)
    {
        scratch[i] += 1.0f; // bufadd 1.0
    }
    if (resetEnv)
    {
        delay = g.lfoDelay;
        gainCur = 0.0f;
    }
    if ((delay -= frames) <= 0)
    {
        for (int i = 0; i < frames; ++i)
        {
            gainCur += g.lfoSlope;
            if (gainCur > g.lfoGain)
            {
                gainCur = g.lfoGain;
            }
            lfobuf[i] = scratch[i] * gainCur;
        }
        delay = 0;
    }
    else
    {
        std::memset(lfobuf, 0, sizeof(float) * (size_t) frames);
    }
}

void StratusVoice::render(int frames, float* outL, float* outR)
{
    if (frames <= 0)
    {
        return;
    }
    const Derived g = derive();
    const float* d = params_.d;
    float* gate = gateBuf_.get(frames);
    float* trig = trigBuf_.get(frames);
    float* freq = freqBuf_.get(frames);
    float* pitch = pitchBuf_.get(frames);
    float* oscA = oscA_.get(frames);
    float* oscB = oscB_.get(frames);
    float* sync = syncBuf_.get(frames);
    float* env = envBuf_.get(frames);
    float* mod = modBuf_.get(frames);
    float* filt = filtBuf_.get(frames);
    float* ampBuf = ampBuf_.get(frames);
    float* out1 = out1_.get(frames);
    float* out2 = out2_.get(frames);

    const float controlVCO = params_.modwheel > 0.5f ? 0.0f : (0.5f - params_.modwheel) * 0.5f;
    const float controlVCF = params_.modwheel <= 0.5f ? 0.0f : (params_.modwheel - 0.5f) * 2.0f;

    // Global synth LFO (operateTrilogyPreops)
    float* gScratch = gScratch_.get(frames);
    float* gLfo = gLfobuf_.get(frames);
    if (!g.multiLfo)
    {
        std::memset(trig, 0, sizeof(float) * (size_t) frames);
        renderSynthLfo(g, frames, gScratch, gLfo, globalLfoDelay_, globalLfoGainCur_, globalLfo_,
                       globalLfoResetPending_);
        globalLfoResetPending_ = false;
    }
    // ODC LFO (operateTrilogyODCPreops): triangle io[1], no gain env
    float* odcLfo = odcLfobuf_.get(frames);
    odcLfo_.setRate(clamp01(d[31]));
    odcLfo_.setWaveform(lfo::kTri);
    odcLfo_.setSync(false);
    odcLfo_.render(nullptr, nullptr, odcLfo, frames);

    // ---------------- Synth section ----------------
    for (int slot = 0; slot < kSynthVoices; ++slot)
    {
        auto& v = synth_[(size_t) slot];
        if (!v.active)
        {
            continue;
        }
        for (int i = 0; i < frames; ++i)
        {
            gate[i] = v.gate ? 1.0f : 0.0f;
            trig[i] = (v.justStarted && i == 0) ? 1.0f : 0.0f;
        }
        float* scratch = gScratch;
        float* lfobuf = gLfo;
        if (g.multiLfo)
        {
            scratch = scratch_.get(frames);
            lfobuf = lfobuf_.get(frames);
            renderSynthLfo(g, frames, scratch, lfobuf, v.lfoDelay, v.lfoGainCur, v.lfo, v.justStarted);
        }
        // Oscillator params (panel dispatch + init constants)
        const float wave = clamp01(d[28]); // stratusWaveform
        v.osc1.setGains(1.0f - clamp01(d[52]), 8192.0f / 16383.0f, clamp01(d[52]) * 0.5f, clamp01(d[52]), 1.0f,
                        1.0f - wave, wave, 0.0f, 0.0f);
        v.osc2.setGains(1.0f - clamp01(d[57]), 8192.0f / 16383.0f, clamp01(d[57]) * 0.5f, clamp01(d[57]), 1.0f,
                        1.0f - wave, wave, 0.0f, 0.0f);
        v.osc1.setTune(clamp01(d[12]));
        v.osc2.setTune(clamp01(d[17]));
        v.osc1.setSemitone((int) std::lround(d[14]));
        v.osc2.setSemitone((int) std::lround(d[16]));
        v.osc1.setPulseWidth(0.5f);
        v.osc2.setPulseWidth(0.5f);
        v.osc1.setVelocity(v.velocity);
        v.osc2.setVelocity(v.velocity);

        const float dFreq = stepForNote(v.note, g.gtuneSynth);
        auto glideFill = [&](float& cur) {
            // Verbatim direction/scaler logic, one osc buffer
            if (dFreq > cur)
            {
                if (glideScaler_ < 1.0f)
                {
                    glideScaler_ = 1.0f / glideScaler_;
                }
                for (int i = 0; i < frames; ++i)
                {
                    if (dFreq > cur)
                    {
                        cur *= glideScaler_;
                        freq[i] = cur;
                    }
                    else
                    {
                        for (; i < frames; ++i)
                        {
                            freq[i] = dFreq;
                        }
                        cur = dFreq;
                        break;
                    }
                }
            }
            else
            {
                if (glideScaler_ > 1.0f)
                {
                    glideScaler_ = 1.0f / glideScaler_;
                }
                for (int i = 0; i < frames; ++i)
                {
                    if (dFreq < cur)
                    {
                        cur *= glideScaler_;
                        freq[i] = cur;
                    }
                    else
                    {
                        for (; i < frames; ++i)
                        {
                            freq[i] = dFreq;
                        }
                        cur = dFreq;
                        break;
                    }
                }
            }
        };
        const bool glideOn = (g.glideRate != 0 && g.glideDepth != 1.0f);
        // Osc-1 freqbuf
        if (glideOn && (g.glideDir == 0 || g.glideDir == 3) && dFreq != v.glideCur[0])
        {
            glideFill(v.glideCur[0]);
        }
        else
        {
            for (int i = 0; i < frames; ++i)
            {
                freq[i] = dFreq;
            }
        }
        for (int i = 0; i < frames; ++i)
        {
            freq[i] += lfobuf[i] * (g.routeO + controlVCO) * 2.0f;
        }
        for (int i = 0; i < frames; ++i)
        {
            pitch[i] = bristolvoice::freqToPitch(freq[i] * sampleRate_ / 1024.0);
        }
        v.osc1.render(pitch, trig, nullptr, nullptr, sync, oscA, frames);
        // Osc-2 freqbuf
        if (glideOn && dFreq != v.glideCur[1])
        {
            glideFill(v.glideCur[1]);
        }
        else
        {
            for (int i = 0; i < frames; ++i)
            {
                freq[i] = dFreq;
            }
        }
        if (g.trill)
        {
            for (int i = 0; i < frames; ++i)
            {
                freq[i] = freq[i] * 2.0f + scratch[i] * 2.0f;
            }
        }
        for (int i = 0; i < frames; ++i)
        {
            pitch[i] = bristolvoice::freqToPitch(freq[i] * sampleRate_ / 1024.0);
        }
        v.osc2.render(pitch, trig, nullptr, g.sync ? sync : nullptr, nullptr, oscB, frames);
        // Alternate / mix (bufmerge into oscbbuf)
        if (g.alternate)
        {
            const bool useA = g.legato ? alternateA_ : (slot % 2 == 0);
            for (int i = 0; i < frames; ++i)
            {
                oscB[i] = useA ? oscA[i] : oscB[i]; // *24/24
            }
        }
        else
        {
            for (int i = 0; i < frames; ++i)
            {
                oscB[i] = (oscA[i] + oscB[i]) * (16.0f / 24.0f);
            }
        }
        // ADSR (gain: param4=1, param5 = env touch d58)
        v.env.setAttack(clamp01(d[66]));
        v.env.setDecay(clamp01(d[67]));
        v.env.setSustain(clamp01(d[68]));
        v.env.setRelease(clamp01(d[69]));
        v.env.setGain(d[58] != 0.0f ? v.velocity : 1.0f);
        v.env.render(gate, env, frames);
        // Filter mod bus (Bristol scale; pedal add overwritten)
        for (int i = 0; i < frames; ++i)
        {
            mod[i] = lfobuf[i] * (g.routeF + controlVCF) * 4.0f + env[i] * 12.0f * g.env2filter;
        }
        v.filter.setCutoff(clamp01(d[5]));
        v.filter.setResonance(clamp01(d[6]));
        v.filter.setModAmount(8192.0f / 16383.0f); // init (3,2,8192)
        v.filter.setKeyTrack(clamp01(d[60]));
        v.filter.setType((int) std::lround(d[59]));
        v.filter.setGain(1.0f);
        const float notePitch = bristolvoice::freqToPitch(dFreq * sampleRate_ / 1024.0);
        for (int i = 0; i < frames; ++i)
        {
            pitch[i] = notePitch;
        }
        v.filter.render(oscB, mod, pitch, trig, filt, frames);
        // Amp bus: env (velocity if TOUCH_SENSE) + LFO route A
        for (int i = 0; i < frames; ++i)
        {
            ampBuf[i] = env[i] * (g.touchSense ? v.velocity : 1.0f) + lfobuf[i] * g.routeA * 6.0f / 12.0f;
        }
        v.amp.render(filt, ampBuf, oscA, frames);
        // Postops pan/master/mix
        const float gl = g.master * (1.0f - g.panSynth) * g.mixSynth;
        const float gr = g.master * g.panSynth * g.mixSynth;
        for (int i = 0; i < frames; ++i)
        {
            outL[i] += oscA[i] * gl;
            outR[i] += oscA[i] * gr;
        }
        v.justStarted = false;
        if (!v.gate && v.env.isDone())
        {
            v.active = false;
        }
    }

    // ---------------- Organ/string section ----------------
    for (int slot = 0; slot < kOdcVoices; ++slot)
    {
        auto& v = odc_[(size_t) slot];
        if (!v.active)
        {
            continue;
        }
        for (int i = 0; i < frames; ++i)
        {
            gate[i] = v.gate ? 1.0f : 0.0f;
            trig[i] = (v.justStarted && i == 0) ? 1.0f : 0.0f;
        }
        const float dFreq = stepForNote(v.note, g.gtuneOdc);
        const float notePitch = bristolvoice::freqToPitch(dFreq * sampleRate_ / 1024.0);
        for (int i = 0; i < frames; ++i)
        {
            pitch[i] = notePitch;
        }

        // Organ envelope (stratusOrganEnv clicky sets)
        if (d[53] == 0.0f)
        {
            v.organEnv.setAttack(40.0f / 16383.0f);
            v.organEnv.setDecay(4096.0f / 16383.0f);
            v.organEnv.setSustain(1.0f);
            v.organEnv.setRelease(10.0f / 16383.0f);
        }
        else
        {
            v.organEnv.setAttack(20.0f / 16383.0f);
            v.organEnv.setDecay(2000.0f / 16383.0f);
            v.organEnv.setSustain(2000.0f / 16383.0f);
            v.organEnv.setRelease(10.0f / 16383.0f);
        }
        v.organEnv.setGain(1.0f);
        // String envelope: A d26, D init 8192, S init 16383, R d27
        v.stringEnv.setAttack(clamp01(d[26]));
        v.stringEnv.setDecay(8192.0f / 16383.0f);
        v.stringEnv.setSustain(1.0f);
        v.stringEnv.setRelease(clamp01(d[27]));
        v.stringEnv.setGain(v.velocity * (1.0f / 16383.0f) + (1.0f - 1.0f / 16383.0f));

        if (g.mixOrgan != 0.0f)
        {
            v.organOsc.setHarmonics(clamp01(d[3]), clamp01(d[2]), clamp01(d[1]), clamp01(d[0]));
            v.organOsc.setWaveform(clamp01(d[49]));
            v.organOsc.setPhaseSep(clamp01(d[51]));
            v.organOsc.setModDepth(clamp01(d[51]));
            v.organOsc.setSelector(0.0f); // init (0,7,0)
            v.organOsc.setSemitone(0);    // init (0,8,0)
            v.organOsc.setTune(8192.0f / 16383.0f);
            v.organOsc.setSquareGain(1.0f); // init (0,11,16383)
            v.organOsc.setSub(0.0f);
            v.organOsc.render(pitch, trig, odcLfo, out1, out2, frames);
            v.organEnv.render(gate, env, frames);
            for (int i = 0; i < frames; ++i)
            {
                out1[i] *= env[i];
                out2[i] *= env[i];
            }
            const float m = g.mixOrgan * g.master;
            for (int i = 0; i < frames; ++i)
            {
                outL[i] += (out1[i] * g.spaceOrgan + out2[i] * (1.0f - g.spaceOrgan)) * m * (1.0f - g.panOrgan);
                outR[i] += (out1[i] * (1.0f - g.spaceOrgan) + out2[i] * g.spaceOrgan) * m * g.panOrgan;
            }
        }
        else
        {
            v.organEnv.render(gate, env, frames);
        }

        if (g.mixString != 0.0f)
        {
            // X1 (d24) then string harmonics (d62) dispatch order
            v.stringOsc.setHarmonics(1.0f - clamp01(d[62]), clamp01(d[24]), clamp01(d[62]) * 0.5f, clamp01(d[62]));
            v.stringOsc.setWaveform(clamp01(d[65]));
            v.stringOsc.setPhaseSep(clamp01(d[64]));
            v.stringOsc.setModDepth(clamp01(d[64]));
            v.stringOsc.setSelector(1.0f); // init (2,7,1) BLO ramp
            v.stringOsc.setSemitone(12);   // init (2,8,12)
            v.stringOsc.setTune(8192.0f / 16383.0f);
            v.stringOsc.setSquareGain(1.0f);
            v.stringOsc.setSub(clamp01(d[25])); // X2
            v.stringOsc.render(pitch, trig, odcLfo, out1, out2, frames);
            v.stringEnv.render(gate, env, frames);
            for (int i = 0; i < frames; ++i)
            {
                out1[i] *= env[i];
                out2[i] *= env[i];
            }
            const float m = g.mixString * g.master;
            for (int i = 0; i < frames; ++i)
            {
                outL[i] += (out1[i] * g.spaceString + out2[i] * (1.0f - g.spaceString)) * m * (1.0f - g.panString);
                outR[i] += (out1[i] * (1.0f - g.spaceString) + out2[i] * g.spaceString) * m * g.panString;
            }
        }
        else
        {
            v.stringEnv.render(gate, env, frames);
        }
        v.justStarted = false;
        // Bristol: string envelope decides KEYDONE for the ODC voice
        if (!v.gate && v.stringEnv.isDone())
        {
            v.active = false;
        }
    }
}
