/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// ms20_voice.cpp — see ms20_voice.h for the original-vs-finished
// split. Per-sample render; patch signals use the previous
// sample's output values (one-sample delay, as in the AKS port),
// so feedback patches are stable and order-independent.

#include "ms20_voice.h"
#include <algorithm>
#include <cmath>

namespace {
float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}
float clamp01(float v)
{
    return clampf(v, 0.0f, 1.0f);
}

// polyBLEP correction for saw/square/pulse edges.
double blep(double phase, double dt)
{
    if (phase < dt)
    {
        double t = phase / dt;
        return t + t - t * t - 1.0;
    }
    if (phase > 1.0 - dt)
    {
        double t = (phase - 1.0) / dt;
        return t * t + t + t + 1.0;
    }
    return 0.0;
}
float sawWave(double ph, double dt)
{
    return (float) (2.0 * ph - 1.0 - blep(ph, dt));
}
float pulseWave(double ph, double dt, double width)
{
    double v = ph < width ? 1.0 : -1.0;
    v += blep(ph, dt);
    double ph2 = ph - width;
    if (ph2 < 0.0)
    {
        ph2 += 1.0;
    }
    v -= blep(ph2, dt);
    return (float) v;
}
float triWave(double ph)
{
    return (float) (ph < 0.5 ? 4.0 * ph - 1.0 : 3.0 - 4.0 * ph);
}
// Bristol envelope.c time laws, as exponential coefficients.
float attackCoeff(float a, double sr)
{
    // ~10*a^2 seconds to peak (gainTable rate law).
    double t = 0.0005 + 10.0 * (double) a * a;
    return (float) (1.0 - std::exp(-3.0 / (t * sr)));
}
float decayCoeff(float d, double sr)
{
    // cgain /= 13^(1/(2+d^3*sr*10)) per sample.
    double t = 0.001 + 10.0 * (double) d * d * d;
    return (float) (1.0 - std::exp(-3.0 / (t * sr)));
}
} // namespace

void Ms20Voice::setSampleRate(double sr)
{
    sampleRate_ = sr > 0.0 ? sr : 44100.0;
}

void Ms20Voice::update(const Params& p)
{
    params_ = p;
    inSource_.fill(-1);
    for (int o = 0; o < kOutputs; ++o)
    {
        int in = (int) std::lround(p.d[(size_t) (40 + o)]);
        if (in < 1 || in > kInputs)
        {
            in = 0;
        }
        link_[(size_t) o] = in;
        if (in > 0)
        {
            inSource_[(size_t) in] = o;
        }
    }
}

void Ms20Voice::resetEnvelopes()
{
    eg1_ = Env{};
    eg2_ = Env{};
    hpf_ = Svf{};
    lpf_ = Svf{};
}

bool Ms20Voice::envelopeDone() const
{
    return eg2_.stage == 0 && eg1_.stage == 0;
}

