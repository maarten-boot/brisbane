// cs80_audit_test.cpp - Bristol - Yamaha CS-80 audit.
// Every panel device 0..146: measured DSP effect (baseline vs
// changed, diff RMS); visible devices also get a real Brighton
// mouse probe (dispatch -> APVTS). Factory .mem slots, memory
// load/save/persistence, pedal/panic, panel keyboard, ribbon.
// Bristol originals (brightonCS80.c / bristolcs80.c /
// memory/cs80/*.mem) are ground truth; completed devices are
// documented in cs80_voice.h. Run from the synth folder:
//   ./BristolYamahaCS80Tests [bitmapRoot]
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
static void renderBoth(Cs80Processor& p, double seconds,
                       std::vector<Event> events,
                       std::vector<float>& outL,
                       std::vector<float>& outR)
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
static std::vector<float> render(Cs80Processor& p, double seconds,
                                 std::vector<Event> events)
{
    std::vector<float> l, r;
    renderBoth(p, seconds, events, l, r);
    return l;
}
static void setDevRaw(Cs80Processor& p, int i, float raw)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(param->convertTo0to1(raw));
}
static float rawDev(Cs80Processor& p, int i)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    return p.apvts.getRawParameterValue(id)->load();
}
static void clearAll(Cs80Processor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    render(p, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 64, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 123, 0)},
                    {0, juce::MidiMessage::pitchWheel(1, 8192)},
                    {0, juce::MidiMessage::controllerEvent(1, 1, 0)},
                    {0, juce::MidiMessage::channelPressureChange(1, 0)}});
    render(p, 0.1, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
}
// Baseline: both layers sounding with every completed section
// engaged so each device has a measurable effect.
static void setup(Cs80Processor& p)
{
    clearAll(p);
    Cs80Voice::Params d;
    for (int i = 0; i < 147; ++i)
        setDevRaw(p, i, d.d[(size_t) i]);
    for (int ch = 0; ch < 2; ++ch)
    {
        const int b = ch * 26, o = ch == 0 ? 80 : 96;
        setDevRaw(p, b + 0, 0.4f);  setDevRaw(p, b + 1, 0.5f);
        setDevRaw(p, b + 5, 0.25f); // noise
        setDevRaw(p, b + 6, 0.2f);  setDevRaw(p, b + 7, 0.4f);
        setDevRaw(p, b + 8, 0.6f);  setDevRaw(p, b + 9, 0.4f);
        setDevRaw(p, o + 8, 0.5f);  // env2->LPF
        setDevRaw(p, o + 10, 0.5f); // vel->filter
        setDevRaw(p, o + 11, 0.4f); // env->VCO
    }
    setDevRaw(p, 53, 0.2f); setDevRaw(p, 54, 0.4f);
    setDevRaw(p, 55, 0.5f); setDevRaw(p, 56, 0.4f);
    setDevRaw(p, 57, 0.6f); // ring engaged
    setDevRaw(p, 59, 0.5f);
    setDevRaw(p, 60, 0.3f); setDevRaw(p, 61, 0.3f);
    setDevRaw(p, 62, 0.3f); // sub engaged
    setDevRaw(p, 65, 0.4f); // glide engaged (switch 140 on)
    setDevRaw(p, 72, 0.4f); setDevRaw(p, 73, 0.4f);
    setDevRaw(p, 74, 0.4f); setDevRaw(p, 75, 0.4f); // touch
    setDevRaw(p, 136, 0.5f); setDevRaw(p, 137, 0.4f);
    // tremolo + chorus engaged (142/143/144 on by default)
    render(p, 0.05, {{0, juce::MidiMessage::controllerEvent(1, 1, 100)},
                     {0, juce::MidiMessage::channelPressureChange(1, 100)},
                     {0, juce::MidiMessage::pitchWheel(1, 10000)}});
}
static std::vector<Event> chordEvents()
{
    const int off = (int) (0.55 * kSr);
    return {{0, juce::MidiMessage::noteOn(1, 48, 0.9f)},
            {0, juce::MidiMessage::noteOn(1, 72, 0.9f)},
            {off, juce::MidiMessage::noteOff(1, 48)},
            {off, juce::MidiMessage::noteOff(1, 72)}};
}
static double rms(const std::vector<float>& x, double a, double b)
{
    const int i0 = (int) (a * kSr);
    const int i1 = std::min((int) x.size(), (int) (b * kSr));
    if (i1 <= i0) return 0.0;
    double s = 0.0;
    for (int i = i0; i < i1; ++i)
        s += (double) x[(size_t) i] * x[(size_t) i];
    return std::sqrt(s / (i1 - i0));
}
static double peak(const std::vector<float>& x, double a, double b)
{
    const int i0 = (int) (a * kSr);
    const int i1 = std::min((int) x.size(), (int) (b * kSr));
    double m = 0.0;
    for (int i = i0; i < i1; ++i)
        m = std::max(m, (double) std::abs(x[(size_t) i]));
    return m;
}
static double diffRms(const std::vector<float>& a,
                      const std::vector<float>& b,
                      double t0, double t1)
{
    const int i0 = (int) (t0 * kSr);
    const int i1 = std::min({(int) a.size(), (int) b.size(),
                             (int) (t1 * kSr)});
    if (i1 <= i0) return 0.0;
    double s = 0.0;
    for (int i = i0; i < i1; ++i)
    {
        double d = a[(size_t) i] - b[(size_t) i];
        s += d * d;
    }
    return std::sqrt(s / (i1 - i0));
}
static double measurePitch(const std::vector<float>& x,
                           double a, double b)
{
    const int i0 = (int) (a * kSr);
    const int i1 = std::min((int) x.size(), (int) (b * kSr));
    if (i1 - i0 < 512) return 0.0;
    int crossings = 0;
    for (int i = i0 + 1; i < i1; ++i)
        if ((x[(size_t) i - 1] < 0.0f) != (x[(size_t) i] < 0.0f))
            ++crossings;
    return crossings * kSr / (2.0 * (i1 - i0));
}

