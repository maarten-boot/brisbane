#include "cs80_voice.h"
#include <algorithm>
#include <cmath>

namespace {
float clamp01(float v) { return std::max(0.0f, std::min(1.0f, v)); }
float clampRange(float v, float lo, float hi)
{
    return std::max(lo, std::min(hi, v));
}
} // namespace

void Cs80Voice::setSampleRate(double sr)
{
    sampleRate_ = sr > 0.0 ? sr : 44100.0;
    for (auto& v : voices_)
    {
        for (auto& l : v.layer)
        {
            l.osc.setSampleRate(sampleRate_);
            l.pwmLfo.setSampleRate(sampleRate_);
            l.hpf.setSampleRate(sampleRate_);
            l.lpf.setSampleRate(sampleRate_);
            l.filtEnv.setSampleRate(sampleRate_);
            l.ampEnv.setSampleRate(sampleRate_);
        }
        v.ringEnv.setSampleRate(sampleRate_);
    }
    subLfo_.setSampleRate(sampleRate_);
    ringLfo_.setSampleRate(sampleRate_);
    tremLfo_.setSampleRate(sampleRate_);
    chorus_.prepare(sampleRate_);
    chorusPrepared_ = true;
}

void Cs80Voice::noteOn(int note, float velocity)
{
    const bool mono = dev(131) > 0.5f; // mono/poly [completed]
    Voice* slot = nullptr;
    for (auto& v : voices_)
        if (v.active && v.note == note) { slot = &v; break; }
    if (slot == nullptr && mono)
        slot = &voices_[0];
    if (slot == nullptr)
        for (auto& v : voices_)
            if (!v.active) { slot = &v; break; }
    if (slot == nullptr)
    {
        // Voice steal: oldest (d131 > 0.5 steals quietest-age
        // first - same oldest policy, documented).
        slot = &voices_[0];
        for (auto& v : voices_)
            if (v.age < slot->age) slot = &v; // steal oldest
    }
    if (mono)
        for (auto& v : voices_)
            if (&v != slot) { v.active = false; v.gate = false; }
    slot->active = true;
    slot->gate = true;
    slot->trigPending = true;
    slot->note = note;
    slot->velocity = std::pow(clamp01(velocity), 0.5f + clamp01(dev(125))); // velocity curve d125 [completed]
    slot->age = ++ageCounter_;
    // Glide: cs80Controller case 0 (glide = value^2 * glidemax),
    // panel devices 65/89/105 + mods knob 136 [completed wiring].
    slot->glideFrom = lastNote_;
    slot->glideTo = (float) note;
    slot->glidePos = 0.0f;
    lastNote_ = (float) note;
    subTrigPending_ = true;
}

void Cs80Voice::noteOff(int note)
{
    for (auto& v : voices_)
        if (v.active && v.note == note)
            v.gate = false; // pitch kept through release
}

void Cs80Voice::allNotesOff(bool soundOff)
{
    for (auto& v : voices_)
    {
        v.gate = false;
        if (soundOff)
        {
            v.active = false;
            for (auto& l : v.layer) { l.ampEnv.reset(); l.filtEnv.reset(); }
            v.ringEnv.reset();
        }
    }
    if (soundOff && chorusPrepared_)
        chorus_.reset();
}

bool Cs80Voice::isActive() const
{
    for (const auto& v : voices_)
        if (v.active)
            return true;
    // Chorus tail.
    return dev(137) > 0.01f && dev(143) > 0.5f && dev(144) > 0.5f;
}

void Cs80Voice::ensure(int frames)
{
    auto grow = [frames](std::vector<float>& b) {
        if ((int) b.size() < frames) b.assign((size_t) frames, 0.0f);
    };
    grow(bufNoise_); grow(bufSub_); grow(bufRing_); grow(bufTrem_);
    grow(bufPitch_); grow(bufGate_); grow(bufTrig_); grow(bufOsc_);
    grow(bufSine_); grow(bufFilt_); grow(bufEnv_); grow(bufAmp_);
    grow(bufMod_); grow(bufPwm_); grow(bufLayer_); grow(bufMix_);
    grow(bufChorusIn_); grow(bufChorusL_); grow(bufChorusR_);
    grow(bufSubV_); grow(bufNoiseV_); grow(bufPitchL_);
}