void Ms20Voice::render(const float* gate, const float* trigger, const float* pitch, const float* extIn, int frames,
                       float* out)
{
    const auto& d = params_.d;
    auto dev = [&](int i) { return d[(size_t) i]; };
    const double sr = sampleRate_;

    // Patch input accessor (previous sample's output values).
    auto inSig = [&](int inputOp, bool& patched) -> float {
        int src = (inputOp >= 1 && inputOp <= kInputs) ? inSource_[(size_t) inputOp] : -1;
        patched = src >= 0;
        return patched ? prevOut_[(size_t) src] : 0.0f;
    };

    for (int i = 0; i < frames; ++i)
    {
        bool pTotal, pFreq2, pExt, pHpfCv, pLpfCv, pVcaGain, pEg1Ctl, pEg2Trig, pKbdCv, pKbdTrig, pVcoCv, pShClock,
            pShIn, pVcaIn, pAuxTrig, pAuxCv, pEspIn;
        float sTotal = inSig(1, pTotal);      // 61 TOTAL
        float sFreq2 = inSig(2, pFreq2);      // 62 VCO2 FREQ
        float sExt = inSig(3, pExt);          // 63 EXT IN
        float sHpfCv = inSig(4, pHpfCv);      // 64 HPF CUTOFF
        float sLpfCv = inSig(5, pLpfCv);      // 65 LPF CUTOFF
        float sVcaGain = inSig(6, pVcaGain);  // 66 VCA GAIN
        float sEg1Ctl = inSig(7, pEg1Ctl);    // 67 EG1 CTRL IN
        float sEg2Trig = inSig(8, pEg2Trig);  // 68 EG2 TRIG IN
        float sKbdCv = inSig(9, pKbdCv);      // 69 KBD CV IN
        float sKbdTrig = inSig(10, pKbdTrig); // 70 KBD TRIG IN
        float sVcoCv = inSig(11, pVcoCv);     // 71 VCO1+2 CV IN
        float sShClock = inSig(12, pShClock); // 72 S&H CLOCK
        float sShIn = inSig(13, pShIn);       // 73 S&H IN
        float sVcaIn = inSig(14, pVcaIn);     // 74 VCA IN
        float sAuxTrig = inSig(15, pAuxTrig); // 75 AUX TRIG IN
        float sAuxCv = inSig(16, pAuxCv);     // 76 AUX CV IN
        float sEspIn = inSig(17, pEspIn);     // 77 ESP SIG IN

        // ---- MG (Bristol lfo.c rate law) ----
        float mgRate = clamp01(dev(21));
        double mgHz = 0.1 + (double) mgRate * mgRate * mgRate * 20.0;
        mgPhase_ += mgHz / sr;
        if (mgPhase_ >= 1.0)
        {
            mgPhase_ -= 1.0;
        }
        float mgShapeKnob = clamp01(dev(20));
        float mgTri = triWave(mgPhase_);
        float mgPulse = mgPhase_ < (0.5 - 0.45 * mgShapeKnob) ? 1.0f : -1.0f;
        // Waveform knob morphs shaped output triangle -> pulse.
        float mg = mgTri * (1.0f - mgShapeKnob) + mgPulse * mgShapeKnob;

        // ---- Gates / envelopes ----
        bool keyGate = gate[i] > 0.5f;
        bool trig = trigger[i] > 0.5f;
        bool baseGate = pKbdTrig ? (sKbdTrig > 0.5f) : keyGate;
        if (pAuxTrig && sAuxTrig > 0.5f)
        {
            baseGate = true;
        }
        bool eg1Gate = pEg1Ctl ? (sEg1Ctl > 0.5f) : baseGate;
        bool eg2Gate = pEg2Trig ? (sEg2Trig > 0.5f) : baseGate;

        auto runEg1 = [&]() {
            Env& e = eg1_;
            if (eg1Gate && !e.gate)
            {
                e.stage = 1;
                e.timer = dev(22) * dev(22) * 2.0; // delay, s
                if (e.timer <= 0.0)
                {
                    e.stage = 2;
                }
            }
            if (!eg1Gate && e.gate && e.stage != 0 && e.stage != 6)
            {
                e.stage = 6;
            }
            e.gate = eg1Gate;
            switch (e.stage)
            {
                case 1:
                    e.timer -= 1.0 / sr;
                    if (e.timer <= 0.0)
                    {
                        e.stage = 2;
                    }
                    break;
                case 2:
                    e.level += (1.0f - e.level) * attackCoeff(dev(23), sr);
                    if (e.level > 0.999f)
                    {
                        e.level = 1.0f;
                        e.stage = 4;
                    }
                    break;
                case 4: // decay to zero even while held (EG1 = DAD)
                    e.level += (0.0f - e.level) * decayCoeff(dev(24), sr);
                    if (e.level < 0.0005f)
                    {
                        e.level = 0.0f;
                        e.stage = 0;
                    }
                    break;
                case 6: // release = decay time knob
                    e.level += (0.0f - e.level) * decayCoeff(dev(24), sr);
                    if (e.level < 0.0005f)
                    {
                        e.level = 0.0f;
                        e.stage = 0;
                    }
                    break;
                default:
                    break;
            }
            return e.level;
        };
        auto runEg2 = [&]() {
            Env& e = eg2_;
            if (eg2Gate && !e.gate)
            {
                e.stage = 2;
            }
            if (!eg2Gate && e.gate && e.stage != 0 && e.stage != 6)
            {
                e.stage = 6;
            }
            e.gate = eg2Gate;
            switch (e.stage)
            {
                case 2:
                    e.level += (1.0f - e.level) * attackCoeff(dev(26), sr);
                    if (e.level > 0.999f)
                    {
                        e.level = 1.0f;
                        e.stage = 3;
                        e.timer = dev(25) * dev(25) * 2.0; // hold, s
                    }
                    break;
                case 3:
                    e.timer -= 1.0 / sr;
                    if (e.timer <= 0.0)
                    {
                        e.stage = 4;
                    }
                    break;
                case 4:
                    e.level += (clamp01(dev(28)) - e.level) * decayCoeff(dev(27), sr);
                    if (std::abs(e.level - clamp01(dev(28))) < 0.001f)
                    {
                        e.stage = 5;
                    }
                    break;
                case 5:
                    e.level = clamp01(dev(28));
                    break;
                case 6:
                    e.level += (0.0f - e.level) * decayCoeff(dev(29), sr);
                    if (e.level < 0.0005f)
                    {
                        e.level = 0.0f;
                        e.stage = 0;
                    }
                    break;
                default:
                    break;
            }
            return e.level;
        };
        float eg1 = runEg1();
        float eg2 = runEg2();
        (void) trig;

        // ---- Pitch ----
        double note = (pitch[i] - 0.5) * 120.0 + 69.0;
        if (pKbdCv)
        {
            note = 69.0 + 12.0 * clampf(sKbdCv, -4.0f, 4.0f);
        }
        float fmSrc = pTotal ? sTotal : mg;
        double fmOct = 0.5 * (clamp01(dev(10)) * fmSrc + clamp01(dev(11)) * eg1) + 0.1 * params_.modWheel * mg;
        double tuneSt = (clamp01(dev(7)) - 0.5) * 2.0;
        double cvOct = (pVcoCv ? clampf(sVcoCv, -4.0f, 4.0f) : 0.0) + (pAuxCv ? clampf(sAuxCv, -4.0f, 4.0f) : 0.0);
        auto noteToHz = [&](double n) { return 440.0 * std::pow(2.0, (n - 69.0) / 12.0); };
        int scale1 = (int) std::lround(clampf(dev(2), 0.0f, 3.0f));
        int scale2 = (int) std::lround(clampf(dev(6), 0.0f, 3.0f));
        double hz1 = noteToHz(note + tuneSt + (scale1 - 2) * 12.0) * std::pow(2.0, fmOct + cvOct);
        double pitch2St = (clamp01(dev(5)) - 0.5) * 24.0;
        double hz2 = noteToHz(note + tuneSt + pitch2St + (scale2 - 2) * 12.0) *
                     std::pow(2.0, fmOct + cvOct + (pFreq2 ? clampf(sFreq2, -4.0f, 4.0f) : 0.0));
        hz1 = clampf((float) hz1, 0.01f, 20000.0f);
        hz2 = clampf((float) hz2, 0.01f, 20000.0f);
        double dt1 = hz1 / sr, dt2 = hz2 / sr;
        phase1_ += dt1;
        if (phase1_ >= 1.0)
        {
            phase1_ -= std::floor(phase1_);
        }
        phase2_ += dt2;
        if (phase2_ >= 1.0)
        {
            phase2_ -= std::floor(phase2_);
        }

        float pw = 0.05f + 0.9f * clamp01(dev(1));
        float vco1 = 0.0f, vco2 = 0.0f;
        int wave1 = (int) std::lround(clampf(dev(0), 0.0f, 3.0f));
        int wave2 = (int) std::lround(clampf(dev(4), 0.0f, 3.0f));
        switch (wave1)
        {
            case 0:
                vco1 = triWave(phase1_);
                break;
            case 1:
                vco1 = sawWave(phase1_, dt1);
                break;
            case 2:
                vco1 = pulseWave(phase1_, dt1, pw);
                break;
            default:
            { // PWM: width swept by MG
                double w = clampf(pw + 0.4f * mg, 0.05f, 0.95f);
                vco1 = pulseWave(phase1_, dt1, w);
                break;
            }
        }
        float vco2Saw = sawWave(phase2_, dt2);
        switch (wave2)
        {
            case 0:
                vco2 = vco1 * vco2Saw;
                break; // ring mod
            case 1:
                vco2 = vco2Saw;
                break;
            case 2:
                vco2 = pulseWave(phase2_, dt2, 0.5);
                break;
            default:
                vco2 = pulseWave(phase2_, dt2, 0.15);
                break;
        }

        // ---- Noise (Bristol noise.c generator) ----
        noiseX1_ ^= noiseX2_;
        int32_t nx = (int32_t) noiseX2_;
        noiseX2_ += noiseX1_;
        float white = (float) nx / 2147483648.0f;
        pinkState_ += (white - pinkState_) * 0.08f;
        float pink = clampf(pinkState_ * 3.0f, -1.0f, 1.0f);

        // ---- S&H ----
        float shIn = pShIn ? sShIn : white;
        float shClock = pShClock ? sShClock : mgPulse;
        if (shClock > 0.5f && shClockPrev_ <= 0.5f)
        {
            shValue_ = shIn;
        }
        shClockPrev_ = shClock;

        // ---- ESP ----
        float espSrc = pEspIn ? sEspIn : (extIn ? extIn[i] : 0.0f);
        float espAmp = espSrc * clamp01(dev(30)) * 4.0f;
        float lowHz = 30.0f * std::pow(2.0f, clamp01(dev(31)) * 8.0f);
        float highHz = 60.0f * std::pow(2.0f, clamp01(dev(32)) * 8.0f);
        float aLow = clampf((float) (2.0 * 3.14159265 * lowHz / sr), 0.0f, 1.0f);
        float aHigh = clampf((float) (2.0 * 3.14159265 * highHz / sr), 0.0f, 1.0f);
        espHp_ += (espAmp - espHp_) * aLow;
        float espBpIn = espAmp - espHp_;
        espLp_ += (espBpIn - espLp_) * aHigh;
        float espBp = espLp_;
        // Envelope follower (finished follower.c): attack/release.
        float target = std::abs(espBp);
        float envCoeff = target > espEnv_ ? 0.01f : 0.0005f;
        espEnv_ += (target - espEnv_) * envCoeff;
        // F-V converter: zero crossings of the bandpass output.
        espSinceCross_ += 1.0;
        if ((espPrev_ <= 0.0f && espBp > 0.0f) || (espPrev_ >= 0.0f && espBp < 0.0f))
        {
            if (espSinceCross_ > 4.0 && espEnv_ > 0.02f)
            {
                double f = sr / (2.0 * espSinceCross_);
                double cv = std::log2(clampf((float) f, 20.0f, 8000.0f) / 440.0) + (clamp01(dev(33)) - 0.5) * 2.0;
                espCv_ += (clampf((float) cv, -4.0f, 4.0f) - espCv_) * 0.3f;
            }
            espSinceCross_ = 0.0;
        }
        espPrev_ = espBp;
        float espTrig = espEnv_ > clamp01(dev(34)) * 2.5f ? 1.0f : 0.0f;

        // ---- Mixer -> HPF -> LPF -> VCA ----
        float mix = vco1 * clamp01(dev(8)) + vco2 * clamp01(dev(9)) + (pExt ? sExt : 0.0f);
        mix *= 0.7f;

        // Bristol filter.c Chamberlain SVF operator in its
        // stable TPT (trapezoidal) form: the Chamberlain
        // recurrence explodes above ~6 kHz cutoff, the TPT
        // form is the same 2-pole SVF and stays stable to
        // Nyquist with Peak resonance (documented completion).
        auto svf = [&](Svf& s, float in, float fcKnob, float peak, float modOct, bool highpass) {
            double fc = 30.0 * std::pow(2.0, 9.0 * clamp01(fcKnob) + modOct);
            fc = clampf((float) fc, 10.0f, 18000.0f);
            double g = std::tan(3.14159265 * fc / sr);
            double k = 2.0 - 1.95 * clamp01(peak); // peak -> resonance
            float drive = std::tanh(in * 1.5f);
            double a1 = 1.0 / (1.0 + g * (g + k));
            double v3 = drive - s.low;
            double v1 = a1 * s.band + a1 * g * v3;
            double v2 = s.low + g * v1;
            s.band = clampf((float) (2.0 * v1 - s.band), -4.0f, 4.0f);
            s.low = clampf((float) (2.0 * v2 - s.low), -4.0f, 4.0f);
            float high = (float) (drive - k * v1 - v2);
            return highpass ? high : (float) v2;
        };
        float hpfMod = 3.0f * (clamp01(dev(14)) * mg + clamp01(dev(15)) * eg2) +
                       (pHpfCv ? 3.0f * clampf(sHpfCv, -2.0f, 2.0f) : 0.0f);
        float lpfMod = 3.0f * (clamp01(dev(18)) * mg + clamp01(dev(19)) * eg2) +
                       (pLpfCv ? 3.0f * clampf(sLpfCv, -2.0f, 2.0f) : 0.0f);
        float hpOut = svf(hpf_, mix, dev(12), dev(13), hpfMod, true);
        float lpOut = svf(lpf_, hpOut, dev(16), dev(17), lpfMod, false);

        float vcaIn = pVcaIn ? sVcaIn : lpOut;
        float vcaGain = eg2 + (pVcaGain ? clampf(sVcaGain, -1.0f, 2.0f) : 0.0f);
        vcaGain = clampf(vcaGain, 0.0f, 2.0f);
        float vcaOut = vcaIn * vcaGain * params_.velocity;
        float audio = clampf(vcaOut * clamp01(dev(35)) * 1.4f, -2.0f, 2.0f);
        out[i] = audio;

        // ---- Patch outputs (for next sample / audit) ----
        lastOut_[0] = mg;                             // 40 MG OUT shaped
        lastOut_[1] = mgPulse;                        // 41 MG OUT pulse
        lastOut_[2] = eg1;                            // 42 ENV1 OUT
        lastOut_[3] = 1.0f - eg1;                     // 43 ENV1 REV OUT
        lastOut_[4] = 1.0f - eg2;                     // 44 ENV2 REV OUT
        lastOut_[5] = (float) ((note - 69.0) / 12.0); // 45 KBD CV OUT
        lastOut_[6] = baseGate ? 1.0f : 0.0f;         // 46 KBD TRIG OUT
        lastOut_[7] = shValue_;                       // 47 S&H OUT
        lastOut_[8] = vcaOut;                         // 48 VCA OUT
        lastOut_[9] = pink;                           // 49 PINK
        lastOut_[10] = white;                         // 50 WHITE
        lastOut_[11] = clampf(espAmp, -2.0f, 2.0f);   // 51 ESP OUT
        lastOut_[12] = clampf(espBp, -2.0f, 2.0f);    // 52 BANDPASS OUT
        lastOut_[13] = espCv_;                        // 53 ESP CV OUT
        lastOut_[14] = clampf(espEnv_, 0.0f, 2.0f);   // 54 ENV OUT
        lastOut_[15] = espTrig;                       // 55 ESP TRIG OUT
        prevOut_ = lastOut_;
    }
}
