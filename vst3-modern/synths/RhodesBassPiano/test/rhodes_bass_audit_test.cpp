// rhodes_bass_audit_test.cpp - Bristol - Rhodes Bass Piano audit.
// Every Brighton panel device: dispatch (real Brighton mouse
// probe) -> APVTS parameter -> measured DSP effect.
// Bristol originals (brightonRhodesBass.c / bristoldx.c DX
// engine, synthtype 3, no chorus / dxop.c /
// rhodes1000..1007.mem) are ground truth. Run from the synth
// folder so bitmaps/ is found:
//   ./BristolRhodesBassPianoTests [bitmapRoot]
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
    std::printf("AUDIT %-44s %s %s\n", what, ok ? "WORKS" : "BROKEN",
                detail);
    if (!ok)
        ++failures;
}
static constexpr double kSr = 44100.0;
static constexpr int kBlock = 512;
static constexpr double kPi = 3.14159265358979;
static char buf[256];

struct Event { int at; juce::MidiMessage msg; };
static void renderBoth(RhodesBassProcessor& p, double seconds,
                       std::vector<Event> events,
                       std::vector<float>& outL, std::vector<float>& outR)
{
    const int total = (int) (seconds * kSr);
    outL.clear(); outR.clear();
    int pos = 0;
    while (pos < total)
    {
        const int n = std::min(kBlock, total - pos);
        juce::AudioBuffer<float> b(2, n);
        juce::MidiBuffer midi;
        for (auto& e : events)
            if (e.at >= pos && e.at < pos + n)
                midi.addEvent(e.msg, e.at - pos);
        p.processBlock(b, midi);
        outL.insert(outL.end(), b.getReadPointer(0),
                    b.getReadPointer(0) + n);
        outR.insert(outR.end(), b.getReadPointer(1),
                    b.getReadPointer(1) + n);
        pos += n;
    }
}
static std::vector<float> render(RhodesBassProcessor& p, double seconds,
                                 std::vector<Event> events)
{
    std::vector<float> l, r;
    renderBoth(p, seconds, events, l, r);
    return l;
}
static std::vector<float> renderNote(RhodesBassProcessor& p, int note,
                                     double seconds, float vel = 0.9f)
{
    return render(p, seconds,
                  {{0, juce::MidiMessage::noteOn(1, note, vel)}});
}
static void setDevRaw(RhodesBassProcessor& p, int i, float raw)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(param->convertTo0to1(raw));
}
static float rawDev(RhodesBassProcessor& p, int i)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    return p.apvts.getRawParameterValue(id)->load();
}
static void clearAll(RhodesBassProcessor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    render(p, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 64, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 123, 0)},
                    {0, juce::MidiMessage::pitchWheel(1, 8192)}});
    render(p, 0.1, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
}
// Baseline: programme 1, Bass 0.5, Volume 1 (startup panel).
// Caller overrides.
static void setup(RhodesBassProcessor& p)
{
    clearAll(p);
    setDevRaw(p, 0, 1.0f);
    for (int i = 1; i < 8; ++i) setDevRaw(p, i, 0.0f);
    setDevRaw(p, 8, 0.5f); setDevRaw(p, 9, 1.0f);
    render(p, 0.05, {}); // Bass detection settles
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
static double peak(const std::vector<float>& x, double a, double b)
{
    const int i0 = (int) (a * kSr);
    const int i1 = std::min((int) x.size(), (int) (b * kSr));
    double m = 0.0;
    for (int i = i0; i < i1; ++i) m = std::max(m, (double) std::abs(x[(size_t) i]));
    return m;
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
static double diffRms(const std::vector<float>& a,
                      const std::vector<float>& b, double t0, double t1)
{
    const int i0 = (int) (t0 * kSr);
    const int i1 = std::min({(int) a.size(), (int) b.size(),
                             (int) (t1 * kSr)});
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
static RhodesBassProcessor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
        g_proc->handleBrightonMsg(controller, oper, value);
}
// Device centres in Brighton window pixels (290x200), from
// brightonRhodesBass.c panel geometry (1000-scale):
//  Opts (19,40,600,400) -> x6..180 y8..88 (withdrawn at startup)
//  Mods (12,499,976,100) -> x3..287 y100..120
//  Mem (619,40,362,400) -> x180..285 y8..88 (withdrawn)
//  Keyboard (70,602,870,375) -> x20..272 y120..195
// Opts buttons rel (100..800 step 100, 500, 50x200): centres
// x27..149 step 17.4, y56. Mods knobs rel Bass (50,100,400,700)
// Volume (125,100,400,700); rendered centres read off panel.ppm
// are (25,109) and (48,109) (device bitmap anchored left).
struct DevXY { int index; int x, y; int type; }; // 0 rotary 2 button
static const DevXY kModsXY[] = {
    {8, 25, 109, 0}, {9, 48, 109, 0},
};
static const DevXY kOptsXY[] = {
    {0, 27, 56, 2}, {1, 45, 56, 2}, {2, 62, 56, 2},
    {3, 79, 56, 2}, {4, 97, 56, 2}, {5, 114, 56, 2},
    {6, 132, 56, 2}, {7, 149, 56, 2},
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
        bjMouse(g_win, 2, cx, cy + (up ? -4 * i : 4 * i), 1);
    bjMouse(g_win, 1, cx, cy + (up ? -24 : 24), 1);
    bjPump(g_win);
}
static void dragKnobXY(int cx, int cy, bool up)
{
    const int r = 8;
    bjMouse(g_win, 0, cx - r, cy + (up ? r : -r), 1);
    for (int i = 1; i <= 8; ++i)
    {
        double ang = (up ? -0.75 : 0.75) * kPi
                     + (up ? 1.5 : -1.5) * kPi * i / 8.0;
        bjMouse(g_win, 2, cx + (int) (r * std::sin(ang)),
                cy - (int) (r * std::cos(ang)), 1);
    }
    bjMouse(g_win, 1, cx + r, cy + (up ? r : -r), 1);
    bjPump(g_win);
}
static void panelOf(int index, int& panel, int& dev)
{
    if (index <= 7) { panel = 0; dev = index; }
    else { panel = 1; dev = index - 8; }
}
static void setPanelDev(RhodesBassProcessor& p, int index, float value)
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
        s += (long) (fb[i] & 0x00ffffffu) & 0xff;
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
            unsigned char rgb[3] = {
                (unsigned char) ((fb[i] >> 16) & 0xff),
                (unsigned char) ((fb[i] >> 8) & 0xff),
                (unsigned char) (fb[i] & 0xff)};
            std::fwrite(rgb, 1, 3, f);
        }
        std::fclose(f);
    }
}
static void probeKnob(RhodesBassProcessor& proc, const DevXY& dxy)
{
    setPanelDev(proc, dxy.index, 0.2f);
    const float before = rawDev(proc, dxy.index);
    dragKnobXY(dxy.x, dxy.y, true);
    if (std::abs(rawDev(proc, dxy.index) - before) <= 0.01f)
        dragXY(dxy.x, dxy.y, true);
    if (std::abs(rawDev(proc, dxy.index) - before) <= 0.01f)
        dragXY(dxy.x, dxy.y, false);
    const float after = rawDev(proc, dxy.index);
    char name[64];
    std::snprintf(name, sizeof(name), "mouse probe d%d", dxy.index);
    std::snprintf(buf, sizeof(buf), "%.3f -> %.3f @(%d,%d)",
                  before, after, dxy.x, dxy.y);
    audit(name, std::abs(after - before) > 0.01f, buf);
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRoot = argc > 1 ? argv[1] : ".";
    auto procPtr = std::make_unique<RhodesBassProcessor>();
    RhodesBassProcessor& proc = *procPtr;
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
            if (BinaryData::getNamedResource(b.symbol, size) != nullptr
                && size > 0)
                ++okCount;
        }
        std::snprintf(buf, sizeof(buf), "extractable %d/%d named=%d",
                      okCount, n, BinaryData::namedResourceListSize);
        audit("bitmap symbols in BinaryData", okCount == n, buf);
    }

    // --- Defaults = rBassConfigure startup, sounds --------------
    {
        RhodesBassVoice::Params d;
        bool ok = true;
        int badDev = -1;
        for (int i = 0; i < 10; ++i)
            if (std::abs(rawDev(proc, i) - d.d[(size_t) i]) > 0.001f)
            { ok = false; badDev = i; }
        std::snprintf(buf, sizeof(buf), "badDev=%d prog1=%.0f vol=%.2f",
                      badDev, rawDev(proc, 0), rawDev(proc, 9));
        audit("defaults = startup panel", ok, buf);
        auto x = renderNote(proc, 69, 1.5);
        double r = rms(x, 0.05, 1.2);
        std::snprintf(buf, sizeof(buf), "rms=%.4f peak=%.4f pitch=%.1f",
                      r, peak(x, 0.0, 1.5), measurePitch(x, 0.05, 0.6));
        audit("startup programme 1 sounds", r > 0.005, buf);
        double idle = rms(render(proc, 0.5,
                          {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}}),
                          0.2, 0.5);
        std::snprintf(buf, sizeof(buf), "idle rms=%.6f", idle);
        audit("idle silence (not rendered)", idle < 0.001, buf);
    }
    // All 8 factory programmes sound and differ
    {
        std::vector<float> first;
        for (int prog = 0; prog < 8; ++prog)
        {
            setup(proc);
            setDevRaw(proc, 0, 0.0f);
            setDevRaw(proc, prog, 1.0f);
            auto x = renderNote(proc, 60, 1.2);
            double r = rms(x, 0.05, 1.0);
            char name[64];
            std::snprintf(name, sizeof(name), "programme %d sounds", prog + 1);
            std::snprintf(buf, sizeof(buf), "rms=%.4f peak=%.4f bright=%.3f",
                          r, peak(x, 0.0, 1.2), brightness(x, 0.05, 1.0));
            audit(name, r > 0.003 && peak(x, 0.0, 1.2) < 2.0, buf);
            if (prog == 0) first = x;
            else if (prog == 7)
            {
                double d = diffRms(first, x, 0.05, 1.0);
                std::snprintf(buf, sizeof(buf), "prog1 vs prog8 diff=%.4f", d);
                audit("programmes differ", d > 0.003, buf);
            }
        }
    }
    // Host program change: slot 0 seeded startup, 55 empty FRE
    {
        setup(proc);
        setDevRaw(proc, 8, 0.3f);
        render(proc, 0.1, {{0, juce::MidiMessage::programChange(1, 0)}});
        std::snprintf(buf, sizeof(buf), "bass after pc0=%.2f prog1=%.0f",
                      rawDev(proc, 8), rawDev(proc, 0));
        audit("program 0 = seeded startup slot",
              std::abs(rawDev(proc, 8) - 0.5f) < 0.01f, buf);
        float before = rawDev(proc, 8);
        render(proc, 0.1, {{0, juce::MidiMessage::programChange(1, 55)}});
        std::snprintf(buf, sizeof(buf), "bass %.2f -> %.2f",
                      before, rawDev(proc, 8));
        audit("program 55 empty = FRE", rawDev(proc, 8) == before, buf);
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
        std::printf("AUDIT SUMMARY %d/%d passed\n", checks - failures,
                    checks);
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
    for (int i = 0; i < 10; ++i)
        setPanelDev(proc, i, rawDev(proc, i));
    bjPump(g_win);
    dumpPpm("panel.ppm");

    // Mouse probe Mods knobs (Bass d8, Volume d9) - the only
    // devices reachable on the startup panel.
    for (const auto& dxy : kModsXY)
        probeKnob(proc, dxy);
    // Opts/Mem are withdrawn and the panel-switch rocker is
    // commented out in brightonRhodesBass.c, so no panel device
    // can expose them (Bristol behaviour, kept in the plugin).
    // To probe the programme buttons by mouse, the audit sends
    // the same BRIGHTON_EXPOSE event rBassPanelSwitch would
    // send (bjExposePanel platform seam, audit only), then
    // withdraws Opts/Mem again and re-exposes the Rhodes
    // picture panel, restoring the startup panel.
    {
        long fbWithdrawn = fbChecksum();
        bjExposePanel(g_win, 4, 0); // Rhodes picture off
        bjExposePanel(g_win, 0, 1); // Opts on
        bjExposePanel(g_win, 2, 1); // Mem on
        bjPump(g_win);
        dumpPpm("panel-opts.ppm");
        long fbExposed = fbChecksum();
        std::snprintf(buf, sizeof(buf), "fb %ld -> %ld",
                      fbWithdrawn, fbExposed);
        audit("opts/mem withdrawn at startup, expose works",
              fbWithdrawn != fbExposed, buf);
    }
    // Programme buttons: click in sequence 1..7,0 without
    // panel sync between (syncing button values through
    // brightonParamChange trips rBassProgramme's exclusive
    // other2 guard and leaves mem.param at 1, so the diff
    // forward sees no change - Bristol panel behaviour).
    {
        const int order[8] = {1, 2, 3, 4, 5, 6, 7, 0};
        for (int idx : order)
        {
            const auto& dxy = kOptsXY[idx];
            clickXY(dxy.x, dxy.y);
            bjPump(g_win);
            char name[64];
            std::snprintf(name, sizeof(name), "mouse probe d%d programme",
                          dxy.index);
            std::snprintf(buf, sizeof(buf), "d%d=%.0f @(%d,%d)",
                          dxy.index, rawDev(proc, dxy.index), dxy.x, dxy.y);
            audit(name, rawDev(proc, dxy.index) > 0.5f, buf);
        }
    }
    // Mem panel (exposed by audit seam above): digit, save/load,
    // seek. Mem panel x180..285 y8..88; generic mem devices:
    // digits rows mR3=550/mR4=800, controls mR2=300,
    // cols mC1..5 / mC11..16 (1000-scale within panel).
    // Roundtrip measured on Bass d8 (stored, ACTIVE_DEVS=9;
    // Volume d9 is not stored).
    {
        setup(proc);
        for (int i = 0; i < 10; ++i)
            setPanelDev(proc, i, rawDev(proc, i));
        bjPump(g_win);
        setPanelDev(proc, 8, 0.42f);
        auto digit4 = std::pair<int, int>{276, 58};  // digit 4
        auto save = std::pair<int, int>{227, 38};    // case 12 Save
        auto load = std::pair<int, int>{243, 38};    // case 13 Load
        auto memUp = std::pair<int, int>{276, 38};   // case 15 Mem Up
        clickXY(digit4.first, digit4.second); // location -> 4
        bjPump(g_win);
        clickXY(save.first, save.second);
        bjPump(g_win);
        setPanelDev(proc, 8, 0.9f);
        clickXY(load.first, load.second);
        bjPump(g_win);
        std::snprintf(buf, sizeof(buf), "bass after mem save/load=%.3f",
                      rawDev(proc, 8));
        audit("mem save/load roundtrip",
              std::abs(rawDev(proc, 8) - 0.42f) < 0.02f, buf);
        clickXY(memUp.first, memUp.second); // seek next occupied
        bjPump(g_win);
        std::snprintf(buf, sizeof(buf), "bass after mem up=%.3f prog1=%.0f",
                      rawDev(proc, 8), rawDev(proc, 0));
        audit("mem up seeks occupied slot", rawDev(proc, 0) > 0.5f, buf);
        // Restore startup panel: Opts/Mem withdrawn, picture on.
        bjExposePanel(g_win, 0, 0);
        bjExposePanel(g_win, 2, 0);
        bjExposePanel(g_win, 4, 1);
        bjPump(g_win);
        dumpPpm("panel.ppm");
    }
    // Panel keyboard: press sounds, re-press toggles off.
    {
        setup(proc);
        clickXY(60, 185);
        auto x = render(proc, 0.8, {});
        double r1 = rms(x, 0.05, 0.7);
        clickXY(60, 185);
        auto y = render(proc, 0.8, {});
        double r2 = rms(y, 0.3, 0.7);
        std::snprintf(buf, sizeof(buf), "key rms=%.4f after re-press=%.6f",
                      r1, r2);
        audit("panel keyboard note on/off", r1 > 0.003 && r2 < r1 * 0.5, buf);
        render(proc, 0.1, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
    }

    // --- DSP per device ------------------------------------------
    // d9 Volume
    {
        setup(proc);
        setDevRaw(proc, 9, 0.2f);
        double lo = rms(renderNote(proc, 60, 1.0), 0.05, 0.9);
        clearAll(proc);
        setDevRaw(proc, 9, 1.0f);
        double hi = rms(renderNote(proc, 60, 1.0), 0.05, 0.9);
        std::snprintf(buf, sizeof(buf), "vol rms %.4f -> %.4f", lo, hi);
        audit("d9 Volume", hi > lo * 3.0, buf);
    }
    // Programme load sends engine volume full without moving
    // the Volume knob (rBassProgramme 126/102 C_RANGE_MIN_1).
    {
        setup(proc);
        setDevRaw(proc, 9, 0.2f);
        double lo = rms(renderNote(proc, 60, 1.0), 0.05, 0.9);
        clearAll(proc);
        setDevRaw(proc, 0, 0.0f); setDevRaw(proc, 1, 1.0f);
        double hi = rms(renderNote(proc, 60, 1.0), 0.05, 0.9);
        std::snprintf(buf, sizeof(buf),
                      "knob=%.2f rms %.4f -> %.4f",
                      rawDev(proc, 9), lo, hi);
        audit("programme load resets engine volume full",
              rawDev(proc, 9) < 0.25f && hi > lo * 2.0, buf);
    }
    // d8 Bass = CC1: no factory programme sets IGC or non-key
    // flags (mem+11/mem+4 all zero in rhodes1000..1007), so
    // contcontroller[1] has no audible effect in Bristol;
    // measured identical, dispatch probed by mouse above.
    {
        setup(proc);
        setDevRaw(proc, 0, 0.0f); setDevRaw(proc, 4, 1.0f);
        setDevRaw(proc, 8, 0.0f);
        render(proc, 0.05, {});
        auto x0 = renderNote(proc, 60, 1.2);
        clearAll(proc);
        setDevRaw(proc, 8, 1.0f);
        render(proc, 0.05, {});
        auto x1 = renderNote(proc, 60, 1.2);
        double d = diffRms(x0, x1, 0.05, 1.0);
        std::snprintf(buf, sizeof(buf),
                      "bass0 rms=%.4f bass1 rms=%.4f diff=%.4f",
                      rms(x0, 0.05, 1.0), rms(x1, 0.05, 1.0), d);
        audit("d8 Bass CC1 no IGC ops (Bristol)", d < 0.001, buf);
        // Host CC1 same state
        clearAll(proc);
        render(proc, 0.05, {{0, juce::MidiMessage::controllerEvent(1, 1, 0)}});
        auto x2 = renderNote(proc, 60, 1.2);
        double d2 = diffRms(x0, x2, 0.05, 1.0);
        std::snprintf(buf, sizeof(buf), "host CC1=0 vs bass0 diff=%.4f", d2);
        audit("host CC1 = Bass state", d2 < 0.001, buf);
    }
    // No chorus on the DX engine (synthtype 3): rendering is
    // deterministic and stereo comes only from carrier pans
    // (mix[2].pan / mix[5].pan in the programme).
    {
        setup(proc);
        std::vector<float> l0, r0, l1, r1;
        renderBoth(proc, 1.2, {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)}}, l0, r0);
        clearAll(proc);
        renderBoth(proc, 1.2, {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)}}, l1, r1);
        double d = diffRms(l0, l1, 0.05, 1.0);
        double stereo = diffRms(l0, r0, 0.05, 1.0);
        std::snprintf(buf, sizeof(buf),
                      "repeat diff=%.6f L-R diff=%.4f rmsL=%.4f rmsR=%.4f",
                      d, stereo, rms(l0, 0.05, 1.0), rms(r0, 0.05, 1.0));
        audit("no chorus: deterministic, pan stereo",
              d < 0.0001 && rms(l0, 0.05, 1.0) > 0.003
                  && rms(r0, 0.05, 1.0) > 0.003, buf);
    }
    // Pitch / velocity / polyphony
    {
        setup(proc);
        auto x = renderNote(proc, 69, 1.0);
        // Autocorrelation locks to the 110 Hz subharmonic of
        // this dry (no-chorus) tone; measure spectrally:
        // fundamental 220 (carrier transpose 1 = 0.5x of 440)
        // must dominate 110 and 440.
        double g110 = goertzel(x, 110.0, 0.05, 0.9);
        double g220 = goertzel(x, 220.0, 0.05, 0.9);
        double g440 = goertzel(x, 440.0, 0.05, 0.9);
        std::snprintf(buf, sizeof(buf), "g110=%.4f g220=%.4f g440=%.4f",
                      g110, g220, g440);
        audit("note 69 pitch ~220 (carrier transp 1)",
              g220 > g110 * 1.5 && g220 > g440, buf);
        clearAll(proc);
        double vLo = rms(renderNote(proc, 60, 1.0, 0.2f), 0.05, 0.9);
        clearAll(proc);
        double vHi = rms(renderNote(proc, 60, 1.0, 1.0f), 0.05, 0.9);
        std::snprintf(buf, sizeof(buf), "vel rms %.4f vs %.4f", vLo, vHi);
        audit("velocity tracking", vHi > vLo * 1.2, buf);
        clearAll(proc);
        double single = rms(renderNote(proc, 60, 1.0), 0.05, 0.9);
        clearAll(proc);
        std::vector<Event> chord;
        for (int n = 48; n < 60; ++n)
            chord.push_back({0, juce::MidiMessage::noteOn(1, n, 0.9f)});
        double poly = rms(render(proc, 1.0, chord), 0.05, 0.9);
        std::snprintf(buf, sizeof(buf), "single=%.4f 12-note=%.4f",
                      single, poly);
        audit("polyphony 12 notes", poly > single * 1.5, buf);
        // Release tail decays after note-off
        clearAll(proc);
        auto rel = render(proc, 2.5,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 60)}});
        std::snprintf(buf, sizeof(buf), "held=%.4f tail=%.6f",
                      rms(rel, 0.1, 0.45), rms(rel, 2.0, 2.4));
        audit("release decays", rms(rel, 2.0, 2.4) < rms(rel, 0.1, 0.45) * 0.3,
              buf);
    }
    {
        setup(proc);
        auto x = render(proc, 1.6,
            {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
             {0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.3 * kSr), juce::MidiMessage::noteOff(1, 60)},
             {(int) (1.0 * kSr),
              juce::MidiMessage::controllerEvent(1, 64, 0)}});
        std::snprintf(buf, sizeof(buf), "pedal held=%.4f after=%.6f",
                      rms(x, 0.6, 0.9), rms(x, 1.35, 1.55));
        audit("sustain pedal", rms(x, 0.6, 0.9) > 0.003
              && rms(x, 1.35, 1.55) < rms(x, 0.6, 0.9), buf);
        clearAll(proc);
        auto y = render(proc, 1.5,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.4 * kSr),
              juce::MidiMessage::controllerEvent(1, 123, 0)}});
        auto z = render(proc, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.4 * kSr),
              juce::MidiMessage::controllerEvent(1, 120, 0)}});
        std::snprintf(buf, sizeof(buf), "cc123 tail=%.6f cc120 tail=%.6f",
                      rms(y, 1.1, 1.45), rms(z, 0.6, 0.95));
        audit("CC123/CC120", rms(y, 1.1, 1.45) < 0.005
              && rms(z, 0.6, 0.95) < 0.001, buf);
        clearAll(proc);
        renderNote(proc, 60, 0.3);
        proc.requestPanic();
        double pr = rms(render(proc, 0.5, {}), 0.05, 0.45);
        std::snprintf(buf, sizeof(buf), "panic rms=%.6f", pr);
        audit("panic (editor close)", pr < 0.001, buf);
        clearAll(proc);
        auto w = render(proc, 1.0,
            {{0, juce::MidiMessage::pitchWheel(1, 16383)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double pw = measurePitch(w, 0.05, 0.6);
        std::snprintf(buf, sizeof(buf), "bent pitch=%.1f", pw);
        audit("pitch wheel +2st", pw > 235.0 && pw < 260.0, buf);
        render(proc, 0.1, {{0, juce::MidiMessage::pitchWheel(1, 8192)},
                           {0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
    }
    // State persistence
    {
        setup(proc);
        setDevRaw(proc, 9, 0.37f);
        juce::MemoryBlock state;
        proc.getStateInformation(state);
        setDevRaw(proc, 9, 0.9f);
        proc.setStateInformation(state.getData(), (int) state.getSize());
        std::snprintf(buf, sizeof(buf), "vol restored=%.3f", rawDev(proc, 9));
        audit("state persistence",
              std::abs(rawDev(proc, 9) - 0.37f) < 0.01f, buf);
    }

    std::printf("AUDIT SUMMARY %d/%d passed\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