void Cs80Voice::renderLayer(Voice& v, int ch, int frames,
                            const float* pitch, const float* gate,
                            const float* trig, float* out,
                            float keybrill, float keylevel,
                            const float* subLfo, const float* noiseBuf)
{
    const int base = ch * 26;
    const int obase = ch == 0 ? 80 : 96;
    const int xbase = ch == 0 ? 92 : 108;
    Layer& l = v.layer[ch];
    auto D = [this](int i) { return clamp01(dev(i)); };

    // PWM LFO (sound[0/6]): sine output, depth 126/24|25
    // (pwmdepth = value * 1000 in cs80Controller; wavetable-step
    // units here, scaled to the osc PWM buffer).
    l.pwmLfo.setRate(D(base + 0));
    l.pwmLfo.setWaveform(lfo::kSine);
    l.pwmLfo.setSync(dev(xbase + 1) > 0.5f);
    l.pwmLfo.render(nullptr, trig, bufPwm_.data(), frames);
    const float pwmDepth = D(base + 1) * 160.0f;
    for (int i = 0; i < frames; ++i)
        bufPwm_[i] *= pwmDepth;

    // Oscillator (sound[1/7]). Wave levels: square/ramp switches
    // gate the opts levels (cs80WaveLevel verbatim logic), sine
    // is device +16. Brilliance'/'' opts +2/+3.
    l.osc.setSquareLevel(dev(base + 3) > 0.5f ? D(obase + 0) : 0.0f);
    l.osc.setRampLevel(dev(base + 4) > 0.5f ? D(obase + 1) : 0.0f);
    l.osc.setSineLevel(D(base + 16));
    l.osc.setBrill1(D(obase + 2));
    l.osc.setBrill2(D(obase + 3));
    l.osc.setPulseWidth(D(base + 2));
    // Nudge (opts +7, Nick's reserved layer param) + global
    // nudge 116/117: osc tune param 6 (+/-1 semitone).
    const float nudge = (D(obase + 7) - 0.5f)
                        + (D(116) - 0.5f) * D(117);
    l.osc.setTune(clamp01(0.5f + nudge));
    l.osc.setTransposeIndex((int) std::lround(
        clampRange(dev(63 + ch), 0.0f, 5.0f)));
    l.osc.setBrilliance(keybrill);
    l.osc.setDetune(ch == 1 ? D(52) : 0.0f);
    l.osc.setGain(D(xbase + 3));
    // Amp env first: env->VCO (opts +11) [completed] pitch mod.
    l.ampEnv.setAttack(clamp01(D(base + 17) * (0.25f + D(135))));
    l.ampEnv.setDecay(D(base + 18));
    l.ampEnv.setSustain(D(base + 19));
    l.ampEnv.setRelease(clamp01(D(base + 20) * D(134)));
    l.ampEnv.setGain(D(base + 21));
    l.ampEnv.setRezero(dev(130) > 0.5f);
    l.ampEnv.render(gate, bufAmp_.data(), frames);
    const float* pitchUse = pitch;
    if (D(obase + 11) > 0.0f)
    {
        for (int i = 0; i < frames; ++i)
            bufPitchL_[i] = pitch[i]
                + bufAmp_[i] * D(obase + 11) * 2.0f / 120.0f;
        pitchUse = bufPitchL_.data();
    }
    l.osc.render(pitchUse, trig, bufPwm_.data(), bufOsc_.data(),
                 frames, bufSine_.data());

    // Noise (sound[16]) merged at noiselevel = value * 48
    // against dco gain 96 (operateOneCs80Channel bufmerge),
    // i.e. noise * value * 0.5 in osc-output units.
    const float noiseLevel = D(base + 5) * 0.5f;
    for (int i = 0; i < frames; ++i)
        bufOsc_[i] += noiseBuf[i] * noiseLevel;

    // Filter envelope (sound[4/10], cs80env): IL/AL/A/D/R with
    // the release shim scale (device 134 * release).
    l.filtEnv.setInitialLevel(D(base + 10));
    l.filtEnv.setAttackLevel(D(base + 11));
    l.filtEnv.setAttack(clamp01(D(base + 12) * (0.25f + D(135))));
    l.filtEnv.setDecay(D(base + 13));
    l.filtEnv.setRelease(clamp01(D(base + 14) * D(134)));
    l.filtEnv.render(gate, bufEnv_.data(), frames);

    // Amp ADSR (sound[5/11]) rendered above (env->VCO reuse).

    // Filter mod buffer: Bristol merges sub LFO (lfo2vcf) into
    // the env buffer and adds filterbrill * keybrill
    // (operateOneCs80Channel). Platform scale 0.25 keeps the
    // Huovilainen f = fc*1.16 + mod*modAmt out of permanent
    // clamp so the cutoff sliders stay alive (Mini mod-bus
    // lesson); env gain opts +6 scales the env term.
    const float envGain = D(obase + 6);
    const float filtBrill = D(obase + 4);
    const float subVcf = dev(121) > 0.5f
                             ? D(61) + params_.pressure * D(75) : 0.0f; // touch VCF
    const float velFilt = D(obase + 10) * v.velocity;
    for (int i = 0; i < frames; ++i)
        bufMod_[i] = (bufEnv_[i] * envGain
                      + bufAmp_[i] * D(obase + 8)
                      + filtBrill * keybrill * 0.5f
                      + subLfo[i] * subVcf
                      + velFilt * 0.5f) * 0.25f;

    // HPF (sound[2/8], Chamberlain HP) -> LPF (sound[3/9],
    // Huovilainen LP). Resonance through the resonance shim:
    // device 71 scales both (cs80Resonance verbatim).
    const float resScale = D(71);
    l.hpf.setType(0);
    l.hpf.setMode(2);
    l.hpf.setCutoff(D(base + 6));
    l.hpf.setResonance(D(base + 7) * resScale);
    l.hpf.setModAmount(0.5f);
    l.hpf.setKeyTrack(D(xbase + 0));
    l.hpf.setGain(1.0f);
    l.hpf.render(bufOsc_.data(), bufMod_.data(), pitch, trig,
                 bufFilt_.data(), frames);

    l.lpf.setType(4);
    l.lpf.setMode(0);
    // HPF/LPF link (d128) [completed]: LPF follows HPF offset.
    float lpfCut = D(base + 8);
    if (dev(128) > 0.5f)
        lpfCut = clamp01(lpfCut + (D(base + 6) - 0.15f));
    l.lpf.setCutoff(lpfCut);
    l.lpf.setResonance(D(base + 9) * resScale);
    l.lpf.setModAmount(1.0f); // init constant (2/3/8/9,2,max)
    l.lpf.setKeyTrack(D(xbase + 0));
    l.lpf.setGain(1.0f);
    l.lpf.render(bufFilt_.data(), bufMod_.data(), pitch, trig,
                 bufOsc_.data(), frames);

    // VCA (sound[17]): filtered * filterlevel + sine bypass,
    // amp env with sub->VCA (lfo2vca) merged, keylevel applied.
    // Bristol: bufmerge(sine, 1, filt, filterlevel) then
    // bufmerge(lfo, lfo2vca, adsr, 5) into the amplifier.
    const float filtLevel = D(base + 15);
    const float subVca = (dev(121) > 0.5f)
                             ? D(62) : 0.0f;
    for (int i = 0; i < frames; ++i)
    {
        const float sig = bufSine_[i] + bufOsc_[i] * filtLevel;
        const float amp = bufAmp_[i]
                          * (1.0f + subLfo[i] * subVca * 0.8f);
        out[i] = sig * amp * keylevel;
    }
}

