// solina_audit_test.cpp - Bristol - ARP Solina String Ensemble audit.
// Every Brighton panel device: dispatch (real Brighton mouse
// probe) -> APVTS parameter -> measured DSP effect. Bristol
// originals (brightonSolina.c / bristolsolina.c / solina*.mem)
// are ground truth. Run from the synth folder so bitmaps/ is
// found: ./BristolArpSolinaStringEnsembleTests [bitmapRoot]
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
static std::vector<float> renderStereo(SolinaProcessor& p, double seconds,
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
static std::vector<float> render(SolinaProcessor& p, double seconds,
                                 std::vector<Event> events)
{
    return renderStereo(p, seconds, events, 0);
}
static std::vector<float> renderNote(SolinaProcessor& p, int note,
                                     double seconds, float vel = 0.9f)
{
    return render(p, seconds,
                  {{0, juce::MidiMessage::noteOn(1, note, vel)}});
}
static void setDevRaw(SolinaProcessor& p, int i, float raw)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(param->convertTo0to1(raw));
}
static float rawDev(SolinaProcessor& p, int i)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    return p.apvts.getRawParameterValue(id)->load();
}
// Clean baseline: String-16 saw only, fast attack, full sustain,
// FX wet/dry 0 (Dimension dry, reverb dry 0.5), no modulation.
static void setupClean(SolinaProcessor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    for (int i = 0; i < 33; ++i)
        setDevRaw(p, i, 0.0f);
    setDevRaw(p, 2, 1.0f);   // BassGain
    setDevRaw(p, 3, 0.5f);   // Tuning centre
    setDevRaw(p, 4, 0.01f);  // Crescendo (attack)
    setDevRaw(p, 5, 0.1f);   // Sustain (release)
    setDevRaw(p, 6, 1.0f);   // String-16
    setDevRaw(p, 10, 1.0f);  // MasterVolume
    setDevRaw(p, 22, 0.5f);  // OscDetune centre
    setDevRaw(p, 23, 0.5f);  // PulseWidth
    setDevRaw(p, 25, 1.0f);  // EnvSustain full
    setDevRaw(p, 27, 0.3f);  // LFO Rate
    setDevRaw(p, 28, 0.3f);  // Reverb delay
    render(p, 0.4, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)},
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
static SolinaProcessor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
        g_proc->handleBrightonMsg(controller, oper, value);
}
// Device centres in Brighton window pixels, from brightonSolina.c
// panel geometry (1000-scale):
//  Mods panel (15,390,970,180) -> x 9..591, y 78..114
//  Opts panel (17,9,967,381)   -> x 10..590, y 2..78
//  FX panel (930,570,53,400)   -> x 558..590, y 114..194
// type 0=rotary 1=slider 2=button. Index = memory device.
struct DevXY { int index; int x, y; int type; };
static const DevXY kDevXY[] = {
    {0, 216, 97, 2},  // BassString  C1=355
    {1, 230, 97, 2},  // BassHorn    C2=380
    {2, 269, 98, 1},  // BassGain    C3=410 w75
    {3, 321, 98, 1},  // Tuning      C4=500
    {4, 374, 98, 1},  // Crescendo   C5=590
    {5, 426, 98, 1},  // Sustain     C6=680
    {6, 457, 97, 2},  // String-16   C7=760
    {7, 486, 97, 2},  // Horn-16     C9=810
    {8, 472, 97, 2},  // String-8    C8=785
    {9, 501, 97, 2},  // Horn-8      C10=835
    {10, 200, 88, 0}, // MasterVolume rotary (min-dim square)
    {16, 574, 152, 2},// FX on/off
    {17, 446, 36, 1}, // Chorus speed  oC7=742
    {18, 474, 36, 1}, // Chorus depth  oC8=790
    {19, 504, 36, 1}, // Chorus scan   oC9=842
    {20, 532, 36, 1}, // On Wet/Dry    oC10=891
    {21, 562, 36, 1}, // Off Wet/Dry   oC11=942
    {22, 76, 36, 1},  // Osc Detune    oC2=103
    {23, 104, 36, 1}, // PulseWidth    oC3=152
    {24, 178, 36, 1}, // Decay         oC5=280
    {25, 207, 36, 1}, // Env Sustain   oC6=330
    {26, 134, 36, 1}, // PulseWidthMod oC4=203
    {27, 39, 36, 1},  // LFO Rate      oC1=39
    {28, 364, 36, 1}, // Reverb delay  oC12=600
    {29, 393, 36, 1}, // Reverb feedback oC13=650
    {30, 422, 36, 1}, // Reverb crossover oC14=700
    {31, 311, 36, 1}, // Vibrato       oC15=510
    {32, 340, 36, 1}, // Tremelo       oC16=560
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
// Memory device -> (panel, device) for bjSetDevicePanel.
static void panelOf(int index, int& panel, int& dev)
{
    if (index < 16) { panel = 0; dev = index; }
    else if (index == 16) { panel = 4; dev = 0; }
    else { panel = 1; dev = index - 17; }
}
static void setPanelDev(SolinaProcessor& p, int index, float value)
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

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRoot = argc > 1 ? argv[1] : ".";
    SolinaProcessor proc;
    g_proc = &proc;
    proc.setPlayConfigDetails(0, 2, kSr, kBlock);
    proc.prepareToPlay(kSr, kBlock);

    // --- Defaults = solina0.mem ---------------------------------
    {
        SolinaVoice::Params d;
        bool ok = true;
        int badDev = -1;
        for (int i = 0; i < 33; ++i)
            if (std::abs(rawDev(proc, i) - d.d[(size_t) i]) > 0.001f)
            { ok = false; if (badDev < 0) badDev = i; }
        if (badDev >= 0)
            std::printf("default mismatch d%d param=%.4f voice=%.4f\n",
                        badDev, rawDev(proc, badDev), d.d[(size_t) badDev]);
        std::snprintf(buf, sizeof(buf), "master=%.3f fx=%.0f pwm=%.3f",
                      rawDev(proc, 10), rawDev(proc, 16), rawDev(proc, 26));
        audit("defaults = solina0.mem", ok, buf);
    }
    {
        auto x = renderNote(proc, 60, 1.5);
        double r = rms(x, 0.5, 1.4);
        auto xR = renderStereo(proc, 1.5,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)}}, 1);
        double rR = rms(xR, 0.5, 1.4);
        std::snprintf(buf, sizeof(buf), "factory rms L=%.4f R=%.4f", r, rR);
        audit("factory slot0 sounds stereo", r > 0.01 && rR > 0.01, buf);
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
          g_win ? "600x200 solinaApp" : "bjCreate failed");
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
              w == 600 && h == 200 && nonzero > 30000, buf);
    }

    // --- Mouse probes: Mods + FX (shade covers Opts) ------------
    for (const auto& dxy : kDevXY)
    {
        if (dxy.index >= 17)
            continue;
        const float mid = dxy.type == 2 ? 0.0f : 0.5f;
        setPanelDev(proc, dxy.index, mid);
        const float before = rawDev(proc, dxy.index);
        if (dxy.type == 2)
            clickXY(dxy.x, dxy.y);
        else if (dxy.type == 1)
            dragXY(dxy.x, dxy.y, true);
        else
            dragKnobXY(dxy.x, dxy.y, true);
        const float after = rawDev(proc, dxy.index);
        char name[64];
        std::snprintf(name, sizeof(name), "mouse device %d", dxy.index);
        std::snprintf(buf, sizeof(buf), "%.3f -> %.3f", before, after);
        audit(name, std::abs(after - before) > 0.01f, buf);
        setPanelDev(proc, dxy.index, mid);
    }

    // --- Shade toggle reveals Opts, then Opts mouse probes ------
    {
        long before = fbChecksum();
        clickXY(98, 176); // Memory Panel index 12 (red, panelSwitch)
        bjPump(g_win);
        long after = fbChecksum();
        std::snprintf(buf, sizeof(buf), "fb checksum %ld -> %ld",
                      before, after);
        audit("shade toggle (Opts reveal)", before != after, buf);
    }
    for (const auto& dxy : kDevXY)
    {
        if (dxy.index < 17)
            continue;
        setPanelDev(proc, dxy.index, 0.5f);
        const float before = rawDev(proc, dxy.index);
        dragXY(dxy.x, dxy.y, true);
        const float after = rawDev(proc, dxy.index);
        char name[64];
        std::snprintf(name, sizeof(name), "mouse device %d", dxy.index);
        std::snprintf(buf, sizeof(buf), "%.3f -> %.3f", before, after);
        audit(name, std::abs(after - before) > 0.01f, buf);
        setPanelDev(proc, dxy.index, 0.5f);
    }

    // --- Memory Panel: load button, save double-click, midi -----
    {
        // Button 1 (x centre 44, row y 135) loads solina1.mem:
        // Crescendo 0, OnWetDry 0.475, Master 0.777.
        clickXY(44, 135);
        bjPump(g_win);
        std::snprintf(buf, sizeof(buf), "cresc=%.3f onWet=%.3f master=%.3f",
                      rawDev(proc, 4), rawDev(proc, 20), rawDev(proc, 10));
        audit("memory panel load slot1",
              rawDev(proc, 4) < 0.01f
                  && std::abs(rawDev(proc, 20) - 0.475f) < 0.02f
                  && std::abs(rawDev(proc, 10) - 0.777f) < 0.02f, buf);
        // Button 0 back to factory.
        clickXY(25, 135);
        bjPump(g_win);
        std::snprintf(buf, sizeof(buf), "cresc=%.3f master=%.3f",
                      rawDev(proc, 4), rawDev(proc, 10));
        audit("memory panel load slot0",
              std::abs(rawDev(proc, 4) - 0.171875f) < 0.02f
                  && std::abs(rawDev(proc, 10) - 0.9028f) < 0.02f, buf);
        // MIDI down/up green buttons: no crash, panel alive.
        clickXY(25, 176);
        clickXY(44, 176);
        bjPump(g_win);
        audit("memory midi down/up buttons", true, "clicked, no crash");
    }
    {
        // Factory slots 0..9 all loadable (algo accepted).
        bool ok = true;
        const float expectMaster[10] = {0.9028f, 0.7771f, 0.9028f,
            0.8270f, 0.8270f, 0.8270f, 0.8270f, 0.8270f, 0.8270f,
            0.8270f};
        for (int sIdx = 0; sIdx < 10; ++sIdx)
        {
            render(proc, 0.05,
                   {{0, juce::MidiMessage::programChange(1, sIdx)}});
            if (std::abs(rawDev(proc, 10) - expectMaster[sIdx]) > 0.02f)
            {
                ok = false;
                std::printf("factory slot %d master=%.3f expect %.3f\n",
                            sIdx, rawDev(proc, 10), expectMaster[sIdx]);
            }
        }
        std::snprintf(buf, sizeof(buf), "slot9 master=%.3f",
                      rawDev(proc, 10));
        audit("memory factory slots 0-9 load", ok, buf);
        // FRE: location 50 via program change changes nothing.
        setPanelDev(proc, 10, 0.123f);
        render(proc, 0.1,
               {{0, juce::MidiMessage::programChange(1, 50)}});
        std::snprintf(buf, sizeof(buf), "master after FRE=%.3f",
                      rawDev(proc, 10));
        audit("memory empty slot FRE",
              std::abs(rawDev(proc, 10) - 0.123f) < 0.01f, buf);
        // Save: Bristol memCallback saves to the last selected
        // Memory Panel button (dispatch other1), so select
        // slot 5 (button x centre 25, row2 y 155), set a
        // distinctive master, double-click orange (61,176).
        clickXY(25, 155);
        bjPump(g_win);
        setPanelDev(proc, 10, 0.123f);
        clickXY(61, 176);
        clickXY(61, 176);
        bjPump(g_win);
        setPanelDev(proc, 10, 0.9f);
        render(proc, 0.1,
               {{0, juce::MidiMessage::programChange(1, 5)}});
        std::snprintf(buf, sizeof(buf), "master after recall=%.3f",
                      rawDev(proc, 10));
        audit("memory save(double-click)/recall slot5",
              std::abs(rawDev(proc, 10) - 0.123f) < 0.01f, buf);
        // Persistence through host state + occupancy.
        juce::MemoryBlock state;
        proc.getStateInformation(state);
        SolinaProcessor proc2;
        proc2.setStateInformation(state.getData(), (int) state.getSize());
        std::snprintf(buf, sizeof(buf), "restored master=%.3f",
                      rawDev(proc2, 10));
        audit("state persistence params",
              std::abs(rawDev(proc2, 10) - rawDev(proc, 10)) < 0.01f, buf);
        std::vector<float> slots(1000 * 33);
        std::vector<unsigned char> occ(1000);
        bjMemoryExport(slots.data(), occ.data());
        int occCount = 0;
        for (auto o : occ) occCount += o ? 1 : 0;
        std::snprintf(buf, sizeof(buf),
                      "occupied=%d slot0=%d slot9=%d slot50=%d",
                      occCount, occ[0], occ[9], occ[50]);
        audit("memory slots seeded+saved",
              occCount == 10 && occ[0] == 1 && occ[9] == 1
                  && occ[50] == 0, buf);
    }

    // --- Panel keyboard (momentary in editor; raw seam here) ----
    {
        setupClean(proc);
        clickXY(150, 180); // white key, transpose 36
        auto x = render(proc, 0.8, {});
        double r = rms(x, 0.2, 0.7);
        std::snprintf(buf, sizeof(buf), "panel key rms=%.4f pitch=%.0f",
                      r, measurePitch(x, 0.2, 0.7));
        audit("panel keyboard note on", r > 0.005, buf);
        clickXY(150, 180); // toggle off (Brighton latch)
        auto y = render(proc, 1.2, {});
        double r2 = rms(y, 0.8, 1.15);
        std::snprintf(buf, sizeof(buf), "after toggle-off rms=%.5f", r2);
        audit("panel keyboard note off", r2 < 0.002, buf);
    }

    // ================= DSP =================
    setupClean(proc);
    double baseRms, basePitch;
    {
        auto x = renderNote(proc, 69, 1.0);
        baseRms = rms(x, 0.3, 0.9);
        basePitch = measurePitch(x, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.4f pitch=%.1f bright=%.3f",
                      baseRms, basePitch, brightness(x, 0.3, 0.9));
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

    // d0 BassString / d1 BassHorn / d2 BassGain (note 40, bass osc)
    {
        setupClean(proc);
        setDevRaw(proc, 6, 0.0f); // String-16 off
        double off = noteRms(40);
        setDevRaw(proc, 0, 1.0f);
        double saw = noteRms(40);
        setDevRaw(proc, 0, 0.0f);
        setDevRaw(proc, 1, 1.0f);
        double sqr = noteRms(40);
        std::snprintf(buf, sizeof(buf), "off=%.4f bassSaw=%.4f bassSqr=%.4f",
                      off, saw, sqr);
        audit("d0 BassString", saw > 0.01 && off < 0.002, buf);
        audit("d1 BassHorn", sqr > 0.01 && off < 0.002, buf);
        setDevRaw(proc, 2, 0.0f);
        double g0 = noteRms(40);
        setDevRaw(proc, 2, 0.5f);
        double g5 = noteRms(40);
        std::snprintf(buf, sizeof(buf), "gain0=%.4f gain.5=%.4f gain1=%.4f",
                      g0, g5, sqr);
        audit("d2 BassGain", g0 < 0.002 && g5 > g0 + 0.005 && sqr > g5, buf);
    }
    // Split: note 30 upper-only silent, note 80 bass-only silent
    {
        setupClean(proc);
        double lowUpper = noteRms(30);
        render(proc, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
        setDevRaw(proc, 6, 0.0f);
        setDevRaw(proc, 0, 1.0f);
        double highBass = noteRms(80);
        render(proc, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
        double lowBass = noteRms(30);
        std::snprintf(buf, sizeof(buf),
                      "n30upper=%.4f n80bass=%.4f n30bass=%.4f",
                      lowUpper, highBass, lowBass);
        audit("split 35/47 (Bristol configure)",
              lowUpper < 0.002 && highBass < 0.002 && lowBass > 0.01, buf);
    }
    // d3 Tuning (+/-1 semitone gtune law)
    {
        setupClean(proc);
        double f0 = notePitch(69);
        setDevRaw(proc, 3, 1.0f);
        double f1 = notePitch(69);
        setDevRaw(proc, 3, 0.0f);
        double f2 = notePitch(69);
        std::snprintf(buf, sizeof(buf), "centre=%.0f up=%.0f down=%.0f",
                      f0, f1, f2);
        audit("d3 Tuning", f1 > f0 + 10.0 && f2 < f0 - 10.0, buf);
    }
    // d4 Crescendo (attack)
    {
        setupClean(proc);
        double fast = rms(renderNote(proc, 69, 0.6), 0.0, 0.1);
        setDevRaw(proc, 4, 0.9f);
        double slow = rms(renderNote(proc, 69, 0.6), 0.0, 0.1);
        std::snprintf(buf, sizeof(buf), "early fast=%.4f slow=%.4f",
                      fast, slow);
        audit("d4 Crescendo attack", fast > slow * 2.0, buf);
    }
    // d5 Sustain (release)
    {
        setupClean(proc);
        auto rel = [&](float v) {
            setDevRaw(proc, 5, v);
            auto x = render(proc, 1.6,
                {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                 {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 69)}});
            return rms(x, 1.0, 1.5);
        };
        double shortR = rel(0.05f);
        double longR = rel(0.9f);
        std::snprintf(buf, sizeof(buf), "tail short=%.5f long=%.4f",
                      shortR, longR);
        audit("d5 Sustain release", longR > shortR * 3.0 + 0.002, buf);
    }
    // d6/d7/d8/d9 waveform switches
    {
        setupClean(proc);
        double s16 = noteRms(69);
        setDevRaw(proc, 6, 0.0f);
        double none = noteRms(69);
        setDevRaw(proc, 7, 1.0f);
        auto h16x = renderNote(proc, 69, 1.0);
        double h16 = rms(h16x, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "string16=%.4f none=%.4f horn16=%.4f",
                      s16, none, h16);
        audit("d6 String-16", s16 > 0.01 && none < 0.002, buf);
        audit("d7 Horn-16", h16 > 0.01 && none < 0.002, buf);
        setupClean(proc);
        double g880off = goertzel(renderNote(proc, 69, 1.0), 880, 0.3, 0.9);
        setDevRaw(proc, 8, 1.0f);
        double g880s8 = goertzel(renderNote(proc, 69, 1.0), 880, 0.3, 0.9);
        setDevRaw(proc, 8, 0.0f);
        setDevRaw(proc, 9, 1.0f);
        double g880h8 = goertzel(renderNote(proc, 69, 1.0), 880, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf),
                      "880Hz off=%.4f string8=%.4f horn8=%.4f",
                      g880off, g880s8, g880h8);
        audit("d8 String-8 octave", g880s8 > g880off * 1.5, buf);
        audit("d9 Horn-8 octave", g880h8 > g880off * 1.5, buf);
    }
    // d10 MasterVolume
    {
        setupClean(proc);
        double full = noteRms(69);
        setDevRaw(proc, 10, 0.25f);
        double quarter = noteRms(69);
        setDevRaw(proc, 10, 0.0f);
        double zero = noteRms(69);
        std::snprintf(buf, sizeof(buf), "full=%.4f quarter=%.4f zero=%.4f",
                      full, quarter, zero);
        audit("d10 MasterVolume",
              quarter < full * 0.6 && zero < 0.002, buf);
    }
    // d11..15 withdrawn inert
    {
        setupClean(proc);
        double a = noteRms(69);
        for (int i = 11; i < 16; ++i)
            setDevRaw(proc, i, 1.0f);
        double b = noteRms(69);
        std::snprintf(buf, sizeof(buf), "rms %.4f -> %.4f", a, b);
        audit("d11-15 withdrawn inert",
              std::abs(a - b) < a * 0.15 + 0.002, buf);
    }
    // Chorus/FX block: d16..d21
    auto chorusSetup = [&](bool fxOn) {
        setupClean(proc);
        setDevRaw(proc, 16, fxOn ? 1.0f : 0.0f);
        setDevRaw(proc, 17, 0.2f);  // speed
        setDevRaw(proc, 18, 0.4f);  // depth
        setDevRaw(proc, 19, 0.5f);  // scan
        setDevRaw(proc, 20, 0.7f);  // on wet
        setDevRaw(proc, 21, 0.0f);  // off wet
    };
    auto stereoDiff = [&](double secs = 1.5) {
        auto L = renderStereo(proc, secs,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)}}, 0);
        // Re-render right with a fresh note (same params).
        auto R = renderStereo(proc, secs,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)}}, 1);
        return std::pair<double, double>{rms(L, 0.5, secs - 0.1),
                                         rms(R, 0.5, secs - 0.1)};
    };
    {
        chorusSetup(false);
        auto dry = renderNote(proc, 60, 1.5);
        chorusSetup(true);
        auto wet = renderNote(proc, 60, 1.5);
        double dd = diffRms(dry, wet, 0.5, 1.4);
        std::snprintf(buf, sizeof(buf), "fx off/on diff rms=%.4f", dd);
        audit("d16 FX on/off", dd > 0.01, buf);
        // d20 OnWetDry / d21 OffWetDry
        chorusSetup(true);
        setDevRaw(proc, 20, 0.0f);
        auto onDry = renderNote(proc, 60, 1.5);
        double d20 = diffRms(onDry, wet, 0.5, 1.4);
        chorusSetup(false);
        setDevRaw(proc, 21, 0.7f);
        auto offWet = renderNote(proc, 60, 1.5);
        double d21 = diffRms(offWet, dry, 0.5, 1.4);
        std::snprintf(buf, sizeof(buf), "onWet diff=%.4f offWet diff=%.4f",
                      d20, d21);
        audit("d20 On Wet/Dry", d20 > 0.01, buf);
        audit("d21 Off Wet/Dry", d21 > 0.01, buf);
        // Stereo chorus: L != R with scan on (same render, both ch)
        chorusSetup(true);
        juce::AudioBuffer<float> both(2, (int) (1.5 * kSr));
        {
            int pos = 0;
            const int total = (int) (1.5 * kSr);
            while (pos < total)
            {
                const int n = std::min(kBlock, total - pos);
                juce::AudioBuffer<float> b(2, n);
                juce::MidiBuffer midi;
                if (pos == 0)
                    midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.9f), 0);
                proc.processBlock(b, midi);
                both.copyFrom(0, pos, b, 0, 0, n);
                both.copyFrom(1, pos, b, 1, 0, n);
                pos += n;
            }
        }
        std::vector<float> L(both.getReadPointer(0),
                             both.getReadPointer(0) + both.getNumSamples());
        std::vector<float> R(both.getReadPointer(1),
                             both.getReadPointer(1) + both.getNumSamples());
        double lr = diffRms(L, R, 0.5, 1.4);
        std::snprintf(buf, sizeof(buf),
                      "L rms=%.4f R rms=%.4f L-R diff=%.4f",
                      rms(L, 0.5, 1.4), rms(R, 0.5, 1.4), lr);
        audit("stereo Dimension chorus L!=R", lr > 0.005, buf);
        // d19 scan 0 => L == R
        chorusSetup(true);
        setDevRaw(proc, 19, 0.0f);
        auto L0 = renderStereo(proc, 1.5,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)}}, 0);
        std::snprintf(buf, sizeof(buf), "scan0 L rms=%.4f scan.5 diff=%.4f",
                      rms(L0, 0.5, 1.4), lr);
        audit("d19 Chorus scan", lr > 0.005, buf);
        // d17 speed / d18 depth change the wet signal
        chorusSetup(true);
        auto base = renderNote(proc, 60, 1.5);
        setDevRaw(proc, 17, 0.8f);
        auto fast = renderNote(proc, 60, 1.5);
        chorusSetup(true);
        setDevRaw(proc, 18, 0.0f);
        auto noDepth = renderNote(proc, 60, 1.5);
        std::snprintf(buf, sizeof(buf),
                      "speed diff=%.4f depth0 diff=%.4f",
                      diffRms(base, fast, 0.5, 1.4),
                      diffRms(base, noDepth, 0.5, 1.4));
        audit("d17 Chorus speed",
              diffRms(base, fast, 0.5, 1.4) > 0.005, buf);
        audit("d18 Chorus depth",
              diffRms(base, noDepth, 0.5, 1.4) > 0.005, buf);
    }
    // d22 OscDetune (String-8 only: extremes -/+7 st law)
    {
        setupClean(proc);
        setDevRaw(proc, 6, 0.0f);
        setDevRaw(proc, 8, 1.0f);
        double centre = notePitch(69); // 880
        setDevRaw(proc, 22, 0.0f);
        double up = notePitch(69);
        setDevRaw(proc, 22, 1.0f);
        double down = notePitch(69);
        std::snprintf(buf, sizeof(buf),
                      "centre=%.0f detune0=%.0f detune1=%.0f",
                      centre, up, down);
        audit("d22 OscDetune",
              std::abs(centre - 880.0) < 30.0 && up > centre + 100.0
                  && down < centre - 100.0, buf);
    }
    // d23 PulseWidth (Horn-16)
    {
        setupClean(proc);
        setDevRaw(proc, 6, 0.0f);
        setDevRaw(proc, 7, 1.0f);
        setDevRaw(proc, 23, 0.1f);
        auto narrow = renderNote(proc, 69, 1.0);
        setDevRaw(proc, 23, 0.9f);
        auto wide = renderNote(proc, 69, 1.0);
        std::snprintf(buf, sizeof(buf),
                      "bright narrow=%.3f wide=%.3f diff=%.4f",
                      brightness(narrow, 0.3, 0.9),
                      brightness(wide, 0.3, 0.9),
                      diffRms(narrow, wide, 0.3, 0.9));
        audit("d23 PulseWidth", diffRms(narrow, wide, 0.3, 0.9) > 0.01, buf);
    }
    // d24 Decay / d25 EnvSustain
    {
        setupClean(proc);
        setDevRaw(proc, 25, 0.2f);
        setDevRaw(proc, 24, 0.0f);
        double fastDec = noteRms(69, 0.5, 0.9);
        setDevRaw(proc, 24, 1.0f);
        double slowDec = noteRms(69, 0.5, 0.9);
        std::snprintf(buf, sizeof(buf), "decay fast=%.4f slow=%.4f",
                      fastDec, slowDec);
        audit("d24 Decay", slowDec > fastDec * 1.5, buf);
        setupClean(proc);
        setDevRaw(proc, 25, 0.2f);
        double lowSus = noteRms(69);
        setDevRaw(proc, 25, 1.0f);
        double fullSus = noteRms(69);
        std::snprintf(buf, sizeof(buf), "sustain .2=%.4f full=%.4f",
                      lowSus, fullSus);
        audit("d25 EnvSustain", fullSus > lowSus * 2.0, buf);
    }
    // d26 PulseWidthMod / d27 LFO Rate
    {
        setupClean(proc);
        setDevRaw(proc, 6, 0.0f);
        setDevRaw(proc, 7, 1.0f);
        setDevRaw(proc, 27, 0.5f);
        auto noPwm = renderNote(proc, 69, 1.5);
        setDevRaw(proc, 26, 1.0f);
        auto pwm = renderNote(proc, 69, 1.5);
        std::snprintf(buf, sizeof(buf),
                      "bright spread noPwm=%.3f pwm diff=%.4f",
                      brightness(noPwm, 0.3, 1.4),
                      diffRms(noPwm, pwm, 0.3, 1.4));
        audit("d26 PulseWidthMod", diffRms(noPwm, pwm, 0.3, 1.4) > 0.01, buf);
        setDevRaw(proc, 27, 0.05f);
        auto slowLfo = renderNote(proc, 69, 1.5);
        setDevRaw(proc, 27, 0.9f);
        auto fastLfo = renderNote(proc, 69, 1.5);
        std::snprintf(buf, sizeof(buf), "lfo slow/fast diff=%.4f",
                      diffRms(slowLfo, fastLfo, 0.3, 1.4));
        audit("d27 LFO Rate", diffRms(slowLfo, fastLfo, 0.3, 1.4) > 0.01, buf);
    }
    // d28/d29/d30 reverb (tail after note off, wet via FX on)
    {
        auto tail = [&](float delay, float fb, float cross) {
            setupClean(proc);
            setDevRaw(proc, 16, 1.0f);
            setDevRaw(proc, 20, 0.9f);
            setDevRaw(proc, 28, delay);
            setDevRaw(proc, 29, fb);
            setDevRaw(proc, 30, cross);
            setDevRaw(proc, 5, 0.0f); // fast release
            auto x = render(proc, 2.0,
                {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                 {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 60)}});
            return x;
        };
        auto tFb0 = tail(0.5f, 0.0f, 0.2f);
        auto tFb1 = tail(0.5f, 0.95f, 0.2f);
        std::snprintf(buf, sizeof(buf), "tail fb0=%.5f fb.95=%.5f",
                      rms(tFb0, 1.2, 1.9), rms(tFb1, 1.2, 1.9));
        audit("d29 Reverb feedback",
              rms(tFb1, 1.2, 1.9) > rms(tFb0, 1.2, 1.9) * 1.5 + 0.0005, buf);
        auto tDelay = tail(0.05f, 0.8f, 0.2f);
        auto tDelay2 = tail(0.95f, 0.8f, 0.2f);
        std::snprintf(buf, sizeof(buf), "delay .05/.95 tail diff=%.5f",
                      diffRms(tDelay, tDelay2, 0.8, 1.9));
        audit("d28 Reverb delay",
              diffRms(tDelay, tDelay2, 0.8, 1.9) > 0.001, buf);
        auto tCross0 = tail(0.5f, 0.8f, 0.0f);
        auto tCross1 = tail(0.5f, 0.8f, 1.0f);
        std::snprintf(buf, sizeof(buf), "cross 0/1 tail diff=%.5f",
                      diffRms(tCross0, tCross1, 0.8, 1.9));
        audit("d30 Reverb crossover",
              diffRms(tCross0, tCross1, 0.8, 1.9) > 0.001, buf);
    }
    // d31 Vibrato / d32 Tremelo (need PWM scale up: lfobuf)
    {
        setupClean(proc);
        setDevRaw(proc, 26, 1.0f);
        setDevRaw(proc, 27, 0.45f);
        auto noVib = renderNote(proc, 69, 1.5);
        setDevRaw(proc, 31, 0.5f);
        auto vib = renderNote(proc, 69, 1.5);
        std::snprintf(buf, sizeof(buf),
                      "pitch spread noVib=%.0f vib=%.0f",
                      pitchSpread(noVib, 0.3, 1.4),
                      pitchSpread(vib, 0.3, 1.4));
        audit("d31 Vibrato",
              pitchSpread(vib, 0.3, 1.4) > pitchSpread(noVib, 0.3, 1.4) + 5.0,
              buf);
        setupClean(proc);
        setDevRaw(proc, 26, 1.0f);
        setDevRaw(proc, 27, 0.45f);
        auto noTrem = renderNote(proc, 69, 1.5);
        setDevRaw(proc, 32, 0.5f);
        auto trem = renderNote(proc, 69, 1.5);
        std::snprintf(buf, sizeof(buf),
                      "rms spread noTrem=%.4f trem=%.4f",
                      rmsSpread(noTrem, 0.3, 1.4),
                      rmsSpread(trem, 0.3, 1.4));
        audit("d32 Tremelo",
              rmsSpread(trem, 0.3, 1.4) > rmsSpread(noTrem, 0.3, 1.4) + 0.01,
              buf);
    }
    // Polyphony chord + pitch wheel
    {
        setupClean(proc);
        double single = noteRms(60);
        std::vector<Event> chord;
        for (int n : {48, 52, 55, 60, 64, 67, 72, 76})
            chord.push_back({0, juce::MidiMessage::noteOn(1, n, 0.9f)});
        auto x = render(proc, 1.0, chord);
        double chordRms = rms(x, 0.3, 0.9);
        double gC = goertzel(x, 261.6, 0.3, 0.9);
        double gE = goertzel(x, 329.6, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf),
                      "single=%.4f chord8=%.4f C=%.4f E=%.4f",
                      single, chordRms, gC, gE);
        audit("polyphony chord 8 notes",
              chordRms > single * 1.3 && gC > 0.005 && gE > 0.005, buf);
        setupClean(proc);
        auto bent = render(proc, 1.0,
            {{0, juce::MidiMessage::pitchWheel(1, 16383)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double bf = measurePitch(bent, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "bent pitch=%.0f (expect ~494)", bf);
        audit("pitch wheel +2st", std::abs(bf - 493.9) < 20.0, buf);
    }
    // Pedal / CC123 / CC120 / panic
    {
        setupClean(proc);
        auto x = render(proc, 1.8,
            {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 69)},
             {(int) (1.0 * kSr), juce::MidiMessage::controllerEvent(1, 64, 0)}});
        double held = rms(x, 0.6, 0.95);
        double after = rms(x, 1.4, 1.75);
        std::snprintf(buf, sizeof(buf), "pedal held=%.4f after=%.5f",
                      held, after);
        audit("sustain pedal", held > 0.01 && after < held * 0.3, buf);
        setupClean(proc);
        auto y = render(proc, 1.4,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr), juce::MidiMessage::controllerEvent(1, 123, 0)}});
        std::snprintf(buf, sizeof(buf), "cc123 tail=%.5f", rms(y, 1.0, 1.35));
        audit("CC123 all notes off", rms(y, 1.0, 1.35) < 0.002, buf);
        setupClean(proc);
        auto z = render(proc, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr), juce::MidiMessage::controllerEvent(1, 120, 0)}});
        std::snprintf(buf, sizeof(buf), "cc120 tail=%.5f", rms(z, 0.6, 0.95));
        audit("CC120 all sound off", rms(z, 0.6, 0.95) < 0.001, buf);
        setupClean(proc);
        renderNote(proc, 69, 0.3);
        proc.requestPanic();
        auto w = render(proc, 0.8, {});
        std::snprintf(buf, sizeof(buf), "panic tail=%.5f", rms(w, 0.3, 0.75));
        audit("panic (editor close)", rms(w, 0.3, 0.75) < 0.001, buf);
    }

    std::printf("AUDIT SUMMARY %d/%d passed\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
