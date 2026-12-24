/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// trilogy_voice.cpp - see trilogy_voice.h. Chain order and
// merge gains follow bristoltrilogy.c operate functions verbatim;
// dispatch mapping follows brightonStratus.c stratusInit table +
// routines (stratusWaveform, trilogyWaveform, stratusAlternate,
// stratusMono, stratusMultiLFO, stratusOscHarmonics,
// trilogyStringHarmonics, stratusOrganEnv, stratusEnvelope,
// stratusFilter, stratusMod) and stratusInit init constants.
#include "trilogy_voice.h"
#include <algorithm>

namespace trilogyvoice {
namespace {
// Master trim: Bristol internal chain (osc +-12 merged x16,
// env peak 11, mastervolume up to 128) into +-1.
constexpr float kTrim = 1.0f / 64.0f;

float clamp01(float v)
{
    return std::max(0.0f, std::min(1.0f, v));
}

// trilogyGlobalController 126/2 gtune: 1+(note_diff-1)*(v*2-1),
// applied as pitch multiplier (buildCurrentTable/alterAllNotes).
double gtune(float v)
{
    const double nd = std::pow(2.0, 1.0 / 12.0);
    return 1.0 + (nd - 1.0) * ((double) v * 2.0 - 1.0);
}
} // namespace

void TrilogyVoice::setSampleRate(double sr)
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
        v.organ.setSampleRate(sampleRate_);
        v.string.setSampleRate(sampleRate_);
        v.organEnv.setSampleRate(sampleRate_);
        v.stringEnv.setSampleRate(sampleRate_);
    }
    gLfo_.setSampleRate(sampleRate_);
    gOdcLfo_.setSampleRate(sampleRate_);
}

void TrilogyVoice::noteOn(int note, float velocity)
{
    // Synth section: 6 voices (stratusInit voices=6), steal oldest.
    SynthVoice* sv = nullptr;
    for (auto& v : synth_)
    {
        if (!v.active)
        {
            sv = &v;
            break;
        }
    }
    if (!sv)
    {
        sv = &synth_[0];
        for (auto& v : synth_)
        {
            if (!v.gate)
            {
                sv = &v;
                break;
            }
        }
    }
    sv->active = true;
    sv->gate = true;
    sv->note = note;
    sv->velocity = velocity;
    sv->keyOnPending = true;
    sv->env.reset();
    sv->filter.noteOn();
    sv->index = (int) (sv - &synth_[0]);
    // ODC section: BRISTOL_VOICECOUNT voices.
    OdcVoice* ov = nullptr;
    for (auto& v : odc_)
    {
        if (!v.active)
        {
            ov = &v;
            break;
        }
    }
    if (!ov)
    {
        ov = &odc_[0];
        for (auto& v : odc_)
        {
            if (!v.gate)
            {
                ov = &v;
                break;
            }
        }
    }
    ov->active = true;
    ov->gate = true;
    ov->note = note;
    ov->velocity = velocity;
    ov->keyOnPending = true;
    ov->organEnv.reset();
    ov->stringEnv.reset();
    if (heldCount_ == 0)
    {
        gKeyOnPending_ = true;
    }
    ++heldCount_;
    // Alternate legato flip happens on keyon with no voices held
    // (operateOneTrilogyVoice, lvoices==0): done in render via
    // keyOnPending + heldCount snapshot approximation below.
}

void TrilogyVoice::noteOff(int note)
{
    for (auto& v : synth_)
    {
        if (v.active && v.gate && v.note == note)
        {
            v.gate = false;
        }
    }
    for (auto& v : odc_)
    {
        if (v.active && v.gate && v.note == note)
        {
            v.gate = false;
        }
    }
    if (heldCount_ > 0)
    {
        --heldCount_;
    }
}

void TrilogyVoice::allNotesOff(bool soundOff)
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
    heldCount_ = 0;
}

bool TrilogyVoice::isActive() const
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

