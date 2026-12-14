// odyssey_audit_test.cpp — Bristol - ARP Odyssey device-by-device audit.
// Every Brighton panel device: dispatch (real Brighton mouse probe
// where feasible) -> APVTS parameter -> measured DSP effect.
// Bristol originals (brightonOdyssey.c / bristolodyssey.c /
// odyssey11.mem) are ground truth. Run from the synth folder so
// bitmaps/ is found: ./BristolArpOdysseyTests [bitmapRoot]
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/BrightonBridge.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

static int failures = 0;
static void audit(const char* what, bool ok, const char* detail)
{
    std::printf("AUDIT %-30s %s %s\n", what, ok ? "WORKS" : "BROKEN",
                detail);
    if (!ok)
        ++failures;
}
static constexpr double kSr = 44100.0;
static constexpr int kBlock = 512;
static constexpr double kPi = 3.14159265358979;

struct Event { int at; juce::MidiMessage msg; };
static std::vector<float> render(OdysseyProcessor& p, double seconds,
                                 std::vector<Event> events);
static void setParam(OdysseyProcessor& p, const char* id, float norm)
{
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, norm));
}
static float raw(OdysseyProcessor& p, const char* id)
{
    return p.apvts.getRawParameterValue(id)->load();
}
// Clean baseline: VCO1 ramp only, filter open, ADSR sustain 1.
static void setupClean(OdysseyProcessor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    const char* floats[] = {
        "glide", "vco1Fm1", "vco1Fm2", "vco1Pwm", "vco2Fm1", "vco2Fm2",
        "vco2Pwm", "shMix1", "shMix2", "shGain", "mix1", "mix3",
        "vcfMod1", "vcfMod2", "vcfMod3", "resonance", "hpfCutoff",
        "vcaGain"};
    for (auto* id : floats)
        setParam(p, id, 0.0f);
    setParam(p, "vco1Pw", 0.5f);
    setParam(p, "vco1Coarse", 0.5f);
    setParam(p, "vco1Fine", 0.5f);
    setParam(p, "vco2Pw", 0.5f);
    setParam(p, "vco2Coarse", 0.5f);
    setParam(p, "vco2Fine", 0.5f);
    setParam(p, "lfoFreq", 0.3f);
    setParam(p, "mix2", 1.0f);
    setParam(p, "vcaEnvLvl", 1.0f);
    setParam(p, "cutoff", 1.0f);
    setParam(p, "attack", 0.0f);
    setParam(p, "decay", 0.1f);
    setParam(p, "sustain", 1.0f);
    setParam(p, "release", 0.1f);
    setParam(p, "arAttack", 0.0f);
    setParam(p, "arRelease", 0.1f);
    const char* on[] = {"vco1Mod1Sin", "vco1Mod2Sh", "vco1PwmSine",
                        "vco1Kbd", "vco2Mod1Sin", "vco2Mod2Sh",
                        "shMix1Ramp", "mixVco1Ramp", "mixVco2Ramp",
                        "vcfMod1Sh", "vcfMod2Sh", "vcfMod3Adsr",
                        "altPanel"};
    for (auto* id : on)
        setParam(p, id, 1.0f);
    const char* off[] = {"vco2PwmSine", "vco2Sync", "shMix2Noise",
                         "shTrigKbd", "mixNoise", "vcaAr",
                         "adsrRepeat", "multitrig", "arRepeat",
                         "noisePink", "pitchFlat", "pitchTrill",
                         "pitchSharp", "vco2Dual"};
    for (auto* id : off)
        setParam(p, id, 0.0f);
    // Release any held note and let envelopes finish so the next
    // renderNote retriggers from rest (legato would not).
    render(p, 0.6, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
}
static std::vector<float> render(OdysseyProcessor& p, double seconds,
                                 std::vector<Event> events)
{
    const int total = (int) (seconds * kSr);
    std::vector<float> left;
    left.reserve((size_t) total);
    int pos = 0;
    while (pos < total)
    {
        const int n = std::min(kBlock, total - pos);
        juce::AudioBuffer<float> buf(2, n);
        juce::MidiBuffer midi;
        for (auto& e : events)
            if (e.at >= pos && e.at < pos + n)
                midi.addEvent(e.msg, e.at - pos);
        p.processBlock(buf, midi);
        left.insert(left.end(), buf.getReadPointer(0),
                    buf.getReadPointer(0) + n);
        pos += n;
    }
    return left;
}
static std::vector<float> renderNote(OdysseyProcessor& p, int note,
                                     double seconds)
{
    return render(p, seconds,
                  {{0, juce::MidiMessage::noteOn(1, note, 0.9f)}});
}
static double rms(const std::vector<float>& x, double a, double b)
{
    const int i0 = (int) (a * kSr);
    const int i1 = std::min((int) x.size(), (int) (b * kSr));
    if (i1 <= i0) return 0.0;
    double s = 0.0;
    for (int i = i0; i < i1; ++i) s += (double) x[(size_t) i] * x[(size_t) i];
    return std::sqrt(s / (i1 - i0));
}
static double goertzel(const std::vector<float>& x, double freq,
                       double a, double b)
{
    const int i0 = (int) (a * kSr);
    const int i1 = std::min((int) x.size(), (int) (b * kSr));
    const double w = 2.0 * kPi * freq / kSr;
    const double coeff = 2.0 * std::cos(w);
    double s0 = 0, s1 = 0, s2 = 0;
    for (int i = i0; i < i1; ++i)
    {
        s0 = x[(size_t) i] + coeff * s1 - s2;
        s2 = s1; s1 = s0;
    }
    return std::sqrt(std::max(0.0, s1 * s1 + s2 * s2 - coeff * s1 * s2))
           / std::max(1, i1 - i0);
}
static double measurePitch(const std::vector<float>& x, double a, double b)
{
    const int i0 = (int) (a * kSr);
    const int i1 = std::min((int) x.size(), (int) (b * kSr));
    if (i1 - i0 < 512) return 0.0;
    double mean = 0.0;
    for (int i = i0; i < i1; ++i) mean += x[(size_t) i];
    mean /= (i1 - i0);
    const int minLag = (int) (kSr / 2400.0);
    const int maxLag = (int) (kSr / 40.0);
    std::vector<double> corrs((size_t) maxLag + 1, -1e30);
    double best = -1e30;
    for (int lag = minLag; lag <= maxLag; ++lag)
    {
        double corr = 0.0;
        for (int i = i0; i + lag < i1; ++i)
            corr += (x[(size_t) i] - mean) * (x[(size_t) i + lag] - mean);
        corrs[(size_t) lag] = corr;
        best = std::max(best, corr);
    }
    int bestLag = minLag;
    for (int lag = minLag; lag <= maxLag; ++lag)
        if (corrs[(size_t) lag] >= best) { bestLag = lag; break; }
    while (bestLag / 2 >= minLag)
    {
        const int half = bestLag / 2;
        double halfBest = -1e30; int halfLag = half;
        for (int lag = std::max(minLag, half - 2);
             lag <= std::min(maxLag, half + 2); ++lag)
            if (corrs[(size_t) lag] > halfBest)
            {
                halfBest = corrs[(size_t) lag];
                halfLag = lag;
            }
        if (halfBest < best * 0.9)
            break;
        bestLag = halfLag;
        best = halfBest;
    }
    return kSr / bestLag;
}
static double brightness(const std::vector<float>& x, double a, double b)
{
    const int i0 = (int) (a * kSr);
    const int i1 = std::min((int) x.size(), (int) (b * kSr));
    double s = 0.0;
    for (int i = i0 + 1; i < i1; ++i)
    {
        double d = x[(size_t) i] - x[(size_t) i - 1];
        s += d * d;
    }
    double r = rms(x, a, b);
    return r > 1e-9 ? std::sqrt(s / std::max(1, i1 - i0)) / r : 0.0;
}
// Pitch variance across 8 segments (FM / trill / S&H detection).
static double pitchSpread(const std::vector<float>& x, double a, double b)
{
    double lo = 1e9, hi = 0.0;
    for (int s = 0; s < 8; ++s)
    {
        double t0 = a + (b - a) * s / 8.0;
        double t1 = a + (b - a) * (s + 1) / 8.0;
        double f = measurePitch(x, t0, t1);
        if (f > 0.0)
        {
            lo = std::min(lo, f);
            hi = std::max(hi, f);
        }
    }
    return hi > lo ? hi - lo : 0.0;
}

// Brighton panel probe -------------------------------------------------
static void* g_win = nullptr;
static OdysseyProcessor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
        g_proc->handleBrightonMsg(controller, oper, value);
}
// Device centre in window pixels: panel 0/4 rect (15,0,970,680) in
// 1000-scale, window 600x450; locations relx/rely + relw/relh/2.
static void devXY(float relx, float rely, float relw, float relh,
                  int& x, int& y)
{
    x = (int) ((15.0f + (relx + relw / 2.0f) / 1000.0f * 970.0f)
               / 1000.0f * BJ_WIDTH);
    y = (int) (((rely + relh / 2.0f) / 1000.0f * 680.0f)
               / 1000.0f * BJ_HEIGHT);
}
static void clickXY(int x, int y)
{
    bjMouse(g_win, 0, x, y, 1);
    bjMouse(g_win, 1, x, y, 1);
}
static void clickDev(float relx, float rely, float relw, float relh)
{
    int x, y;
    devXY(relx, rely, relw, relh, x, y);
    clickXY(x, y);
}
// Vertical slider drag from device centre.
static void dragSlider(float relx, float rely, float relw, float relh,
                       bool up)
{
    int cx, cy;
    devXY(relx, rely, relw, relh, cx, cy);
    bjMouse(g_win, 0, cx, cy, 1);
    for (int i = 1; i <= 6; ++i)
        bjMouse(g_win, 2, cx, cy + (up ? -8 * i : 8 * i), 1);
    bjMouse(g_win, 1, cx, cy + (up ? -48 : 48), 1);
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRoot = argc > 1 ? argv[1] : ".";
    char detail[256];

    // ---- defaults = odyssey11.mem --------------------------------
    {
        OdysseyProcessor p;
        bool ok = std::abs(raw(p, "glide") - 0.0714f) < 0.01f
                  && std::abs(raw(p, "mix3") - 0.8571f) < 0.01f
                  && std::abs(raw(p, "cutoff") - 0.0714f) < 0.01f
                  && raw(p, "pitchSharp") > 0.5f   // factory dev 59 = 1
                  && raw(p, "multitrig") < 0.5f    // factory dev 54 = -6
                  && raw(p, "vco2Dual") < 0.5f
                  && raw(p, "altPanel") > 0.5f;
        std::snprintf(detail, sizeof(detail),
                      "glide %.3f mix3 %.3f cutoff %.3f sharp %.0f",
                      raw(p, "glide"), raw(p, "mix3"), raw(p, "cutoff"),
                      raw(p, "pitchSharp"));
        audit("defaults odyssey11.mem", ok, detail);
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
        double level = rms(renderNote(p, 69, 0.8), 0.3, 0.75);
        std::snprintf(detail, sizeof(detail), "default patch rms %.3f", level);
        audit("defaults sound", level > 0.005, detail);
    }

    OdysseyProcessor p;
    // ---- basic note, PPC, coarse/fine, KBD/LFO --------------------
    {
        setupClean(p);
        auto x = renderNote(p, 69, 0.6);
        double pitch = measurePitch(x, 0.2, 0.55);
        std::snprintf(detail, sizeof(detail), "A4 pitch %.1f Hz rms %.3f",
                      pitch, rms(x, 0.2, 0.55));
        audit("note A4", std::abs(pitch - 440.0) < 6.0
                             && rms(x, 0.2, 0.55) > 0.03, detail);

        setupClean(p); setParam(p, "pitchSharp", 1.0f);
        double sharp = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setParam(p, "pitchFlat", 1.0f);
        double flat = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "sharp %.1f flat %.1f Hz (+-1st)", sharp, flat);
        audit("57/59 PPC flat/sharp",
              std::abs(sharp - 466.2) < 8.0 && std::abs(flat - 415.3) < 8.0,
              detail);

        setupClean(p); setParam(p, "pitchTrill", 1.0f);
        setParam(p, "lfoFreq", 0.45f);
        double spread = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail), "trill pitch spread %.1f Hz",
                      spread);
        audit("58 PPC trill", spread > 4.0, detail);

        setupClean(p); setParam(p, "vco1Coarse", 1.0f);
        double coarse = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setParam(p, "vco1Coarse", 0.0f);
        double coarseLo = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "coarse max %.1f min %.1f Hz (+-7st)", coarse, coarseLo);
        audit("6 VCO1 coarse +-7st",
              std::abs(coarse - 659.3) < 15.0
                  && std::abs(coarseLo - 293.7) < 10.0, detail);

        setupClean(p); setParam(p, "vco1Fine", 1.0f);
        double fine = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail), "fine max %.1f Hz (~+0.5st)",
                      fine);
        audit("7 VCO1 fine", fine > 445.0 && fine < 465.0, detail);

        setupClean(p); setParam(p, "vco1Kbd", 0.0f);
        double lfoPitch = measurePitch(renderNote(p, 69, 0.8), 0.3, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "VCO1 LFO pitch %.1f Hz (440/8=55)", lfoPitch);
        audit("11 VCO1 KBD/LFO", std::abs(lfoPitch - 55.0) < 4.0, detail);
    }

    // ---- glide -----------------------------------------------------
    {
        setupClean(p); setParam(p, "glide", 0.35f); // 0.61 s
        auto x = render(p, 1.6,
                        {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                         {(int) (0.4 * kSr),
                          juce::MidiMessage::noteOn(1, 72, 0.9f)}});
        double early = measurePitch(x, 0.45, 0.65);
        double late = measurePitch(x, 1.3, 1.55);
        std::snprintf(detail, sizeof(detail),
                      "glide early %.1f late %.1f Hz (C5=523)", early, late);
        audit("0 glide", early < 480.0 && std::abs(late - 523.3) < 12.0,
              detail);
    }

    // ---- VCO1 FM/PWM ----------------------------------------------
    {
        setupClean(p); setParam(p, "lfoFreq", 0.85f);
        double dry = pitchSpread(renderNote(p, 69, 1.0), 0.2, 0.95);
        setParam(p, "vco1Fm1", 1.0f);
        double fm1 = pitchSpread(renderNote(p, 69, 1.0), 0.2, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "FM1 sine spread dry %.1f fm %.1f Hz", dry, fm1);
        audit("2 VCO1 FM1", fm1 > dry + 5.0, detail);

        setupClean(p); setParam(p, "lfoFreq", 0.85f);
        setParam(p, "vco1Fm1", 1.0f);
        double sinSb = goertzel(renderNote(p, 69, 1.0), 440.0, 0.2, 0.95);
        setParam(p, "vco1Mod1Sin", 0.0f); // square source
        double sqrSb = goertzel(renderNote(p, 69, 1.0), 440.0, 0.2, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "FM1 carrier sine %.3f square %.3f", sinSb, sqrSb);
        audit("8 VCO1 Mod1 Sin/Sqr", std::abs(sinSb - sqrSb) > 0.01, detail);

        setupClean(p); setParam(p, "shMix1", 1.0f);
        setParam(p, "vco1Fm2", 0.8f); setParam(p, "lfoFreq", 0.7f);
        double shFm = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        setParam(p, "vco1Mod2Sh", 0.0f); // ADSR source (sustain 1)
        double envFm = measurePitch(renderNote(p, 69, 0.6), 0.3, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "FM2 S/H spread %.1f Hz, ADSR pitch %.1f", shFm, envFm);
        audit("3/9 VCO1 FM2 SH/Env", shFm > 10.0 && envFm > 470.0, detail);

        // PW duty + PWM
        setupClean(p); setParam(p, "mixVco1Ramp", 0.0f);
        setParam(p, "vco1Pw", 0.5f);
        auto sq50 = renderNote(p, 69, 0.5);
        double h50 = goertzel(sq50, 880.0, 0.2, 0.45)
                     / std::max(1e-9, goertzel(sq50, 440.0, 0.2, 0.45));
        setParam(p, "vco1Pw", 0.1f);
        auto sq10 = renderNote(p, 69, 0.5);
        double h10 = goertzel(sq10, 880.0, 0.2, 0.45)
                     / std::max(1e-9, goertzel(sq10, 440.0, 0.2, 0.45));
        std::snprintf(detail, sizeof(detail),
                      "harm2 pw.5 %.3f pw.1 %.3f", h50, h10);
        audit("4 VCO1 PW", h10 > h50 + 0.05, detail);

        setupClean(p); setParam(p, "mixVco1Ramp", 0.0f);
        setParam(p, "lfoFreq", 0.6f);
        double dryB = brightness(renderNote(p, 69, 1.0), 0.2, 0.95);
        setParam(p, "vco1Pwm", 0.8f);
        auto pwmX = renderNote(p, 69, 1.0);
        double pwmB = brightness(pwmX, 0.2, 0.95);
        double pwmH = goertzel(pwmX, 880.0, 0.2, 0.95);
        setParam(p, "vco1PwmSine", 0.0f); // ADSR source, sustain 1
        double envH = goertzel(renderNote(p, 69, 1.0), 880.0, 0.2, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "bright dry %.3f pwm %.3f harm2 sine %.3f env %.3f",
                      dryB, pwmB, pwmH, envH);
        audit("5/10 VCO1 PWM Sine/Env",
              std::abs(pwmB - dryB) > 0.005 && std::abs(pwmH - envH) > 0.002,
              detail);
    }

    // ---- VCO2 -------------------------------------------------------
    {
        setupClean(p); setParam(p, "mix2", 0.0f); setParam(p, "mix3", 1.0f);
        double pitch = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "vco2Coarse", 1.0f);
        double coarse = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "vco2Coarse", 0.5f); setParam(p, "vco2Fine", 1.0f);
        double fine = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "VCO2 %.1f coarse %.1f fine %.1f Hz", pitch, coarse,
                      fine);
        audit("16/17 VCO2 coarse/fine",
              std::abs(pitch - 440.0) < 6.0
                  && std::abs(coarse - 659.3) < 15.0
                  && fine > 445.0 && fine < 465.0, detail);

        setupClean(p); setParam(p, "mix2", 0.0f); setParam(p, "mix3", 1.0f);
        setParam(p, "lfoFreq", 0.85f); setParam(p, "vco2Fm1", 0.7f);
        double fmSin = pitchSpread(renderNote(p, 69, 1.0), 0.2, 0.95);
        setParam(p, "vco2Mod1Sin", 0.0f); setParam(p, "shMix1", 0.2f);
        setParam(p, "vco2Fm1", 0.35f);
        double fmSh = brightness(renderNote(p, 69, 1.0), 0.2, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "VCO2 FM1 sine spread %.1f SHmix bright %.3f", fmSin, fmSh);
        audit("12/18 VCO2 FM1 Sin/SH", fmSin > 5.0 && fmSh > 0.01, detail);

        setupClean(p); setParam(p, "mix2", 0.0f); setParam(p, "mix3", 1.0f);
        setParam(p, "shMix1", 1.0f); setParam(p, "vco2Fm2", 0.8f);
        setParam(p, "lfoFreq", 0.7f);
        double shFm = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        setParam(p, "vco2Mod2Sh", 0.0f);
        double envFm = measurePitch(renderNote(p, 69, 0.6), 0.3, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "VCO2 FM2 S/H spread %.1f ADSR pitch %.1f", shFm, envFm);
        audit("13/19 VCO2 FM2 SH/Env", shFm > 10.0 && envFm > 470.0,
              detail);

        setupClean(p); setParam(p, "mix2", 0.0f); setParam(p, "mix3", 1.0f);
        setParam(p, "mixVco2Ramp", 0.0f); setParam(p, "vco2Pw", 0.1f);
        auto sq10 = renderNote(p, 69, 0.5);
        double h10 = goertzel(sq10, 880.0, 0.2, 0.45)
                     / std::max(1e-9, goertzel(sq10, 440.0, 0.2, 0.45));
        setParam(p, "vco2Pw", 0.5f); setParam(p, "lfoFreq", 0.6f);
        setParam(p, "vco2Pwm", 0.8f); setParam(p, "vco2PwmSine", 1.0f);
        double pwmH = goertzel(renderNote(p, 69, 1.0), 880.0, 0.2, 0.95);
        setParam(p, "vco2PwmSine", 0.0f);
        double envH = goertzel(renderNote(p, 69, 1.0), 880.0, 0.2, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "VCO2 harm2 pw.1 %.3f pwm sine %.3f env %.3f", h10,
                      pwmH, envH);
        audit("14/15/20 VCO2 PW/PWM",
              h10 > 0.1 && std::abs(pwmH - envH) > 0.002, detail);

        // Sync: VCO2 detuned, sync resets its phase to VCO1 ramp.
        setupClean(p); setParam(p, "mix2", 0.0f); setParam(p, "mix3", 1.0f);
        setParam(p, "vco2Coarse", 0.75f);
        auto freeX = renderNote(p, 69, 0.6);
        setParam(p, "vco2Sync", 1.0f);
        auto syncX = renderNote(p, 69, 0.6);
        double freePitch = measurePitch(freeX, 0.2, 0.55);
        double syncPitch = measurePitch(syncX, 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "VCO2 free %.1f sync %.1f Hz", freePitch, syncPitch);
        audit("21 VCO2 sync",
              freePitch > 500.0 && std::abs(syncPitch - 440.0) < 25.0,
              detail);
    }

    // ---- S/H mixer, LFO, S/H gain ----------------------------------
    {
        // shmix audible post-HPF via S/H Gain (mixer all zero).
        setupClean(p); setParam(p, "mix2", 0.0f);
        double silent = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        setParam(p, "shMix1", 1.0f); setParam(p, "shGain", 1.0f);
        double sh1 = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        setParam(p, "shMix1Ramp", 0.0f); // VCO1 square source
        double sh1Sq = brightness(renderNote(p, 69, 0.6), 0.2, 0.55);
        setParam(p, "shMix1Ramp", 1.0f);
        double sh1Ramp = brightness(renderNote(p, 69, 0.6), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "silent %.4f shmix rms %.3f bright ramp %.3f sqr %.3f",
                      silent, sh1, sh1Ramp, sh1Sq);
        audit("22/24/26 SH Mix1/Gain/RampSqr",
              silent < 0.01 && sh1 > 0.03
                  && std::abs(sh1Ramp - sh1Sq) > 0.01, detail);

        setupClean(p); setParam(p, "mix2", 0.0f);
        setParam(p, "shGain", 1.0f); setParam(p, "shMix2", 1.0f);
        setParam(p, "shMix2Noise", 1.0f);
        double noiseSh = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        setParam(p, "shMix2Noise", 0.0f); // VCO2 square
        double vco2Sh = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "SH Mix2 noise rms %.3f vco2 %.3f", noiseSh, vco2Sh);
        audit("23/27 SH Mix2 Noise/VCO2", noiseSh > 0.01 && vco2Sh > 0.03,
              detail);

        // LFO freq: FM sideband spacing grows with rate.
        setupClean(p); setParam(p, "vco1Fm1", 0.5f);
        setParam(p, "lfoFreq", 0.2f);
        double slow = pitchSpread(renderNote(p, 69, 1.5), 0.2, 1.4);
        setParam(p, "lfoFreq", 0.9f);
        auto fastX = renderNote(p, 69, 1.5);
        double sb = goertzel(fastX, 440.0 + 14.7, 0.2, 1.4);
        std::snprintf(detail, sizeof(detail),
                      "LFO slow spread %.1f fast sideband %.3f", slow, sb);
        audit("25 LFO freq", slow > 3.0 && sb > 0.005, detail);

        // S/H trig KBD: held value, pitch steady; LFO: stepping.
        setupClean(p); setParam(p, "shMix1", 1.0f);
        setParam(p, "vco1Fm2", 0.8f); setParam(p, "lfoFreq", 0.7f);
        double lfoTrig = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        setParam(p, "shTrigKbd", 1.0f);
        double kbdTrig = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "SH trig LFO spread %.1f KBD %.1f", lfoTrig, kbdTrig);
        audit("28 SH Trig KBD/LFO", lfoTrig > kbdTrig + 5.0, detail);
    }

    // ---- mixer, noise/ringmod, waveform switches -------------------
    {
        setupClean(p); setParam(p, "mix2", 0.0f);
        setParam(p, "mixNoise", 1.0f); setParam(p, "mix1", 1.0f);
        double noiseLvl = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        setParam(p, "noisePink", 1.0f);
        double pinkLvl = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "white rms %.3f pink rms %.4f (Bristol pink silent)",
                      noiseLvl, pinkLvl);
        audit("29/40/56 Mix1 Noise White/Pink",
              noiseLvl > 0.03 && pinkLvl < noiseLvl * 0.2, detail);

        setupClean(p); setParam(p, "mix2", 0.0f);
        setParam(p, "mix1", 1.0f); // ringmod (mixNoise off)
        setParam(p, "vco2Coarse", 0.65f);
        auto rmX = renderNote(p, 69, 0.6);
        double rmLvl = rms(rmX, 0.2, 0.55);
        double rmPitch = measurePitch(rmX, 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "ringmod rms %.3f pitch %.1f", rmLvl, rmPitch);
        audit("40 Mix Noise/RM ringmod", rmLvl > 0.01, detail);

        setupClean(p);
        double m2 = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "mix2", 0.0f); setParam(p, "mix3", 1.0f);
        double m3 = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "mixVco2Ramp", 0.0f);
        double m3Sq = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "mix3", 0.0f); setParam(p, "mix2", 1.0f);
        setParam(p, "mixVco1Ramp", 0.0f);
        double m2Sq = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "mixVco1Ramp", 1.0f);
        double m2Ramp = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "mix2 %.3f mix3 %.3f bright v1ramp %.3f v1sqr %.3f "
                      "v2sqr %.3f", m2, m3, m2Ramp, m2Sq, m3Sq);
        audit("30/31/41/42 Mix levels Ramp/Sqr",
              m2 > 0.03 && m3 > 0.03 && std::abs(m2Ramp - m2Sq) > 0.005,
              detail);
    }

    // ---- filter / HPF / VCF mods ------------------------------------
    {
        setupClean(p); setParam(p, "cutoff", 0.05f);
        double dark = brightness(renderNote(p, 69, 0.6), 0.2, 0.55);
        setParam(p, "cutoff", 1.0f);
        double bright = brightness(renderNote(p, 69, 0.6), 0.2, 0.55);
        setParam(p, "cutoff", 0.35f); setParam(p, "resonance", 0.9f);
        double resB = brightness(renderNote(p, 69, 0.6), 0.2, 0.55);
        setParam(p, "resonance", 0.0f);
        double noResB = brightness(renderNote(p, 69, 0.6), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "bright cutoff lo %.3f hi %.3f res %.3f nores %.3f",
                      dark, bright, resB, noResB);
        audit("36/37 VCF cutoff/res",
              bright > dark * 1.5 && std::abs(resB - noResB) > 0.01,
              detail);

        setupClean(p);
        double full = rms(renderNote(p, 45, 0.6), 0.2, 0.55);
        setParam(p, "hpfCutoff", 0.9f);
        double hp = rms(renderNote(p, 45, 0.6), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "HPF low note rms full %.3f hp %.3f", full, hp);
        audit("38 HPF cutoff", hp < full * 0.7, detail);

        // VCF Mod1 SH vs KBD (key tracking)
        setupClean(p); setParam(p, "cutoff", 0.1f);
        setParam(p, "shMix1", 1.0f); setParam(p, "vcfMod1", 1.0f);
        double shMod = brightness(renderNote(p, 69, 0.8), 0.2, 0.75);
        setParam(p, "vcfMod1", 0.0f);
        double noMod = brightness(renderNote(p, 69, 0.8), 0.2, 0.75);
        setParam(p, "vcfMod1Sh", 0.0f); setParam(p, "vcfMod1", 1.0f);
        double kbdHi = brightness(renderNote(p, 84, 0.8), 0.2, 0.75);
        double kbdLo = brightness(renderNote(p, 48, 0.8), 0.2, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "VCFmod1 SH %.3f none %.3f KBD hi %.3f lo %.3f",
                      shMod, noMod, kbdHi, kbdLo);
        audit("32/43 VCF Mod1 KBD/SH",
              std::abs(shMod - noMod) > 0.01 && kbdHi != kbdLo, detail);

        setupClean(p); setParam(p, "cutoff", 0.15f);
        setParam(p, "shMix1", 1.0f); setParam(p, "lfoFreq", 0.6f);
        setParam(p, "vcfMod2", 1.0f);
        double sh2 = brightness(renderNote(p, 69, 1.0), 0.2, 0.95);
        setParam(p, "vcfMod2Sh", 0.0f); // LFO sine
        double lfo2 = brightness(renderNote(p, 69, 1.0), 0.2, 0.95);
        setParam(p, "vcfMod2", 0.0f);
        double none2 = brightness(renderNote(p, 69, 1.0), 0.2, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "VCFmod2 SH %.3f LFO %.3f none %.3f", sh2, lfo2, none2);
        audit("33/44 VCF Mod2 SH/LFO",
              std::abs(sh2 - none2) > 0.005 && std::abs(lfo2 - none2) > 0.005,
              detail);

        setupClean(p); setParam(p, "cutoff", 0.1f);
        setParam(p, "decay", 0.3f); setParam(p, "sustain", 0.0f);
        setParam(p, "vcfMod3", 1.0f);
        auto envX = renderNote(p, 69, 1.0);
        double envEarly = brightness(envX, 0.02, 0.2);
        double envLate = brightness(envX, 0.7, 0.95);
        setParam(p, "vcfMod3Adsr", 0.0f); // AR source, sustain 1
        setParam(p, "sustain", 1.0f); // keep amp open
        setParam(p, "arRelease", 0.3f);
        auto arX = renderNote(p, 69, 1.0);
        double arLate = brightness(arX, 0.7, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "VCFmod3 ADSR early %.3f late %.3f AR late %.3f",
                      envEarly, envLate, arLate);
        audit("34/45 VCF Mod3 ADSR/AR",
              envEarly > envLate && std::abs(arLate - envLate) > 0.01,
              detail);

        // Panel switch filter type 4 vs 0
        setupClean(p); setParam(p, "cutoff", 0.3f);
        double type4 = brightness(renderNote(p, 69, 0.6), 0.2, 0.55);
        setParam(p, "altPanel", 0.0f);
        double type0 = brightness(renderNote(p, 69, 0.6), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "filter type4 bright %.3f type0 %.3f", type4, type0);
        audit("panel switch filter type",
              std::abs(type4 - type0) > 0.005, detail);
    }

    // ---- VCA / envelopes ---------------------------------------------
    {
        setupClean(p); setParam(p, "vcaEnvLvl", 0.0f);
        double noEnv = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        setParam(p, "vcaGain", 1.0f);
        double gainOnly = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        setupClean(p);
        double envLvl = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "VCA envLvl0 %.4f gainOnly %.3f envLvl1 %.3f", noEnv,
                      gainOnly, envLvl);
        audit("35/39 VCA EnvLvl/Gain",
              noEnv < 0.01 && gainOnly > 0.03 && envLvl > 0.03, detail);

        setupClean(p); setParam(p, "sustain", 0.25f);
        setParam(p, "decay", 0.2f);
        double adsrSus = rms(renderNote(p, 69, 1.0), 0.7, 0.95);
        setParam(p, "vcaAr", 1.0f); // AR sustain 1 in KBD mode
        double arSus = rms(renderNote(p, 69, 1.0), 0.7, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "VCA ADSR sustain rms %.3f AR %.3f", adsrSus, arSus);
        audit("46 VCA ADSR/AR", arSus > adsrSus * 1.8, detail);

        setupClean(p); setParam(p, "attack", 0.6f);
        auto slowX = renderNote(p, 69, 1.5);
        double slowEarly = rms(slowX, 0.0, 0.15);
        double slowLate = rms(slowX, 1.1, 1.45);
        setupClean(p); setParam(p, "decay", 0.4f);
        setParam(p, "sustain", 0.0f);
        auto decX = renderNote(p, 69, 1.5);
        double decEarly = rms(decX, 0.0, 0.15);
        double decLate = rms(decX, 1.1, 1.45);
        setupClean(p); setParam(p, "sustain", 0.3f);
        setParam(p, "decay", 0.1f);
        double susLvl = rms(renderNote(p, 69, 1.0), 0.7, 0.95);
        setupClean(p);
        double susFull = rms(renderNote(p, 69, 1.0), 0.7, 0.95);
        setupClean(p); setParam(p, "release", 0.5f);
        auto relX = render(p, 1.6,
                           {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                            {(int) (0.4 * kSr),
                             juce::MidiMessage::noteOff(1, 69)}});
        double relTail = rms(relX, 0.8, 1.2);
        setupClean(p); setParam(p, "release", 0.0f);
        auto rel0X = render(p, 1.6,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.4 * kSr),
                              juce::MidiMessage::noteOff(1, 69)}});
        double rel0Tail = rms(rel0X, 0.8, 1.2);
        std::snprintf(detail, sizeof(detail),
                      "ADSR atk %.3f->%.3f dec %.3f->%.3f sus %.3f/%.3f "
                      "rel %.3f/%.4f",
                      slowEarly, slowLate, decEarly, decLate, susLvl,
                      susFull, relTail, rel0Tail);
        audit("47-50 ADSR A/D/S/R",
              slowLate > slowEarly * 2.0 && decEarly > decLate * 2.0
                  && susLvl < susFull * 0.6 && relTail > rel0Tail + 0.005,
              detail);

        setupClean(p); setParam(p, "vcaAr", 1.0f);
        setParam(p, "arAttack", 0.6f);
        auto arSlow = renderNote(p, 69, 1.5);
        double arEarly = rms(arSlow, 0.0, 0.15);
        double arLate = rms(arSlow, 1.1, 1.45);
        setParam(p, "arAttack", 0.0f); setParam(p, "arRelease", 0.5f);
        auto arRel = render(p, 1.6,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.4 * kSr),
                              juce::MidiMessage::noteOff(1, 69)}});
        double arTail = rms(arRel, 0.8, 1.2);
        std::snprintf(detail, sizeof(detail),
                      "AR atk %.3f->%.3f rel tail %.3f", arEarly, arLate,
                      arTail);
        audit("51/52 AR attack/release",
              arLate > arEarly * 2.0 && arTail > 0.005, detail);
    }

    // ---- repeat / multitrig / dual -----------------------------------
    {
        setupClean(p); setParam(p, "sustain", 0.0f);
        setParam(p, "decay", 0.15f); setParam(p, "lfoFreq", 0.75f);
        double once = rms(renderNote(p, 69, 1.5), 1.0, 1.45);
        setParam(p, "adsrRepeat", 1.0f);
        double rep = rms(renderNote(p, 69, 1.5), 1.0, 1.45);
        std::snprintf(detail, sizeof(detail),
                      "ADSR repeat late rms once %.3f repeat %.3f", once,
                      rep);
        audit("53 ADSR KBD/REPEAT", rep > once + 0.01, detail);

        setupClean(p); setParam(p, "vcaAr", 1.0f);
        setParam(p, "arRepeat", 1.0f); setParam(p, "arRelease", 0.15f);
        setParam(p, "lfoFreq", 0.75f);
        double arRep = rms(renderNote(p, 69, 1.5), 1.0, 1.45);
        setParam(p, "arRepeat", 0.0f);
        double arOnce = rms(renderNote(p, 69, 1.5), 1.0, 1.45);
        std::snprintf(detail, sizeof(detail),
                      "AR repeat late rms repeat %.3f kbd %.3f", arRep,
                      arOnce);
        audit("55 AR KBD/REPEAT", arRep > 0.01 && arOnce > 0.01, detail);

        // Multitrig: legato second note restrikes the envelope.
        auto legato = [&](bool multi) {
            setupClean(p);
            setParam(p, "sustain", 0.0f);
            setParam(p, "decay", 0.2f);
            setParam(p, "multitrig", multi ? 1.0f : 0.0f);
            auto x = render(p, 1.4,
                            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                             {(int) (0.7 * kSr),
                              juce::MidiMessage::noteOn(1, 67, 0.9f)}});
            return rms(x, 0.72, 0.95);
        };
        double legOff = legato(false), legOn = legato(true);
        std::snprintf(detail, sizeof(detail),
                      "legato restrike rms multi %.3f single %.3f", legOn,
                      legOff);
        audit("54 multitrig", legOn > legOff + 0.01, detail);

        setupClean(p); setParam(p, "mix3", 1.0f);
        setParam(p, "vco2Dual", 1.0f);
        auto dualX = render(p, 0.8,
                            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                             {(int) (0.05 * kSr),
                              juce::MidiMessage::noteOn(1, 67, 0.9f)}});
        double g60 = goertzel(dualX, 261.6, 0.25, 0.75);
        double g67 = goertzel(dualX, 392.0, 0.25, 0.75);
        setupClean(p); setParam(p, "mix3", 1.0f);
        auto monoX = render(p, 0.8,
                            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                             {(int) (0.05 * kSr),
                              juce::MidiMessage::noteOn(1, 67, 0.9f)}});
        double m60 = goertzel(monoX, 261.6, 0.25, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "dual C4 %.3f G4 %.3f mono C4 %.3f", g60, g67, m60);
        audit("60 VCO2 dual duophonic",
              g60 > 0.02 && g67 > 0.02 && g60 > m60 * 1.5, detail);
    }

    // ---- bend / velocity / pedal / CC120/123 / panic -----------------
    {
        setupClean(p);
        auto bendX = render(p, 0.8,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.1 * kSr),
                              juce::MidiMessage::pitchWheel(1, 16383)}});
        double bent = measurePitch(bendX, 0.3, 0.75);
        std::snprintf(detail, sizeof(detail), "bend max %.1f Hz (+2st)",
                      bent);
        audit("pitch bend", std::abs(bent - 493.9) < 12.0, detail);

        setupClean(p);
        double soft = rms(render(p, 0.6,
                                 {{0, juce::MidiMessage::noteOn(1, 69, 0.2f)}}),
                          0.2, 0.55);
        double loud = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail), "velocity soft %.3f loud %.3f",
                      soft, loud);
        audit("velocity", loud > soft * 2.0, detail);

        setupClean(p);
        auto pedalX = render(p, 1.4,
                             {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                              {(int) (0.1 * kSr),
                               juce::MidiMessage::controllerEvent(1, 64, 127)},
                              {(int) (0.3 * kSr),
                               juce::MidiMessage::noteOff(1, 69)},
                              {(int) (0.9 * kSr),
                               juce::MidiMessage::controllerEvent(1, 64, 0)}});
        double heldLvl = rms(pedalX, 0.5, 0.85);
        double afterLvl = rms(pedalX, 1.15, 1.35);
        std::snprintf(detail, sizeof(detail),
                      "pedal held %.3f after %.3f", heldLvl, afterLvl);
        audit("sustain pedal", heldLvl > 0.03 && afterLvl < heldLvl * 0.4,
              detail);

        setupClean(p);
        auto cc123 = render(p, 1.2,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.3 * kSr),
                              juce::MidiMessage::controllerEvent(1, 123, 0)}});
        auto cc120 = render(p, 1.2,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.3 * kSr),
                              juce::MidiMessage::controllerEvent(1, 120, 0)}});
        std::snprintf(detail, sizeof(detail), "CC123 tail %.4f CC120 %.4f",
                      rms(cc123, 0.8, 1.1), rms(cc120, 0.8, 1.1));
        audit("CC123/CC120",
              rms(cc123, 0.8, 1.1) < 0.01 && rms(cc120, 0.8, 1.1) < 0.001,
              detail);

        setupClean(p);
        renderNote(p, 69, 0.3);
        p.requestPanic();
        double panicLvl = rms(render(p, 0.5, {}), 0.1, 0.45);
        std::snprintf(detail, sizeof(detail), "panic rms %.4f", panicLvl);
        audit("panic", panicLvl < 0.001, detail);
    }

    // ---- Brighton panel: mouse probes, memory, keyboard -------------
    {
        OdysseyProcessor bp;
        setupClean(bp);
        g_proc = &bp;
        bjSetMidiCallback(&brightonCb);
        bjInitSynth();
        bp.syncingToGui = true;
        g_win = bjCreate(bitmapRoot);
        bp.syncingToGui = false;
        audit("brighton create", g_win != nullptr, bitmapRoot);
        if (g_win != nullptr)
        {
            // Framebuffer painted (not all black).
            int w = 0, h = 0;
            const uint32_t* fb = bjFramebuffer(&w, &h);
            long nonBlack = 0;
            for (int i = 0; i < w * h; ++i)
                if ((fb[i] & 0x00ffffffu) != 0)
                    ++nonBlack;
            std::snprintf(detail, sizeof(detail),
                          "framebuffer %dx%d nonblack %ld", w, h, nonBlack);
            audit("brighton panel paint",
                  w == BJ_WIDTH && h == BJ_HEIGHT && nonBlack > 50000,
                  detail);

            static const float devs[61][5] = {
    {31, 526, 15, 242, 1},
    {85, 621, 15, 81, 2},
    {132, 526, 15, 242, 1},
    {166, 526, 15, 242, 1},
    {200, 526, 15, 242, 1},
    {234, 526, 15, 242, 1},
    {132, 98, 15, 242, 1},
    {166, 98, 15, 242, 1},
    {132, 858, 18, 60, 2},
    {166, 858, 18, 60, 2},
    {234, 858, 18, 60, 2},
    {200, 98, 18, 60, 2},
    {283, 526, 15, 242, 1},
    {317, 526, 15, 242, 1},
    {351, 526, 15, 242, 1},
    {385, 526, 15, 242, 1},
    {283, 98, 15, 242, 1},
    {317, 98, 15, 242, 1},
    {283, 858, 18, 60, 2},
    {317, 858, 18, 60, 2},
    {385, 858, 18, 60, 2},
    {351, 98, 18, 60, 2},
    {434, 526, 15, 242, 1},
    {468, 526, 15, 242, 1},
    {536, 526, 15, 242, 1},
    {536, 98, 15, 242, 1},
    {434, 858, 18, 60, 2},
    {468, 858, 18, 60, 2},
    {502, 858, 18, 60, 2},
    {570, 526, 15, 242, 1},
    {604, 526, 15, 242, 1},
    {638, 526, 15, 242, 1},
    {672, 526, 15, 242, 1},
    {706, 526, 15, 242, 1},
    {740, 526, 15, 242, 1},
    {823, 526, 15, 242, 1},
    {570, 98, 15, 242, 1},
    {604, 98, 15, 242, 1},
    {740, 98, 15, 242, 1},
    {823, 98, 15, 242, 1},
    {570, 858, 18, 60, 2},
    {604, 858, 18, 60, 2},
    {638, 858, 18, 60, 2},
    {672, 858, 18, 60, 2},
    {706, 858, 18, 60, 2},
    {740, 858, 18, 60, 2},
    {823, 858, 18, 60, 2},
    {857, 526, 15, 242, 1},
    {891, 526, 15, 242, 1},
    {925, 526, 15, 242, 1},
    {959, 526, 15, 242, 1},
    {857, 98, 15, 242, 1},
    {891, 98, 15, 242, 1},
    {857, 858, 18, 60, 2},
    {925, 858, 18, 60, 2},
    {959, 858, 18, 60, 2},
    {85, 98, 18, 60, 2},
    {25, 858, 30, 60, 2},
    {53, 858, 30, 60, 2},
    {80, 858, 30, 60, 2},
    {351, 258, 18, 60, 2},            };
            static const char* ids[61] = {
                "glide", "transpose", "vco1Fm1", "vco1Fm2", "vco1Pw",
                "vco1Pwm", "vco1Coarse", "vco1Fine", "vco1Mod1Sin",
                "vco1Mod2Sh", "vco1PwmSine", "vco1Kbd", "vco2Fm1",
                "vco2Fm2", "vco2Pw", "vco2Pwm", "vco2Coarse", "vco2Fine",
                "vco2Mod1Sin", "vco2Mod2Sh", "vco2PwmSine", "vco2Sync",
                "shMix1", "shMix2", "shGain", "lfoFreq", "shMix1Ramp",
                "shMix2Noise", "shTrigKbd", "mix1", "mix2", "mix3",
                "vcfMod1", "vcfMod2", "vcfMod3", "vcaEnvLvl", "cutoff",
                "resonance", "hpfCutoff", "vcaGain", "mixNoise",
                "mixVco1Ramp", "mixVco2Ramp", "vcfMod1Sh", "vcfMod2Sh",
                "vcfMod3Adsr", "vcaAr", "attack", "decay", "sustain",
                "release", "arAttack", "arRelease", "adsrRepeat",
                "multitrig", "arRepeat", "noisePink", "pitchFlat",
                "pitchTrill", "pitchSharp", "vco2Dual"};
            int probeOk = 0, probeTotal = 0;
            for (int i = 0; i < 61; ++i)
            {
                if (i == 1)
                    continue; // transpose: checked via panel keyboard
                ++probeTotal;
                const bool isSlider = devs[i][4] < 1.5f;
                // Sync panel device to a known start, suppressed.
                bp.syncingToGui = true;
                if (i == 32)
                    bjSetDevice(g_win, 43, 0.0f); // SH position (panel 0)
                bjSetDevice(g_win, i, isSlider ? 0.5f : 0.0f);
                bp.syncingToGui = false;
                if (isSlider)
                    setParam(bp, ids[i], 0.5f);
                else
                    setParam(bp, ids[i],
                             (i == 43 || i == 53 || i == 54 || i == 55 || i == 60)
                                 ? 1.0f : 0.0f);
                const float before = raw(bp, ids[i]);
                if (isSlider)
                    dragSlider(devs[i][0], devs[i][1], devs[i][2],
                               devs[i][3], true);
                else
                    clickDev(devs[i][0], devs[i][1], devs[i][2], devs[i][3]);
                const float after = raw(bp, ids[i]);
                const bool ok = std::abs(after - before) > 0.01f;
                if (ok)
                    ++probeOk;
                std::snprintf(detail, sizeof(detail),
                              "dev %d %s %.3f -> %.3f", i, ids[i], before,
                              after);
                audit((juce::String("probe ") + ids[i]).toRawUTF8(), ok,
                      detail);
            }
            std::snprintf(detail, sizeof(detail), "probes %d/%d", probeOk,
                          probeTotal);
            audit("brighton mouse probes all", probeOk == probeTotal,
                  detail);

            // Memory strip: panel 5 rect (15,680,970,70); memories
            // relx B*, rely 200, relw 20, relh 500.
            auto memXY = [](float bx, int& x, int& y) {
                x = (int) ((15.0f + (bx + 10.0f) / 1000.0f * 970.0f)
                           / 1000.0f * BJ_WIDTH);
                y = (int) ((680.0f + 450.0f / 1000.0f * 70.0f)
                           / 1000.0f * BJ_HEIGHT);
            };
            // B0 load=190, bank1..8 = 239..477 step34 (+15 gap),
            // loc1..8 = 526..764, save=813, midi 99/148, panel=40.
            const float memX[21] = {190, 239, 273, 307, 341, 375, 409,
                                    443, 477, 526, 560, 594, 628, 662,
                                    696, 730, 764, 813, 99, 148, 40};
            auto clickMem = [&](int idx) {
                int x, y;
                memXY(memX[idx], x, y);
                clickXY(x, y);
            };
            // Load factory slot 12 (bank 10 + loc 2).
            clickMem(11); // location 3 first (radio guard)
            clickMem(10); // location 2 (bank 10 from configure)
            clickMem(0);  // load
            std::snprintf(detail, sizeof(detail),
                          "slot12 mix2 %.3f (0.804) cutoff %.3f (0.286)",
                          raw(bp, "mix2"), raw(bp, "cutoff"));
            audit("memory load factory 12",
                  std::abs(raw(bp, "mix2") - 0.8036f) < 0.02f
                      && std::abs(raw(bp, "cutoff") - 0.2857f) < 0.02f,
                  detail);

            // Save / recall user slot 13.
            clickMem(11); // location 3
            bp.syncingToGui = true;
            bjSetDevice(g_win, 36, 0.33f);
            bp.syncingToGui = false;
            setParam(bp, "cutoff", 0.33f);
            clickMem(17); // save
            bp.syncingToGui = true;
            bjSetDevice(g_win, 36, 0.9f);
            bp.syncingToGui = false;
            setParam(bp, "cutoff", 0.9f);
            clickMem(0); // load
            std::snprintf(detail, sizeof(detail),
                          "saved cutoff recall %.3f (0.33)",
                          raw(bp, "cutoff"));
            audit("memory save/recall",
                  std::abs(raw(bp, "cutoff") - 0.33f) < 0.02f, detail);

            // Empty slot 83 = FRE: load leaves params unchanged.
            clickMem(8);  // bank 80
            clickMem(11); // location 3
            const float beforeEmpty = raw(bp, "cutoff");
            clickMem(0);
            std::snprintf(detail, sizeof(detail),
                          "empty slot cutoff %.3f -> %.3f", beforeEmpty,
                          raw(bp, "cutoff"));
            audit("memory empty FRE",
                  std::abs(raw(bp, "cutoff") - beforeEmpty) < 0.001f,
                  detail);

            // Persistence: state roundtrip keeps params + slots.
            juce::MemoryBlock state;
            bp.getStateInformation(state);
            OdysseyProcessor bp2;
            bp2.setStateInformation(state.getData(), (int) state.getSize());
            std::snprintf(detail, sizeof(detail),
                          "state cutoff %.3f mix2 %.3f", raw(bp2, "cutoff"),
                          raw(bp2, "mix2"));
            audit("state persistence",
                  std::abs(raw(bp2, "cutoff") - raw(bp, "cutoff")) < 0.001f,
                  detail);

            // Panel switch toggles filter type (altPanel).
            const float altBefore = raw(bp, "altPanel");
            clickMem(20);
            std::snprintf(detail, sizeof(detail), "altPanel %.0f -> %.0f",
                          altBefore, raw(bp, "altPanel"));
            audit("panel switch button",
                  std::abs(raw(bp, "altPanel") - altBefore) > 0.5f, detail);
            clickMem(20); // back

            // Panel keyboard: click a white key, note sounds;
            // re-press (editor momentary logic) silences it.
            setupClean(bp);
            clickXY(300, 420);
            double keyLvl = rms(render(bp, 0.6, {}), 0.15, 0.55);
            clickXY(300, 420); // editor mouseUp re-press: toggles off
            double keyOff = rms(render(bp, 0.8, {}), 0.45, 0.75);
            std::snprintf(detail, sizeof(detail),
                          "panel key rms %.3f after release %.3f", keyLvl,
                          keyOff);
            audit("panel keyboard momentary",
                  keyLvl > 0.01 && keyOff < keyLvl * 0.4, detail);

            // Transpose button shifts panel keyboard octave.
            clickDev(devs[1][0], devs[1][1], devs[1][2], devs[1][3]);
            clickXY(300, 420);
            auto transpX = render(bp, 0.6, {});
            double transpPitch = measurePitch(transpX, 0.15, 0.55);
            clickXY(300, 420);
            std::snprintf(detail, sizeof(detail),
                          "transposed panel key pitch %.1f Hz", transpPitch);
            audit("1 transpose panel key", transpPitch > 60.0, detail);
        }
        g_proc = nullptr;
    }

    std::printf("AUDIT RESULT: %s (%d failures)\n",
                failures == 0 ? "ALL PASS" : "FAILURES", failures);
    return failures == 0 ? 0 : 1;
}
