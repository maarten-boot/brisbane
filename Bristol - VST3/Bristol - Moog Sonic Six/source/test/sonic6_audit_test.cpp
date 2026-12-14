// sonic6_audit_test.cpp — Bristol - Moog Sonic Six audit.
// Every Brighton panel device: dispatch (real Brighton mouse
// probe) -> APVTS parameter -> measured DSP effect. Bristol
// originals (brightonSonic6.c / bristolsonic6.c /
// sonic616.mem startup slot) are ground truth. Run from the synth folder
// so bitmaps/ is found:
//   ./BristolMoogSonicSixTests [bitmapRoot]
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/BrightonBridge.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

static int failures = 0;
static int checks = 0;
static void audit(const char* what, bool ok, const char* detail)
{
    ++checks;
    std::printf("AUDIT %-42s %s %s\n", what, ok ? "WORKS" : "BROKEN",
                detail);
    if (!ok)
        ++failures;
}
static constexpr double kSr = 44100.0;
static constexpr int kBlock = 512;
static constexpr double kPi = 3.14159265358979;
static char buf[256];

struct Event { int at; juce::MidiMessage msg; };
static std::vector<float> renderStereo(Sonic6Processor& p, double seconds,
                                       std::vector<Event> events, int ch)
{
    const int total = (int) (seconds * kSr);
    std::vector<float> out;
    out.reserve((size_t) total);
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
        out.insert(out.end(), buf.getReadPointer(ch),
                   buf.getReadPointer(ch) + n);
        pos += n;
    }
    return out;
}
static std::vector<float> render(Sonic6Processor& p, double seconds,
                                 std::vector<Event> events)
{
    return renderStereo(p, seconds, events, 0);
}
static std::vector<float> renderNote(Sonic6Processor& p, int note,
                                     double seconds, float vel = 0.9f)
{
    return render(p, seconds,
                  {{0, juce::MidiMessage::noteOn(1, note, vel)}});
}
static std::pair<std::vector<float>, std::vector<float>>
renderBoth(Sonic6Processor& p, double seconds, std::vector<Event> events)
{
    const int total = (int) (seconds * kSr);
    std::vector<float> outL, outR;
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
        outL.insert(outL.end(), buf.getReadPointer(0),
                    buf.getReadPointer(0) + n);
        outR.insert(outR.end(), buf.getReadPointer(1),
                    buf.getReadPointer(1) + n);
        pos += n;
    }
    return {outL, outR};
}
static void setDevRaw(Sonic6Processor& p, int i, float raw)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(param->convertTo0to1(raw));
}
static float rawDev(Sonic6Processor& p, int i)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    return p.apvts.getRawParameterValue(id)->load();
}
// Clean baseline: OscA ramp -> filter (open) -> ADSR sustain,
// volume 1, no glide, global centre, FX wet 0 (reverb dry/2).
static void setNamed(Sonic6Processor& p, const char* id, float raw)
{
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(param->convertTo0to1(raw));
}
static float rawNamed(Sonic6Processor& p, const char* id)
{
    return p.apvts.getRawParameterValue(id)->load();
}
static void setupClean(Sonic6Processor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    for (int i = 0; i < 60; ++i)
        setDevRaw(p, i, 0.0f);
    setNamed(p, "glide", 0.0f);
    setNamed(p, "volume", 1.0f);
    setNamed(p, "global", 0.5f);
    setDevRaw(p, 3, 2.0f);    // LFO X dest master
    setDevRaw(p, 6, 2.0f);    // LFO Y dest master
    setDevRaw(p, 8, 0.5f);    // OscA tune
    setDevRaw(p, 9, 0.5f);    // OscA PW
    setDevRaw(p, 10, 1.0f);   // OscA transpose x1
    setDevRaw(p, 11, 1.0f);   // OscA ramp
    setDevRaw(p, 16, 1.0f);   // OscA KBD mode
    setDevRaw(p, 17, 0.5f);   // OscB tune
    setDevRaw(p, 18, 0.5f);   // OscB PW
    setDevRaw(p, 19, 1.0f);   // OscB transpose x1
    setDevRaw(p, 20, 1.0f);   // OscB ramp
    setDevRaw(p, 27, 0.0f);   // RM src1 OscA
    setDevRaw(p, 28, 1.0f);   // RM src2 OscB
    setDevRaw(p, 30, 0.8f);   // Mix OscA/B
    setDevRaw(p, 35, 0.01f);  // attack
    setDevRaw(p, 36, 0.1f);   // decay
    setDevRaw(p, 37, 1.0f);   // sustain
    setDevRaw(p, 38, 0.1f);   // release
    setDevRaw(p, 39, 3.0f);   // ADSR
    setDevRaw(p, 41, 0.9f);   // cutoff
    render(p, 0.6, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 64, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 1, 64)},
                    {0, juce::MidiMessage::pitchWheel(1, 8192)}});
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
static double pitchSpread(const std::vector<float>& x, double a, double b)
{
    double lo = 1e9, hi = 0.0;
    for (int s = 0; s < 8; ++s)
    {
        double f = measurePitch(x, a + (b - a) * s / 8.0,
                                a + (b - a) * (s + 1) / 8.0);
        if (f > 0.0) { lo = std::min(lo, f); hi = std::max(hi, f); }
    }
    return hi > lo ? hi - lo : 0.0;
}
static double rmsSpread(const std::vector<float>& x, double a, double b)
{
    double lo = 1e9, hi = 0.0;
    for (int sgm = 0; sgm < 16; ++sgm)
    {
        double r = rms(x, a + (b - a) * sgm / 16.0,
                       a + (b - a) * (sgm + 1) / 16.0);
        lo = std::min(lo, r); hi = std::max(hi, r);
    }
    return hi > lo ? hi - lo : 0.0;
}