void Cs80Voice::render(int frames, float* outL, float* outR)
{
    if (frames <= 0)
        return;
    ensure(frames);
    std::fill(outL, outL + frames, 0.0f);
    std::fill(outR, outR + frames, 0.0f);
    std::fill(bufMix_.begin(), bufMix_.begin() + frames, 0.0f);
    auto D = [this](int i) { return clamp01(dev(i)); };

    // ---- Global operators (cs80Preops) ----
    noise_.setGain(1.0f);
    noise_.setPink(dev(92 + 2) > 0.5f || dev(108 + 2) > 0.5f);
    noise_.render(bufNoise_.data(), frames);

    // Sub-oscillator LFO (sound[15]): waveform from
    // cs80Controller case 20 (0 tri, 1 ramp, 2 saw, 3 square,
    // 4 S&H, 5 sine), speed device 59, key sync d113.
    static const int kSubWave[6] = {lfo::kTri, lfo::kRamp,
                                    lfo::kDownRamp, lfo::kSquare,
                                    lfo::kSandH, lfo::kSine};
    const int subWave = (int) std::lround(
        clampRange(dev(58), 0.0f, 5.0f));
    subLfo_.setWaveform(kSubWave[subWave]);
    subLfo_.setRate(clamp01(D(59) + std::pow(params_.pressure, 0.5f + D(126)) * D(73))); // touch speed
    subLfo_.setSync(dev(113) > 0.5f);
    {
        // LFO key sync d113 [completed wiring]: retrigger the
        // global sub LFO on note-on when enabled.
        std::vector<float> trig((size_t) frames, 0.0f);
        if (subTrigPending_ && dev(113) > 0.5f)
            trig[0] = 1.0f;
        subTrigPending_ = false;
        subLfo_.render(bufNoise_.data(), trig.data(),
                       bufSub_.data(), frames);
    }
    if (!(dev(121) > 0.5f))
        std::fill(bufSub_.begin(), bufSub_.begin() + frames, 0.0f);

    // Ring modulator LFO (sound[12]) + tremolo LFO (sound[18])
    // [completed: allocated in Bristol, never operated].
    ringLfo_.setWaveform(lfo::kSine);
    ringLfo_.setRate(D(56));
    ringLfo_.render(nullptr, nullptr, bufRing_.data(), frames);
    tremLfo_.setWaveform(lfo::kSine);
    tremLfo_.setRate(D(136));
    tremLfo_.render(nullptr, nullptr, bufTrem_.data(), frames);

    const float tuneSemis = (D(145) - 0.5f) * 2.0f
                            + (D(112) - 0.5f) * 2.0f
                            + (D(132) - 0.5f) * 0.2f;
    const float touch = std::pow(params_.pressure,
                                 0.5f + D(126));
    const float subVco = (D(60) + touch * D(74))
                         * (1.0f + params_.modWheel * D(67) * 2.0f);
    const float channelMix = D(69);
    const bool layerOn[2] = {dev(118) > 0.5f && dev(139) <= 0.5f,
                             dev(119) > 0.5f};
    const float balanceTrim = (D(127) - 0.5f) * 0.4f;
    const float boost = dev(133) > 0.5f ? 1.25f : 1.0f;

    for (auto& v : voices_)
    {
        if (!v.active)
            continue;
        // Glide progression (per block; rate from devices
        // 65/89/105 + mods knob 136).
        float glideAmt = std::max(D(65),
            std::max(D(89), D(105)));
        if (dev(140) <= 0.5f)
            glideAmt = 0.0f; // glide switch (mods rocker)
        if (dev(141) > 0.5f && v.glideFrom == v.glideTo)
            glideAmt = 0.0f; // portamento: legato only
        const float glideTime = glideAmt * glideAmt * 2.0f; // s
        float noteNow = (float) v.note;
        if (glideTime > 0.001f && v.glidePos < 1.0f)
        {
            const float step = (float) frames
                               / (float) (glideTime * sampleRate_);
            v.glidePos = std::min(1.0f, v.glidePos + step);
            noteNow = v.glideFrom
                      + (v.glideTo - v.glideFrom) * v.glidePos;
        }
        float bend = params_.bendSemis; // bend curve d124 [completed]
        bend = std::copysign(
            std::pow(std::abs(bend) / 12.0f, 0.5f + D(124)) * 12.0f,
            bend);
        for (int i = 0; i < frames; ++i)
        {
            const float semis = noteNow + tuneSemis + bend + touch * D(72) * 2.0f // touch pitch
                                
                                + bufSub_[i] * subVco * 0.5f;
            bufPitch_[i] = 0.5f + (semis - 69.0f) / 120.0f;
            bufGate_[i] = (v.gate || dev(138) > 0.5f) ? 1.0f : 0.0f; // sustain switch
            bufTrig_[i] = (i == 0 && v.trigPending) ? 1.0f : 0.0f;
        }
        if (v.trigPending && dev(129) > 0.5f)
            for (auto& l : v.layer)
            { l.ampEnv.reset(); l.filtEnv.reset(); }
        const bool trigNow = v.trigPending;
        v.trigPending = false;
        (void) trigNow;

        // Brilliance / level (operateOneCs80Channel verbatim):
        // key EQ from devices 76..79, velocity initial
        // (+22/+23), pressure after (+24/+25), overall
        // brilliance device 70.
        float bkey = (float) v.note - 24.0f;
        float lkey;
        if (bkey <= 30.0f)
        {
            if (bkey <= 0.0f)
            {
                lkey = D(78); bkey = D(76);
            }
            else
            {
                lkey = 0.5f + (D(78) - 0.5f) * (30.0f - bkey) / 30.0f;
                bkey = 0.5f + (D(76) - 0.5f) * (30.0f - bkey) / 30.0f;
            }
        }
        else if (bkey >= 60.0f)
        {
            lkey = D(79); bkey = D(77);
        }
        else
        {
            lkey = 0.5f + (D(79) - 0.5f) * (bkey - 30.0f) / 30.0f;
            bkey = 0.5f + (D(77) - 0.5f) * (bkey - 30.0f) / 30.0f;
        }
        const float pressure = clamp01(std::pow(params_.pressure, 0.5f + D(126)) * D(68) + v.pressure); // pressure curve d126
        float keybrill[2], keylevel[2];
        for (int ch = 0; ch < 2; ++ch)
        {
            const int base = ch * 26;
            keybrill[ch] = D(70) * boost
                * (bkey + v.velocity * D(base + 22)
                   + pressure * D(base + 24));
            keylevel[ch] = boost
                * (lkey + v.velocity * D(base + 23)
                   + pressure * D(base + 25));
        }

        // Ring env (sound[13] ADSR): attack 55, decay 56,
        // sustain from depth, release 56 [completed wiring].
        v.ringEnv.setAttack(D(53));
        v.ringEnv.setDecay(D(54));
        v.ringEnv.setSustain(D(55));
        v.ringEnv.setRelease(D(54));
        v.ringEnv.setGain(1.0f);
        std::vector<float> ringEnvBuf((size_t) frames);
        v.ringEnv.render(bufGate_.data(), ringEnvBuf.data(),
                         frames);
        const float ringDepth = dev(120) > 0.5f
                                    ? D(55) * D(57) : 0.0f;

        // Noise multi d114 / LFO multi d115 [completed, Nick's
        // global list]: per-voice phase-shifted noise / sub
        // LFO instead of the shared global operators
        // (CS80_NOISE_MULTI / CS80_LFO1_MULTI flags).
        const int vIdx = (int) (&v - &voices_[0]);
        const float* subBuf = bufSub_.data();
        const float* noiseBuf = bufNoise_.data();
        if (dev(115) > 0.5f)
        {
            const int shift = (vIdx * 997) % std::max(1, frames);
            for (int i = 0; i < frames; ++i)
                bufSubV_[i] = bufSub_[(i + shift) % frames];
            subBuf = bufSubV_.data();
        }
        if (dev(114) > 0.5f)
        {
            const int shift = (vIdx * 613) % std::max(1, frames);
            for (int i = 0; i < frames; ++i)
                bufNoiseV_[i] = bufNoise_[(i + shift) % frames]
                                * (vIdx % 2 ? -1.0f : 1.0f);
            noiseBuf = bufNoiseV_.data();
        }
        for (int ch = 0; ch < 2; ++ch)
        {
            if (!layerOn[ch])
                continue;
            renderLayer(v, ch, frames, bufPitch_.data(),
                        bufGate_.data(), bufTrig_.data(),
                        bufLayer_.data(), keybrill[ch],
                        keylevel[ch], subBuf, noiseBuf);
            // Ring modulation (sound[14], ringmod.c operate:
            // out = in1 * in2 * gain, mixed by depth * env).
            if (ringDepth > 0.0f)
                for (int i = 0; i < frames; ++i)
                {
                    const float ring = bufLayer_[i]
                                       * bufRing_[i] * 4.0f;
                    const float m = ringDepth * ringEnvBuf[i];
                    bufLayer_[i] = bufLayer_[i] * (1.0f - m)
                                   + ring * m;
                }
            // Channel mix + pan (operateOneCs80: CH-I *
            // channelmix, CH-II * (1-channelmix); pan devices
            // 85/101, cs80Controller cases 3/4).
            const float mixGain = (ch == 0 ? channelMix
                                           : 1.0f - channelMix)
                                  * (1.0f + (ch == 0
                                                 ? balanceTrim
                                                 : -balanceTrim));
            const float pan = D(ch == 0 ? 85 : 101);
            const float width = D(122);
            const float lpan = 1.0f - pan * width
                               - (1.0f - width) * 0.0f;
            const float rpan = (1.0f - width) * (1.0f - pan)
                               + pan;
            for (int i = 0; i < frames; ++i)
            {
                outL[i] += bufLayer_[i] * mixGain * lpan;
                outR[i] += bufLayer_[i] * mixGain * rpan;
                bufMix_[i] += bufLayer_[i] * mixGain;
            }
        }

        // Voice done when both amp envelopes finished and gate
        // is off (Bristol KEYDONE logic, both layers).
        if (!v.gate && dev(138) <= 0.5f && v.layer[0].ampEnv.isDone()
            && v.layer[1].ampEnv.isDone())
            v.active = false;
    }

    // Tremolo (sound[18] LFO into postops gain) [completed].
    const float tremDepth = (dev(142) > 0.5f
                             && dev(144) > 0.5f)
                                ? D(137) : 0.0f;
    if (tremDepth > 0.0f)
        for (int i = 0; i < frames; ++i)
        {
            const float g = 1.0f - tremDepth * 0.5f
                            * (1.0f + bufTrem_[i]);
            outL[i] *= g;
            outR[i] *= g;
            bufMix_[i] *= g;
        }

    // Vibra-chorus (dimensionD operator) [completed: Nick
    // listed VibraChorus/Tremelo in bristolCs80Init comments
    // but allocated no chorus]. Speed 74, depth 75, on
    // 119/139. Wet/dry crossfade keeps depth 0 = dry.
    const float chorusDepth = (dev(143) > 0.5f
                               && dev(144) > 0.5f)
                                  ? D(137) : 0.0f;
    if (chorusDepth > 0.0f && chorusPrepared_)
    {
        chorus_.setPolysix((int) std::lround(D(136) * 3.0f),
                           chorusDepth);
        chorus_.process(bufMix_.data(), bufChorusL_.data(),
                        bufChorusR_.data(), frames);
        for (int i = 0; i < frames; ++i)
        {
            // dimensionD dry term is source*1.5; normalise.
            outL[i] = outL[i] * (1.0f - chorusDepth)
                      + bufChorusL_[i] / 1.5f * chorusDepth;
            outR[i] = outR[i] * (1.0f - chorusDepth)
                      + bufChorusR_[i] / 1.5f * chorusDepth;
        }
    }

    // Master gain: volume device 146 (cs80Controller case 2,
    // gain = value * 4) * trim 123, platform scale 0.25.
    const float master = D(146) * 4.0f * D(123) * 0.25f;
    for (int i = 0; i < frames; ++i)
    {
        outL[i] = clampRange(outL[i] * master, -1.0f, 1.0f);
        outR[i] = clampRange(outR[i] * master, -1.0f, 1.0f);
    }
}