// Bristol LFO wave select (126/17, ivalue 0..3):
// LFO_TRI<<0, LFO_SAW<<1, LFO_RAMP<<2, LFO_SQUARE<<3 per
// operateTrilogyPreops switch (io1 tri, io6 saw, io5 ramp,
// io2 square). Ported Lfo renderMulti gives tri/square/sine/
// ramp(=down? fillWave3); saw = -ramp table equivalent:
// lfo.c fillWave 7 is down-ramp, 3 is ramp. io5/io6 mapping in
// lfo.c operate: check via engine: kRamp fillWave3, kDownRamp
// fillWave7. We render single-waveform LFOs instead.
void TrilogyVoice::renderGlobalLfos(int frames)
{
    const float* d = params_.d;
    float* lfo = lfoBuf_.get(frames);
    float* odc = odcLfoBuf_.get(frames);
    // --- ODC preops: sine LFO always (io1), no gain envelope.
    gOdcLfo_.setRate(d[31]);
    gOdcLfo_.setWaveform(lfo::kSine);
    gOdcLfo_.setSync(d[19] != 0.0f); // stratusMultiLFO sends 5/1
    gOdcLfo_.render(nullptr, nullptr, odc, frames);
    // --- Synth preops: single LFO unless MULTI_LFO (d19).
    if (d[19] == 0.0f)
    {
        static const int waves[4] = {lfo::kTri, lfo::kDownRamp, lfo::kRamp, lfo::kSquare};
        int sel = (int) std::lround(d[20]);
        sel = std::max(0, std::min(3, sel));
        gLfo_.setRate(d[31]);
        gLfo_.setWaveform(waves[sel]);
        gLfo_.setSync(false);
        float* scratch = scratch_.get(frames);
        gLfo_.render(nullptr, nullptr, scratch, frames);
        // bufadd(scratch, 1.0): lfobuf = (wave+1) * gainEnv
        if (gKeyOnPending_)
        {
            gLfoDelayLeft_ = (double) d[33] * d[33] * sampleRate_ * 10.0;
            gLfoGain_ = 0;
            gKeyOnPending_ = false;
        }
        const double slopeV = std::max(1.0, (double) d[32] * sampleRate_ * 10.0);
        const double slope = (double) d[34] / slopeV; // lfoSlope
        gLfoDelayLeft_ -= frames;
        for (int i = 0; i < frames; ++i)
        {
            if (gLfoDelayLeft_ > 0)
            {
                lfo[i] = 0.0f;
                continue;
            }
            gLfoGain_ = std::min(d[34], gLfoGain_ + (float) slope);
            lfo[i] = (scratch[i] + 1.0f) * gLfoGain_;
        }
    }
    else
    {
        for (int i = 0; i < frames; ++i)
        {
            lfo[i] = 0.0f;
        }
        gKeyOnPending_ = false;
    }
}

void TrilogyVoice::render(int frames, float* outL, float* outR)
{
    if (frames <= 0)
    {
        return;
    }
    renderGlobalLfos(frames);
    const float* d = params_.d;
    const bool multi = d[19] != 0.0f;
    for (auto& v : synth_)
    {
        if (!v.active)
        {
            continue;
        }
        // per-voice LFO in multi mode (operateOneTrilogyVoice)
        const float* lfoBuf = lfoBuf_.get(frames);
        if (multi)
        {
            static const int waves[4] = {lfo::kTri, lfo::kDownRamp, lfo::kRamp, lfo::kSquare};
            int sel = std::max(0, std::min(3, (int) std::lround(d[20])));
            v.lfo.setRate(d[31]);
            v.lfo.setWaveform(waves[sel]);
            v.lfo.setSync(true); // 5/1 = multi value
            float* scratch = scratch_.get(frames);
            float trig[1] = {v.keyOnPending ? 1.0f : 0.0f};
            // trigger buffer: first sample edge only approximation
            std::vector<float> trigBuf((size_t) frames, 0.0f);
            trigBuf[0] = trig[0];
            v.lfo.render(nullptr, trigBuf.data(), scratch, frames);
            if (v.keyOnPending)
            {
                v.lfoDelayLeft = (double) d[33] * d[33] * sampleRate_ * 10.0;
                v.lfoGain = 0;
            }
            const double slopeV = std::max(1.0, (double) d[32] * sampleRate_ * 10.0);
            const double slope = (double) d[34] / slopeV;
            v.lfoDelayLeft -= frames;
            float* buf = modBuf_.get(frames);
            for (int i = 0; i < frames; ++i)
            {
                if (v.lfoDelayLeft > 0)
                {
                    buf[i] = 0.0f;
                    continue;
                }
                v.lfoGain = std::min(d[34], v.lfoGain + (float) slope);
                buf[i] = (scratch[i] + 1.0f) * v.lfoGain;
            }
            lfoBuf = buf;
        }
        renderSynthVoice(v, lfoBuf, frames, outL, outR);
    }
    for (auto& v : odc_)
    {
        if (v.active)
        {
            renderOdcVoice(v, odcLfoBuf_.get(frames), frames, outL, outR);
        }
    }
}

