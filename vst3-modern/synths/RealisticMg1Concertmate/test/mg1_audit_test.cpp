// mg1_audit_test.cpp — Bristol - Realistic MG-1 Concertmate audit.
// Every Brighton panel device: dispatch (real Brighton mouse
// probe) -> APVTS parameter -> measured DSP effect. Bristol
// originals (brightonRealistic.c / bristolrealistic.c /
// realistic0.mem) are ground truth. Run from the synth folder
// so bitmaps/ is found:
//   ./BristolRealisticMg1ConcertmateTests [bitmapRoot]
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
static std::vector<float> renderStereo(Mg1Processor& p, double seconds,
                                       std::vector<Event> events, int ch)
{
    const int total = (int) (seconds * kSr);
    std::vector<float> out;
    out.reserve((size_t) total);
    int pos = 0;
    while (pos < total)
    {
        const int n = std::min(kBlock, total - pos);
        juce::AudioBuffer<float> buf(2, n);
        juce::MidiBuffer midi;
        for (auto& e : events)
            if (e.at >= pos && e.at < pos + n)
                midi.addEvent(e.msg, e.at - pos);
        p.processBlock(buf, midi);
        out.insert(out.end(), buf.getReadPointer(ch),
                   buf.getReadPointer(ch) + n);
        pos += n;
    }
    return out;
}
static std::vector<float> render(Mg1Processor& p, double seconds,
                                 std::vector<Event> events)
{
    return renderStereo(p, seconds, events, 0);
}
static std::vector<float> renderNote(Mg1Processor& p, int note,
                                     double seconds, float vel = 0.9f)
{
    return render(p, seconds,
                  {{0, juce::MidiMessage::noteOn(1, note, vel)}});
}
static void setDevRaw(Mg1Processor& p, int i, float raw)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(param->convertTo0to1(raw));
}
static float rawDev(Mg1Processor& p, int i)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    return p.apvts.getRawParameterValue(id)->load();
}
// Clean baseline: osc1 square x1 -> open filter -> contour
// sustain full, envelope trigger mode, master full.
static void setupClean(Mg1Processor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    for (int i = 0; i < 28; ++i)
        setDevRaw(p, i, 0.0f);
    setDevRaw(p, 0, 0.5f);   // synth tuning centre
    setDevRaw(p, 1, 0.5f);   // poly tuning centre
    setDevRaw(p, 5, 0.5f);   // LFO rate
    setDevRaw(p, 6, 2.0f);   // LFO shape tri
    setDevRaw(p, 7, 1.0f);   // env trig off (M_TRIG when 0)
    setDevRaw(p, 9, 0.0f);   // osc1 transpose x1
    setDevRaw(p, 11, 0.5f);  // osc2 detune centre
    setDevRaw(p, 12, 1.0f);  // osc2 transpose x1
    setDevRaw(p, 14, 0.0f);  // sustain full
    setDevRaw(p, 15, 2.0f);  // envelope mode
    setDevRaw(p, 16, 0.01f); // attack
    setDevRaw(p, 17, 0.1f);  // decay/release
    setDevRaw(p, 18, 2.0f);  // key track 0
    setDevRaw(p, 19, 0.9f);  // cutoff open
    setDevRaw(p, 22, 0.8f);  // mix osc1
    setDevRaw(p, 27, 1.0f);  // master
    render(p, 0.6, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)},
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
static Mg1Processor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
        g_proc->handleBrightonMsg(controller, oper, value);
}
// Device locations (brightonRealistic.c locations table, panel
// rel coords). type 0=rotary 1=slider 2=button.
struct DevXY { int index; float x, y, w, h; int type; };
static const DevXY kDevXY[] = {
    {0, 30, 150, 170, 170, 0},   // SynthTuning
    {1, 121, 150, 170, 170, 0},  // PolyTuning
    {2, 40, 570, 20, 280, 1},    // Mod-Tone
    {3, 88, 570, 20, 280, 1},    // Mod-Filter
    {4, 136, 570, 20, 280, 1},   // Mod-Glide
    {5, 232, 570, 20, 280, 1},   // Mod-LFO-Rate
    {6, 220, 100, 42, 55, 2},    // Mod-Shape
    {7, 220, 330, 42, 55, 2},    // Mod-EnvTrig
    {8, 328, 180, 42, 55, 2},    // Osc1-Sync
    {9, 396, 140, 16, 150, 2},   // Osc1-Transpose
    {10, 439, 180, 42, 55, 2},   // Osc1-Waveform
    {11, 328, 570, 20, 280, 1},  // Osc2-Detune
    {12, 396, 660, 16, 150, 2},  // Osc2-Transpose
    {13, 439, 670, 42, 55, 2},   // Osc2-Waveform
    {14, 526, 100, 42, 55, 2},   // Env-AR/ASR
    {15, 526, 280, 42, 55, 2},   // Env-Trigger
    {16, 616, 100, 20, 280, 1},  // Env-Attack
    {17, 664, 100, 20, 280, 1},  // Env-Release
    {18, 526, 670, 42, 55, 2},   // VCF-KeyTrack
    {19, 591, 570, 20, 280, 1},  // VCF-Cutoff
    {20, 641, 570, 20, 280, 1},  // VCF-Emphasis
    {21, 684, 570, 20, 280, 1},  // VCF-Env
    {22, 742, 570, 20, 280, 1},  // Mix-Osc1
    {23, 790, 570, 20, 280, 1},  // Mix-Osc2
    {24, 838, 570, 20, 280, 1},  // Mix-Noise
    {25, 886, 570, 20, 280, 1},  // Mix-Bell
    {26, 934, 570, 20, 280, 1},  // Mix-Poly
    {27, 823, 150, 170, 170, 0}, // MasterVolume
    {28, 934, 100, 20, 100, 2},  // withdrawn
    {29, 934, 280, 20, 100, 2},  // withdrawn
    {30, 934, 400, 20, 100, 2},  // memory save
};
// Mods panel (22,0,975,500) in 1000-scale over 600x320 px;
// rotary hit box shrinks to a min(w,h) square (libbrighton).
static void devXY(int index, int& x, int& y)
{
    const auto& d = kDevXY[index];
    const double pw = 975.0 * 600.0 / 1000.0;
    const double ph = 500.0 * 320.0 / 1000.0;
    double aw = d.w * pw / 1000.0, ah = d.h * ph / 1000.0;
    if (d.type == 0) { const double m = std::min(aw, ah); aw = ah = m; }
    x = (int) (22.0 * 600.0 / 1000.0 + d.x * pw / 1000.0 + aw / 2.0);
    y = (int) (d.y * ph / 1000.0 + ah / 2.0);
}
static void clickXY(int x, int y)
{
    bjMouse(g_win, 0, x, y, 1);
    bjMouse(g_win, 1, x, y, 1);
}
static void clickDev(int index)
{
    int x, y;
    devXY(index, x, y);
    clickXY(x, y);
}
static void dragKnob(int index, bool up)
{
    int cx, cy;
    devXY(index, cx, cy);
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
static void dragSlider(int index, bool up)
{
    int cx, cy;
    devXY(index, cx, cy);
    bjMouse(g_win, 0, cx, cy, 1);
    for (int i = 1; i <= 6; ++i)
        bjMouse(g_win, 2, cx, cy + (up ? -5 * i : 5 * i), 1);
    bjMouse(g_win, 1, cx, cy + (up ? -30 : 30), 1);
}
static void setPanelDev(Mg1Processor& p, int index, float value)
{
    p.syncingToGui = true;
    bjSetDevice(g_win, index, value);
    p.syncingToGui = false;
    if (index < 28)
        setDevRaw(p, index, value);
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRoot = argc > 1 ? argv[1] : ".";
    Mg1Processor proc;
    g_proc = &proc;
    proc.setPlayConfigDetails(0, 2, kSr, kBlock);
    proc.prepareToPlay(kSr, kBlock);

    // --- Defaults = realistic0.mem ------------------------------
    {
        Mg1Voice::Params d;
        bool ok = true;
        int badDev = -1;
        for (int i = 0; i < 28; ++i)
            if (std::abs(rawDev(proc, i) - d.d[(size_t) i]) > 0.001f)
            { ok = false; if (badDev < 0) badDev = i; }
        if (badDev >= 0)
            std::printf("default mismatch d%d param=%.4f voice=%.4f\n",
                        badDev, rawDev(proc, badDev), d.d[(size_t) badDev]);
        std::snprintf(buf, sizeof(buf), "cutoff=%.3f mixOsc2=%.3f master=%.3f",
                      rawDev(proc, 19), rawDev(proc, 23), rawDev(proc, 27));
        audit("defaults = realistic0.mem", ok, buf);
    }
    {
        auto x = renderNote(proc, 57, 1.0);
        // Factory: cutoff closed, contour decay fast (sustain
        // 0), so the note is a short filter-env blip.
        double r = rms(x, 0.0, 0.08);
        double rLate = rms(x, 0.4, 0.9);
        std::snprintf(buf, sizeof(buf), "factory blip rms=%.5f late rms=%.5f",
                      r, rLate);
        audit("factory slot0 sounds (blip)", r > 0.0005, buf);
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
          g_win ? "600x320 realisticApp" : "bjCreate failed");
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
              w == 600 && h == 320 && nonzero > 50000, buf);
    }

    // --- Mouse probes: devices 0..27 (28/29 withdrawn) ----------
    for (int i = 0; i < 28; ++i)
    {
        const float mid = kDevXY[i].type == 2 ? 0.0f : 0.5f;
        setPanelDev(proc, i, mid);
        const float before = rawDev(proc, i);
        if (kDevXY[i].type == 2)
            clickDev(i);
        else if (kDevXY[i].type == 1)
            dragSlider(i, true);
        else
            dragKnob(i, true);
        const float after = rawDev(proc, i);
        char name[64];
        std::snprintf(name, sizeof(name), "mouse device %d", i);
        std::snprintf(buf, sizeof(buf), "%.3f -> %.3f", before, after);
        audit(name, std::abs(after - before) > 0.01f, buf);
        setPanelDev(proc, i, mid);
    }

    // --- Memory: save button (30) + program-change recall -------
    {
        // Location 5 (empty/FRE): recall changes nothing, then
        // save distinctive cutoff there with the panel button.
        setPanelDev(proc, 19, 0.123f);
        render(proc, 0.1,
               {{0, juce::MidiMessage::programChange(1, 5)}});
        std::snprintf(buf, sizeof(buf), "cutoff after FRE=%.3f",
                      rawDev(proc, 19));
        audit("memory empty slot FRE",
              std::abs(rawDev(proc, 19) - 0.123f) < 0.01f, buf);
        clickDev(30); // save to location 5
        setPanelDev(proc, 19, 0.9f);
        render(proc, 0.1,
               {{0, juce::MidiMessage::programChange(1, 5)}});
        std::snprintf(buf, sizeof(buf), "cutoff after recall=%.3f",
                      rawDev(proc, 19));
        audit("memory save/recall slot5",
              std::abs(rawDev(proc, 19) - 0.123f) < 0.01f, buf);
        // Factory slot 0: cutoff 0.
        render(proc, 0.1,
               {{0, juce::MidiMessage::programChange(1, 0)}});
        std::snprintf(buf, sizeof(buf), "slot0 cutoff=%.3f mixOsc2=%.3f",
                      rawDev(proc, 19), rawDev(proc, 23));
        audit("memory factory slot0 load",
              rawDev(proc, 19) < 0.01f
                  && std::abs(rawDev(proc, 23) - 1.0f) < 0.01f, buf);
        // Persistence through host state + slot occupancy.
        juce::MemoryBlock state;
        proc.getStateInformation(state);
        Mg1Processor proc2;
        proc2.setStateInformation(state.getData(), (int) state.getSize());
        std::snprintf(buf, sizeof(buf), "restored cutoff=%.3f",
                      rawDev(proc2, 19));
        audit("state persistence params",
              std::abs(rawDev(proc2, 19) - rawDev(proc, 19)) < 0.01f, buf);
        std::vector<float> slots(1000 * 28);
        std::vector<unsigned char> occ(1000);
        bjMemoryExport(slots.data(), occ.data());
        int occCount = 0;
        for (auto o : occ) occCount += o ? 1 : 0;
        std::snprintf(buf, sizeof(buf), "occupied=%d slot0=%d slot5=%d slot6=%d",
                      occCount, occ[0], occ[5], occ[6]);
        audit("memory slots seeded+saved",
              occCount == 2 && occ[0] == 1 && occ[5] == 1 && occ[6] == 0,
              buf);
    }

    // --- Panel keyboard (momentary in editor; raw seam here) ----
    {
        setupClean(proc);
        // Keyboard panel px x60..546 y182..320; white key low.
        clickXY(150, 300);
        auto x = render(proc, 0.6, {});
        double r = rms(x, 0.15, 0.55);
        std::snprintf(buf, sizeof(buf), "panel key rms=%.4f pitch=%.0f",
                      r, measurePitch(x, 0.15, 0.55));
        audit("panel keyboard note on", r > 0.005, buf);
        clickXY(150, 300); // toggle off (Brighton latch)
        auto y = render(proc, 1.2, {});
        double r2 = rms(y, 0.8, 1.15);
        std::snprintf(buf, sizeof(buf), "after toggle-off rms=%.5f", r2);
        audit("panel keyboard note off", r2 < 0.002, buf);
    }

    // ================= DSP =================
    setupClean(proc);
    double baseRms, basePitch, baseBright;
    {
        auto x = renderNote(proc, 69, 1.0);
        baseRms = rms(x, 0.3, 0.9);
        basePitch = measurePitch(x, 0.3, 0.9);
        baseBright = brightness(x, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.4f pitch=%.1f bright=%.3f",
                      baseRms, basePitch, baseBright);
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
    auto noteBright = [&](int note) {
        return brightness(renderNote(proc, note, 1.0), 0.3, 0.9);
    };

    // d0 SynthTuning (fine +-1 st, osc1+osc2)
    {
        setupClean(proc);
        double f0 = notePitch(69);
        setDevRaw(proc, 0, 1.0f);
        double f1 = notePitch(69);
        setDevRaw(proc, 0, 0.0f);
        double f2 = notePitch(69);
        std::snprintf(buf, sizeof(buf), "centre=%.0f up=%.0f down=%.0f",
                      f0, f1, f2);
        audit("d0 SynthTuning", f1 > f0 + 8.0 && f2 < f0 - 8.0, buf);
    }
    // d1 PolyTuning
    {
        setupClean(proc);
        setDevRaw(proc, 22, 0.0f);
        setDevRaw(proc, 26, 0.9f);
        double f0 = notePitch(69);
        setDevRaw(proc, 1, 1.0f);
        double f1 = notePitch(69);
        std::snprintf(buf, sizeof(buf), "poly centre=%.0f up=%.0f", f0, f1);
        audit("d1 PolyTuning", f1 > f0 + 8.0, buf);
    }
    // d2 Mod-Tone
    {
        setupClean(proc);
        setDevRaw(proc, 5, 0.7f);
        auto x0 = renderNote(proc, 69, 1.6);
        setDevRaw(proc, 2, 0.5f);
        auto x1 = renderNote(proc, 69, 1.6);
        double df = diffRms(x0, x1, 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "diff tone0-vs-.5 rms=%.4f", df);
        audit("d2 Mod-Tone vibrato", df > 0.01, buf);
    }
    // d3 Mod-Filter
    {
        setupClean(proc);
        setDevRaw(proc, 19, 0.5f);
        setDevRaw(proc, 5, 0.7f);
        double s0 = rmsSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        setDevRaw(proc, 3, 1.0f);
        double s1 = rmsSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "rmsSpread filt0=%.4f filt1=%.4f", s0, s1);
        audit("d3 Mod-Filter wah", s1 > s0 * 3.0, buf);
    }
    // d4 Mod-Glide
    {
        setupClean(proc);
        auto glideRender = [&]() {
            return render(proc, 1.4,
                {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                 {(int) (0.5 * kSr), juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        };
        double fFast = measurePitch(glideRender(), 0.6, 0.9);
        setDevRaw(proc, 4, 0.5f); // glide 1.25 s
        double fSlow = measurePitch(glideRender(), 0.6, 0.9);
        std::snprintf(buf, sizeof(buf), "glide0 pitch=%.0f glide.5 pitch=%.0f",
                      fFast, fSlow);
        audit("d4 Mod-Glide", fFast > 420.0 && fSlow < 400.0, buf);
    }
    // d5 Mod-LFO-Rate
    {
        setupClean(proc);
        setDevRaw(proc, 2, 0.5f);
        setDevRaw(proc, 5, 0.0f);
        auto x0 = renderNote(proc, 69, 1.6);
        setDevRaw(proc, 5, 0.8f);
        auto x1 = renderNote(proc, 69, 1.6);
        double df = diffRms(x0, x1, 0.2, 1.5);
        // Fast LFO also moves pitch within short windows.
        double s1 = pitchSpread(x1, 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "diff rate0-vs-.8 rms=%.4f spread=%.0f",
                      df, s1);
        audit("d5 Mod-LFO-Rate", df > 0.01, buf);
    }
    // d6 Mod-Shape (0 S&H, 1 square, 2 tri)
    {
        setupClean(proc);
        setDevRaw(proc, 2, 0.5f);
        setDevRaw(proc, 5, 0.7f);
        setDevRaw(proc, 6, 2.0f);
        auto tri = renderNote(proc, 69, 1.2);
        setDevRaw(proc, 6, 1.0f);
        auto sqr = renderNote(proc, 69, 1.2);
        setDevRaw(proc, 6, 0.0f);
        auto sh = renderNote(proc, 69, 1.2);
        double dTS = diffRms(tri, sqr, 0.3, 1.1);
        double dSH = diffRms(tri, sh, 0.3, 1.1);
        std::snprintf(buf, sizeof(buf), "diff tri-square=%.4f tri-SH=%.4f",
                      dTS, dSH);
        audit("d6 Mod-Shape tri/square/SH", dTS > 0.005 && dSH > 0.005, buf);
    }
    // d7 Mod-EnvTrig (0 = LFO retrigger)
    {
        setupClean(proc);
        setDevRaw(proc, 5, 0.6f);
        double s0 = rmsSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        setDevRaw(proc, 7, 0.0f);
        double s1 = rmsSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "rmsSpread trigOff=%.4f trigOn=%.4f",
                      s0, s1);
        audit("d7 Mod-EnvTrig retrigger", s1 > s0 + 0.01, buf);
    }
    // d8 Osc1-Sync (sync flag on osc2)
    {
        setupClean(proc);
        setDevRaw(proc, 22, 0.0f);
        setDevRaw(proc, 23, 0.8f);
        setDevRaw(proc, 13, 1.0f); // osc2 triangle
        setDevRaw(proc, 11, 0.65f); // detune up ~2.4 st
        auto xOff = renderNote(proc, 69, 1.0);
        double fOff = measurePitch(xOff, 0.3, 0.9);
        setDevRaw(proc, 8, 1.0f);
        auto x = renderNote(proc, 69, 1.0);
        double df = diffRms(xOff, x, 0.3, 0.9);
        double g440 = goertzel(x, 440.0, 0.3, 0.9);
        double gDet = goertzel(x, 507.0, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf),
                      "syncOff=%.0f diff=%.4f g440=%.4f g507=%.4f",
                      fOff, df, g440, gDet);
        audit("d8 Osc1-Sync locks osc2",
              fOff > 470.0 && df > 0.01 && g440 > gDet, buf);
    }
    // d9 Osc1-Transpose (0 x1, 1 x.5, 2 x.25)
    {
        setupClean(proc);
        double f0 = notePitch(69);
        setDevRaw(proc, 9, 1.0f);
        double f1 = notePitch(69);
        setDevRaw(proc, 9, 2.0f);
        double f2 = notePitch(69);
        std::snprintf(buf, sizeof(buf), "x1=%.0f x.5=%.0f x.25=%.0f", f0, f1, f2);
        audit("d9 Osc1-Transpose",
              std::abs(f0 - 440) < 15 && std::abs(f1 - 220) < 10
                  && std::abs(f2 - 110) < 6, buf);
    }
    // d10 Osc1-Waveform (0 square, 1 tri)
    {
        setupClean(proc);
        double bSqr = noteBright(69);
        setDevRaw(proc, 10, 1.0f);
        double bTri = noteBright(69);
        std::snprintf(buf, sizeof(buf), "square bright=%.3f tri bright=%.3f",
                      bSqr, bTri);
        audit("d10 Osc1-Waveform", bSqr > bTri + 0.02, buf);
    }
    // d11 Osc2-Detune
    {
        setupClean(proc);
        setDevRaw(proc, 22, 0.0f);
        setDevRaw(proc, 23, 0.8f);
        double f0 = notePitch(69);
        setDevRaw(proc, 11, 0.65f);
        double f1 = notePitch(69);
        std::snprintf(buf, sizeof(buf), "centre=%.0f detuned=%.0f", f0, f1);
        audit("d11 Osc2-Detune", f1 > f0 + 30.0, buf);
    }
    // d12 Osc2-Transpose (0 x2, 1 x1, 2 x.5)
    {
        setupClean(proc);
        setDevRaw(proc, 22, 0.0f);
        setDevRaw(proc, 23, 0.8f);
        setDevRaw(proc, 12, 0.0f);
        double f0 = notePitch(69);
        setDevRaw(proc, 12, 1.0f);
        double f1 = notePitch(69);
        setDevRaw(proc, 12, 2.0f);
        double f2 = notePitch(69);
        std::snprintf(buf, sizeof(buf), "x2=%.0f x1=%.0f x.5=%.0f", f0, f1, f2);
        audit("d12 Osc2-Transpose",
              std::abs(f0 - 880) < 30 && std::abs(f1 - 440) < 15
                  && std::abs(f2 - 220) < 10, buf);
    }
    // d13 Osc2-Waveform
    {
        setupClean(proc);
        setDevRaw(proc, 22, 0.0f);
        setDevRaw(proc, 23, 0.8f);
        double bSqr = noteBright(69);
        setDevRaw(proc, 13, 1.0f);
        double bTri = noteBright(69);
        std::snprintf(buf, sizeof(buf), "square bright=%.3f tri bright=%.3f",
                      bSqr, bTri);
        audit("d13 Osc2-Waveform", bSqr > bTri + 0.02, buf);
    }
    // d14 Env-AR/ASR (sustain full only at 0)
    {
        setupClean(proc);
        setDevRaw(proc, 17, 0.05f);
        double rSus = noteRms(69, 0.6, 0.95);
        setDevRaw(proc, 14, 2.0f);
        double rAr = noteRms(69, 0.6, 0.95);
        setDevRaw(proc, 14, 1.0f);
        double rMid = noteRms(69, 0.6, 0.95);
        std::snprintf(buf, sizeof(buf), "sustain rms=%.4f d14=2 rms=%.4f d14=1 rms=%.4f",
                      rSus, rAr, rMid);
        audit("d14 Env-AR/ASR sustain switch",
              rSus > 0.01 && rAr < rSus * 0.3 && rMid < rSus * 0.3, buf);
    }
    // d15 Env-Trigger modes (2 envelope, 1 gate, 0 continuous)
    {
        setupClean(proc);
        setDevRaw(proc, 14, 2.0f); // sustain 0, decay fast
        setDevRaw(proc, 17, 0.05f);
        double rEnv = noteRms(69, 0.6, 0.95); // decayed while held
        setDevRaw(proc, 15, 1.0f); // gate bypass
        auto xg = render(proc, 1.4,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (1.0 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        double rGateHeld = rms(xg, 0.6, 0.95);
        double rGateOff = rms(xg, 1.15, 1.35);
        setDevRaw(proc, 15, 0.0f); // continuous
        setDevRaw(proc, 14, 0.0f); // sustain full
        auto xc = render(proc, 1.6,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 69)},
             {(int) (1.2 * kSr),
              juce::MidiMessage::controllerEvent(1, 123, 0)}});
        double rCont = rms(xc, 0.8, 1.1);
        double rContStop = rms(xc, 1.4, 1.55);
        std::snprintf(buf, sizeof(buf),
                      "envDecay=%.4f gateHeld=%.4f gateOff=%.5f cont=%.4f cc123=%.5f",
                      rEnv, rGateHeld, rGateOff, rCont, rContStop);
        audit("d15 Env-Trigger env/gate/continuous",
              rGateHeld > rEnv * 3.0 && rGateOff < 0.002
                  && rCont > 0.01 && rContStop < 0.005, buf);
    }
    // d16 Env-Attack
    {
        setupClean(proc);
        double rFast = noteRms(69, 0.0, 0.08);
        // Bristol contour has no rezero: reset (CC120 in
        // setupClean) so the slow attack starts from zero.
        setupClean(proc);
        setDevRaw(proc, 16, 1.0f);
        double rSlow = noteRms(69, 0.0, 0.08);
        std::snprintf(buf, sizeof(buf), "fast rms=%.4f slow rms=%.4f",
                      rFast, rSlow);
        audit("d16 Env-Attack", rSlow < rFast * 0.5, buf);
    }
    // d17 Env-Release
    {
        setupClean(proc);
        auto relRender = [&]() {
            return render(proc, 1.4,
                {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                 {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        };
        setDevRaw(proc, 17, 0.02f);
        double rShort = rms(relRender(), 0.8, 1.1);
        setDevRaw(proc, 17, 0.6f);
        double rLong = rms(relRender(), 0.8, 1.1);
        std::snprintf(buf, sizeof(buf), "short rms=%.5f long rms=%.4f",
                      rShort, rLong);
        audit("d17 Env-Release", rLong > rShort + 0.005, buf);
    }
    // d18 VCF-KeyTrack (0 full, 1 quarter, 2 none)
    {
        setupClean(proc);
        setDevRaw(proc, 19, 0.1f);
        setDevRaw(proc, 18, 2.0f);
        double bHiNone = noteBright(84);
        double bLoNone = noteBright(48);
        setDevRaw(proc, 18, 0.0f);
        double bHiFull = noteBright(84);
        std::snprintf(buf, sizeof(buf),
                      "hiNone=%.3f loNone=%.3f hiFull=%.3f",
                      bHiNone, bLoNone, bHiFull);
        audit("d18 VCF-KeyTrack", bHiFull > bHiNone + 0.01, buf);
    }
    // d19 VCF-Cutoff
    {
        setupClean(proc);
        setDevRaw(proc, 19, 0.15f);
        double bDark = noteBright(69);
        double rDark = noteRms(69);
        setDevRaw(proc, 19, 0.9f);
        double bOpen = noteBright(69);
        std::snprintf(buf, sizeof(buf), "dark bright=%.3f rms=%.4f open bright=%.3f",
                      bDark, rDark, bOpen);
        audit("d19 VCF-Cutoff", bOpen > bDark + 0.02, buf);
    }
    // d20 VCF-Emphasis
    {
        setupClean(proc);
        setDevRaw(proc, 19, 0.45f);
        double b0 = noteBright(69);
        double r0 = noteRms(69);
        setDevRaw(proc, 20, 0.95f);
        double b1 = noteBright(69);
        double r1 = noteRms(69);
        std::snprintf(buf, sizeof(buf), "res0 bright=%.3f rms=%.4f res.95 bright=%.3f rms=%.4f",
                      b0, r0, b1, r1);
        audit("d20 VCF-Emphasis",
              std::abs(b1 - b0) > 0.01 || std::abs(r1 - r0) > 0.01, buf);
    }
    // d21 VCF-Env
    {
        setupClean(proc);
        setDevRaw(proc, 19, 0.15f);
        double b0 = brightness(renderNote(proc, 69, 1.0), 0.05, 0.4);
        setDevRaw(proc, 21, 1.0f);
        double b1 = brightness(renderNote(proc, 69, 1.0), 0.05, 0.4);
        std::snprintf(buf, sizeof(buf), "env0 bright=%.3f env1 bright=%.3f", b0, b1);
        audit("d21 VCF-Env", b1 > b0 + 0.02, buf);
    }
    // d22 Mix-Osc1 / d23 Mix-Osc2 / d24 Mix-Noise
    {
        setupClean(proc);
        setDevRaw(proc, 22, 0.0f);
        double r0 = noteRms(69);
        setDevRaw(proc, 22, 0.8f);
        double r1 = noteRms(69);
        std::snprintf(buf, sizeof(buf), "osc1 0 rms=%.5f .8 rms=%.4f", r0, r1);
        audit("d22 Mix-Osc1", r0 < 0.002 && r1 > 0.01, buf);
    }
    {
        setupClean(proc);
        setDevRaw(proc, 22, 0.0f);
        double r0 = noteRms(69);
        setDevRaw(proc, 23, 0.8f);
        double r1 = noteRms(69);
        std::snprintf(buf, sizeof(buf), "osc2 0 rms=%.5f .8 rms=%.4f", r0, r1);
        audit("d23 Mix-Osc2", r0 < 0.002 && r1 > 0.01, buf);
    }
    {
        setupClean(proc);
        setDevRaw(proc, 22, 0.0f);
        double r0 = noteRms(69);
        setDevRaw(proc, 24, 0.8f);
        auto x = renderNote(proc, 69, 1.0);
        double r1 = rms(x, 0.3, 0.9);
        double b1 = brightness(x, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "noise 0 rms=%.5f .8 rms=%.4f bright=%.3f",
                      r0, r1, b1);
        audit("d24 Mix-Noise", r0 < 0.002 && r1 > 0.005 && b1 > 0.3, buf);
    }
    // d25 Mix-Bell (ringmod of osc1 x osc2, prev block)
    {
        setupClean(proc);
        setDevRaw(proc, 22, 0.0f);
        setDevRaw(proc, 11, 0.6f); // osc2 detuned for bell sidebands
        double r0 = noteRms(69);
        setDevRaw(proc, 25, 1.0f);
        double r1 = noteRms(69);
        std::snprintf(buf, sizeof(buf), "bell 0 rms=%.5f 1 rms=%.4f", r0, r1);
        audit("d25 Mix-Bell ringmod", r0 < 0.002 && r1 > 0.005, buf);
    }
    // d26 Mix-Poly + polyphony
    {
        setupClean(proc);
        setDevRaw(proc, 22, 0.0f);
        double r0 = noteRms(69);
        setDevRaw(proc, 26, 0.9f);
        double r1 = noteRms(69);
        auto chord = render(proc, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 64, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 67, 0.9f)}});
        double g60 = goertzel(chord, 261.63, 0.3, 0.9);
        double g64 = goertzel(chord, 329.63, 0.3, 0.9);
        double g67 = goertzel(chord, 392.00, 0.3, 0.9);
        double gOff = goertzel(chord, 466.16, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf),
                      "poly 0 rms=%.5f .9 rms=%.4f chord %.4f/%.4f/%.4f off=%.4f",
                      r0, r1, g60, g64, g67, gOff);
        audit("d26 Mix-Poly polyphonic organ",
              r0 < 0.002 && r1 > 0.005 && g60 > gOff * 2.0
                  && g64 > gOff * 2.0 && g67 > gOff * 2.0, buf);
    }
    // d27 MasterVolume
    {
        setupClean(proc);
        setDevRaw(proc, 27, 0.2f);
        double rLo = noteRms(69);
        setDevRaw(proc, 27, 1.0f);
        double rHi = noteRms(69);
        std::snprintf(buf, sizeof(buf), "master .2 rms=%.4f 1 rms=%.4f ratio=%.2f",
                      rLo, rHi, rHi / std::max(1e-9, rLo));
        audit("d27 MasterVolume", rHi > rLo * 3.0, buf);
    }

    // --- Mono last-note + fallback, pitch through release -------
    {
        setupClean(proc);
        auto x = render(proc, 1.6,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.4 * kSr), juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.8 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        double fMono = measurePitch(x, 0.5, 0.75);
        double fBack = measurePitch(x, 1.0, 1.4);
        std::snprintf(buf, sizeof(buf), "last-note=%.0f fallback=%.0f",
                      fMono, fBack);
        audit("mono last-note + fallback",
              std::abs(fMono - 440) < 15 && std::abs(fBack - 261.63) < 12,
              buf);
    }
    // --- Pedal / CC123 / CC120 / panic --------------------------
    {
        setupClean(proc);
        auto x = render(proc, 1.8,
            {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 69)},
             {(int) (1.0 * kSr), juce::MidiMessage::controllerEvent(1, 64, 0)}});
        double rPedal = rms(x, 0.7, 0.95);
        double rAfter = rms(x, 1.4, 1.7);
        std::snprintf(buf, sizeof(buf), "pedal-held rms=%.4f after rms=%.5f",
                      rPedal, rAfter);
        audit("sustain pedal", rPedal > 0.01 && rAfter < 0.005, buf);
    }
    {
        setupClean(proc);
        auto x = render(proc, 1.2,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr),
              juce::MidiMessage::controllerEvent(1, 123, 0)}});
        double r = rms(x, 0.8, 1.1);
        std::snprintf(buf, sizeof(buf), "after CC123 rms=%.5f", r);
        audit("CC123 all notes off", r < 0.005, buf);
        auto y = render(proc, 1.2,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr),
              juce::MidiMessage::controllerEvent(1, 120, 0)}});
        double r2 = rms(y, 0.45, 0.8);
        std::snprintf(buf, sizeof(buf), "after CC120 rms=%.5f", r2);
        audit("CC120 all sound off", r2 < 0.002, buf);
        renderNote(proc, 69, 0.4);
        proc.requestPanic();
        double r3 = rms(render(proc, 0.6, {}), 0.1, 0.5);
        std::snprintf(buf, sizeof(buf), "after panic rms=%.5f", r3);
        audit("panic (editor close)", r3 < 0.002, buf);
    }
    // --- Pitch wheel --------------------------------------------
    {
        setupClean(proc);
        auto x = render(proc, 1.0,
            {{0, juce::MidiMessage::pitchWheel(1, 16383)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double f = measurePitch(x, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "bend up pitch=%.0f (expect ~494)", f);
        audit("pitch wheel +2st", f > 470.0 && f < 520.0, buf);
        render(proc, 0.2, {{0, juce::MidiMessage::pitchWheel(1, 8192)},
                           {0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
    }

    std::printf("AUDIT SUMMARY %d/%d passed\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