// Brighton panel probe -------------------------------------------------
static void* g_win = nullptr;
static Sonic6Processor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
        g_proc->handleBrightonMsg(controller, oper, value);
}
// Device locations (brightonSonic6.c locations table, panel
// rel coords). type 0=rotary 1=slider 2=button 3=display.
struct DevXY { int index; float x, y, w, h; int type; };
static const DevXY kDevXY[] = {
    {0, 114.0f, 490.0f, 13.0f, 180.0f, 1}, // LFO-MasterF
    {1, 40.0f, 253.0f, 80.0f, 80.0f, 0}, // LFO-X-Wave
    {2, 90.0f, 230.0f, 13.0f, 180.0f, 1}, // LFO-X-Rate
    {3, 40.0f, 370.0f, 13.0f, 60.0f, 2}, // LFO-Dest
    {4, 135.0f, 230.0f, 13.0f, 180.0f, 1}, // LFO-Y-Rate
    {5, 168.0f, 253.0f, 80.0f, 80.0f, 0}, // LFO-Wave
    {6, 188.0f, 370.0f, 13.0f, 60.0f, 2}, // LFO-Dest
    {7, 106.0f, 88.0f, 60.0f, 60.0f, 0}, // LFO-MIX
    {8, 230.0f, 260.0f, 60.0f, 60.0f, 0}, // OscA-Tuning
    {9, 230.0f, 360.0f, 60.0f, 60.0f, 0}, // OscA-PW
    {10, 278.0f, 280.0f, 25.0f, 30.0f, 2}, // OscA-Transpose
    {11, 278.0f, 380.0f, 25.0f, 30.0f, 2}, // OscA-Waveform
    {12, 0.0f, 0.0f, 60.0f, 60.0f, 0}, // dummy
    {13, 0.0f, 0.0f, 60.0f, 60.0f, 0}, // dummy
    {14, 230.0f, 518.0f, 60.0f, 60.0f, 0}, // OscA-FM-XY
    {15, 285.0f, 518.0f, 60.0f, 60.0f, 0}, // OscA-FM-ADSR
    {16, 260.0f, 640.0f, 25.0f, 30.0f, 2}, // OscA-Mode
    {17, 390.0f, 260.0f, 60.0f, 60.0f, 0}, // OscB-Tuning
    {18, 390.0f, 360.0f, 60.0f, 60.0f, 0}, // OscB-PW
    {19, 337.0f, 280.0f, 25.0f, 30.0f, 2}, // OscB-Transpose
    {20, 337.0f, 380.0f, 25.0f, 30.0f, 2}, // OscB-Waveform
    {21, 0.0f, 0.0f, 60.0f, 60.0f, 0}, // dummy
    {22, 0.0f, 0.0f, 60.0f, 60.0f, 0}, // dummy
    {23, 335.0f, 518.0f, 60.0f, 60.0f, 0}, // OscB-FM-XY
    {24, 390.0f, 518.0f, 60.0f, 60.0f, 0}, // OscB-FM-OscA
    {25, 362.0f, 616.0f, 60.0f, 60.0f, 0}, // OscB-PWM
    {26, 309.0f, 88.0f, 60.0f, 60.0f, 0}, // Osc-A/B-Mix
    {27, 460.0f, 274.0f, 25.0f, 30.0f, 2}, // RM-Src1
    {28, 460.0f, 380.0f, 25.0f, 30.0f, 2}, // RM-Src2
    {29, 469.0f, 580.0f, 13.0f, 70.0f, 2}, // WhitePink
    {30, 548.0f, 260.0f, 60.0f, 60.0f, 0}, // Mix-OscA/B
    {31, 548.0f, 370.0f, 60.0f, 60.0f, 0}, // Mix-RM
    {32, 548.0f, 480.0f, 60.0f, 60.0f, 0}, // Mix-Ext
    {33, 548.0f, 590.0f, 60.0f, 60.0f, 0}, // Mix-Noise
    {34, 646.0f, 225.0f, 25.0f, 30.0f, 2}, // Bypass
    {35, 625.0f, 88.0f, 60.0f, 60.0f, 0}, // Attack
    {36, 677.0f, 88.0f, 60.0f, 60.0f, 0}, // Decay
    {37, 729.0f, 88.0f, 60.0f, 60.0f, 0}, // Sustain
    {38, 781.0f, 88.0f, 60.0f, 60.0f, 0}, // Release
    {39, 647.0f, 420.0f, 60.0f, 60.0f, 0}, // EnvType
    {40, 648.0f, 495.0f, 25.0f, 30.0f, 2}, // Velocity
    {41, 740.0f, 260.0f, 13.0f, 270.0f, 1}, // VCF-Cutoff
    {42, 784.0f, 260.0f, 13.0f, 270.0f, 1}, // VCF-Res
    {43, 845.0f, 88.0f, 60.0f, 60.0f, 0}, // Direct-OscA
    {44, 890.0f, 88.0f, 60.0f, 60.0f, 0}, // Direct-OscB
    {45, 935.0f, 88.0f, 60.0f, 60.0f, 0}, // Direct-Ringmod
    {46, 625.0f, 612.0f, 13.0f, 70.0f, 2}, // TriggerKBD
    {47, 655.0f, 612.0f, 13.0f, 70.0f, 2}, // TriggerLFO-X
    {48, 685.0f, 612.0f, 13.0f, 70.0f, 2}, // TriggerLFO-Y
    {49, 728.0f, 616.0f, 60.0f, 60.0f, 0}, // Osc1-FM-ADSR
    {50, 762.0f, 612.0f, 13.0f, 70.0f, 2}, // Osc1-FM-KBD
    {51, 787.0f, 616.0f, 60.0f, 60.0f, 0}, // Osc1-FM-X/Y
    {52, 150.0f, 884.0f, 13.0f, 64.0f, 2}, // LFO-X-Multi
    {53, 180.0f, 884.0f, 13.0f, 64.0f, 2}, // LFO-Y-Multi
    {54, 100.0f, 880.0f, 70.0f, 70.0f, 0}, // is dummydummy
    {55, 807.0f, 880.0f, 70.0f, 70.0f, 0}, // FX-1
    {56, 842.0f, 880.0f, 70.0f, 70.0f, 0}, // FX-2
    {57, 877.0f, 880.0f, 70.0f, 70.0f, 0}, // FX-3
    {58, 912.0f, 880.0f, 70.0f, 70.0f, 0}, // FX-4
    {59, 0.0f, 0.0f, 60.0f, 60.0f, 0}, // dummy
    {60, 60.0f, 880.0f, 70.0f, 70.0f, 0}, // Global
    {61, 0.0f, 0.0f, 60.0f, 60.0f, 0}, // dummy
    {62, 0.0f, 0.0f, 60.0f, 60.0f, 0}, // dummy
    {63, 0.0f, 0.0f, 60.0f, 60.0f, 0}, // dummy
    {64, 0.0f, 0.0f, 60.0f, 60.0f, 0}, // dummy
    {65, 0.0f, 0.0f, 60.0f, 60.0f, 0}, // dummy
    {66, 0.0f, 0.0f, 60.0f, 60.0f, 0}, // dummy
    {67, 0.0f, 0.0f, 60.0f, 60.0f, 0}, // dummy
    {68, 847.0f, 300.0f, 16.0f, 50.0f, 2}, // 
    {69, 877.0f, 300.0f, 16.0f, 50.0f, 2}, // 
    {70, 907.0f, 300.0f, 16.0f, 50.0f, 2}, // 
    {71, 937.0f, 300.0f, 16.0f, 50.0f, 2}, // 
    {72, 847.0f, 380.0f, 16.0f, 50.0f, 2}, // 
    {73, 877.0f, 380.0f, 16.0f, 50.0f, 2}, // 
    {74, 907.0f, 380.0f, 16.0f, 50.0f, 2}, // 
    {75, 937.0f, 380.0f, 16.0f, 50.0f, 2}, // 
    {76, 847.0f, 460.0f, 16.0f, 50.0f, 2}, // 
    {77, 877.0f, 460.0f, 16.0f, 50.0f, 2}, // 
    {78, 847.0f, 540.0f, 16.0f, 50.0f, 2}, // 
    {79, 907.0f, 540.0f, 16.0f, 50.0f, 2}, // 
    {80, 907.0f, 460.0f, 16.0f, 50.0f, 2}, // 
    {81, 877.0f, 540.0f, 16.0f, 50.0f, 2}, // 
    {82, 937.0f, 540.0f, 16.0f, 50.0f, 2}, // 
    {83, 937.0f, 460.0f, 16.0f, 50.0f, 2}, // 
    {84, 835.0f, 226.0f, 130.0f, 40.0f, 3}, // 
};
// Sonic6 panel (0,0,1000,670) in 1000-scale over 900x520 px;
// rotary hit box shrinks to a min(w,h) square (libbrighton).
static void devXY(int index, int& x, int& y)
{
    const auto& d = kDevXY[index];
    const double pw = 900.0;
    const double ph = 670.0 * 520.0 / 1000.0;
    double aw = d.w * pw / 1000.0, ah = d.h * ph / 1000.0;
    if (d.type == 0) { const double m = std::min(aw, ah); aw = ah = m; }
    x = (int) (d.x * pw / 1000.0 + aw / 2.0);
    y = (int) (d.y * ph / 1000.0 + ah / 2.0);
}
static void clickXY(int x, int y)
{
    bjMouse(g_win, 0, x, y, 1);
    bjMouse(g_win, 1, x, y, 1);
}
static void clickDev(int index)
{
    int x, y;
    devXY(index, x, y);
    clickXY(x, y);
}
static void dragKnob(int index, bool up)
{
    int cx, cy;
    devXY(index, cx, cy);
    const int r = 6;
    bjMouse(g_win, 0, cx - r, cy + (up ? r : -r), 1);
    for (int i = 1; i <= 8; ++i)
    {
        double ang = (up ? -0.75 : 0.75) * kPi
                     + (up ? 1.5 : -1.5) * kPi * i / 8.0;
        bjMouse(g_win, 2, cx + (int) (r * std::sin(ang)),
                cy - (int) (r * std::cos(ang)), 1);
    }
    bjMouse(g_win, 1, cx + r, cy + (up ? r : -r), 1);
}
static void dragSlider(int index, bool up)
{
    int cx, cy;
    devXY(index, cx, cy);
    bjMouse(g_win, 0, cx, cy, 1);
    for (int i = 1; i <= 6; ++i)
        bjMouse(g_win, 2, cx, cy + (up ? -8 * i : 8 * i), 1);
    bjMouse(g_win, 1, cx, cy + (up ? -48 : 48), 1);
}
static void setPanelDev(Sonic6Processor& p, int index, float value)
{
    p.syncingToGui = true;
    bjSetDevice(g_win, index, value);
    p.syncingToGui = false;
    if (index < 60)
        setDevRaw(p, index, value);
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRoot = argc > 1 ? argv[1] : ".";
    Sonic6Processor proc;
    g_proc = &proc;
    proc.setPlayConfigDetails(0, 2, kSr, kBlock);
    proc.prepareToPlay(kSr, kBlock);

    // --- Defaults = sonic616.mem clamped (startup slot 16) -----
    {
        Sonic6Voice::Params d;
        bool ok = true;
        int badDev = -1;
        for (int i = 0; i < 60; ++i)
            if (std::abs(rawDev(proc, i) - d.d[(size_t) i]) > 0.001f)
            { ok = false; if (badDev < 0) badDev = i; }
        if (badDev >= 0)
            std::printf("default mismatch d%d param=%.4f voice=%.4f\n",
                        badDev, rawDev(proc, badDev), d.d[(size_t) badDev]);
        ok = ok && std::abs(rawNamed(proc, "glide") - 0.1f) < 0.001f
             && std::abs(rawNamed(proc, "volume") - 0.5f) < 0.001f
             && std::abs(rawNamed(proc, "global") - 0.5f) < 0.001f;
        std::snprintf(buf, sizeof(buf), "destX=%.0f cutoff=%.3f glide=%.2f vol=%.2f",
                      rawDev(proc, 3), rawDev(proc, 41),
                      rawNamed(proc, "glide"), rawNamed(proc, "volume"));
        audit("defaults = sonic616.mem clamped", ok, buf);
    }
    {
        // Field fix: fresh instance must sound (slot 16).
        // Cutoff-closed render first, on the fresh voice, is
        // the old slot-11 startup state (cutoff 0, direct 0):
        // silent. Restoring slot 16's cutoff 1 sounds.
        setDevRaw(proc, 41, 0.0f);
        double r = rms(renderNote(proc, 57, 1.0), 0.3, 0.9);
        setDevRaw(proc, 41, 1.0f);
        double r2 = rms(renderNote(proc, 57, 1.0), 0.3, 0.9);
        std::snprintf(buf, sizeof(buf),
                      "cutoff-closed rms=%.5f startup rms=%.4f", r, r2);
        audit("startup slot16 sounds, cutoff-closed dark",
              r < 0.001 && r2 > 0.01, buf);
        double idle = rms(render(proc, 0.5,
            {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}}),
            0.1, 0.45);
        std::snprintf(buf, sizeof(buf), "idle rms=%.5f", idle);
        audit("idle silence (not rendered)", idle < 0.001, buf);
    }

    // --- Brighton panel creation --------------------------------
    bjSetMidiCallback(&brightonCb);
    bjInitSynth();
    proc.syncingToGui = true;
    g_win = bjCreate(bitmapRoot);
    proc.syncingToGui = false;
    audit("brighton panel create", g_win != nullptr,
          g_win ? "900x520 sonic6App" : "bjCreate failed");
    if (g_win == nullptr)
    {
        std::printf("AUDIT SUMMARY %d/%d passed\n", checks - failures, checks);
        return 1;
    }
    {
        int w = 0, h = 0;
        const uint32_t* fb = bjFramebuffer(&w, &h);
        long nonzero = 0;
        for (int i = 0; i < w * h; ++i)
            if (fb[i] & 0x00ffffffu)
                ++nonzero;
        std::snprintf(buf, sizeof(buf), "%dx%d nonzero=%ld", w, h, nonzero);
        audit("panel framebuffer painted",
              w == 900 && h == 520 && nonzero > 100000, buf);
    }

    // --- Mouse probes: devices 0..60 except withdrawn dummies ---
    {
        const int stepped[] = {1, 3, 5, 6, 10, 11, 16, 19, 20, 39};
        auto isStepped = [&](int i) {
            for (int s : stepped) if (s == i) return true;
            return false;
        };
        auto isDummy = [](int i) {
            return i == 12 || i == 13 || i == 21 || i == 22
                   || i == 54 || i == 59;
        };
        for (int i = 0; i <= 60; ++i)
        {
            if (isDummy(i))
                continue;
            const float mid = isStepped(i) ? 0.0f : 0.5f;
            if (i < 60)
                setPanelDev(proc, i, kDevXY[i].type == 2 ? 0.0f : mid);
            else
            {
                proc.syncingToGui = true;
                bjSetDevice(g_win, 60, 0.5f);
                proc.syncingToGui = false;
                setNamed(proc, "global", 0.5f);
            }
            const float before = i < 60 ? rawDev(proc, i)
                                        : rawNamed(proc, "global");
            if (kDevXY[i].type == 2)
                clickDev(i);
            else if (kDevXY[i].type == 1)
                dragSlider(i, true);
            else
                dragKnob(i, true);
            const float after = i < 60 ? rawDev(proc, i)
                                       : rawNamed(proc, "global");
            char name[64];
            std::snprintf(name, sizeof(name), "mouse device %d", i);
            std::snprintf(buf, sizeof(buf), "%.3f -> %.3f", before, after);
            audit(name, std::abs(after - before) > 0.01f, buf);
            if (i < 60)
                setPanelDev(proc, i, mid);
        }
        // Mods panel glide/volume sliders (panel 2, rel coords
        // in sonicmods: glide 235,30,100,580; volume 690,30).
        auto modsXY = [](float relx, int& x, int& y) {
            const double pw = 115.0 * 900.0 / 1000.0;
            const double ph = 280.0 * 520.0 / 1000.0;
            x = (int) (27.0 * 900.0 / 1000.0 + relx * pw / 1000.0
                       + 100.0 * pw / 2000.0);
            y = (int) (685.0 * 520.0 / 1000.0 + 30.0 * ph / 1000.0
                       + 580.0 * ph / 2000.0);
        };
        int gx, gy, vx, vy;
        modsXY(235, gx, gy);
        modsXY(690, vx, vy);
        setNamed(proc, "glide", 0.5f);
        setNamed(proc, "volume", 0.5f);
        bjMouse(g_win, 0, gx, gy, 1);
        for (int i = 1; i <= 6; ++i) bjMouse(g_win, 2, gx, gy - 6 * i, 1);
        bjMouse(g_win, 1, gx, gy - 36, 1);
        bjMouse(g_win, 0, vx, vy, 1);
        for (int i = 1; i <= 6; ++i) bjMouse(g_win, 2, vx, vy - 6 * i, 1);
        bjMouse(g_win, 1, vx, vy - 36, 1);
        std::snprintf(buf, sizeof(buf), "glide=%.3f volume=%.3f",
                      rawNamed(proc, "glide"), rawNamed(proc, "volume"));
        audit("mouse mods glide+volume sliders",
              rawNamed(proc, "glide") > 0.55f
                  && rawNamed(proc, "volume") > 0.55f, buf);
    }

    // --- Memory: digits 68..75 (loc 1..8), load 76, save 77,
    // bank 78, prev 79, next 80, free-search 81, midi 82/83.
    {
        // Distinctive cutoff, save to slot 12 (bank 1, loc 2),
        // move cutoff, recall with Load.
        setPanelDev(proc, 41, 0.123f);
        clickDev(69); // digit 2 (stat)
        clickDev(77); // save (may be swallowed by other2 guard)
        clickDev(77); // save again, as a user would
        setPanelDev(proc, 41, 0.9f);
        clickDev(76); // load (FORCE)
        std::snprintf(buf, sizeof(buf), "cutoff after recall=%.3f", rawDev(proc, 41));
        audit("memory save/recall slot12",
              std::abs(rawDev(proc, 41) - 0.123f) < 0.01f, buf);
        // Factory slot 11 via digit 1 + load: cutoff 0 (mini mem).
        clickDev(68);
        clickDev(76);
        std::snprintf(buf, sizeof(buf), "slot11 cutoff=%.3f destX=%.3f",
                      rawDev(proc, 41), rawDev(proc, 3));
        audit("memory factory slot11 load",
              rawDev(proc, 41) < 0.01f, buf);
        // Next occupied (80) from 11 -> 12 (saved cutoff 0.123).
        clickDev(80);
        std::snprintf(buf, sizeof(buf), "next cutoff=%.3f", rawDev(proc, 41));
        audit("memory next occupied", std::abs(rawDev(proc, 41) - 0.123f) < 0.01f, buf);
        // Prev occupied (79) back to 11.
        clickDev(79);
        std::snprintf(buf, sizeof(buf), "prev cutoff=%.3f", rawDev(proc, 41));
        audit("memory prev occupied", rawDev(proc, 41) < 0.01f, buf);
        // Empty slot FRE: bank select 78, digits 6,8,1 -> slot
        // 681 (empty), load changes nothing.
        setPanelDev(proc, 41, 0.456f);
        clickDev(78); // bank
        clickDev(73); // digit 6 -> bank 6
        clickDev(75); // digit 8 -> bank 68
        clickDev(68); // digit 1 -> loc 1, slot 681 stat FRE
        clickDev(76); // load empty
        std::snprintf(buf, sizeof(buf), "cutoff after FRE load=%.3f", rawDev(proc, 41));
        audit("memory empty slot FRE",
              std::abs(rawDev(proc, 41) - 0.456f) < 0.01f, buf);
        // Persistence through host state + slot occupancy.
        juce::MemoryBlock state;
        proc.getStateInformation(state);
        Sonic6Processor proc2;
        proc2.setStateInformation(state.getData(), (int) state.getSize());
        std::snprintf(buf, sizeof(buf), "restored cutoff=%.3f", rawDev(proc2, 41));
        audit("state persistence params",
              std::abs(rawDev(proc2, 41) - rawDev(proc, 41)) < 0.01f, buf);
        std::vector<float> slots(1000 * 60);
        std::vector<unsigned char> occ(1000);
        bjMemoryExport(slots.data(), occ.data());
        int occCount = 0;
        for (auto o : occ) occCount += o ? 1 : 0;
        std::snprintf(buf, sizeof(buf), "occupied=%d slot11=%d slot12=%d slot681=%d",
                      occCount, occ[11], occ[12], occ[681]);
        audit("memory slots seeded+saved",
              occCount >= 62 && occ[11] == 1 && occ[681] == 0, buf);
    }

    // --- Panel keyboard (momentary in editor; raw seam here) ----
    {
        setupClean(proc);
        // Keyboard panel (160,700,810,280); white key ~x=450,y=450.
        clickXY(450, 450);
        auto x = render(proc, 0.6, {});
        double r = rms(x, 0.15, 0.55);
        std::snprintf(buf, sizeof(buf), "panel key rms=%.4f pitch=%.0f",
                      r, measurePitch(x, 0.15, 0.55));
        audit("panel keyboard note on", r > 0.005, buf);
        clickXY(450, 450); // toggle off (Brighton latch)
        auto y = render(proc, 1.2, {});
        double r2 = rms(y, 0.8, 1.15);
        std::snprintf(buf, sizeof(buf), "after toggle-off rms=%.5f", r2);
        audit("panel keyboard note off", r2 < 0.002, buf);
    }

    // --- Mods bend/mod wheels -----------------------------------
    {
        setupClean(proc);
        // Bend slider sonicmods (100,715,920,55), mod (100,850).
        auto wheelXY = [](float rely, int& x, int& y) {
            const double pw = 115.0 * 900.0 / 1000.0;
            const double ph = 280.0 * 520.0 / 1000.0;
            x = (int) (27.0 * 900.0 / 1000.0 + 560.0 * pw / 1000.0);
            y = (int) (685.0 * 520.0 / 1000.0 + rely * ph / 1000.0
                       + 55.0 * ph / 2000.0);
        };
        int bx, by, mx, my;
        wheelXY(715, bx, by);
        wheelXY(850, mx, my);
        bjMouse(g_win, 0, bx, by, 1);
        for (int i = 1; i <= 6; ++i)
            bjMouse(g_win, 2, bx + i * 3, by, 1);
        auto x = renderNote(proc, 69, 0.8);
        double f = measurePitch(x, 0.3, 0.75);
        std::snprintf(buf, sizeof(buf), "bend pitch=%.0f", f);
        audit("mods bend wheel", f > 460.0, buf);
        bjMouse(g_win, 1, bx + 18, by, 1);
        bjMouse(g_win, 0, mx, my, 1);
        for (int i = 1; i <= 6; ++i)
            bjMouse(g_win, 2, mx + i * 3, my, 1);
        bjMouse(g_win, 1, mx + 18, my, 1);
        auto y = renderNote(proc, 69, 0.8);
        double f2 = measurePitch(y, 0.3, 0.75);
        std::snprintf(buf, sizeof(buf), "pitch after bend rel=%.0f", f2);
        audit("mods bend release + mod wheel", std::abs(f2 - 440.0) < 20.0, buf);
        render(proc, 0.3,
               {{0, juce::MidiMessage::controllerEvent(1, 1, 64)},
                {0, juce::MidiMessage::pitchWheel(1, 8192)},
                {0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
    }

    // ================= DSP =================
    setupClean(proc);
    double baseRms, basePitch, baseBright;
    {
        auto x = renderNote(proc, 69, 1.0);
        baseRms = rms(x, 0.3, 0.9);
        basePitch = measurePitch(x, 0.3, 0.9);
        baseBright = brightness(x, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.4f pitch=%.1f bright=%.3f",
                      baseRms, basePitch, baseBright);
        audit("clean baseline A440",
              baseRms > 0.005 && std::abs(basePitch - 440.0) < 15.0, buf);
        auto xR = renderStereo(proc, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 1);
        std::snprintf(buf, sizeof(buf), "right rms=%.4f", rms(xR, 0.3, 0.9));
        audit("stereo right channel", rms(xR, 0.3, 0.9) > 0.005, buf);
    }
    auto notePitch = [&](int note) {
        return measurePitch(renderNote(proc, note, 1.0), 0.3, 0.9);
    };
    auto noteRms = [&](int note, double a = 0.3, double b = 0.9) {
        return rms(renderNote(proc, note, 1.0), a, b);
    };
    auto noteBright = [&](int note) {
        return brightness(renderNote(proc, note, 1.0), 0.3, 0.9);
    };
    // LFO FM setup helper: OscA FM-XY with LFO X.
    auto lfoFmSetup = [&](float rate, float fm) {
        setupClean(proc);
        setDevRaw(proc, 2, rate);
        setDevRaw(proc, 14, fm);
    };

    // --- LFO devices 0..7 ---------------------------------------
    {
        // 0 LFO-MasterF: dest master, rate scaled by master.
        lfoFmSetup(0.5f, 0.25f);
        setDevRaw(proc, 0, 0.0f);
        double s0 = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        setDevRaw(proc, 0, 1.0f);
        double s1 = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "spread master0=%.0f master1=%.0f", s0, s1);
        audit("d0 LFO-MasterF scales rate", s1 > s0 + 20.0, buf);
    }
    {
        // 1 LFO-X-Wave: tri/ramp/saw/square all modulate, differ.
        double spreads[4];
        for (int w = 0; w < 4; ++w)
        {
            lfoFmSetup(0.62f, 0.25f);
            setDevRaw(proc, 0, 1.0f);
            setDevRaw(proc, 1, (float) w);
            spreads[w] = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        }
        std::snprintf(buf, sizeof(buf), "tri=%.0f ramp=%.0f saw=%.0f sqr=%.0f",
                      spreads[0], spreads[1], spreads[2], spreads[3]);
        audit("d1 LFO-X-Wave 4 waves",
              spreads[0] > 20.0 && spreads[3] > 20.0
                  && std::abs(spreads[0] - spreads[3]) > 5.0, buf);
    }
    {
        // 2 LFO-X-Rate
        lfoFmSetup(0.0f, 0.25f);
        setDevRaw(proc, 0, 1.0f);
        double s0 = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        setDevRaw(proc, 2, 0.62f);
        double s1 = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "spread rate0=%.0f rate.62=%.0f", s0, s1);
        audit("d2 LFO-X-Rate", s1 > s0 + 8.0, buf);
    }
    {
        // 3 LFO-X-Dest: wheel(CC0)=no mod, master=mod, ADSR=mod.
        lfoFmSetup(0.62f, 0.25f);
        setDevRaw(proc, 0, 1.0f);
        render(proc, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 1, 0)},
                           {0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
        setDevRaw(proc, 3, 1.0f); // wheel, CC1=0
        double sWheel = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        setDevRaw(proc, 3, 2.0f); // master
        double sMaster = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        setDevRaw(proc, 3, 0.0f); // ADSR tempered
        double sAdsr = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "wheel0=%.0f master=%.0f adsr=%.0f",
                      sWheel, sMaster, sAdsr);
        audit("d3 LFO-X-Dest wheel/master/adsr",
              sMaster > sWheel + 20.0 && sAdsr > 10.0, buf);
        render(proc, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 1, 64)},
                           {0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
    }
    {
        // 4 LFO-Y-Rate + 5 LFO-Y-Wave + 6 LFO-Y-Dest (via MIX=1)
        setupClean(proc);
        setDevRaw(proc, 7, 1.0f);   // genXY: Y only in xy mix...
        setDevRaw(proc, 14, 0.25f); // ...but genXY==1 routes X->A.
        setDevRaw(proc, 26, 1.0f);  // OscB (Y -> B at genXY==1)
        setDevRaw(proc, 24, 0.25f); // OscB FM XY (engine modb_xy)
        setDevRaw(proc, 0, 1.0f);
        setDevRaw(proc, 4, 0.0f);
        double s0 = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        setDevRaw(proc, 4, 0.62f);
        double s1 = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "spread rate0=%.0f rate.62=%.0f", s0, s1);
        audit("d4 LFO-Y-Rate", s1 > s0 + 8.0, buf);
        double spreads[4];
        for (int w = 0; w < 4; ++w)
        {
            setDevRaw(proc, 5, (float) w);
            spreads[w] = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        }
        std::snprintf(buf, sizeof(buf), "tri=%.0f ramp=%.0f saw=%.0f rand=%.0f",
                      spreads[0], spreads[1], spreads[2], spreads[3]);
        audit("d5 LFO-Y-Wave 4 waves",
              spreads[0] > 20.0 && spreads[3] > 10.0, buf);
        setDevRaw(proc, 5, 0.0f);
        render(proc, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 1, 0)},
                           {0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
        setDevRaw(proc, 6, 1.0f);
        double sWheel = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        setDevRaw(proc, 6, 2.0f);
        double sMaster = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        setDevRaw(proc, 6, 0.0f);
        double sAdsr = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "wheel0=%.0f master=%.0f adsr=%.0f",
                      sWheel, sMaster, sAdsr);
        audit("d6 LFO-Y-Dest wheel/master/adsr",
              sMaster > sWheel + 20.0 && sAdsr > 10.0, buf);
        render(proc, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 1, 64)},
                           {0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
    }
    {
        // 7 LFO-MIX: X fast, Y slow; mix 0 vs 0.5 spread differs.
        setupClean(proc);
        setDevRaw(proc, 0, 1.0f);
        setDevRaw(proc, 2, 0.62f);
        setDevRaw(proc, 4, 0.0f);
        setDevRaw(proc, 14, 0.25f);
        setDevRaw(proc, 7, 0.0f);
        double s0 = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        setDevRaw(proc, 7, 0.5f);
        double s1 = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "spread mix0=%.0f mix.5=%.0f", s0, s1);
        audit("d7 LFO-MIX genXY", std::abs(s1 - s0) > 10.0, buf);
    }

    // --- Oscillators A (8..16) and B (17..25) -------------------
    for (int osc = 0; osc < 2; ++osc)
    {
        const int tune = osc == 0 ? 8 : 17;
        const int pw = osc == 0 ? 9 : 18;
        const int transp = osc == 0 ? 10 : 19;
        const int wave = osc == 0 ? 11 : 20;
        const char* nm = osc == 0 ? "OscA" : "OscB";
        setupClean(proc);
        setDevRaw(proc, 26, osc == 0 ? 0.0f : 1.0f);
        setDevRaw(proc, tune, 1.0f);
        double fTune = notePitch(69);
        std::snprintf(buf, sizeof(buf), "pitch tune1=%.0f", fTune);
        audit((juce::String("d") + juce::String(tune) + " " + nm + " tuning").toRawUTF8(),
              fTune > 560.0, buf);
        setupClean(proc);
        setDevRaw(proc, 26, osc == 0 ? 0.0f : 1.0f);
        setDevRaw(proc, wave, 0.0f); // PWM square
        setDevRaw(proc, pw, 0.1f);
        double bNarrow = noteBright(69);
        double g2Narrow = goertzel(renderNote(proc, 69, 1.0), 880.0, 0.3, 0.9);
        setDevRaw(proc, pw, 0.5f);
        double bWide = noteBright(69);
        double g2Wide = goertzel(renderNote(proc, 69, 1.0), 880.0, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "bright pw.1=%.3f pw.5=%.3f g880 %.4f/%.4f",
                      bNarrow, bWide, g2Narrow, g2Wide);
        audit((juce::String("d") + juce::String(pw) + " " + nm + " PW").toRawUTF8(),
              std::abs(bNarrow - bWide) > 0.02
                  || std::abs(g2Narrow - g2Wide) > 0.005, buf);
        setupClean(proc);
        setDevRaw(proc, 26, osc == 0 ? 0.0f : 1.0f);
        setDevRaw(proc, transp, 0.0f);
        double fUp = notePitch(69);
        setDevRaw(proc, transp, 2.0f);
        double fDn = notePitch(69);
        std::snprintf(buf, sizeof(buf), "rocker0=%.0f rocker2=%.0f", fUp, fDn);
        audit((juce::String("d") + juce::String(transp) + " " + nm + " transpose").toRawUTF8(),
              std::abs(fUp - 880.0) < 40.0 && std::abs(fDn - 220.0) < 20.0, buf);
        setupClean(proc);
        setDevRaw(proc, 26, osc == 0 ? 0.0f : 1.0f);
        setDevRaw(proc, wave, 2.0f); // triangle
        double bTri = noteBright(69);
        setDevRaw(proc, wave, 1.0f); // ramp
        double bRamp = noteBright(69);
        setDevRaw(proc, wave, 0.0f); // PWM square
        double bSqr = noteBright(69);
        std::snprintf(buf, sizeof(buf), "tri=%.3f ramp=%.3f sqr=%.3f",
                      bTri, bRamp, bSqr);
        audit((juce::String("d") + juce::String(wave) + " " + nm + " waveform").toRawUTF8(),
              bRamp > bTri + 0.02 && std::abs(bSqr - bTri) > 0.01, buf);
    }
    {
        // Dummies 12/13/21/22/54/59: no DSP effect.
        setupClean(proc);
        double r0 = noteRms(69);
        for (int dmy : {12, 13, 21, 22, 54, 59})
            setDevRaw(proc, dmy, 1.0f);
        double r1 = noteRms(69);
        std::snprintf(buf, sizeof(buf), "rms %.4f -> %.4f", r0, r1);
        audit("dummy devices no effect", std::abs(r1 - r0) < r0 * 0.05, buf);
    }
    {
        // 14 OscA-FM-XY
        lfoFmSetup(0.62f, 0.0f);
        setDevRaw(proc, 0, 1.0f);
        double s0 = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        setDevRaw(proc, 14, 0.25f);
        double s1 = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "spread fm0=%.0f fm.25=%.0f", s0, s1);
        audit("d14 OscA-FM-XY", s1 > s0 + 20.0, buf);
    }
    {
        // 15 OscA-FM-ADSR: env sustain lifts pitch.
        setupClean(proc);
        double f0 = notePitch(69);
        setDevRaw(proc, 15, 0.1f);
        double f1 = notePitch(69);
        std::snprintf(buf, sizeof(buf), "pitch fm0=%.0f fm.1=%.0f", f0, f1);
        audit("d15 OscA-FM-ADSR", f1 > f0 + 50.0, buf);
    }
    {
        // 16 OscA-Mode: KBD tracks, HIGH fixed ~431Hz, LFO ~43Hz.
        setupClean(proc);
        double fKbd69 = notePitch(69);
        double fKbd81 = notePitch(81);
        setDevRaw(proc, 16, 0.0f); // HIGH
        double fHigh69 = notePitch(69);
        double fHigh81 = notePitch(81);
        setDevRaw(proc, 16, 2.0f); // LFO
        double fLfo = notePitch(69);
        std::snprintf(buf, sizeof(buf), "kbd %.0f/%.0f high %.0f/%.0f lfo %.0f",
                      fKbd69, fKbd81, fHigh69, fHigh81, fLfo);
        audit("d16 OscA-Mode kbd/high/lfo",
              std::abs(fKbd81 - 880.0) < 40.0
                  && std::abs(fHigh81 - fHigh69) < 30.0
                  && fLfo < 120.0, buf);
    }
    {
        // 23 OscB-FM-XY (engine modb_a: OscA audio FM, swapped)
        setupClean(proc);
        setDevRaw(proc, 26, 1.0f);
        setDevRaw(proc, 20, 2.0f); // OscB triangle carrier
        auto carrier = [&]() {
            auto x = renderNote(proc, 69, 1.0);
            return goertzel(x, 440.0, 0.3, 0.9)
                   / std::max(1e-9, rms(x, 0.3, 0.9));
        };
        double c0 = carrier();
        setDevRaw(proc, 23, 1.0f);
        double c1 = carrier();
        std::snprintf(buf, sizeof(buf), "carrier ratio fm0=%.3f fm1=%.3f", c0, c1);
        audit("d23 OscB-FM-XY (engine OscA FM)", c1 < c0 * 0.85, buf);
    }
    {
        // 24 OscB-FM-OscA (engine modb_xy: LFO FM, swapped)
        setupClean(proc);
        setDevRaw(proc, 26, 1.0f);
        setDevRaw(proc, 0, 1.0f);
        setDevRaw(proc, 2, 0.62f);
        double s0 = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        setDevRaw(proc, 24, 0.25f);
        double s1 = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "spread fm0=%.0f fm.25=%.0f", s0, s1);
        audit("d24 OscB-FM-OscA (engine LFO FM)", s1 > s0 + 20.0, buf);
    }
    {
        // 25 OscB-PWM
        setupClean(proc);
        setDevRaw(proc, 26, 1.0f);
        setDevRaw(proc, 20, 0.0f); // square
        setDevRaw(proc, 0, 1.0f);
        setDevRaw(proc, 2, 0.62f);
        double r0 = rmsSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        double b0 = brightness(renderNote(proc, 69, 1.6), 0.2, 1.5);
        setDevRaw(proc, 25, 0.5f);
        double r1 = rmsSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        double b1 = brightness(renderNote(proc, 69, 1.6), 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "rmsSpread %.4f->%.4f bright %.3f->%.3f",
                      r0, r1, b0, b1);
        audit("d25 OscB-PWM",
              std::abs(r1 - r0) > 0.002 || std::abs(b1 - b0) > 0.01, buf);
    }
    {
        // 26 Osc-A/B-Mix genAB
        setupClean(proc);
        setDevRaw(proc, 10, 0.0f); // OscA 880
        setDevRaw(proc, 19, 2.0f); // OscB 220
        setDevRaw(proc, 26, 0.0f);
        double fA = notePitch(69);
        setDevRaw(proc, 26, 1.0f);
        double fB = notePitch(69);
        std::snprintf(buf, sizeof(buf), "mix0=%.0f mix1=%.0f", fA, fB);
        audit("d26 Osc-A/B-Mix", std::abs(fA - 880.0) < 40.0
              && std::abs(fB - 220.0) < 20.0, buf);
    }

    // --- Ringmod / noise / mixer (27..34) -----------------------
    {
        // 27 RM-Src1: 0=OscA audible, 1=ext silent in plugin.
        setupClean(proc);
        setDevRaw(proc, 30, 0.0f);
        setDevRaw(proc, 31, 1.0f);
        setDevRaw(proc, 27, 0.0f);
        double rA = noteRms(69);
        setDevRaw(proc, 27, 1.0f);
        double rExt = noteRms(69);
        std::snprintf(buf, sizeof(buf), "rm oscA=%.4f ext=%.4f", rA, rExt);
        audit("d27 RM-Src1 oscA/ext", rA > 0.003 && rExt < rA * 0.3, buf);
    }
    {
        // 28 RM-Src2: 1=OscB audible, 0=XY (wheel CC0 -> silent).
        setupClean(proc);
        setDevRaw(proc, 30, 0.0f);
        setDevRaw(proc, 31, 1.0f);
        setDevRaw(proc, 28, 1.0f);
        double rB = noteRms(69);
        render(proc, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 1, 0)},
                           {0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
        setDevRaw(proc, 3, 1.0f);
        setDevRaw(proc, 6, 1.0f);
        setDevRaw(proc, 28, 0.0f);
        double rXy = noteRms(69);
        std::snprintf(buf, sizeof(buf), "rm oscB=%.4f xy0=%.4f", rB, rXy);
        audit("d28 RM-Src2 oscB/xy", rB > 0.003 && rXy < rB * 0.3, buf);
        render(proc, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 1, 64)},
                           {0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
    }
    {
        // 29 WhitePink + 33 Mix-Noise
        setupClean(proc);
        setDevRaw(proc, 30, 0.0f);
        setDevRaw(proc, 33, 1.0f);
        setDevRaw(proc, 29, 0.0f);
        double bWhite = noteBright(69);
        double rWhite = noteRms(69);
        setDevRaw(proc, 29, 1.0f);
        double bPink = noteBright(69);
        setDevRaw(proc, 33, 0.0f);
        double rOff = noteRms(69);
        std::snprintf(buf, sizeof(buf), "bright white=%.3f pink=%.3f rms %.4f->%.4f",
                      bWhite, bPink, rWhite, rOff);
        audit("d29 WhitePink", bWhite > bPink + 0.05, buf);
        audit("d33 Mix-Noise", rWhite > 0.005 && rOff < rWhite * 0.3, buf);
    }
    {
        // 30 Mix-OscA/B, 31 Mix-RM, 32 Mix-Ext (silent, documented)
        setupClean(proc);
        double rOn = noteRms(69);
        setDevRaw(proc, 30, 0.0f);
        double rOff = noteRms(69);
        std::snprintf(buf, sizeof(buf), "rms %.4f -> %.4f", rOn, rOff);
        audit("d30 Mix-OscA/B", rOn > 0.005 && rOff < rOn * 0.3, buf);
        setupClean(proc);
        setDevRaw(proc, 30, 0.0f);
        setDevRaw(proc, 31, 0.0f);
        double rRm0 = noteRms(69);
        setDevRaw(proc, 31, 1.0f);
        double rRm1 = noteRms(69);
        std::snprintf(buf, sizeof(buf), "rms rm0=%.4f rm1=%.4f", rRm0, rRm1);
        audit("d31 Mix-RM", rRm1 > 0.003 && rRm0 < rRm1 * 0.3, buf);
        setupClean(proc);
        setDevRaw(proc, 30, 0.0f);
        setDevRaw(proc, 32, 1.0f);
        double rExt = noteRms(69);
        std::snprintf(buf, sizeof(buf), "ext rms=%.4f (no audio input)", rExt);
        audit("d32 Mix-Ext silent in plugin", rExt < 0.002, buf);
    }
    {
        // 34 Bypass: env decays to 0, bypass keeps sounding.
        setupClean(proc);
        setDevRaw(proc, 37, 0.0f);
        setDevRaw(proc, 36, 0.05f);
        setDevRaw(proc, 34, 0.0f);
        double rEnv = rms(renderNote(proc, 69, 1.6), 1.0, 1.5);
        setDevRaw(proc, 34, 1.0f);
        double rByp = rms(renderNote(proc, 69, 1.6), 1.0, 1.5);
        std::snprintf(buf, sizeof(buf), "late rms env=%.4f bypass=%.4f", rEnv, rByp);
        audit("d34 Bypass amp", rByp > 0.005 && rEnv < rByp * 0.3, buf);
    }

    // --- Envelope (35..40, 46..48) ------------------------------
    {
        setupClean(proc);
        setDevRaw(proc, 35, 0.0f);
        double rFast = rms(renderNote(proc, 69, 0.6), 0.0, 0.02);
        setupClean(proc);
        setDevRaw(proc, 35, 1.0f);
        double rSlow = rms(renderNote(proc, 69, 0.6), 0.0, 0.02);
        std::snprintf(buf, sizeof(buf), "early rms atk0=%.4f atk1=%.4f", rFast, rSlow);
        audit("d35 Attack", rFast > rSlow * 2.0, buf);
    }
    {
        setupClean(proc);
        setDevRaw(proc, 37, 0.0f);
        setDevRaw(proc, 36, 0.0f);
        double rFast = rms(renderNote(proc, 69, 1.2), 0.5, 1.0);
        setDevRaw(proc, 36, 0.5f);
        double rSlow = rms(renderNote(proc, 69, 1.2), 0.5, 1.0);
        std::snprintf(buf, sizeof(buf), "mid rms dec0=%.4f dec.5=%.4f", rFast, rSlow);
        audit("d36 Decay", rSlow > rFast * 2.0, buf);
    }
    {
        setupClean(proc);
        setDevRaw(proc, 36, 0.05f);
        setDevRaw(proc, 37, 0.0f);
        double r0 = rms(renderNote(proc, 69, 1.2), 0.7, 1.1);
        setDevRaw(proc, 37, 1.0f);
        double r1 = rms(renderNote(proc, 69, 1.2), 0.7, 1.1);
        std::snprintf(buf, sizeof(buf), "late rms sus0=%.4f sus1=%.4f", r0, r1);
        audit("d37 Sustain", r1 > 0.005 && r0 < r1 * 0.3, buf);
    }
    {
        setupClean(proc);
        auto tail = [&](float rel) {
            setDevRaw(proc, 38, rel);
            auto x = render(proc, 1.6,
                {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                 {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 69)}});
            return rms(x, 0.9, 1.4);
        };
        double rFast = tail(0.0f);
        double rSlow = tail(0.5f);
        std::snprintf(buf, sizeof(buf), "tail rms rel0=%.4f rel.5=%.4f", rFast, rSlow);
        audit("d38 Release", rSlow > rFast * 2.0, buf);
    }
    {
        // 39 EnvType AR/ASR/ADSD/ADSR
        setupClean(proc);
        setDevRaw(proc, 36, 0.05f);
        setDevRaw(proc, 37, 1.0f);
        setDevRaw(proc, 38, 0.05f);
        setDevRaw(proc, 39, 0.0f); // AR: sustain ignored
        double rAr = rms(renderNote(proc, 69, 1.2), 0.7, 1.1);
        setDevRaw(proc, 39, 1.0f); // ASR: full sustain
        double rAsr = rms(renderNote(proc, 69, 1.2), 0.7, 1.1);
        setDevRaw(proc, 37, 0.0f);
        setDevRaw(proc, 39, 3.0f); // ADSR sustain 0
        double rAdsr = rms(renderNote(proc, 69, 1.2), 0.7, 1.1);
        // ADSD release=decay: long decay, short release knob,
        // tail after note-off stays long.
        setDevRaw(proc, 36, 0.5f);
        setDevRaw(proc, 37, 1.0f);
        setDevRaw(proc, 38, 0.0f);
        setDevRaw(proc, 39, 2.0f);
        auto x = render(proc, 1.6,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        double rAdsdTail = rms(x, 0.9, 1.4);
        std::snprintf(buf, sizeof(buf), "AR=%.4f ASR=%.4f ADSR=%.4f ADSDtail=%.4f",
                      rAr, rAsr, rAdsr, rAdsdTail);
        audit("d39 EnvType AR/ASR/ADSD/ADSR",
              rAsr > 0.005 && rAr < rAsr * 0.3 && rAdsr < rAsr * 0.3
                  && rAdsdTail > 0.003, buf);
    }
    {
        // 40 Velocity rocker
        setupClean(proc);
        setDevRaw(proc, 40, 1.0f);
        double rLow = rms(renderNote(proc, 69, 1.0, 0.2f), 0.3, 0.9);
        double rHigh = rms(renderNote(proc, 69, 1.0, 1.0f), 0.3, 0.9);
        setDevRaw(proc, 40, 0.0f);
        double rOffLow = rms(renderNote(proc, 69, 1.0, 0.2f), 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "vel on %.4f/%.4f off-low=%.4f",
                      rLow, rHigh, rOffLow);
        audit("d40 Velocity tracking",
              rHigh > rLow * 2.0 && rOffLow > rLow * 2.0, buf);
    }
    {
        // 46 TriggerKBD = rezero: legato restrike starts lower.
        auto restrike = [&](float trig) {
            setupClean(proc);
            setDevRaw(proc, 35, 0.2f); // slow attack
            setDevRaw(proc, 46, trig);
            auto x = render(proc, 1.4,
                {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                 {(int) (0.8 * kSr), juce::MidiMessage::noteOn(1, 71, 0.9f)}});
            return rms(x, 0.82, 0.95);
        };
        double rNo = restrike(0.0f);
        double rRezero = restrike(1.0f);
        std::snprintf(buf, sizeof(buf), "restrike rms rezero0=%.4f rezero1=%.4f",
                      rNo, rRezero);
        audit("d46 TriggerKBD rezero", rRezero < rNo * 0.8, buf);
    }
    for (int which = 0; which < 2; ++which)
    {
        // 47 TriggerLFO-X / 48 TriggerLFO-Y: env pulses repeat.
        setupClean(proc);
        setDevRaw(proc, 37, 0.0f);
        setDevRaw(proc, 36, 0.15f);
        setDevRaw(proc, 0, 1.0f);
        if (which == 0)
        {
            setDevRaw(proc, 1, 3.0f);  // X square
            setDevRaw(proc, 2, 0.62f);
        }
        else
        {
            setDevRaw(proc, 5, 0.0f);  // Y tri
            setDevRaw(proc, 4, 0.62f);
        }
        double rOff = rms(renderNote(proc, 69, 2.0), 1.2, 1.9);
        setDevRaw(proc, which == 0 ? 47 : 48, 1.0f);
        double rOn = rms(renderNote(proc, 69, 2.0), 1.2, 1.9);
        char name[64];
        std::snprintf(name, sizeof(name), "d%d TriggerLFO-%c",
                      which == 0 ? 47 : 48, which == 0 ? 'X' : 'Y');
        std::snprintf(buf, sizeof(buf), "late rms off=%.4f on=%.4f", rOff, rOn);
        audit(name, rOn > 0.003 && rOn > rOff * 2.0, buf);
    }

    // --- Filter (41,42,49,50,51) --------------------------------
    {
        setupClean(proc);
        setDevRaw(proc, 41, 0.05f);
        double bLow = noteBright(69);
        double rLow = noteRms(69);
        setDevRaw(proc, 41, 0.95f);
        double bHigh = noteBright(69);
        std::snprintf(buf, sizeof(buf), "bright cut.05=%.3f cut.95=%.3f rmsLow=%.4f",
                      bLow, bHigh, rLow);
        audit("d41 VCF-Cutoff", bHigh > bLow + 0.05, buf);
    }
    {
        setupClean(proc);
        setDevRaw(proc, 41, 0.45f);
        setDevRaw(proc, 42, 0.0f);
        double b0 = noteBright(69);
        double r0 = noteRms(69);
        setDevRaw(proc, 42, 0.95f);
        double b1 = noteBright(69);
        double r1 = noteRms(69);
        std::snprintf(buf, sizeof(buf), "bright res0=%.3f res.95=%.3f rms %.4f->%.4f",
                      b0, b1, r0, r1);
        audit("d42 VCF-Res",
              std::abs(b1 - b0) > 0.02 || std::abs(r1 - r0) > r0 * 0.2, buf);
    }
    {
        // 43/44/45 direct outputs (bypass filter+env)
        setupClean(proc);
        setDevRaw(proc, 30, 0.0f);
        setDevRaw(proc, 37, 0.0f);
        setDevRaw(proc, 36, 0.05f);
        double rNone = rms(renderNote(proc, 69, 1.2), 0.7, 1.1);
        setDevRaw(proc, 43, 1.0f);
        double rA = rms(renderNote(proc, 69, 1.2), 0.7, 1.1);
        setDevRaw(proc, 43, 0.0f);
        setDevRaw(proc, 44, 1.0f);
        double rB = rms(renderNote(proc, 69, 1.2), 0.7, 1.1);
        setDevRaw(proc, 44, 0.0f);
        setDevRaw(proc, 45, 1.0f);
        double rRm = rms(renderNote(proc, 69, 1.2), 0.7, 1.1);
        std::snprintf(buf, sizeof(buf), "direct none=%.4f A=%.4f B=%.4f RM=%.4f",
                      rNone, rA, rB, rRm);
        audit("d43 Direct-OscA", rA > 0.005 && rNone < rA * 0.3, buf);
        audit("d44 Direct-OscB", rB > 0.005, buf);
        audit("d45 Direct-Ringmod", rRm > 0.003, buf);
    }
    {
        // 49 Filter-FM-ADSR
        setupClean(proc);
        setDevRaw(proc, 41, 0.3f);
        double b0 = noteBright(69);
        setDevRaw(proc, 49, 0.5f);
        double b1 = noteBright(69);
        std::snprintf(buf, sizeof(buf), "bright fm0=%.3f fm.5=%.3f", b0, b1);
        audit("d49 Filter-FM-ADSR", b1 > b0 + 0.02, buf);
    }
    {
        // 50 Filter-FM-KBD: Bristol coff = keyTrk*cutoff*4*cfreq/sr
        // (filter.c) - cutoff tracks pitch, much lower than the
        // untracked curve at these settings.
        setupClean(proc);
        setDevRaw(proc, 41, 1.0f);
        setDevRaw(proc, 50, 0.0f);
        double bOff81 = brightness(renderNote(proc, 81, 1.0), 0.3, 0.9);
        double bOff57 = brightness(renderNote(proc, 57, 1.0), 0.3, 0.9);
        setDevRaw(proc, 50, 1.0f);
        double bOn81 = brightness(renderNote(proc, 81, 1.0), 0.3, 0.9);
        double bOn57 = brightness(renderNote(proc, 57, 1.0), 0.3, 0.9);
        std::snprintf(buf, sizeof(buf),
                      "bright off57=%.3f off81=%.3f on57=%.3f on81=%.3f",
                      bOff57, bOff81, bOn57, bOn81);
        // Bristol coff = keyTrk*cutoff*4*cfreq/sr: engaging KBD
        // darkens vs the untracked curve, and the tracked cutoff
        // rises with pitch (81 brighter than 57).
        audit("d50 Filter-FM-KBD tracks pitch",
              bOn81 < bOff81 - 0.02 && bOn81 > bOn57 + 0.02, buf);
    }
    {
        // 51 Filter-FM-X/Y
        setupClean(proc);
        setDevRaw(proc, 41, 0.4f);
        setDevRaw(proc, 0, 1.0f);
        setDevRaw(proc, 2, 0.62f);
        double r0 = rmsSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        setDevRaw(proc, 51, 0.5f);
        double r1 = rmsSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "rmsSpread fm0=%.4f fm.5=%.4f", r0, r1);
        audit("d51 Filter-FM-X/Y", r1 > r0 + 0.002, buf);
    }
    {
        // 52/53 LFO Multi: mono, no audible difference (documented)
        setupClean(proc);
        double r0 = noteRms(69);
        setDevRaw(proc, 52, 1.0f);
        setDevRaw(proc, 53, 1.0f);
        double r1 = noteRms(69);
        std::snprintf(buf, sizeof(buf), "rms %.4f -> %.4f", r0, r1);
        audit("d52/d53 LFO-Multi mono no-diff",
              std::abs(r1 - r0) < r0 * 0.05, buf);
    }

    // --- FX reverb (55..58) -------------------------------------
    {
        auto tailRms = [&](float delay, float fb, float xo, float wet) {
            setupClean(proc);
            setDevRaw(proc, 55, delay);
            setDevRaw(proc, 56, fb);
            setDevRaw(proc, 57, xo);
            setDevRaw(proc, 58, wet);
            setDevRaw(proc, 38, 0.0f);
            auto x = render(proc, 2.2,
                {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                 {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 69)}});
            return rms(x, 1.2, 2.1);
        };
        double rWet0 = tailRms(0.5f, 0.8f, 0.5f, 0.0f);
        double rWet1 = tailRms(0.5f, 0.8f, 0.5f, 1.0f);
        std::snprintf(buf, sizeof(buf), "tail wet0=%.5f wet1=%.5f", rWet0, rWet1);
        audit("d58 FX-4 reverb wet", rWet1 > 0.001 && rWet1 > rWet0 * 3.0, buf);
        double rFb0 = tailRms(0.5f, 0.0f, 0.5f, 1.0f);
        std::snprintf(buf, sizeof(buf), "tail fb0=%.5f fb.8=%.5f", rFb0, rWet1);
        audit("d56 FX-2 reverb feedback", rWet1 > rFb0 * 1.5, buf);
        double rDelay0 = tailRms(0.05f, 0.8f, 0.5f, 1.0f);
        double rDelay1 = tailRms(1.0f, 0.8f, 0.5f, 1.0f);
        std::snprintf(buf, sizeof(buf), "tail delay.05=%.5f delay1=%.5f",
                      rDelay0, rDelay1);
        audit("d55 FX-1 reverb delay",
              std::abs(rDelay1 - rDelay0) > 0.0005, buf);
        double rXo0 = tailRms(0.5f, 0.8f, 0.0f, 1.0f);
        double rXo1 = tailRms(0.5f, 0.8f, 1.0f, 1.0f);
        std::snprintf(buf, sizeof(buf), "tail xo0=%.5f xo1=%.5f", rXo0, rXo1);
        audit("d57 FX-3 reverb crossover",
              std::abs(rXo1 - rXo0) > 0.0003, buf);
    }

    // --- Glide / volume / global --------------------------------
    {
        // Glide: OscB glides, OscA does not.
        auto glidePitch = [&](float genAB, float glide) {
            setupClean(proc);
            setDevRaw(proc, 26, genAB);
            setNamed(proc, "glide", glide);
            auto x = render(proc, 1.4,
                {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                 {(int) (0.6 * kSr), juce::MidiMessage::noteOn(1, 81, 0.9f)}});
            return measurePitch(x, 0.65, 0.85);
        };
        double fBGlide = glidePitch(1.0f, 1.0f);
        double fBNo = glidePitch(1.0f, 0.0f);
        double fAGlide = glidePitch(0.0f, 1.0f);
        std::snprintf(buf, sizeof(buf), "oscB glide=%.0f noglide=%.0f oscA glide=%.0f",
                      fBGlide, fBNo, fAGlide);
        audit("glide OscB only",
              fBGlide < 700.0 && std::abs(fBNo - 880.0) < 40.0
                  && std::abs(fAGlide - 880.0) < 40.0, buf);
    }
    {
        setupClean(proc);
        setNamed(proc, "volume", 0.25f);
        double rLow = noteRms(69);
        setNamed(proc, "volume", 1.0f);
        double rHigh = noteRms(69);
        std::snprintf(buf, sizeof(buf), "rms vol.25=%.4f vol1=%.4f", rLow, rHigh);
        audit("volume master", rHigh > rLow * 2.5, buf);
    }
    {
        setupClean(proc);
        setNamed(proc, "global", 0.0f);
        double fDn = notePitch(69);
        setNamed(proc, "global", 1.0f);
        double fUp = notePitch(69);
        std::snprintf(buf, sizeof(buf), "pitch global0=%.0f global1=%.0f", fDn, fUp);
        audit("global tune +-1st",
              std::abs(fDn - 415.0) < 15.0 && std::abs(fUp - 466.0) < 15.0, buf);
    }

    // --- Performance: pedal, CC120/123, panic, fallback, bend ---
    {
        setupClean(proc);
        auto x = render(proc, 1.8,
            {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 69)},
             {(int) (1.0 * kSr), juce::MidiMessage::controllerEvent(1, 64, 0)}});
        double rHeld = rms(x, 0.6, 0.95);
        double rAfter = rms(x, 1.4, 1.75);
        std::snprintf(buf, sizeof(buf), "pedal held=%.4f after=%.5f", rHeld, rAfter);
        audit("sustain pedal", rHeld > 0.005 && rAfter < 0.002, buf);
    }
    {
        setupClean(proc);
        auto x = render(proc, 1.4,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.5 * kSr), juce::MidiMessage::controllerEvent(1, 123, 0)}});
        double r = rms(x, 1.0, 1.35);
        std::snprintf(buf, sizeof(buf), "after CC123 rms=%.5f", r);
        audit("CC123 all notes off", r < 0.002, buf);
        auto y = render(proc, 1.2,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.5 * kSr), juce::MidiMessage::controllerEvent(1, 120, 0)}});
        double r2 = rms(y, 0.55, 1.1);
        std::snprintf(buf, sizeof(buf), "after CC120 rms=%.5f", r2);
        audit("CC120 all sound off", r2 < 0.002, buf);
    }
    {
        setupClean(proc);
        renderNote(proc, 69, 0.5);
        proc.requestPanic();
        double r = rms(render(proc, 0.8, {}), 0.1, 0.7);
        std::snprintf(buf, sizeof(buf), "after panic rms=%.5f", r);
        audit("panic (editor close)", r < 0.002, buf);
    }
    {
        // Last-note priority + held fallback + pitch thru release.
        setupClean(proc);
        auto x = render(proc, 1.8,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr), juce::MidiMessage::noteOn(1, 81, 0.9f)},
             {(int) (0.9 * kSr), juce::MidiMessage::noteOff(1, 81)},
             {(int) (1.3 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        double fLast = measurePitch(x, 0.55, 0.85);
        double fFallback = measurePitch(x, 1.0, 1.25);
        std::snprintf(buf, sizeof(buf), "last=%.0f fallback=%.0f", fLast, fFallback);
        audit("mono last-note + fallback",
              std::abs(fLast - 880.0) < 40.0
                  && std::abs(fFallback - 440.0) < 25.0, buf);
        setDevRaw(proc, 38, 0.4f);
        auto y = render(proc, 1.6,
            {{0, juce::MidiMessage::noteOn(1, 81, 0.9f)},
             {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 81)}});
        double fRel = measurePitch(y, 0.6, 1.1);
        std::snprintf(buf, sizeof(buf), "release pitch=%.0f", fRel);
        audit("pitch kept through release", std::abs(fRel - 880.0) < 60.0, buf);
    }
    {
        setupClean(proc);
        auto x = render(proc, 1.0,
            {{0, juce::MidiMessage::pitchWheel(1, 16383)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double f = measurePitch(x, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "bend max pitch=%.0f", f);
        audit("pitch bend +2st", std::abs(f - 494.0) < 20.0, buf);
        render(proc, 0.3,
               {{0, juce::MidiMessage::pitchWheel(1, 8192)},
                {0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
    }

    std::printf("AUDIT SUMMARY %d/%d passed\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