void TrilogyVoice::renderSynthVoice(SynthVoice& v, const float* lfoBuf, int frames, float* outL, float* outR)
{
    const float* d = params_.d;
    // LFO routing (126/15) + mod wheel (contcontroller[1])
    float routeO, routeF, routeA;
    if (d[18] < 0.5f)
    {
        routeO = (0.5f - d[18]) * 2;
        routeF = d[18] * 2;
        routeA = 0;
    }
    else
    {
        routeO = 0;
        routeF = (1.0f - d[18]) * 2;
        routeA = (d[18] - 0.5f) * 2;
    }
    const float mw = params_.modWheel;
    const float controlVCO = mw > 0.5f ? 0.0f : (0.5f - mw) * 0.5f;
    const float controlVCF = mw <= 0.5f ? 0.0f : (mw - 0.5f) * 2.0f;

    // Pitch: note + bend, gtune (d56 synth tuning)
    const double baseFreq =
        440.0 * std::pow(2.0, (v.note - 69) / 12.0) * std::pow(2.0, params_.bendSemis / 12.0) * gtune(d[56]);
    // Glide (126/22 depth, 126/23 rate, 126/24 legato, 126/25 dir)
    const double glideDepth = 1.0 + (double) d[8] * d[8] * 7.0;
    const double glideRate = std::max(1.0, (double) d[9] * d[9] * sampleRate_ * 10.0);
    const bool glideLegato = d[10] == 0.0f; // ivalue 0 => GLIDE_LEGATO
    const int glideDir = std::max(0, std::min(3, (int) std::lround(d[11])));
    if (v.keyOnPending)
    {
        const bool reload = !glideLegato || heldCount_ <= 1;
        if (reload && glideDepth != 1.0)
        {
            switch (glideDir)
            {
                case 0:
                    v.glideCur[0] = v.glideCur[1] = baseFreq / glideDepth;
                    break;
                case 1:
                    v.glideCur[0] = baseFreq;
                    v.glideCur[1] = baseFreq / glideDepth;
                    break;
                case 2:
                    v.glideCur[0] = baseFreq;
                    v.glideCur[1] = baseFreq * glideDepth;
                    break;
                default:
                    v.glideCur[0] = v.glideCur[1] = baseFreq * glideDepth;
                    break;
            }
        }
        else
        {
            v.glideCur[0] = v.glideCur[1] = baseFreq;
        }
        v.glideInit = true;
    }
    if (!v.glideInit)
    {
        v.glideCur[0] = v.glideCur[1] = baseFreq;
        v.glideInit = true;
    }

    float* pitch = pitchBuf_.get(frames);
    float* gate = gateBuf_.get(frames);
    for (int i = 0; i < frames; ++i)
    {
        gate[i] = v.gate ? 1.0f : 0.0f;
    }

    auto fillPitch = [&](int oscIdx, bool applyGlide, float lfoGain) {
        // exponential glide toward baseFreq over glideRate samples
        double cur = v.glideCur[oscIdx];
        const double scaler =
            (glideDepth != 1.0 && cur > 0 && cur != baseFreq) ? std::exp(std::log(baseFreq / cur) / glideRate) : 1.0;
        for (int i = 0; i < frames; ++i)
        {
            double f = baseFreq;
            if (applyGlide && glideDepth != 1.0 && cur != baseFreq)
            {
                const double prev = cur;
                cur *= scaler;
                if ((prev < baseFreq && cur >= baseFreq) || (prev > baseFreq && cur <= baseFreq))
                {
                    cur = baseFreq;
                }
                f = cur;
            }
            else
            {
                cur = baseFreq;
            }
            // LFO into freqbuf: bufmerge(lfobuf, gain*2, freqbuf, 1)
            // freqbuf is step (1024*f/sr); lfobuf 0..2*gain.
            double step = 1024.0 * f / sampleRate_ + (double) lfoBuf[i] * lfoGain * 2.0;
            if (step < 0.001)
            {
                step = 0.001;
            }
            double ff = step * sampleRate_ / 1024.0;
            pitch[i] = (float) (0.5 + (69.0 + 12.0 * std::log2(ff / 440.0) - 69.0) / 120.0);
        }
        v.glideCur[oscIdx] = cur;
    };

    // Osc1: harmonics d52, waveform d28, octave d14, tuning d12
    v.osc1.setGains(1.0f - d[52], 0.5f, d[52] * 0.5f, d[52], 1.0f, 1.0f - d[28], d[28], 0.0f, 0.0f);
    v.osc1.setSemitone((int) std::lround(d[14]));
    v.osc1.setTune(d[12]);
    v.osc1.setPulseWidth(0.5f);
    if (v.keyOnPending)
    {
        v.osc1.noteOn();
    }
    float* oscA = oscA_.get(frames);
    float* sync = syncBuf_.get(frames);
    const bool glideOsc1 = (glideDir == 0 || glideDir == 3);
    fillPitch(0, glideOsc1, routeO + controlVCO);
    v.osc1.render(pitch, nullptr, nullptr, nullptr, sync, oscA, frames);

    // Osc2: harmonics d57, waveform d28, octave d16, tuning d17,
    // sync d13, trill d15 (bufmerge scratch*2 into freqbuf x2:
    // freqbuf = freqbuf*2 + scratch*2, scratch = LFO wave raw
    // in multi mode / last preops scratch; approximated with
    // lfobuf-derived wave = lfoBuf/gain-1 when gain>0 else 0,
    // documented in README)
    v.osc2.setGains(1.0f - d[57], 0.5f, d[57] * 0.5f, d[57], 1.0f, 1.0f - d[28], d[28], 0.0f, 0.0f);
    v.osc2.setSemitone((int) std::lround(d[16]));
    v.osc2.setTune(d[17]);
    v.osc2.setPulseWidth(0.5f);
    if (v.keyOnPending)
    {
        v.osc2.noteOn();
    }
    float* oscB = oscB_.get(frames);
    fillPitch(1, true, 0.0f);
    if (d[15] != 0.0f)
    { // trill: freqbuf = freqbuf*2 + scratch*2 (step)
        for (int i = 0; i < frames; ++i)
        {
            double note = (pitch[i] - 0.5) * 120.0 + 69.0;
            double f = 440.0 * std::pow(2.0, (note - 69.0) / 12.0);
            double step = 1024.0 * f / sampleRate_;
            double scratch = d[34] > 0.001f ? (lfoBuf[i] / std::max(0.001f, d[34]) - 1.0) : 0.0;
            step = step * 2.0 + scratch * 2.0;
            if (step < 0.001)
            {
                step = 0.001;
            }
            double ff = step * sampleRate_ / 1024.0;
            pitch[i] = (float) (0.5 + 12.0 * std::log2(ff / 440.0) / 120.0);
        }
    }
    v.osc2.render(pitch, nullptr, nullptr, d[13] != 0.0f ? sync : nullptr, nullptr, oscB, frames);

    // Alternate / merge (126/13 alt = 1-d29, 126/14 legato = 1-d30)
    const bool alternate = (1.0f - d[29]) != 0.0f;
    const bool legato = (1.0f - d[30]) != 0.0f;
    float gainA = 16.0f, gainB = 16.0f;
    if (alternate)
    {
        if (legato)
        {
            if (v.keyOnPending && heldCount_ <= 1)
            {
                alternateA_ = !alternateA_;
            }
            gainA = alternateA_ ? 24.0f : 0.0f;
            gainB = alternateA_ ? 0.0f : 24.0f;
        }
        else
        {
            gainA = (v.index & 1) ? 0.0f : 24.0f;
            gainB = (v.index & 1) ? 24.0f : 0.0f;
        }
    }
    float* mix = filtBuf_.get(frames);
    for (int i = 0; i < frames; ++i)
    {
        mix[i] = (oscA[i] * gainA + oscB[i] * gainB) / 16.0f;
    }
    // osc port output is Bristol/24; merge gains above are
    // Bristol's, so mix is Bristol/24 scale. Filter port expects
    // normalised input; env/mod bus rebuilt below.

    // ADSR (d66..69, gain 1, vel track d58 via stratusEnvelope)
    v.env.setAttack(d[66]);
    v.env.setDecay(d[67]);
    v.env.setSustain(d[68]);
    v.env.setRelease(d[69]);
    float envGain = 1.0f;
    if (d[58] != 0.0f)
    {
        envGain = v.velocity * d[58] + (1.0f - d[58]);
    }
    v.env.setGain(clamp01(envGain));
    float* env = envBuf_.get(frames);
    v.env.render(gate, env, frames);

    // Filter mod bus: lfobuf*(routeF+controlVCF)*4 + env*env2filter
    // (+ expression pedal if FILTER_PEDAL d7: scratch += CC11)
    const float env2filter = (d[4] - 0.5f) * 4.0f;
    float* mod = modBuf_.get(frames);
    for (int i = 0; i < frames; ++i)
    {
        float s = lfoBuf[i] * (routeF + controlVCF) * 4.0f + env[i] * 12.0f * env2filter;
        if (d[7] != 0.0f)
        {
            s += params_.expression;
        }
        mod[i] = s;
    }
    v.filter.setCutoff(d[5]);
    v.filter.setResonance(d[6]);
    v.filter.setModAmount(0.5f); // init (3,2,8192)
    v.filter.setKeyTrack(d[60]);
    v.filter.setType(std::max(0, std::min(4, (int) std::lround(d[59]))));
    if (v.keyOnPending)
    {
        v.filter.noteOn();
    }
    // pitch for key tracking (no LFO)
    for (int i = 0; i < frames; ++i)
    {
        pitch[i] = (float) (0.5 + (v.note - 69) / 120.0 + params_.bendSemis / 120.0);
    }
    float* filt = out1_.get(frames);
    v.filter.render(mix, mod, pitch, nullptr, filt, frames);

    // Amp: env (touch sense: 126/27 = d58, ivalue 0 => TOUCH on,
    // adsrbuf *= velocity) + lfobuf*routeA*6, amplifier operator
    const bool touchSense = d[58] == 0.0f;
    float* ampMod = scratch_.get(frames);
    for (int i = 0; i < frames; ++i)
    {
        float e = env[i] * 12.0f;
        if (touchSense)
        {
            e *= v.velocity;
        }
        ampMod[i] = (e + lfoBuf[i] * routeA * 6.0f) / 12.0f;
    }
    amplifier::Amplifier amp;
    amp.setGain(1.0f);
    float* out = out2_.get(frames);
    amp.render(filt, ampMod, out, frames);

    // Postops: mastervolume=d47*128, pansynth d55, mixsynth=d21*1.5
    const float master = d[47] * 128.0f;
    const float mixSynth = d[21] * 1.5f;
    const float gl = master * (1.0f - d[55]) * mixSynth * kTrim;
    const float gr = master * d[55] * mixSynth * kTrim;
    for (int i = 0; i < frames; ++i)
    {
        outL[i] += out[i] * gl;
        outR[i] += out[i] * gr;
    }
    v.keyOnPending = false;
    if (!v.gate && v.env.isDone())
    {
        v.active = false;
    }
}

