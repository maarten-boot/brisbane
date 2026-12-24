/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// vox_audit_test.cpp - Bristol - Vox Continental audit.
// Every Brighton panel device: dispatch (real Brighton mouse
// probe) -> APVTS parameter -> measured DSP effect.
// Bristol originals (brightonVox.c / bristolvox.c / vox.c /
// vibrachorus.c / vox0..3.mem) are ground truth. Run from the
// synth folder so bitmaps/ is found:
//   ./BristolVoxContinentalTests [bitmapRoot]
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
static void renderBoth(VoxProcessor& p, double seconds, std::vector<Event> events, std::vector<float>& outL,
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
static std::vector<float> render(VoxProcessor& p, double seconds, std::vector<Event> events)
{
    std::vector<float> l, r;
    renderBoth(p, seconds, events, l, r);
    return l;
}
static std::vector<float> renderNote(VoxProcessor& p, int note, double seconds, float vel = 0.9f)
{
    return render(p, seconds, {{0, juce::MidiMessage::noteOn(1, note, vel)}});
}
static void setDevRaw(VoxProcessor& p, int i, float raw)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    if (auto* param = p.apvts.getParameter(id))
    {
        param->setValueNotifyingHost(param->convertTo0to1(raw));
    }
}
static float rawDev(VoxProcessor& p, int i)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    return p.apvts.getRawParameterValue(id)->load();
}
static void clearAll(VoxProcessor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    render(p, 0.2,
           {{0, juce::MidiMessage::controllerEvent(1, 64, 0)},
            {0, juce::MidiMessage::controllerEvent(1, 123, 0)},
            {0, juce::MidiMessage::controllerEvent(1, 1, 0)},
            {0, juce::MidiMessage::pitchWheel(1, 8192)}});
    render(p, 0.1, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
}
// Baseline: volume 0.8, vibrato off, form 0, all drawbars 0
// except as set by the caller.
static void setup(VoxProcessor& p)
{
    clearAll(p);
    setDevRaw(p, 0, 0.8f);
    setDevRaw(p, 1, 0.03649669513106346f);
    setDevRaw(p, 2, 0.1126813217997551f);
    setDevRaw(p, 3, 0.0f);
    for (int i = 4; i <= 10; ++i)
    {
        setDevRaw(p, i, 0.0f);
    }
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
static VoxProcessor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
    {
        g_proc->handleBrightonMsg(controller, oper, value);
    }
}
// Device centres in Brighton window pixels (550x250), from
// brightonVox.c panel geometry (1000-scale):
//  Opts panel (19,40,500,570), Mods (15,662,150,310),
//  Mem (519,40,462,570), Keyboard (200,662,780,305).
struct DevXY
{
    int index;
    int x, y;
    int type;
}; // 0 rotary 1 slider 2 button
static const DevXY kModsXY[] = {
    {4, 16, 189, 1}, {5, 28, 189, 1}, {6, 40, 189, 1},  {7, 53, 189, 1},
    {8, 70, 189, 1}, {9, 83, 189, 1}, {10, 65, 233, 2},
};
static const DevXY kOptsXY[] = {
    {0, 175, 39, 0},
    {1, 93, 96, 0},
    {2, 175, 96, 0},
    {3, 241, 96, 2},
};
static void clickXY(int x, int y)
{
    bjMouse(g_win, 0, x, y, 1);
    bjMouse(g_win, 1, x, y, 1);
    bjPump(g_win);
}
static void dragXY(int cx, int cy, bool up)
{
    bjMouse(g_win, 0, cx, cy, 1);
    for (int i = 1; i <= 6; ++i)
    {
        bjMouse(g_win, 2, cx, cy + (up ? -4 * i : 4 * i), 1);
    }
    bjMouse(g_win, 1, cx, cy + (up ? -24 : 24), 1);
    bjPump(g_win);
}
static void dragHorizXY(int cx, int cy, bool right)
{
    bjMouse(g_win, 0, cx, cy, 1);
    for (int i = 1; i <= 6; ++i)
    {
        bjMouse(g_win, 2, cx + (right ? 2 * i : -2 * i), cy, 1);
    }
    bjMouse(g_win, 1, cx + (right ? 12 : -12), cy, 1);
    bjPump(g_win);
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
    bjPump(g_win);
}
static void panelOf(int index, int& panel, int& dev)
{
    if (index <= 3)
    {
        panel = 0;
        dev = index;
    }
    else
    {
        panel = 1;
        dev = index - 4;
    }
}
static void setPanelDev(VoxProcessor& p, int index, float value)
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

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRoot = argc > 1 ? argv[1] : ".";
    auto procPtr = std::make_unique<VoxProcessor>();
    VoxProcessor& proc = *procPtr;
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

    // --- Defaults = vox0.mem, startup sounds --------------------
    {
        VoxVoice::Params d;
        bool ok = true;
        int badDev = -1;
        for (int i = 0; i < 11; ++i)
        {
            if (std::abs(rawDev(proc, i) - d.d[(size_t) i]) > 0.001f)
            {
                ok = false;
                badDev = i;
            }
        }
        std::snprintf(buf, sizeof(buf), "badDev=%d vol=%.3f d16=%.0f", badDev, rawDev(proc, 0), rawDev(proc, 4));
        audit("defaults = vox0.mem", ok, buf);
        auto x = renderNote(proc, 69, 1.2);
        double r = rms(x, 0.05, 1.0);
        std::snprintf(buf, sizeof(buf), "rms=%.4f peak=%.4f pitch=%.1f", r, peak(x, 0.0, 1.2),
                      measurePitch(x, 0.05, 0.5));
        audit("startup slot 0 sounds", r > 0.01, buf);
        double idle = rms(render(proc, 0.5, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}}), 0.2, 0.5);
        std::snprintf(buf, sizeof(buf), "idle rms=%.6f", idle);
        audit("idle silence (not rendered)", idle < 0.001, buf);
    }
    // Factory presets 1/2/3 via program change
    for (int prog = 1; prog <= 3; ++prog)
    {
        clearAll(proc);
        render(proc, 0.1, {{0, juce::MidiMessage::programChange(1, prog)}});
        auto x = renderNote(proc, 69, 1.0);
        double r = rms(x, 0.05, 0.9);
        char name[64];
        std::snprintf(name, sizeof(name), "factory %d sounds", prog);
        std::snprintf(buf, sizeof(buf), "rms=%.4f peak=%.4f vol=%.2f vib=%.0f", r, peak(x, 0.0, 1.0), rawDev(proc, 0),
                      rawDev(proc, 10));
        audit(name, r > 0.005, buf);
    }
    {
        float before = rawDev(proc, 4);
        render(proc, 0.1, {{0, juce::MidiMessage::programChange(1, 55)}});
        std::snprintf(buf, sizeof(buf), "drawbar16 %.0f -> %.0f", before, rawDev(proc, 4));
        audit("program 55 empty = FRE", rawDev(proc, 4) == before, buf);
        render(proc, 0.1, {{0, juce::MidiMessage::programChange(1, 0)}});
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
    for (int i = 0; i < 11; ++i)
    {
        setPanelDev(proc, i, rawDev(proc, i));
    }

    // Mouse probe Mods panel (drawbars + vibrato rocker)
    for (const auto& dxy : kModsXY)
    {
        const float start = dxy.type == 2 ? 0.0f : 2.0f;
        setPanelDev(proc, dxy.index, start);
        const float before = rawDev(proc, dxy.index);
        if (dxy.type == 2)
        {
            clickXY(dxy.x, dxy.y);
        }
        else
        {
            dragXY(dxy.x, dxy.y, true);
            if (std::abs(rawDev(proc, dxy.index) - before) <= 0.01f)
            {
                dragHorizXY(dxy.x, dxy.y, true);
            }
            if (std::abs(rawDev(proc, dxy.index) - before) <= 0.01f)
            {
                dragXY(dxy.x, dxy.y, false);
            }
        }
        const float after = rawDev(proc, dxy.index);
        char name[64];
        std::snprintf(name, sizeof(name), "mouse probe d%d", dxy.index);
        std::snprintf(buf, sizeof(buf), "%.3f -> %.3f @(%d,%d)", before, after, dxy.x, dxy.y);
        audit(name, std::abs(after - before) > 0.01f, buf);
    }
    // Panel-switch rocker (Mods device 7, labelled "Vibrato")
    // reveals Opts + Mem panels.
    {
        long before = fbChecksum();
        clickXY(32, 233);
        bjPump(g_win);
        long after = fbChecksum();
        dumpPpm("panel-opts.ppm");
        std::snprintf(buf, sizeof(buf), "fb %ld -> %ld", before, after);
        audit("panel switch reveals opts/mem", before != after, buf);
    }
    for (const auto& dxy : kOptsXY)
    {
        const float start = dxy.type == 2 ? 0.0f : 0.2f;
        setPanelDev(proc, dxy.index, start);
        const float before = rawDev(proc, dxy.index);
        if (dxy.type == 2)
        {
            clickXY(dxy.x, dxy.y);
        }
        else
        {
            dragKnobXY(dxy.x, dxy.y, true);
            if (std::abs(rawDev(proc, dxy.index) - before) <= 0.01f)
            {
                dragXY(dxy.x, dxy.y, true);
            }
        }
        const float after = rawDev(proc, dxy.index);
        char name[64];
        std::snprintf(name, sizeof(name), "mouse probe opts d%d", dxy.index);
        std::snprintf(buf, sizeof(buf), "%.3f -> %.3f @(%d,%d)", before, after, dxy.x, dxy.y);
        audit(name, std::abs(after - before) > 0.01f, buf);
    }
    // Mem panel: digit 1 + Load recalls factory slot 1;
    // Save/Load roundtrip; Mem Up seeks slot 2.
    {
        clickXY(370, 99); // digit 1
        clickXY(439, 63); // Load
        bjPump(g_win);
        std::snprintf(buf, sizeof(buf), "d16=%.0f d8=%.0f vib=%.0f", rawDev(proc, 4), rawDev(proc, 5),
                      rawDev(proc, 10));
        audit("mem digit+load slot 1", rawDev(proc, 4) == 7.0f && rawDev(proc, 5) == 3.0f, buf);
        setPanelDev(proc, 4, 3.0f);
        clickXY(400, 63); // Save (slot 1)
        bjPump(g_win);
        setPanelDev(proc, 4, 8.0f);
        clickXY(439, 63); // Load
        bjPump(g_win);
        std::snprintf(buf, sizeof(buf), "d16 after save/load=%.0f", rawDev(proc, 4));
        audit("mem save/load roundtrip", rawDev(proc, 4) == 3.0f, buf);
        clickXY(518, 63); // Mem Up -> slot 2
        bjPump(g_win);
        std::snprintf(buf, sizeof(buf), "d16=%.0f d8=%.0f", rawDev(proc, 4), rawDev(proc, 5));
        audit("mem up seeks slot 2", rawDev(proc, 4) == 7.0f && rawDev(proc, 5) == 5.0f, buf);
        // Restore factory slot 1 (audit overwrote it in-memory
        // only; re-seed by program change is not possible, so
        // put the factory values back and save).
        const float vox1[11] = {0.2142857164144516f,
                                0.04323575645685196f,
                                0.15084728598594666f,
                                0.0f,
                                7.0f,
                                3.0f,
                                0.0f,
                                7.0f,
                                7.0f,
                                3.0f,
                                1.0f};
        clickXY(479, 63); // Mem Down -> slot 1
        bjPump(g_win);
        for (int i = 0; i < 11; ++i)
        {
            setPanelDev(proc, i, vox1[i]);
        }
        clickXY(400, 63); // Save factory values back
        bjPump(g_win);
    }
    // Panel keyboard: press sounds, re-press toggles off
    // (editor makes it momentary the same way).
    {
        setup(proc);
        setDevRaw(proc, 4, 8.0f);
        setDevRaw(proc, 8, 8.0f);
        clickXY(300, 220);
        auto x = render(proc, 0.6, {});
        double r1 = rms(x, 0.05, 0.5);
        clickXY(300, 220);
        auto y = render(proc, 0.6, {});
        double r2 = rms(y, 0.1, 0.5);
        std::snprintf(buf, sizeof(buf), "key rms=%.4f after re-press=%.6f", r1, r2);
        audit("panel keyboard note on/off", r1 > 0.01 && r2 < 0.001, buf);
    }

    // --- DSP per device ------------------------------------------
    // d0 Volume
    {
        setup(proc);
        setDevRaw(proc, 4, 8.0f);
        setDevRaw(proc, 8, 8.0f);
        setDevRaw(proc, 0, 0.2f);
        double lo = rms(renderNote(proc, 69, 0.8), 0.05, 0.7);
        clearAll(proc);
        setDevRaw(proc, 0, 0.8f);
        double hi = rms(renderNote(proc, 69, 0.8), 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "vol rms %.4f -> %.4f", lo, hi);
        audit("d0 Volume", hi > lo * 3.0, buf);
    }
    // Drawbars 16/8/4: pitch per Bristol sweep math
    // (16' at concert pitch, 8' +8ve, 4' +2 8ve).
    {
        const struct
        {
            int dev;
            double freq;
            const char* name;
        } cases[3] = {
            {4, 440.0, "d4 Drawbar 16 pitch"},
            {5, 880.0, "d5 Drawbar 8 pitch"},
            {6, 1760.0, "d6 Drawbar 4 pitch"},
        };
        for (const auto& c : cases)
        {
            setup(proc);
            setDevRaw(proc, c.dev, 8.0f);
            setDevRaw(proc, 8, 8.0f); // Sine full
            auto x = renderNote(proc, 69, 0.8);
            double g = goertzel(x, c.freq, 0.05, 0.7);
            double gOff = goertzel(x, c.freq * 1.5, 0.05, 0.7);
            std::snprintf(buf, sizeof(buf), "g(%.0f)=%.4f g(%.0f)=%.4f pitch=%.1f", c.freq, g, c.freq * 1.5, gOff,
                          measurePitch(x, 0.05, 0.5));
            audit(c.name, g > gOff * 2.0 && g > 0.01, buf);
        }
        // Drawbar level staging: 2 vs 8
        setup(proc);
        setDevRaw(proc, 4, 2.0f);
        setDevRaw(proc, 8, 8.0f);
        double lo = rms(renderNote(proc, 69, 0.8), 0.05, 0.7);
        clearAll(proc);
        setDevRaw(proc, 4, 8.0f);
        double hi = rms(renderNote(proc, 69, 0.8), 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "level rms %.4f -> %.4f", lo, hi);
        audit("drawbar level staging", hi > lo * 2.5, buf);
    }
    // d7 Drawbar IV: composite sweeps 6,12,16,32 -> 660 Hz etc.
    {
        setup(proc);
        setDevRaw(proc, 7, 8.0f);
        setDevRaw(proc, 8, 8.0f);
        auto x = renderNote(proc, 69, 0.8);
        double g660 = goertzel(x, 660.0, 0.05, 0.7);
        double g440 = goertzel(x, 440.0, 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "g660=%.4f g440=%.4f rms=%.4f", g660, g440, rms(x, 0.05, 0.7));
        audit("d7 Drawbar IV composite", g660 > 0.005 && g660 > g440, buf);
    }
    // d8 Sine vs d9 Ramp: reed brighter than flute.
    {
        setup(proc);
        setDevRaw(proc, 4, 8.0f);
        setDevRaw(proc, 8, 8.0f);
        auto xs = renderNote(proc, 69, 0.8);
        clearAll(proc);
        setDevRaw(proc, 8, 0.0f);
        setDevRaw(proc, 9, 8.0f);
        auto xr = renderNote(proc, 69, 0.8);
        double bs = brightness(xs, 0.05, 0.7);
        double br = brightness(xr, 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "sine rms=%.4f bright=%.3f ramp rms=%.4f bright=%.3f", rms(xs, 0.05, 0.7), bs,
                      rms(xr, 0.05, 0.7), br);
        audit("d8 Sine / d9 Ramp", rms(xs, 0.05, 0.7) > 0.01 && rms(xr, 0.05, 0.7) > 0.01 && br > bs, buf);
    }
    // d3 Waveform form: triangle flute differs from pd sine.
    {
        setup(proc);
        setDevRaw(proc, 4, 8.0f);
        setDevRaw(proc, 8, 8.0f);
        auto x0 = renderNote(proc, 69, 0.8);
        clearAll(proc);
        setDevRaw(proc, 3, 1.0f);
        auto x1 = renderNote(proc, 69, 0.8);
        double d = diffRms(x0, x1, 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "form0 rms=%.4f form1 rms=%.4f diff=%.4f", rms(x0, 0.05, 0.7),
                      rms(x1, 0.05, 0.7), d);
        audit("d3 Waveform form", rms(x1, 0.05, 0.7) > 0.005 && d > 0.01, buf);
    }
    // d10 Vibrato on/off + d1 speed + d2 depth.
    {
        setup(proc);
        setDevRaw(proc, 4, 8.0f);
        setDevRaw(proc, 8, 8.0f);
        auto dry = renderNote(proc, 69, 1.5);
        clearAll(proc);
        setDevRaw(proc, 10, 1.0f);
        auto wet = renderNote(proc, 69, 1.5);
        double d = diffRms(dry, wet, 0.3, 1.4);
        std::snprintf(buf, sizeof(buf), "dry rms=%.4f vib rms=%.4f diff=%.4f", rms(dry, 0.3, 1.4), rms(wet, 0.3, 1.4),
                      d);
        audit("d10 Vibrato on/off", rms(wet, 0.3, 1.4) > 0.01 && d > 0.01, buf);
        // Depth: shallow vs deep differ from dry by less/more.
        clearAll(proc);
        setDevRaw(proc, 2, 0.01f);
        auto shallow = renderNote(proc, 69, 1.5);
        clearAll(proc);
        setDevRaw(proc, 2, 0.5f);
        auto deep = renderNote(proc, 69, 1.5);
        double ds = diffRms(dry, shallow, 0.3, 1.4);
        double dd = diffRms(dry, deep, 0.3, 1.4);
        std::snprintf(buf, sizeof(buf), "depth diff shallow=%.4f deep=%.4f", ds, dd);
        audit("d2 Vibrato Depth", dd > ds, buf);
        // Speed: slow vs fast vibrato differ.
        clearAll(proc);
        setDevRaw(proc, 2, 0.1126813217997551f);
        setDevRaw(proc, 1, 0.01f);
        auto slow = renderNote(proc, 69, 1.5);
        clearAll(proc);
        setDevRaw(proc, 1, 0.3f);
        auto fast = renderNote(proc, 69, 1.5);
        double dsp = diffRms(slow, fast, 0.3, 1.4);
        std::snprintf(buf, sizeof(buf), "speed diff=%.4f slow rms=%.4f", dsp, rms(slow, 0.3, 1.4));
        audit("d1 Vibrato Speed", dsp > 0.005, buf);
    }

    // --- Voice behaviour -----------------------------------------
    {
        setup(proc);
        setDevRaw(proc, 4, 8.0f);
        setDevRaw(proc, 8, 8.0f);
        double single = rms(renderNote(proc, 69, 0.8), 0.05, 0.7);
        clearAll(proc);
        std::vector<Event> chord;
        for (int n = 60; n < 72; ++n)
        {
            chord.push_back({0, juce::MidiMessage::noteOn(1, n, 0.9f)});
        }
        double poly = rms(render(proc, 0.8, chord), 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "single=%.4f 12-note=%.4f", single, poly);
        audit("polyphony 12 notes", poly > single * 1.5, buf);
        // Low note silent: Bristol bass osc never fed (quirk).
        clearAll(proc);
        double low = rms(renderNote(proc, 30, 0.8), 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "note30 rms=%.6f (Bristol quirk)", low);
        audit("note <36 silent (Bristol)", low < 0.001, buf);
        // Velocity ignored in Bristol vox operate.
        clearAll(proc);
        double vLo = rms(renderNote(proc, 69, 0.8, 0.2f), 0.05, 0.7);
        clearAll(proc);
        double vHi = rms(renderNote(proc, 69, 0.8, 1.0f), 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "vel rms %.4f vs %.4f", vLo, vHi);
        audit("velocity ignored (Bristol)", std::abs(vLo - vHi) < 0.001, buf);
    }
    {
        setup(proc);
        setDevRaw(proc, 4, 8.0f);
        setDevRaw(proc, 8, 8.0f);
        // Sustain pedal holds through note-off.
        auto x = render(proc, 1.2,
                        {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
                         {0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                         {(int) (0.3 * kSr), juce::MidiMessage::noteOff(1, 69)},
                         {(int) (0.8 * kSr), juce::MidiMessage::controllerEvent(1, 64, 0)}});
        std::snprintf(buf, sizeof(buf), "pedal held=%.4f after=%.6f", rms(x, 0.5, 0.75), rms(x, 0.95, 1.15));
        audit("sustain pedal", rms(x, 0.5, 0.75) > 0.01 && rms(x, 0.95, 1.15) < 0.001, buf);
        // CC123 / CC120
        clearAll(proc);
        auto y = render(proc, 1.0,
                        {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                         {(int) (0.4 * kSr), juce::MidiMessage::controllerEvent(1, 123, 0)}});
        auto z = render(proc, 1.0,
                        {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                         {(int) (0.4 * kSr), juce::MidiMessage::controllerEvent(1, 120, 0)}});
        std::snprintf(buf, sizeof(buf), "cc123 tail=%.6f cc120 tail=%.6f", rms(y, 0.6, 0.95), rms(z, 0.6, 0.95));
        audit("CC123/CC120", rms(y, 0.6, 0.95) < 0.001 && rms(z, 0.6, 0.95) < 0.001, buf);
        // Panic (editor close)
        clearAll(proc);
        renderNote(proc, 69, 0.3);
        proc.requestPanic();
        double pr = rms(render(proc, 0.5, {}), 0.05, 0.45);
        std::snprintf(buf, sizeof(buf), "panic rms=%.6f", pr);
        audit("panic (editor close)", pr < 0.001, buf);
        // Pitch wheel +2 st
        clearAll(proc);
        auto w = render(proc, 0.8,
                        {{0, juce::MidiMessage::pitchWheel(1, 16383)}, {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double pw = measurePitch(w, 0.05, 0.5);
        std::snprintf(buf, sizeof(buf), "bent pitch=%.1f", pw);
        audit("pitch wheel +2st", pw > 480.0 && pw < 510.0, buf);
        render(proc, 0.1,
               {{0, juce::MidiMessage::pitchWheel(1, 8192)}, {0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
    }
    // State persistence: params + memory slots roundtrip.
    {
        setup(proc);
        setDevRaw(proc, 4, 5.0f);
        juce::MemoryBlock state;
        proc.getStateInformation(state);
        setDevRaw(proc, 4, 1.0f);
        proc.setStateInformation(state.getData(), (int) state.getSize());
        std::snprintf(buf, sizeof(buf), "d16 restored=%.0f", rawDev(proc, 4));
        audit("state persistence", rawDev(proc, 4) == 5.0f, buf);
    }

    std::printf("AUDIT SUMMARY %d/%d passed\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
