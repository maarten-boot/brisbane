/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// monopoly_voice.cpp — Bristol - Korg Mono/Poly voice.
// See monopoly_voice.h. Mod buses keep Bristol bufmerge
// coefficients; internal-scale conversions: osc audio x24
// (port /24), filter env x12 (adsrbuf), MG LFO unit scale.

#include "monopoly_voice.h"
#include <algorithm>
#include <cmath>

using namespace bristolvoice;

namespace {
// Bristol mixflags derived from panel params (polyController).
bool isUnison(const MonoPolyVoice::Params& p)
{
    return p.modeMono;
}
bool isShare(const MonoPolyVoice::Params& p)
{
    return p.modeShare && !p.modeMono;
}
bool modEnv(const MonoPolyVoice::Params& p)
{
    return p.modSource == 0;
}
bool modSingle(const MonoPolyVoice::Params& p)
{
    return p.modSingle == 0;
}
bool dampActive(const MonoPolyVoice::Params& p)
{
    return !p.damp;
}
} // namespace

void MonoPolyVoice::setSampleRate(double sr)
{
    if (sr <= 0.0)
    {
        return;
    }
    sampleRate_ = sr;
    for (auto& o : osc_)
    {
        o.setSampleRate(sr);
    }
    filtEnv_.setSampleRate(sr);
    ampEnv_.setSampleRate(sr);
    filter_.setSampleRate(sr);
    mg1_.setSampleRate(sr);
    mg2_.setSampleRate(sr);
}

void MonoPolyVoice::update(const Params& p)
{
    const bool holdWas = params_.hold;
    const int arpModeWas = params_.arpegMode;
    params_ = p;
    if (p.arpegMode != arpModeWas)
    {
        arpegdir_ = p.arpegMode; // 126,28 sets arpegdir
    }
    if (holdWas && !p.hold)
    {
        // P_CHORD_OFF: postops clears the oscillator keys.
        for (auto& k : keydata_)
        {
            k.key = -1;
        }
        gate_ = false;
        reon_ = false;
    }
    if (!holdWas && p.hold)
    {
        firstchord_ = -1; // 126,27
    }

    // Filter ADSR (sound[3]): gain max (polyInit 3,4,16383).
    filtEnv_.setAttack(p.vcfAttack);
    filtEnv_.setDecay(p.vcfDecay);
    filtEnv_.setSustain(p.vcfSustain);
    filtEnv_.setRelease(p.vcfRelease);
    filtEnv_.setGain(velocity_);

    // Oscillators (sound[0,1,2,8]): waveform knob via
    // polyWaveform (0 tri, 1 ramp, 2/3 pulse; PWM flag is
    // 126,22..25, applied in render), transpose knob, fine tune
    // knob (Osc1 has none: param 10 never sent, factor 1),
    // PW knob common to all, sync on / gain max (polyInit).
    for (int i = 0; i < 4; ++i)
    {
        auto& o = osc_[(size_t) i];
        o.setTranspose(p.oscTranspose[i]);
        o.setTune(0.5f);
        o.setRamp(p.oscWave[i] == 1);
        o.setTriangle(p.oscWave[i] == 0);
        o.setSine(false);
        o.setPwm(p.oscWave[i] >= 2);
        o.setSync(true);
        o.setPulseWidth(p.pw);
        o.setSemitone(0);
        o.setFineSemitone(p.oscTune[i]);
        o.setBend(0.5f);
        o.setGain(1.0f);
    }

    // Filter (sound[4]): type 4 (polyInit 4,4,4), Mod amount =
    // VCF-Env knob (param 2), key track = VCF-KBD knob (param 3;
    // coff = kbd*cutoff*4*cfreq/sr when kbd != 0, filter.c).
    filter_.setCutoff(p.cutoff);
    filter_.setResonance(p.resonance);
    filter_.setModAmount(p.vcfEnv);
    filter_.setKeyTrack(p.vcfKbd);
    filter_.setType(4);
    filter_.setGain(1.0f);
    filter_.setRemix(0.0f);

    // Amp ADSR (sound[5]): gain = Volume knob (param 4).
    ampEnv_.setAttack(p.vcaAttack);
    ampEnv_.setDecay(p.vcaDecay);
    ampEnv_.setSustain(p.vcaSustain);
    ampEnv_.setRelease(p.vcaRelease);
    ampEnv_.setGain(p.volume * velocity_);
    amp_.setGain(1.0f);

    // Noise (sound[7]): gain = Noise knob (param 0), normalized
    // 0.2x like the Prophet/Pro-One ports.
    noise_.setGain(0.2f * p.noise);
    noise_.setPink(false);

    // MG1/MG2 LFOs (sound[9,10], algo 16): rate knobs (param 0),
    // free-running (no sync send), lfo.c reset min/max Hz.
    // MG1 waveform from mixflags bits (126,3): 0 tri, 1 ramp,
    // 2 dramp, 3 square (preops io selection). MG2 is tri (io1).
    static const int kMg1Wave[4] = {lfo::kTri, lfo::kRamp, lfo::kDownRamp, lfo::kSquare};
    mg1_.setRate(p.mg1Rate);
    mg1_.setWaveform(kMg1Wave[std::clamp(p.mg1Wave, 0, 3)]);
    mg1_.setSync(false);
    mg1_.setMinHz(0.1f);
    mg1_.setMaxHz(20.0f);
    mg2_.setRate(p.mg2Rate);
    mg2_.setWaveform(lfo::kTri);
    mg2_.setSync(false);
    mg2_.setMinHz(0.1f);
    mg2_.setMaxHz(20.0f);
}

