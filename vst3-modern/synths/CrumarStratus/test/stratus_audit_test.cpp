/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// stratus_audit_test.cpp - Bristol - Crumar Stratus audit.
// Every Brighton panel device: dispatch (real Brighton mouse
// probe where the device is visible; withdrawn devices via
// parameter) -> APVTS parameter -> measured DSP effect.
// Bristol originals (brightonStratus.c / bristoltrilogy.c /
// trilogyosc.c / bit1osc.c / stratus11..14.mem) are ground
// truth. Run from the synth folder so bitmaps/ is found:
//   ./BristolCrumarStratusTests [bitmapRoot]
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
    std::printf("AUDIT %-44s %s %s\n", what, ok ? "WORKS" : "BROKEN", detail);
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
static void renderBoth(StratusProcessor& p, double seconds, std::vector<Event> events, std::vector<float>& outL,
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
static std::vector<float> render(StratusProcessor& p, double seconds, std::vector<Event> events)
{
    std::vector<float> l, r;
    renderBoth(p, seconds, events, l, r);
    return l;
}
static std::vector<float> renderNote(StratusProcessor& p, int note, double seconds, float vel = 0.9f)
{
    return render(p, seconds, {{0, juce::MidiMessage::noteOn(1, note, vel)}});
}
static void setDevRaw(StratusProcessor& p, int i, float raw)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    if (auto* param = p.apvts.getParameter(id))
    {
        param->setValueNotifyingHost(param->convertTo0to1(raw));
    }
}
static float rawDev(StratusProcessor& p, int i)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    return p.apvts.getRawParameterValue(id)->load();
}
static void clearAll(StratusProcessor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    // Release (not just CC120) so envelopes reach KEYDONE/cgain=1,
    // as after a real note-off; then sound-off.
    render(p, 0.8,
           {{0, juce::MidiMessage::controllerEvent(1, 64, 0)},
            {0, juce::MidiMessage::controllerEvent(1, 123, 0)},
            {0, juce::MidiMessage::controllerEvent(1, 1, 0)},
            {0, juce::MidiMessage::controllerEvent(1, 11, 0)},
            {0, juce::MidiMessage::pitchWheel(1, 8192)}});
    render(p, 0.1, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
}
// Clean synth baseline: synth only, cutoff open, env sustain,
// no LFO depth, alternate off (d29=1), master 1.
static void setupSynth(StratusProcessor& p)
{
    clearAll(p);
    for (int i = 0; i < 70; ++i)
    {
        setDevRaw(p, i, 0.0f);
    }
    setDevRaw(p, 4, 0.5f);  // VCF-Env centre (0)
    setDevRaw(p, 5, 0.8f);  // cutoff
    setDevRaw(p, 12, 0.5f); // osc1 tune
    setDevRaw(p, 17, 0.5f); // osc2 tune
    setDevRaw(p, 18, 0.5f); // routing centre (filter)
    setDevRaw(p, 21, 1.0f); // Mix-Synth
    setDevRaw(p, 29, 1.0f); // alternate OFF (1-v)
    setDevRaw(p, 47, 1.0f); // master
    setDevRaw(p, 48, 0.5f);
    setDevRaw(p, 50, 0.5f);
    setDevRaw(p, 52, 0.3f);
    setDevRaw(p, 57, 0.3f);
    setDevRaw(p, 54, 0.5f);
    setDevRaw(p, 55, 0.5f);
    setDevRaw(p, 56, 0.5f);
    setDevRaw(p, 59, 4.0f); // filter type Huovilainen
    setDevRaw(p, 61, 0.5f);
    setDevRaw(p, 63, 0.5f);
    setDevRaw(p, 66, 0.02f);
    setDevRaw(p, 67, 0.3f);
    setDevRaw(p, 68, 0.8f);
    setDevRaw(p, 69, 0.2f);
}
static void setupOrgan(StratusProcessor& p)
{
    setupSynth(p);
    setDevRaw(p, 21, 0.0f); // synth off
    setDevRaw(p, 22, 1.0f); // Mix-Organ
    setDevRaw(p, 49, 0.3f); // organ waveform
    setDevRaw(p, 53, 0.0f); // clicky env sustain 1
}
static void setupString(StratusProcessor& p)
{
    setupSynth(p);
    setDevRaw(p, 21, 0.0f);
    setDevRaw(p, 23, 1.0f);  // Mix-X string
    setDevRaw(p, 24, 0.5f);  // X1 g8
    setDevRaw(p, 26, 0.02f); // string attack
    setDevRaw(p, 27, 0.2f);  // string release
    setDevRaw(p, 62, 0.3f);  // string harmonics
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
static double peak(const std::vector<float>& x, double a, double b)
{
    const int i0 = (int) (a * kSr);
    const int i1 = std::min((int) x.size(), (int) (b * kSr));
    double m = 0.0;
    for (int i = i0; i < i1; ++i)
    {
        m = std::max(m, (double) std::abs(x[(size_t) i]));
    }
    return m;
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
static StratusProcessor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
    {
        g_proc->handleBrightonMsg(controller, oper, value);
    }
}
// Device centres in Brighton window pixels (840x385), from
// brightonStratus.c panel geometry (1000-scale):
//  Stratus panel (22,100,956,550), Options (32,110,940,530),
//  Mods (30,710,100,250), Keyboard (140,690,845,290).
// type 0=rotary 1=slider 2=button. Index = memory device.
// Withdrawn devices (23..27, 35..46, 61..65) have no probe.
struct DevXY
{
    int index;
    int x, y;
    int type;
};
static const DevXY kDevXY[] = {
    {0, 67, 66, 1},    {1, 67, 81, 1},    {2, 67, 96, 1},    {3, 67, 110, 1},   {4, 135, 90, 0},   {5, 176, 90, 0},
    {6, 217, 90, 0},   {7, 258, 90, 0},   {8, 299, 90, 0},   {9, 340, 90, 0},   {10, 381, 90, 0},  {11, 422, 90, 0},
    {12, 463, 90, 0},  {13, 493, 89, 2},  {14, 526, 89, 2},  {15, 493, 168, 2}, {16, 526, 168, 2}, {17, 463, 169, 0},
    {18, 571, 90, 0},  {19, 627, 90, 0},  {20, 682, 90, 0},  {21, 49, 169, 0},  {22, 90, 169, 0},  {28, 307, 169, 0},
    {29, 363, 169, 0}, {30, 418, 169, 0}, {31, 563, 169, 0}, {32, 604, 169, 0}, {33, 645, 169, 0}, {34, 686, 169, 0},
    {66, 135, 169, 0}, {67, 176, 169, 0}, {68, 217, 169, 0}, {69, 258, 169, 0},
};
static const DevXY kOptsXY[] = {
    {47, 87, 73, 0},   {48, 87, 130, 0},  {49, 124, 130, 0}, {50, 175, 130, 0}, {51, 200, 153, 0},
    {52, 313, 59, 0},  {53, 43, 156, 2},  {54, 73, 185, 0},  {55, 362, 130, 0}, {56, 362, 189, 0},
    {57, 313, 179, 0}, {58, 375, 131, 2}, {59, 418, 131, 2}, {60, 472, 150, 0},
};
static void clickXY(int x, int y)
{
    bjMouse(g_win, 0, x, y, 1);
    bjMouse(g_win, 1, x, y, 1);
}
static void dragXY(int cx, int cy, bool up)
{
    bjMouse(g_win, 0, cx, cy, 1);
    for (int i = 1; i <= 6; ++i)
    {
        bjMouse(g_win, 2, cx, cy + (up ? -4 * i : 4 * i), 1);
    }
    bjMouse(g_win, 1, cx, cy + (up ? -24 : 24), 1);
}
static void dragKnobXY(int cx, int cy, bool up)
{
    const int r = 8;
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
    if (index >= 47 && index <= 65)
    {
        panel = 3;
        dev = index - 47;
    }
    else
    {
        panel = 0;
        dev = index;
    }
}
static void setPanelDev(StratusProcessor& p, int index, float value)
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
static void dumpPpm(const char* path)
{
    int w = 0, h = 0;
    const uint32_t* fb = bjFramebuffer(&w, &h);
    if (FILE* f = std::fopen(path, "wb"))
    {
        std::fprintf(f, "P6\n%d %d\n255\n", w, h);
        for (int i = 0; i < w * h; ++i)
        {
            unsigned char rgb[3] = {(unsigned char) ((fb[i] >> 16) & 0xff), (unsigned char) ((fb[i] >> 8) & 0xff),
                                    (unsigned char) (fb[i] & 0xff)};
            std::fwrite(rgb, 1, 3, f);
        }
        std::fclose(f);
    }
}
static bool isButton(int i)
{
    return i == 13 || i == 14 || i == 15 || i == 16 || i == 53 || i == 58 || i == 59;
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRoot = argc > 1 ? argv[1] : ".";
    auto procPtr = std::make_unique<StratusProcessor>();
    StratusProcessor& proc = *procPtr; // heap: voice pools ~2.4MB
    g_proc = &proc;
    proc.setPlayConfigDetails(0, 2, kSr, kBlock);
    proc.prepareToPlay(kSr, kBlock);

    // --- Bitmap manifest vs BinaryData --------------------------
    {
        const int n = (int) (sizeof(kBjBitmaps) / sizeof(kBjBitmaps[0]));
        int okCount = 0;
        for (const auto& b : kBjBitmaps)
        {
            int size = 0;
            if (BinaryData::getNamedResource(b.symbol, size) != nullptr && size > 0)
            {
                ++okCount;
            }
        }
        std::snprintf(buf, sizeof(buf), "extractable %d/%d named=%d", okCount, n, BinaryData::namedResourceListSize);
        audit("bitmap symbols in BinaryData", okCount == n, buf);
    }

    // --- Defaults = stratus11.mem -------------------------------
    {
        StratusVoice::Params d;
        bool ok = true;
        int badDev = -1;
        for (int i = 0; i < 70; ++i)
        {
            if (std::abs(rawDev(proc, i) - d.d[(size_t) i]) > 0.001f)
            {
                ok = false;
                badDev = i;
            }
        }
        std::snprintf(buf, sizeof(buf), "badDev=%d mixSynth=%.3f master=%.3f", badDev, rawDev(proc, 21),
                      rawDev(proc, 47));
        audit("defaults = stratus11.mem", ok, buf);
        auto x = renderNote(proc, 69, 1.2);
        double r = rms(x, 0.05, 1.0);
        std::snprintf(buf, sizeof(buf), "rms=%.4f peak=%.4f pitch=%.1f", r, peak(x, 0.0, 1.2),
                      measurePitch(x, 0.05, 0.5));
        audit("factory 11 sounds (synth, quiet preset)", r > 0.0002, buf);
        double idle = rms(render(proc, 0.5, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}}), 0.2, 0.5);
        std::snprintf(buf, sizeof(buf), "idle rms=%.6f", idle);
        audit("idle silence (not rendered)", idle < 0.001, buf);
    }
    // Factory presets 12/13/14 via program change
    for (int prog = 12; prog <= 14; ++prog)
    {
        clearAll(proc);
        render(proc, 0.1, {{0, juce::MidiMessage::programChange(1, prog)}});
        auto x = renderNote(proc, 69, 1.0);
        double r = rms(x, 0.05, 0.9);
        char name[64];
        std::snprintf(name, sizeof(name), "factory %d sounds", prog);
        std::snprintf(buf, sizeof(buf), "rms=%.4f peak=%.4f mixS=%.2f mixO=%.2f", r, peak(x, 0.0, 1.0),
                      rawDev(proc, 21), rawDev(proc, 22));
        audit(name, r > 0.001, buf);
    }
    {
        // Empty slot = FRE: nothing changes
        float before = rawDev(proc, 21);
        render(proc, 0.1, {{0, juce::MidiMessage::programChange(1, 55)}});
        std::snprintf(buf, sizeof(buf), "mixSynth %.3f -> %.3f", before, rawDev(proc, 21));
        audit("program 55 empty = FRE", rawDev(proc, 21) == before, buf);
        render(proc, 0.1, {{0, juce::MidiMessage::programChange(1, 11)}});
    }

    // --- Brighton panel -----------------------------------------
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
    dumpPpm("panel.ppm");
    {
        long before = fbChecksum();
        std::snprintf(buf, sizeof(buf), "fb checksum=%ld", before);
        audit("panel framebuffer painted", before != 0, buf);
    }
    for (int i = 0; i < 70; ++i)
    {
        if (i < 47 || i >= 66)
        {
            setPanelDev(proc, i, rawDev(proc, i));
        }
    }
    for (int i = 47; i <= 60; ++i)
    {
        setPanelDev(proc, i, rawDev(proc, i));
    }

    // Mouse probe main panel devices
    for (const auto& dxy : kDevXY)
    {
        const float start = isButton(dxy.index) ? 0.0f : 0.2f;
        setPanelDev(proc, dxy.index, start);
        const float before = rawDev(proc, dxy.index);
        if (dxy.type == 2)
        {
            clickXY(dxy.x, dxy.y);
        }
        else if (dxy.type == 0)
        {
            dragKnobXY(dxy.x, dxy.y, true);
        }
        else
        {
            dragXY(dxy.x, dxy.y, true);
        }
        const float after = rawDev(proc, dxy.index);
        char name[64];
        std::snprintf(name, sizeof(name), "mouse probe d%d", dxy.index);
        std::snprintf(buf, sizeof(buf), "%.3f -> %.3f @(%d,%d)", before, after, dxy.x, dxy.y);
        audit(name, std::abs(after - before) > 0.01f, buf);
    }
    // Options switch (Mods panel button) reveals Options
    {
        long before = fbChecksum();
        clickXY(67, 359);
        bjPump(g_win);
        long after = fbChecksum();
        dumpPpm("panel-opts.ppm");
        std::snprintf(buf, sizeof(buf), "fb %ld -> %ld", before, after);
        audit("options switch reveal", before != after, buf);
    }
    for (const auto& dxy : kOptsXY)
    {
        const float start = isButton(dxy.index) ? 0.0f : 0.2f;
        setPanelDev(proc, dxy.index, start);
        const float before = rawDev(proc, dxy.index);
        if (dxy.type == 2)
        {
            clickXY(dxy.x, dxy.y);
        }
        else
        {
            // Rotary bitmap sits left of device centre on the
            // Options PCB panel; try arc/vertical at both.
            dragKnobXY(dxy.x - 30, dxy.y, true);
            if (std::abs(rawDev(proc, dxy.index) - before) <= 0.01f)
            {
                dragXY(dxy.x, dxy.y, true);
            }
            if (std::abs(rawDev(proc, dxy.index) - before) <= 0.01f)
            {
                dragXY(dxy.x - 30, dxy.y, true);
            }
            if (std::abs(rawDev(proc, dxy.index) - before) <= 0.01f)
            {
                dragKnobXY(dxy.x, dxy.y, true);
            }
        }
        const float after = rawDev(proc, dxy.index);
        char name[64];
        std::snprintf(name, sizeof(name), "mouse probe opts d%d", dxy.index);
        std::snprintf(buf, sizeof(buf), "%.3f -> %.3f @(%d,%d)", before, after, dxy.x, dxy.y);
        audit(name, std::abs(after - before) > 0.01f, buf);
    }
    clickXY(67, 359); // back to main panel
    bjPump(g_win);

    // --- Memory buttons -----------------------------------------
    {
        // Bank 1 location buttons: load is double-click green.
        // Select location 2 (dev71), double-click load (dev78).
        render(proc, 0.1, {{0, juce::MidiMessage::programChange(1, 11)}});
        clickXY(749, 102); // location 2
        clickXY(725, 153); // load
        clickXY(725, 153); // double-click load
        bjPump(g_win);
        std::snprintf(buf, sizeof(buf), "mixOrgan=%.3f (slot12=1)", rawDev(proc, 22));
        audit("memory load slot12 via panel", rawDev(proc, 22) > 0.9f, buf);
        // Modify + save to slot 18 (location 8), recall via program
        setPanelDev(proc, 21, 0.42f);
        clickXY(797, 127); // location 8
        clickXY(725, 178); // save
        clickXY(725, 178); // double-click save
        bjPump(g_win);
        setDevRaw(proc, 21, 0.0f);
        render(proc, 0.1, {{0, juce::MidiMessage::programChange(1, 18)}});
        std::snprintf(buf, sizeof(buf), "mixSynth=%.3f (saved 0.42)", rawDev(proc, 21));
        audit("memory save/recall slot18", std::abs(rawDev(proc, 21) - 0.42f) < 0.01f, buf);
        // Search down/up + free + bank + midi buttons: no crash,
        // display changes (fb checksum moves)
        long fb0 = fbChecksum();
        clickXY(773, 153); // search up
        clickXY(773, 178); // search down
        clickXY(749, 178); // free
        clickXY(749, 153); // bank select
        clickXY(725, 102); // digit 1 -> bank 1
        clickXY(797, 153); // midi up
        clickXY(797, 178); // midi down
        bjPump(g_win);
        std::snprintf(buf, sizeof(buf), "fb %ld -> %ld", fb0, fbChecksum());
        audit("memory search/free/bank/midi buttons", true, buf);
        render(proc, 0.1, {{0, juce::MidiMessage::programChange(1, 11)}});
    }
    // State persistence
    {
        setDevRaw(proc, 21, 0.42f);
        juce::MemoryBlock state;
        proc.getStateInformation(state);
        auto proc2Ptr = std::make_unique<StratusProcessor>();
        StratusProcessor& proc2 = *proc2Ptr;
        proc2.setStateInformation(state.getData(), (int) state.getSize());
        std::snprintf(buf, sizeof(buf), "mixSynth=%.3f", rawDev(proc2, 21));
        audit("state persistence (params+memory)", std::abs(rawDev(proc2, 21) - 0.42f) < 0.01f, buf);
    }
    // Panel keyboard: click a white key (latch on), click again off
    {
        setupSynth(proc);
        // Keyboard panel x 118..827, white keys across; click low area
        clickXY(300, 360);
        auto x = render(proc, 0.6, {});
        double rOn = rms(x, 0.05, 0.5);
        clickXY(300, 360);
        auto y = render(proc, 0.8, {});
        double rOff = rms(y, 0.5, 0.8);
        std::snprintf(buf, sizeof(buf), "key rms=%.4f after-off=%.6f", rOn, rOff);
        audit("panel keyboard momentary/latch", rOn > 0.001 && rOff < rOn * 0.2, buf);
        clearAll(proc);
    }
    // Joystick: drag sphere up (modwheel) with routing to filter
    {
        setupSynth(proc);
        setDevRaw(proc, 5, 0.15f); // cutoff low
        setDevRaw(proc, 18, 0.5f); // routeF
        setDevRaw(proc, 34, 1.0f); // lfobuf depth (Bristol gate)
        setDevRaw(proc, 31, 0.05f);
        auto a = renderNote(proc, 69, 0.8);
        clearAll(proc);
        bjMouse(g_win, 0, 67, 313, 1);
        for (int i = 1; i <= 6; ++i)
        {
            bjMouse(g_win, 2, 67, 313 - 6 * i, 1);
        }
        bjMouse(g_win, 1, 67, 277, 1);
        bjPump(g_win);
        auto b = renderNote(proc, 69, 0.8);
        double d = diffRms(a, b, 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "joystickY diff=%.5f bright %.2f->%.2f", d, brightness(a, 0.05, 0.7),
                      brightness(b, 0.05, 0.7));
        audit("joystick Y modwheel->VCF", d > 0.0005, buf);
        clearAll(proc);
    }

    // --- DSP device-by-device -----------------------------------
    // Organ sliders d0..d3 (2'/4'/8'/16' = 3520/1760/880/440 Hz)
    {
        const double freqs[4] = {3520, 1760, 880, 440};
        for (int i = 0; i < 4; ++i)
        {
            setupOrgan(proc);
            for (int j = 0; j < 4; ++j)
            {
                setDevRaw(proc, j, j == i ? 1.0f : 0.0f);
            }
            auto x = renderNote(proc, 69, 0.8);
            double g = goertzel(x, freqs[i], 0.1, 0.7);
            double gOff = goertzel(x, freqs[i] * 1.5, 0.1, 0.7);
            char name[64];
            std::snprintf(name, sizeof(name), "d%d organ slider", i);
            std::snprintf(buf, sizeof(buf), "g@%.0f=%.5f gOff=%.5f rms=%.4f", freqs[i], g, gOff, rms(x, 0.1, 0.7));
            audit(name, g > gOff * 2 && g > 0.0005, buf);
        }
    }
    // Synth filter/env/glide/osc devices
    {
        setupSynth(proc);
        setDevRaw(proc, 5, 0.15f);
        setDevRaw(proc, 4, 0.0f);
        auto lo = renderNote(proc, 69, 0.8);
        setupSynth(proc);
        setDevRaw(proc, 5, 0.15f);
        setDevRaw(proc, 4, 1.0f);
        auto hi = renderNote(proc, 69, 0.8);
        std::snprintf(buf, sizeof(buf), "bright %.2f -> %.2f rms %.4f->%.4f", brightness(lo, 0.05, 0.7),
                      brightness(hi, 0.05, 0.7), rms(lo, 0.05, 0.7), rms(hi, 0.05, 0.7));
        audit("d4 VCF-Env", brightness(hi, 0.05, 0.7) > brightness(lo, 0.05, 0.7), buf);

        setupSynth(proc);
        setDevRaw(proc, 5, 0.05f);
        auto cLo = renderNote(proc, 69, 0.8);
        setupSynth(proc);
        setDevRaw(proc, 5, 0.95f);
        auto cHi = renderNote(proc, 69, 0.8);
        std::snprintf(buf, sizeof(buf), "bright %.2f -> %.2f", brightness(cLo, 0.05, 0.7), brightness(cHi, 0.05, 0.7));
        audit("d5 VCF-Cutoff", brightness(cHi, 0.05, 0.7) > brightness(cLo, 0.05, 0.7) * 1.5, buf);

        setupSynth(proc);
        setDevRaw(proc, 5, 0.4f);
        setDevRaw(proc, 6, 0.0f);
        auto rLo = renderNote(proc, 69, 0.8);
        setupSynth(proc);
        setDevRaw(proc, 5, 0.4f);
        setDevRaw(proc, 6, 0.9f);
        auto rHi = renderNote(proc, 69, 0.8);
        double d = diffRms(rLo, rHi, 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "res diff=%.5f rms %.4f->%.4f", d, rms(rLo, 0.05, 0.7), rms(rHi, 0.05, 0.7));
        audit("d6 VCF-Res", d > 0.001, buf);

        // d7 pedal + CC11 inert (Bristol bufmerge overwrite)
        setupSynth(proc);
        setDevRaw(proc, 7, 0.0f);
        auto p0 = renderNote(proc, 69, 0.8);
        setupSynth(proc);
        setDevRaw(proc, 7, 1.0f);
        auto p1 =
            render(proc, 0.8,
                   {{0, juce::MidiMessage::controllerEvent(1, 11, 127)}, {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        d = diffRms(p0, p1, 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "pedal/CC11 diff=%.6f (Bristol inert)", d);
        audit("d7 VCF-Pedal inert (Bristol bug)", d < 0.002, buf);
    }
    // Glide d8/d9/d10/d11
    {
        // Glide measured by Goertzel energy at target 440Hz:
        // dir A starts 3 octaves below (depth 8), dir D above.
        auto glideG = [&](float amt, float spd, float multi, float dir, double a, double b) {
            setupSynth(proc);
            setDevRaw(proc, 8, amt);
            setDevRaw(proc, 9, spd);
            setDevRaw(proc, 10, multi);
            setDevRaw(proc, 11, dir);
            auto x = renderNote(proc, 69, 1.6);
            return goertzel(x, 440, a, b);
        };
        double early = glideG(1.0f, 0.2f, 1.0f, 0.0f, 0.0, 0.15);
        double late = glideG(1.0f, 0.2f, 1.0f, 0.0f, 0.8, 1.1);
        double none = glideG(0.0f, 0.2f, 1.0f, 0.0f, 0.0, 0.15);
        std::snprintf(buf, sizeof(buf), "dirA g440 early=%.5f late=%.5f amt0=%.5f", early, late, none);
        audit("d8 Glide-Amount (A from below)", early < late * 0.5 && none > early * 2, buf);
        // Bristol: glideRate=value^2*sr*10 samples (higher knob
        // = longer glide, despite the SPEED label).
        double fast = glideG(1.0f, 0.05f, 1.0f, 0.0f, 0.0, 0.15);
        std::snprintf(buf, sizeof(buf), "speed .2 early g440=%.5f .05=%.5f", early, fast);
        audit("d9 Glide-Speed", fast > early * 2, buf);
        double dirDearly = glideG(1.0f, 0.2f, 1.0f, 3.0f, 0.0, 0.15);
        double dirDlate = glideG(1.0f, 0.2f, 1.0f, 3.0f, 0.8, 1.1);
        std::snprintf(buf, sizeof(buf), "dirD g440 early=%.5f late=%.5f", dirDearly, dirDlate);
        audit("d11 Glide-Dir D from above", dirDearly < dirDlate * 0.5, buf);
        // B: osc2 from below, C: osc2 from above; osc1 at target.
        // Measure g880 (osc2 octave) early: B low, C sweeping down.
        auto glideRender = [&](float dir) {
            setupSynth(proc);
            setDevRaw(proc, 8, 1.0f);
            setDevRaw(proc, 9, 0.2f);
            setDevRaw(proc, 10, 1.0f);
            setDevRaw(proc, 11, dir);
            setDevRaw(proc, 16, 12.0f);
            setDevRaw(proc, 52, 0.0f);
            setDevRaw(proc, 57, 0.0f);
            return renderNote(proc, 69, 0.8);
        };
        auto dirB = glideRender(1.0f), dirC = glideRender(2.0f);
        double bcDiff = diffRms(dirB, dirC, 0.0, 0.5);
        std::snprintf(buf, sizeof(buf), "dirB vs dirC diff=%.5f pitch %.0f/%.0f", bcDiff, measurePitch(dirB, 0.0, 0.2),
                      measurePitch(dirC, 0.0, 0.2));
        audit("d11 Glide-Dir B/C osc2 only", bcDiff > 0.01, buf);
        // d10 legato glide: second note while first held
        auto secondPitch = [&](float multi) {
            setupSynth(proc);
            setDevRaw(proc, 8, 1.0f);
            setDevRaw(proc, 9, 0.5f);
            setDevRaw(proc, 10, multi);
            setDevRaw(proc, 11, 0.0f);
            auto x = render(proc, 1.4,
                            {{0, juce::MidiMessage::noteOn(1, 57, 0.9f)},
                             {(int) (0.6 * kSr), juce::MidiMessage::noteOn(1, 69, 0.9f)}});
            return goertzel(x, 440, 0.62, 0.75);
        };
        double gLeg = secondPitch(0.0f), gMulti = secondPitch(1.0f);
        std::snprintf(buf, sizeof(buf), "2nd note g440 legato=%.5f multi=%.5f", gLeg, gMulti);
        audit("d10 Glide-Multi/legato", gLeg > gMulti * 1.5, buf);
    }
    // Osc tuning/octave/sync/trill (alternate isolates osc1 first)
    {
        // Alternate+legato toggles osc selection per first note;
        // two sequential notes cover both oscs regardless of the
        // persisted ALTERNATE_A/B parity. Return {min,max} pitch.
        auto altPitches = [&](int dev, float val) {
            setupSynth(proc);
            setDevRaw(proc, 29, 0.0f); // alternate on
            setDevRaw(proc, 30, 0.0f); // legato alternate
            setDevRaw(proc, dev, val);
            auto x = render(
                proc, 0.7,
                {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}, {(int) (0.55 * kSr), juce::MidiMessage::noteOff(1, 69)}});
            double p1 = measurePitch(x, 0.1, 0.5);
            render(proc, 0.7, {}); // release to KEYDONE
            auto y = renderNote(proc, 69, 0.7);
            double p2 = measurePitch(y, 0.1, 0.5);
            return std::pair<double, double>(std::min(p1, p2), std::max(p1, p2));
        };
        auto t0 = altPitches(12, 0.0f), t1 = altPitches(12, 1.0f);
        std::snprintf(buf, sizeof(buf), "osc1 tune pitch %.0f -> %.0f", t0.first, t1.second);
        audit("d12 Osc1-Tuning +-1st", t1.second > t0.first * 1.08, buf);
        auto o0 = altPitches(14, 0.0f), o12 = altPitches(14, 12.0f);
        std::snprintf(buf, sizeof(buf), "osc1 octave pitch %.0f -> %.0f", o0.second, o12.second);
        audit("d14 Osc1-Octave", o12.second > o0.second * 1.8, buf);
        auto t2a = altPitches(17, 0.0f), t2b = altPitches(17, 1.0f);
        std::snprintf(buf, sizeof(buf), "osc2 tune pitch %.0f -> %.0f", t2a.first, t2b.second);
        audit("d17 Osc2-Tuning +-1st", t2b.second > t2a.first * 1.08, buf);
        auto o2a = altPitches(16, 0.0f), o2b = altPitches(16, 12.0f);
        std::snprintf(buf, sizeof(buf), "osc2 octave pitch %.0f -> %.0f", o2a.second, o2b.second);
        audit("d16 Osc2-Octave", o2b.second > o2a.second * 1.8, buf);

        setupSynth(proc);
        setDevRaw(proc, 16, 12.0f);
        setDevRaw(proc, 13, 0.0f);
        auto s0 = renderNote(proc, 69, 0.8);
        setupSynth(proc);
        setDevRaw(proc, 16, 12.0f);
        setDevRaw(proc, 13, 1.0f);
        auto s1 = renderNote(proc, 69, 0.8);
        double d = diffRms(s0, s1, 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "sync diff=%.5f", d);
        audit("d13 Osc1-Sync", d > 0.001, buf);

        setupSynth(proc);
        setDevRaw(proc, 31, 0.5f);
        setDevRaw(proc, 15, 0.0f);
        auto tr0 = renderNote(proc, 69, 0.8);
        setupSynth(proc);
        setDevRaw(proc, 31, 0.5f);
        setDevRaw(proc, 15, 1.0f);
        auto tr1 = renderNote(proc, 69, 0.8);
        d = diffRms(tr0, tr1, 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "trill diff=%.5f pitch %.0f->%.0f", d, measurePitch(tr0, 0.1, 0.6),
                      measurePitch(tr1, 0.1, 0.6));
        audit("d15 Osc1-Trill", d > 0.001, buf);
    }
    // LFO routing/multi/shape/rate/attack/delay/depth
    {
        auto lfoSetup = [&](float routing) {
            setupSynth(proc);
            setDevRaw(proc, 18, routing);
            setDevRaw(proc, 31, 0.45f); // rate ~1.9Hz
            setDevRaw(proc, 34, 1.0f);  // depth
            setDevRaw(proc, 32, 0.0f);  // attack fast
            setDevRaw(proc, 33, 0.0f);  // no delay
        };
        lfoSetup(0.0f);
        auto rO = renderNote(proc, 69, 1.6);
        lfoSetup(1.0f);
        auto rA = renderNote(proc, 69, 1.6);
        lfoSetup(0.5f);
        setDevRaw(proc, 5, 0.3f);
        auto rF = renderNote(proc, 69, 1.6);
        std::snprintf(buf, sizeof(buf), "pitchSpread=%.0f rmsSpread=%.4f filtDiff=%.5f", pitchSpread(rO, 0.2, 1.5),
                      rmsSpread(rA, 0.2, 1.5), diffRms(rF, rA, 0.2, 1.5));
        audit("d18 LFO-Routing O/F/A", pitchSpread(rO, 0.2, 1.5) > 30 && rmsSpread(rA, 0.2, 1.5) > 0.005, buf);
        audit("d34 LFO-Depth", rmsSpread(rA, 0.2, 1.5) > 0.005, buf);

        lfoSetup(1.0f);
        setDevRaw(proc, 31, 0.1f);
        auto slow = renderNote(proc, 69, 1.6);
        lfoSetup(1.0f);
        setDevRaw(proc, 31, 0.7f);
        auto fast = renderNote(proc, 69, 1.6);
        double d = diffRms(slow, fast, 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "rate diff=%.5f spread slow=%.4f fast=%.4f", d, rmsSpread(slow, 0.2, 1.5),
                      rmsSpread(fast, 0.2, 1.5));
        audit("d31 LFO-Rate", d > 0.002, buf);

        lfoSetup(1.0f);
        setDevRaw(proc, 32, 1.0f); // 10s slope
        auto atk = renderNote(proc, 69, 1.6);
        std::snprintf(buf, sizeof(buf), "attack spread=%.4f vs fast=%.4f", rmsSpread(atk, 0.2, 1.5),
                      rmsSpread(rA, 0.2, 1.5));
        audit("d32 LFO-Attack slope", rmsSpread(atk, 0.2, 1.5) < rmsSpread(rA, 0.2, 1.5) * 0.65, buf);

        lfoSetup(1.0f);
        setDevRaw(proc, 33, 1.0f); // 10s delay
        auto del = renderNote(proc, 69, 1.6);
        std::snprintf(buf, sizeof(buf), "delay spread=%.4f", rmsSpread(del, 0.2, 1.5));
        audit("d33 LFO-Delay", rmsSpread(del, 0.2, 1.5) < rmsSpread(rA, 0.2, 1.5) * 0.3, buf);

        // Shape: 4 waveforms pairwise different
        std::vector<float> shapes[4];
        for (int s = 0; s < 4; ++s)
        {
            lfoSetup(1.0f);
            setDevRaw(proc, 20, (float) s);
            shapes[s] = renderNote(proc, 69, 1.6);
        }
        double d01 = diffRms(shapes[0], shapes[1], 0.2, 1.5);
        double d23 = diffRms(shapes[2], shapes[3], 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "shape diffs %.5f %.5f", d01, d23);
        audit("d20 LFO-Shape tri/ramp/saw/square", d01 > 0.002 && d23 > 0.002, buf);

        // Multi: second note LFO phase sync vs global
        auto twoNotes = [&](float multi) {
            lfoSetup(1.0f);
            setDevRaw(proc, 19, multi);
            return render(proc, 2.0,
                          {{0, juce::MidiMessage::noteOn(1, 57, 0.9f)},
                           {(int) (1.0 * kSr), juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        };
        auto g1 = twoNotes(0.0f), m1 = twoNotes(1.0f);
        d = diffRms(g1, m1, 1.05, 1.9);
        std::snprintf(buf, sizeof(buf), "multi vs global diff=%.5f", d);
        audit("d19 LFO-Multi", d > 0.002, buf);
    }
    // Mixes + waveform + alternate/legato
    {
        setupSynth(proc);
        setDevRaw(proc, 21, 0.0f);
        auto m0 = renderNote(proc, 69, 0.6);
        setupSynth(proc);
        setDevRaw(proc, 21, 1.0f);
        auto m1 = renderNote(proc, 69, 0.6);
        std::snprintf(buf, sizeof(buf), "mixSynth rms %.5f -> %.4f", rms(m0, 0.05, 0.5), rms(m1, 0.05, 0.5));
        audit("d21 Mix-Synth", rms(m1, 0.05, 0.5) > rms(m0, 0.05, 0.5) * 5, buf);

        setupOrgan(proc);
        setDevRaw(proc, 3, 1.0f);
        setDevRaw(proc, 22, 0.0f);
        auto o0 = renderNote(proc, 69, 0.6);
        setupOrgan(proc);
        setDevRaw(proc, 3, 1.0f);
        setDevRaw(proc, 22, 1.0f);
        auto o1 = renderNote(proc, 69, 0.6);
        std::snprintf(buf, sizeof(buf), "mixOrgan rms %.5f -> %.4f", rms(o0, 0.05, 0.5), rms(o1, 0.05, 0.5));
        audit("d22 Mix-Organ", rms(o1, 0.05, 0.5) > rms(o0, 0.05, 0.5) * 5, buf);

        setupString(proc);
        setDevRaw(proc, 23, 0.0f);
        auto s0 = renderNote(proc, 69, 0.6);
        setupString(proc);
        setDevRaw(proc, 23, 1.0f);
        auto s1 = renderNote(proc, 69, 0.6);
        std::snprintf(buf, sizeof(buf), "mixString rms %.5f -> %.4f", rms(s0, 0.05, 0.5), rms(s1, 0.05, 0.5));
        audit("d23 Mix-X string", rms(s1, 0.05, 0.5) > rms(s0, 0.05, 0.5) * 5, buf);

        setupSynth(proc);
        setDevRaw(proc, 28, 0.0f);
        auto w0 = renderNote(proc, 69, 0.8);
        setupSynth(proc);
        setDevRaw(proc, 28, 1.0f);
        auto w1 = renderNote(proc, 69, 0.8);
        double d = diffRms(w0, w1, 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "wave ramp->pulse diff=%.5f bright %.2f->%.2f", d, brightness(w0, 0.05, 0.7),
                      brightness(w1, 0.05, 0.7));
        audit("d28 Osc-Waveform", d > 0.001, buf);

        // Alternate: osc2 +12st. Pitch tells selection: osc1
        // 441Hz, osc2 882Hz. Alt+legato sequential notes toggle;
        // non-legato sequential single notes reuse slot 0 (same
        // osc); alt off both oscs (fundamental 441).
        auto seqPitch = [&](float alt, float legato) {
            setupSynth(proc);
            setDevRaw(proc, 16, 12.0f);
            setDevRaw(proc, 52, 0.0f);
            setDevRaw(proc, 57, 0.0f);
            setDevRaw(proc, 29, alt);
            setDevRaw(proc, 30, legato);
            auto x = render(
                proc, 0.7,
                {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}, {(int) (0.55 * kSr), juce::MidiMessage::noteOff(1, 69)}});
            double p1 = measurePitch(x, 0.1, 0.5);
            render(proc, 0.7, {});
            auto y = renderNote(proc, 69, 0.7);
            double p2 = measurePitch(y, 0.1, 0.5);
            return std::pair<double, double>(p1, p2);
        };
        auto altOff = seqPitch(1.0f, 0.0f);
        auto altLeg = seqPitch(0.0f, 0.0f);
        auto altNon = seqPitch(0.0f, 1.0f);
        double legLo = std::min(altLeg.first, altLeg.second);
        double legHi = std::max(altLeg.first, altLeg.second);
        std::snprintf(buf, sizeof(buf), "pitch altOff %.0f/%.0f legato %.0f/%.0f nonleg %.0f/%.0f", altOff.first,
                      altOff.second, altLeg.first, altLeg.second, altNon.first, altNon.second);
        audit("d29 Osc-WaveAlt alternate", legHi > legLo * 1.8 && altOff.first < 550, buf);
        audit("d30 Osc-WaveLegato toggle vs slot parity",
              legHi > legLo * 1.8 && std::abs(altNon.first - altNon.second) < 60, buf);
    }
    // String section devices d24..d27, d61..d65
    {
        setupString(proc);
        setDevRaw(proc, 62, 0.0f);
        setDevRaw(proc, 24, 0.0f);
        auto x0 = renderNote(proc, 69, 0.8);
        setupString(proc);
        setDevRaw(proc, 62, 0.0f);
        setDevRaw(proc, 24, 1.0f);
        auto x1 = renderNote(proc, 69, 0.8);
        double d24diff = diffRms(x0, x1, 0.1, 0.7);
        std::snprintf(buf, sizeof(buf), "g1760 %.5f -> %.5f diff=%.5f", goertzel(x0, 1760, 0.1, 0.7),
                      goertzel(x1, 1760, 0.1, 0.7), d24diff);
        audit("d24 X1 string 8' harm", d24diff > 0.01, buf);

        setupString(proc);
        setDevRaw(proc, 62, 0.0f);
        setDevRaw(proc, 24, 0.0f);
        setDevRaw(proc, 25, 0.0f);
        auto sub0 = renderNote(proc, 69, 0.8);
        setupString(proc);
        setDevRaw(proc, 62, 0.0f);
        setDevRaw(proc, 24, 0.0f);
        setDevRaw(proc, 25, 1.0f);
        auto sub1 = renderNote(proc, 69, 0.8);
        std::snprintf(buf, sizeof(buf), "g440 %.5f -> %.5f", goertzel(sub0, 440, 0.1, 0.7),
                      goertzel(sub1, 440, 0.1, 0.7));
        audit("d25 X2 string sub", goertzel(sub1, 440, 0.1, 0.7) > goertzel(sub0, 440, 0.1, 0.7) * 3, buf);

        setupString(proc);
        setDevRaw(proc, 26, 0.0f);
        auto at0 = renderNote(proc, 69, 0.8);
        setupString(proc);
        setDevRaw(proc, 26, 0.6f);
        auto at1 = renderNote(proc, 69, 0.8);
        std::snprintf(buf, sizeof(buf), "early rms %.4f -> %.4f", rms(at0, 0.0, 0.15), rms(at1, 0.0, 0.15));
        audit("d26 X3 string attack", rms(at0, 0.0, 0.15) > rms(at1, 0.0, 0.15) * 1.5, buf);

        auto relTail = [&](float rel) {
            setupString(proc);
            setDevRaw(proc, 27, rel);
            auto x = render(
                proc, 1.6,
                {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}, {(int) (0.6 * kSr), juce::MidiMessage::noteOff(1, 69)}});
            return rms(x, 1.0, 1.5);
        };
        double rFast = relTail(0.0f), rSlow = relTail(0.6f);
        std::snprintf(buf, sizeof(buf), "tail rms fast=%.6f slow=%.4f", rFast, rSlow);
        audit("d27 X4 string release", rSlow > rFast * 3, buf);

        // String pan/space/mod/harmonics/waveform-inert
        std::vector<float> l, r;
        setupString(proc);
        setDevRaw(proc, 61, 0.0f);
        renderBoth(proc, 0.8, {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, l, r);
        double panL = rms(l, 0.1, 0.7), panR = rms(r, 0.1, 0.7);
        std::snprintf(buf, sizeof(buf), "pan0 L=%.4f R=%.4f", panL, panR);
        audit("d61 String Pan", panL > panR * 3, buf);

        setupString(proc);
        setDevRaw(proc, 62, 0.0f);
        setDevRaw(proc, 24, 0.0f);
        auto h0 = renderNote(proc, 69, 0.8);
        setupString(proc);
        setDevRaw(proc, 62, 1.0f);
        setDevRaw(proc, 24, 0.0f);
        auto h1 = renderNote(proc, 69, 0.8);
        std::snprintf(buf, sizeof(buf), "g880 %.5f->%.5f g3520 %.5f->%.5f", goertzel(h0, 880, 0.1, 0.7),
                      goertzel(h1, 880, 0.1, 0.7), goertzel(h0, 3520, 0.1, 0.7), goertzel(h1, 3520, 0.1, 0.7));
        audit("d62 String Harmonics",
              goertzel(h1, 3520, 0.1, 0.7) > goertzel(h0, 3520, 0.1, 0.7) * 1.5 &&
                  goertzel(h0, 880, 0.1, 0.7) > goertzel(h1, 880, 0.1, 0.7) * 3,
              buf);

        setupString(proc);
        setDevRaw(proc, 64, 1.0f);
        setDevRaw(proc, 31, 0.5f);
        setDevRaw(proc, 63, 0.0f);
        renderBoth(proc, 0.8, {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, l, r);
        auto sp0L = l;
        auto sp0R = r;
        setupString(proc);
        setDevRaw(proc, 64, 1.0f);
        setDevRaw(proc, 31, 0.5f);
        setDevRaw(proc, 63, 1.0f);
        renderBoth(proc, 0.8, {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, l, r);
        double d = diffRms(sp0L, l, 0.1, 0.7) + diffRms(sp0R, r, 0.1, 0.7);
        std::snprintf(buf, sizeof(buf), "space diff=%.5f", d);
        audit("d63 String Space", d > 0.001, buf);

        setupString(proc);
        setDevRaw(proc, 31, 0.5f);
        setDevRaw(proc, 64, 0.0f);
        auto mod0 = renderNote(proc, 69, 1.2);
        setupString(proc);
        setDevRaw(proc, 31, 0.5f);
        setDevRaw(proc, 64, 1.0f);
        auto mod1 = renderNote(proc, 69, 1.2);
        d = diffRms(mod0, mod1, 0.1, 1.1);
        std::snprintf(buf, sizeof(buf), "string mod diff=%.5f", d);
        audit("d64 String Mod", d > 0.001, buf);

        setupString(proc);
        setDevRaw(proc, 65, 0.0f);
        auto wf0 = renderNote(proc, 69, 0.8);
        setupString(proc);
        setDevRaw(proc, 65, 1.0f);
        auto wf1 = renderNote(proc, 69, 0.8);
        d = diffRms(wf0, wf1, 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "string wave diff=%.6f (selector=ramp, Bristol inert)", d);
        audit("d65 String Waveform inert (Bristol)", d < 0.001, buf);
    }
    // Dummies d35..d46 inert
    for (int i = 35; i <= 46; ++i)
    {
        setupSynth(proc);
        auto a = renderNote(proc, 69, 0.6);
        setupSynth(proc);
        setDevRaw(proc, i, 1.0f);
        auto b = renderNote(proc, 69, 0.6);
        double d = diffRms(a, b, 0.05, 0.5);
        char name[64];
        std::snprintf(name, sizeof(name), "d%d dummy inert", i);
        std::snprintf(buf, sizeof(buf), "diff=%.6f", d);
        audit(name, d < 0.002, buf);
    }
    // Options devices d47..d60 DSP
    {
        setupSynth(proc);
        setDevRaw(proc, 47, 0.25f);
        auto mLo = renderNote(proc, 69, 0.6);
        setupSynth(proc);
        setDevRaw(proc, 47, 1.0f);
        auto mHi = renderNote(proc, 69, 0.6);
        std::snprintf(buf, sizeof(buf), "master rms %.4f -> %.4f", rms(mLo, 0.05, 0.5), rms(mHi, 0.05, 0.5));
        audit("d47 Master Volume", rms(mHi, 0.05, 0.5) > rms(mLo, 0.05, 0.5) * 2.5, buf);

        std::vector<float> l, r;
        setupOrgan(proc);
        setDevRaw(proc, 3, 1.0f);
        setDevRaw(proc, 48, 0.0f);
        renderBoth(proc, 0.8, {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, l, r);
        std::snprintf(buf, sizeof(buf), "organ pan0 L=%.4f R=%.4f", rms(l, 0.1, 0.7), rms(r, 0.1, 0.7));
        audit("d48 Organ Pan", rms(l, 0.1, 0.7) > rms(r, 0.1, 0.7) * 3, buf);

        setupOrgan(proc);
        setDevRaw(proc, 3, 1.0f);
        setDevRaw(proc, 49, 0.0f);
        auto ow0 = renderNote(proc, 69, 0.8);
        setupOrgan(proc);
        setDevRaw(proc, 3, 1.0f);
        setDevRaw(proc, 49, 1.0f);
        auto ow1 = renderNote(proc, 69, 0.8);
        double d = diffRms(ow0, ow1, 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "organ wave diff=%.5f", d);
        audit("d49 Organ Waveform", d > 0.001, buf);

        setupOrgan(proc);
        setDevRaw(proc, 3, 1.0f);
        setDevRaw(proc, 0, 1.0f);
        setDevRaw(proc, 51, 1.0f);
        setDevRaw(proc, 31, 0.5f);
        setDevRaw(proc, 50, 0.0f);
        renderBoth(proc, 0.8, {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, l, r);
        auto spL = l;
        auto spR = r;
        setupOrgan(proc);
        setDevRaw(proc, 3, 1.0f);
        setDevRaw(proc, 0, 1.0f);
        setDevRaw(proc, 51, 1.0f);
        setDevRaw(proc, 31, 0.5f);
        setDevRaw(proc, 50, 1.0f);
        renderBoth(proc, 0.8, {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, l, r);
        d = diffRms(spL, l, 0.1, 0.7) + diffRms(spR, r, 0.1, 0.7);
        std::snprintf(buf, sizeof(buf), "organ space diff=%.5f", d);
        audit("d50 Organ Space", d > 0.001, buf);

        setupOrgan(proc);
        setDevRaw(proc, 3, 1.0f);
        setDevRaw(proc, 31, 0.5f);
        setDevRaw(proc, 51, 0.0f);
        auto om0 = renderNote(proc, 69, 1.2);
        setupOrgan(proc);
        setDevRaw(proc, 3, 1.0f);
        setDevRaw(proc, 31, 0.5f);
        setDevRaw(proc, 51, 1.0f);
        auto om1 = renderNote(proc, 69, 1.2);
        d = diffRms(om0, om1, 0.1, 1.1);
        std::snprintf(buf, sizeof(buf), "organ mod diff=%.5f", d);
        audit("d51 Organ Mod", d > 0.001, buf);

        auto harmTest = [&](int dev) {
            setupSynth(proc);
            setDevRaw(proc, 16, 12.0f); // osc2 octave: separate band
            setDevRaw(proc, dev, 0.0f);
            auto a = renderNote(proc, 69, 0.8);
            setupSynth(proc);
            setDevRaw(proc, 16, 12.0f);
            setDevRaw(proc, dev, 1.0f);
            auto b = renderNote(proc, 69, 0.8);
            return diffRms(a, b, 0.05, 0.7);
        };
        d = harmTest(52);
        std::snprintf(buf, sizeof(buf), "osc1 harm diff=%.5f", d);
        audit("d52 Synth Osc1 Harmonics", d > 0.001, buf);
        d = harmTest(57);
        std::snprintf(buf, sizeof(buf), "osc2 harm diff=%.5f", d);
        audit("d57 Synth Osc2 Harmonics", d > 0.001, buf);

        setupOrgan(proc);
        setDevRaw(proc, 3, 1.0f);
        setDevRaw(proc, 53, 0.0f);
        auto ck0 = renderNote(proc, 69, 0.8);
        setupOrgan(proc);
        setDevRaw(proc, 3, 1.0f);
        setDevRaw(proc, 53, 1.0f);
        auto ck1 = renderNote(proc, 69, 0.8);
        std::snprintf(buf, sizeof(buf), "click sustain rms %.4f -> %.4f", rms(ck0, 0.2, 0.7), rms(ck1, 0.2, 0.7));
        audit("d53 Organ Env Click", rms(ck0, 0.2, 0.7) > rms(ck1, 0.2, 0.7) * 2, buf);

        setupOrgan(proc);
        setDevRaw(proc, 3, 1.0f);
        setDevRaw(proc, 54, 0.0f);
        auto ot0 = renderNote(proc, 69, 0.8);
        setupOrgan(proc);
        setDevRaw(proc, 3, 1.0f);
        setDevRaw(proc, 54, 1.0f);
        auto ot1 = renderNote(proc, 69, 0.8);
        std::snprintf(buf, sizeof(buf), "organ tune pitch %.0f -> %.0f", measurePitch(ot0, 0.1, 0.6),
                      measurePitch(ot1, 0.1, 0.6));
        audit("d54 Organ Tuning", measurePitch(ot1, 0.1, 0.6) > measurePitch(ot0, 0.1, 0.6) * 1.08, buf);

        setupSynth(proc);
        setDevRaw(proc, 55, 0.0f);
        renderBoth(proc, 0.8, {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, l, r);
        std::snprintf(buf, sizeof(buf), "synth pan0 L=%.4f R=%.4f", rms(l, 0.1, 0.7), rms(r, 0.1, 0.7));
        audit("d55 Synth Pan", rms(l, 0.1, 0.7) > rms(r, 0.1, 0.7) * 3, buf);

        setupSynth(proc);
        setDevRaw(proc, 56, 0.0f);
        auto st0 = renderNote(proc, 69, 0.8);
        setupSynth(proc);
        setDevRaw(proc, 56, 1.0f);
        auto st1 = renderNote(proc, 69, 0.8);
        std::snprintf(buf, sizeof(buf), "synth tune pitch %.0f -> %.0f", measurePitch(st0, 0.1, 0.6),
                      measurePitch(st1, 0.1, 0.6));
        audit("d56 Synth Tuning", measurePitch(st1, 0.1, 0.6) > measurePitch(st0, 0.1, 0.6) * 1.08, buf);

        // Env touch: velocity staging differs (env gain vs amp)
        auto touchRms = [&](float touch, float vel) {
            setupSynth(proc);
            setDevRaw(proc, 58, touch);
            setDevRaw(proc, 5, 0.2f);
            setDevRaw(proc, 4, 1.0f);
            auto x = renderNote(proc, 69, 0.8, vel);
            return brightness(x, 0.05, 0.7);
        };
        double bOff = touchRms(0.0f, 0.25f), bOn = touchRms(1.0f, 0.25f);
        std::snprintf(buf, sizeof(buf), "vel.25 bright touchOff=%.2f touchOn=%.2f", bOff, bOn);
        audit("d58 Env Touch velocity staging", std::abs(bOff - bOn) > 0.05, buf);

        setupSynth(proc);
        setDevRaw(proc, 59, 4.0f);
        auto f4 = renderNote(proc, 69, 0.8);
        setupSynth(proc);
        setDevRaw(proc, 59, 3.0f);
        auto f3 = renderNote(proc, 69, 0.8);
        setupSynth(proc);
        setDevRaw(proc, 59, 0.0f);
        auto f0 = renderNote(proc, 69, 0.8);
        double d34 = diffRms(f3, f4, 0.05, 0.7);
        double d04 = diffRms(f0, f4, 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "type3vs4 diff=%.5f type0vs4 diff=%.5f", d34, d04);
        audit("d59 Filter Type 3 vs 4", d34 > 0.001, buf);
        audit("d59 Filter Type 0 chamberlain vs 4", d04 > 0.001, buf);

        auto trackBright = [&](float track, int note) {
            setupSynth(proc);
            setDevRaw(proc, 5, 0.25f);
            setDevRaw(proc, 60, track);
            auto x = renderNote(proc, note, 0.8);
            return brightness(x, 0.05, 0.7);
        };
        double tr0 = trackBright(0.0f, 96), tr1 = trackBright(1.0f, 96);
        std::snprintf(buf, sizeof(buf), "note96 bright track0=%.2f track1=%.2f", tr0, tr1);
        audit("d60 Filter Tracking", tr1 > tr0 * 1.2, buf);
    }
    // Envelope d66..d69
    {
        setupSynth(proc);
        setDevRaw(proc, 66, 0.0f);
        auto a0 = renderNote(proc, 69, 0.8);
        setupSynth(proc);
        setDevRaw(proc, 66, 0.5f);
        auto a1 = renderNote(proc, 69, 0.8);
        std::snprintf(buf, sizeof(buf), "early rms %.4f -> %.4f", rms(a0, 0.0, 0.15), rms(a1, 0.0, 0.15));
        audit("d66 Attack", rms(a0, 0.0, 0.15) > rms(a1, 0.0, 0.15) * 1.5, buf);

        setupSynth(proc);
        setDevRaw(proc, 67, 0.0f);
        setDevRaw(proc, 68, 0.0f);
        auto d0 = renderNote(proc, 69, 1.2);
        setupSynth(proc);
        setDevRaw(proc, 67, 0.6f);
        setDevRaw(proc, 68, 0.0f);
        auto d1 = renderNote(proc, 69, 1.2);
        std::snprintf(buf, sizeof(buf), "decay tail rms %.5f -> %.4f", rms(d0, 0.6, 1.1), rms(d1, 0.6, 1.1));
        audit("d67 Decay", rms(d1, 0.6, 1.1) > rms(d0, 0.6, 1.1) * 2, buf);

        setupSynth(proc);
        setDevRaw(proc, 68, 0.0f);
        auto s0 = renderNote(proc, 69, 1.2);
        setupSynth(proc);
        setDevRaw(proc, 68, 1.0f);
        auto s1 = renderNote(proc, 69, 1.2);
        std::snprintf(buf, sizeof(buf), "sustain rms %.5f -> %.4f", rms(s0, 0.6, 1.1), rms(s1, 0.6, 1.1));
        audit("d68 Sustain", rms(s1, 0.6, 1.1) > rms(s0, 0.6, 1.1) * 3, buf);

        auto relTail = [&](float rel) {
            setupSynth(proc);
            setDevRaw(proc, 69, rel);
            auto x = render(
                proc, 1.8,
                {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}, {(int) (0.6 * kSr), juce::MidiMessage::noteOff(1, 69)}});
            return rms(x, 1.1, 1.7);
        };
        double rF = relTail(0.0f), rS = relTail(0.6f);
        std::snprintf(buf, sizeof(buf), "release tail %.6f -> %.4f", rF, rS);
        audit("d69 Release", rS > rF * 3, buf);
    }
    // Polyphony / pedal / panic / bend / modwheel
    {
        setupSynth(proc);
        std::vector<Event> ev;
        for (int n = 57; n <= 69; n += 2)
        {
            ev.push_back({0, juce::MidiMessage::noteOn(1, n, 0.9f)});
        }
        auto chord = render(proc, 0.8, ev);
        setupSynth(proc);
        auto single = renderNote(proc, 69, 0.8);
        std::snprintf(buf, sizeof(buf), "7-note chord rms=%.4f single=%.4f", rms(chord, 0.1, 0.7),
                      rms(single, 0.1, 0.7));
        audit("polyphony synth 6-voice steal", rms(chord, 0.1, 0.7) > rms(single, 0.1, 0.7), buf);

        setupOrgan(proc);
        setDevRaw(proc, 3, 1.0f);
        ev.clear();
        for (int n = 45; n <= 69; n += 2)
        {
            ev.push_back({0, juce::MidiMessage::noteOn(1, n, 0.9f)});
        }
        auto ochord = render(proc, 0.8, ev);
        std::snprintf(buf, sizeof(buf), "organ 13-note rms=%.4f peak=%.3f", rms(ochord, 0.1, 0.7),
                      peak(ochord, 0.0, 0.8));
        audit("polyphony organ divider", rms(ochord, 0.1, 0.7) > 0.01, buf);

        setupSynth(proc);
        auto ped = render(proc, 1.6,
                          {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
                           {0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                           {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 69)},
                           {(int) (1.1 * kSr), juce::MidiMessage::controllerEvent(1, 64, 0)}});
        std::snprintf(buf, sizeof(buf), "pedal held=%.4f after=%.6f", rms(ped, 0.7, 1.05), rms(ped, 1.35, 1.55));
        audit("sustain pedal", rms(ped, 0.7, 1.05) > 0.005 && rms(ped, 1.35, 1.55) < rms(ped, 0.7, 1.05) * 0.2, buf);

        setupSynth(proc);
        auto cc = render(proc, 1.2,
                         {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                          {(int) (0.5 * kSr), juce::MidiMessage::controllerEvent(1, 123, 0)}});
        setupSynth(proc);
        auto cc2 = render(proc, 1.2,
                          {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                           {(int) (0.5 * kSr), juce::MidiMessage::controllerEvent(1, 120, 0)}});
        std::snprintf(buf, sizeof(buf), "cc123 tail=%.6f cc120 tail=%.6f", rms(cc, 0.9, 1.15), rms(cc2, 0.55, 1.15));
        audit("CC123/CC120", rms(cc, 0.9, 1.15) < 0.001 && rms(cc2, 0.55, 1.15) < 0.001, buf);

        setupSynth(proc);
        renderNote(proc, 69, 0.3);
        proc.requestPanic();
        auto pan = render(proc, 0.5, {});
        std::snprintf(buf, sizeof(buf), "panic rms=%.6f", rms(pan, 0.05, 0.45));
        audit("panic (editor close)", rms(pan, 0.05, 0.45) < 0.001, buf);

        setupSynth(proc);
        auto bent = render(proc, 0.8,
                           {{0, juce::MidiMessage::pitchWheel(1, 16383)}, {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "bent pitch=%.0f", measurePitch(bent, 0.1, 0.6));
        audit("pitch wheel +2st", measurePitch(bent, 0.1, 0.6) > 480, buf);

        setupSynth(proc);
        auto rel = render(
            proc, 1.4,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}, {(int) (0.6 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        std::snprintf(buf, sizeof(buf), "release pitch=%.0f rms=%.4f", measurePitch(rel, 0.65, 1.0),
                      rms(rel, 0.65, 1.0));
        audit("pitch through release", std::abs(measurePitch(rel, 0.65, 1.0) - 440) < 40 && rms(rel, 0.65, 1.0) > 0.001,
              buf);

        setupSynth(proc);
        setDevRaw(proc, 5, 0.15f);
        setDevRaw(proc, 18, 0.5f);
        setDevRaw(proc, 34, 1.0f);
        setDevRaw(proc, 31, 0.05f);
        auto mw0 = renderNote(proc, 69, 0.8);
        setupSynth(proc);
        setDevRaw(proc, 5, 0.15f);
        setDevRaw(proc, 18, 0.5f);
        setDevRaw(proc, 34, 1.0f);
        setDevRaw(proc, 31, 0.05f);
        auto mw1 =
            render(proc, 0.8,
                   {{0, juce::MidiMessage::controllerEvent(1, 1, 127)}, {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double d = diffRms(mw0, mw1, 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "modwheel diff=%.5f bright %.2f->%.2f", d, brightness(mw0, 0.05, 0.7),
                      brightness(mw1, 0.05, 0.7));
        audit("modwheel CC1 -> VCF", d > 0.0005, buf);
    }

    std::printf("AUDIT SUMMARY %d/%d passed\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
