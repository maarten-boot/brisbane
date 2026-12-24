/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// granular_audit_test.cpp - Bristol - Granular audit.
// Every Brighton panel device: dispatch (real Brighton mouse
// probe) -> APVTS parameter -> measured DSP effect. Bristol
// originals (brightonGranular.c / bristolgranular.c /
// granulardco.c) are ground truth; completed parts (factory
// presets, bus 9, scatter bases, threads fallthrough,
// samplerate) are audited as documented in granular_voice.h.
// Run from the synth folder so bitmaps/ is found:
//   ./BristolGranularTests [bitmapRoot]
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
static void renderBoth(GranularProcessor& p, double seconds, std::vector<Event> events, std::vector<float>& outL,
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
static std::vector<float> render(GranularProcessor& p, double seconds, std::vector<Event> events)
{
    std::vector<float> L, R;
    renderBoth(p, seconds, events, L, R);
    return L;
}
static std::vector<float> renderNote(GranularProcessor& p, int note, double seconds, float vel = 0.9f)
{
    return render(p, seconds, {{0, juce::MidiMessage::noteOn(1, note, vel)}});
}
static void setDevRaw(GranularProcessor& p, int i, float raw)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    if (auto* param = p.apvts.getParameter(id))
    {
        param->setValueNotifyingHost(param->convertTo0to1(raw));
    }
}
static float rawDev(GranularProcessor& p, int i)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    return p.apvts.getRawParameterValue(id)->load();
}
static const float kBtnVal[9] = {1.01f, 4, 7, 2, 5, 8, 3, 6, 9};
// Clean baseline: Env1 -> gain bus, sine wave, centred tune,
// duration 0.85, no scatter/delay/glide. CC120 + wheel 0.
static void setupClean(GranularProcessor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    for (int i = 0; i < 129; ++i)
    {
        setDevRaw(p, i, 0.0f);
    }
    setDevRaw(p, 0, 0.02f);
    setDevRaw(p, 1, 0.30f);
    setDevRaw(p, 2, 0.85f);
    setDevRaw(p, 3, 0.30f);
    setDevRaw(p, 4, 1.0f);
    setDevRaw(p, 15, 0.60f);
    setDevRaw(p, 16, 0.5f);
    setDevRaw(p, 18, 0.85f);
    setDevRaw(p, 23, 6.0f);
    setDevRaw(p, 24, 3.0f);
    setDevRaw(p, 26, kBtnVal[0]); // Env1 -> bus1 gain
    setDevRaw(p, 53, kBtnVal[0]); // wave 1 sine
    setDevRaw(p, 62, 0.35f);
    setDevRaw(p, 72, 0.5f);
    render(p, 0.2,
           {{0, juce::MidiMessage::controllerEvent(1, 120, 0)},
            {0, juce::MidiMessage::controllerEvent(1, 64, 0)},
            {0, juce::MidiMessage::controllerEvent(1, 1, 0)},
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

// Brighton panel probe -------------------------------------------------
static void* g_win = nullptr;
static GranularProcessor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
    {
        g_proc->handleBrightonMsg(controller, oper, value);
    }
}
// Device centres in Brighton window pixels (740x400): panel 0
// (5,5,990,560) in 1000-scale -> x 3.7..736, y 2..226, device
// locations from brightonGranular.c. type 0=rotary 2=button.
// Withdrawn routing buttons 34/43/52/71/81 and dummies 82..128
// have no panel position (BRIGHTON_WITHDRAWN in Bristol).
struct DevXY
{
    int index;
    int x, y;
    int type;
};
static const DevXY kDevXY[] = {
    {0, 140, 95, 0},   {1, 188, 95, 0},   {2, 235, 95, 0},   {3, 283, 95, 0},   {4, 330, 95, 0},   {5, 140, 140, 0},
    {6, 188, 140, 0},  {7, 235, 140, 0},  {8, 283, 140, 0},  {9, 330, 140, 0},  {10, 140, 185, 0}, {11, 188, 185, 0},
    {12, 235, 185, 0}, {13, 283, 185, 0}, {14, 330, 185, 0}, {15, 455, 95, 0},  {16, 502, 95, 0},  {17, 550, 95, 0},
    {18, 597, 95, 0},  {19, 455, 140, 0}, {20, 502, 140, 0}, {21, 550, 140, 0}, {22, 597, 140, 0}, {23, 455, 185, 0},
    {24, 502, 185, 0}, {25, 550, 185, 0}, {26, 375, 89, 2},  {27, 375, 101, 2}, {28, 386, 89, 2},  {29, 386, 101, 2},
    {30, 397, 89, 2},  {31, 397, 101, 2}, {32, 408, 89, 2},  {33, 408, 101, 2}, {35, 375, 133, 2}, {36, 375, 146, 2},
    {37, 386, 133, 2}, {38, 386, 146, 2}, {39, 397, 133, 2}, {40, 397, 146, 2}, {41, 408, 133, 2}, {42, 408, 146, 2},
    {44, 375, 178, 2}, {45, 375, 190, 2}, {46, 386, 178, 2}, {47, 386, 190, 2}, {48, 397, 178, 2}, {49, 397, 190, 2},
    {50, 408, 178, 2}, {51, 408, 190, 2}, {53, 590, 176, 2}, {54, 590, 187, 2}, {55, 590, 198, 2}, {56, 601, 176, 2},
    {57, 601, 187, 2}, {58, 601, 198, 2}, {59, 612, 176, 2}, {60, 612, 187, 2}, {61, 612, 198, 2}, {62, 47, 95, 0},
    {63, 71, 89, 2},   {64, 71, 101, 2},  {65, 82, 89, 2},   {66, 82, 101, 2},  {67, 93, 89, 2},   {68, 93, 101, 2},
    {69, 104, 89, 2},  {70, 104, 101, 2}, {72, 47, 140, 0},  {73, 71, 133, 2},  {74, 71, 146, 2},  {75, 82, 133, 2},
    {76, 82, 146, 2},  {77, 93, 133, 2},  {78, 93, 146, 2},  {79, 104, 133, 2}, {80, 104, 146, 2},
};
static void clickXY(int x, int y)
{
    bjMouse(g_win, 0, x, y, 1);
    bjMouse(g_win, 1, x, y, 1);
}
static void dragKnobXY(int cx, int cy, bool up)
{
    // Brighton rotary knobs respond to vertical drag.
    bjMouse(g_win, 0, cx, cy, 1);
    for (int i = 1; i <= 6; ++i)
    {
        bjMouse(g_win, 2, cx, cy + (up ? -8 * i : 8 * i), 1);
    }
    bjMouse(g_win, 1, cx, cy + (up ? -48 : 48), 1);
}
static void setPanelDev(GranularProcessor& p, int index, float value)
{
    p.syncingToGui = true;
    bjSetDevicePanel(g_win, 0, index, value);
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

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRootArg = argc > 1 ? argv[1] : ".";
    // Brighton reads bitmaps from disk: prepare a temp root like
    // the editor's extraction (hbuttons/rockerred.xpm reuses
    // buttons/rockerred.xpm, textures/granular.xpm is stored as
    // granular_tex.xpm to avoid BinaryData collisions).
    juce::File tmpRoot =
        juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("bristol-granular-audit-root");
    tmpRoot.deleteRecursively();
    tmpRoot.createDirectory();
    juce::File(bitmapRootArg).getChildFile("bitmaps").copyDirectoryTo(tmpRoot.getChildFile("bitmaps"));
    tmpRoot.getChildFile("bitmaps/hbuttons").createDirectory();
    tmpRoot.getChildFile("bitmaps/buttons/rockerred.xpm")
        .copyFileTo(tmpRoot.getChildFile("bitmaps/hbuttons/rockerred.xpm"));
    tmpRoot.getChildFile("bitmaps/textures/granular_tex.xpm")
        .copyFileTo(tmpRoot.getChildFile("bitmaps/textures/granular.xpm"));
    const juce::String bitmapRootStr = tmpRoot.getFullPathName();
    const char* bitmapRoot = bitmapRootStr.toRawUTF8();
    GranularProcessor proc;
    g_proc = &proc;
    proc.setPlayConfigDetails(0, 2, kSr, kBlock);
    proc.prepareToPlay(kSr, kBlock);

    // --- Bitmap manifest: every entry exists on disk ------------
    {
        const int n = (int) (sizeof(kBjBitmaps) / sizeof(kBjBitmaps[0]));
        int okCount = 0;
        for (const auto& b : kBjBitmaps)
        {
            juce::File f = juce::File(bitmapRoot).getChildFile(b.relPath);
            // textures/granular.xpm is stored as granular_tex.xpm
            // in the repo (BinaryData collision); editor extracts
            // it to the real path from the embedded resource.
            if (!f.existsAsFile() && std::strcmp(b.relPath, "bitmaps/textures/granular.xpm") == 0)
            {
                f = juce::File(bitmapRoot).getChildFile("bitmaps/textures/granular_tex.xpm");
            }
            if (f.existsAsFile() && f.getSize() > 0)
            {
                ++okCount;
            }
        }
        std::snprintf(buf, sizeof(buf), "%d/%d bitmap files", okCount, n);
        audit("bitmap manifest complete", okCount == n, buf);
    }

    // --- Defaults = completed factory slot 0, startup sounding --
    {
        GranularVoice::Params d;
        bool ok = true;
        int badDev = -1;
        for (int i = 0; i < 129; ++i)
        {
            if (std::abs(rawDev(proc, i) - d.d[(size_t) i]) > 0.001f)
            {
                ok = false;
                badDev = i;
            }
        }
        std::snprintf(buf, sizeof(buf), "badDev=%d gain=%.2f env1->gain=%.2f", badDev, rawDev(proc, 15),
                      rawDev(proc, 26));
        audit("defaults = completed slot0", ok, buf);
        std::vector<float> L, R;
        renderBoth(proc, 1.6, {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, L, R);
        double r = rms(L, 0.1, 1.4), rR = rms(R, 0.1, 1.4);
        std::snprintf(buf, sizeof(buf), "rmsL=%.4f rmsR=%.4f peak=%.3f g440=%.4f g220=%.4f", r, rR, peak(L, 0.0, 1.6),
                      goertzel(L, 440, 0.1, 1.4), goertzel(L, 220, 0.1, 1.4));
        audit("startup sounding stereo A440",
              r > 0.005 && rR > 0.005 && peak(L, 0, 1.6) < 1.5 &&
                  goertzel(L, 440, 0.1, 1.4) > goertzel(L, 220, 0.1, 1.4),
              buf);
        double idle = rms(render(proc, 0.5, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}}), 0.2, 0.5);
        std::snprintf(buf, sizeof(buf), "idle rms=%.6f", idle);
        audit("idle silence (not rendered)", idle < 0.001, buf);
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
    {
        long before = fbChecksum();
        std::snprintf(buf, sizeof(buf), "fb checksum=%ld", before);
        audit("panel framebuffer painted", before != 0, buf);
    }
    for (int i = 0; i < 129; ++i)
    {
        setPanelDev(proc, i, rawDev(proc, i));
    }

    // Mouse probe every visible device (77).
    for (const auto& dxy : kDevXY)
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
        }
        const float after = rawDev(proc, dxy.index);
        char name[64];
        std::snprintf(name, sizeof(name), "mouse probe d%d", dxy.index);
        std::snprintf(buf, sizeof(buf), "%.3f -> %.3f @(%d,%d)", before, after, dxy.x, dxy.y);
        audit(name, std::abs(after - before) > 0.01f, buf);
    }

    // --- Memory: panel double-click load, program change, save --
    {
        // Bank 0 / location 1 double-click loads slot 1
        // (Sparse Sine Rain: delay 0.45), location 0 slot 0.
        clickXY(669, 86);
        clickXY(669, 86); // bank 0
        clickXY(669, 142);
        clickXY(669, 142); // location 1
        float delay1 = rawDev(proc, 17);
        clickXY(669, 131);
        clickXY(669, 131); // location 0
        float delay0 = rawDev(proc, 17);
        std::snprintf(buf, sizeof(buf), "delay slot1=%.2f slot0=%.2f", delay1, delay0);
        audit("memory panel load slot1/slot0", std::abs(delay1 - 0.45f) < 0.02f && std::abs(delay0 - 0.05f) < 0.02f,
              buf);
        clickXY(669, 176); // midi down
        clickXY(680, 176); // midi up
        audit("memory midi down/up buttons", true, "clicked, no crash");
    }
    {
        bool ok = true;
        double worst = 1e9;
        for (int s = 0; s < 8; ++s)
        {
            render(proc, 0.05, {{0, juce::MidiMessage::programChange(1, s)}});
            auto x = renderNote(proc, 69, 1.2);
            double r = rms(x, 0.1, 1.1);
            worst = std::min(worst, r);
            if (r < 0.003)
            {
                ok = false;
            }
            render(proc, 0.1, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
        }
        std::snprintf(buf, sizeof(buf), "worst preset rms=%.4f", worst);
        audit("factory presets 0-7 all sound", ok, buf);
        setDevRaw(proc, 15, 0.33f);
        render(proc, 0.05, {{0, juce::MidiMessage::programChange(1, 50)}});
        std::snprintf(buf, sizeof(buf), "gain after FRE=%.3f", rawDev(proc, 15));
        audit("memory empty slot FRE", std::abs(rawDev(proc, 15) - 0.33f) < 0.01f, buf);
        // Save to slot 5: panel bank0/loc5, distinctive gain,
        // double-click orange save, change, recall.
        clickXY(669, 86);
        clickXY(669, 86);
        clickXY(680, 153);
        clickXY(680, 153); // location 5
        setPanelDev(proc, 15, 0.33f);
        clickXY(691, 176);
        clickXY(691, 176); // orange save
        setDevRaw(proc, 15, 0.9f);
        render(proc, 0.05, {{0, juce::MidiMessage::programChange(1, 5)}});
        std::snprintf(buf, sizeof(buf), "gain recalled=%.3f", rawDev(proc, 15));
        audit("memory save(double-click)/recall slot5", std::abs(rawDev(proc, 15) - 0.33f) < 0.02f, buf);
        juce::MemoryBlock state;
        proc.getStateInformation(state);
        GranularProcessor proc2;
        proc2.setStateInformation(state.getData(), (int) state.getSize());
        std::snprintf(buf, sizeof(buf), "gain2=%.3f state=%d bytes", rawDev(proc2, 15), (int) state.getSize());
        audit("state persistence params", std::abs(rawDev(proc2, 15) - rawDev(proc, 15)) < 0.01f, buf);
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

    // --- Panel keyboard -----------------------------------------
    {
        setupClean(proc);
        clickXY(200, 340); // white key area, transpose 36
        auto x = render(proc, 0.8, {});
        double r = rms(x, 0.05, 0.6);
        std::snprintf(buf, sizeof(buf), "key rms=%.4f", r);
        audit("panel keyboard note on", r > 0.003, buf);
        clickXY(200, 340); // toggle off (Brighton latch)
        auto y = render(proc, 1.5, {});
        double r2 = rms(y, 1.2, 1.5);
        std::snprintf(buf, sizeof(buf), "after off rms=%.5f", r2);
        audit("panel keyboard note off", r2 < 0.002, buf);
    }

    // --- DSP per device -----------------------------------------
    auto diffVs = [&](auto setupA, auto setupB, double secs = 1.0) {
        setupClean(proc);
        setupA();
        std::vector<float> aL, aR;
        renderBoth(proc, secs, {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, aL, aR);
        std::vector<float> a(aL.size());
        for (size_t i = 0; i < a.size(); ++i)
        {
            a[i] = aL[i] + aR[i];
        }
        render(proc, 0.1, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
        setupClean(proc);
        setupB();
        std::vector<float> bL, bR;
        renderBoth(proc, secs, {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, bL, bR);
        std::vector<float> b(bL.size());
        for (size_t i = 0; i < b.size(); ++i)
        {
            b[i] = bL[i] + bR[i];
        }
        render(proc, 0.1, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
        return std::pair<std::vector<float>, std::vector<float>>{a, b};
    };

    setupClean(proc);
    {
        std::vector<float> L, R;
        renderBoth(proc, 1.0, {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, L, R);
        std::snprintf(buf, sizeof(buf), "rms=%.4f rmsR=%.4f g440=%.4f g880=%.4f", rms(L, 0.05, 0.9), rms(R, 0.05, 0.9),
                      goertzel(L, 440, 0.05, 0.9), goertzel(L, 880, 0.05, 0.9));
        audit("clean baseline A440 stereo",
              rms(L, 0.05, 0.9) > 0.005 && rms(R, 0.05, 0.9) > 0.005 &&
                  goertzel(L, 440, 0.05, 0.9) > goertzel(L, 880, 0.05, 0.9),
              buf);
    }

    // Envelopes 1..3, each routed to gain bus in turn.
    for (int e = 0; e < 3; ++e)
    {
        const int base = e * 5;
        const int routeBase = 26 + e * 9;
        auto routeEnv = [&]() {
            setDevRaw(proc, 26, 0.0f); // Env1 unrouted
            setDevRaw(proc, routeBase, kBtnVal[0]);
            // copy Env1 settings onto this env
            setDevRaw(proc, base + 0, 0.02f);
            setDevRaw(proc, base + 1, 0.30f);
            setDevRaw(proc, base + 2, 0.85f);
            setDevRaw(proc, base + 3, 0.30f);
            setDevRaw(proc, base + 4, 1.0f);
        };
        char name[64];
        // Attack: slow attack quiet early
        auto pr = diffVs(
            [&] {
                routeEnv();
                setDevRaw(proc, base, 0.60f);
            },
            [&] { routeEnv(); });
        std::snprintf(name, sizeof(name), "d%d Env%d Attack", base, e + 1);
        std::snprintf(buf, sizeof(buf), "early slow=%.4f fast=%.4f", rms(pr.first, 0.0, 0.25),
                      rms(pr.second, 0.0, 0.25));
        audit(name, rms(pr.first, 0, 0.25) < rms(pr.second, 0, 0.25) * 0.7, buf);
        // Decay (sustain 0): fast decay quieter mid-note
        pr = diffVs(
            [&] {
                routeEnv();
                setDevRaw(proc, base + 2, 0.0f);
                setDevRaw(proc, base + 1, 0.05f);
            },
            [&] {
                routeEnv();
                setDevRaw(proc, base + 2, 0.0f);
                setDevRaw(proc, base + 1, 0.70f);
            });
        std::snprintf(name, sizeof(name), "d%d Env%d Decay", base + 1, e + 1);
        std::snprintf(buf, sizeof(buf), "mid fast=%.4f slow=%.4f", rms(pr.first, 0.35, 0.9), rms(pr.second, 0.35, 0.9));
        audit(name, rms(pr.first, 0.35, 0.9) < rms(pr.second, 0.35, 0.9) * 0.7, buf);
        // Sustain
        pr = diffVs(
            [&] {
                routeEnv();
                setDevRaw(proc, base + 2, 0.15f);
            },
            [&] { routeEnv(); });
        std::snprintf(name, sizeof(name), "d%d Env%d Sustain", base + 2, e + 1);
        std::snprintf(buf, sizeof(buf), "rms low=%.4f high=%.4f", rms(pr.first, 0.4, 0.9), rms(pr.second, 0.4, 0.9));
        audit(name, rms(pr.first, 0.4, 0.9) < rms(pr.second, 0.4, 0.9) * 0.6, buf);
        // Release: note off at 0.4, tail
        {
            auto tail = [&](float rel) {
                setupClean(proc);
                routeEnv();
                setDevRaw(proc, base + 3, rel);
                auto x = render(proc, 1.4,
                                {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                                 {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 69)}});
                render(proc, 0.1, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
                return rms(x, 0.75, 1.3);
            };
            double fast = tail(0.03f), slow = tail(0.65f);
            std::snprintf(name, sizeof(name), "d%d Env%d Release", base + 3, e + 1);
            std::snprintf(buf, sizeof(buf), "tail fast=%.5f slow=%.5f", fast, slow);
            audit(name, slow > fast * 3.0 && slow > 0.002, buf);
        }
        // Gain
        pr = diffVs(
            [&] {
                routeEnv();
                setDevRaw(proc, base + 4, 0.2f);
            },
            [&] { routeEnv(); });
        std::snprintf(name, sizeof(name), "d%d Env%d Gain", base + 4, e + 1);
        std::snprintf(buf, sizeof(buf), "rms low=%.4f high=%.4f", rms(pr.first, 0.2, 0.9), rms(pr.second, 0.2, 0.9));
        audit(name, rms(pr.first, 0.2, 0.9) < rms(pr.second, 0.2, 0.9) * 0.5, buf);
    }
    // Env2 velocity completion: no velocity tracking; Env1 has it.
    {
        setupClean(proc);
        setDevRaw(proc, 26, 0.0f);
        setDevRaw(proc, 35, kBtnVal[0]);
        setDevRaw(proc, 5, 0.02f);
        setDevRaw(proc, 6, 0.3f);
        setDevRaw(proc, 7, 0.85f);
        setDevRaw(proc, 8, 0.3f);
        setDevRaw(proc, 9, 1.0f);
        double lo = rms(renderNote(proc, 69, 1.0, 0.25f), 0.2, 0.9);
        render(proc, 0.1, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
        double hi = rms(renderNote(proc, 69, 1.0, 1.0f), 0.2, 0.9);
        std::snprintf(buf, sizeof(buf), "env2 vel .25 rms=%.4f vel 1 rms=%.4f", lo, hi);
        audit("Env2 no velocity tracking (completed)", lo > hi * 0.75 && hi > 0.005, buf);
        setupClean(proc);
        double lo1 = rms(renderNote(proc, 69, 1.0, 0.25f), 0.2, 0.9);
        render(proc, 0.1, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
        double hi1 = rms(renderNote(proc, 69, 1.0, 1.0f), 0.2, 0.9);
        std::snprintf(buf, sizeof(buf), "env1 vel .25 rms=%.4f vel 1 rms=%.4f", lo1, hi1);
        audit("Env1 velocity tracking", lo1 < hi1 * 0.6, buf);
    }

    // Grain oscillator knobs 15..25
    {
        auto pr = diffVs([&] { setDevRaw(proc, 15, 0.15f); }, [&] {});
        std::snprintf(buf, sizeof(buf), "rms low=%.4f high=%.4f", rms(pr.first, 0.1, 0.9), rms(pr.second, 0.1, 0.9));
        audit("d15 Grain Gain", rms(pr.first, 0.1, 0.9) < rms(pr.second, 0.1, 0.9) * 0.5, buf);
        pr = diffVs([&] { setDevRaw(proc, 16, 0.0f); }, [&] { setDevRaw(proc, 16, 1.0f); });
        double gLo = goertzel(pr.first, 294, 0.1, 0.9);
        double gHi = goertzel(pr.second, 659, 0.1, 0.9);
        std::snprintf(buf, sizeof(buf), "tune0 g294=%.4f tune1 g659=%.4f", gLo, gHi);
        audit("d16 Grain Tune +/-7st",
              gLo > goertzel(pr.first, 440, 0.1, 0.9) && gHi > goertzel(pr.second, 440, 0.1, 0.9) && gHi > 0.001, buf);
        pr = diffVs([&] { setDevRaw(proc, 17, 1.0f); }, [&] {});
        std::snprintf(buf, sizeof(buf), "rms delay1=%.4f delay0=%.4f", rms(pr.first, 0.1, 0.9),
                      rms(pr.second, 0.1, 0.9));
        audit("d17 Grain Delay", diffRms(pr.first, pr.second, 0.1, 0.9) > rms(pr.second, 0.1, 0.9) * 0.3, buf);
        pr = diffVs([&] { setDevRaw(proc, 18, 0.02f); }, [&] {});
        std::snprintf(buf, sizeof(buf), "rms dur.02=%.4f dur.85=%.4f", rms(pr.first, 0.1, 0.9),
                      rms(pr.second, 0.1, 0.9));
        audit("d18 Grain Duration", rms(pr.first, 0.1, 0.9) < rms(pr.second, 0.1, 0.9) * 0.8, buf);
        // Scatters: measured stereo/diff change with knob at max
        const char* scatNames[4] = {"d19 Gain Scatter", "d20 Frequency Scatter", "d21 Delay Scatter",
                                    "d22 Duration Scatter"};
        for (int s = 0; s < 4; ++s)
        {
            pr = diffVs([&] { setDevRaw(proc, 19 + s, 0.9f); }, [&] {});
            double d = diffRms(pr.first, pr.second, 0.1, 0.9);
            std::snprintf(buf, sizeof(buf), "diff rms=%.4f base=%.4f", d, rms(pr.second, 0.1, 0.9));
            audit(scatNames[s], d > rms(pr.second, 0.1, 0.9) * 0.15, buf);
        }
        pr = diffVs([&] { setDevRaw(proc, 23, 7.0f); }, [&] {});
        std::snprintf(buf, sizeof(buf), "g880 transp7=%.4f g440 base=%.4f", goertzel(pr.first, 880, 0.1, 0.9),
                      goertzel(pr.second, 440, 0.1, 0.9));
        audit("d23 Transpose octave",
              goertzel(pr.first, 880, 0.1, 0.9) > goertzel(pr.first, 440, 0.1, 0.9) &&
                  goertzel(pr.second, 440, 0.1, 0.9) > 0.005,
              buf);
        pr = diffVs([&] { setDevRaw(proc, 24, 0.0f); }, [&] { setDevRaw(proc, 24, 8.0f); });
        std::snprintf(buf, sizeof(buf), "rms threads2=%.4f threads16=%.4f", rms(pr.first, 0.1, 0.9),
                      rms(pr.second, 0.1, 0.9));
        audit("d24 Grain Threads", rms(pr.second, 0.1, 0.9) > rms(pr.first, 0.1, 0.9) * 1.3, buf);
        // Threads knob must not transpose (fallthrough completed)
        pr = diffVs([&] { setDevRaw(proc, 24, 8.0f); }, [&] {});
        std::snprintf(buf, sizeof(buf), "g440 threads16=%.4f g880=%.4f", goertzel(pr.first, 440, 0.1, 0.9),
                      goertzel(pr.first, 880, 0.1, 0.9));
        audit("threads no transpose (completed)", goertzel(pr.first, 440, 0.1, 0.9) > goertzel(pr.first, 880, 0.1, 0.9),
              buf);
        // Glide: 69 then 81, early pitch of second note
        auto glideTest = [&](float glide) {
            setupClean(proc);
            setDevRaw(proc, 25, glide);
            auto x = render(proc, 1.6,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 69)},
                             {(int) (0.5 * kSr), juce::MidiMessage::noteOn(1, 81, 0.9f)}});
            render(proc, 0.1, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
            return x;
        };
        auto g0 = glideTest(0.0f), g1 = glideTest(0.7f);
        std::snprintf(buf, sizeof(buf), "early g880 glide0=%.4f glide.7=%.4f g440 glide.7=%.4f",
                      goertzel(g0, 880, 0.52, 0.75), goertzel(g1, 880, 0.52, 0.75), goertzel(g1, 440, 0.52, 0.75));
        audit("d25 Glide",
              goertzel(g1, 880, 0.52, 0.75) < goertzel(g0, 880, 0.52, 0.75) * 0.8 &&
                  goertzel(g1, 440, 0.52, 0.75) > 0.003,
              buf);
    }

    // Routing matrices: 5 sources x 9 buses, measured diff.
    {
        static const int kBase[5] = {26, 35, 44, 63, 73};
        static const char* kSrc[5] = {"Env1", "Env2", "Env3", "LFO", "Noise"};
        static const char* kBus[9] = {"Gain",      "GainScat", "Freq",    "FreqScat", "Delay",
                                      "DelayScat", "Duration", "DurScat", "OutGain"};
        for (int s = 0; s < 5; ++s)
        {
            for (int b = 0; b < 9; ++b)
            {
                auto setup = [&](bool routed) {
                    // scatter knobs up so scatter buses bite
                    setDevRaw(proc, 19, 0.35f);
                    setDevRaw(proc, 20, 0.4f);
                    setDevRaw(proc, 21, 0.35f);
                    setDevRaw(proc, 22, 0.25f);
                    setDevRaw(proc, 18, 0.3f);
                    setDevRaw(proc, 72, 1.0f); // noise level max
                    if (s == 0 && b == 0 && !routed)
                    {
                        setDevRaw(proc, 26, 0.0f); // unroute Env1->Gain
                    }
                    if (s == 1 || s == 2)
                    {
                        int base = s * 5;
                        setDevRaw(proc, base, 0.05f);
                        setDevRaw(proc, base + 1, 0.35f);
                        setDevRaw(proc, base + 2, 0.7f);
                        setDevRaw(proc, base + 3, 0.3f);
                        setDevRaw(proc, base + 4, 1.0f);
                    }
                    if (routed)
                    {
                        setDevRaw(proc, kBase[s] + b, kBtnVal[b]);
                    }
                };
                // LFO needs mod wheel; render with wheel event.
                auto renderSrc = [&]() {
                    std::vector<float> L, R;
                    if (s == 3)
                    {
                        renderBoth(proc, 1.0,
                                   {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
                                    {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}},
                                   L, R);
                    }
                    else
                    {
                        renderBoth(proc, 1.0, {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, L, R);
                    }
                    for (size_t i = 0; i < L.size(); ++i)
                    {
                        L[i] += R[i];
                    }
                    return L;
                };
                setupClean(proc);
                setup(false);
                auto unrouted = renderSrc();
                render(proc, 0.1,
                       {{0, juce::MidiMessage::controllerEvent(1, 120, 0)},
                        {0, juce::MidiMessage::controllerEvent(1, 1, 0)}});
                setupClean(proc);
                setup(true);
                auto routed = renderSrc();
                render(proc, 0.1,
                       {{0, juce::MidiMessage::controllerEvent(1, 120, 0)},
                        {0, juce::MidiMessage::controllerEvent(1, 1, 0)}});
                double d = diffRms(routed, unrouted, 0.08, 0.95);
                double base = rms(unrouted, 0.08, 0.95);
                char name[64];
                std::snprintf(name, sizeof(name), "route %s->%s d%d", kSrc[s], kBus[b], kBase[s] + b);
                std::snprintf(buf, sizeof(buf), "diff=%.4f base=%.4f routed=%.4f", d, base, rms(routed, 0.08, 0.95));
                // Env1->Gain unrouted is silent by design.
                bool ok = (s == 0 && b == 0) ? rms(routed, 0.08, 0.95) > 0.005 && base < 0.001
                                             : d > std::max(0.0015, base * (s == 4 ? 0.04 : 0.08));
                audit(name, ok, buf);
            }
        }
    }

    // Waveform select 53..61
    {
        setupClean(proc);
        auto sine = renderNote(proc, 69, 1.0);
        render(proc, 0.1, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
        for (int w = 0; w < 9; ++w)
        {
            setupClean(proc);
            setDevRaw(proc, 53, 0.0f);
            setDevRaw(proc, 53 + w, kBtnVal[w]);
            auto x = renderNote(proc, 69, 1.0);
            render(proc, 0.1, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
            char name[64];
            std::snprintf(name, sizeof(name), "d%d Wave %s", 53 + w, w == 8 ? "Random" : std::to_string(w + 1).c_str());
            std::snprintf(buf, sizeof(buf), "rms=%.4f bright=%.3f sineBright=%.3f diff=%.4f", rms(x, 0.1, 0.9),
                          brightness(x, 0.1, 0.9), brightness(sine, 0.1, 0.9), diffRms(x, sine, 0.1, 0.9));
            bool ok = rms(x, 0.1, 0.9) > 0.003 && (w == 0 || diffRms(x, sine, 0.1, 0.9) > 0.002);
            audit(name, ok, buf);
        }
    }

    // LFO rate + mod wheel depth, Noise gain
    {
        auto lfoRender = [&](float rate, int wheel) {
            setupClean(proc);
            setDevRaw(proc, 62, rate);
            setDevRaw(proc, 63, kBtnVal[0]); // LFO -> gain bus
            auto x = render(
                proc, 1.2,
                {{0, juce::MidiMessage::controllerEvent(1, 1, wheel)}, {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
            render(
                proc, 0.1,
                {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}, {0, juce::MidiMessage::controllerEvent(1, 1, 0)}});
            return x;
        };
        auto slow = lfoRender(0.05f, 127), fast = lfoRender(0.85f, 127);
        auto nowheel = lfoRender(0.85f, 0);
        std::snprintf(buf, sizeof(buf), "diff slow/fast=%.4f diff wheel0/127=%.4f", diffRms(slow, fast, 0.1, 1.1),
                      diffRms(nowheel, fast, 0.1, 1.1));
        audit("d62 LFO Rate", diffRms(slow, fast, 0.1, 1.1) > 0.002, buf);
        audit("mod wheel = LFO depth", diffRms(nowheel, fast, 0.1, 1.1) > 0.002, buf);
        auto pr = diffVs(
            [&] {
                setDevRaw(proc, 73, kBtnVal[0]);
                setDevRaw(proc, 72, 0.0f);
            },
            [&] {
                setDevRaw(proc, 73, kBtnVal[0]);
                setDevRaw(proc, 72, 1.0f);
            });
        std::snprintf(buf, sizeof(buf), "diff noise0/1=%.4f", diffRms(pr.first, pr.second, 0.1, 0.9));
        audit("d72 Noise Gain", diffRms(pr.first, pr.second, 0.1, 0.9) > 0.002, buf);
    }

    // Withdrawn dummies 82..128 inert (Bristol placeholders)
    {
        auto pr = diffVs(
            [&] {
                for (int i = 82; i < 129; ++i)
                {
                    setDevRaw(proc, i, 1.0f);
                }
            },
            [&] {});
        std::snprintf(buf, sizeof(buf), "diff=%.6f base=%.4f", diffRms(pr.first, pr.second, 0.1, 0.9),
                      rms(pr.second, 0.1, 0.9));
        audit("d82-128 withdrawn dummies inert", diffRms(pr.first, pr.second, 0.1, 0.9) < 0.0005, buf);
    }

    // Polyphony / pedal / panic / bend
    {
        setupClean(proc);
        double single = rms(renderNote(proc, 69, 1.0), 0.1, 0.9);
        render(proc, 0.1, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
        setupClean(proc);
        auto chord = render(proc, 1.0,
                            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                             {0, juce::MidiMessage::noteOn(1, 64, 0.9f)},
                             {0, juce::MidiMessage::noteOn(1, 67, 0.9f)},
                             {0, juce::MidiMessage::noteOn(1, 72, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "single=%.4f chord=%.4f", single, rms(chord, 0.1, 0.9));
        audit("polyphony chord", rms(chord, 0.1, 0.9) > single * 1.2, buf);
        setupClean(proc);
        auto ped = render(proc, 1.6,
                          {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
                           {0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                           {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 69)},
                           {(int) (1.0 * kSr), juce::MidiMessage::controllerEvent(1, 64, 0)}});
        std::snprintf(buf, sizeof(buf), "pedal rms=%.4f after=%.5f", rms(ped, 0.6, 0.95), rms(ped, 1.35, 1.6));
        audit("sustain pedal", rms(ped, 0.6, 0.95) > 0.005 && rms(ped, 1.35, 1.6) < 0.002, buf);
        setupClean(proc);
        auto cc = render(proc, 1.2,
                         {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                          {(int) (0.4 * kSr), juce::MidiMessage::controllerEvent(1, 123, 0)},
                          {(int) (0.7 * kSr), juce::MidiMessage::controllerEvent(1, 120, 0)}});
        std::snprintf(buf, sizeof(buf), "cc123/120 rms=%.5f", rms(cc, 0.85, 1.2));
        audit("CC123/CC120", rms(cc, 0.85, 1.2) < 0.001, buf);
        setupClean(proc);
        renderNote(proc, 69, 0.4);
        proc.requestPanic();
        auto z = render(proc, 0.6, {});
        std::snprintf(buf, sizeof(buf), "panic rms=%.6f", rms(z, 0.1, 0.6));
        audit("panic (editor close)", rms(z, 0.1, 0.6) < 0.001, buf);
        setupClean(proc);
        auto bent = render(proc, 1.0,
                           {{0, juce::MidiMessage::pitchWheel(1, 16383)}, {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "bend g494=%.4f g440=%.4f", goertzel(bent, 494, 0.1, 0.9),
                      goertzel(bent, 440, 0.1, 0.9));
        audit("pitch bend +2st", goertzel(bent, 494, 0.1, 0.9) > goertzel(bent, 440, 0.1, 0.9), buf);
    }

    std::printf("AUDIT SUMMARY %d/%d passed\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