bool MonoPolyVoice::envelopeDone() const
{
    return ampEnv_.isDone();
}

int MonoPolyVoice::keysOn() const
{
    int i = 0;
    for (auto& k : keydata_)
    {
        if (k.key != -1)
        {
            ++i;
        }
    }
    return i;
}

void MonoPolyVoice::assignOsc(int osc, int note, float detuneStep)
{
    auto& k = keydata_[(size_t) osc];
    k.key = note;
    k.detuneStep = detuneStep;
    if (!k.hasCur)
    {
        k.curNote = (float) note;
        k.hasCur = true;
    }
    // Bristol cFreqmult: constant log-frequency rate reaching
    // the target in glide seconds (set at note-on).
    const double glideSeconds = (double) params_.glide * params_.glide * 5.0;
    k.glideStep =
        glideSeconds > 0.0 ? (float) (std::abs((float) note - k.curNote) / (glideSeconds * sampleRate_)) : 0.0f;
}

void MonoPolyVoice::retrigger()
{
    triggerPending_ = true;
    oscTriggerPending_ = true;
}

// polyNoteOn: gate/trigger handling mirrors Bristol KEYON
// clearing: single-trigger (P_MULTI off) clears the trigger for
// notes after the first while the gate is held.
void MonoPolyVoice::noteOn(int note, float velocity)
{
    note = std::clamp(note, 0, 127);
    velocity_ = velocity;
    const Params& p = params_;
    const float detune = p.detune / 4.0f; // 126,11 step units
    const bool wasGate = gate_;
    gate_ = true;

    auto maybeTrigger = [&](bool first) {
        if (p.multiTrigger || first || !wasGate)
        {
            retrigger();
        }
        else
        {
            oscTriggerPending_ = true;
        }
    };

    if (p.hold) // P_CHORD
    {
        const int i = keysOn();
        if (i == 0)
        {
            firstchord_ = note;
        }
        if (i == 4)
        {
            lastchord_ = note;
            if (isUnison(p) || isShare(p))
            {
                const int delta = note - keydata_[0].key;
                firstchord_ = note;
                assignOsc(0, note, -detune);
                // Bristol transposes keys 1..3 by delta; detune
                // signs there are +d,-2d,+2d (verbatim).
                keydata_[1].key += delta;
                keydata_[1].detuneStep = detune;
                keydata_[2].key += delta;
                keydata_[2].detuneStep = -detune * 2.0f;
                keydata_[3].key += delta;
                keydata_[3].detuneStep = detune * 2.0f;
                if (isShare(p))
                {
                    if (reon_)
                    {
                        reon_ = false;
                        retrigger();
                        arpegcount_ = 0;
                        arpegstep_ = 0;
                    }
                }
                else
                {
                    maybeTrigger(false);
                }
                return;
            }
            // Poly chord: rotate one oscillator to the new note.
            int osc = ++nextosc_;
            if (osc > 3)
            {
                osc = nextosc_ = 0;
            }
            assignOsc(osc, note, (float) (osc - 2) * detune);
            if (reon_)
            {
                reon_ = false;
                retrigger();
                arpegcount_ = 0;
                arpegstep_ = 0;
            }
            return;
        }
        assignOsc(i, note, (float) (i - 2) * detune);
        // Bristol: i > 1 (not i > 0) keeps the second chord
        // note triggering even in single-trigger mode.
        if (p.multiTrigger || i <= 1 || !wasGate)
        {
            retrigger();
        }
        else
        {
            oscTriggerPending_ = true;
        }
        return;
    }

    if (isUnison(p))
    {
        // All osc to the note; detune +d,-d,+2d,-2d (verbatim;
        // sign pattern differs from chord-load, as in Bristol).
        assignOsc(0, note, detune);
        assignOsc(1, note, -detune);
        assignOsc(2, note, detune * 2.0f);
        assignOsc(3, note, -detune * 2.0f);
        maybeTrigger(keysOn() == 0);
        return;
    }

    if (isShare(p))
    {
        const int i = keysOn();
        if (i == 0)
        {
            assignOsc(0, note, detune);
            assignOsc(1, note, -detune);
            assignOsc(2, note, detune * 2.0f);
            assignOsc(3, note, -detune * 2.0f);
            retrigger();
            return;
        }
        if (i == 4)
        {
            if (keydata_[0].key == keydata_[2].key)
            {
                // Was unison, steal osc 3/4 for the new note.
                assignOsc(2, note, -detune * 2.0f);
                assignOsc(3, note, detune * 2.0f);
            }
            else if (keydata_[0].key == keydata_[1].key)
            {
                // Was dual, steal osc2, free osc4.
                assignOsc(1, note, detune);
                keydata_[3].key = -1;
            }
            else
            {
                const int osc = nextosc_;
                assignOsc(osc, note, (float) (osc - 2) * detune);
                if (++nextosc_ > 3)
                {
                    nextosc_ = 0;
                }
            }
        }
        else
        {
            int osc = 3;
            if (keydata_[0].key == -1)
            {
                osc = 0;
            }
            else if (keydata_[1].key == -1)
            {
                osc = 1;
            }
            else if (keydata_[2].key == -1)
            {
                osc = 2;
            }
            assignOsc(osc, note, (float) (osc - 2) * detune);
        }
        maybeTrigger(false);
        return;
    }

    // Poly: first free osc, else round-robin steal. (Bristol's
    // nested test re-checks keydata[0] against the new key at
    // every level; the free-osc search here is the intent.)
    int osc = -1;
    for (int i = 0; i < 4; ++i)
    {
        if (keydata_[(size_t) i].key == -1 || keydata_[(size_t) i].key == note)
        {
            osc = i;
            break;
        }
    }
    if (osc < 0)
    {
        // Bristol: if ((osc = nextosc++) >= 3) nextosc = 0;
        osc = nextosc_++;
        if (osc >= 3)
        {
            nextosc_ = 0;
        }
    }
    const bool first = keysOn() == 0;
    assignOsc(osc, note, (float) (osc - 2) * detune);
    maybeTrigger(first);
}

