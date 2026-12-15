// roadrunner_audit_test.cpp - Bristol - Crumar Roadrunner audit.
// Every Brighton panel device: dispatch (real Brighton mouse
// probe) -> APVTS parameter -> measured DSP effect. Bristol
// originals (brightonRoadRunner.c / bristolroadrunner.c /
// roadrunner*.mem) are ground truth. Run from the synth folder
// so bitmaps/ is found:
//   ./BristolCrumarRoadrunnerTests [bitmapRoot]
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
static std::vector<float> renderStereo(RoadrunnerProcessor& p,
                                       double seconds,
                                       std::vector<Event> events, int ch)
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
            if (e.at >= pos && e.at < pos + n)
                midi.addEvent(e.msg, e.at - pos);
        p.processBlock(b, midi);
        out.insert(out.end(), b.getReadPointer(ch),
                   b.getReadPointer(ch) + n);
        pos += n;
    }
    return out;
}
static std::vector<float> render(RoadrunnerProcessor& p, double seconds,
                                 std::vector<Event> events)
{
    return renderStereo(p, seconds, events, 0);
}
static std::vector<float> renderNote(RoadrunnerProcessor& p, int note,
                                     double seconds, float vel = 0.9f)
{
    return render(p, seconds,
                  {{0, juce::MidiMessage::noteOn(1, note, vel)}});
}
static void renderBoth(RoadrunnerProcessor& p, double seconds,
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
static void setDevRaw(RoadrunnerProcessor& p, int i, float raw)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(param->convertTo0to1(raw));
}
static float rawDev(RoadrunnerProcessor& p, int i)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    return p.apvts.getRawParameterValue(id)->load();
}
// Clean baseline: Mid ramp only (osc0 x1, mix 1), Tune centre,
// Volume 1, Decay 0.6, FX gains 0 (Dimension dry x1.5, reverb
// wet 0), no modulation. CC120 clears FX histories.
static void setupClean(RoadrunnerProcessor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    for (int i = 0; i < 28; ++i)
        setDevRaw(p, i, 0.0f);
    setDevRaw(p, 0, 0.5f);   // Tune centre
    setDevRaw(p, 1, 0.3f);   // LFO Frequency
    setDevRaw(p, 3, 1.0f);   // Volume
    setDevRaw(p, 4, 0.5f);   // Detune centre
    setDevRaw(p, 5, 0.5f);   // PulseWidth
    setDevRaw(p, 9, 1.0f);   // Mid 1 (osc0 ramp)
    setDevRaw(p, 13, 0.6f);  // Decay
    setDevRaw(p, 14, 0.3f);  // Release
    // Bass/Treble gains 0: both-off pairs still sound sine
    // (Bristol), so isolate Mid unless a test enables them.
    setDevRaw(p, 26, 0.0f);
    setDevRaw(p, 27, 0.0f);
    render(p, 0.3, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 64, 0)},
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
static RoadrunnerProcessor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
        g_proc->handleBrightonMsg(controller, oper, value);
}
// Device centres in Brighton window pixels (660x138), from
// brightonRoadRunner.c panel geometry (1000-scale):
//  Options panel (15,9,970,300)    -> x 10..650, y 1..43
//  Memory Panel (15,300,189,560)   -> x 10..135, y 41..119
//  Front Panel Mods (15,860,970,140)-> x 10..650, y 119..138
// type 0=rotary 1=slider 2=button. Index = memory device.
struct DevXY { int index; int x, y; int type; };
static const DevXY kDevXY[] = {
    {0, 52, 132, 1},  {1, 124, 132, 1}, {2, 197, 132, 1},
    {3, 270, 132, 1},
    {4, 31, 17, 0},   {5, 63, 17, 0},   {6, 95, 17, 0},
    {7, 216, 18, 2},  {8, 234, 18, 2},  {9, 260, 18, 2},
    {10, 278, 18, 2}, {11, 304, 18, 2}, {12, 322, 18, 2},
    {13, 131, 17, 0}, {14, 162, 17, 0}, {15, 191, 18, 2},
    {16, 372, 17, 0}, {17, 491, 17, 0}, {18, 522, 17, 0},
    {19, 556, 17, 0}, {20, 587, 17, 0}, {21, 618, 17, 0},
    {22, 400, 17, 0}, {23, 432, 17, 0}, {24, 464, 17, 0},
    {25, 345, 18, 2}, {26, 60, 98, 0},  {27, 83, 86, 0},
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
        bjMouse(g_win, 2, cx, cy + (up ? -4 * i : 4 * i), 1);
    bjMouse(g_win, 1, cx, cy + (up ? -24 : 24), 1);
}
static void dragKnobXY(int cx, int cy, bool up)
{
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
static void panelOf(int index, int& panel, int& dev)
{
    if (index < 4) { panel = 4; dev = index; }
    else if (index < 26) { panel = 0; dev = index - 4; }
    else { panel = 3; dev = index - 26; }
}
static void setPanelDev(RoadrunnerProcessor& p, int index, float value)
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
static bool isSwitch(int i)
{
    return (i >= 7 && i <= 12) || i == 15 || i == 25;
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRoot = argc > 1 ? argv[1] : ".";
    RoadrunnerProcessor proc;
    g_proc = &proc;
    proc.setPlayConfigDetails(0, 2, kSr, kBlock);
    proc.prepareToPlay(kSr, kBlock);

    // --- Defaults = roadrunner0.mem -----------------------------
    {
        RoadrunnerVoice::Params d;
        bool ok = true;
        int badDev = -1;
        for (int i = 0; i < 28; ++i)
            if (std::abs(rawDev(proc, i) - d.d[(size_t) i]) > 0.001f)
            { ok = false; badDev = i; }
        std::snprintf(buf, sizeof(buf), "badDev=%d vol=%.3f decay=%.3f",
                      badDev, rawDev(proc, 3), rawDev(proc, 13));
        audit("defaults = roadrunner0.mem", ok, buf);
        auto x = renderNote(proc, 69, 1.6);
        auto xR = renderStereo(proc, 0.1, {}, 1);
        double r = rms(x, 0.05, 1.2);
        std::snprintf(buf, sizeof(buf), "rms=%.4f peak-ish pitch=%.1f",
                      r, measurePitch(x, 0.05, 0.5));
        audit("factory slot0 sounds (piano decay)", r > 0.005, buf);
        (void) xR;
        double idle = rms(render(proc, 0.5,
                          {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}}),
                          0.2, 0.5);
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
        std::printf("AUDIT SUMMARY %d/%d passed\n", checks - failures,
                    checks);
        return 1;
    }
    bjPump(g_win);
    {
        long before = fbChecksum();
        std::snprintf(buf, sizeof(buf), "fb checksum=%ld", before);
        audit("panel framebuffer painted", before != 0, buf);
    }
    // Sync panel to host params (editor does this on open).
    for (int i = 0; i < 28; ++i)
        setPanelDev(proc, i, rawDev(proc, i));

    // Shade starts on (Configure panelSwitch 0): red button
    // (Memory Panel index 12) reveals the Options panel.
    {
        long before = fbChecksum();
        clickXY(113, 111);
        long after = fbChecksum();
        std::snprintf(buf, sizeof(buf), "fb %ld -> %ld", before, after);
        audit("shade toggle (Options reveal)", before != after, buf);
    }

    // Mouse probe every device.
    for (const auto& dxy : kDevXY)
    {
        const float start = isSwitch(dxy.index) ? 0.0f : 0.2f;
        setPanelDev(proc, dxy.index, start);
        const float before = rawDev(proc, dxy.index);
        if (dxy.type == 2)
            clickXY(dxy.x, dxy.y);
        else if (dxy.type == 0)
            dragKnobXY(dxy.x, dxy.y, true);
        else
            dragXY(dxy.x, dxy.y, true);
        const float after = rawDev(proc, dxy.index);
        char name[64];
        std::snprintf(name, sizeof(name), "mouse probe d%d", dxy.index);
        std::snprintf(buf, sizeof(buf), "%.3f -> %.3f @(%d,%d)",
                      before, after, dxy.x, dxy.y);
        audit(name, std::abs(after - before) > 0.01f, buf);
    }

    // --- Memory Panel -------------------------------------------
    {
        // Load slot1 (Vibrato 0) then slot0 (Vibrato 0.0833).
        clickXY(49, 65); // Mem-1
        float v1 = rawDev(proc, 2);
        clickXY(33, 65); // Mem-0
        float v0 = rawDev(proc, 2);
        std::snprintf(buf, sizeof(buf), "vib slot1=%.3f slot0=%.3f", v1, v0);
        audit("memory panel load slot1/slot0",
              v1 < 0.01f && std::abs(v0 - 0.0833f) < 0.01f, buf);
        clickXY(34, 111); // midi down
        clickXY(34, 94);  // midi up
        audit("memory midi down/up buttons", true, "clicked, no crash");
    }
    {
        // Factory slots 0..5 via program change; slot3 == slot4.
        bool ok = true;
        float decay3 = 0, decay4 = 0, multi5 = 1;
        for (int s = 0; s < 6; ++s)
        {
            render(proc, 0.05,
                   {{0, juce::MidiMessage::programChange(1, s)}});
            if (s == 3) decay3 = rawDev(proc, 13);
            if (s == 4) decay4 = rawDev(proc, 13);
            if (s == 5) multi5 = rawDev(proc, 25);
            if (std::abs(rawDev(proc, 0) - 0.5f) > 0.01f) ok = false;
        }
        std::snprintf(buf, sizeof(buf),
                      "decay3=%.3f decay4=%.3f multi5=%.1f",
                      decay3, decay4, multi5);
        audit("memory factory slots 0-5 load",
              ok && decay3 == decay4 && multi5 < 0.5f, buf);
        // FRE: empty location 50 changes nothing.
        setDevRaw(proc, 3, 0.33f);
        render(proc, 0.05,
               {{0, juce::MidiMessage::programChange(1, 50)}});
        std::snprintf(buf, sizeof(buf), "volume after FRE=%.3f",
                      rawDev(proc, 3));
        audit("memory empty slot FRE",
              std::abs(rawDev(proc, 3) - 0.33f) < 0.01f, buf);
        // Save: select Mem-5 on panel, set distinctive volume,
        // double-click orange, change, recall via program change.
        clickXY(113, 65); // Mem-5 (loads factory slot5)
        setPanelDev(proc, 3, 0.33f);
        clickXY(113, 94); // orange save (double-click)
        clickXY(113, 94);
        setDevRaw(proc, 3, 0.9f);
        render(proc, 0.05,
               {{0, juce::MidiMessage::programChange(1, 5)}});
        std::snprintf(buf, sizeof(buf), "volume recalled=%.3f",
                      rawDev(proc, 3));
        audit("memory save(double-click)/recall slot5",
              std::abs(rawDev(proc, 3) - 0.33f) < 0.02f, buf);
        // Persistence through host state.
        juce::MemoryBlock state;
        proc.getStateInformation(state);
        RoadrunnerProcessor proc2;
        proc2.setStateInformation(state.getData(), (int) state.getSize());
        std::snprintf(buf, sizeof(buf), "vol2=%.3f state=%d bytes",
                      rawDev(proc2, 3), (int) state.getSize());
        audit("state persistence params",
              std::abs(rawDev(proc2, 3) - rawDev(proc, 3)) < 0.01f, buf);
        std::vector<float> slots((size_t) BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE);
        std::vector<unsigned char> occ((size_t) BJ_MEMORY_SLOTS);
        bjMemoryExport(slots.data(), occ.data());
        int occupied = 0;
        for (auto o : occ) occupied += o ? 1 : 0;
        std::snprintf(buf, sizeof(buf), "occupied slots=%d", occupied);
        audit("memory slots seeded+saved", occupied >= 6, buf);
    }

    // --- Panel keyboard (momentary in editor; latch here) -------
    {
        setupClean(proc);
        clickXY(200, 100); // white key area, transpose 36
        auto x = render(proc, 0.8, {});
        double r = rms(x, 0.05, 0.6);
        std::snprintf(buf, sizeof(buf), "key rms=%.4f pitch=%.1f", r,
                      measurePitch(x, 0.05, 0.5));
        audit("panel keyboard note on", r > 0.003, buf);
        clickXY(200, 100); // toggle off (Brighton latch)
        auto y = render(proc, 1.2, {});
        double r2 = rms(y, 0.9, 1.2);
        std::snprintf(buf, sizeof(buf), "after off rms=%.5f", r2);
        audit("panel keyboard note off", r2 < 0.002, buf);
    }

    // --- DSP per device -----------------------------------------
    auto noteRms = [&](int note, double a = 0.05, double b = 0.7) {
        return rms(renderNote(proc, note, 1.0), a, b);
    };
    auto notePitch = [&](int note) {
        return measurePitch(renderNote(proc, note, 1.0), 0.05, 0.6);
    };

    setupClean(proc);
    {
        auto x = renderNote(proc, 69, 1.0);
        auto xR = renderStereo(proc, 1.0,
                    {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 1);
        std::snprintf(buf, sizeof(buf), "rms=%.4f pitch=%.1f rmsR=%.4f",
                      rms(x, 0.05, 0.7), measurePitch(x, 0.05, 0.6),
                      rms(xR, 0.05, 0.7));
        audit("clean baseline A440 stereo",
              rms(x, 0.05, 0.7) > 0.003
                  && std::abs(measurePitch(x, 0.05, 0.6) - 440.0) < 15.0
                  && rms(xR, 0.05, 0.7) > 0.003, buf);
    }
    // d0 Tune +-1 semitone
    {
        setupClean(proc); setDevRaw(proc, 0, 1.0f);
        double hi = notePitch(69);
        setupClean(proc); setDevRaw(proc, 0, 0.0f);
        double lo = notePitch(69);
        std::snprintf(buf, sizeof(buf), "lo=%.1f hi=%.1f", lo, hi);
        audit("d0 Tune", hi > 455.0 && lo < 425.0, buf);
    }
    // d1 LFO Frequency + d2 Vibrato + d16 Tremelo
    {
        setupClean(proc); setDevRaw(proc, 2, 1.0f); setDevRaw(proc, 1, 0.8f);
        double spread = pitchSpread(renderNote(proc, 57, 1.6), 0.1, 1.5);
        setupClean(proc);
        double flat = pitchSpread(renderNote(proc, 57, 1.6), 0.1, 1.5);
        std::snprintf(buf, sizeof(buf), "vib spread=%.1f flat=%.1f",
                      spread, flat);
        audit("d2 Vibrato", spread > flat + 3.0, buf);

        setupClean(proc); setDevRaw(proc, 16, 1.0f);
        setDevRaw(proc, 1, 0.15f); setDevRaw(proc, 13, 0.9f);
        auto slow = renderNote(proc, 69, 2.0);
        setupClean(proc); setDevRaw(proc, 16, 1.0f);
        setDevRaw(proc, 1, 0.9f); setDevRaw(proc, 13, 0.9f);
        auto fast = renderNote(proc, 69, 2.0);
        double d = diffRms(slow, fast, 0.2, 1.8);
        double tremSpread = rmsSpread(fast, 0.2, 1.8);
        std::snprintf(buf, sizeof(buf),
                      "slow/fast diff=%.4f trem spread=%.4f", d, tremSpread);
        audit("d1 LFO Frequency + d16 Tremelo",
              d > 0.0002 && tremSpread > 0.002, buf);
    }
    // d3 Volume
    {
        setupClean(proc); setDevRaw(proc, 3, 0.25f);
        double q = noteRms(69);
        setupClean(proc);
        double full = noteRms(69);
        std::snprintf(buf, sizeof(buf), "quarter=%.4f full=%.4f", q, full);
        audit("d3 Volume", full > q * 2.5, buf);
    }
    // d4 Detune (osc1 Treble ramp x2)
    {
        setupClean(proc); setDevRaw(proc, 9, 0.0f); setDevRaw(proc, 11, 1.0f); setDevRaw(proc, 27, 1.0f);
        double centre = notePitch(69);
        setupClean(proc); setDevRaw(proc, 9, 0.0f); setDevRaw(proc, 11, 1.0f); setDevRaw(proc, 27, 1.0f);
        setDevRaw(proc, 4, 0.0f);
        double det = notePitch(69);
        std::snprintf(buf, sizeof(buf), "centre=%.1f detune0=%.1f",
                      centre, det);
        audit("d4 Detune", centre > 850.0 && det > centre * 1.2, buf);
    }
    // d5 PulseWidth + d6 PulseWidthMod (Mid square)
    {
        setupClean(proc); setDevRaw(proc, 9, 0.0f); setDevRaw(proc, 10, 1.0f);
        setDevRaw(proc, 5, 0.1f);
        auto narrow = renderNote(proc, 69, 1.0);
        setupClean(proc); setDevRaw(proc, 9, 0.0f); setDevRaw(proc, 10, 1.0f);
        setDevRaw(proc, 5, 0.9f);
        auto wide = renderNote(proc, 69, 1.0);
        std::snprintf(buf, sizeof(buf), "bright narrow=%.3f wide=%.3f diff=%.4f",
                      brightness(narrow, 0.05, 0.6),
                      brightness(wide, 0.05, 0.6),
                      diffRms(narrow, wide, 0.05, 0.6));
        audit("d5 PulseWidth",
              diffRms(narrow, wide, 0.05, 0.6) > 0.003, buf);

        setupClean(proc); setDevRaw(proc, 9, 0.0f); setDevRaw(proc, 10, 1.0f);
        setDevRaw(proc, 13, 0.9f);
        auto plain = renderNote(proc, 69, 1.6);
        setupClean(proc); setDevRaw(proc, 9, 0.0f); setDevRaw(proc, 10, 1.0f);
        setDevRaw(proc, 13, 0.9f); setDevRaw(proc, 6, 1.0f);
        setDevRaw(proc, 1, 0.7f);
        auto pwm = renderNote(proc, 69, 1.6);
        std::snprintf(buf, sizeof(buf), "pwm diff=%.4f",
                      diffRms(plain, pwm, 0.1, 1.4));
        audit("d6 PulseWidthMod",
              diffRms(plain, pwm, 0.1, 1.4) > 0.003, buf);
    }
    // Waveform pairs d7..d12
    {
        struct Pair { int a, b; const char* name; double pitch; };
        const Pair pairs[3] = {{7, 8, "d7/d8 Bass pair (osc2 x0.5)", 220},
                               {9, 10, "d9/d10 Mid pair (osc0 x1)", 440},
                               {11, 12, "d11/d12 Treble pair (osc1 x2)", 880}};
        for (const auto& pr : pairs)
        {
            double r[4];
            for (int combo = 0; combo < 4; ++combo)
            {
                setupClean(proc);
                setDevRaw(proc, 9, 0.0f);
                if (pr.a == 7) setDevRaw(proc, 26, 1.0f);
                if (pr.a == 11) setDevRaw(proc, 27, 1.0f);
                setDevRaw(proc, pr.a, (combo & 1) ? 1.0f : 0.0f);
                setDevRaw(proc, pr.b, (combo & 2) ? 1.0f : 0.0f);
                r[combo] = noteRms(69);
            }
            setupClean(proc); setDevRaw(proc, 9, 0.0f);
            if (pr.a == 7) setDevRaw(proc, 26, 1.0f);
            if (pr.a == 11) setDevRaw(proc, 27, 1.0f);
            setDevRaw(proc, pr.a, 1.0f);
            double pitch = notePitch(69);
            std::snprintf(buf, sizeof(buf),
                          "00=%.4f 10=%.4f 01=%.4f 11=%.4f pitch=%.0f",
                          r[0], r[1], r[2], r[3], pitch);
            bool ok = r[1] > 0.003 && r[2] > 0.003 && r[3] > 0.003
                      && std::abs(pitch - pr.pitch) < pr.pitch * 0.06;
            // Mid both-off = silence; Bass/Treble both-off = sine.
            if (pr.a == 9)
                ok = ok && r[0] < 0.001;
            else
                ok = ok && r[0] > 0.003;
            audit(pr.name, ok, buf);
        }
    }
    // d13 Decay / d14 Release
    {
        setupClean(proc); setDevRaw(proc, 13, 0.15f);
        auto fast = renderNote(proc, 69, 1.6);
        setupClean(proc); setDevRaw(proc, 13, 0.95f);
        auto slow = renderNote(proc, 69, 1.6);
        std::snprintf(buf, sizeof(buf), "late fast=%.5f slow=%.4f",
                      rms(fast, 1.0, 1.5), rms(slow, 1.0, 1.5));
        audit("d13 Decay (sustain 0 piano)",
              rms(slow, 1.0, 1.5) > rms(fast, 1.0, 1.5) * 3.0 + 0.002,
              buf);

        auto rel = [&](float v) {
            setupClean(proc); setDevRaw(proc, 13, 0.95f);
            setDevRaw(proc, 14, v);
            auto x = render(proc, 1.6,
                {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                 {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 69)}});
            return rms(x, 0.9, 1.4);
        };
        double shortR = rel(0.05f), longR = rel(0.9f);
        std::snprintf(buf, sizeof(buf), "short=%.5f long=%.4f",
                      shortR, longR);
        audit("d14 Release", longR > shortR * 3.0 + 0.002, buf);
    }
    // d15 TouchSense
    {
        setupClean(proc); setDevRaw(proc, 15, 1.0f);
        double lo = rms(renderNote(proc, 69, 1.0, 0.2f), 0.05, 0.7);
        setupClean(proc); setDevRaw(proc, 15, 1.0f);
        double hi = rms(renderNote(proc, 69, 1.0, 1.0f), 0.05, 0.7);
        setupClean(proc);
        double loOff = rms(renderNote(proc, 69, 1.0, 0.2f), 0.05, 0.7);
        std::snprintf(buf, sizeof(buf),
                      "touch lo=%.4f hi=%.4f notouch lo=%.4f",
                      lo, hi, loOff);
        audit("d15 TouchSense",
              hi > lo * 2.5 && loOff > lo * 2.5, buf);
    }
    // Chorus d17..d20 (Dimension SPEED/DEPTH/SCAN/GAIN)
    {
        auto chorus = [&](float speed, float depth, float scan,
                          float gain, int ch = 0) {
            setupClean(proc);
            setDevRaw(proc, 17, speed); setDevRaw(proc, 18, depth);
            setDevRaw(proc, 19, scan); setDevRaw(proc, 20, gain);
            setDevRaw(proc, 13, 0.9f);
            return renderStereo(proc, 1.6,
                {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, ch);
        };
        auto dry = chorus(0.02f, 0.5f, 0.0f, 0.0f);
        auto wet = chorus(0.02f, 0.5f, 0.0f, 0.8f);
        std::snprintf(buf, sizeof(buf), "gain diff=%.4f",
                      diffRms(dry, wet, 0.2, 1.4));
        audit("d20 ChorusSpeed (=Dimension GAIN)",
              diffRms(dry, wet, 0.2, 1.4) > 0.003, buf);
        auto still = chorus(0.0f, 0.5f, 0.0f, 0.8f);
        auto moving = chorus(0.05f, 0.5f, 0.0f, 0.8f);
        std::snprintf(buf, sizeof(buf), "speed diff=%.4f",
                      diffRms(still, moving, 0.2, 1.4));
        audit("d17 Choris Wet (=Dimension SPEED)",
              diffRms(still, moving, 0.2, 1.4) > 0.003, buf);
        auto shallow = chorus(0.02f, 0.0f, 0.0f, 0.8f);
        auto deep = chorus(0.02f, 0.8f, 0.0f, 0.8f);
        std::snprintf(buf, sizeof(buf), "depth diff=%.4f",
                      diffRms(shallow, deep, 0.2, 1.4));
        audit("d18 ChorusD1 (=Dimension DEPTH)",
              diffRms(shallow, deep, 0.2, 1.4) > 0.003, buf);
        std::vector<float> scanL, scanR, noScanL, noScanR;
        setupClean(proc);
        setDevRaw(proc, 17, 0.02f); setDevRaw(proc, 18, 0.5f);
        setDevRaw(proc, 19, 1.0f); setDevRaw(proc, 20, 0.8f);
        setDevRaw(proc, 13, 0.9f);
        renderBoth(proc, 1.6,
                   {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}},
                   scanL, scanR);
        setupClean(proc);
        setDevRaw(proc, 17, 0.02f); setDevRaw(proc, 18, 0.5f);
        setDevRaw(proc, 19, 0.0f); setDevRaw(proc, 20, 0.8f);
        setDevRaw(proc, 13, 0.9f);
        renderBoth(proc, 1.6,
                   {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}},
                   noScanL, noScanR);
        std::snprintf(buf, sizeof(buf), "stereo diff scan=%.4f noscan=%.6f",
                      diffRms(scanL, scanR, 0.2, 1.4),
                      diffRms(noScanL, noScanR, 0.2, 1.4));
        audit("d19 ChorusD2 (=Dimension SCAN stereo)",
              diffRms(scanL, scanR, 0.2, 1.4) > 0.002
                  && diffRms(noScanL, noScanR, 0.2, 1.4) < 0.0001, buf);
    }
    // Reverb d21..d24 (DELAY / inert / CROSSOVER / WET)
    {
        auto verb = [&](float delay, float cross, float feed, float wet) {
            setupClean(proc);
            setDevRaw(proc, 21, delay); setDevRaw(proc, 22, cross);
            setDevRaw(proc, 23, feed); setDevRaw(proc, 24, wet);
            setDevRaw(proc, 13, 0.4f); setDevRaw(proc, 14, 0.05f);
            return render(proc, 2.2,
                {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                 {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        };
        auto dry = verb(0.5f, 0.5f, 0.5f, 0.0f);
        auto wet = verb(0.5f, 0.5f, 0.5f, 1.0f);
        std::snprintf(buf, sizeof(buf), "tail dry=%.5f wet=%.5f",
                      rms(dry, 1.2, 2.0), rms(wet, 1.2, 2.0));
        audit("d24 Reverg Length (=reverb WET)",
              rms(wet, 1.2, 2.0) > rms(dry, 1.2, 2.0) + 0.0001, buf);
        auto shortD = verb(0.05f, 0.5f, 0.5f, 1.0f);
        auto longD = verb(0.9f, 0.5f, 0.5f, 1.0f);
        std::snprintf(buf, sizeof(buf), "delay diff=%.5f",
                      diffRms(shortD, longD, 0.5, 2.0));
        audit("d21 Reberb Wet (=reverb DELAY)",
              diffRms(shortD, longD, 0.5, 2.0) > 0.001, buf);
        auto verbFresh = [&](float cross) {
            RoadrunnerProcessor fp;
            fp.setPlayConfigDetails(0, 2, kSr, kBlock);
            fp.prepareToPlay(kSr, kBlock);
            setupClean(fp);
            setDevRaw(fp, 21, 0.5f); setDevRaw(fp, 22, cross);
            setDevRaw(fp, 23, 0.5f); setDevRaw(fp, 24, 1.0f);
            setDevRaw(fp, 13, 0.4f); setDevRaw(fp, 14, 0.05f);
            return render(fp, 2.2,
                {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                 {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        };
        auto cross0 = verbFresh(0.0f);
        auto cross1 = verbFresh(1.0f);
        std::snprintf(buf, sizeof(buf), "cross diff=%.6f (Bristol MidiNull)",
                      diffRms(cross0, cross1, 0.0, 2.0));
        audit("d22 Reverb Cross inert (Bristol bug)",
              diffRms(cross0, cross1, 0.0, 2.0) < 1e-6, buf);
        auto feed0 = verb(0.5f, 0.5f, 0.0f, 1.0f);
        auto feed1 = verb(0.5f, 0.5f, 1.0f, 1.0f);
        std::snprintf(buf, sizeof(buf), "crossover diff=%.5f",
                      diffRms(feed0, feed1, 0.5, 2.0));
        audit("d23 Reverb Feed (=reverb CROSSOVER)",
              diffRms(feed0, feed1, 0.5, 2.0) > 0.0005, buf);
    }
    // d25 LFO Multi
    {
        auto multi = [&](float v) {
            setupClean(proc);
            setDevRaw(proc, 16, 1.0f); setDevRaw(proc, 1, 0.5f);
            setDevRaw(proc, 13, 0.95f); setDevRaw(proc, 25, v);
            return render(proc, 2.0,
                {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                 {(int) (0.7 * kSr),
                  juce::MidiMessage::noteOn(1, 76, 0.9f)}});
        };
        auto single = multi(0.0f);
        auto per = multi(1.0f);
        std::snprintf(buf, sizeof(buf),
                      "single/multi diff=%.4f spread=%.4f",
                      diffRms(single, per, 0.8, 1.9),
                      rmsSpread(per, 0.8, 1.9));
        audit("d25 LFO Multi",
              diffRms(single, per, 0.8, 1.9) > 0.002
                  && rmsSpread(per, 0.8, 1.9) > 0.002, buf);
    }
    // d26 Bass / d27 Treble gains
    {
        setupClean(proc); setDevRaw(proc, 9, 0.0f); setDevRaw(proc, 7, 1.0f);
        setDevRaw(proc, 26, 0.0f);
        double bass0 = noteRms(69);
        setupClean(proc); setDevRaw(proc, 9, 0.0f); setDevRaw(proc, 7, 1.0f);
        setDevRaw(proc, 26, 1.0f);
        double bass1 = noteRms(69);
        std::snprintf(buf, sizeof(buf), "bass gain0=%.5f gain1=%.4f",
                      bass0, bass1);
        audit("d26 Bass (osc2 gain)", bass1 > 0.01 && bass0 < 0.001, buf);
        setupClean(proc); setDevRaw(proc, 9, 0.0f); setDevRaw(proc, 11, 1.0f);
        setDevRaw(proc, 27, 0.0f);
        double treb0 = noteRms(69);
        setupClean(proc); setDevRaw(proc, 9, 0.0f); setDevRaw(proc, 11, 1.0f);
        setDevRaw(proc, 27, 1.0f);
        double treb1 = noteRms(69);
        std::snprintf(buf, sizeof(buf), "treble gain0=%.5f gain1=%.4f",
                      treb0, treb1);
        audit("d27 Treble (osc1 gain)", treb1 > 0.01 && treb0 < 0.001, buf);
    }

    // --- Polyphony / pedal / panic / bend -----------------------
    {
        setupClean(proc);
        std::vector<Event> chord;
        for (int n : {48, 52, 55, 60, 64, 67, 72, 76, 79, 84})
            chord.push_back({0, juce::MidiMessage::noteOn(1, n, 0.9f)});
        auto x = render(proc, 1.2, chord);
        double g48 = goertzel(x, 130.8, 0.05, 0.6);
        double g84 = goertzel(x, 1046.5, 0.05, 0.6);
        std::snprintf(buf, sizeof(buf), "chord rms=%.4f g48=%.4f g84=%.4f",
                      rms(x, 0.05, 0.7), g48, g84);
        audit("polyphony 10-note chord",
              rms(x, 0.05, 0.7) > 0.01 && g48 > 0.001 && g84 > 0.001,
              buf);
    }
    {
        setupClean(proc); setDevRaw(proc, 13, 0.95f);
        setDevRaw(proc, 14, 0.05f);
        auto x = render(proc, 1.8,
            {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 69)},
             {(int) (1.0 * kSr),
              juce::MidiMessage::controllerEvent(1, 64, 0)}});
        std::snprintf(buf, sizeof(buf), "pedal held=%.4f after=%.5f",
                      rms(x, 0.7, 0.95), rms(x, 1.4, 1.7));
        audit("sustain pedal",
              rms(x, 0.7, 0.95) > 0.005 && rms(x, 1.4, 1.7) < 0.002,
              buf);
    }
    {
        setupClean(proc); setDevRaw(proc, 13, 0.95f);
        auto x = render(proc, 1.4,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr),
              juce::MidiMessage::controllerEvent(1, 123, 0)}});
        auto y = render(proc, 1.4,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr),
              juce::MidiMessage::controllerEvent(1, 120, 0)}});
        std::snprintf(buf, sizeof(buf), "cc123 tail=%.5f cc120 tail=%.6f",
                      rms(x, 1.1, 1.35), rms(y, 0.6, 1.35));
        audit("CC123/CC120", rms(y, 0.6, 1.35) < 0.001, buf);
        setupClean(proc); setDevRaw(proc, 13, 0.95f);
        renderNote(proc, 69, 0.4);
        proc.requestPanic();
        auto z = render(proc, 0.6, {});
        std::snprintf(buf, sizeof(buf), "panic rms=%.6f", rms(z, 0.1, 0.6));
        audit("panic (editor close)", rms(z, 0.1, 0.6) < 0.001, buf);
    }
    {
        setupClean(proc);
        auto x = render(proc, 1.2,
            {{0, juce::MidiMessage::pitchWheel(1, 16383)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double bent = measurePitch(x, 0.05, 0.6);
        std::snprintf(buf, sizeof(buf), "bent pitch=%.1f", bent);
        audit("pitch wheel +2st", bent > 480.0 && bent < 510.0, buf);
        // Pitch kept through release.
        setupClean(proc); setDevRaw(proc, 13, 0.95f);
        setDevRaw(proc, 14, 0.8f);
        auto y = render(proc, 1.6,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        double relPitch = measurePitch(y, 0.5, 1.0);
        std::snprintf(buf, sizeof(buf), "release pitch=%.1f rms=%.4f",
                      relPitch, rms(y, 0.5, 1.0));
        audit("pitch through release",
              std::abs(relPitch - 440.0) < 20.0 && rms(y, 0.5, 1.0) > 0.003,
              buf);
    }

    std::printf("AUDIT SUMMARY %d/%d passed\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
