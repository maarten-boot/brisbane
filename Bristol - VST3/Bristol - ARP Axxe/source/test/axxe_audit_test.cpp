// axxe_audit_test.cpp — Bristol - ARP Axxe device-by-device audit.
// Every Brighton panel device: dispatch (real Brighton mouse probe)
// -> APVTS parameter -> measured DSP effect. Bristol originals
// (brightonAxxe.c / bristolaxxe.c / axxe11.mem) are ground truth.
// Run from the synth folder so bitmaps/ is found:
// ./BristolArpAxxeTests [bitmapRoot]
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
static std::vector<float> render(AxxeProcessor& p, double seconds,
                                 std::vector<Event> events);
static void setParam(AxxeProcessor& p, const char* id, float norm)
{
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, norm));
}
static float raw(AxxeProcessor& p, const char* id)
{
    return p.apvts.getRawParameterValue(id)->load();
}
// Clean baseline: ramp only, filter open, ADSR sustain 1.
static void setupClean(AxxeProcessor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    const char* floats[] = {
        "glide", "vcoSineMod", "vcoSquareMod", "vcoShMod", "vcoAdsrMod",
        "vcoPwmLfo", "vcoPwmAdsr", "mixNoise", "mixPulse", "resonance",
        "kbdTrack", "vcfSine", "vcfAdsr", "vcaGain"};
    for (auto* id : floats)
        setParam(p, id, 0.0f);
    setParam(p, "vcoPw", 0.5f);
    setParam(p, "lfoFreq", 0.3f);
    setParam(p, "mixRamp", 1.0f);
    setParam(p, "cutoff", 1.0f);
    setParam(p, "vcaAdsr", 1.0f);
    setParam(p, "attack", 0.0f);
    setParam(p, "decay", 0.1f);
    setParam(p, "sustain", 1.0f);
    setParam(p, "release", 0.1f);
    const char* off[] = {"noisePink", "multitrig", "lfoAutoRepeat",
                         "pitchFlat", "pitchTrill", "pitchSharp"};
    for (auto* id : off)
        setParam(p, id, 0.0f);
    // Release any held note and let envelopes finish so the next
    // renderNote retriggers from rest (legato would not).
    render(p, 0.6, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
}
static std::vector<float> render(AxxeProcessor& p, double seconds,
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
static std::vector<float> renderNote(AxxeProcessor& p, int note,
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
static AxxeProcessor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
        g_proc->handleBrightonMsg(controller, oper, value);
}
// Device centre in window pixels: panel 0 rect (15,0,970,700) in
// 1000-scale, window 600x350; locations relx/rely + relw/relh/2.
static void devXY(float relx, float rely, float relw, float relh,
                  int& x, int& y)
{
    x = (int) ((15.0f + (relx + relw / 2.0f) / 1000.0f * 970.0f)
               / 1000.0f * BJ_WIDTH);
    y = (int) (((rely + relh / 2.0f) / 1000.0f * 700.0f)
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

    // ---- defaults = axxe11.mem -----------------------------------
    {
        AxxeProcessor p;
        bool ok = std::abs(raw(p, "glide") - 0.0f) < 0.01f
                  && std::abs(raw(p, "mixPulse") - 0.8364f) < 0.01f
                  && std::abs(raw(p, "cutoff") - 0.0f) < 0.01f
                  && std::abs(raw(p, "vcfAdsr") - 1.0f) < 0.01f
                  && raw(p, "multitrig") > 0.5f     // factory dev 25 = 1
                  && raw(p, "lfoAutoRepeat") < 0.5f  // factory dev 26 = 1
                  && raw(p, "pitchSharp") < 0.5f;
        std::snprintf(detail, sizeof(detail),
                      "mixPulse %.3f cutoff %.3f vcfAdsr %.3f multi %.0f",
                      raw(p, "mixPulse"), raw(p, "cutoff"),
                      raw(p, "vcfAdsr"), raw(p, "multitrig"));
        audit("defaults axxe11.mem", ok, detail);
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
        double level = rms(renderNote(p, 69, 0.8), 0.3, 0.75);
        std::snprintf(detail, sizeof(detail), "default patch rms %.3f", level);
        audit("defaults sound", level > 0.005, detail);
    }

    AxxeProcessor p;
    // ---- basic note, PPC -------------------------------------------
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
                      "sharp %.1f flat %.1f Hz (+-2st)", sharp, flat);
        audit("27/29 PPC flat/sharp",
              std::abs(sharp - 493.9) < 10.0 && std::abs(flat - 392.0) < 10.0,
              detail);

        setupClean(p); setParam(p, "pitchTrill", 1.0f);
        setParam(p, "lfoFreq", 0.45f);
        double spread = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail), "trill pitch spread %.1f Hz",
                      spread);
        audit("28 PPC trill", spread > 4.0, detail);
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

    // ---- VCO FM ------------------------------------------------------
    {
        setupClean(p); setParam(p, "lfoFreq", 0.85f);
        double dry = pitchSpread(renderNote(p, 69, 1.0), 0.2, 0.95);
        setParam(p, "vcoSineMod", 1.0f);
        double fmSin = pitchSpread(renderNote(p, 69, 1.0), 0.2, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "FM sine spread dry %.1f fm %.1f Hz", dry, fmSin);
        audit("2 VCO LFO Sine Mod", fmSin > dry + 5.0, detail);

        setupClean(p); setParam(p, "lfoFreq", 0.5f);
        setParam(p, "vcoSquareMod", 1.0f);
        double fmSqr = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "FM square spread %.1f Hz", fmSqr);
        audit("3 VCO LFO Square Mod", fmSqr > 8.0, detail);

        setupClean(p); setParam(p, "lfoFreq", 0.7f);
        setParam(p, "vcoShMod", 1.0f);
        double fmSh = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "FM S/H spread %.1f Hz", fmSh);
        audit("4 VCO S/H Mod", fmSh > 5.0, detail);

        setupClean(p); setParam(p, "vcoAdsrMod", 0.5f);
        double envPitch = measurePitch(renderNote(p, 69, 0.6), 0.3, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "FM ADSR sustain pitch %.1f Hz", envPitch);
        audit("5 VCO ADSR Mod", envPitch > 550.0, detail);
    }

    // ---- PW / PWM ------------------------------------------------------
    {
        setupClean(p); setParam(p, "mixRamp", 0.0f);
        setParam(p, "mixPulse", 1.0f); setParam(p, "vcoPw", 0.5f);
        auto sq50 = renderNote(p, 69, 0.5);
        double h50 = goertzel(sq50, 880.0, 0.2, 0.45)
                     / std::max(1e-9, goertzel(sq50, 440.0, 0.2, 0.45));
        setParam(p, "vcoPw", 0.1f);
        auto sq10 = renderNote(p, 69, 0.5);
        double h10 = goertzel(sq10, 880.0, 0.2, 0.45)
                     / std::max(1e-9, goertzel(sq10, 440.0, 0.2, 0.45));
        std::snprintf(detail, sizeof(detail),
                      "harm2 pw.5 %.3f pw.1 %.3f", h50, h10);
        audit("6 VCO PW", h10 > h50 + 0.05, detail);

        setupClean(p); setParam(p, "mixRamp", 0.0f);
        setParam(p, "mixPulse", 1.0f); setParam(p, "lfoFreq", 0.6f);
        double dryB = brightness(renderNote(p, 69, 1.0), 0.2, 0.95);
        setParam(p, "vcoPwmLfo", 0.8f);
        double pwmB = brightness(renderNote(p, 69, 1.0), 0.2, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "bright dry %.3f pwmLfo %.3f", dryB, pwmB);
        audit("7 VCO PWM LFO", std::abs(pwmB - dryB) > 0.005, detail);

        setupClean(p); setParam(p, "mixRamp", 0.0f);
        setParam(p, "mixPulse", 1.0f);
        double dryH = goertzel(renderNote(p, 69, 0.6), 880.0, 0.2, 0.55);
        setParam(p, "vcoPwmAdsr", 0.25f); // sustain 1: width offset to ~52% duty
        double envH = goertzel(renderNote(p, 69, 0.6), 880.0, 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "harm2 dry %.3f pwmAdsr %.3f", dryH, envH);
        audit("8 VCO PWM ADSR", std::abs(envH - dryH) > 0.01, detail);
    }

    // ---- LFO freq ------------------------------------------------------
    {
        setupClean(p); setParam(p, "vcoSineMod", 0.5f);
        setParam(p, "lfoFreq", 0.2f);
        double slow = pitchSpread(renderNote(p, 69, 1.5), 0.2, 1.4);
        setParam(p, "lfoFreq", 0.9f);
        auto fastX = renderNote(p, 69, 1.5);
        double sb = goertzel(fastX, 440.0 + 14.7, 0.2, 1.4);
        std::snprintf(detail, sizeof(detail),
                      "LFO slow spread %.1f fast sideband %.3f", slow, sb);
        audit("9 LFO Freq", slow > 3.0 && sb > 0.005, detail);
    }

    // ---- mixer / noise -------------------------------------------------
    {
        setupClean(p); setParam(p, "mixRamp", 0.0f);
        double silent = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        setParam(p, "mixNoise", 1.0f);
        double noiseLvl = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        setParam(p, "noisePink", 1.0f);
        double pinkLvl = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "silent %.4f white rms %.3f pink rms %.4f "
                      "(Bristol pink silent)", silent, noiseLvl, pinkLvl);
        audit("10/24 Mix Noise Pink/White",
              silent < 0.01 && noiseLvl > 0.03
                  && pinkLvl < noiseLvl * 0.2, detail);

        setupClean(p);
        double rampLvl = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "mixRamp", 0.0f); setParam(p, "mixPulse", 1.0f);
        double pulseLvl = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        double pulseB = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "mixPulse", 0.0f); setParam(p, "mixRamp", 1.0f);
        double rampB = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "ramp rms %.3f pulse rms %.3f bright ramp %.3f "
                      "pulse %.3f", rampLvl, pulseLvl, rampB, pulseB);
        audit("11/12 Mix Ramp/Pulse",
              rampLvl > 0.03 && pulseLvl > 0.03
                  && std::abs(rampB - pulseB) > 0.005, detail);
    }

    // ---- filter ---------------------------------------------------------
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
        audit("13/14 VCF cutoff/res",
              bright > dark * 1.5 && std::abs(resB - noResB) > 0.01,
              detail);

        setupClean(p); setParam(p, "cutoff", 0.1f);
        setParam(p, "kbdTrack", 1.0f);
        double kbdHi = brightness(renderNote(p, 84, 0.8), 0.2, 0.75);
        double kbdLo = brightness(renderNote(p, 48, 0.8), 0.2, 0.75);
        setParam(p, "kbdTrack", 0.0f);
        double noKbdHi = brightness(renderNote(p, 84, 0.8), 0.2, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "KBD hi %.3f lo %.3f noKBD hi %.3f",
                      kbdHi, kbdLo, noKbdHi);
        audit("15 VCF KBD",
              std::abs(kbdHi - noKbdHi) > 0.01 && kbdHi != kbdLo, detail);

        setupClean(p); setParam(p, "cutoff", 0.15f);
        setParam(p, "lfoFreq", 0.6f); setParam(p, "vcfSine", 1.0f);
        double sineMod = brightness(renderNote(p, 69, 1.0), 0.2, 0.95);
        setParam(p, "vcfSine", 0.0f);
        double noMod = brightness(renderNote(p, 69, 1.0), 0.2, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "VCF sine mod bright %.3f none %.3f", sineMod, noMod);
        audit("16 VCF LFO Sine", std::abs(sineMod - noMod) > 0.005, detail);

        setupClean(p); setParam(p, "cutoff", 0.1f);
        setParam(p, "decay", 0.3f); setParam(p, "sustain", 0.0f);
        setParam(p, "vcaGain", 1.0f); setParam(p, "vcaAdsr", 0.0f);
        setParam(p, "vcfAdsr", 1.0f);
        auto envX = renderNote(p, 69, 1.0);
        double envEarly = brightness(envX, 0.02, 0.2);
        double envLate = brightness(envX, 0.7, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "VCF ADSR early %.3f late %.3f", envEarly, envLate);
        audit("17 VCF ADSR", envEarly > envLate + 0.01, detail);
    }

    // ---- VCA / ADSR -------------------------------------------------------
    {
        setupClean(p); setParam(p, "vcaAdsr", 0.0f);
        double noEnv = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        setParam(p, "vcaGain", 1.0f);
        double gainOnly = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        setupClean(p);
        double envLvl = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "VCA none %.4f gainOnly %.3f adsrOnly %.3f", noEnv,
                      gainOnly, envLvl);
        audit("18/19 VCA Gain/ADSR",
              noEnv < 0.01 && gainOnly > 0.03 && envLvl > 0.03, detail);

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
        double relPitch = measurePitch(relX, 0.5, 0.9);
        setupClean(p); setParam(p, "release", 0.0f);
        auto rel0X = render(p, 1.6,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.4 * kSr),
                              juce::MidiMessage::noteOff(1, 69)}});
        double rel0Tail = rms(rel0X, 0.8, 1.2);
        std::snprintf(detail, sizeof(detail),
                      "ADSR atk %.3f->%.3f dec %.3f->%.3f sus %.3f/%.3f "
                      "rel %.3f/%.4f relPitch %.1f",
                      slowEarly, slowLate, decEarly, decLate, susLvl,
                      susFull, relTail, rel0Tail, relPitch);
        audit("20-23 ADSR A/D/S/R",
              slowLate > slowEarly * 2.0 && decEarly > decLate * 2.0
                  && susLvl < susFull * 0.6 && relTail > rel0Tail + 0.005
                  && std::abs(relPitch - 440.0) < 15.0, detail);
    }

    // ---- multitrig / auto repeat / note priority --------------------------
    {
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
        audit("25 multitrig (LFO S/M)", legOn > legOff + 0.01, detail);

        setupClean(p); setParam(p, "sustain", 0.0f);
        setParam(p, "decay", 0.15f); setParam(p, "lfoFreq", 0.9f);
        double once = rms(renderNote(p, 69, 1.5), 1.0, 1.45);
        setParam(p, "lfoAutoRepeat", 1.0f);
        double rep = rms(renderNote(p, 69, 1.5), 1.0, 1.45);
        std::snprintf(detail, sizeof(detail),
                      "auto repeat late rms once %.3f repeat %.3f", once,
                      rep);
        audit("26 LFO Trig auto repeat", rep > once + 0.01, detail);

        // Last-note priority + return to held note.
        setupClean(p);
        auto prioX = render(p, 1.2,
                            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                             {(int) (0.3 * kSr),
                              juce::MidiMessage::noteOn(1, 67, 0.9f)},
                             {(int) (0.7 * kSr),
                              juce::MidiMessage::noteOff(1, 67)}});
        double lastPitch = measurePitch(prioX, 0.4, 0.65);
        double backPitch = measurePitch(prioX, 0.85, 1.15);
        std::snprintf(detail, sizeof(detail),
                      "last %.1f Hz back %.1f Hz (G4/C4)", lastPitch,
                      backPitch);
        audit("note priority",
              std::abs(lastPitch - 392.0) < 10.0
                  && std::abs(backPitch - 261.6) < 8.0, detail);
    }

    // ---- bend / velocity / pedal / CC120/123 / panic ----------------------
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

    // ---- Brighton panel: mouse probes, memory, keyboard -------------------
    {
        AxxeProcessor bp;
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

            // locations table (brightonAxxe.c): relx, rely, relw, relh,
            // type (1 slider, 2 button). Sliders rely 500, 12x300.
            static const float devs[30][5] = {
                {126, 500, 12, 300, 1}, // 0 glide
                {158, 605, 15, 90, 2},  // 1 transpose
                {190, 500, 12, 300, 1}, // 2
                {222, 500, 12, 300, 1}, // 3
                {254, 500, 12, 300, 1}, // 4
                {286, 500, 12, 300, 1}, // 5
                {330, 500, 12, 300, 1}, // 6
                {362, 500, 12, 300, 1}, // 7
                {394, 500, 12, 300, 1}, // 8
                {438, 500, 12, 300, 1}, // 9
                {482, 500, 12, 300, 1}, // 10
                {514, 500, 12, 300, 1}, // 11
                {546, 500, 12, 300, 1}, // 12
                {590, 500, 12, 300, 1}, // 13
                {622, 500, 12, 300, 1}, // 14
                {666, 500, 12, 300, 1}, // 15
                {698, 500, 12, 300, 1}, // 16
                {730, 500, 12, 300, 1}, // 17
                {774, 500, 12, 300, 1}, // 18
                {806, 500, 12, 300, 1}, // 19
                {850, 500, 12, 300, 1}, // 20
                {882, 500, 12, 300, 1}, // 21
                {914, 500, 12, 300, 1}, // 22
                {946, 500, 12, 300, 1}, // 23
                {158, 220, 14, 100, 2}, // 24 pink/white
                {914, 220, 14, 100, 2}, // 25 LFO S/M
                {850, 220, 14, 100, 2}, // 26 LFO Trig
                {25, 575, 30, 80, 2},   // 27 flat
                {53, 575, 30, 80, 2},   // 28 trill
                {80, 575, 30, 80, 2},   // 29 sharp
            };
            static const char* ids[30] = {
                "glide", "transpose", "vcoSineMod", "vcoSquareMod",
                "vcoShMod", "vcoAdsrMod", "vcoPw", "vcoPwmLfo",
                "vcoPwmAdsr", "lfoFreq", "mixNoise", "mixRamp",
                "mixPulse", "cutoff", "resonance", "kbdTrack",
                "vcfSine", "vcfAdsr", "vcaGain", "vcaAdsr", "attack",
                "decay", "sustain", "release", "noisePink", "multitrig",
                "lfoAutoRepeat", "pitchFlat", "pitchTrill", "pitchSharp"};
            int probeOk = 0, probeTotal = 0;
            for (int i = 0; i < 30; ++i)
            {
                if (i == 1)
                    continue; // transpose: checked via panel keyboard
                ++probeTotal;
                const bool isSlider = devs[i][4] < 1.5f;
                bp.syncingToGui = true;
                bjSetDevice(g_win, i, isSlider ? 0.5f : 0.0f);
                bp.syncingToGui = false;
                if (isSlider)
                    setParam(bp, ids[i], 0.5f);
                else
                    setParam(bp, ids[i], i == 26 ? 1.0f : 0.0f);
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

            // Memory strip devices 30..49 (panel coords rely 900,
            // 20x60): load B0=170, bank1..8 B1..B8, loc1..8
            // B9..B16, save B17=790, MIDI B18=34 / B19=102.
            const float memX[20] = {170, 218, 252, 286, 320, 354, 388,
                                    422, 456, 504, 538, 572, 606, 640,
                                    674, 708, 742, 790, 34, 102};
            auto clickMem = [&](int idx) {
                clickDev(memX[idx], 900, 20, 60);
            };
            // Load factory slot 12 (bank 10 from configure + loc 2).
            clickMem(11); // location 3 first (radio guard)
            clickMem(10); // location 2
            clickMem(0);  // load
            std::snprintf(detail, sizeof(detail),
                          "slot12 mixPulse %.3f (1.000) glide %.3f (0.055)",
                          raw(bp, "mixPulse"), raw(bp, "glide"));
            audit("memory load factory 12",
                  std::abs(raw(bp, "mixPulse") - 1.0f) < 0.02f
                      && std::abs(raw(bp, "glide") - 0.0545f) < 0.02f,
                  detail);

            // Save / recall user slot 13.
            clickMem(11); // location 3
            bp.syncingToGui = true;
            bjSetDevice(g_win, 13, 0.33f);
            bp.syncingToGui = false;
            setParam(bp, "cutoff", 0.33f);
            clickMem(17); // save
            bp.syncingToGui = true;
            bjSetDevice(g_win, 13, 0.9f);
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
            AxxeProcessor bp2;
            bp2.setStateInformation(state.getData(), (int) state.getSize());
            std::snprintf(detail, sizeof(detail),
                          "state cutoff %.3f mixPulse %.3f",
                          raw(bp2, "cutoff"), raw(bp2, "mixPulse"));
            audit("state persistence",
                  std::abs(raw(bp2, "cutoff") - raw(bp, "cutoff")) < 0.001f,
                  detail);

            // Panel keyboard: click a white key, note sounds;
            // re-press (editor momentary logic) silences it.
            // Keyboard panel (120,700,800,300): x 72..552, y 245..350.
            setupClean(bp);
            clickXY(300, 320);
            auto keyX = render(bp, 0.6, {});
            double keyLvl = rms(keyX, 0.15, 0.55);
            double keyPitch = measurePitch(keyX, 0.15, 0.55);
            clickXY(300, 320); // editor mouseUp re-press: toggles off
            double keyOff = rms(render(bp, 0.8, {}), 0.45, 0.75);
            std::snprintf(detail, sizeof(detail),
                          "panel key rms %.3f pitch %.1f after release %.3f",
                          keyLvl, keyPitch, keyOff);
            audit("panel keyboard momentary",
                  keyLvl > 0.01 && keyOff < keyLvl * 0.4, detail);

            // Transpose button shifts panel keyboard octave.
            clickDev(devs[1][0], devs[1][1], devs[1][2], devs[1][3]);
            clickXY(300, 320);
            auto transpX = render(bp, 0.6, {});
            double transpPitch = measurePitch(transpX, 0.15, 0.55);
            clickXY(300, 320);
            double ratio = keyPitch > 0.0 ? transpPitch / keyPitch : 0.0;
            std::snprintf(detail, sizeof(detail),
                          "panel key %.1f -> transposed %.1f Hz ratio %.2f",
                          keyPitch, transpPitch, ratio);
            audit("1 transpose panel key",
                  ratio > 1.8 || (ratio > 0.4 && ratio < 0.55), detail);
        }
        g_proc = nullptr;
    }

    std::printf("AUDIT RESULT: %s (%d failures)\n",
                failures == 0 ? "ALL PASS" : "FAILURES", failures);
    return failures == 0 ? 0 : 1;
}