// polyNoteOff.
void MonoPolyVoice::noteOff(int note)
{
    const Params& p = params_;
    const int i = keysOn();

    if (p.hold) // P_CHORD
    {
        if (!isShare(p) && !p.multiTrigger)
        {
            return; // gate stays (Bristol clears KEYOFF)
        }
        if (i < 4)
        {
            return;
        }
        if (lastchord_ != note)
        {
            return;
        }
        gate_ = false;
        return;
    }

    if (isShare(p))
    {
        if (i == 4)
        {
            if (keydata_[0].key == keydata_[2].key)
            {
                gate_ = false; // was unison, all off
                return;
            }
            if (keydata_[0].key == keydata_[1].key)
            {
                // Was dual, go unison on the remaining note.
                int src;
                if (keydata_[0].key == note)
                {
                    src = 2;
                }
                else if (keydata_[2].key == note)
                {
                    src = 0;
                }
                else
                {
                    return; // already-dropped note
                }
                const int remain = keydata_[(size_t) src].key;
                const float detune = p.detune / 4.0f;
                assignOsc(0, remain, detune);
                assignOsc(1, remain, -detune);
                assignOsc(2, remain, detune * 2.0f);
                assignOsc(3, remain, -detune * 2.0f);
                return; // gate stays
            }
            for (int o = 0; o < 4; ++o)
            {
                if (keydata_[(size_t) o].key == note)
                {
                    keydata_[(size_t) o].key = -1;
                    nextosc_ = o;
                }
            }
            return; // gate stays (other notes sounding)
        }
        // Three (or fewer) keys: redistribute as two pairs.
        // Find remaining distinct notes in osc order.
        int remain[4];
        int n = 0;
        for (int o = 0; o < 4; ++o)
        {
            const int k = keydata_[(size_t) o].key;
            if (k == -1 || k == note)
            {
                continue;
            }
            bool dup = false;
            for (int j = 0; j < n; ++j)
            {
                if (remain[j] == k)
                {
                    dup = true;
                }
            }
            if (!dup && n < 4)
            {
                remain[n++] = k;
            }
        }
        if (n == 0)
        {
            gate_ = false;
            return;
        }
        const float detune = p.detune / 4.0f;
        if (n == 1)
        {
            assignOsc(0, remain[0], detune);
            assignOsc(1, remain[0], -detune);
            assignOsc(2, remain[0], detune * 2.0f);
            assignOsc(3, remain[0], -detune * 2.0f);
        }
        else
        {
            assignOsc(0, remain[0], detune);
            assignOsc(1, remain[0], -detune);
            assignOsc(2, remain[1], -detune * 2.0f);
            assignOsc(3, remain[1], detune * 2.0f);
        }
        return; // gate stays
    }

    if (isUnison(p))
    {
        if (keydata_[0].key == note)
        {
            gate_ = false; // pitch kept through release
        }
        return;
    }

    // Poly: free the osc (unless Damp keeps it), release the
    // envelopes only when it was the last key.
    if (i != 1)
    {
        for (int o = 0; o < 4; ++o)
        {
            if (keydata_[(size_t) o].key == note && !dampActive(p))
            {
                keydata_[(size_t) o].key = -1;
            }
        }
        if (keysOn() == 0)
        {
            gate_ = false;
        }
        return;
    }
    gate_ = false;
}

