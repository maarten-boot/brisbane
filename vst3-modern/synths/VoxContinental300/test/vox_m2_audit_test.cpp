/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// vox_m2_audit_test.cpp - Bristol - Vox Continental 300 audit.
// Every Brighton panel device: dispatch (real Brighton mouse
// probe) -> APVTS parameter -> measured DSP effect.
// Bristol originals (brightonVoxM2.c / bristolvox.c / vox.c /
// envelope.c / vibrachorus.c / voxM20..5.mem) are ground truth. Run from the
// synth folder so bitmaps/ is found:
//   ./BristolVoxContinental300Tests [bitmapRoot]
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
static void renderBoth(VoxM2Processor& p, double seconds, std::vector<Event> events, std::vector<float>& outL,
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
static std::vector<float> render(VoxM2Processor& p, double seconds, std::vector<Event> events)
{
    std::vector<float> l, r;
    renderBoth(p, seconds, events, l, r);
    return l;
}
static std::vector<float> renderNote(VoxM2Processor& p, int note, double seconds, float vel = 0.9f, int chan = 1)
{
    return render(p, seconds, {{0, juce::MidiMessage::noteOn(chan, note, vel)}});
}
static void setDevRaw(VoxM2Processor& p, int i, float raw)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    if (auto* param = p.apvts.getParameter(id))
    {
        param->setValueNotifyingHost(param->convertTo0to1(raw));
    }
}
static float rawDev(VoxM2Processor& p, int i)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    return p.apvts.getRawParameterValue(id)->load();
}
static void clearAll(VoxM2Processor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    render(p, 0.2,
           {{0, juce::MidiMessage::controllerEvent(1, 64, 0)},
            {0, juce::MidiMessage::controllerEvent(2, 64, 0)},
            {0, juce::MidiMessage::controllerEvent(1, 123, 0)},
            {0, juce::MidiMessage::controllerEvent(2, 123, 0)},
            {0, juce::MidiMessage::pitchWheel(1, 8192)},
            {0, juce::MidiMessage::pitchWheel(2, 8192)}});
    render(p, 0.1,
           {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}, {0, juce::MidiMessage::controllerEvent(2, 120, 0)}});
}
// Baseline: volume 0.8, vibrato/chorus/perc off, all
// drawbars 0 except as set by the caller.
static void setup(VoxM2Processor& p)
{
    clearAll(p);
    for (int i = 0; i < 37; ++i)
    {
        if (i != 22)
        {
            setDevRaw(p, i, 0.0f);
        }
    }
    setDevRaw(p, 23, 0.8f); // volume
    setDevRaw(p, 24, 0.03125f);
    setDevRaw(p, 25, 0.0558035746216774f);
    setDevRaw(p, 27, 0.23336192965507507f);
    setDevRaw(p, 28, 0.7936176061630249f);
    setDevRaw(p, 29, 0.2142857164144516f);
    setDevRaw(p, 30, 0.7743608355522156f);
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
static VoxM2Processor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
    {
        g_proc->handleBrightonMsg(controller, oper, value);
    }
}
// Device centres in Brighton window pixels (520x310) from
// brightonVoxM2.c panel geometry (1000-scale):
//  Drawbars (19,184,970,190), Mods (19,386,194,210),
//  Variables (16,24,970,160), keyboards/pedalboard below.
// type 0=rotary 1=slider 2=button. Index = memory device.
struct DevXY
{
    int index;
    int x, y;
    int type;
};
static const DevXY kDrawXY[] = {
    {13, 136, 96, 1}, {14, 149, 96, 1}, {0, 186, 96, 1},  {1, 199, 96, 1},  {2, 212, 96, 1},
    {3, 224, 96, 1},  {4, 247, 96, 1},  {5, 260, 96, 1},  {6, 302, 96, 1},  {7, 315, 96, 1},
    {8, 328, 96, 1},  {9, 340, 96, 1},  {10, 353, 96, 1}, {11, 376, 96, 1}, {12, 388, 96, 1},
    {15, 436, 79, 2}, {16, 446, 79, 2}, {17, 456, 79, 2}, {18, 467, 79, 2},
};
static const DevXY kModsXY[] = {
    {19, 57, 149, 2},
    {20, 83, 147, 0},
    {21, 101, 149, 2},
};
// Vars knob centres read off the rendered panel (blueprint
// labels/devices sit left of the locations-table geometry).
static const DevXY kVarsXY[] = {
    {23, 32, 27, 0},  {24, 70, 27, 0},  {25, 107, 27, 0}, {26, 145, 27, 2},
    {27, 185, 27, 0}, {28, 222, 27, 0}, {29, 260, 27, 0}, {30, 297, 27, 0},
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
    const int r = 6;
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
    if (index <= 18)
    {
        panel = 0;
        dev = index;
    }
    else if (index <= 21)
    {
        panel = 1;
        dev = index - 19;
    }
    else if (index <= 33)
    {
        panel = 4;
        dev = index - 23;
    }
    else
    {
        panel = 0;
        dev = index;
    } // withdrawn dummies 34..36
}
static void setPanelDev(VoxM2Processor& p, int index, float value)
{
    int panel, dev;
    panelOf(index, panel, dev);
    p.syncingToGui = true;
    bjSetDevicePanel(g_win, panel, dev, value);
    p.syncingToGui = false;
    if (index != 22)
    {
        setDevRaw(p, index, value);
    }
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
static void probeDev(VoxM2Processor& proc, const DevXY& dxy, const char* tag)
{
    const float start = dxy.type == 2 ? 0.0f : dxy.type == 1 ? 2.0f : 0.2f;
    setPanelDev(proc, dxy.index, start);
    const float before = rawDev(proc, dxy.index);
    if (dxy.type == 2)
    {
        clickXY(dxy.x, dxy.y);
    }
    else if (dxy.type == 0)
    {
        dragKnobXY(dxy.x, dxy.y, true);
        if (std::abs(rawDev(proc, dxy.index) - before) <= 0.01f)
        {
            dragXY(dxy.x, dxy.y, true);
        }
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
    std::snprintf(name, sizeof(name), "mouse probe %s d%d", tag, dxy.index);
    std::snprintf(buf, sizeof(buf), "%.3f -> %.3f @(%d,%d)", before, after, dxy.x, dxy.y);
    audit(name, std::abs(after - before) > 0.01f, buf);
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRoot = argc > 1 ? argv[1] : ".";
    auto procPtr = std::make_unique<VoxM2Processor>();
    VoxM2Processor& proc = *procPtr;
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

    // --- Defaults = voxM20.mem, startup sounds both manuals -----
    {
        VoxM2Voice::Params d;
        bool ok = true;
        int badDev = -1;
        for (int i = 0; i < 37; ++i)
        {
            if (i == 22)
            {
                continue;
            }
            if (std::abs(rawDev(proc, i) - d.d[(size_t) i]) > 0.001f)
            {
                ok = false;
                badDev = i;
            }
        }
        std::snprintf(buf, sizeof(buf), "badDev=%d vol=%.3f lower8=%.0f", badDev, rawDev(proc, 23), rawDev(proc, 0));
        audit("defaults = voxM20.mem", ok, buf);
        auto x = renderNote(proc, 69, 1.2, 0.9f, 1);
        double r = rms(x, 0.05, 1.0);
        std::snprintf(buf, sizeof(buf), "lower rms=%.4f peak=%.4f", r, peak(x, 0.0, 1.2));
        audit("startup slot 0 lower sounds", r > 0.01, buf);
        clearAll(proc);
        auto y = renderNote(proc, 69, 1.2, 0.9f, 2);
        double r2 = rms(y, 0.05, 1.0);
        std::snprintf(buf, sizeof(buf), "upper rms=%.4f peak=%.4f", r2, peak(y, 0.0, 1.2));
        audit("startup slot 0 upper sounds", r2 > 0.01, buf);
        double idle = rms(render(proc, 0.5,
                                 {{0, juce::MidiMessage::controllerEvent(1, 120, 0)},
                                  {0, juce::MidiMessage::controllerEvent(2, 120, 0)}}),
                          0.2, 0.5);
        std::snprintf(buf, sizeof(buf), "idle rms=%.6f", idle);
        audit("idle silence (not rendered)", idle < 0.001, buf);
    }
    for (int prog = 1; prog <= 5; ++prog)
    {
        clearAll(proc);
        render(proc, 0.1, {{0, juce::MidiMessage::programChange(1, prog)}});
        auto x = renderNote(proc, 69, 1.0, 0.9f, 1);
        double r = rms(x, 0.05, 0.9);
        clearAll(proc);
        auto y = renderNote(proc, 69, 1.0, 0.9f, 2);
        double r2 = rms(y, 0.05, 0.9);
        char name[64];
        std::snprintf(name, sizeof(name), "factory %d sounds", prog);
        std::snprintf(buf, sizeof(buf), "lower rms=%.4f upper rms=%.4f vol=%.2f", r, r2, rawDev(proc, 23));
        audit(name, r > 0.005 && r2 > 0.005, buf);
    }
    {
        float before = rawDev(proc, 0);
        render(proc, 0.1, {{0, juce::MidiMessage::programChange(1, 55)}});
        std::snprintf(buf, sizeof(buf), "lower8 %.0f -> %.0f", before, rawDev(proc, 0));
        audit("program 55 empty = FRE", rawDev(proc, 0) == before, buf);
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
    for (int i = 0; i < 37; ++i)
    {
        if (i != 22)
        {
            setPanelDev(proc, i, rawDev(proc, i));
        }
    }

    for (const auto& dxy : kDrawXY)
    {
        probeDev(proc, dxy, "draw");
    }
    for (const auto& dxy : kModsXY)
    {
        probeDev(proc, dxy, "mods");
    }
    // Panel switch (Mods device 3) reveals Variables panel.
    {
        long before = fbChecksum();
        clickXY(29, 149);
        bjPump(g_win);
        long after = fbChecksum();
        dumpPpm("panel-vars.ppm");
        std::snprintf(buf, sizeof(buf), "fb %ld -> %ld", before, after);
        audit("panel switch reveals variables", before != after, buf);
    }
    for (const auto& dxy : kVarsXY)
    {
        probeDev(proc, dxy, "vars");
    }
    // Withdrawn devices: dispatch via bjSetDevicePanel only
    // (no mouse target in Bristol either).
    for (int i = 31; i <= 36; ++i)
    {
        const float start = i <= 33 ? 0.2f : 0.0f;
        setPanelDev(proc, i, start);
        const float before = rawDev(proc, i);
        setPanelDev(proc, i, i <= 33 ? 0.7f : 1.0f);
        char name[64];
        std::snprintf(name, sizeof(name), "withdrawn dispatch d%d", i);
        std::snprintf(buf, sizeof(buf), "%.3f -> %.3f (no mouse device)", before, rawDev(proc, i));
        audit(name, std::abs(rawDev(proc, i) - before) > 0.01f, buf);
    }
    // Memory preset buttons: button 1 loads slot 1, save
    // double-click roundtrip on slot 2, restore factory.
    {
        clickXY(45, 79); // preset 1
        bjPump(g_win);
        std::snprintf(buf, sizeof(buf), "lower8=%.0f vol=%.3f vib=%.0f", rawDev(proc, 0), rawDev(proc, 23),
                      rawDev(proc, 21));
        audit("mem button loads slot 1", rawDev(proc, 0) == 8.0f && std::abs(rawDev(proc, 23) - 0.6973838f) < 0.001f,
              buf);
        clickXY(55, 79); // preset 2
        bjPump(g_win);
        setPanelDev(proc, 0, 3.0f);
        clickXY(96, 79);
        clickXY(96, 79); // save double-click
        bjPump(g_win);
        clickXY(35, 79); // preset 0
        bjPump(g_win);
        clickXY(55, 79); // preset 2 again
        bjPump(g_win);
        std::snprintf(buf, sizeof(buf), "lower8 after save/load=%.0f", rawDev(proc, 0));
        audit("mem save/load roundtrip", rawDev(proc, 0) == 3.0f, buf);
        // Restore factory slot 2 values and save back.
        const float vox2[37] = {8,
                                4,
                                4,
                                8,
                                8,
                                4,
                                8,
                                4,
                                0,
                                0,
                                8,
                                8,
                                4,
                                8,
                                0,
                                1,
                                1,
                                1,
                                0,
                                0,
                                0.0940476730465889f,
                                1,
                                0,
                                0.24432483315467834f,
                                0.08897631615400314f,
                                0.059320397675037384f,
                                1,
                                0.2142857164144516f,
                                0.9992032647132874f,
                                0.8269670605659485f,
                                0.9406796097755432f,
                                0,
                                0,
                                0,
                                0,
                                0,
                                0};
        for (int i = 0; i < 37; ++i)
        {
            if (i != 22)
            {
                setPanelDev(proc, i, vox2[i]);
            }
        }
        clickXY(96, 79);
        clickXY(96, 79);
        bjPump(g_win);
    }
    // Panel keyboards + pedalboard: press sounds, re-press off.
    {
        setup(proc);
        setDevRaw(proc, 0, 8.0f);
        setDevRaw(proc, 4, 8.0f);
        setDevRaw(proc, 6, 8.0f);
        setDevRaw(proc, 11, 8.0f);
        setDevRaw(proc, 13, 8.0f);
        struct KeyCase
        {
            const char* name;
            int x, y;
        };
        const KeyCase keys[2] = {
            {"panel lower keyboard", 200, 240},
            {"panel upper keyboard", 300, 175},
        };
        for (const auto& k : keys)
        {
            clearAll(proc);
            clickXY(k.x, k.y);
            auto x = render(proc, 0.6, {});
            double r1 = rms(x, 0.05, 0.5);
            clickXY(k.x, k.y);
            auto y = render(proc, 0.6, {});
            double r2 = rms(y, 0.1, 0.5);
            std::snprintf(buf, sizeof(buf), "key rms=%.4f after re-press=%.6f", r1, r2);
            audit(k.name, r1 > 0.005 && r2 < 0.001, buf);
        }
        // Pedalboard: scan pedal centres (panel 250,850,
        // 500,150; devices from relx 34 step 34/1000).
        {
            double best = 0.0, after = 0.0;
            int bestX = -1;
            for (int x = 135; x <= 385 && best <= 0.005; x += 9)
            {
                clearAll(proc);
                clickXY(x, 285);
                auto xbuf = render(proc, 0.4, {});
                double r = rms(xbuf, 0.05, 0.35);
                if (r > best)
                {
                    best = r;
                    bestX = x;
                }
                clickXY(x, 285); // toggle back off
                auto ybuf = render(proc, 0.4, {});
                after = rms(ybuf, 0.1, 0.35);
            }
            std::snprintf(buf, sizeof(buf), "pedal rms=%.4f @x=%d after re-press=%.6f", best, bestX, after);
            audit("panel pedalboard", best > 0.005 && after < 0.001, buf);
        }
    }

    // --- DSP per device ------------------------------------------
    // Lower drawbars pitch: 8' concert, 4' +8ve, 2' +2 8ve.
    {
        const struct
        {
            int dev;
            double freq;
            const char* name;
        } cases[3] = {
            {0, 440.0, "d0 Lower 8 pitch"},
            {1, 880.0, "d1 Lower 4 pitch"},
            {2, 1760.0, "d2 Lower 2 pitch"},
        };
        for (const auto& c : cases)
        {
            setup(proc);
            setDevRaw(proc, c.dev, 8.0f);
            setDevRaw(proc, 4, 8.0f); // Lower Flute full
            auto x = renderNote(proc, 69, 0.8, 0.9f, 1);
            double g = goertzel(x, c.freq, 0.05, 0.7);
            double gOff = goertzel(x, c.freq * 1.5, 0.05, 0.7);
            std::snprintf(buf, sizeof(buf), "g(%.0f)=%.4f g(%.0f)=%.4f", c.freq, g, c.freq * 1.5, gOff);
            audit(c.name, g > gOff * 2.0 && g > 0.01, buf);
        }
        setup(proc);
        setDevRaw(proc, 3, 8.0f);
        setDevRaw(proc, 4, 8.0f);
        auto x = renderNote(proc, 69, 0.8, 0.9f, 1);
        double g660 = goertzel(x, 660.0, 0.05, 0.7);
        double g440 = goertzel(x, 440.0, 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "g660=%.4f g440=%.4f rms=%.4f", g660, g440, rms(x, 0.05, 0.7));
        audit("d3 Lower IV composite", g660 > 0.005 && g660 > g440, buf);
        // Flute vs Reed brightness (d4/d5 lower).
        setup(proc);
        setDevRaw(proc, 0, 8.0f);
        setDevRaw(proc, 4, 8.0f);
        auto xs = renderNote(proc, 69, 0.8, 0.9f, 1);
        clearAll(proc);
        setDevRaw(proc, 4, 0.0f);
        setDevRaw(proc, 5, 8.0f);
        auto xr = renderNote(proc, 69, 0.8, 0.9f, 1);
        std::snprintf(buf, sizeof(buf), "flute rms=%.4f bright=%.3f reed rms=%.4f bright=%.3f", rms(xs, 0.05, 0.7),
                      brightness(xs, 0.05, 0.7), rms(xr, 0.05, 0.7), brightness(xr, 0.05, 0.7));
        audit("d4/d5 Lower Flute/Reed",
              rms(xs, 0.05, 0.7) > 0.01 && rms(xr, 0.05, 0.7) > 0.01 &&
                  brightness(xr, 0.05, 0.7) > brightness(xs, 0.05, 0.7),
              buf);
    }
    // Upper drawbars pitch + II/III composites + flute/reed.
    {
        const struct
        {
            int dev;
            double freq;
            const char* name;
        } cases[3] = {
            {6, 440.0, "d6 Upper 16 pitch"},
            {7, 880.0, "d7 Upper 8 pitch"},
            {8, 1760.0, "d8 Upper 4 pitch"},
        };
        for (const auto& c : cases)
        {
            setup(proc);
            setDevRaw(proc, c.dev, 8.0f);
            setDevRaw(proc, 11, 8.0f);
            auto x = renderNote(proc, 69, 0.8, 0.9f, 2);
            double g = goertzel(x, c.freq, 0.05, 0.7);
            double gOff = goertzel(x, c.freq * 1.5, 0.05, 0.7);
            std::snprintf(buf, sizeof(buf), "g(%.0f)=%.4f g(%.0f)=%.4f", c.freq, g, c.freq * 1.5, gOff);
            audit(c.name, g > gOff * 2.0 && g > 0.01, buf);
        }
        setup(proc);
        setDevRaw(proc, 9, 8.0f);
        setDevRaw(proc, 11, 8.0f);
        auto x = renderNote(proc, 69, 0.8, 0.9f, 2);
        double gII = goertzel(x, 660.0, 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "II g660=%.4f rms=%.4f", gII, rms(x, 0.05, 0.7));
        audit("d9 Upper II composite", gII > 0.005, buf);
        setup(proc);
        setDevRaw(proc, 10, 8.0f);
        setDevRaw(proc, 11, 8.0f);
        auto y = renderNote(proc, 69, 0.8, 0.9f, 2);
        double gIII = goertzel(y, 1320.0, 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "III g1320=%.4f rms=%.4f", gIII, rms(y, 0.05, 0.7));
        audit("d10 Upper III composite", gIII > 0.005, buf);
        setup(proc);
        setDevRaw(proc, 6, 8.0f);
        setDevRaw(proc, 11, 8.0f);
        auto xs = renderNote(proc, 69, 0.8, 0.9f, 2);
        clearAll(proc);
        setDevRaw(proc, 11, 0.0f);
        setDevRaw(proc, 12, 8.0f);
        auto xr = renderNote(proc, 69, 0.8, 0.9f, 2);
        std::snprintf(buf, sizeof(buf), "flute rms=%.4f bright=%.3f reed rms=%.4f bright=%.3f", rms(xs, 0.05, 0.7),
                      brightness(xs, 0.05, 0.7), rms(xr, 0.05, 0.7), brightness(xr, 0.05, 0.7));
        audit("d11/d12 Upper Flute/Reed",
              rms(xs, 0.05, 0.7) > 0.01 && rms(xr, 0.05, 0.7) > 0.01 &&
                  brightness(xr, 0.05, 0.7) > brightness(xs, 0.05, 0.7),
              buf);
    }
    // Bass: d13 flute / d14 reed / d19 harmonics / d20 sustain.
    {
        setup(proc);
        setDevRaw(proc, 13, 8.0f);
        auto xf = renderNote(proc, 30, 0.8, 0.9f, 1);
        clearAll(proc);
        setDevRaw(proc, 13, 0.0f);
        setDevRaw(proc, 14, 8.0f);
        auto xr = renderNote(proc, 30, 0.8, 0.9f, 1);
        std::snprintf(buf, sizeof(buf), "bass flute rms=%.4f reed rms=%.4f bright %.3f/%.3f", rms(xf, 0.1, 0.7),
                      rms(xr, 0.1, 0.7), brightness(xf, 0.1, 0.7), brightness(xr, 0.1, 0.7));
        audit("d13/d14 Bass Flute/Reed (note<36 sounds)",
              rms(xf, 0.1, 0.7) > 0.01 && rms(xr, 0.1, 0.7) > 0.01 &&
                  brightness(xr, 0.1, 0.7) > brightness(xf, 0.1, 0.7),
              buf);
        setup(proc);
        setDevRaw(proc, 13, 8.0f);
        double off = rms(renderNote(proc, 30, 0.8, 0.9f, 1), 0.1, 0.7);
        clearAll(proc);
        setDevRaw(proc, 19, 1.0f);
        double on = rms(renderNote(proc, 30, 0.8, 0.9f, 1), 0.1, 0.7);
        std::snprintf(buf, sizeof(buf), "harmonics rms %.4f -> %.4f", off, on);
        audit("d19 Bass Harmonics", on > off * 1.2, buf);
        // d20: Bristol key-off truncates + KEYDONE, release
        // effectively unheard; tail must stay short either way.
        setup(proc);
        setDevRaw(proc, 13, 8.0f);
        setDevRaw(proc, 20, 0.0f);
        auto t0 = render(
            proc, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 30, 0.9f)}, {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 30)}});
        clearAll(proc);
        setDevRaw(proc, 20, 1.0f);
        auto t1 = render(
            proc, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 30, 0.9f)}, {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 30)}});
        std::snprintf(buf, sizeof(buf), "tail rms d20=0 %.6f d20=1 %.6f (Bristol cut)", rms(t0, 0.6, 0.95),
                      rms(t1, 0.6, 0.95));
        audit("d20 Bass Sustain (Bristol KEYDONE cut)", rms(t0, 0.6, 0.95) < 0.001 && rms(t1, 0.6, 0.95) < 0.001, buf);
    }
    // Percussives d15..d18 + d27..d30.
    {
        auto percSetup = [&]() {
            setup(proc);
            setDevRaw(proc, 11, 8.0f); // upper flute
            setDevRaw(proc, 30, 0.8f); // loud gain
            setDevRaw(proc, 27, 0.2f); // short decay
            setDevRaw(proc, 28, 0.9f); // long decay
            // Bristol dispatch: Vars perc knobs are dead (DCA);
            // Perc-L/S toggles load decay/4 and gain. Toggle
            // both on+off to load short decay + loud gain.
            render(proc, 0.02, {});
            setDevRaw(proc, 17, 1.0f);
            setDevRaw(proc, 18, 1.0f);
            render(proc, 0.02, {});
            setDevRaw(proc, 17, 0.0f);
            setDevRaw(proc, 18, 0.0f);
            render(proc, 0.02, {});
        };
        // d15 Perc-I: 4' group moves to perc env (decays away
        // while held) instead of sustaining in main table.
        percSetup();
        setDevRaw(proc, 8, 8.0f);
        auto mainX = renderNote(proc, 69, 1.5, 0.9f, 2);
        clearAll(proc);
        setDevRaw(proc, 15, 1.0f);
        auto percX = renderNote(proc, 69, 1.5, 0.9f, 2);
        std::snprintf(buf, sizeof(buf), "main late=%.4f perc peak=%.4f late=%.4f", rms(mainX, 1.0, 1.4),
                      peak(percX, 0.0, 0.1), rms(percX, 1.0, 1.4));
        audit("d15 Perc-I decays while held",
              peak(percX, 0.0, 0.1) > 0.01 && rms(percX, 1.0, 1.4) < rms(mainX, 1.0, 1.4) * 0.5, buf);
        // d16 Perc-II: II group percussive.
        percSetup();
        setDevRaw(proc, 9, 8.0f);
        auto mainY = renderNote(proc, 69, 1.5, 0.9f, 2);
        clearAll(proc);
        setDevRaw(proc, 16, 1.0f);
        auto percY = renderNote(proc, 69, 1.5, 0.9f, 2);
        std::snprintf(buf, sizeof(buf), "main late=%.4f perc early=%.4f late=%.4f", rms(mainY, 1.0, 1.4),
                      peak(percY, 0.0, 0.1), rms(percY, 1.0, 1.4));
        audit("d16 Perc-II decays while held",
              peak(percY, 0.0, 0.1) > 0.01 && rms(percY, 1.0, 1.4) < rms(mainY, 1.0, 1.4) * 0.5, buf);
        // d17 Perc-L + d27/d28 decay selection.
        percSetup();
        setDevRaw(proc, 8, 8.0f);
        setDevRaw(proc, 15, 1.0f);
        auto shortX = renderNote(proc, 69, 1.5, 0.9f, 2);
        clearAll(proc);
        setDevRaw(proc, 17, 1.0f);
        auto longX = renderNote(proc, 69, 1.5, 0.9f, 2);
        // Decay register = selected/4 (voxM2Perc): short
        // 0.05 decays almost instantly, long 0.225 rings
        // into the early window.
        std::snprintf(buf, sizeof(buf), "short early=%.4f long early=%.4f", rms(shortX, 0.02, 0.15),
                      rms(longX, 0.02, 0.15));
        audit("d17 Perc-L + d27/d28 decay/4",
              rms(longX, 0.02, 0.15) > rms(shortX, 0.02, 0.15) * 1.5 && rms(longX, 0.02, 0.15) > 0.01, buf);
        // d18 Perc-S + d29/d30 gain selection.
        percSetup();
        setDevRaw(proc, 8, 8.0f);
        setDevRaw(proc, 15, 1.0f);
        setDevRaw(proc, 17, 1.0f); // long decay: egain settles
        setDevRaw(proc, 29, 0.1f);
        setDevRaw(proc, 30, 0.9f);
        render(proc, 0.02, {});
        setDevRaw(proc, 18, 1.0f);
        render(proc, 0.02, {});
        setDevRaw(proc, 18, 0.0f);
        render(proc, 0.02, {});
        auto loudX = renderNote(proc, 69, 0.8, 0.9f, 2);
        clearAll(proc);
        setDevRaw(proc, 18, 1.0f);
        auto softX = renderNote(proc, 69, 0.8, 0.9f, 2);
        std::snprintf(buf, sizeof(buf), "loud early=%.4f soft early=%.4f", rms(loudX, 0.1, 0.5), rms(softX, 0.1, 0.5));
        audit("d18 Perc-S + d29/d30 gain", rms(loudX, 0.1, 0.5) > rms(softX, 0.1, 0.5) * 2.0, buf);
        // Global perc env: second note while held does not
        // retrigger (preops lvoices logic).
        percSetup();
        setDevRaw(proc, 8, 8.0f);
        setDevRaw(proc, 15, 1.0f);
        auto retrig = render(
            proc, 1.6,
            {{0, juce::MidiMessage::noteOn(2, 69, 0.9f)}, {(int) (0.8 * kSr), juce::MidiMessage::noteOn(2, 76, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "early=%.4f after 2nd note=%.4f", peak(retrig, 0.0, 0.1),
                      rms(retrig, 0.85, 1.2));
        audit("perc env no retrigger while held", rms(retrig, 0.85, 1.2) < peak(retrig, 0.0, 0.1) * 0.5, buf);
        // Vars perc decay knob alone is dead in Bristol
        // (dispatches to the DCA); moving Volume overwrites
        // env decay with the volume value (voxM2Volume 2/1).
        percSetup();
        setDevRaw(proc, 8, 8.0f);
        setDevRaw(proc, 15, 1.0f);
        setDevRaw(proc, 27, 1.0f); // dead until Perc-L toggle
        auto deadX = renderNote(proc, 69, 1.5, 0.9f, 2);
        clearAll(proc);
        setDevRaw(proc, 23, 0.79f); // volume dispatch: decay=0.79
        auto volX = renderNote(proc, 69, 1.5, 0.9f, 2);
        std::snprintf(buf, sizeof(buf), "dead-knob mid=%.4f vol-decay mid=%.4f", rms(deadX, 0.4, 0.8),
                      rms(volX, 0.4, 0.8));
        audit("d27 dead, volume overwrites perc decay", rms(volX, 0.4, 0.8) > rms(deadX, 0.4, 0.8) * 1.5, buf);
    }
    // Volume / vibrato / chorus d21,d23..d26.
    {
        setup(proc);
        setDevRaw(proc, 0, 8.0f);
        setDevRaw(proc, 4, 8.0f);
        setDevRaw(proc, 23, 0.2f);
        double lo = rms(renderNote(proc, 69, 0.8, 0.9f, 1), 0.05, 0.7);
        clearAll(proc);
        setDevRaw(proc, 23, 0.8f);
        double hi = rms(renderNote(proc, 69, 0.8, 0.9f, 1), 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "vol rms %.4f -> %.4f", lo, hi);
        audit("d23 Volume", hi > lo * 3.0, buf);

        setup(proc);
        setDevRaw(proc, 0, 8.0f);
        setDevRaw(proc, 4, 8.0f);
        auto dry = renderNote(proc, 69, 1.5, 0.9f, 1);
        clearAll(proc);
        setDevRaw(proc, 21, 1.0f);
        auto wet = renderNote(proc, 69, 1.5, 0.9f, 1);
        double d = diffRms(dry, wet, 0.3, 1.4);
        std::snprintf(buf, sizeof(buf), "dry rms=%.4f vib rms=%.4f diff=%.4f", rms(dry, 0.3, 1.4), rms(wet, 0.3, 1.4),
                      d);
        audit("d21 Vibrato on/off", rms(wet, 0.3, 1.4) > 0.01 && d > 0.01, buf);
        clearAll(proc);
        setDevRaw(proc, 25, 0.01f);
        auto shallow = renderNote(proc, 69, 1.5, 0.9f, 1);
        clearAll(proc);
        setDevRaw(proc, 25, 0.5f);
        auto deep = renderNote(proc, 69, 1.5, 0.9f, 1);
        std::snprintf(buf, sizeof(buf), "depth diff shallow=%.4f deep=%.4f", diffRms(dry, shallow, 0.3, 1.4),
                      diffRms(dry, deep, 0.3, 1.4));
        audit("d25 Vibrato Depth", diffRms(dry, deep, 0.3, 1.4) > diffRms(dry, shallow, 0.3, 1.4), buf);
        clearAll(proc);
        setDevRaw(proc, 25, 0.0558035746216774f);
        setDevRaw(proc, 24, 0.01f);
        auto slow = renderNote(proc, 69, 1.5, 0.9f, 1);
        clearAll(proc);
        setDevRaw(proc, 24, 0.3f);
        auto fast = renderNote(proc, 69, 1.5, 0.9f, 1);
        std::snprintf(buf, sizeof(buf), "speed diff=%.4f", diffRms(slow, fast, 0.3, 1.4));
        audit("d24 Vibrato Speed", diffRms(slow, fast, 0.3, 1.4) > 0.005, buf);
        clearAll(proc);
        setDevRaw(proc, 24, 0.03125f);
        setDevRaw(proc, 26, 1.0f);
        auto chorus = renderNote(proc, 69, 1.5, 0.9f, 1);
        std::snprintf(buf, sizeof(buf), "vib rms=%.4f chorus rms=%.4f diff=%.4f", rms(wet, 0.3, 1.4),
                      rms(chorus, 0.3, 1.4), diffRms(wet, chorus, 0.3, 1.4));
        audit("d26 Vibra Chorus", diffRms(wet, chorus, 0.3, 1.4) > 0.005, buf);
    }
    // Withdrawn d31..d36: no DSP effect in Bristol.
    {
        setup(proc);
        setDevRaw(proc, 0, 8.0f);
        setDevRaw(proc, 4, 8.0f);
        auto a = renderNote(proc, 69, 0.8, 0.9f, 1);
        clearAll(proc);
        for (int i = 31; i <= 33; ++i)
        {
            setDevRaw(proc, i, 1.0f);
        }
        for (int i = 34; i <= 36; ++i)
        {
            setDevRaw(proc, i, 1.0f);
        }
        auto b = renderNote(proc, 69, 0.8, 0.9f, 1);
        std::snprintf(buf, sizeof(buf), "diff=%.6f (no reverb in Bristol)", diffRms(a, b, 0.05, 0.7));
        audit("d31-d36 withdrawn no DSP", diffRms(a, b, 0.05, 0.7) < 0.0001, buf);
    }
    // Voice behaviour: polyphony, channel split, velocity,
    // pedal, CC123/120, panic, pitch wheel, state.
    {
        setup(proc);
        setDevRaw(proc, 0, 8.0f);
        setDevRaw(proc, 4, 8.0f);
        setDevRaw(proc, 6, 8.0f);
        setDevRaw(proc, 11, 8.0f);
        double single = rms(renderNote(proc, 69, 0.8, 0.9f, 1), 0.05, 0.7);
        clearAll(proc);
        std::vector<Event> chord;
        for (int n = 60; n < 72; ++n)
        {
            chord.push_back({0, juce::MidiMessage::noteOn(1, n, 0.9f)});
        }
        for (int n = 60; n < 72; ++n)
        {
            chord.push_back({0, juce::MidiMessage::noteOn(2, n, 0.9f)});
        }
        double poly = rms(render(proc, 0.8, chord), 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "single=%.4f 24-note both=%.4f", single, poly);
        audit("polyphony both manuals", poly > single * 1.5, buf);
        clearAll(proc);
        double ch3 = rms(renderNote(proc, 69, 0.8, 0.9f, 3), 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "channel3 rms=%.6f", ch3);
        audit("channel 3 ignored (Bristol N/N+1)", ch3 < 0.001, buf);
        clearAll(proc);
        double vLo = rms(renderNote(proc, 69, 0.8, 0.2f, 1), 0.05, 0.7);
        clearAll(proc);
        double vHi = rms(renderNote(proc, 69, 0.8, 1.0f, 1), 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "manual vel rms %.4f vs %.4f", vLo, vHi);
        audit("manual velocity ignored", std::abs(vLo - vHi) < 0.001, buf);
        setup(proc);
        setDevRaw(proc, 13, 8.0f);
        double bLo = rms(renderNote(proc, 30, 0.8, 0.2f, 1), 0.1, 0.7);
        clearAll(proc);
        double bHi = rms(renderNote(proc, 30, 0.8, 1.0f, 1), 0.1, 0.7);
        std::snprintf(buf, sizeof(buf), "bass vel rms %.4f vs %.4f", bLo, bHi);
        audit("bass velocity via env gain", bHi > bLo * 2.0, buf);
    }
    {
        setup(proc);
        setDevRaw(proc, 0, 8.0f);
        setDevRaw(proc, 4, 8.0f);
        auto x = render(proc, 1.2,
                        {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
                         {0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                         {(int) (0.3 * kSr), juce::MidiMessage::noteOff(1, 69)},
                         {(int) (0.8 * kSr), juce::MidiMessage::controllerEvent(1, 64, 0)}});
        std::snprintf(buf, sizeof(buf), "pedal held=%.4f after=%.6f", rms(x, 0.5, 0.75), rms(x, 0.95, 1.15));
        audit("sustain pedal", rms(x, 0.5, 0.75) > 0.01 && rms(x, 0.95, 1.15) < 0.001, buf);
        clearAll(proc);
        auto y = render(proc, 1.0,
                        {{0, juce::MidiMessage::noteOn(2, 69, 0.9f)},
                         {(int) (0.4 * kSr), juce::MidiMessage::controllerEvent(2, 123, 0)}});
        setDevRaw(proc, 6, 8.0f);
        setDevRaw(proc, 11, 8.0f);
        clearAll(proc);
        auto z = render(proc, 1.0,
                        {{0, juce::MidiMessage::noteOn(2, 69, 0.9f)},
                         {(int) (0.4 * kSr), juce::MidiMessage::controllerEvent(2, 120, 0)}});
        std::snprintf(buf, sizeof(buf), "cc123 tail=%.6f cc120 tail=%.6f", rms(y, 0.6, 0.95), rms(z, 0.6, 0.95));
        audit("CC123/CC120 upper", rms(z, 0.6, 0.95) < 0.001, buf);
        clearAll(proc);
        renderNote(proc, 69, 0.3, 0.9f, 1);
        proc.requestPanic();
        double pr = rms(render(proc, 0.5, {}), 0.05, 0.45);
        std::snprintf(buf, sizeof(buf), "panic rms=%.6f", pr);
        audit("panic (editor close)", pr < 0.001, buf);
        setup(proc);
        setDevRaw(proc, 0, 8.0f);
        setDevRaw(proc, 4, 8.0f);
        auto w = render(proc, 0.8,
                        {{0, juce::MidiMessage::pitchWheel(1, 16383)}, {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double pw = measurePitch(w, 0.05, 0.5);
        std::snprintf(buf, sizeof(buf), "bent pitch=%.1f", pw);
        audit("pitch wheel +2st", pw > 480.0 && pw < 510.0, buf);
        render(proc, 0.1,
               {{0, juce::MidiMessage::pitchWheel(1, 8192)}, {0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
    }
    {
        setup(proc);
        setDevRaw(proc, 0, 5.0f);
        juce::MemoryBlock state;
        proc.getStateInformation(state);
        setDevRaw(proc, 0, 1.0f);
        proc.setStateInformation(state.getData(), (int) state.getSize());
        std::snprintf(buf, sizeof(buf), "lower8 restored=%.0f", rawDev(proc, 0));
        audit("state persistence", rawDev(proc, 0) == 5.0f, buf);
    }

    std::printf("AUDIT SUMMARY %d/%d passed\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