void TrilogyVoice::renderOdcVoice(OdcVoice& v, const float* lfoBuf, int frames, float* outL, float* outR)
{
    const float* d = params_.d;
    const double baseFreq = 440.0 * std::pow(2.0, (v.note - 69) / 12.0) * std::pow(2.0, params_.bendSemis / 12.0) *
                            gtune(d[54]); // ODC tuning
    float* pitch = pitchBuf_.get(frames);
    float* gate = gateBuf_.get(frames);
    const float p = (float) (0.5 + 12.0 * std::log2(baseFreq / 440.0) / 120.0);
    for (int i = 0; i < frames; ++i)
    {
        pitch[i] = p;
        gate[i] = v.gate ? 1.0f : 0.0f;
    }
    const float master = d[47] * 128.0f;

    // ---- Organ ----
    // env: clicky d53 (stratusOrganEnv), gain 1, vel 0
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
    float* env = envBuf_.get(frames);
    v.organEnv.render(gate, env, frames);
    const float mixOrgan = d[22] * 6.0f;
    if (mixOrgan != 0.0f)
    {
        // harmonics d0..3 -> params 3,2,1,0
        v.organ.setHarmonic(3, d[0]);
        v.organ.setHarmonic(2, d[1]);
        v.organ.setHarmonic(1, d[2]);
        v.organ.setHarmonic(0, d[3]);
        v.organ.setWaveBuild(d[49]);
        v.organ.setPhaseSep(d[51]);
        v.organ.setModDepth(d[51]);
        v.organ.setWaveSel(0.0f);    // init (0,7,0)
        v.organ.setSemitone(0);      // init (0,8,0)
        v.organ.setTune(0.5f);       // init (0,9,8192)
        v.organ.setSquareGain(1.0f); // init (0,11,16383)
        v.organ.setSub(0.0f);
        if (v.keyOnPending)
        {
            v.organ.noteOn();
        }
        float* o1 = oscA_.get(frames);
        float* o2 = oscB_.get(frames);
        v.organ.render(pitch, lfoBuf, 1.0f, o1, o2, frames);
        // amp + spacialisation (pan d48, space d50)
        for (int i = 0; i < frames; ++i)
        {
            const float e = env[i] * 12.0f / 12.0f;
            const float a = o1[i] * e, b = o2[i] * e;
            outL[i] += (a * d[50] * (1.0f - d[48]) + b * (1.0f - d[50]) * (1.0f - d[48])) * mixOrgan * master * kTrim;
            outR[i] += (a * (1.0f - d[50]) * d[48] + b * d[50] * d[48]) * mixOrgan * master * kTrim;
        }
    }

    // ---- Strings ----
    // env: attack d26, decay init 8192, sustain 1, release d27,
    // gain 1, vel track 1 (init 3/5=1)
    v.stringEnv.setAttack(d[26]);
    v.stringEnv.setDecay(8192.0f / 16383.0f);
    v.stringEnv.setSustain(1.0f);
    v.stringEnv.setRelease(d[27]);
    v.stringEnv.setGain(clamp01(v.velocity));
    v.stringEnv.render(gate, env, frames);
    const float mixString = d[23] * 2.8f;
    if (mixString != 0.0f)
    {
        // footage d24: param0=1-d24, param1=d24; harmonics d62
        // dispatched after (opts) overrides param0=1-d62,
        // param2=d62/2, param3=d62. Timbre d25: sub=d25.
        v.string.setHarmonic(0, 1.0f - d[62]);
        v.string.setHarmonic(1, d[24]);
        v.string.setHarmonic(2, d[62] * 0.5f);
        v.string.setHarmonic(3, d[62]);
        v.string.setWaveBuild(d[65]);
        v.string.setPhaseSep(d[64]);
        v.string.setModDepth(d[64]);
        v.string.setWaveSel(1.0f); // init (2,7,1)
        v.string.setSemitone(12);  // init (2,8,12)
        v.string.setTune(0.5f);
        v.string.setSquareGain(1.0f);
        v.string.setSub(d[25]);
        if (v.keyOnPending)
        {
            v.string.noteOn();
        }
        float* o1 = oscA_.get(frames);
        float* o2 = oscB_.get(frames);
        v.string.render(pitch, lfoBuf, 1.0f, o1, o2, frames);
        for (int i = 0; i < frames; ++i)
        {
            const float e = env[i];
            const float a = o1[i] * e, b = o2[i] * e;
            outL[i] += (a * d[63] * (1.0f - d[61]) + b * (1.0f - d[63]) * (1.0f - d[61])) * mixString * master * kTrim;
            outR[i] += (a * (1.0f - d[63]) * d[61] + b * d[63] * d[61]) * mixString * master * kTrim;
        }
    }
    v.keyOnPending = false;
    if (!v.gate && v.stringEnv.isDone() && v.organEnv.isDone())
    {
        v.active = false;
    }
}

} // namespace trilogyvoice