void MonoPolyVoice::allNotesOff(bool soundOff)
{
    gate_ = false;
    if (soundOff)
    {
        for (auto& k : keydata_)
        {
            k.key = -1;
        }
        reon_ = false;
    }
}

void MonoPolyVoice::render(int frames, float* out)
{
    if (frames <= 0 || !out)
    {
        return;
    }
    const Params& p = params_;
    fillZero(out, frames);

    float* gate = gateBuf_.get(frames);
    float* trig = trigBuf_.get(frames);
    float* fenv = fenvBuf_.get(frames);
    float* mg1 = mg1Buf_.get(frames);
    float* mg2 = mg2Buf_.get(frames);
    float* pitch = pitchBuf_.get(frames);
    float* pwm = pwmBuf_.get(frames);
    float* mix = mixBuf_.get(frames);
    float* filtMod = filtModBuf_.get(frames);
    float* filt = filtBuf_.get(frames);
    float* aenv = aenvBuf_.get(frames);
    float* noiseBuf = noiseBuf_.get(frames);
    float* oscBuf[4];
    for (int i = 0; i < 4; ++i)
    {
        oscBuf[i] = oscBuf_[i].get(frames);
        fillZero(oscBuf[i], frames);
    }

    // Idle: no osc assigned and envelopes done -> silence, and
    // the LFOs still free-run (preops) so phase stays Bristol-
    // like. Rendered cheaply: LFO advance only.
    const bool idle = keysOn() == 0 && !gate_ && ampEnv_.isDone();
    mg1_.render(nullptr, nullptr, mg1, frames);
    mg2_.render(nullptr, nullptr, mg2, frames);
    if (idle)
    {
        return;
    }

    // --- Arpeggiator step (operateOnePoly, per segment) -------
    // arpegtotal = 10 + (1 - mg2Rate) * 300 segments (126,26 via
    // polyMG2). Counted in 512-sample segments.
    bool arpRetrigger = false;
    if (p.hold && !isUnison(p))
    {
        const int total = 10 + (int) ((1.0f - p.mg2Rate) * 300.0f);
        segmentPos_ += frames;
        while (segmentPos_ >= 512)
        {
            segmentPos_ -= 512;
            if (++arpegcount_ > total)
            {
                arpegcount_ = 0;
                switch (arpegdir_)
                {
                    case 2: // P_ARPEG_UP
                        if (++arpegstep_ > 3)
                        {
                            arpegstep_ = 0;
                        }
                        break;
                    case 0: // P_ARPEG_DOWN
                        if (--arpegstep_ < 0)
                        {
                            arpegstep_ = 3;
                        }
                        break;
                    case 1: // P_ARPEG_UPDOWN
                        if (++arpegstep_ > 3)
                        {
                            arpegstep_ = 3;
                            arpegdir_ = 3; // DOWNUP
                        }
                        break;
                    default: // P_ARPEG_DOWNUP
                        if (--arpegstep_ < 0)
                        {
                            arpegstep_ = 0;
                            arpegdir_ = 1; // UPDOWN
                        }
                        break;
                }
                if (p.multiTrigger && gate_)
                {
                    arpRetrigger = true;
                }
            }
        }
    }
    if (arpRetrigger)
    {
        retrigger();
    }

    // --- Gate / trigger buffers --------------------------------
    // Multitrig restrike while gate held: brief forced-low pulse
    // so the ADSRs see a new KEYON edge (Mini lesson).
    fillConst(gate, gate_ ? 1.0f : 0.0f, frames);
    fillZero(trig, frames);
    if (triggerPending_)
    {
        if (gate_)
        {
            const int low = std::min(32, frames);
            for (int i = 0; i < low; ++i)
            {
                gate[i] = 0.0f;
            }
            if (low < frames)
            {
                trig[low] = 1.0f;
            }
        }
        triggerPending_ = false;
    }
    if (oscTriggerPending_)
    {
        if (trig[0] == 0.0f && frames > 32)
        {
            trig[32] = 1.0f;
        }
        else
        {
            trig[0] = 1.0f;
        }
        oscTriggerPending_ = false;
    }

    // --- Filter envelope (adsrbuf, x12 Bristol scale) ----------
    filtEnv_.render(gate, fenv, frames);
    for (int i = 0; i < frames; ++i)
    {
        fenv[i] *= 12.0f;
    }

    // --- PWM scratch -------------------------------------------
    const float* pwmSrc = p.pwSource == 1 ? mg1 : p.pwSource == 2 ? fenv : mg2;
    for (int i = 0; i < frames; ++i)
    {
        pwm[i] = pwmSrc[i] * p.pwmDepth * 128.0f;
    }

    // --- Oscillators -------------------------------------------
    const double gtune = 1.0 + (std::pow(2.0, 1.0 / 12.0) - 1.0) * ((double) p.masterTuning * 2.0 - 1.0);
    const float gtuneSemis = (float) (12.0 * std::log2(gtune));
    const double glideSeconds = (double) p.glide * p.glide * 5.0;
    // Bend step offset (operateOnePoly): a = (cont-0.5) *
    // note_diff * 12 * bendintensity, cont = (wheel+1)/2.
    const float bendStep = p.pitchWheel * 0.5f * (float) std::pow(2.0, 1.0 / 12.0) * 12.0f * p.bendDepth;

    for (int o = 0; o < 4; ++o)
    {
        auto& kd = keydata_[(size_t) o];
        if (kd.key == -1)
        {
            continue;
        }
        const float target = (float) kd.key + gtuneSemis;

        // Mod routing selection for this osc (verbatim logic).
        const bool fxTarget = p.fx && (modSingle(p) ? o != 0 : (o == 1 || o == 3));
        const int fxSrc = modSingle(p) ? 0 : (o == 3 ? 2 : 0);
        const bool syncOn = fxTarget && (p.modMode == 1 || p.modMode == 2);
        const bool xmodOn = fxTarget && (p.modMode == 0 || p.modMode == 1);

        bool mgWheel = false;
        float mgWheelGain = 0.0f;
        if (p.modDest == 1) // DEST_PITCH
        {
            mgWheel = true;
            mgWheelGain = p.modDepth * p.modWheel;
        }
        else if (p.modDest == 2) // DEST_VCO
        {
            if (p.fx)
            {
                if (modSingle(p) ? o != 0 : (o == 1 || o == 3))
                {
                    mgWheel = true;
                    mgWheelGain = p.modDepth * p.modFreq * p.modWheel;
                }
            }
            else if (o == 0)
            {
                mgWheel = true;
                mgWheelGain = p.modDepth * p.modWheel;
            }
        }
        bool bendOn = false;
        if (p.bendDest == 1)
        {
            bendOn = true;
        }
        else if (p.bendDest == 2)
        {
            if (!p.fx && o == 0)
            {
                bendOn = true;
            }
            else if (p.fx && modSingle(p) && o != 0)
            {
                bendOn = true;
            }
            // Double+FX: Bristol condition (o==1 && o==3) never
            // fires; preserved verbatim.
        }

        for (int i = 0; i < frames; ++i)
        {
            if (glideSeconds > 0.0 && kd.hasCur && kd.glideStep > 0.0f)
            {
                const float diff = target - kd.curNote;
                if (std::abs(diff) <= kd.glideStep)
                {
                    kd.curNote = target;
                }
                else
                {
                    kd.curNote += diff > 0.0f ? kd.glideStep : -kd.glideStep;
                }
            }
            else
            {
                kd.curNote = target;
            }

            const double freq = 440.0 * std::pow(2.0, ((double) kd.curNote - 69.0) / 12.0);
            const double stepUnits = 1024.0 * freq / sampleRate_;
            double stepMod = kd.detuneStep;
            if (mgWheel)
            {
                stepMod += (double) mg1[i] * mgWheelGain;
            }
            if (bendOn)
            {
                stepMod += bendStep;
            }
            if (xmodOn)
            {
                stepMod += (double) oscBuf[fxSrc][i] * 24.0 * p.xmod;
            }
            if (fxTarget && modEnv(p))
            {
                stepMod += (double) fenv[i] * p.modFreq * 2.0;
            }
            const double ratio = 1.0 + stepMod / stepUnits;
            pitch[i] = (float) (0.5 + ((double) kd.curNote - 69.0) / 120.0 + std::log2(std::max(0.01, ratio)) / 10.0);
        }

        // PWM applied only when waveform knob = 2 (126,22..25).
        static float zeroPwm[1] = {0.0f};
        const float* pwmIn = p.oscWave[o] == 2 ? pwm : zeroPwm;
        // DCO render reads pwmMod per sample; pass a zeroed
        // buffer when PWM is not applied to this osc.
        if (p.oscWave[o] != 2)
        {
            // reuse filtMod scratch as zero PWM (restored below)
            fillZero(filtMod, frames);
            pwmIn = filtMod;
        }
        osc_[(size_t) o].render(pitch, trig, pwmIn, syncOn ? oscBuf[fxSrc] : nullptr, syncOn, oscBuf[o], frames);
    }

    // --- Mixer (arpeggiated in chord mode) + noise -------------
    fillZero(mix, frames);
    if (p.hold && !isUnison(p))
    {
        const int o = std::clamp(arpegstep_, 0, 3);
        addScaledInto(mix, oscBuf[o], p.oscGain[o], frames);
    }
    else
    {
        for (int o = 0; o < 4; ++o)
        {
            addScaledInto(mix, oscBuf[o], p.oscGain[o], frames);
        }
    }
    noise_.render(noiseBuf, frames);
    addInto(mix, noiseBuf, frames);
    // Bristol drives the filter x192; absorbed into port-scale
    // normalization (see header). 0.5 keeps 4-osc unison in range.
    for (int i = 0; i < frames; ++i)
    {
        mix[i] *= 0.5f;
    }

    // --- Filter (mod = adsrbuf + wheel/bend adds, verbatim) ----
    for (int i = 0; i < frames; ++i)
    {
        float m = fenv[i];
        if (p.modDest == 0) // DEST_FLT
        {
            m += mg1[i] * p.modDepth * p.modWheel * 2.0f;
        }
        if (p.bendDest == 0)
        {
            m += ((p.pitchWheel + 1.0f) * 0.5f) * p.bendDepth * 8.0f;
        }
        filtMod[i] = m;
    }
    // Filter pitch reference: first assigned osc key (voice key).
    float refNote = 69.0f;
    for (auto& k : keydata_)
    {
        if (k.key != -1)
        {
            refNote = (float) k.key;
            break;
        }
    }
    fillConst(pitch, 0.5f + (refNote - 69.0f) / 120.0f, frames);
    filter_.render(mix, filtMod, pitch, trig, filt, frames);

    // --- Amp envelope -> amplifier ------------------------------
    ampEnv_.render(gate, aenv, frames);
    amp_.render(filt, aenv, out, frames);

    // Postops: chord voice done -> REON for next chord note.
    if (p.hold && !isUnison(p) && ampEnv_.isDone() && !gate_)
    {
        reon_ = true;
    }
}