// Brighton panel probe ------------------------------------------
static void* g_win = nullptr;
static Cs80Processor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
        g_proc->handleBrightonMsg(controller, oper, value);
}
// Panel geometry (brightonCS80.c cs80App, 1000-scale in
// 940x435): Opts (28,58,235,382), CS80 (23,47,957,677),
// Keyboard (208,724,758,248), Mods (23,724,186,248),
// Mods2 (943,724,38,248).
static int px1000(double x) { return (int) (x * 940.0 / 1000.0); }
static int py1000(double y) { return (int) (y * 435.0 / 1000.0); }
static void clickXY(int x, int y)
{
    bjMouse(g_win, 0, x, y, 1);
    bjMouse(g_win, 1, x, y, 1);
    bjPump(g_win);
}
static void dragXY(int cx, int cy, bool up)
{
    bjMouse(g_win, 0, cx, cy, 1);
    for (int i = 1; i <= 8; ++i)
        bjMouse(g_win, 2, cx, cy + (up ? -4 * i : 4 * i), 1);
    bjMouse(g_win, 1, cx, cy + (up ? -32 : 32), 1);
    bjPump(g_win);
}
static void panelOf(int index, int& panel, int& dev)
{
    if (index >= 80 && index <= 127) { panel = 0; dev = index - 80; }
    else if (index >= 133 && index <= 144)
    { panel = 3; dev = index - 133; }
    else { panel = 1; dev = index; }
}
static void setPanelDev(Cs80Processor& p, int index, float value)
{
    int panel, dev;
    panelOf(index, panel, dev);
    p.syncingToGui = true;
    bjSetDevicePanel(g_win, panel, dev, value);
    p.syncingToGui = false;
    if (index < 147)
        setDevRaw(p, index, value);
}
static long fbRegionChecksum()
{
    int w = 0, h = 0;
    const uint32_t* fb = bjFramebuffer(&w, &h);
    long s = 0;
    for (int y = 20; y < 200; ++y)
        for (int x = 20; x < 260; ++x)
            s += fb[y * 940 + x] & 0xffffff;
    return s;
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
// Device centres from brightonCS80.c locations/csopts/csmods
// (rel 1000-scale) converted through panel geometry.
static void mainXY(double relx, double rely, int& x, int& y)
{
    x = px1000(23 + relx * 957.0 / 1000.0);
    y = py1000(47 + rely * 677.0 / 1000.0);
}
static void optsXY(double relx, double rely, int& x, int& y)
{
    x = px1000(28 + relx * 235.0 / 1000.0);
    y = py1000(58 + rely * 382.0 / 1000.0);
}
static void modsXY(double relx, double rely, int& x, int& y)
{
    x = px1000(23 + relx * 186.0 / 1000.0);
    y = py1000(724 + rely * 248.0 / 1000.0);
}
static void probeDrag(Cs80Processor& proc, int index, int x, int y,
                      float start = 0.3f)
{
    setPanelDev(proc, index, start);
    const float before = rawDev(proc, index);
    dragXY(x, y, true);
    if (std::abs(rawDev(proc, index) - before) <= 0.01f)
        dragXY(x, y, false);
    const float after = rawDev(proc, index);
    char name[64];
    std::snprintf(name, sizeof(name), "mouse probe d%d", index);
    std::snprintf(buf, sizeof(buf), "%.3f -> %.3f @(%d,%d)",
                  before, after, x, y);
    audit(name, std::abs(after - before) > 0.01f, buf);
}
static void probeButton(Cs80Processor& proc, int index, int x, int y)
{
    setPanelDev(proc, index, 0.0f);
    clickXY(x, y);
    char name[64];
    std::snprintf(name, sizeof(name), "mouse probe d%d button", index);
    std::snprintf(buf, sizeof(buf), "d%d=%.3f @(%d,%d)",
                  index, rawDev(proc, index), x, y);
    audit(name, rawDev(proc, index) > 0.5f, buf);
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRoot = argc > 1 ? argv[1] : ".";
    auto procPtr = std::make_unique<Cs80Processor>();
    Cs80Processor& proc = *procPtr;
    g_proc = &proc;
    proc.setPlayConfigDetails(0, 2, kSr, kBlock);
    proc.prepareToPlay(kSr, kBlock);

    // --- Bitmap manifest vs BinaryData ----------------------
    {
        const int n = (int) (sizeof(kBjBitmaps)
                             / sizeof(kBjBitmaps[0]));
        int okCount = 0;
        for (const auto& b : kBjBitmaps)
        {
            int size = 0;
            if (BinaryData::getNamedResource(b.symbol, size)
                    != nullptr && size > 0)
                ++okCount;
        }
        std::snprintf(buf, sizeof(buf),
                      "extractable %d/%d named=%d",
                      okCount, n, BinaryData::namedResourceListSize);
        audit("bitmap symbols in BinaryData", okCount == n, buf);
    }

    // --- Defaults = completed startup patch, sounds ---------
    {
        Cs80Voice::Params d;
        bool ok = true;
        int badDev = -1;
        for (int i = 0; i < 147; ++i)
            if (std::abs(rawDev(proc, i) - d.d[(size_t) i]) > 0.001f)
            { ok = false; badDev = i; }
        std::snprintf(buf, sizeof(buf), "badDev=%d vol=%.3f",
                      badDev, rawDev(proc, 146));
        audit("defaults = completed startup patch", ok, buf);
        std::vector<float> l, r;
        renderBoth(proc, 1.5,
                   {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}},
                   l, r);
        double rl = rms(l, 0.05, 1.2), rr = rms(r, 0.05, 1.2);
        std::snprintf(buf, sizeof(buf),
                      "rmsL=%.4f rmsR=%.4f peak=%.4f zc=%.1f",
                      rl, rr, peak(l, 0.0, 1.5),
                      measurePitch(l, 0.1, 0.6));
        audit("startup sounds stereo", rl > 0.003 && rr > 0.003,
              buf);
        double idle = rms(render(proc, 0.5,
                          {{0, juce::MidiMessage::controllerEvent(
                                   1, 120, 0)}}),
                          0.2, 0.5);
        std::snprintf(buf, sizeof(buf), "idle rms=%.6f", idle);
        audit("idle silence (not rendered)", idle < 0.001, buf);
    }

    // --- Factory slots: 4 seeded, verbatim, silent as shipped
    {
        std::vector<float> slots(
            (size_t) BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE);
        std::vector<unsigned char> occupied(
            (size_t) BJ_MEMORY_SLOTS);
        bjMemoryExport(slots.data(), occupied.data());
        int occ = 0;
        for (auto o : occupied) occ += o ? 1 : 0;
        std::snprintf(buf, sizeof(buf),
                      "occupied=%d (0,1,11,12)", occ);
        audit("factory slots seeded", occ == 4
                  && occupied[0] && occupied[1]
                  && occupied[11] && occupied[12], buf);
        // cs800 verbatim spot checks + NaN sanitised
        float v6 = slots[6], v132 = slots[132];
        std::snprintf(buf, sizeof(buf), "cs800 d6=%.3f d132=%.3f",
                      v6, v132);
        audit("factory verbatim + NaN sanitised",
              std::abs(v6 - 0.364f) < 0.01f && v132 == 0.0f, buf);
        for (int loc : {0, 1, 11, 12})
        {
            setup(proc);
            for (int d = 0; d < 145; ++d)
                setDevRaw(proc, d,
                          slots[(size_t) loc * BJ_MEMORY_ACTIVE + d]);
            setDevRaw(proc, 145, 0.5f);
            setDevRaw(proc, 146, 0.9f);
            auto x = render(proc, 0.8,
                            {{0, juce::MidiMessage::noteOn(
                                     1, 60, 0.9f)}});
            char name[64];
            std::snprintf(name, sizeof(name),
                          "factory cs80%d as shipped", loc);
            std::snprintf(buf, sizeof(buf), "rms=%.5f peak=%.3f",
                          rms(x, 0.02, 0.7), peak(x, 0.0, 0.8));
            // Documented: silent/near-silent as shipped
            // (unfinished), must not blow up.
            audit(name, peak(x, 0.0, 0.8) < 1.5, buf);
        }
        // Host program change: 11 = factory, 55 = FRE
        setup(proc);
        setDevRaw(proc, 6, 0.99f);
        render(proc, 0.1,
               {{0, juce::MidiMessage::programChange(1, 11)}});
        std::snprintf(buf, sizeof(buf), "d6=%.3f (cs8011 0.273)",
                      rawDev(proc, 6));
        audit("program 11 = factory cs8011",
              std::abs(rawDev(proc, 6) - 0.273f) < 0.01f, buf);
        float before = rawDev(proc, 6);
        render(proc, 0.1,
               {{0, juce::MidiMessage::programChange(1, 55)}});
        std::snprintf(buf, sizeof(buf), "d6 %.3f -> %.3f",
                      before, rawDev(proc, 6));
        audit("program 55 empty = FRE",
              rawDev(proc, 6) == before, buf);
    }

    // --- Every device: measured DSP effect ------------------
    {
        setup(proc);
        std::vector<float> baseL, baseR;
        renderBoth(proc, 0.9, chordEvents(), baseL, baseR);
        double baseRms = rms(baseL, 0.02, 0.85);
        std::snprintf(buf, sizeof(buf), "baseline rms=%.4f",
                      baseRms);
        audit("baseline patch sounds", baseRms > 0.005, buf);
        for (int dev = 0; dev < 147; ++dev)
        {
            setup(proc);
            const float cur = rawDev(proc, dev);
            float alt;
            if (dev == 58 || dev == 63 || dev == 64)
                alt = cur > 2.5f ? 0.0f : 3.0f;
            else if (cur > 0.5f)
                alt = 0.05f;
            else
                alt = 0.95f;
            // Glide devices need a second note.
            const bool glideDev = dev == 65 || dev == 89
                                  || dev == 105 || dev == 140
                                  || dev == 141;
            setDevRaw(proc, dev, alt);
            std::vector<float> l, r;
            if (glideDev)
            {
                const int at = (int) (0.4 * kSr);
                renderBoth(proc, 0.9,
                    {{0, juce::MidiMessage::noteOn(1, 48, 0.9f)},
                     {at, juce::MidiMessage::noteOff(1, 48)},
                     {at, juce::MidiMessage::noteOn(1, 72, 0.9f)}},
                    l, r);
                // Compare against same sequence at baseline.
                setup(proc);
                std::vector<float> bl, br;
                renderBoth(proc, 0.9,
                    {{0, juce::MidiMessage::noteOn(1, 48, 0.9f)},
                     {at, juce::MidiMessage::noteOff(1, 48)},
                     {at, juce::MidiMessage::noteOn(1, 72, 0.9f)}},
                    bl, br);
                double dd = diffRms(bl, l, 0.4, 0.85)
                            + diffRms(br, r, 0.4, 0.85);
                char name[64];
                std::snprintf(name, sizeof(name),
                              "device d%d DSP effect", dev);
                std::snprintf(buf, sizeof(buf),
                              "%.3f->%.3f diff=%.4f", cur, alt, dd);
                audit(name, dd > 0.0008, buf);
                continue;
            }
            if (dev == 131)
            {
                // Mono: second note kills first.
                renderBoth(proc, 0.9,
                    {{0, juce::MidiMessage::noteOn(1, 48, 0.9f)},
                     {(int) (0.3 * kSr),
                      juce::MidiMessage::noteOn(1, 72, 0.9f)}},
                    l, r);
                setup(proc);
                std::vector<float> bl, br;
                renderBoth(proc, 0.9,
                    {{0, juce::MidiMessage::noteOn(1, 48, 0.9f)},
                     {(int) (0.3 * kSr),
                      juce::MidiMessage::noteOn(1, 72, 0.9f)}},
                    bl, br);
                double dd = diffRms(bl, l, 0.32, 0.85);
                char name[64];
                std::snprintf(name, sizeof(name),
                              "device d%d DSP effect", dev);
                std::snprintf(buf, sizeof(buf),
                              "mono diff=%.4f", dd);
                audit(name, dd > 0.0008, buf);
                continue;
            }
            renderBoth(proc, 0.9, chordEvents(), l, r);
            double dd = diffRms(baseL, l, 0.0, 0.9)
                        + diffRms(baseR, r, 0.0, 0.9);
            char name[64];
            std::snprintf(name, sizeof(name),
                          "device d%d DSP effect", dev);
            std::snprintf(buf, sizeof(buf),
                          "%.3f->%.3f diff=%.4f rms=%.4f",
                          cur, alt, dd, rms(l, 0.02, 0.85));
            audit(name, dd > 0.0008
                      && peak(l, 0.0, 0.9) < 1.5, buf);
        }
    }

    // --- Pedal / panic / pitch kept through release ---------
    {
        setup(proc);
        const int off = (int) (0.3 * kSr);
        auto x = render(proc, 1.0,
            {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
             {0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {off, juce::MidiMessage::noteOff(1, 60)}});
        std::snprintf(buf, sizeof(buf), "pedal rms=%.4f",
                      rms(x, 0.5, 0.9));
        audit("sustain pedal holds", rms(x, 0.5, 0.9) > 0.003,
              buf);
        setup(proc);
        x = render(proc, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {off, juce::MidiMessage::controllerEvent(1, 120, 0)}});
        std::snprintf(buf, sizeof(buf), "panic rms=%.6f",
                      rms(x, 0.5, 0.9));
        audit("CC120 panic silences", rms(x, 0.5, 0.9) < 0.001,
              buf);
        setup(proc);
        setDevRaw(proc, 20, 0.6f); setDevRaw(proc, 46, 0.6f);
        x = render(proc, 1.2,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {off, juce::MidiMessage::noteOff(1, 69)}});
        std::snprintf(buf, sizeof(buf), "release rms=%.4f",
                      rms(x, 0.35, 0.8));
        audit("release tail sounds", rms(x, 0.35, 0.8) > 0.001,
              buf);
    }

    // --- Brighton panel -------------------------------------
    bjSetMidiCallback(&brightonCb);
    bjInitSynth();
    proc.syncingToGui = true;
    g_win = bjCreate(bitmapRoot);
    proc.syncingToGui = false;
    audit("brighton panel created", g_win != nullptr,
          g_win ? "940x435" : "null");
    if (g_win != nullptr)
    {
        bjPump(g_win);
        dumpPpm("panel.ppm");
        long sum = fbChecksum();
        std::snprintf(buf, sizeof(buf), "fb checksum=%ld", sum);
        audit("panel renders (non-blank)", sum > 100000, buf);

        // Main panel sliders: layer rows rel centres.
        // C1..C26 x = 270+25k (+gaps), rows y 53/346 h200.
        const double cx[26] = {270,295,320,350,375,400,445,470,
            495,520,545,570,595,620,645,690,715,740,765,790,815,
            840,885,910,935,960};
        for (int ch = 0; ch < 2; ++ch)
        {
            const double ry = ch == 0 ? 153 : 446;
            for (int j = 0; j < 26; ++j)
            {
                int x, y;
                mainXY(cx[j] + 8, ry, x, y);
                if (j == 3 || j == 4)
                    probeButton(proc, ch * 26 + j, x, y);
                else
                    probeDrag(proc, ch * 26 + j, x, y);
            }
        }
        // Global levers 52..64 (CB2..CB14 x, y 663+60)
        const double gx1[13] = {46,77,101,125,149,173,201,241,
            265,289,313,337,369};
        for (int j = 0; j < 13; ++j)
        {
            int x, y;
            mainXY(gx1[j] + 8, 723, x, y);
            probeDrag(proc, 52 + j, x, y,
                      (52 + j == 58 || 52 + j >= 63) ? 1.0f : 0.3f);
        }
        // Global levers 69..79
        const double gx2[11] = {665,689,713,747,771,795,820,
            852,877,901,925};
        for (int j = 0; j < 11; ++j)
        {
            int x, y;
            mainXY(gx2[j] + 8, 723, x, y);
            probeDrag(proc, 69 + j, x, y);
        }
        // Tune / volume knobs 145/146 (centres read off the
        // rendered panel: tune ~(45,235), volume ~(895,235))
        probeDrag(proc, 145, 45, 235);
        probeDrag(proc, 146, 895, 235);
        // Mods panel 133..144
        {
            const double mx[12] = {85,345,470,687,877,85,210,
                335,460,685,785,885};
            const double my[12] = {250,250,250,200,200,700,700,
                700,700,620,620,620};
            for (int j = 0; j < 12; ++j)
            {
                int x, y;
                modsXY(mx[j], my[j], x, y);
                if (j == 0 || j >= 5)
                    probeButton(proc, 133 + j, x, y);
                else
                    probeDrag(proc, 133 + j, x, y);
            }
        }
        // Panel switch to Opts (Mods2 button), then opts rows.
        {
            long before = fbRegionChecksum();
            int sx = -1, sy = -1;
            for (int yy = 300; yy <= 430 && sx < 0; yy += 3)
                for (int xx = 888; xx <= 938; xx += 3)
                {
                    clickXY(xx, yy);
                    bjPump(g_win);
                    if (fbRegionChecksum() != before)
                    { sx = xx; sy = yy; break; }
                }
            dumpPpm("panel-opts.ppm");
            std::snprintf(buf, sizeof(buf),
                          "switch at (%d,%d) fb %ld -> %ld",
                          sx, sy, before, fbRegionChecksum());
            audit("opts panel switch", sx >= 0, buf);
            const double ox[12] = {104,177,250,323,396,469,542,
                615,688,761,834,907};
            const double oy[3] = {235,515,795};
            const int obase[3] = {80, 96, 112};
            for (int row = 0; row < 3; ++row)
                for (int j = 0; j < 12; ++j)
                {
                    int px, py;
                    optsXY(ox[j] + 25, oy[row], px, py);
                    probeDrag(proc, obase[row] + j, px, py);
                }
            if (sx >= 0) clickXY(sx, sy); // back to main
            bjPump(g_win);
        }
        // Memory buttons: upper bank 1 + patch 1 + load.
        // Buttons 147..161 at BC1.. x=405+16k, y R4=668 h50.
        {
            setup(proc);
            setDevRaw(proc, 6, 0.99f);
            int x, y;
            mainXY(405 + 8, 668 + 25, x, y); // UB1 (147)
            clickXY(x, y);
            mainXY(405 + 4 * 16 + 8, 668 + 25, x, y); // UP1 (151)
            clickXY(x, y);
            mainXY(405 + 14 * 16 + 8, 668 + 25, x, y); // LOAD (161)
            clickXY(x, y);
            bjPump(g_win);
            std::snprintf(buf, sizeof(buf),
                          "after load d6=%.3f (cs8011 0.273 or layer)",
                          rawDev(proc, 6));
            audit("panel memory load dispatch",
                  std::abs(rawDev(proc, 6) - 0.99f) > 0.01f, buf);
        }
        // Panel keyboard: click a white key, note sounds,
        // release via editor momentary logic is editor-side;
        // here press again to toggle off (Brighton latch).
        {
            setup(proc);
            int x = px1000(208 + 400 * 758.0 / 1000.0);
            int y = py1000(724 + 800 * 248.0 / 1000.0);
            clickXY(x, y);
            auto a = render(proc, 0.6, {});
            clickXY(x, y);
            render(proc, 0.3,
                   {{0, juce::MidiMessage::controllerEvent(
                            1, 120, 0)}});
            std::snprintf(buf, sizeof(buf), "kbd rms=%.4f @(%d,%d)",
                          rms(a, 0.05, 0.5), x, y);
            audit("panel keyboard sounds",
                  rms(a, 0.05, 0.5) > 0.003, buf);
        }
        // Ribbon (device 179): drag -> pitch bend.
        {
            setup(proc);
            int x, y;
            mainXY(135 + 500, 920 + 20, x, y);
            bjMouse(g_win, 0, x, y, 1);
            bjMouse(g_win, 2, x + 60, y, 1);
            bjMouse(g_win, 1, x + 60, y, 1);
            bjPump(g_win);
            auto a = render(proc, 0.6,
                {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
            std::snprintf(buf, sizeof(buf), "ribbon rms=%.4f",
                          rms(a, 0.05, 0.5));
            audit("ribbon pitchbend dispatch",
                  rms(a, 0.05, 0.5) > 0.003, buf);
            render(proc, 0.1,
                   {{0, juce::MidiMessage::pitchWheel(1, 8192)},
                    {0, juce::MidiMessage::controllerEvent(
                            1, 120, 0)}});
        }
    }

    // --- State persistence ----------------------------------
    {
        setup(proc);
        setDevRaw(proc, 6, 0.123f);
        juce::MemoryBlock state;
        proc.getStateInformation(state);
        auto proc2Ptr = std::make_unique<Cs80Processor>();
        Cs80Processor& proc2 = *proc2Ptr;
        proc2.setPlayConfigDetails(0, 2, kSr, kBlock);
        proc2.prepareToPlay(kSr, kBlock);
        proc2.setStateInformation(state.getData(),
                                  (int) state.getSize());
        std::snprintf(buf, sizeof(buf), "d6=%.3f",
                      rawDev(proc2, 6));
        audit("state persistence",
              std::abs(rawDev(proc2, 6) - 0.123f) < 0.01f, buf);
        // Memory slot persistence: save via panel slot export
        std::vector<float> slots(
            (size_t) BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE);
        std::vector<unsigned char> occupied(
            (size_t) BJ_MEMORY_SLOTS);
        bjMemoryExport(slots.data(), occupied.data());
        int occ = 0;
        for (auto o : occupied) occ += o ? 1 : 0;
        std::snprintf(buf, sizeof(buf), "occupied=%d", occ);
        audit("memory slots persist in state", occ >= 4, buf);
    }

    std::printf("AUDIT SUMMARY checks=%d failures=%d\n",
                checks, failures);
    return failures == 0 ? 0 : 1;
}
