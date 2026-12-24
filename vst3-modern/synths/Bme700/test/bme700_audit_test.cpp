/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// bme700_audit_test.cpp - Bristol - BME-700 audit.
// Every Brighton panel device: dispatch (real Brighton mouse
// probe) -> APVTS parameter -> measured DSP effect. Bristol
// originals (brightonBME700.c / bristolbme700.c /
// BME700*.mem) are ground truth. Run from the synth folder
// so bitmaps/ is found:
//   ./BristolBme700Tests [bitmapRoot]
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/BrightonBridge.h"
#include "../Source/BitmapManifest.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

static int failures = 0;
static int checks = 0;
static void audit(const char* what, bool ok, const char* detail)
{
    ++checks;
    std::printf("AUDIT %-42s %s %s\n", what, ok ? "WORKS" : "BROKEN", detail);
    if (!ok)
    {
        ++failures;
    }
}
static constexpr double kSr = 44100.0;
static constexpr int kBlock = 512;
static constexpr double kPi = 3.14159265358979;
static char buf[256];

struct Event
{
    int at;
    juce::MidiMessage msg;
};
static std::vector<float> renderStereo(Bme700Processor& p, double seconds, std::vector<Event> events, int ch)
{
    const int total = (int) (seconds * kSr);
    std::vector<float> out;
    out.reserve((size_t) total);
    int pos = 0;
    while (pos < total)
    {
        const int n = std::min(kBlock, total - pos);
        juce::AudioBuffer<float> b(2, n);
        juce::MidiBuffer midi;
        for (auto& e : events)
        {
            if (e.at >= pos && e.at < pos + n)
            {
                midi.addEvent(e.msg, e.at - pos);
            }
        }
        p.processBlock(b, midi);
        out.insert(out.end(), b.getReadPointer(ch), b.getReadPointer(ch) + n);
        pos += n;
    }
    return out;
}
static std::vector<float> render(Bme700Processor& p, double seconds, std::vector<Event> events)
{
    return renderStereo(p, seconds, events, 0);
}
static std::vector<float> renderNote(Bme700Processor& p, int note, double seconds, float vel = 0.9f)
{
    return render(p, seconds, {{0, juce::MidiMessage::noteOn(1, note, vel)}});
}
static void renderBoth(Bme700Processor& p, double seconds, std::vector<Event> events, std::vector<float>& outL,
                       std::vector<float>& outR)
{
    const int total = (int) (seconds * kSr);
    outL.clear();
    outR.clear();
    int pos = 0;
    while (pos < total)
    {
        const int n = std::min(kBlock, total - pos);
        juce::AudioBuffer<float> b(2, n);
        juce::MidiBuffer midi;
        for (auto& e : events)
        {
            if (e.at >= pos && e.at < pos + n)
            {
                midi.addEvent(e.msg, e.at - pos);
            }
        }
        p.processBlock(b, midi);
        outL.insert(outL.end(), b.getReadPointer(0), b.getReadPointer(0) + n);
        outR.insert(outR.end(), b.getReadPointer(1), b.getReadPointer(1) + n);
        pos += n;
    }
}
static void setDevRaw(Bme700Processor& p, int i, float raw)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    if (auto* param = p.apvts.getParameter(id))
    {
        param->setValueNotifyingHost(param->convertTo0to1(raw));
    }
}
static float rawDev(Bme700Processor& p, int i)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    return p.apvts.getRawParameterValue(id)->load();
}
// Clean baseline: 8' strand, LFO PWM/vibrato/tremolo,
// both envs ASR, resonator+main filter, some noise.
static void setupClean(Bme700Processor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    for (int i = 0; i < 77; ++i)
    {
        setDevRaw(p, i, 0.0f);
    }
    setDevRaw(p, 1, 0.55f);  // Mod1 Rate (~9 Hz)
    setDevRaw(p, 2, 0.60f);  // Mod2 Rate
    setDevRaw(p, 4, 1.01f);  // Mod1/Env = Mod1 (LFO vib)
    setDevRaw(p, 5, 0.5f);   // ModMix
    setDevRaw(p, 7, 1.01f);  // Tri/Square = tri
    setDevRaw(p, 9, 0.5f);   // VCO PW
    setDevRaw(p, 10, 0.3f);  // VCO Vibrato
    setDevRaw(p, 11, 0.5f);  // VCO Shape
    setDevRaw(p, 15, 1.01f); // VCO 8'
    setDevRaw(p, 17, 0.85f); // Mix Noise/VCO
    setDevRaw(p, 21, 1.01f); // Res 4
    setDevRaw(p, 22, 1.01f); // Res 8
    setDevRaw(p, 24, 1.01f); // Env1 ASR
    setDevRaw(p, 25, 0.05f);
    setDevRaw(p, 26, 0.4f);
    setDevRaw(p, 27, 1.01f); // Env2 ASR
    setDevRaw(p, 28, 0.05f);
    setDevRaw(p, 29, 0.4f);
    setDevRaw(p, 30, 0.5f);  // VCF Env Mix
    setDevRaw(p, 31, 0.5f);  // VCA Env Mix
    setDevRaw(p, 32, 0.5f);  // Filt Resonace
    setDevRaw(p, 33, 0.55f); // Filt Cutoff
    setDevRaw(p, 34, 0.6f);  // Filt Env
    setDevRaw(p, 35, 0.5f);  // Filt ModMix
    setDevRaw(p, 36, 1.01f); // F-Mod tri
    setDevRaw(p, 37, 1.01f); // F-Mod1
    setDevRaw(p, 39, 0.4f);  // Mix VCF/Res
    setDevRaw(p, 40, 0.7f);  // VCA ModMix
    setDevRaw(p, 41, 1.01f); // VCA Mod1
    setDevRaw(p, 42, 1.01f); // VCA Mod tri
    setDevRaw(p, 48, 0.5f);  // opts footage detune
    setDevRaw(p, 51, 0.3f);  // opts noise filter
    setDevRaw(p, 52, 0.6f);
    setDevRaw(p, 53, 0.5f);
    setDevRaw(p, 54, 0.3f);
    setDevRaw(p, 55, 0.8f);
    setDevRaw(p, 56, 1.0f);
    setDevRaw(p, 58, 0.9f);
    setDevRaw(p, 59, 1.0f);
    setDevRaw(p, 61, 0.9f);
    setDevRaw(p, 62, 0.5f); // opts tracking amount
    setDevRaw(p, 63, 0.5f); // opts filter remix
    setDevRaw(p, 75, 0.5f); // Tuning
    setDevRaw(p, 76, 0.8f); // Volume
    render(p, 0.3,
           {{0, juce::MidiMessage::controllerEvent(1, 120, 0)},
            {0, juce::MidiMessage::controllerEvent(1, 64, 0)},
            {0, juce::MidiMessage::pitchWheel(1, 8192)}});
}
static double rms(const std::vector<float>& x, double a, double b)
{
    const int i0 = (int) (a * kSr);
    const int i1 = std::min((int) x.size(), (int) (b * kSr));
    if (i1 <= i0)
    {
        return 0.0;
    }
    double s = 0.0;
    for (int i = i0; i < i1; ++i)
    {
        s += (double) x[(size_t) i] * x[(size_t) i];
    }
    return std::sqrt(s / (i1 - i0));
}
static double goertzel(const std::vector<float>& x, double freq, double a, double b)
{
    const int i0 = (int) (a * kSr);
    const int i1 = std::min((int) x.size(), (int) (b * kSr));
    const double w = 2.0 * kPi * freq / kSr;
    const double coeff = 2.0 * std::cos(w);
    double s0 = 0, s1 = 0, s2 = 0;
    for (int i = i0; i < i1; ++i)
    {
        s0 = x[(size_t) i] + coeff * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    return std::sqrt(std::max(0.0, s1 * s1 + s2 * s2 - coeff * s1 * s2)) / std::max(1, i1 - i0);
}
static double measurePitch(const std::vector<float>& x, double a, double b)
{
    const int i0 = (int) (a * kSr);
    const int i1 = std::min((int) x.size(), (int) (b * kSr));
    if (i1 - i0 < 512)
    {
        return 0.0;
    }
    double mean = 0.0;
    for (int i = i0; i < i1; ++i)
    {
        mean += x[(size_t) i];
    }
    mean /= (i1 - i0);
    const int minLag = (int) (kSr / 2400.0);
    const int maxLag = (int) (kSr / 40.0);
    std::vector<double> corrs((size_t) maxLag + 1, -1e30);
    double best = -1e30;
    for (int lag = minLag; lag <= maxLag; ++lag)
    {
        double corr = 0.0;
        for (int i = i0; i + lag < i1; ++i)
        {
            corr += (x[(size_t) i] - mean) * (x[(size_t) i + lag] - mean);
        }
        corrs[(size_t) lag] = corr;
        best = std::max(best, corr);
    }
    int bestLag = minLag;
    for (int lag = minLag; lag <= maxLag; ++lag)
    {
        if (corrs[(size_t) lag] >= best)
        {
            bestLag = lag;
            break;
        }
    }
    while (bestLag / 2 >= minLag)
    {
        const int half = bestLag / 2;
        double halfBest = -1e30;
        int halfLag = half;
        for (int lag = std::max(minLag, half - 2); lag <= std::min(maxLag, half + 2); ++lag)
        {
            if (corrs[(size_t) lag] > halfBest)
            {
                halfBest = corrs[(size_t) lag];
                halfLag = lag;
            }
        }
        if (halfBest < best * 0.9)
        {
            break;
        }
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
        double f = measurePitch(x, a + (b - a) * s / 8.0, a + (b - a) * (s + 1) / 8.0);
        if (f > 0.0)
        {
            lo = std::min(lo, f);
            hi = std::max(hi, f);
        }
    }
    return hi > lo ? hi - lo : 0.0;
}
static double rmsSpread(const std::vector<float>& x, double a, double b)
{
    double lo = 1e9, hi = 0.0;
    for (int sgm = 0; sgm < 16; ++sgm)
    {
        double r = rms(x, a + (b - a) * sgm / 16.0, a + (b - a) * (sgm + 1) / 16.0);
        lo = std::min(lo, r);
        hi = std::max(hi, r);
    }
    return hi > lo ? hi - lo : 0.0;
}
static double diffRms(const std::vector<float>& a, const std::vector<float>& b, double t0, double t1)
{
    const int i0 = (int) (t0 * kSr);
    const int i1 = std::min({(int) a.size(), (int) b.size(), (int) (t1 * kSr)});
    double s = 0.0;
    for (int i = i0; i < i1; ++i)
    {
        double d = a[(size_t) i] - b[(size_t) i];
        s += d * d;
    }
    return std::sqrt(s / std::max(1, i1 - i0));
}

// Brighton panel probe -------------------------------------------------
static void* g_win = nullptr;
static Bme700Processor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
    {
        g_proc->handleBrightonMsg(controller, oper, value);
    }
}
// Device centres in Brighton window pixels (800x417), from
// brightonBME700.c panel geometry (1000-scale):
//  main/opts panel (22,0,956,600), mods (22,600,150,350).
// type 0=rotary 2=button. Index = memory device
// (75 Tuning, 76 Volume on main panel).
struct DevXY
{
    int index;
    int x, y;
    int type;
};
static const DevXY kMainXY[] = {
    {0, 62, 42, 2},    {1, 114, 41, 0},   {2, 164, 41, 0},   {3, 211, 42, 2},   {4, 88, 97, 2},    {5, 139, 96, 0},
    {6, 198, 97, 2},   {7, 220, 97, 2},   {8, 64, 158, 0},   {9, 114, 158, 0},  {10, 164, 158, 0}, {11, 164, 213, 0},
    {12, 62, 213, 2},  {13, 98, 213, 2},  {14, 124, 213, 2}, {15, 198, 213, 2}, {16, 220, 213, 2}, {17, 343, 41, 0},
    {18, 341, 158, 2}, {19, 295, 213, 2}, {20, 318, 213, 2}, {21, 341, 213, 2}, {22, 364, 213, 2}, {23, 387, 213, 2},
    {24, 470, 42, 2},  {25, 522, 41, 0},  {26, 572, 41, 0},  {27, 654, 42, 2},  {28, 706, 41, 0},  {29, 756, 41, 0},
    {30, 522, 96, 0},  {31, 706, 96, 0},  {32, 473, 158, 0}, {33, 522, 158, 0}, {34, 572, 158, 0}, {35, 572, 213, 0},
    {36, 470, 213, 2}, {37, 502, 213, 2}, {38, 529, 213, 2}, {39, 656, 158, 0}, {40, 756, 158, 0}, {41, 681, 213, 2},
    {42, 731, 213, 2}, {75, 213, 158, 0}, {76, 706, 158, 0},
};
static const DevXY kOptsXY[] = {
    {43, 62, 42, 2},   {44, 100, 42, 2},  {45, 173, 42, 2},  {46, 211, 42, 2},  {48, 114, 158, 0}, {49, 62, 158, 2},
    {50, 324, 42, 2},  {51, 374, 41, 0},  {52, 313, 158, 0}, {53, 374, 158, 0}, {54, 313, 213, 0}, {55, 374, 213, 0},
    {56, 470, 42, 2},  {57, 516, 42, 2},  {58, 572, 41, 0},  {59, 654, 42, 2},  {60, 700, 42, 2},  {61, 756, 41, 0},
    {62, 473, 158, 0}, {63, 522, 158, 0}, {64, 294, 42, 2},
};
static void clickXY(int x, int y)
{
    bjMouse(g_win, 0, x, y, 1);
    bjMouse(g_win, 1, x, y, 1);
}
static void dragKnobXY(int cx, int cy, bool up)
{
    const int r = 6;
    bjMouse(g_win, 0, cx - r, cy + (up ? r : -r), 1);
    for (int i = 1; i <= 8; ++i)
    {
        double ang = (up ? -0.75 : 0.75) * kPi + (up ? 1.5 : -1.5) * kPi * i / 8.0;
        bjMouse(g_win, 2, cx + (int) (r * std::sin(ang)), cy - (int) (r * std::cos(ang)), 1);
    }
    bjMouse(g_win, 1, cx + r, cy + (up ? r : -r), 1);
}
static void panelOf(int index, int& panel, int& dev)
{
    if (index < 43)
    {
        panel = 0;
        dev = index;
    }
    else if (index < 75)
    {
        panel = 3;
        dev = index - 43;
    }
    else
    {
        panel = 0;
        dev = index;
    }
}
static void setPanelDev(Bme700Processor& p, int index, float value)
{
    int panel, dev;
    panelOf(index, panel, dev);
    p.syncingToGui = true;
    bjSetDevicePanel(g_win, panel, dev, value);
    p.syncingToGui = false;
    setDevRaw(p, index, value);
}
static long fbChecksum()
{
    int w = 0, h = 0;
    const uint32_t* fb = bjFramebuffer(&w, &h);
    long s = 0;
    for (int i = 0; i < w * h; ++i)
    {
        s += (long) (fb[i] & 0x00ffffffu) & 0xff;
    }
    return s;
}
static bool isSwitch(int i)
{
    static const int sw[] = {0,  3,  4,  6,  7,  12, 13, 14, 15, 16, 18, 19, 20, 21, 22, 23, 24,
                             27, 36, 37, 38, 41, 42, 43, 44, 45, 46, 49, 50, 56, 57, 59, 60, 64};
    for (int s : sw)
    {
        if (s == i)
        {
            return true;
        }
    }
    return false;
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRoot = argc > 1 ? argv[1] : ".";
    Bme700Processor proc;
    g_proc = &proc;
    proc.setPlayConfigDetails(0, 2, kSr, kBlock);
    proc.prepareToPlay(kSr, kBlock);

    // --- Bitmap manifest vs BinaryData ------------------
    {
        int ok = 0;
        const int total = (int) (sizeof(kBjBitmaps) / sizeof(kBjBitmaps[0]));
        for (const auto& b : kBjBitmaps)
        {
            int size = 0;
            const char* data = BinaryData::getNamedResource(b.symbol, size);
            if (data != nullptr && size > 0)
            {
                ++ok;
            }
            else
            {
                std::printf("  missing bitmap symbol %s (%s)\n", b.symbol, b.relPath);
            }
        }
        std::snprintf(buf, sizeof(buf), "extractable %d/%d", ok, total);
        audit("bitmap manifest == BinaryData", ok == total, buf);
    }

    // --- Defaults = BME7001.mem -------------------------
    {
        Bme700Voice::Params d;
        bool ok = true;
        int badDev = -1;
        for (int i = 0; i < 77; ++i)
        {
            if (std::abs(rawDev(proc, i) - d.d[(size_t) i]) > 0.001f)
            {
                ok = false;
                badDev = i;
            }
        }
        std::snprintf(buf, sizeof(buf), "badDev=%d cutoff=%.3f vol=%.3f", badDev, rawDev(proc, 33), rawDev(proc, 76));
        audit("defaults = BME7001.mem + tune/vol", ok, buf);
        auto x = renderNote(proc, 69, 1.6);
        double r = rms(x, 0.05, 1.2);
        double peak = 0.0;
        for (float s : x)
        {
            peak = std::max(peak, (double) std::abs(s));
        }
        std::snprintf(buf, sizeof(buf), "rms=%.4f peak=%.3f pitch=%.1f", r, peak, measurePitch(x, 0.05, 0.5));
        audit("factory slot1 sounds at startup", r > 0.005 && peak < 1.5, buf);
        double idle = rms(render(proc, 0.5, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}}), 0.2, 0.5);
        std::snprintf(buf, sizeof(buf), "idle rms=%.6f", idle);
        audit("idle silence (not rendered)", idle < 0.001, buf);
    }

    // --- Brighton panel ---------------------------------
    bjSetMidiCallback(&brightonCb);
    bjInitSynth();
    proc.syncingToGui = true;
    g_win = bjCreate(bitmapRoot);
    proc.syncingToGui = false;
    std::snprintf(buf, sizeof(buf), "win=%p fb=%ld", g_win, fbChecksum());
    audit("brighton panel create", g_win != nullptr, buf);
    if (g_win == nullptr)
    {
        std::printf("AUDIT SUMMARY %d/%d passed\n", checks - failures, checks);
        return 1;
    }
    bjPump(g_win);
    audit("panel framebuffer painted", fbChecksum() != 0, "");
    for (int i = 0; i < 77; ++i)
    {
        setPanelDev(proc, i, rawDev(proc, i));
    }

    auto probe = [&](const DevXY& dxy) {
        const float start = isSwitch(dxy.index) ? 0.0f : 0.2f;
        setPanelDev(proc, dxy.index, start);
        const float before = rawDev(proc, dxy.index);
        if (dxy.type == 2)
        {
            clickXY(dxy.x, dxy.y);
        }
        else
        {
            dragKnobXY(dxy.x, dxy.y, true);
        }
        const float after = rawDev(proc, dxy.index);
        char name[64];
        std::snprintf(name, sizeof(name), "mouse probe d%d", dxy.index);
        std::snprintf(buf, sizeof(buf), "%.3f -> %.3f @(%d,%d)", before, after, dxy.x, dxy.y);
        audit(name, std::abs(after - before) > 0.01f, buf);
    };
    for (const auto& dxy : kMainXY)
    {
        probe(dxy);
    }

    // Opts toggle (mods panel index 11), probe opts, back.
    {
        long before = fbChecksum();
        clickXY(118, 360);
        long after = fbChecksum();
        std::snprintf(buf, sizeof(buf), "fb %ld -> %ld", before, after);
        audit("opts panel toggle", before != after, buf);
    }
    for (const auto& dxy : kOptsXY)
    {
        probe(dxy);
    }
    clickXY(118, 360); // back to main panel
    // Withdrawn opts devices: dispatch probe via panel set.
    for (int i = 47; i < 75; ++i)
    {
        if (i != 47 && i < 65)
        {
            continue;
        }
        setPanelDev(proc, i, 0.2f);
        const float before = rawDev(proc, i);
        int panel, dev;
        panelOf(i, panel, dev);
        bjSetDevicePanel(g_win, panel, dev, 0.8f);
        const float after = rawDev(proc, i);
        char name[64];
        std::snprintf(name, sizeof(name), "dispatch probe d%d (withdrawn)", i);
        std::snprintf(buf, sizeof(buf), "%.3f -> %.3f", before, after);
        audit(name, std::abs(after - before) > 0.01f, buf);
    }

    // --- Memory (mods panel) ----------------------------
    {
        // Select memory 2, single Load: main 43 only.
        clickXY(70, 287);              // memory 2 select
        setPanelDev(proc, 52, 0.123f); // opts marker
        // brightonDoubleClick() is time-only (500 ms):
        // wait so this Load click is a true single click.
        juce::Thread::sleep(650);
        clickXY(46, 360); // Load (single)
        float modmix = rawDev(proc, 5);
        float opts52 = rawDev(proc, 52);
        std::snprintf(buf, sizeof(buf), "d5=%.4f (slot2 0.5398) d52=%.3f (kept)", modmix, opts52);
        audit("memory load single = main only", std::abs(modmix - 0.5398f) < 0.01f && std::abs(opts52 - 0.123f) < 0.01f,
              buf);
        // Double-click Load: all 75 incl opts.
        clickXY(46, 360);
        clickXY(46, 360);
        opts52 = rawDev(proc, 52);
        std::snprintf(buf, sizeof(buf), "d51=%.4f (slot2 0.8006) d52=%.4f (0.9844)", rawDev(proc, 51), opts52);
        audit("memory load double = main+opts",
              std::abs(rawDev(proc, 51) - 0.8006f) < 0.01f && std::abs(opts52 - 0.9844f) < 0.01f, buf);
        // Up button cycles to next occupied (3).
        clickXY(94, 360);
        float shape = rawDev(proc, 11);
        std::snprintf(buf, sizeof(buf), "d11=%.4f (slot3 0.9084)", shape);
        audit("memory up button", std::abs(shape - 0.9084f) < 0.01f, buf);
    }
    {
        // Factory slots 1..8 via program change.
        bool ok = true;
        float cutoff1 = 0, cutoff6 = 0;
        for (int s = 1; s <= 8; ++s)
        {
            render(proc, 0.05, {{0, juce::MidiMessage::programChange(1, s)}});
            if (s == 1)
            {
                cutoff1 = rawDev(proc, 33);
            }
            if (s == 6)
            {
                cutoff6 = rawDev(proc, 33);
            }
            if (std::abs(rawDev(proc, 17) - 1.0f) > 0.01f && s != 4)
            {
                ok = false;
            }
        }
        std::snprintf(buf, sizeof(buf), "cutoff1=%.3f cutoff6=%.3f", cutoff1, cutoff6);
        audit("memory factory slots 1-8 load", ok && std::abs(cutoff1 - 0.13f) < 0.01f && cutoff6 < 0.01f, buf);
        // FRE: empty location 50 changes nothing.
        setDevRaw(proc, 33, 0.33f);
        render(proc, 0.05, {{0, juce::MidiMessage::programChange(1, 50)}});
        std::snprintf(buf, sizeof(buf), "cutoff after FRE=%.3f", rawDev(proc, 33));
        audit("memory empty slot FRE", std::abs(rawDev(proc, 33) - 0.33f) < 0.01f, buf);
        // Save: select memory 8, distinctive cutoff,
        // double-click Save, change, recall via PC 8.
        clickXY(118, 323); // memory 8 select
        setPanelDev(proc, 33, 0.33f);
        juce::Thread::sleep(650);
        clickXY(70, 360); // Save double-click
        clickXY(70, 360);
        setDevRaw(proc, 33, 0.9f);
        render(proc, 0.05, {{0, juce::MidiMessage::programChange(1, 8)}});
        std::snprintf(buf, sizeof(buf), "cutoff recalled=%.3f", rawDev(proc, 33));
        audit("memory save(double-click)/recall slot8", std::abs(rawDev(proc, 33) - 0.33f) < 0.02f, buf);
        // Persistence through host state.
        juce::MemoryBlock state;
        proc.getStateInformation(state);
        Bme700Processor proc2;
        proc2.setStateInformation(state.getData(), (int) state.getSize());
        std::snprintf(buf, sizeof(buf), "cutoff2=%.3f state=%d bytes", rawDev(proc2, 33), (int) state.getSize());
        audit("state persistence params", std::abs(rawDev(proc2, 33) - rawDev(proc, 33)) < 0.01f, buf);
        std::vector<float> slots((size_t) BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE);
        std::vector<unsigned char> occ((size_t) BJ_MEMORY_SLOTS);
        bjMemoryExport(slots.data(), occ.data());
        int occupied = 0;
        for (auto o : occ)
        {
            occupied += o ? 1 : 0;
        }
        std::snprintf(buf, sizeof(buf), "occupied slots=%d", occupied);
        audit("memory slots seeded+saved", occupied >= 8, buf);
    }

    // --- Panel keyboard ---------------------------------
    {
        setupClean(proc);
        clickXY(300, 340); // white key, transpose 36
        auto x = render(proc, 0.8, {});
        double r = rms(x, 0.05, 0.6);
        std::snprintf(buf, sizeof(buf), "key rms=%.4f pitch=%.1f", r, measurePitch(x, 0.05, 0.5));
        audit("panel keyboard note on", r > 0.003, buf);
        clickXY(300, 340); // toggle off (Brighton latch)
        auto y = render(proc, 1.2, {});
        double r2 = rms(y, 0.9, 1.2);
        std::snprintf(buf, sizeof(buf), "after off rms=%.5f", r2);
        audit("panel keyboard note off", r2 < 0.002, buf);
    }

    // --- DSP baseline / poly / bend / pedal -------------
    setupClean(proc);
    {
        auto x = renderNote(proc, 69, 1.0);
        std::snprintf(buf, sizeof(buf), "rms=%.4f pitch=%.1f", rms(x, 0.05, 0.7), measurePitch(x, 0.05, 0.6));
        audit("clean baseline A440", rms(x, 0.05, 0.7) > 0.003 && std::abs(measurePitch(x, 0.05, 0.6) - 440.0) < 20.0,
              buf);
        setupClean(proc);
        auto chord = render(proc, 1.0,
                            {{0, juce::MidiMessage::noteOn(1, 57, 0.9f)},
                             {0, juce::MidiMessage::noteOn(1, 64, 0.9f)},
                             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "chord rms=%.4f", rms(chord, 0.05, 0.7));
        audit("polyphony chord", rms(chord, 0.05, 0.7) > 0.005, buf);
        setupClean(proc);
        auto bent = render(proc, 1.0,
                           {{0, juce::MidiMessage::pitchWheel(1, 16383)}, {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double bp = measurePitch(bent, 0.05, 0.6);
        std::snprintf(buf, sizeof(buf), "bent pitch=%.1f", bp);
        audit("pitch bend +2st", bp > 475.0 && bp < 515.0, buf);
        setupClean(proc);
        auto pedal = render(proc, 2.6,
                            {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
                             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.3 * kSr), juce::MidiMessage::noteOff(1, 69)},
                             {(int) (1.0 * kSr), juce::MidiMessage::controllerEvent(1, 64, 0)}});
        std::snprintf(buf, sizeof(buf), "held=%.4f after=%.5f", rms(pedal, 0.6, 0.95), rms(pedal, 2.2, 2.6));
        audit("sustain pedal", rms(pedal, 0.6, 0.95) > 0.003 && rms(pedal, 2.2, 2.6) < 0.002, buf);
        setupClean(proc);
        auto panic = render(proc, 2.0,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.3 * kSr), juce::MidiMessage::controllerEvent(1, 123, 0)}});
        std::snprintf(buf, sizeof(buf), "after CC123 rms=%.5f", rms(panic, 1.6, 2.0));
        audit("CC123 all notes off", rms(panic, 1.6, 2.0) < 0.002, buf);
    }

    // --- DSP per device (measured diff vs baseline) -----
    // Context overrides per device, alt value, note setup.
    struct Ctx
    {
        int dev;
        float alt;
    };
    auto renderCtx = [&](int dev, bool alt) {
        Bme700Processor proc;
        setupClean(proc);
        // Contexts that make the device audible.
        switch (dev)
        {
            case 8:
            case 12:
                setDevRaw(proc, 12, 1.01f);
                setDevRaw(proc, 8, 0.5f);
                break;
            case 16:
                setDevRaw(proc, 15, 0.0f);
                break; // 16'/4' audible
            case 18:
                break; // res #/b params differ in baseline
            case 30:
            case 31:
            case 35:
            case 36:
            case 37:
                // Env2 unlike Env1 (mixes audible) and cutoff
                // low enough that filter-mod is not clamped
                // at filter2.c kfc limit in baseline.
                setDevRaw(proc, 28, 0.6f);
                setDevRaw(proc, 33, 0.25f);
                break;
            case 52:
            case 53:
                setDevRaw(proc, 18, 1.01f);
                break; // Res # params
            case 43:
            case 44:
            case 45:
            case 46:
                break;
            case 47:
                setDevRaw(proc, 1, 1.0f);
                break; // lower only
            case 48:
            case 49:
                setDevRaw(proc, 49, 1.0f);
                setDevRaw(proc, 15, 0.0f);
                setDevRaw(proc, 16, 1.01f);
                break;
            case 50:
            case 64:
                setDevRaw(proc, 17, 0.15f);
                break; // mostly noise
            case 51:   // pink on, mostly noise
                setDevRaw(proc, 17, 0.15f);
                setDevRaw(proc, 50, 1.0f);
                break;
            case 56:
            case 59:
                break; // velocity 0.35 below
            case 62:
                setDevRaw(proc, 38, 1.01f);
                break;
            default:
                break;
        }
        if (alt)
        {
            float base = rawDev(proc, dev);
            float v;
            if (isSwitch(dev))
            {
                v = base > 0.5f ? 0.0f : (dev < 43 ? 1.01f : 1.0f);
            }
            else
            {
                v = base > 0.5f ? 0.08f : 0.92f;
            }
            setDevRaw(proc, dev, v);
        }
        if (dev == 8 || dev == 12)
        {
            return render(proc, 1.6,
                          {{0, juce::MidiMessage::noteOn(1, 57, 0.9f)},
                           {(int) (0.5 * kSr), juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        }
        if (dev == 26 || dev == 29)
        {
            return render(
                proc, 1.6,
                {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}, {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        }
        if (dev == 43 || dev == 44 || dev == 45 || dev == 46 || dev == 64)
        {
            return render(proc, 1.6,
                          {{0, juce::MidiMessage::noteOn(1, 57, 0.9f)},
                           {(int) (0.4 * kSr), juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        }
        const float vel = (dev == 56 || dev == 59) ? 0.35f : 0.9f;
        return render(proc, 1.6, {{0, juce::MidiMessage::noteOn(1, 69, vel)}});
    };
    for (int dev = 0; dev < 77; ++dev)
    {
        auto base = renderCtx(dev, false);
        auto alt = renderCtx(dev, true);
        double diff = diffRms(base, alt, 0.05, 1.5);
        char name[64];
        if (dev == 57 || dev == 60)
        {
            // Rezero is inert in polyphony in Bristol
            // (envelope.c KEYON rezones when voicecount>1).
            std::snprintf(name, sizeof(name), "dsp d%d rezero (inert poly)", dev);
            std::snprintf(buf, sizeof(buf), "diff=%.6f", diff);
            audit(name, diff < 0.001, buf);
        }
        else if (dev >= 65 && dev < 75)
        {
            // Withdrawn dummies, dispatch 126/101 inert.
            std::snprintf(name, sizeof(name), "dsp d%d withdrawn (inert)", dev);
            std::snprintf(buf, sizeof(buf), "diff=%.6f", diff);
            audit(name, diff < 0.001, buf);
        }
        else
        {
            std::snprintf(name, sizeof(name), "dsp d%d", dev);
            std::snprintf(buf, sizeof(buf), "diff=%.5f baseRms=%.4f", diff, rms(base, 0.05, 1.0));
            audit(name, diff > 0.0002, buf);
        }
    }

    std::printf("AUDIT SUMMARY %d/%d passed\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
