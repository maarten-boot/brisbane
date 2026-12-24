/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// dx7_audit_test.cpp - Bristol - Yamaha DX7 audit.
// Every Brighton panel device: dispatch (real Brighton mouse
// probe) -> APVTS parameter -> measured DSP effect; all 24
// DXalgoN algorithms and all 41 factory dx<N>.mem programmes
// measured. Bristol originals (brightonDX.c / bristoldx.c /
// dxop.c / memory/dx/*.mem) are ground truth. Run from the
// synth folder so bitmaps/ is found:
//   ./BristolYamahaDX7Tests [bitmapRoot]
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
static void renderBoth(DxProcessor& p, double seconds, std::vector<Event> events, std::vector<float>& outL,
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
static std::vector<float> render(DxProcessor& p, double seconds, std::vector<Event> events)
{
    std::vector<float> l, r;
    renderBoth(p, seconds, events, l, r);
    return l;
}
static std::vector<float> renderNote(DxProcessor& p, int note, double seconds, float vel = 0.9f)
{
    return render(p, seconds, {{0, juce::MidiMessage::noteOn(1, note, vel)}});
}
static void setDevRaw(DxProcessor& p, int i, float raw)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    if (auto* param = p.apvts.getParameter(id))
    {
        param->setValueNotifyingHost(param->convertTo0to1(raw));
    }
}
static float rawDev(DxProcessor& p, int i)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    return p.apvts.getRawParameterValue(id)->load();
}
static void clearAll(DxProcessor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    render(p, 0.2,
           {{0, juce::MidiMessage::controllerEvent(1, 64, 0)},
            {0, juce::MidiMessage::controllerEvent(1, 123, 0)},
            {0, juce::MidiMessage::pitchWheel(1, 8192)}});
    render(p, 0.1, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
}
// Baseline simple patch: algorithm 23 (all carriers),
// every operator sine carrier transpose 2 tune 0.5, fast
// attack, sustain 0.8, pan 0.5, volume 0.8. Caller overrides.
static void setAlgo(DxProcessor& p, int algo)
{
    for (int i = 0; i < 24; ++i)
    {
        setDevRaw(p, 120 + i, i == algo ? 1.0f : 0.0f);
    }
}
static void setup(DxProcessor& p)
{
    clearAll(p);
    for (int o = 0; o < 6; ++o)
    {
        const float vals[20] = {0.3f, 0.5f, 2.0f, 0.8f, 0.0f, 0.0f, 0.5f, 0.8f, 0.3f, 0.0f,
                                0.5f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
        for (int j = 0; j < 20; ++j)
        {
            setDevRaw(p, o * 20 + j, vals[j]);
        }
    }
    setAlgo(p, 23);
    setDevRaw(p, 144, 0.0f);
    setDevRaw(p, 145, 0.0f);
    setDevRaw(p, 146, 0.8f);
    setDevRaw(p, 147, 0.0f);
    setDevRaw(p, 148, 0.0f);
    render(p, 0.05, {{0, juce::MidiMessage::controllerEvent(1, 1, 64)}});
}
static void soloOp(DxProcessor& p, int op)
{
    for (int o = 0; o < 6; ++o)
    {
        setDevRaw(p, o * 20 + 3, o == op ? 0.8f : 0.0f);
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
static DxProcessor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
    {
        g_proc->handleBrightonMsg(controller, oper, value);
    }
}
// Panel geometry (brightonDX.c, 1000-scale in 820x300):
//  op panels (20/345/666, 15/254, 310, 230)
//  algo panel (20,508,310,220), mem panel (666,508,310,220)
//  keyboard (110,735,870,260), mods (19,745,90,230)
static int px1000(double x)
{
    return (int) (x * 820.0 / 1000.0);
}
static int py1000(double y)
{
    return (int) (y * 300.0 / 1000.0);
}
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
        bjMouse(g_win, 2, cx, cy + (up ? -3 * i : 3 * i), 1);
    }
    bjMouse(g_win, 1, cx, cy + (up ? -18 : 18), 1);
    bjPump(g_win);
}
static void dragKnobXY(int cx, int cy, bool up)
{
    const int r = 7;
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
    if (index < 120)
    {
        panel = index / 20;
        dev = index % 20;
    }
    else
    {
        panel = 6;
        dev = index - 120;
    }
}
static void setPanelDev(DxProcessor& p, int index, float value)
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
// Operator device centre. Locations rel centres (brightonDX.c
// DX7 table): knobs C1..C7 = 158..896 step 123, centre +150;
// rows R1=150 R2=665 centre +150. Release/pan centre rel
// 1046 is past the panel edge (knob overlaps the next
// panel in Bristol); probe its visible left part instead.
static void opXY(int op, int field, int& x, int& y)
{
    static const double cx[16] = {308, 554, 677, 431, 670, 308, 800, 923, 1046, 185, 1046, 760, 850, 431, 554, 677};
    static const double cy[16] = {815, 815, 815, 815, 790, 300, 300, 300, 300, 815, 815, 790, 790, 300, 300, 300};
    const double panelX = (op % 3 == 0) ? 20 : (op % 3 == 1) ? 345 : 666;
    const double panelY = op < 3 ? 15 : 254;
    double relx = cx[field];
    if (relx > 1000.0)
    {
        relx = 960.0; // visible part of knob
    }
    x = px1000(panelX + relx * 310.0 / 1000.0);
    y = py1000(panelY + cy[field] * 230.0 / 1000.0);
}
static void probeKnob(DxProcessor& proc, int index, int x, int y, float start = 0.2f)
{
    setPanelDev(proc, index, start);
    const float before = rawDev(proc, index);
    // Knob rects overlap (width 76px, spacing 31px); Brighton
    // hit-testing picks the containing device with the largest
    // left edge, so press just inside the target's left edge
    // and drag vertically (angle still sweeps the value).
    dragXY(x - 35, y, true);
    if (std::abs(rawDev(proc, index) - before) <= 0.01f)
    {
        dragXY(x - 35, y, false);
    }
    if (std::abs(rawDev(proc, index) - before) <= 0.01f)
    {
        dragKnobXY(x, y, true);
    }
    const float after = rawDev(proc, index);
    char name[64];
    std::snprintf(name, sizeof(name), "mouse probe d%d", index);
    std::snprintf(buf, sizeof(buf), "%.3f -> %.3f @(%d,%d)", before, after, x, y);
    audit(name, std::abs(after - before) > 0.01f, buf);
}
static void probeKnobCentre(DxProcessor& proc, int index, int x, int y)
{
    setPanelDev(proc, index, 0.2f);
    const float before = rawDev(proc, index);
    dragKnobXY(x, y, true);
    if (std::abs(rawDev(proc, index) - before) <= 0.01f)
    {
        dragKnobXY(x, y, false);
    }
    const float after = rawDev(proc, index);
    char name[64];
    std::snprintf(name, sizeof(name), "mouse probe d%d", index);
    std::snprintf(buf, sizeof(buf), "%.3f -> %.3f @(%d,%d)", before, after, x, y);
    audit(name, std::abs(after - before) > 0.01f, buf);
}
static void probeButton(DxProcessor& proc, int index, int x, int y)
{
    setPanelDev(proc, index, 0.0f);
    clickXY(x, y);
    char name[64];
    std::snprintf(name, sizeof(name), "mouse probe d%d button", index);
    std::snprintf(buf, sizeof(buf), "d%d=%.3f @(%d,%d)", index, rawDev(proc, index), x, y);
    audit(name, rawDev(proc, index) > 0.5f, buf);
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRoot = argc > 1 ? argv[1] : ".";
    auto procPtr = std::make_unique<DxProcessor>();
    DxProcessor& proc = *procPtr;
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

    // --- Defaults = dx0.mem startup, sounds ---------------------
    {
        DxVoice::Params d;
        bool ok = true;
        int badDev = -1;
        for (int i = 0; i < 149; ++i)
        {
            if (std::abs(rawDev(proc, i) - d.d[(size_t) i]) > 0.001f)
            {
                ok = false;
                badDev = i;
            }
        }
        std::snprintf(buf, sizeof(buf), "badDev=%d algo22=%.0f vol=%.3f", badDev, rawDev(proc, 142), rawDev(proc, 146));
        audit("defaults = dx0.mem startup", ok, buf);
        auto x = renderNote(proc, 69, 1.5);
        double r = rms(x, 0.05, 1.2);
        std::snprintf(buf, sizeof(buf), "rms=%.4f peak=%.4f pitch=%.1f", r, peak(x, 0.0, 1.5),
                      measurePitch(x, 0.05, 0.6));
        audit("startup dx0 sounds", r > 0.003, buf);
        double idle = rms(render(proc, 0.5, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}}), 0.2, 0.5);
        std::snprintf(buf, sizeof(buf), "idle rms=%.6f", idle);
        audit("idle silence (not rendered)", idle < 0.001, buf);
    }

    // --- Factory programmes: 41 seeded slots, all sound ---------
    {
        std::vector<float> slots((size_t) BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE);
        std::vector<unsigned char> occupied((size_t) BJ_MEMORY_SLOTS);
        bjMemoryExport(slots.data(), occupied.data());
        int occ = 0;
        for (auto o : occupied)
        {
            occ += o ? 1 : 0;
        }
        std::snprintf(buf, sizeof(buf), "occupied=%d (41 factory)", occ);
        audit("factory slots seeded", occ == 41, buf);
        std::vector<float> first;
        for (int i = 0; i < BJ_MEMORY_SLOTS; ++i)
        {
            if (!occupied[(size_t) i])
            {
                continue;
            }
            clearAll(proc);
            for (int d = 0; d < 149; ++d)
            {
                setDevRaw(proc, d, slots[(size_t) i * BJ_MEMORY_ACTIVE + d]);
            }
            std::vector<float> l, r;
            renderBoth(proc, 1.2, {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)}}, l, r);
            double rl = rms(l, 0.02, 1.0), rr = rms(r, 0.02, 1.0);
            double pk = std::max(peak(l, 0.0, 1.2), peak(r, 0.0, 1.2));
            char name[64];
            std::snprintf(name, sizeof(name), "factory dx%d sounds", i);
            std::snprintf(buf, sizeof(buf), "rmsL=%.4f rmsR=%.4f peak=%.3f", rl, rr, pk);
            audit(name, (rl > 0.001 || rr > 0.001) && pk < 2.0, buf);
            if (i == 0)
            {
                first = l;
            }
            if (i == 1)
            {
                double dd = diffRms(first, l, 0.02, 1.0);
                std::snprintf(buf, sizeof(buf), "dx0 vs dx1 diff=%.4f", dd);
                audit("factory programmes differ", dd > 0.003, buf);
            }
        }
        // Host program change: 1 = factory dx1, 55 = FRE
        clearAll(proc);
        setDevRaw(proc, 146, 0.11f);
        render(proc, 0.1, {{0, juce::MidiMessage::programChange(1, 1)}});
        std::snprintf(buf, sizeof(buf), "vol=%.3f algo3=%.0f", rawDev(proc, 146), rawDev(proc, 123));
        audit("program 1 = factory dx1", std::abs(rawDev(proc, 146) - 0.7351f) < 0.01f && rawDev(proc, 123) > 0.5f,
              buf);
        float before = rawDev(proc, 146);
        render(proc, 0.1, {{0, juce::MidiMessage::programChange(1, 55)}});
        std::snprintf(buf, sizeof(buf), "vol %.3f -> %.3f", before, rawDev(proc, 146));
        audit("program 55 empty = FRE", rawDev(proc, 146) == before, buf);
    }

    // --- All 24 algorithms measured ------------------------------
    {
        std::vector<float> algo23;
        for (int algo = 0; algo < 24; ++algo)
        {
            setup(proc);
            // Modulators audible in every routing: out gain
            // high, in gain moderate.
            for (int o = 0; o < 6; ++o)
            {
                setDevRaw(proc, o * 20 + 0, 0.25f);
                setDevRaw(proc, o * 20 + 3, 0.9f);
            }
            setAlgo(proc, algo);
            std::vector<float> l, r;
            renderBoth(proc, 1.0, {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)}}, l, r);
            double rl = rms(l, 0.02, 0.9), rr = rms(r, 0.02, 0.9);
            char name[64];
            std::snprintf(name, sizeof(name), "algorithm %d", algo);
            std::snprintf(buf, sizeof(buf), "rmsL=%.4f rmsR=%.4f", rl, rr);
            if (algo == 13)
            {
                // Bristol merges unwritten op4buf: silent fresh.
                audit(name, rl < 0.001 && rr < 0.001, buf);
            }
            else if (algo == 14)
            {
                audit(name, rr > 0.003 && rl < 0.001, buf);
            }
            else
            {
                audit(name, rl > 0.003 && rr > 0.003, buf);
            }
            if (algo == 23)
            {
                algo23 = l;
            }
            if (algo == 1)
            {
                setup(proc);
                setAlgo(proc, 23);
                auto x23 = renderNote(proc, 60, 1.0);
                double dd = diffRms(l, x23, 0.02, 0.9);
                std::snprintf(buf, sizeof(buf), "algo1 vs algo23 diff=%.4f", dd);
                audit("algorithms differ", dd > 0.003, buf);
            }
        }
        (void) algo23;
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
    setup(proc);
    for (int i = 0; i < 149; ++i)
    {
        if (i % 20 < 16 || i >= 120)
        {
            setPanelDev(proc, i, rawDev(proc, i));
        }
    }
    bjPump(g_win);
    dumpPpm("panel.ppm");

    // Mouse probe every operator device (knobs + buttons)
    for (int o = 0; o < 6; ++o)
    {
        for (int f = 0; f < 16; ++f)
        {
            int x, y;
            opXY(o, f, x, y);
            if (f == 4 || f == 11 || f == 12)
            {
                probeButton(proc, o * 20 + f, x, y);
            }
            else if (f == 2)
            {
                probeKnob(proc, o * 20 + f, x, y, 1.0f);
            }
            else
            {
                probeKnob(proc, o * 20 + f, x, y);
            }
        }
    }
    // Algorithm buttons in sequence (radio exclusions)
    for (int i = 0; i < 24; ++i)
    {
        const double relx = 50 + (i % 8) * 50 + 22.5;
        const double rely = 150 + (i / 8) * 275 + 125;
        int x = px1000(20 + relx * 310.0 / 1000.0);
        int y = py1000(508 + rely * 220.0 / 1000.0);
        clickXY(x, y);
        char name[64];
        std::snprintf(name, sizeof(name), "mouse probe d%d algo", 120 + i);
        int onCount = 0;
        for (int j = 0; j < 24; ++j)
        {
            if (rawDev(proc, 120 + j) > 0.5f)
            {
                ++onCount;
            }
        }
        std::snprintf(buf, sizeof(buf), "d%d=%.0f on=%d @(%d,%d)", 120 + i, rawDev(proc, 120 + i), onCount, x, y);
        audit(name, rawDev(proc, 120 + i) > 0.5f && onCount == 1, buf);
    }
    // Global knobs 144/145/146 + tune button 147
    {
        // 144: rel (703+155, 150+155); 145: (858, 665+155);
        // 146 volume centre rel 1030 past panel edge: visible
        // left part rel 960.
        probeKnob(proc, 144, px1000(20 + 858 * 0.31), py1000(508 + 305 * 0.22));
        probeKnob(proc, 145, px1000(20 + 858 * 0.31), py1000(508 + 820 * 0.22));
        probeKnobCentre(proc, 146, px1000(20 + 960 * 0.31), py1000(508 + 820 * 0.22));
        // Tune button: set tunes off-centre, click, all 0.5
        for (int o = 0; o < 6; ++o)
        {
            setPanelDev(proc, o * 20 + 1, 0.8f);
        }
        int x = px1000(20 + 917.5 * 0.31);
        int y = py1000(508 + 315 * 0.22);
        clickXY(x, y);
        bool ok = true;
        for (int o = 0; o < 6; ++o)
        {
            if (std::abs(rawDev(proc, o * 20 + 1) - 0.5f) > 0.01f)
            {
                ok = false;
            }
        }
        std::snprintf(buf, sizeof(buf), "tunes=%.2f..%.2f @(%d,%d)", rawDev(proc, 1), rawDev(proc, 101), x, y);
        audit("mouse probe d147 tune button", ok, buf);
    }
    // Memory panel: digit, save/load, seek.
    // Mem panel (666,508,310,220); mempanel devices:
    // digits MC0..2=500/580/660, MR0..3=100/310/520/730;
    // load (290,730), save (410,730), midi (60/175,730),
    // up/down (500/660,730). Sizes 75x200 / 45x200.
    {
        auto memXY = [](double relx, double rely) {
            return std::pair<int, int>{px1000(666 + relx * 310.0 / 1000.0), py1000(508 + rely * 220.0 / 1000.0)};
        };
        setup(proc);
        for (int i = 0; i < 149; ++i)
        {
            if (i % 20 < 16 || i >= 120)
            {
                setPanelDev(proc, i, rawDev(proc, i));
            }
        }
        bjPump(g_win);
        setPanelDev(proc, 146, 0.42f);
        auto digit = memXY(580 + 37, 730 + 100); // digit 0
        auto save = memXY(410 + 22, 730 + 100);
        auto load = memXY(290 + 22, 730 + 100);
        auto memUp = memXY(660 + 37, 730 + 100);
        clickXY(digit.first, digit.second); // location -> 0
        bjPump(g_win);
        clickXY(save.first, save.second); // save over slot 0
        bjPump(g_win);
        setPanelDev(proc, 146, 0.9f);
        clickXY(load.first, load.second);
        bjPump(g_win);
        std::snprintf(buf, sizeof(buf), "vol after mem save/load=%.3f", rawDev(proc, 146));
        audit("mem save/load roundtrip", std::abs(rawDev(proc, 146) - 0.42f) < 0.02f, buf);
        clickXY(memUp.first, memUp.second); // seek next occupied
        bjPump(g_win);
        std::snprintf(buf, sizeof(buf), "vol after mem up=%.3f algo3=%.0f", rawDev(proc, 146), rawDev(proc, 123));
        audit("mem up seeks occupied slot (dx1)", std::abs(rawDev(proc, 146) - 0.7351f) < 0.02f, buf);
    }
    // Panel keyboard: press sounds, re-press toggles off.
    {
        setup(proc);
        for (int o = 0; o < 6; ++o)
        {
            setDevRaw(proc, o * 20 + 8, 0.05f);
        }
        for (int i = 0; i < 149; ++i)
        {
            if (i % 20 < 16 || i >= 120)
            {
                setPanelDev(proc, i, rawDev(proc, i));
            }
        }
        bjPump(g_win);
        clickXY(400, 260);
        auto x = render(proc, 0.8, {});
        double r1 = rms(x, 0.05, 0.7);
        clickXY(400, 260);
        auto y = render(proc, 0.8, {});
        double r2 = rms(y, 0.3, 0.7);
        std::snprintf(buf, sizeof(buf), "key rms=%.4f after re-press=%.6f", r1, r2);
        audit("panel keyboard note on/off", r1 > 0.003 && r2 < r1 * 0.5, buf);
        render(proc, 0.1, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
    }

    // --- DSP per operator field (measured) -----------------------
    // Out gain / pan / transpose / tune per operator (algo 23,
    // solo carrier).
    for (int o = 0; o < 6; ++o)
    {
        char name[64];
        setup(proc);
        soloOp(proc, o);
        setDevRaw(proc, o * 20 + 3, 0.2f);
        double lo = rms(renderNote(proc, 60, 0.8), 0.05, 0.7);
        clearAll(proc);
        setDevRaw(proc, o * 20 + 3, 0.9f);
        double hi = rms(renderNote(proc, 60, 0.8), 0.05, 0.7);
        std::snprintf(name, sizeof(name), "OP%d out gain", o + 1);
        std::snprintf(buf, sizeof(buf), "rms %.4f -> %.4f", lo, hi);
        audit(name, hi > lo * 2.0, buf);

        setup(proc);
        soloOp(proc, o);
        setDevRaw(proc, o * 20 + 10, 0.0f);
        std::vector<float> l, r;
        renderBoth(proc, 0.8, {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)}}, l, r);
        double rl = rms(l, 0.05, 0.7), rr = rms(r, 0.05, 0.7);
        std::snprintf(name, sizeof(name), "OP%d pan left", o + 1);
        std::snprintf(buf, sizeof(buf), "rmsL=%.4f rmsR=%.4f", rl, rr);
        audit(name, rl > 0.01 && rr < rl * 0.1, buf);

        setup(proc);
        soloOp(proc, o);
        double p2 = measurePitch(renderNote(proc, 69, 0.8), 0.05, 0.6);
        clearAll(proc);
        setDevRaw(proc, o * 20 + 2, 3.0f); // transpose x2
        double p3 = measurePitch(renderNote(proc, 69, 0.8), 0.05, 0.6);
        std::snprintf(name, sizeof(name), "OP%d transpose", o + 1);
        std::snprintf(buf, sizeof(buf), "pitch %.1f -> %.1f", p2, p3);
        audit(name, p2 > 400 && p2 < 480 && p3 > p2 * 1.8, buf);

        setup(proc);
        soloOp(proc, o);
        setDevRaw(proc, o * 20 + 1, 1.0f); // tune +7 st
        double pt = measurePitch(renderNote(proc, 69, 0.8), 0.05, 0.6);
        std::snprintf(name, sizeof(name), "OP%d tune +7st", o + 1);
        std::snprintf(buf, sizeof(buf), "pitch=%.1f (440*2^7/12=659)", pt);
        audit(name, pt > 600 && pt < 720, buf);
    }
    // Envelope fields on OP1 solo carrier.
    {
        setup(proc);
        soloOp(proc, 0);
        setDevRaw(proc, 5, 0.99f); // slow attack
        auto atkX = renderNote(proc, 60, 1.5);
        double early = rms(atkX, 0.02, 0.15); // after egain transient
        clearAll(proc);
        setDevRaw(proc, 5, 0.0f);
        double fast = rms(renderNote(proc, 60, 1.5), 0.02, 0.15);
        std::snprintf(buf, sizeof(buf), "early rms slow=%.4f fast=%.4f d5=%.3f", early, fast, rawDev(proc, 5));
        audit("OP1 attack", fast > early * 2.0, buf);

        setup(proc);
        soloOp(proc, 0);
        setDevRaw(proc, 7, 0.0f);
        setDevRaw(proc, 6, 0.0f);
        double dFast = rms(renderNote(proc, 60, 1.5), 0.8, 1.4);
        clearAll(proc);
        setDevRaw(proc, 6, 0.9f); // slow decay to sustain 0
        double dSlow = rms(renderNote(proc, 60, 1.5), 0.8, 1.4);
        std::snprintf(buf, sizeof(buf), "late rms decayFast=%.5f decaySlow=%.4f", dFast, dSlow);
        audit("OP1 decay", dSlow > dFast * 3.0 + 0.002, buf);

        setup(proc);
        soloOp(proc, 0);
        setDevRaw(proc, 6, 0.0f);
        setDevRaw(proc, 7, 0.1f);
        double sLo = rms(renderNote(proc, 60, 1.0), 0.4, 0.9);
        clearAll(proc);
        setDevRaw(proc, 7, 0.9f);
        double sHi = rms(renderNote(proc, 60, 1.0), 0.4, 0.9);
        std::snprintf(buf, sizeof(buf), "sustain rms %.4f -> %.4f", sLo, sHi);
        audit("OP1 sustain", sHi > sLo * 2.0, buf);

        setup(proc);
        soloOp(proc, 0);
        setDevRaw(proc, 8, 0.0f);
        auto relFast = render(
            proc, 2.0,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)}, {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 60)}});
        clearAll(proc);
        setDevRaw(proc, 8, 0.9f);
        auto relSlow = render(
            proc, 2.0,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)}, {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 60)}});
        std::snprintf(buf, sizeof(buf), "tail rms fast=%.5f slow=%.4f", rms(relFast, 1.2, 1.9), rms(relSlow, 1.2, 1.9));
        audit("OP1 release", rms(relSlow, 1.2, 1.9) > rms(relFast, 1.2, 1.9) * 3.0 + 0.002, buf);

        // L1/attack2/L2: L1 low, slow attack2 to L2 high vs
        // compat mode (L1=0).
        setup(proc);
        soloOp(proc, 0);
        setDevRaw(proc, 13, 0.15f);
        setDevRaw(proc, 14, 0.85f);
        setDevRaw(proc, 15, 0.95f);
        setDevRaw(proc, 6, 0.9f);
        auto env = renderNote(proc, 60, 2.0);
        double eEarly = rms(env, 0.05, 0.3), eLate = rms(env, 1.2, 1.9);
        std::snprintf(buf, sizeof(buf), "L1/A2/L2 rms early=%.4f late=%.4f", eEarly, eLate);
        audit("OP1 L1 attack2 L2", eLate > eEarly * 1.5, buf);

        // Touch: velocity tracking amount.
        setup(proc);
        soloOp(proc, 0);
        setDevRaw(proc, 9, 1.0f);
        double vLo = rms(renderNote(proc, 60, 0.8, 0.15f), 0.05, 0.7);
        clearAll(proc);
        double vHi = rms(renderNote(proc, 60, 0.8, 1.0f), 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "touch vel rms %.4f vs %.4f", vLo, vHi);
        audit("OP1 touch velocity", vHi > vLo * 2.0, buf);

        // LFO button: non-key operator at lfobuf step
        // (0.001+cc1/2, cc1=0.5 -> ~10.8 Hz x transpose).
        setup(proc);
        soloOp(proc, 0);
        setDevRaw(proc, 2, 4.0f); // transpose x4
        double pKey = measurePitch(renderNote(proc, 69, 0.8), 0.05, 0.6);
        clearAll(proc);
        setDevRaw(proc, 4, 1.01f); // LFO mode
        auto lfoX = renderNote(proc, 69, 1.5);
        double pLfo = measurePitch(lfoX, 0.1, 1.2);
        std::snprintf(buf, sizeof(buf), "pitch key=%.1f lfo=%.1f g43=%.4f g440=%.4f rms=%.4f", pKey, pLfo,
                      goertzel(lfoX, 43.2, 0.1, 1.2), goertzel(lfoX, 440.0, 0.1, 1.2), rms(lfoX, 0.1, 1.2));
        audit("OP1 LFO button",
              pKey > 1500 && pKey < 2000 && goertzel(lfoX, 43.2, 0.1, 1.2) > 0.005 &&
                  goertzel(lfoX, 440.0, 0.1, 1.2) < 0.001,
              buf);
    }
    // In gain / IGC / OGC: algo 1, OP1 -> OP2 -> OP3 carrier
    // (OP4-6 silent via out gain 0 on carrier OP6 stack).
    {
        auto fmSetup = [&]() {
            setup(proc);
            setAlgo(proc, 1);
            for (int o = 0; o < 6; ++o)
            {
                setDevRaw(proc, o * 20 + 3, 0.9f);
            }
            setDevRaw(proc, 5 * 20 + 3, 0.0f); // second stack off
            setDevRaw(proc, 2 * 20 + 10, 0.5f);
        };
        fmSetup();
        setDevRaw(proc, 1 * 20 + 0, 0.0f); // OP2 in gain 0
        setDevRaw(proc, 2 * 20 + 0, 0.0f); // OP3 in gain 0
        auto clean = renderNote(proc, 60, 1.0);
        clearAll(proc);
        setDevRaw(proc, 2 * 20 + 0, 0.6f); // FM into carrier
        auto fm = renderNote(proc, 60, 1.0);
        double d = diffRms(clean, fm, 0.05, 0.9);
        std::snprintf(buf, sizeof(buf), "bright clean=%.3f fm=%.3f diff=%.4f", brightness(clean, 0.05, 0.9),
                      brightness(fm, 0.05, 0.9), d);
        audit("OP3 in gain (FM depth)", d > 0.005, buf);

        // IGC: OP3 igain scaled by CC1.
        fmSetup();
        setDevRaw(proc, 2 * 20 + 0, 0.6f);
        setDevRaw(proc, 2 * 20 + 11, 1.01f); // IGC on
        render(proc, 0.05, {{0, juce::MidiMessage::controllerEvent(1, 1, 0)}});
        auto igc0 = renderNote(proc, 60, 1.0);
        clearAll(proc);
        render(proc, 0.05, {{0, juce::MidiMessage::controllerEvent(1, 1, 127)}});
        auto igc1 = renderNote(proc, 60, 1.0);
        double di = diffRms(igc0, igc1, 0.05, 0.9);
        std::snprintf(buf, sizeof(buf), "IGC cc1 0 vs 127 diff=%.4f", di);
        audit("OP3 IGC + host CC1", di > 0.005, buf);
        render(proc, 0.05, {{0, juce::MidiMessage::controllerEvent(1, 1, 64)}});

        // OGC: carrier gain scaled by CC1.
        setup(proc);
        soloOp(proc, 0);
        setDevRaw(proc, 12, 1.01f); // OGC on
        render(proc, 0.05, {{0, juce::MidiMessage::controllerEvent(1, 1, 0)}});
        double ogc0 = rms(renderNote(proc, 60, 0.8), 0.05, 0.7);
        clearAll(proc);
        render(proc, 0.05, {{0, juce::MidiMessage::controllerEvent(1, 1, 127)}});
        double ogc1 = rms(renderNote(proc, 60, 0.8), 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "OGC rms cc1=0 %.5f cc1=127 %.4f", ogc0, ogc1);
        audit("OP1 OGC + host CC1", ogc1 > ogc0 * 3.0 + 0.01, buf);
        render(proc, 0.05, {{0, juce::MidiMessage::controllerEvent(1, 1, 64)}});
    }
    // Globals: volume, pitch range, glide.
    {
        setup(proc);
        soloOp(proc, 0);
        setDevRaw(proc, 146, 0.2f);
        double lo = rms(renderNote(proc, 60, 0.8), 0.05, 0.7);
        clearAll(proc);
        setDevRaw(proc, 146, 1.0f);
        double hi = rms(renderNote(proc, 60, 0.8), 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "volume rms %.4f -> %.4f", lo, hi);
        audit("d146 Volume", hi > lo * 3.0, buf);

        setup(proc);
        soloOp(proc, 0);
        setDevRaw(proc, 144, 0.0f); // pitch range 0: wheel dead
        auto w0 = render(proc, 0.8,
                         {{0, juce::MidiMessage::pitchWheel(1, 16383)}, {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double pw0 = measurePitch(w0, 0.05, 0.6);
        clearAll(proc);
        setDevRaw(proc, 144, 1.0f / 12.0f); // range 2 st
        auto w1 = render(proc, 0.8,
                         {{0, juce::MidiMessage::pitchWheel(1, 16383)}, {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double pw1 = measurePitch(w1, 0.05, 0.6);
        std::snprintf(buf, sizeof(buf), "wheel pitch range0=%.1f range2st=%.1f", pw0, pw1);
        audit("d144 Pitch Range", pw0 > 420 && pw0 < 460 && pw1 > 470 && pw1 < 520, buf);
        render(proc, 0.1,
               {{0, juce::MidiMessage::pitchWheel(1, 8192)}, {0, juce::MidiMessage::controllerEvent(1, 120, 0)}});

        setup(proc);
        soloOp(proc, 0);
        renderNote(proc, 48, 0.3);
        clearAll(proc);
        setDevRaw(proc, 145, 0.45f); // glide ~1 s
        auto g = renderNote(proc, 72, 1.5);
        double gEarlyLo = goertzel(g, 261.6, 0.02, 0.3);
        double gEarlyHi = goertzel(g, 523.3, 0.02, 0.3);
        double gLateLo = goertzel(g, 261.6, 1.15, 1.45);
        double gLateHi = goertzel(g, 523.3, 1.15, 1.45);
        std::snprintf(buf, sizeof(buf), "glide early 262=%.4f 523=%.4f late 262=%.4f 523=%.4f", gEarlyLo, gEarlyHi,
                      gLateLo, gLateHi);
        audit("d145 Glide", gEarlyLo > gEarlyHi && gLateHi > gLateLo * 2, buf);
    }
    // Polyphony / pedal / CC123/120 / panic / persistence.
    {
        setup(proc);
        double single = rms(renderNote(proc, 60, 1.0), 0.05, 0.9);
        clearAll(proc);
        std::vector<Event> chord;
        for (int n = 48; n < 60; ++n)
        {
            chord.push_back({0, juce::MidiMessage::noteOn(1, n, 0.9f)});
        }
        double poly = rms(render(proc, 1.0, chord), 0.05, 0.9);
        std::snprintf(buf, sizeof(buf), "single=%.4f 12-note=%.4f", single, poly);
        audit("polyphony 12 notes", poly > single * 1.5, buf);

        setup(proc);
        for (int o = 0; o < 6; ++o)
        {
            setDevRaw(proc, o * 20 + 8, 0.05f);
        }
        auto x = render(proc, 1.6,
                        {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
                         {0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                         {(int) (0.3 * kSr), juce::MidiMessage::noteOff(1, 60)},
                         {(int) (1.0 * kSr), juce::MidiMessage::controllerEvent(1, 64, 0)}});
        std::snprintf(buf, sizeof(buf), "pedal held=%.4f after=%.6f", rms(x, 0.6, 0.9), rms(x, 1.35, 1.55));
        audit("sustain pedal", rms(x, 0.6, 0.9) > 0.003 && rms(x, 1.35, 1.55) < rms(x, 0.6, 0.9), buf);
        clearAll(proc);
        auto y = render(proc, 1.5,
                        {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                         {(int) (0.4 * kSr), juce::MidiMessage::controllerEvent(1, 123, 0)}});
        auto z = render(proc, 1.0,
                        {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                         {(int) (0.4 * kSr), juce::MidiMessage::controllerEvent(1, 120, 0)}});
        std::snprintf(buf, sizeof(buf), "cc123 tail=%.6f cc120 tail=%.6f", rms(y, 1.1, 1.45), rms(z, 0.6, 0.95));
        audit("CC123/CC120", rms(y, 1.1, 1.45) < 0.005 && rms(z, 0.6, 0.95) < 0.001, buf);
        clearAll(proc);
        renderNote(proc, 60, 0.3);
        proc.requestPanic();
        double pr = rms(render(proc, 0.5, {}), 0.05, 0.45);
        std::snprintf(buf, sizeof(buf), "panic rms=%.6f", pr);
        audit("panic (editor close)", pr < 0.001, buf);

        setup(proc);
        setDevRaw(proc, 146, 0.37f);
        juce::MemoryBlock state;
        proc.getStateInformation(state);
        setDevRaw(proc, 146, 0.9f);
        proc.setStateInformation(state.getData(), (int) state.getSize());
        std::snprintf(buf, sizeof(buf), "vol restored=%.3f", rawDev(proc, 146));
        audit("state persistence", std::abs(rawDev(proc, 146) - 0.37f) < 0.01f, buf);
    }

    std::printf("AUDIT SUMMARY %d/%d passed\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
