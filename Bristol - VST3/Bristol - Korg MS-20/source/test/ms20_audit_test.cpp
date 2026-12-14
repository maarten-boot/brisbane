// ms20_audit_test.cpp — Bristol - Korg MS-20 audit.
// Every Brighton panel device: dispatch (real Brighton mouse
// probe) -> APVTS parameter -> measured DSP effect, including
// the patch bay (every output and every input). Bristol
// originals (brightonMS20.c panel/patch/memory model) are
// ground truth for the panel; the engine is the finished
// Bristol-operator core (see ms20_voice.h). Run from the
// synth folder so bitmaps/ is found:
//   ./BristolKorgMs20Tests [bitmapRoot]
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
// extFreq > 0: feed a sine at that Hz (extAmp) into the audio
// input bus (ESP SIG IN normalled source).
static std::vector<float> render(Ms20Processor& p, double seconds,
                                 std::vector<Event> events,
                                 double extFreq = 0.0,
                                 float extAmp = 0.5f)
{
    const int total = (int) (seconds * kSr);
    std::vector<float> out;
    out.reserve((size_t) total);
    int pos = 0;
    while (pos < total)
    {
        const int n = std::min(kBlock, total - pos);
        juce::AudioBuffer<float> buf(2, n);
        buf.clear();
        if (extFreq > 0.0)
            for (int ch = 0; ch < 2; ++ch)
            {
                float* w = buf.getWritePointer(ch);
                for (int i = 0; i < n; ++i)
                    w[i] = extAmp * (float) std::sin(
                        2.0 * kPi * extFreq * (pos + i) / kSr);
            }
        juce::MidiBuffer midi;
        for (auto& e : events)
            if (e.at >= pos && e.at < pos + n)
                midi.addEvent(e.msg, e.at - pos);
        p.processBlock(buf, midi);
        out.insert(out.end(), buf.getReadPointer(0),
                   buf.getReadPointer(0) + n);
        pos += n;
    }
    return out;
}
static std::vector<float> renderNote(Ms20Processor& p, int note,
                                     double seconds)
{
    return render(p, seconds,
                  {{0, juce::MidiMessage::noteOn(1, note, 0.9f)}});
}
static void setDevRaw(Ms20Processor& p, int i, float raw)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(param->convertTo0to1(raw));
}
static float rawDev(Ms20Processor& p, int i)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    return p.apvts.getRawParameterValue(id)->load();
}
// Clean baseline: VCO1 saw -> HPF open -> LPF open -> VCA (EG2
// sustain), no patches, MG/EG mod amounts zero.
static void setupClean(Ms20Processor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(2, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    Ms20Voice::Params d;
    for (int i = 0; i < 79; ++i)
        setDevRaw(p, i, d.d[(size_t) i]);
    setDevRaw(p, 9, 0.0f);    // mixer VCO2 off
    setDevRaw(p, 16, 0.9f);   // LPF open
    setDevRaw(p, 17, 0.0f);   // LPF peak 0
    setDevRaw(p, 27, 0.1f);   // EG2 decay fast
    setDevRaw(p, 28, 0.8f);   // EG2 sustain
    render(p, 0.6, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 64, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 1, 0)},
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

// Brighton panel probe -------------------------------------------------
static void* g_win = nullptr;
static Ms20Processor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
        g_proc->handleBrightonMsg(controller, oper, value);
}
// Device centres in window pixels: panel (12,25) 980x677 in
// 1000-scale over 865x440 (brightonPanelMgt configurePanel:
// dev px = panel origin + rel*panelSize/1000, rotary hit box
// shrinks to a min(w,h) square), brightonMS20.c locations.
struct DevXY { int index; float x, y; };
static const DevXY kDevXY[] = {
    {0, 35.0f, 63.1f},
    {1, 33.7f, 125.1f},
    {2, 35.0f, 184.1f},
    {3, 33.7f, 258.2f},
    {4, 88.4f, 63.1f},
    {5, 90.5f, 125.1f},
    {6, 88.4f, 184.1f},
    {7, 90.5f, 258.2f},
    {8, 147.3f, 64.6f},
    {9, 147.3f, 134.0f},
    {10, 147.3f, 209.8f},
    {11, 147.3f, 258.2f},
    {12, 204.5f, 67.6f},
    {13, 205.0f, 135.8f},
    {14, 205.0f, 211.6f},
    {15, 205.0f, 260.0f},
    {16, 260.5f, 67.6f},
    {17, 260.9f, 135.8f},
    {18, 260.9f, 211.6f},
    {19, 260.9f, 260.0f},
    {20, 318.6f, 211.3f},
    {21, 318.6f, 259.7f},
    {22, 375.4f, 162.9f},
    {23, 375.4f, 211.3f},
    {24, 375.4f, 259.7f},
    {25, 432.1f, 66.1f},
    {26, 432.1f, 114.5f},
    {27, 432.1f, 162.9f},
    {28, 432.1f, 211.3f},
    {29, 432.1f, 259.7f},
    {30, 492.3f, 260.0f},
    {31, 550.0f, 260.0f},
    {32, 607.6f, 259.4f},
    {33, 665.3f, 258.8f},
    {34, 722.9f, 258.2f},
    {35, 783.5f, 57.8f},
    {36, 550.0f, 64.6f},
    {37, 609.3f, 64.6f},
    {38, 666.1f, 64.6f},
    {39, 722.9f, 64.6f},
    {40, 480.9f, 103.9f},
    {41, 547.0f, 103.9f},
    {42, 591.9f, 103.9f},
    {43, 591.9f, 134.9f},
    {44, 735.2f, 103.9f},
    {45, 832.6f, 103.9f},
    {46, 832.6f, 134.9f},
    {47, 547.0f, 172.5f},
    {48, 656.3f, 172.5f},
    {49, 691.9f, 172.5f},
    {50, 758.9f, 172.5f},
    {51, 547.0f, 221.0f},
    {52, 638.5f, 221.0f},
    {53, 710.6f, 221.0f},
    {54, 797.9f, 221.0f},
    {55, 832.6f, 221.0f},
    {56, 778.4f, 281.3f},
    {57, 778.4f, 281.3f},
    {58, 778.4f, 281.3f},
    {59, 778.4f, 281.3f},
    {60, 778.4f, 281.3f},
    {61, 480.9f, 69.1f},
    {62, 533.4f, 69.1f},
    {63, 578.3f, 69.1f},
    {64, 630.0f, 69.1f},
    {65, 674.1f, 69.1f},
    {66, 720.8f, 69.1f},
    {67, 638.5f, 134.9f},
    {68, 691.1f, 134.9f},
    {69, 797.9f, 103.9f},
    {70, 797.9f, 134.9f},
    {71, 765.7f, 118.8f},
    {72, 512.2f, 138.2f},
    {73, 480.9f, 172.5f},
    {74, 591.9f, 172.5f},
    {75, 797.9f, 172.5f},
    {76, 832.6f, 172.5f},
    {77, 480.9f, 221.0f},
    {78, 778.4f, 281.3f},
    {79, 778.4f, 281.3f},
    {80, 313.4f, 85.9f},
    {81, 325.3f, 85.9f},
    {82, 337.2f, 85.9f},
    {83, 349.0f, 85.9f},
    {84, 360.9f, 85.9f},
    {85, 313.4f, 110.6f},
    {86, 325.3f, 110.6f},
    {87, 337.2f, 110.6f},
    {88, 349.0f, 110.6f},
    {89, 360.9f, 110.6f},
    {90, 301.1f, 85.5f},
    {91, 301.1f, 110.2f},
    {92, 372.3f, 85.5f},
    {93, 372.3f, 110.2f},
    {94, 396.1f, 85.5f},
    {95, 396.1f, 110.2f},
    {96, 307.8f, 44.5f},
    {97, 307.8f, 57.0f},
};
static void clickDev(int index)
{
    const auto& d = kDevXY[index];
    bjMouse(g_win, 0, (int) d.x, (int) d.y, 1);
    bjMouse(g_win, 1, (int) d.x, (int) d.y, 1);
}
// Rotary knob angular drag (Brighton rotary devices).
static void dragKnob(int index, bool up)
{
    const auto& d = kDevXY[index];
    const int cx = (int) d.x, cy = (int) d.y;
    const int r = 3;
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
static void setPanelDev(Ms20Processor& p, int index, float value)
{
    p.syncingToGui = true;
    bjSetDevice(g_win, index, value);
    p.syncingToGui = false;
    setDevRaw(p, index, value);
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRoot = argc > 1 ? argv[1] : ".";
    Ms20Processor proc;
    g_proc = &proc;
    proc.setPlayConfigDetails(2, 2, kSr, kBlock);
    proc.prepareToPlay(kSr, kBlock);

    // --- Defaults = finished preset slot 0 (sounding) -----------
    {
        Ms20Voice::Params d;
        bool ok = true;
        for (int i = 0; i < 79; ++i)
            if (std::abs(rawDev(proc, i) - d.d[(size_t) i]) > 0.001f)
                ok = false;
        std::snprintf(buf, sizeof(buf), "d0=%.0f d16=%.2f d35=%.2f",
                      rawDev(proc, 0), rawDev(proc, 16),
                      rawDev(proc, 35));
        audit("defaults = preset slot0", ok, buf);
    }
    {
        auto x = renderNote(proc, 69, 1.0);
        double r = rms(x, 0.3, 0.9);
        double f = measurePitch(x, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.4f pitch=%.1f", r, f);
        audit("startup sounding A440", r > 0.01
              && std::abs(f - 440.0) < 20.0, buf);
    }
    // Bitmap manifest: every symbol in BinaryData (grey-screen
    // guard; extraction count must equal manifest count).
    {
        int okCount = 0;
        const int total = (int) (sizeof(kBjBitmaps)
                                 / sizeof(kBjBitmaps[0]));
        for (const auto& b : kBjBitmaps)
        {
            int size = 0;
            const char* data = BinaryData::getNamedResource(b.symbol,
                                                            size);
            if (data != nullptr && size > 0)
                ++okCount;
        }
        std::snprintf(buf, sizeof(buf), "%d/%d symbols present",
                      okCount, total);
        audit("bitmap manifest symbols", okCount == total, buf);
    }

    // --- Brighton panel creation --------------------------------
    bjSetMidiCallback(&brightonCb);
    bjInitSynth();
    proc.syncingToGui = true;
    g_win = bjCreate(bitmapRoot);
    proc.syncingToGui = false;
    audit("brighton panel create", g_win != nullptr,
          g_win ? "865x440 ms20App" : "bjCreate failed");
    if (g_win == nullptr)
    {
        std::printf("AUDIT SUMMARY %d/%d passed\n", checks - failures,
                    checks);
        return 1;
    }
    {
        int w = 0, h = 0;
        const uint32_t* fb = bjFramebuffer(&w, &h);
        long nonzero = 0;
        for (int i = 0; i < w * h; ++i)
            if (fb[i] & 0x00ffffffu)
                ++nonzero;
        std::snprintf(buf, sizeof(buf), "%dx%d nonzero=%ld", w, h,
                      nonzero);
        audit("panel framebuffer painted",
              w == 865 && h == 440 && nonzero > 100000, buf);
    }

    // --- Mouse probes: every knob 0..35 --------------------------
    for (int i = 0; i <= 35; ++i)
    {
        const float mid = (i == 0 || i == 2 || i == 4 || i == 6)
                              ? 1.0f : 0.5f;
        setPanelDev(proc, i, mid);
        const float before = rawDev(proc, i);
        dragKnob(i, true);
        const float after = rawDev(proc, i);
        char name[64];
        std::snprintf(name, sizeof(name), "mouse knob %d", i);
        std::snprintf(buf, sizeof(buf), "%.3f -> %.3f", before, after);
        audit(name, std::abs(after - before) > 0.01f, buf);
        setPanelDev(proc, i, mid);
    }
    // Withdrawn dummies 36..39 + dummy jacks: params exist.
    {
        setDevRaw(proc, 38, 1.0f);
        std::snprintf(buf, sizeof(buf), "d38=%.2f", rawDev(proc, 38));
        audit("dummy devices params", rawDev(proc, 38) > 0.99f, buf);
        setDevRaw(proc, 38, 0.0f);
    }

    setupClean(proc);
    auto noteRms = [&](int note, double a, double b) {
        auto x = renderNote(proc, note, 1.0);
        return rms(x, a, b);
    };
    auto notePitch = [&](int note) {
        auto x = renderNote(proc, note, 1.0);
        return measurePitch(x, 0.3, 0.9);
    };
    auto noteBright = [&](int note) {
        auto x = renderNote(proc, note, 1.0);
        return brightness(x, 0.3, 0.9);
    };
    {
        double r = noteRms(69, 0.3, 0.9);
        double f = notePitch(69);
        std::snprintf(buf, sizeof(buf), "rms=%.4f pitch=%.1f", r, f);
        audit("clean baseline A440", r > 0.01
              && std::abs(f - 440.0) < 15.0, buf);
    }

    // --- VCO1 -----------------------------------------------------
    {
        setDevRaw(proc, 0, 0.0f); // triangle
        double bTri = noteBright(69);
        setDevRaw(proc, 0, 1.0f); // saw
        double bSaw = noteBright(69);
        std::snprintf(buf, sizeof(buf), "bright tri=%.3f saw=%.3f",
                      bTri, bSaw);
        audit("VCO1 waveform tri/saw", bSaw > bTri * 1.3, buf);
        setDevRaw(proc, 0, 2.0f); // pulse
        setDevRaw(proc, 1, 0.5f);
        double bSq = noteBright(69);
        setDevRaw(proc, 1, 0.05f);
        double bNarrow = noteBright(69);
        std::snprintf(buf, sizeof(buf), "bright sq=%.3f narrow=%.3f",
                      bSq, bNarrow);
        audit("VCO1 PW knob", bNarrow > bSq * 1.15, buf);
        setDevRaw(proc, 0, 3.0f); // PWM
        setDevRaw(proc, 1, 0.5f);
        setDevRaw(proc, 21, 0.6f);
        auto x = renderNote(proc, 69, 1.5);
        double spread = rmsSpread(x, 0.3, 1.4);
        std::snprintf(buf, sizeof(buf), "rmsSpread=%.4f", spread);
        audit("VCO1 PWM MG sweep", spread > 0.01, buf);
        setupClean(proc);
        setDevRaw(proc, 2, 1.0f); // 16'
        double f1 = notePitch(69);
        setDevRaw(proc, 2, 3.0f); // 4'
        double f3 = notePitch(69);
        std::snprintf(buf, sizeof(buf), "16'=%.1f 4'=%.1f", f1, f3);
        audit("VCO1 scale", std::abs(f1 - 220.0) < 15.0
              && std::abs(f3 - 880.0) < 40.0, buf);
        setupClean(proc);
    }
    // Portamento
    {
        setDevRaw(proc, 3, 0.0f);
        auto x0 = render(proc, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr), juce::MidiMessage::noteOn(1, 81, 0.9f)}});
        double fFast = measurePitch(x0, 0.45, 0.65);
        setupClean(proc);
        setDevRaw(proc, 3, 0.9f);
        auto x1 = render(proc, 1.5,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr), juce::MidiMessage::noteOn(1, 81, 0.9f)}});
        double fSlow = measurePitch(x1, 0.45, 0.65);
        std::snprintf(buf, sizeof(buf), "port0=%.1f port.9=%.1f",
                      fFast, fSlow);
        audit("portamento knob", fFast > 800.0 && fSlow < 700.0, buf);
        setupClean(proc);
    }
    // --- VCO2 -----------------------------------------------------
    {
        setDevRaw(proc, 8, 0.0f);
        setDevRaw(proc, 9, 0.8f);
        setDevRaw(proc, 4, 1.0f); // saw
        double bSaw = noteBright(69);
        setDevRaw(proc, 4, 2.0f); // square
        double bSq = noteBright(69);
        setDevRaw(proc, 4, 3.0f); // pulse
        double bPu = noteBright(69);
        setDevRaw(proc, 4, 0.0f); // ring (VCO1 saw x VCO2 saw)
        setDevRaw(proc, 5, 0.5833f); // +2 semitones-ish
        double bRing = noteBright(69);
        double rRing = noteRms(69, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf),
                      "bright saw=%.3f sq=%.3f pu=%.3f ring=%.3f rms=%.3f",
                      bSaw, bSq, bPu, bRing, rRing);
        audit("VCO2 waveform ring/saw/sq/pu",
              bSaw > 0.05 && bSq > 0.05 && bPu > bSq && rRing > 0.005
              && std::abs(bRing - bSaw) > 0.02, buf);
        setupClean(proc);
        setDevRaw(proc, 8, 0.0f);
        setDevRaw(proc, 9, 0.8f);
        setDevRaw(proc, 5, 1.0f); // +12 st
        double fUp = notePitch(69);
        setDevRaw(proc, 5, 0.0f); // -12 st
        double fDn = notePitch(69);
        std::snprintf(buf, sizeof(buf), "pitch+12=%.1f pitch-12=%.1f",
                      fUp, fDn);
        audit("VCO2 pitch knob", fUp > 800.0 && fDn < 250.0, buf);
        setDevRaw(proc, 5, 0.5f);
        setDevRaw(proc, 6, 0.0f); // 32'
        double f32 = notePitch(69);
        std::snprintf(buf, sizeof(buf), "32' pitch=%.1f", f32);
        audit("VCO2 scale", std::abs(f32 - 110.0) < 10.0, buf);
        setupClean(proc);
        setDevRaw(proc, 7, 1.0f); // master tune +1 st
        double fTune = notePitch(69);
        std::snprintf(buf, sizeof(buf), "pitch=%.1f (~466 exp)", fTune);
        audit("master tune", fTune > 455.0 && fTune < 480.0, buf);
        setupClean(proc);
    }
    // --- Mixer ----------------------------------------------------
    {
        setDevRaw(proc, 8, 0.0f);
        double r0 = noteRms(69, 0.3, 0.9);
        setDevRaw(proc, 9, 0.8f);
        double r2 = noteRms(69, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "mix1=0 rms=%.4f mix2 rms=%.4f",
                      r0, r2);
        audit("mixer VCO1/VCO2 levels", r0 < 0.001 && r2 > 0.01, buf);
        setupClean(proc);
    }
    // --- FM --------------------------------------------------------
    {
        setDevRaw(proc, 10, 1.0f); // FM MG/TEXT
        setDevRaw(proc, 21, 0.5f);
        auto x = renderNote(proc, 69, 1.5);
        double spread = pitchSpread(x, 0.3, 1.4);
        std::snprintf(buf, sizeof(buf), "pitchSpread=%.1f", spread);
        audit("FM MG/TEXT amount", spread > 40.0, buf);
        setupClean(proc);
        setDevRaw(proc, 11, 1.0f); // FM EG1/EXT
        setDevRaw(proc, 24, 0.5f); // EG1 decay
        auto y = renderNote(proc, 69, 1.5);
        double fEarly = measurePitch(y, 0.05, 0.25);
        double fLate = measurePitch(y, 1.1, 1.4);
        std::snprintf(buf, sizeof(buf), "early=%.1f late=%.1f",
                      fEarly, fLate);
        audit("FM EG1/EXT amount", fEarly > fLate * 1.15, buf);
        setupClean(proc);
    }
    // --- Filters ---------------------------------------------------
    {
        setDevRaw(proc, 12, 0.0f);
        double rOpen = noteRms(45, 0.3, 0.9);
        setDevRaw(proc, 12, 0.7f);
        double rHp = noteRms(45, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms open=%.4f hp=%.4f",
                      rOpen, rHp);
        audit("HPF FC knob", rHp < rOpen * 0.6, buf);
        setupClean(proc);
        setDevRaw(proc, 12, 0.45f);
        setDevRaw(proc, 13, 0.0f);
        double b0 = noteBright(57);
        setDevRaw(proc, 13, 0.9f);
        double b1 = noteBright(57);
        double r1 = noteRms(57, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "bright peak0=%.3f peak.9=%.3f rms=%.3f",
                      b0, b1, r1);
        audit("HPF peak knob", std::abs(b1 - b0) > 0.03 && r1 > 0.005,
              buf);
        setupClean(proc);
        setDevRaw(proc, 12, 0.4f);
        setDevRaw(proc, 14, 1.0f); // HPF FcM MG
        setDevRaw(proc, 21, 0.5f);
        auto x = renderNote(proc, 57, 1.5);
        double spread = rmsSpread(x, 0.3, 1.4);
        std::snprintf(buf, sizeof(buf), "rmsSpread=%.4f", spread);
        audit("HPF FcM MG/TEXT", spread > 0.01, buf);
        setupClean(proc);
        setDevRaw(proc, 12, 0.55f);
        setDevRaw(proc, 15, 1.0f); // HPF FcM EG2: opens early
        setDevRaw(proc, 27, 0.4f);
        setDevRaw(proc, 28, 0.0f);
        auto y = renderNote(proc, 45, 1.5);
        double rEarly = rms(y, 0.05, 0.3);
        double rLate = rms(y, 1.1, 1.4);
        std::snprintf(buf, sizeof(buf), "early=%.4f late=%.4f",
                      rEarly, rLate);
        audit("HPF FcM EG2/EXT", rEarly > rLate * 1.5, buf);
        setupClean(proc);
        setDevRaw(proc, 16, 0.25f);
        double bDark = noteBright(69);
        setDevRaw(proc, 16, 0.95f);
        double bOpen = noteBright(69);
        std::snprintf(buf, sizeof(buf), "bright dark=%.3f open=%.3f",
                      bDark, bOpen);
        audit("LPF FC knob", bOpen > bDark * 1.5, buf);
        setupClean(proc);
        setDevRaw(proc, 16, 0.55f);
        setDevRaw(proc, 17, 0.0f);
        double p0 = noteBright(57);
        setDevRaw(proc, 17, 0.95f);
        double p1 = noteBright(57);
        double rp = noteRms(57, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "bright peak0=%.3f peak.95=%.3f rms=%.3f",
                      p0, p1, rp);
        audit("LPF peak knob (scream)", p1 > p0 * 1.2 && rp > 0.005,
              buf);
        setupClean(proc);
        setDevRaw(proc, 16, 0.5f);
        setDevRaw(proc, 18, 1.0f); // LPF FcM MG
        setDevRaw(proc, 21, 0.5f);
        auto z = renderNote(proc, 57, 1.5);
        double spread2 = rmsSpread(z, 0.3, 1.4);
        std::snprintf(buf, sizeof(buf), "rmsSpread=%.4f", spread2);
        audit("LPF FcM MG/TEXT", spread2 > 0.01, buf);
        setupClean(proc);
        setDevRaw(proc, 16, 0.35f);
        setDevRaw(proc, 19, 1.0f); // LPF FcM EG2
        setDevRaw(proc, 27, 0.4f);
        setDevRaw(proc, 28, 0.2f);
        auto w = renderNote(proc, 57, 1.5);
        double wEarly = brightness(w, 0.05, 0.3);
        double wLate = brightness(w, 1.1, 1.4);
        std::snprintf(buf, sizeof(buf), "bright early=%.3f late=%.3f",
                      wEarly, wLate);
        audit("LPF FcM EG2/EXT", wEarly > wLate * 1.2, buf);
        setupClean(proc);
    }
    // --- MG ---------------------------------------------------------
    {
        setDevRaw(proc, 10, 1.0f);
        setDevRaw(proc, 21, 0.5f);
        setDevRaw(proc, 20, 0.0f); // triangle
        auto x0 = renderNote(proc, 69, 1.5);
        double s0 = pitchSpread(x0, 0.3, 1.4);
        setDevRaw(proc, 20, 1.0f); // pulse-shaped
        auto x1 = renderNote(proc, 69, 1.5);
        double s1 = pitchSpread(x1, 0.3, 1.4);
        std::snprintf(buf, sizeof(buf), "spread tri=%.1f pulse=%.1f",
                      s0, s1);
        audit("MG waveform knob", s0 > 40.0 && std::abs(s1 - s0) > 15.0,
              buf);
        setupClean(proc);
        setDevRaw(proc, 18, 1.0f);
        setDevRaw(proc, 16, 0.5f);
        setDevRaw(proc, 21, 0.15f); // slow
        auto y0 = renderNote(proc, 57, 2.0);
        double slow = rmsSpread(y0, 0.3, 1.9);
        setDevRaw(proc, 21, 0.65f); // fast
        auto y1 = renderNote(proc, 57, 2.0);
        double fast = rmsSpread(y1, 0.3, 1.9);
        std::snprintf(buf, sizeof(buf), "spread slow=%.4f fast=%.4f",
                      slow, fast);
        audit("MG freq knob", fast > 0.01 && slow > 0.005, buf);
        setupClean(proc);
    }
    // --- EG1 ---------------------------------------------------------
    {
        setDevRaw(proc, 11, 1.0f);
        setDevRaw(proc, 24, 0.6f);
        setDevRaw(proc, 22, 0.7f); // delay ~1 s
        auto x = renderNote(proc, 69, 2.0);
        double fEarly = measurePitch(x, 0.1, 0.4);
        double fMid = measurePitch(x, 1.1, 1.4);
        std::snprintf(buf, sizeof(buf), "early=%.1f afterDelay=%.1f",
                      fEarly, fMid);
        audit("EG1 delay knob", fMid > fEarly * 1.15, buf);
        setupClean(proc);
        setDevRaw(proc, 11, 1.0f);
        setDevRaw(proc, 23, 0.6f); // slow attack
        setDevRaw(proc, 24, 0.8f);
        auto y = renderNote(proc, 69, 2.0);
        double yEarly = measurePitch(y, 0.05, 0.3);
        double yLate = measurePitch(y, 1.4, 1.9);
        std::snprintf(buf, sizeof(buf), "early=%.1f late=%.1f",
                      yEarly, yLate);
        audit("EG1 attack knob", yLate > yEarly * 1.15, buf);
        setupClean(proc);
        setDevRaw(proc, 11, 1.0f);
        setDevRaw(proc, 24, 0.1f); // fast decay
        auto z0 = renderNote(proc, 69, 1.5);
        double fFast = measurePitch(z0, 0.8, 1.2);
        setDevRaw(proc, 24, 0.8f); // slow decay
        auto z1 = renderNote(proc, 69, 1.5);
        double fSlow = measurePitch(z1, 0.8, 1.2);
        std::snprintf(buf, sizeof(buf), "decayFast=%.1f decaySlow=%.1f",
                      fFast, fSlow);
        audit("EG1 decay knob", fSlow > fFast * 1.15, buf);
        setupClean(proc);
    }
    // --- EG2 ---------------------------------------------------------
    {
        setDevRaw(proc, 25, 0.8f); // hold ~1.3 s at peak
        setDevRaw(proc, 27, 0.1f);
        setDevRaw(proc, 28, 0.0f);
        auto x = renderNote(proc, 69, 2.0);
        double rHold = rms(x, 0.8, 1.1);
        double rAfter = rms(x, 1.7, 1.95);
        std::snprintf(buf, sizeof(buf), "hold=%.4f after=%.4f",
                      rHold, rAfter);
        audit("EG2 hold knob", rHold > 0.02 && rAfter < rHold * 0.3,
              buf);
        setupClean(proc);
        setDevRaw(proc, 26, 0.6f); // slow attack
        auto y = renderNote(proc, 69, 2.0);
        double yEarly = rms(y, 0.02, 0.2);
        double yLate = rms(y, 1.4, 1.9);
        std::snprintf(buf, sizeof(buf), "early=%.4f late=%.4f",
                      yEarly, yLate);
        audit("EG2 attack knob", yLate > yEarly * 2.0, buf);
        setupClean(proc);
        setDevRaw(proc, 27, 0.15f);
        setDevRaw(proc, 28, 0.0f);
        auto z = renderNote(proc, 69, 1.5);
        double zEarly = rms(z, 0.02, 0.2);
        double zLate = rms(z, 1.0, 1.4);
        std::snprintf(buf, sizeof(buf), "early=%.4f late=%.4f",
                      zEarly, zLate);
        audit("EG2 decay knob", zEarly > 0.01 && zLate < zEarly * 0.2,
              buf);
        setupClean(proc);
        setDevRaw(proc, 28, 0.15f);
        double sLo = noteRms(69, 0.5, 0.9);
        setDevRaw(proc, 28, 0.95f);
        double sHi = noteRms(69, 0.5, 0.9);
        std::snprintf(buf, sizeof(buf), "susLo=%.4f susHi=%.4f",
                      sLo, sHi);
        audit("EG2 sustain knob", sHi > sLo * 2.0, buf);
        setupClean(proc);
        setDevRaw(proc, 29, 0.05f);
        auto w0 = render(proc, 1.5,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        double relFast = rms(w0, 0.9, 1.4);
        setDevRaw(proc, 29, 0.7f);
        auto w1 = render(proc, 1.5,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        double relSlow = rms(w1, 0.9, 1.4);
        std::snprintf(buf, sizeof(buf), "relFast=%.4f relSlow=%.4f",
                      relFast, relSlow);
        audit("EG2 release knob", relSlow > relFast * 3.0
              && relSlow > 0.005, buf);
        setupClean(proc);
    }
    // --- ESP knobs (ext sine -> ESP OUT -> EXT IN) ------------------
    auto espSetup = [&]() {
        setupClean(proc);
        setDevRaw(proc, 8, 0.0f);       // VCOs out of mixer
        setDevRaw(proc, 40 + 11, 3.0f); // ESP OUT -> EXT IN
    };
    {
        espSetup();
        setDevRaw(proc, 30, 0.0f);
        auto x0 = render(proc, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 220.0);
        double r0 = rms(x0, 0.3, 0.9);
        setDevRaw(proc, 30, 0.8f);
        auto x1 = render(proc, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 220.0);
        double r1 = rms(x1, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "level0=%.4f level.8=%.4f",
                      r0, r1);
        audit("ESP sig level + ESP OUT->EXT IN", r0 < 0.001
              && r1 > 0.01, buf);
        espSetup();
        setDevRaw(proc, 40 + 11, 0.0f);
        setDevRaw(proc, 40 + 12, 3.0f); // BANDPASS OUT -> EXT IN
        setDevRaw(proc, 30, 0.8f);
        setDevRaw(proc, 31, 0.0f);
        auto y0 = render(proc, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 110.0);
        double yLo = rms(y0, 0.3, 0.9);
        setDevRaw(proc, 31, 0.9f);
        auto y1 = render(proc, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 110.0);
        double yHi = rms(y1, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "lowcut0=%.4f lowcut.9=%.4f",
                      yLo, yHi);
        audit("ESP low cut knob", yHi < yLo * 0.5, buf);
        espSetup();
        setDevRaw(proc, 40 + 11, 0.0f);
        setDevRaw(proc, 40 + 12, 3.0f); // BANDPASS OUT -> EXT IN
        setDevRaw(proc, 30, 0.8f);
        setDevRaw(proc, 32, 1.0f);
        auto z0 = render(proc, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 3000.0);
        double zOpen = rms(z0, 0.3, 0.9);
        setDevRaw(proc, 32, 0.0f);
        auto z1 = render(proc, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 3000.0);
        double zShut = rms(z1, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "highcut1=%.4f highcut0=%.4f",
                      zOpen, zShut);
        audit("ESP high cut + BANDPASS OUT", zShut < zOpen * 0.5, buf);
        // CV adj: ESP CV OUT -> VCO1+2 CV IN, ext 440 tracked
        setupClean(proc);
        setDevRaw(proc, 40 + 13, 11.0f);
        setDevRaw(proc, 30, 0.8f);
        setDevRaw(proc, 33, 0.0f);
        auto c0 = render(proc, 1.5,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 440.0);
        double f0 = measurePitch(c0, 0.8, 1.4);
        setDevRaw(proc, 33, 1.0f);
        auto c1 = render(proc, 1.5,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 440.0);
        double f1 = measurePitch(c1, 0.8, 1.4);
        std::snprintf(buf, sizeof(buf), "cvAdj0=%.1f cvAdj1=%.1f",
                      f0, f1);
        audit("ESP CV adj + CV OUT->VCO CV", f1 > f0 * 1.5, buf);
        // Threshold: ESP TRIG OUT -> AUX TRIG IN, no MIDI note
        setupClean(proc);
        setDevRaw(proc, 40 + 15, 15.0f);
        setDevRaw(proc, 30, 0.9f);
        setDevRaw(proc, 34, 0.95f);
        auto t0 = render(proc, 1.0, {}, 220.0, 0.5f);
        double tr0 = rms(t0, 0.3, 0.9);
        setDevRaw(proc, 34, 0.05f);
        auto t1 = render(proc, 1.0, {}, 220.0, 0.5f);
        double tr1 = rms(t1, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "thrHi=%.4f thrLo=%.4f",
                      tr0, tr1);
        audit("ESP threshold + TRIG OUT->AUX TRIG",
              tr1 > 0.01 && tr0 < tr1 * 0.3, buf);
        setupClean(proc);
    }
    // Volume
    {
        setDevRaw(proc, 35, 0.0f);
        double r0 = noteRms(69, 0.3, 0.9);
        setDevRaw(proc, 35, 0.8f);
        double r1 = noteRms(69, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "vol0=%.4f vol.8=%.4f", r0, r1);
        audit("volume knob", r0 < 0.001 && r1 > 0.01, buf);
        setupClean(proc);
    }

    // --- Patch bay: every output / input measured ------------------
    // MG OUT -> LPF CUTOFF
    {
        setupClean(proc);
        setDevRaw(proc, 16, 0.5f);
        setDevRaw(proc, 21, 0.5f);
        setDevRaw(proc, 40 + 0, 5.0f);
        auto x = renderNote(proc, 57, 1.5);
        double spread = rmsSpread(x, 0.3, 1.4);
        std::snprintf(buf, sizeof(buf), "rmsSpread=%.4f", spread);
        audit("patch MG OUT->LPF cutoff", spread > 0.01, buf);
    }
    // MG PULSE -> VCA GAIN (EG2 sustain 0: gain pulses)
    {
        setupClean(proc);
        setDevRaw(proc, 28, 0.0f);
        setDevRaw(proc, 27, 0.05f);
        setDevRaw(proc, 21, 0.5f);
        setDevRaw(proc, 40 + 1, 6.0f);
        auto x = renderNote(proc, 69, 1.5);
        double spread = rmsSpread(x, 0.3, 1.4);
        double r = rms(x, 0.3, 1.4);
        std::snprintf(buf, sizeof(buf), "rms=%.4f spread=%.4f", r, spread);
        audit("patch MG pulse->VCA gain", r > 0.005 && spread > 0.01,
              buf);
    }
    // ENV1 OUT -> TOTAL (FM knob up)
    {
        setupClean(proc);
        setDevRaw(proc, 10, 1.0f);
        setDevRaw(proc, 24, 0.5f);
        setDevRaw(proc, 40 + 2, 1.0f);
        auto x = renderNote(proc, 69, 1.5);
        double fEarly = measurePitch(x, 0.05, 0.25);
        double fLate = measurePitch(x, 1.1, 1.4);
        std::snprintf(buf, sizeof(buf), "early=%.1f late=%.1f",
                      fEarly, fLate);
        audit("patch ENV1 OUT->TOTAL", fEarly > fLate * 1.15, buf);
    }
    // ENV1 REV OUT -> TOTAL (pitch rises as EG1 decays)
    {
        setupClean(proc);
        setDevRaw(proc, 10, 1.0f);
        setDevRaw(proc, 24, 0.4f);
        setDevRaw(proc, 40 + 3, 1.0f);
        auto x = renderNote(proc, 69, 1.5);
        double fEarly = measurePitch(x, 0.02, 0.15);
        double fLate = measurePitch(x, 1.1, 1.4);
        std::snprintf(buf, sizeof(buf), "early=%.1f late=%.1f",
                      fEarly, fLate);
        audit("patch ENV1 REV->TOTAL", fLate > fEarly * 1.15, buf);
    }
    // ENV2 REV OUT -> LPF CUTOFF (opens as EG2 decays)
    {
        setupClean(proc);
        setDevRaw(proc, 16, 0.3f);
        setDevRaw(proc, 27, 0.4f);
        setDevRaw(proc, 28, 0.0f);
        setDevRaw(proc, 40 + 4, 5.0f);
        auto x = renderNote(proc, 57, 1.5);
        double bEarly = brightness(x, 0.02, 0.2);
        double bLate = brightness(x, 1.1, 1.4);
        std::snprintf(buf, sizeof(buf), "bright early=%.3f late=%.3f",
                      bEarly, bLate);
        audit("patch ENV2 REV->LPF cutoff", bLate > bEarly * 1.3, buf);
    }
    // KBD CV OUT -> VCO2 FREQ (note 81: CV=+1 octave)
    {
        setupClean(proc);
        setDevRaw(proc, 8, 0.0f);
        setDevRaw(proc, 9, 0.8f);
        auto x0 = renderNote(proc, 81, 1.0);
        double f0 = measurePitch(x0, 0.3, 0.9);
        setDevRaw(proc, 40 + 5, 2.0f);
        auto x1 = renderNote(proc, 81, 1.0);
        double f1 = measurePitch(x1, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "unpatched=%.1f patched=%.1f",
                      f0, f1);
        audit("patch KBD CV OUT->VCO2 FREQ", f1 > f0 * 1.7, buf);
    }
    // KBD TRIG OUT -> EG2 TRIG IN (gate still drives EG2)
    {
        setupClean(proc);
        setDevRaw(proc, 40 + 6, 8.0f);
        auto x = render(proc, 1.5,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.6 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        double rOn = rms(x, 0.2, 0.55);
        double rOff = rms(x, 1.1, 1.45);
        std::snprintf(buf, sizeof(buf), "on=%.4f off=%.4f", rOn, rOff);
        audit("patch KBD TRIG OUT->EG2 TRIG",
              rOn > 0.01 && rOff < rOn * 0.3, buf);
    }
    // S&H OUT -> LPF CUTOFF (stepped random cutoff)
    {
        setupClean(proc);
        setDevRaw(proc, 16, 0.5f);
        setDevRaw(proc, 21, 0.6f);
        setDevRaw(proc, 40 + 7, 5.0f);
        auto x = renderNote(proc, 57, 2.0);
        double spread = rmsSpread(x, 0.3, 1.9);
        std::snprintf(buf, sizeof(buf), "rmsSpread=%.4f", spread);
        audit("patch S&H OUT->LPF cutoff", spread > 0.01, buf);
    }
    // VCA OUT -> EXT IN (feedback changes level)
    {
        setupClean(proc);
        double r0 = noteRms(69, 0.3, 0.9);
        setDevRaw(proc, 40 + 8, 3.0f);
        double r1 = noteRms(69, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms plain=%.4f feedback=%.4f",
                      r0, r1);
        audit("patch VCA OUT->EXT IN feedback",
              r1 > 0.005 && std::abs(r1 - r0) > 0.01, buf);
    }
    // PINK / WHITE -> EXT IN
    {
        setupClean(proc);
        setDevRaw(proc, 8, 0.0f);
        setDevRaw(proc, 40 + 9, 3.0f);
        auto xp = renderNote(proc, 69, 1.0);
        double rp = rms(xp, 0.3, 0.9);
        double bp = brightness(xp, 0.3, 0.9);
        setDevRaw(proc, 40 + 9, 0.0f);
        setDevRaw(proc, 40 + 10, 3.0f);
        auto xw = renderNote(proc, 69, 1.0);
        double rw = rms(xw, 0.3, 0.9);
        double bw = brightness(xw, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf),
                      "pink rms=%.3f bright=%.3f white rms=%.3f bright=%.3f",
                      rp, bp, rw, bw);
        audit("patch PINK/WHITE->EXT IN",
              rp > 0.01 && rw > 0.01 && bw > bp, buf);
    }
    // ESP ENV OUT -> VCA GAIN (ext loud, no note, VCO drones)
    {
        setupClean(proc);
        setDevRaw(proc, 40 + 14, 6.0f);
        setDevRaw(proc, 30, 0.9f);
        auto x0 = render(proc, 1.0, {}, 220.0, 0.0f);
        double r0 = rms(x0, 0.3, 0.9);
        auto x1 = render(proc, 1.0, {}, 220.0, 0.6f);
        double r1 = rms(x1, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "silentIn=%.4f loudIn=%.4f",
                      r0, r1);
        audit("patch ESP ENV OUT->VCA gain", r1 > 0.01 && r0 < 0.001,
              buf);
    }
    // Inputs: HPF CUTOFF CV, EG1 CTRL, KBD CV IN, KBD TRIG IN,
    // VCO1+2 CV, S&H CLOCK, S&H IN, VCA IN, AUX CV
    {
        setupClean(proc);
        setDevRaw(proc, 12, 0.4f);
        setDevRaw(proc, 21, 0.5f);
        setDevRaw(proc, 40 + 0, 4.0f); // MG -> HPF cutoff
        auto x = renderNote(proc, 57, 1.5);
        double spread = rmsSpread(x, 0.3, 1.4);
        std::snprintf(buf, sizeof(buf), "rmsSpread=%.4f", spread);
        audit("input HPF cutoff CV", spread > 0.01, buf);
    }
    {
        // ESP TRIG -> EG1 CTRL: ext gate fires EG1 FM, no note
        // gate for EG1 (note held for VCA, EG1 ctrl patched).
        setupClean(proc);
        setDevRaw(proc, 11, 1.0f);
        setDevRaw(proc, 24, 0.5f);
        setDevRaw(proc, 40 + 15, 7.0f);
        setDevRaw(proc, 30, 0.9f);
        setDevRaw(proc, 34, 0.05f);
        auto x = render(proc, 1.5,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}},
            220.0, 0.6f);
        double f = measurePitch(x, 0.05, 0.35);
        std::snprintf(buf, sizeof(buf), "pitch=%.1f (>480 exp)", f);
        audit("input EG1 ctrl in", f > 480.0, buf);
    }
    {
        // ESP CV -> KBD CV IN: pitch follows ext 220 Hz
        setupClean(proc);
        setDevRaw(proc, 40 + 13, 9.0f);
        setDevRaw(proc, 30, 0.8f);
        setDevRaw(proc, 33, 0.5f);
        auto x = render(proc, 1.5,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}},
            220.0, 0.6f);
        double f = measurePitch(x, 0.8, 1.4);
        std::snprintf(buf, sizeof(buf), "pitch=%.1f (~220 exp)", f);
        audit("input KBD CV in (ESP tracking)",
              f > 180.0 && f < 270.0, buf);
    }
    {
        // ESP TRIG -> KBD TRIG IN: ext gate, no MIDI note
        setupClean(proc);
        setDevRaw(proc, 40 + 15, 10.0f);
        setDevRaw(proc, 30, 0.9f);
        setDevRaw(proc, 34, 0.05f);
        auto x = render(proc, 1.0, {}, 220.0, 0.6f);
        double r = rms(x, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.4f", r);
        audit("input KBD trig in", r > 0.01, buf);
    }
    {
        // KBD CV OUT -> VCO1+2 CV IN: note 81 doubles pitch
        setupClean(proc);
        auto x0 = renderNote(proc, 81, 1.0);
        double f0 = measurePitch(x0, 0.3, 0.9);
        setDevRaw(proc, 40 + 5, 11.0f);
        auto x1 = renderNote(proc, 81, 1.0);
        double f1 = measurePitch(x1, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "plain=%.1f patched=%.1f",
                      f0, f1);
        audit("input VCO1+2 CV in", f1 > f0 * 1.7, buf);
        // KBD CV OUT -> AUX CV IN: same octave shift
        setDevRaw(proc, 40 + 5, 16.0f);
        auto x2 = renderNote(proc, 81, 1.0);
        double f2 = measurePitch(x2, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "auxCv pitch=%.1f", f2);
        audit("input aux CV in", f2 > f0 * 1.7, buf);
    }
    {
        // MG PULSE -> S&H CLOCK + S&H -> LPF; PINK -> S&H IN
        setupClean(proc);
        setDevRaw(proc, 16, 0.5f);
        setDevRaw(proc, 21, 0.6f);
        setDevRaw(proc, 40 + 1, 12.0f); // MG pulse -> S&H clock
        setDevRaw(proc, 40 + 7, 5.0f);  // S&H -> LPF cutoff
        auto x = renderNote(proc, 57, 2.0);
        double spread = rmsSpread(x, 0.3, 1.9);
        std::snprintf(buf, sizeof(buf), "rmsSpread=%.4f", spread);
        audit("input S&H clock in", spread > 0.01, buf);
        setDevRaw(proc, 40 + 9, 13.0f); // PINK -> S&H in
        auto y = renderNote(proc, 57, 2.0);
        double spread2 = rmsSpread(y, 0.3, 1.9);
        std::snprintf(buf, sizeof(buf), "rmsSpread=%.4f", spread2);
        audit("input S&H in (pink)", spread2 > 0.005, buf);
    }
    {
        // WHITE -> VCA IN (noise through VCA, filters bypassed)
        setupClean(proc);
        setDevRaw(proc, 16, 0.1f); // LPF nearly shut: normal path dark
        setDevRaw(proc, 40 + 10, 14.0f);
        auto x = renderNote(proc, 69, 1.0);
        double r = rms(x, 0.3, 0.9);
        double b = brightness(x, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.3f bright=%.3f", r, b);
        audit("input VCA in", r > 0.01 && b > 0.3, buf);
    }
    {
        // WHITE -> ESP SIG IN, ESP OUT -> EXT IN (ESP fed by patch)
        setupClean(proc);
        setDevRaw(proc, 8, 0.0f);
        setDevRaw(proc, 40 + 10, 17.0f);
        setDevRaw(proc, 40 + 11, 3.0f);
        setDevRaw(proc, 30, 0.8f);
        auto x = renderNote(proc, 69, 1.0);
        double r = rms(x, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.4f", r);
        audit("input ESP sig in (patched)", r > 0.01, buf);
        setupClean(proc);
    }

    // --- MIDI behaviour ---------------------------------------------
    {
        setupClean(proc);
        auto x = render(proc, 1.5,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.3 * kSr), juce::MidiMessage::noteOn(1, 57, 0.9f)},
             {(int) (0.7 * kSr), juce::MidiMessage::noteOff(1, 57)}});
        double fMid = measurePitch(x, 0.4, 0.65);
        double fBack = measurePitch(x, 0.9, 1.3);
        std::snprintf(buf, sizeof(buf), "mid=%.1f back=%.1f",
                      fMid, fBack);
        audit("last-note + fallback",
              std::abs(fMid - 220.0) < 15.0
              && std::abs(fBack - 440.0) < 20.0, buf);
        auto y = render(proc, 1.5,
            {{0, juce::MidiMessage::pitchWheel(1, 16383)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double fBend = measurePitch(y, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "pitch=%.1f (~494 exp)", fBend);
        audit("pitch wheel +2st", fBend > 475.0 && fBend < 515.0, buf);
        setupClean(proc);
        setDevRaw(proc, 21, 0.5f);
        auto z = render(proc, 1.5,
            {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double spread = pitchSpread(z, 0.3, 1.4);
        std::snprintf(buf, sizeof(buf), "pitchSpread=%.1f", spread);
        audit("mod wheel MG vibrato", spread > 15.0, buf);
        setupClean(proc);
        // Sustain pedal holds gate after note-off
        auto s = render(proc, 1.5,
            {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 69)},
             {(int) (1.0 * kSr),
              juce::MidiMessage::controllerEvent(1, 64, 0)}});
        double rPedal = rms(s, 0.6, 0.95);
        double rAfter = rms(s, 1.25, 1.45);
        std::snprintf(buf, sizeof(buf), "pedal=%.4f after=%.4f",
                      rPedal, rAfter);
        audit("sustain pedal", rPedal > 0.01
              && rAfter < rPedal * 0.5, buf);
        setupClean(proc);
        auto c = render(proc, 1.5,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.5 * kSr),
              juce::MidiMessage::controllerEvent(1, 120, 0)}});
        double rBefore = rms(c, 0.2, 0.45);
        double rPanic = rms(c, 0.7, 1.2);
        std::snprintf(buf, sizeof(buf), "before=%.4f panic=%.4f",
                      rBefore, rPanic);
        audit("CC120 panic", rBefore > 0.01 && rPanic < 0.001, buf);
        setupClean(proc);
    }

    // --- Mouse patch bay (ms20IOSelect) -----------------------------
    {
        setupClean(proc);
        // Sync panel knobs so memory save below is coherent.
        for (int i = 0; i <= 35; ++i)
            setPanelDev(proc, i, rawDev(proc, i));
        clickDev(40); // MG OUT jack
        clickDev(65); // LPF CUTOFF jack (input op 5)
        std::snprintf(buf, sizeof(buf), "d40=%.0f (5 exp)",
                      rawDev(proc, 40));
        audit("mouse patch MG->LPF cutoff", rawDev(proc, 40) == 5.0f,
              buf);
        clickDev(40); // re-click connected output: clear
        std::snprintf(buf, sizeof(buf), "d40=%.0f (0 exp)",
                      rawDev(proc, 40));
        audit("mouse patch clear output", rawDev(proc, 40) == 0.0f,
              buf);
        clickDev(50); // WHITE out
        clickDev(63); // EXT IN (op 3)
        bool linked = rawDev(proc, 50) == 3.0f;
        clickDev(63); // click input alone: clear its link
        std::snprintf(buf, sizeof(buf), "linked=%d d50=%.0f",
                      (int) linked, rawDev(proc, 50));
        audit("mouse patch clear via input",
              linked && rawDev(proc, 50) == 0.0f, buf);
    }
    // --- Memory mouse: save/load/FRE/up-down/persistence ------------
    {
        setupClean(proc);
        for (int i = 0; i <= 35; ++i)
            setPanelDev(proc, i, rawDev(proc, i));
        // Bristol digit entry accumulates into synth->location
        // (location = location*10 + digit, reset to digit at
        // >=1000; load/save do not reset it -- verbatim
        // ms20Memory). Track it through this sequence.
        setPanelDev(proc, 16, 0.42f);
        clickDev(87); // digit 7: location 0 -> 7
        clickDev(91); // SAVE slot 7
        setPanelDev(proc, 16, 0.9f);
        clickDev(90); // LOAD slot 7 (location still 7)
        std::snprintf(buf, sizeof(buf), "d16=%.3f (0.42 exp)",
                      rawDev(proc, 16));
        audit("memory save/recall mouse",
              std::abs(rawDev(proc, 16) - 0.42f) < 0.02f, buf);
        // FRE: slot 500 empty, load does nothing.
        // location 7 -> 75 -> 750 -> 0 -> 5 -> 50 -> 500
        clickDev(85); clickDev(80); clickDev(80);
        clickDev(85); clickDev(80); clickDev(80);
        clickDev(90);
        std::snprintf(buf, sizeof(buf), "d16=%.3f (unchanged exp)",
                      rawDev(proc, 16));
        audit("memory FRE empty slot",
              std::abs(rawDev(proc, 16) - 0.42f) < 0.02f, buf);
        // Up scan from slot 4 -> next occupied is 7 (d16=0.42);
        // slot 4 is the noise preset (d16=0.6, patch d50=3).
        clickDev(84); // digit 4: 5004 >= 1000, location = 4
        clickDev(90); // load slot 4
        float slot4d16 = rawDev(proc, 16);
        float slot4patch = rawDev(proc, 50);
        clickDev(96); // display 1 = memory up (dispatch c=3)
        std::snprintf(buf, sizeof(buf),
                      "slot4 d16=%.2f patch=%.0f up d16=%.3f",
                      slot4d16, slot4patch, rawDev(proc, 16));
        audit("memory preset4 + up scan",
              std::abs(slot4d16 - 0.6f) < 0.02f
              && slot4patch == 3.0f
              && std::abs(rawDev(proc, 16) - 0.42f) < 0.02f, buf);
        clickDev(97); // display 2 = memory down -> slot 4 again
        std::snprintf(buf, sizeof(buf), "d16=%.3f patch=%.0f",
                      rawDev(proc, 16), rawDev(proc, 50));
        audit("memory down scan",
              std::abs(rawDev(proc, 16) - 0.6f) < 0.02f
              && rawDev(proc, 50) == 3.0f, buf);
        // Factory presets 0..3 load + audible (2 = PWM lead).
        // location 4 -> 45 -> 450 -> 0 -> 2
        clickDev(85); clickDev(80); clickDev(80); clickDev(82);
        clickDev(90); // slot 2
        auto x = renderNote(proc, 69, 1.0);
        double r = rms(x, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "preset2 rms=%.4f d0=%.0f",
                      r, rawDev(proc, 0));
        audit("memory preset2 audible", r > 0.01
              && rawDev(proc, 0) == 3.0f, buf);
        // location 2 -> 25 -> 250 -> 0
        clickDev(85); clickDev(80); clickDev(80);
        clickDev(90); // slot 0
        std::snprintf(buf, sizeof(buf), "d16=%.2f (0.75 exp)",
                      rawDev(proc, 16));
        audit("memory preset0 recall",
              std::abs(rawDev(proc, 16) - 0.75f) < 0.02f, buf);
        // Host state persistence incl. memory slots + patches.
        setDevRaw(proc, 16, 0.33f);
        juce::MemoryBlock state;
        proc.getStateInformation(state);
        Ms20Processor proc2;
        proc2.setPlayConfigDetails(2, 2, kSr, kBlock);
        proc2.prepareToPlay(kSr, kBlock);
        proc2.setStateInformation(state.getData(),
                                  (int) state.getSize());
        std::snprintf(buf, sizeof(buf), "d16=%.3f (0.33 exp)",
                      rawDev(proc2, 16));
        audit("state persistence params",
              std::abs(rawDev(proc2, 16) - 0.33f) < 0.01f, buf);
        std::vector<float> slots((size_t) BJ_MEMORY_SLOTS
                                 * BJ_MEMORY_ACTIVE);
        std::vector<unsigned char> occ((size_t) BJ_MEMORY_SLOTS);
        bjMemoryExport(slots.data(), occ.data());
        std::snprintf(buf, sizeof(buf), "slot7 occ=%d slot0 occ=%d",
                      (int) occ[7], (int) occ[0]);
        audit("memory slots persisted", occ[7] && occ[0], buf);
    }
    // --- Panel keyboard + mods wheels (mouse) -----------------------
    {
        setupClean(proc);
        for (int i = 0; i <= 35; ++i)
            setPanelDev(proc, i, rawDev(proc, i));
        // White key in keyboard panel (x 121..848, y 308..440).
        bjMouse(g_win, 0, 400, 400, 1);
        bjMouse(g_win, 1, 400, 400, 1);
        auto x = render(proc, 0.8, {});
        double rOn = rms(x, 0.1, 0.7);
        bjMouse(g_win, 0, 400, 400, 1); // toggle off (momentary
        bjMouse(g_win, 1, 400, 400, 1); // editor does this on up)
        render(proc, 0.8, {});
        auto y = render(proc, 0.8, {});
        double rOff = rms(y, 0.3, 0.7);
        std::snprintf(buf, sizeof(buf), "keyOn rms=%.4f keyOff=%.4f",
                      rOn, rOff);
        audit("panel keyboard mouse", rOn > 0.005 && rOff < 0.005,
              buf);
        // Pitch wheel (Mods panel x~49,y~368): brightonMS20.c
        // newmods carry BRIGHTON_REVERSE, so dragging DOWN
        // bends up (verbatim Bristol panel behaviour).
        bjMouse(g_win, 0, 49, 368, 1);
        for (int i = 1; i <= 6; ++i)
            bjMouse(g_win, 2, 49, 368 + i * 8, 1);
        auto z = renderNote(proc, 69, 1.0);
        double fBend = measurePitch(z, 0.3, 0.9);
        bjMouse(g_win, 1, 49, 416, 1);
        std::snprintf(buf, sizeof(buf), "pitch=%.1f (bent up exp)",
                      fBend);
        audit("panel pitch wheel mouse", fBend > 455.0, buf);
        setupClean(proc);
        // Mod wheel: drag down (BRIGHTON_REVERSE) -> MG vibrato.
        setDevRaw(proc, 21, 0.5f);
        bjMouse(g_win, 0, 87, 368, 1);
        for (int i = 1; i <= 6; ++i)
            bjMouse(g_win, 2, 87, 368 + i * 8, 1);
        bjMouse(g_win, 1, 87, 416, 1);
        auto w = renderNote(proc, 69, 1.5);
        double spread = pitchSpread(w, 0.3, 1.4);
        std::snprintf(buf, sizeof(buf), "pitchSpread=%.1f", spread);
        audit("panel mod wheel mouse", spread > 10.0, buf);
        setupClean(proc);
    }

    std::printf("AUDIT SUMMARY %d/%d passed\n", checks - failures,
                checks);
    return failures == 0 ? 0 : 1;
}
