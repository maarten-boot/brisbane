/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// juno_voice.cpp — Juno voice core. See juno_voice.h for the chain map.

#include "juno_voice.h"
#include <cmath>

using namespace bristolvoice;

void JunoVoice::setSampleRate(double sr)
{
    if (sr <= 0.0)
    {
        return;
    }
    sampleRate_ = sr;
    lfoDco_.setSampleRate(sr);
    lfoDelayEnv_.setSampleRate(sr);
    env_.setSampleRate(sr);
    junoDco_.setSampleRate(sr);
    filter_.setSampleRate(sr);
    // (Noise, HPF, Amplifier have no sample-rate state.)
}

void JunoVoice::update(const Params& p)
{
    params_ = p;

    // LFO DCO (sound[0]): sine, 1x, in tune, full gain.
    lfoDco_.setWaveform(dco::kSine);
    lfoDco_.setTranspose(2);
    lfoDco_.setTune(0.5f);
    lfoDco_.setGain(1.0f);

    // LFO delay envelope (sound[7]): junoInit dispatches
    // (7,1,12000) decay, (7,2,16383) sustain, (7,3,0) release,
    // (7,4,16383) gain, (7,5,0) velocity tracking off. Panel
    // LFO Delay is param 0 (attack).
    lfoDelayEnv_.setAttack(p.lfoDelay);
    lfoDelayEnv_.setDecay(12000.0f / 16383.0f);
    lfoDelayEnv_.setSustain(1.0f);
    lfoDelayEnv_.setRelease(0.0f);
    lfoDelayEnv_.setGain(1.0f);

    // Main ADSR (sound[4]): Bristol gain = param4 * velocity.
    env_.setAttack(p.attack);
    env_.setDecay(p.decay);
    env_.setSustain(p.sustain);
    env_.setRelease(p.release);
    env_.setGain(p.velocity);

    // Juno DCO (sound[1]).
    junoDco_.setSaw(p.saw != 0);
    junoDco_.setPulse(p.pulse != 0);
    junoDco_.setSubLevel(p.subLevel);
    junoDco_.setPulseWidth(p.pulseWidth);
    junoDco_.setTranspose(p.transpose);
    // Panel Tuning is NOT junodco param 2 (+-7 st): bristoljuno.c
    // controller 126 case 1 sets baudio->gtune, a global frequency
    // factor of +-1 semitone: gtune = 1 + (note_diff - 1) *
    // (value * 2 - 1). Fix round 4: was setTune(p.tune), which
    // gave +-7 semitones -- Jonathan's "tuning something is wrong".
    {
        const double noteDiff = std::pow(2.0, 1.0 / 12.0);
        const double v = p.tune < 0.0f ? 0.0 : p.tune > 1.0f ? 1.0 : p.tune;
        junoDco_.setTuneFactor((float) (1.0 + (noteDiff - 1.0) * (v * 2.0 - 1.0)));
    }
    junoDco_.setGain(p.dcoGain);

    // Noise (sound[6]): level pin, white (panel has no pink switch).
    noise_.setGain(p.noiseLevel);
    noise_.setPink(false);

    // HPF (sound[2]) + Filter (sound[3], Huovilainen type 4 = Bristol
    // default). Resonance is clamped to 0.95 inside the engine (field
    // fix: Huovilainen self-oscillates unbounded at 1.0).
    hpf_.setCutoff(p.hpf);
    filter_.setCutoff(p.cutoff);
    filter_.setResonance(p.resonance);
    filter_.setModAmount(1.0f); // amounts are pre-scaled into modBuf_
    filter_.setKeyTrack(p.keyTrack);
    filter_.setType(4);
    filter_.setGain(1.0f);

    // Amplifier (sound[5]): gain 1, the Level pin scales the output.
    amp_.setGain(1.0f);

    // Chorus is not per-voice: Bristol runs one stereo Dimension
    // effect after the voice mix. See Source/BristolChorus.h.
}

void JunoVoice::render(const float* gate, const float* trigger, const float* pitch, int frames, float* out)
{
    if (frames <= 0 || !out || !pitch)
    {
        return;
    }
    const Params& p = params_;

    float* lfoBuf = lfoBuf_.get(frames);
    float* lfoPitchBuf = lfoPitchBuf_.get(frames);
    float* delayEnvBuf = delayEnvBuf_.get(frames);
    float* envBuf = envBuf_.get(frames);
    float* oscBuf = oscBuf_.get(frames);
    float* noiseBuf = noiseBuf_.get(frames);
    float* mixBuf = mixBuf_.get(frames);
    float* hpfBuf = hpfBuf_.get(frames);
    float* modBuf = modBuf_.get(frames);
    float* filtBuf = filtBuf_.get(frames);
    float* ampModBuf = ampModBuf_.get(frames);
    float* ampBuf = ampBuf_.get(frames);
    float* pitchModBuf = pitchModBuf_.get(frames);

    // --- Preops: LFO DCO -> Amplifier(mod = delay ADSR) -----------------
    // Bristol junoPreops: LFO freq step = 0.0025 + contcontroller[1]/2
    // (mod wheel, default 0.5), Hz = step * sr / 1024, multiplied by
    // the sound[0] DCO tune factor from the panel LFO Rate slider
    // (dispatch 0/2 = DCO param 2 tune, junodco/dco tuneFactor).
    const float tune01 = p.lfoRate < 0.0f ? 0.0f : p.lfoRate > 1.0f ? 1.0f : p.lfoRate;
    const double noteDiff = std::pow(2.0, 1.0 / 12.0);
    double notes = 1.0;
    const double tuneAmt = ((double) tune01 - 0.5) * 2.0;
    for (int i = 0; i < 7; ++i)
    {
        notes = tuneAmt > 0 ? notes * noteDiff : notes / noteDiff;
    }
    const double tuneFactor = tuneAmt > 0 ? 1.0 + (notes - 1.0) * tuneAmt : 1.0 - (1.0 - notes) * -tuneAmt;
    const double modWheel = p.modWheel < 0.0f ? 0.0 : p.modWheel > 1.0f ? 1.0 : p.modWheel;
    const float lfoHz = (float) ((0.0025 + modWheel * 0.5) * sampleRate_ / 1024.0 * tuneFactor);
    if (lfoHz < 0.01f)
    {
        fillZero(lfoBuf, frames);
    }
    else
    {
        fillConst(lfoPitchBuf, freqToPitch(lfoHz), frames);
        lfoDco_.render(lfoPitchBuf, trigger, lfoBuf, frames);
    }
    // Bristol junoPreops LFO gating: AUTO starts the delay envelope
    // with the key; MANUAL forces it on; neither means LFO gate off.
    if (p.lfoAuto)
    {
        lfoDelayEnv_.render(gate, delayEnvBuf, frames);
    }
    else if (p.lfoManual)
    {
        // Constant gate into the same delay envelope.
        for (int i = 0; i < frames; ++i)
        {
            pitchModBuf[i] = 1.0f;
        }
        lfoDelayEnv_.render(pitchModBuf, delayEnvBuf, frames);
    }
    else
    {
        fillZero(delayEnvBuf, frames);
    }
    mulBuf(lfoBuf, lfoBuf, delayEnvBuf, frames); // gated LFO (oscbbuf)

    // --- Operate: main ADSR ----------------------------------------------
    env_.render(gate, envBuf, frames);

    // --- Juno DCO (PWM mod = MAN / LFO / ENV, in wavetable samples) -----
    // Bristol buffer levels: adsrbuf peaks at 11, oscbbuf (LFO sine
    // +-12 through delay-env DCA ~12) peaks at ~144. Our envBuf peaks
    // at 0.917 (Bristol/12) and lfoBuf at ~0.46, so the scalings below
    // restore Bristol pmodbuf levels (fix round 3; previously the
    // LFO destinations were far too weak/strong vs the original).
    const float* pwmMod = nullptr;
    if (p.pwmSource == 1)
    {
        // LFO: Bristol bufmerge(oscbbuf, pwmodval*3, pmodbuf).
        // Engine applies mod*amount*3, so feed oscbbuf equivalent.
        for (int i = 0; i < frames; ++i)
        {
            modBuf[i] = lfoBuf[i] * 300.0f;
        }
        pwmMod = modBuf;
    }
    else if (p.pwmSource == 2)
    {
        // ENV: Bristol bufmerge(adsrbuf, pwmodval*40, pmodbuf).
        for (int i = 0; i < frames; ++i)
        {
            modBuf[i] = envBuf[i] * 160.0f;
        }
        pwmMod = modBuf;
    }
    // DCO-LFO Mod: Bristol bufmerge(oscbbuf, lfo_fgain=value/128,
    // freqbuf) adds an absolute wavetable-step offset (peak
    // 144/128 = 1.125 steps at full slider), independent of note.
    const float* dcoPitch = pitch;
    if (p.dcoLfoMod > 0.0f)
    {
        for (int i = 0; i < frames; ++i)
        {
            const double freq = 440.0 * std::pow(2.0, ((double) pitch[i] - 0.5) * 10.0);
            const double step = 1024.0 * freq / sampleRate_;
            const double deltaStep = (double) lfoBuf[i] * 2.4 * p.dcoLfoMod;
            double ratio = 1.0 + deltaStep / step;
            if (ratio < 0.1)
            {
                ratio = 0.1;
            }
            pitchModBuf[i] = pitch[i] + (float) (std::log2(ratio) / 10.0);
        }
        dcoPitch = pitchModBuf;
    }
    junoDco_.render(dcoPitch, trigger, pwmMod, p.pwmAmount, oscBuf, frames);

    // --- Noise mixes into the oscillator buffer (Bristol: io[0]=oscabuf) --
    noise_.render(noiseBuf, frames);
    copyBuf(mixBuf, oscBuf, frames);
    addInto(mixBuf, noiseBuf, frames);

    // --- HPF ---------------------------------------------------------------
    hpf_.render(mixBuf, trigger, hpfBuf, frames);

    // --- Filter (mod = ADSR + LFO, Bristol pmodbuf levels) ----------------
    for (int i = 0; i < frames; ++i)
    {
        // Bristol: env2vcf = value/4, pmod += adsrbuf * env2vcf * 12
        // (adsrbuf peak 11 = our envBuf * 12) => envBuf * 36 * value.
        // Env +/- (negenv): pmodbuf = 1 - adsrbuf*env2vcf*12.
        const float envMod = p.envPolarity ? (1.0f - envBuf[i] * 36.0f * p.envAmt) : (envBuf[i] * 36.0f * p.envAmt);
        // Bristol: pmod += oscbbuf * lfo2vcf (value * 0.01), oscbbuf
        // peak ~144 => peak 1.44*value; our lfoBuf peak ~0.46.
        // Wheel: pmod += pitchwheel * 8 * wheel2vcf (exact).
        modBuf[i] = envMod + lfoBuf[i] * 3.0f * p.lfoAmt + p.wheelVcfMod * 8.0f;
    }
    filter_.render(hpfBuf, modBuf, pitch, trigger, filtBuf, frames);

    // --- Amplifier ---------------------------------------------------------
    if (p.ampGate)
    {
        // Amp Env/Gate (envtype=1): constant velocity*level while the
        // key is down, short fade on release (Bristol keydone ramp).
        const float coeff = 1.0f - std::exp(-1.0f / (0.001f * (float) sampleRate_));
        for (int i = 0; i < frames; ++i)
        {
            const float target = (gate && gate[i] > 0.5f) ? p.velocity : 0.0f;
            ampGateLevel_ += (target - ampGateLevel_) * coeff;
            ampModBuf[i] = ampGateLevel_;
        }
    }
    else
    {
        // Bristol: bufmerge(oscbbuf, 0.0, adsrbuf, level*velocity) —
        // the LFO does NOT modulate the amplifier (fix round 3:
        // env+lfo tremolo was invented and made everything wobble).
        for (int i = 0; i < frames; ++i)
        {
            ampModBuf[i] = envBuf[i];
        }
    }
    amp_.render(filtBuf, ampModBuf, ampBuf, frames);

    // --- Output level (chorus is global stereo, in the processor) -------
    const float levelGain = p.level * 2.0f; // Bristol: level = value * 2
    for (int i = 0; i < frames; ++i)
    {
        out[i] = ampBuf[i] * levelGain;
    }
}

bool JunoVoice::envelopeDone() const
{
    return env_.isDone();
}
