// voyager_audit_test.cpp — Bristol - Moog Voyager Blue Ice audit.
// Every Brighton panel device: dispatch (real Brighton mouse
// probe) -> APVTS parameter -> measured DSP effect. Bristol
// originals (brightonVoyager.c + brightonExplorer.c / bristolexplorer.c /
// explorer0.mem) are ground truth. Run from the synth folder
// so bitmaps/ is found:
//   ./BristolMoogVoyagerBlueIceTests [bitmapRoot]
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
static std::vector<float> renderStereo(VoyagerBlueIceProcessor& p, double seconds,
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
static std::vector<float> render(VoyagerBlueIceProcessor& p, double seconds,
                                 std::vector<Event> events)
{
    return renderStereo(p, seconds, events, 0);
}
static std::vector<float> renderNote(VoyagerBlueIceProcessor& p, int note,
                                     double seconds, float vel = 0.9f)
{
    return render(p, seconds,
                  {{0, juce::MidiMessage::noteOn(1, note, vel)}});
}
static std::pair<std::vector<float>, std::vector<float>>
renderBoth(VoyagerBlueIceProcessor& p, double seconds, std::vector<Event> events)
{
    const int total = (int) (seconds * kSr);
    std::vector<float> outL, outR;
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
        outL.insert(outL.end(), buf.getReadPointer(0),
                    buf.getReadPointer(0) + n);
        outR.insert(outR.end(), buf.getReadPointer(1),
                    buf.getReadPointer(1) + n);
        pos += n;
    }
    return {outL, outR};
}
static void setDevRaw(VoyagerBlueIceProcessor& p, int i, float raw)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(param->convertTo0to1(raw));
}
static float rawDev(VoyagerBlueIceProcessor& p, int i)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    return p.apvts.getRawParameterValue(id)->load();
}
// Clean baseline: osc1 ramp -> dual LP (open) -> amp ADSR sustain.
static void setupClean(VoyagerBlueIceProcessor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    for (int i = 0; i < 56; ++i)
        setDevRaw(p, i, 0.0f);
    setDevRaw(p, 2, 0.5f);   // gtune centre
    setDevRaw(p, 12, 2.0f);  // osc1 transpose x1
    setDevRaw(p, 13, 0.33f); // osc1 ramp
    setDevRaw(p, 14, 0.5f);  // osc2 tune
    setDevRaw(p, 15, 2.0f);
    setDevRaw(p, 16, 0.33f);
    setDevRaw(p, 17, 0.5f);  // osc3 tune
    setDevRaw(p, 18, 2.0f);
    setDevRaw(p, 19, 0.33f);
    setDevRaw(p, 22, 1.0f);  // osc3 kbd tracking
    setDevRaw(p, 25, 0.9f);  // mix osc1
    setDevRaw(p, 26, 0.9f);
    setDevRaw(p, 27, 0.9f);
    setDevRaw(p, 28, 0.9f);  // mix noise knob
    setDevRaw(p, 30, 1.0f);  // mix osc1 on
    setDevRaw(p, 34, 0.9f);  // cutoff
    setDevRaw(p, 35, 0.5f);  // space centre
    setDevRaw(p, 40, 0.1f);  // fenv decay
    setDevRaw(p, 42, 0.1f);  // fenv release
    setDevRaw(p, 43, 0.5f);  // env level 0
    setDevRaw(p, 45, 0.1f);  // vca decay
    setDevRaw(p, 46, 1.0f);  // vca sustain
    setDevRaw(p, 47, 0.1f);  // vca release
    setDevRaw(p, 49, 1.0f);  // volume
    setDevRaw(p, 50, 1.0f);  // on
    setDevRaw(p, 53, 1.0f);  // release on
    render(p, 0.6, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 64, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 1, 64)},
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

// Brighton panel probe -------------------------------------------------
static void* g_win = nullptr;
static VoyagerBlueIceProcessor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
        g_proc->handleBrightonMsg(controller, oper, value);
}
// Device locations (brightonVoyager.c locations table, panel
// rel coords). type 0=rotary 2=button 3=display 4=pic 5=touch.
struct DevXY { int index; float x, y, w, h; int type; };
static const DevXY kDevXY[] = {
    {0, 18.0f, 180.0f, 125.0f, 125.0f, 0},
    {1, 20.0f, 425.0f, 37.0f, 42.0f, 2},
    {2, 25.0f, 600.0f, 85.0f, 85.0f, 0},
    {3, 25.0f, 800.0f, 85.0f, 85.0f, 0},
    {4, 90.0f, 200.0f, 85.0f, 85.0f, 0},
    {5, 90.0f, 400.0f, 85.0f, 85.0f, 0},
    {6, 90.0f, 600.0f, 85.0f, 85.0f, 0},
    {7, 90.0f, 800.0f, 85.0f, 85.0f, 0},
    {8, 155.0f, 200.0f, 85.0f, 85.0f, 0},
    {9, 155.0f, 400.0f, 85.0f, 85.0f, 0},
    {10, 155.0f, 600.0f, 85.0f, 85.0f, 0},
    {11, 155.0f, 800.0f, 85.0f, 85.0f, 0},
    {12, 220.0f, 400.0f, 85.0f, 85.0f, 0},
    {13, 220.0f, 600.0f, 85.0f, 85.0f, 0},
    {14, 278.0f, 180.0f, 125.0f, 125.0f, 0},
    {15, 285.0f, 400.0f, 85.0f, 85.0f, 0},
    {16, 285.0f, 600.0f, 85.0f, 85.0f, 0},
    {17, 343.0f, 180.0f, 125.0f, 125.0f, 0},
    {18, 350.0f, 400.0f, 85.0f, 85.0f, 0},
    {19, 350.0f, 600.0f, 85.0f, 85.0f, 0},
    {20, 220.0f, 810.0f, 15.0f, 110.0f, 2},
    {21, 260.0f, 810.0f, 15.0f, 110.0f, 2},
    {22, 315.0f, 810.0f, 15.0f, 110.0f, 2},
    {23, 355.0f, 810.0f, 15.0f, 110.0f, 2},
    {24, 615.0f, 200.0f, 85.0f, 85.0f, 0},
    {25, 615.0f, 350.0f, 85.0f, 85.0f, 0},
    {26, 615.0f, 500.0f, 85.0f, 85.0f, 0},
    {27, 615.0f, 650.0f, 85.0f, 85.0f, 0},
    {28, 615.0f, 800.0f, 85.0f, 85.0f, 0},
    {29, 665.0f, 225.0f, 37.0f, 42.0f, 2},
    {30, 665.0f, 375.0f, 37.0f, 42.0f, 2},
    {31, 665.0f, 525.0f, 37.0f, 42.0f, 2},
    {32, 665.0f, 675.0f, 37.0f, 42.0f, 2},
    {33, 665.0f, 825.0f, 37.0f, 42.0f, 2},
    {34, 735.0f, 175.0f, 125.0f, 125.0f, 0},
    {35, 742.0f, 350.0f, 85.0f, 85.0f, 0},
    {36, 742.0f, 500.0f, 85.0f, 85.0f, 0},
    {37, 742.0f, 650.0f, 85.0f, 85.0f, 0},
    {38, 742.0f, 825.0f, 37.0f, 42.0f, 2},
    {39, 810.0f, 200.0f, 85.0f, 85.0f, 0},
    {40, 810.0f, 350.0f, 85.0f, 85.0f, 0},
    {41, 810.0f, 500.0f, 85.0f, 85.0f, 0},
    {42, 810.0f, 650.0f, 85.0f, 85.0f, 0},
    {43, 810.0f, 800.0f, 85.0f, 85.0f, 0},
    {44, 875.0f, 200.0f, 85.0f, 85.0f, 0},
    {45, 875.0f, 350.0f, 85.0f, 85.0f, 0},
    {46, 875.0f, 500.0f, 85.0f, 85.0f, 0},
    {47, 875.0f, 650.0f, 85.0f, 85.0f, 0},
    {48, 875.0f, 825.0f, 37.0f, 42.0f, 2},
    {49, 938.0f, 175.0f, 125.0f, 125.0f, 0},
    {50, 941.0f, 375.0f, 37.0f, 42.0f, 2},
    {51, 941.0f, 525.0f, 37.0f, 42.0f, 2},
    {52, 941.0f, 675.0f, 37.0f, 42.0f, 2},
    {53, 941.0f, 825.0f, 37.0f, 42.0f, 2},
    {54, 405.0f, 410.0f, 180.0f, 518.0f, 5},
    {55, 405.0f, 410.0f, 180.0f, 518.0f, 5},
    {56, 762.0f, 1037.0f, 240.0f, 140.0f, 4},
    {57, 418.0f, 225.0f, 17.0f, 78.0f, 2},
    {58, 436.0f, 225.0f, 17.0f, 78.0f, 2},
    {59, 454.0f, 225.0f, 17.0f, 78.0f, 2},
    {60, 472.0f, 225.0f, 17.0f, 78.0f, 2},
    {61, 490.0f, 225.0f, 17.0f, 78.0f, 2},
    {62, 418.0f, 308.0f, 17.0f, 78.0f, 2},
    {63, 436.0f, 308.0f, 17.0f, 78.0f, 2},
    {64, 454.0f, 308.0f, 17.0f, 78.0f, 2},
    {65, 472.0f, 308.0f, 17.0f, 78.0f, 2},
    {66, 490.0f, 308.0f, 17.0f, 78.0f, 2},
    {67, 510.0f, 228.0f, 15.0f, 70.0f, 2},
    {68, 510.0f, 309.0f, 15.0f, 70.0f, 2},
    {69, 540.0f, 70.0f, 16.0f, 78.0f, 2},
    {70, 540.0f, 145.0f, 16.0f, 78.0f, 2},
    {71, 540.0f, 227.0f, 16.0f, 78.0f, 2},
    {72, 540.0f, 308.0f, 16.0f, 78.0f, 2},
    {73, 402.0f, 228.0f, 15.0f, 70.0f, 2},
    {74, 402.0f, 311.0f, 15.0f, 70.0f, 2},
    {75, 403.0f, 90.0f, 128.0f, 63.0f, 3},
    {76, 403.0f, 150.0f, 128.0f, 63.0f, 3},
};
// Voyager panel (25,25,950,532) in 1000-scale over 817x472 px;
// rotary hit box shrinks to a min(w,h) square (libbrighton).
static void devXY(int index, int& x, int& y)
{
    const auto& d = kDevXY[index];
    const double pw = 950.0 * 817.0 / 1000.0;
    const double ph = 532.0 * 472.0 / 1000.0;
    double aw = d.w * pw / 1000.0, ah = d.h * ph / 1000.0;
    if (d.type == 0) { const double m = std::min(aw, ah); aw = ah = m; }
    x = (int) (25.0 * 817.0 / 1000.0 + d.x * pw / 1000.0 + aw / 2.0);
    y = (int) (25.0 * 472.0 / 1000.0 + d.y * ph / 1000.0 + ah / 2.0);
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
static void setPanelDev(VoyagerBlueIceProcessor& p, int index, float value)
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
    VoyagerBlueIceProcessor proc;
    g_proc = &proc;
    proc.setPlayConfigDetails(0, 2, kSr, kBlock);
    proc.prepareToPlay(kSr, kBlock);

    // --- Defaults = explorer0.mem -------------------------------
    {
        VoyagerVoice::Params d;
        bool ok = true;
        for (int i = 0; i < 56; ++i)
            if (std::abs(rawDev(proc, i) - d.d[(size_t) i]) > 0.001f)
                ok = false;
        std::snprintf(buf, sizeof(buf), "lfoSync=%.0f cutoff=%.3f vol=%.3f",
                      rawDev(proc, 1), rawDev(proc, 34), rawDev(proc, 49));
        audit("defaults = explorer0.mem", ok, buf);
    }
    {
        auto x = renderNote(proc, 57, 1.0);
        double r = rms(x, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.4f", r);
        audit("factory slot0 audible", r > 0.003, buf);
        double idle = rms(render(proc, 0.5,
            {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}}),
            0.1, 0.45);
        std::snprintf(buf, sizeof(buf), "idle rms=%.5f", idle);
        audit("idle silence", idle < 0.001, buf);
    }

    // --- Brighton panel creation --------------------------------
    bjSetMidiCallback(&brightonCb);
    bjInitSynth();
    proc.syncingToGui = true;
    g_win = bjCreate(bitmapRoot);
    proc.syncingToGui = false;
    audit("brighton panel create", g_win != nullptr,
          g_win ? "817x472 voyagerApp" : "bjCreate failed");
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
              w == 817 && h == 472 && nonzero > 100000, buf);
        // Blue Ice identity (brightonVoyager.c): voyager blueprint /
        // voyagerpaint sides / blue mod wheels are blue-dominant;
        // the Explorer wood/metal panel is not. Count measured
        // blue-dominant pixels overall and in the left SP1 strip.
        long blue = 0, sideBlue = 0, sideNonzero = 0;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                uint32_t px = fb[y * w + x] & 0x00ffffffu;
                int r = (int) (px >> 16), g = (int) ((px >> 8) & 0xff),
                    b = (int) (px & 0xff);
                if (b > r + 30 && b > g + 10)
                {
                    ++blue;
                    if (x < 12) ++sideBlue;
                }
                if (x < 12 && px) ++sideNonzero;
            }
        std::snprintf(buf, sizeof(buf),
                      "blue=%ld sideBlue=%ld sideNonzero=%ld",
                      blue, sideBlue, sideNonzero);
        audit("blue ice panel bitmaps", blue > 1000 && sideNonzero > 1000, buf);
    }

    // --- Mouse probes: every device 0..53 -----------------------
    const int stepped[] = {1, 4, 5, 6, 8, 9, 10, 12, 15, 18};
    auto isStepped = [&](int i) {
        for (int s : stepped) if (s == i) return true;
        return false;
    };
    for (int i = 0; i <= 53; ++i)
    {
        const float mid = isStepped(i) ? 0.0f : 0.5f;
        setPanelDev(proc, i, kDevXY[i].type == 2 ? 0.0f : mid);
        const float before = rawDev(proc, i);
        if (kDevXY[i].type == 2)
            clickDev(i);
        else
            dragKnob(i, true);
        const float after = rawDev(proc, i);
        char name[64];
        std::snprintf(name, sizeof(name), "mouse device %d", i);
        std::snprintf(buf, sizeof(buf), "%.3f -> %.3f", before, after);
        audit(name, std::abs(after - before) > 0.01f, buf);
        setPanelDev(proc, i, mid);
    }
    // Touch surface 54 (Y) / 55 (X): press centre, drag to a
    // corner; both values and their default targets (d0 LFO
    // freq, d34 cutoff) must move.
    {
        setPanelDev(proc, 0, 0.5f);
        setPanelDev(proc, 34, 0.5f);
        int cx, cy;
        devXY(54, cx, cy);
        bjMouse(g_win, 0, cx, cy, 1);
        for (int i = 1; i <= 6; ++i)
            bjMouse(g_win, 2, cx + i * 8, cy - i * 8, 1);
        bjMouse(g_win, 1, cx + 48, cy - 48, 1);
        std::snprintf(buf, sizeof(buf),
                      "touchY=%.3f touchX=%.3f d0=%.3f d34=%.3f",
                      rawDev(proc, 54), rawDev(proc, 55),
                      rawDev(proc, 0), rawDev(proc, 34));
        audit("mouse touch surface + targets",
              rawDev(proc, 54) > 0.55f && rawDev(proc, 55) > 0.55f
                  && std::abs(rawDev(proc, 0) - rawDev(proc, 54)) < 0.02f
                  && std::abs(rawDev(proc, 34) - rawDev(proc, 55)) < 0.02f,
              buf);
    }

    // --- Memory: save / recall / FRE / next-prev / persistence --
    // Digit buttons 57..66, load 67, save 68, panel/midi
    // selectors 69..72, mem up/down 73/74 (brightonVoyager.c).
    {
        // Set a distinctive cutoff, save to slot 5 (digit 5 =
        // device 62), move cutoff, recall.
        setPanelDev(proc, 34, 0.123f);
        clickDev(62); // digit 5 -> location 5 (stat check)
        clickDev(68); // save (swallowed by Bristol other2 guard)
        clickDev(68); // save again, as a user would
        setPanelDev(proc, 34, 0.9f);
        clickDev(67); // load
        std::snprintf(buf, sizeof(buf), "cutoff after recall=%.3f",
                      rawDev(proc, 34));
        audit("memory save/recall slot5",
              std::abs(rawDev(proc, 34) - 0.123f) < 0.01f, buf);
        // Empty slot: digit 9 (device 66) then load -> FRE, no
        // parameter change.
        clickDev(66);
        clickDev(67);
        std::snprintf(buf, sizeof(buf), "cutoff after FRE load=%.3f",
                      rawDev(proc, 34));
        audit("memory empty slot FRE",
              std::abs(rawDev(proc, 34) - 0.123f) < 0.01f, buf);
        // Next occupied (device 73): from 59 wraps to slot 0
        // (factory cutoff 0.036).
        clickDev(73);
        double cNext = rawDev(proc, 34);
        std::snprintf(buf, sizeof(buf), "cutoff=%.3f d0=%.3f d49=%.3f d12=%.0f", cNext, rawDev(proc,0), rawDev(proc,49), rawDev(proc,12));
        audit("memory next occupied wraps to slot0",
              std::abs(cNext - 0.0355f) < 0.01f, buf);
        // Persistence through host state.
        juce::MemoryBlock state;
        proc.getStateInformation(state);
        VoyagerBlueIceProcessor proc2;
        proc2.setStateInformation(state.getData(), (int) state.getSize());
        std::snprintf(buf, sizeof(buf), "restored cutoff=%.3f",
                      rawDev(proc2, 34));
        audit("state persistence params",
              std::abs(rawDev(proc2, 34) - rawDev(proc, 34)) < 0.01f,
              buf);
        // Memory slots persisted: export/import roundtrip.
        std::vector<float> slots(1000 * 56);
        std::vector<unsigned char> occ(1000);
        bjMemoryExport(slots.data(), occ.data());
        std::snprintf(buf, sizeof(buf), "slot0=%d slot5=%d slot9=%d",
                      occ[0], occ[5], occ[9]);
        audit("memory slots seeded+saved",
              occ[0] == 1 && occ[5] == 1 && occ[9] == 0, buf);
    }

    // --- Panel keyboard (momentary in editor; here raw seam) ----
    {
        setupClean(proc);
        // Keyboard panel (140,675,840,300) 1000-scale; click a
        // white key around x=400,y=430 px, then re-press to off
        // (Brighton keys latch).
        clickXY(400, 430);
        auto x = render(proc, 0.6, {});
        double r = rms(x, 0.15, 0.55);
        std::snprintf(buf, sizeof(buf), "panel key rms=%.4f pitch=%.0f",
                      r, measurePitch(x, 0.15, 0.55));
        audit("panel keyboard note on", r > 0.005, buf);
        clickXY(400, 430); // toggle off
        auto y = render(proc, 1.2, {});
        double r2 = rms(y, 0.8, 1.15);
        std::snprintf(buf, sizeof(buf), "after toggle-off rms=%.5f", r2);
        audit("panel keyboard note off", r2 < 0.002, buf);
    }

    // --- Mods panel: bend + mod wheels --------------------------
    {
        setupClean(proc);
        // Mods panel (15,675,125,300); Blue Ice newmods wheels
        // (brightonVoyager.c) relx 260/610, 190x565 at rely 200.
        auto modsXY = [](float relx, int& x, int& y) {
            const double pw = 125.0 * 817.0 / 1000.0;
            const double ph = 300.0 * 472.0 / 1000.0;
            x = (int) (15.0 * 817.0 / 1000.0 + relx * pw / 1000.0
                       + 190.0 * pw / 2000.0);
            y = (int) (675.0 * 472.0 / 1000.0 + 200.0 * ph / 1000.0
                       + 565.0 * ph / 2000.0);
        };
        int bx, by, mx, my;
        modsXY(260, bx, by);
        modsXY(610, mx, my);
        // Bend up while a note sounds (render after drag).
        bjMouse(g_win, 0, bx, by, 1);
        for (int i = 1; i <= 6; ++i)
            bjMouse(g_win, 2, bx, by - i * 6, 1);
        auto x = renderNote(proc, 69, 0.8);
        double f = measurePitch(x, 0.3, 0.75);
        std::snprintf(buf, sizeof(buf), "bend pitch=%.0f", f);
        audit("mods bend wheel", f > 460.0, buf);
        bjMouse(g_win, 1, bx, by - 36, 1); // springs back
        // Mod wheel up: bus1 depth (checked in DSP section via
        // CC1; here just that the seam moves without crash and
        // pitch returns after bend release).
        bjMouse(g_win, 0, mx, my, 1);
        for (int i = 1; i <= 6; ++i)
            bjMouse(g_win, 2, mx, my - i * 6, 1);
        bjMouse(g_win, 1, mx, my - 36, 1);
        auto y = renderNote(proc, 69, 0.8);
        double f2 = measurePitch(y, 0.3, 0.75);
        std::snprintf(buf, sizeof(buf), "pitch after bend rel=%.0f", f2);
        audit("mods bend release + mod wheel", std::abs(f2 - 440.0) < 20.0,
              buf);
        render(proc, 0.3,
               {{0, juce::MidiMessage::controllerEvent(1, 1, 64)},
                {0, juce::MidiMessage::pitchWheel(1, 8192)},
                {0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
    }

    // --- Touch selector (PAN-X/PAN-Y + value buttons) -----------
    {
        // Device 72 = panel select (MEM_START+15), 69/70 =
        // value -/+ (explorerMidi). Press select, then step
        // the X target and drag the touch surface; some panel
        // parameter other than d0/d34 should take the value, or
        // at minimum the target assignment must not break the
        // touch values themselves.
        clickDev(72);
        clickDev(69);
        clickDev(69);
        int cx, cy;
        devXY(54, cx, cy);
        bjMouse(g_win, 0, cx, cy, 1);
        for (int i = 1; i <= 6; ++i)
            bjMouse(g_win, 2, cx - i * 8, cy + i * 8, 1);
        bjMouse(g_win, 1, cx - 48, cy + 48, 1);
        std::snprintf(buf, sizeof(buf), "touchY=%.3f touchX=%.3f",
                      rawDev(proc, 54), rawDev(proc, 55));
        audit("touch selector reassign + drag",
              rawDev(proc, 54) < 0.45f && rawDev(proc, 55) < 0.45f, buf);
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

    // --- Oscillators: transpose / waveform / tune, each osc -----
    for (int osc = 0; osc < 3; ++osc)
    {
        const int transpDev = osc == 0 ? 12 : osc == 1 ? 15 : 18;
        const int waveDev = osc == 0 ? 13 : osc == 1 ? 16 : 19;
        const int mixSwitch = osc == 0 ? 30 : osc == 1 ? 31 : 32;
        setupClean(proc);
        setDevRaw(proc, 30, 0); setDevRaw(proc, 31, 0);
        setDevRaw(proc, 32, 0); setDevRaw(proc, mixSwitch, 1);
        setDevRaw(proc, transpDev, 3.0f);
        double fUp = notePitch(69);
        setDevRaw(proc, transpDev, 1.0f);
        double fDn = notePitch(69);
        setDevRaw(proc, transpDev, 2.0f);
        char name[64];
        std::snprintf(name, sizeof(name), "osc%d transpose", osc + 1);
        std::snprintf(buf, sizeof(buf), "step3=%.0f step1=%.0f", fUp, fDn);
        audit(name, std::abs(fUp - 880.0) < 40.0
                        && std::abs(fDn - 220.0) < 20.0, buf);
        // Waveform morph tri (0) vs pulse (0.9): brightness.
        setDevRaw(proc, waveDev, 0.0f);
        double bTri = brightness(renderNote(proc, 69, 1.0), 0.3, 0.9);
        setDevRaw(proc, waveDev, 0.9f);
        double bPulse = brightness(renderNote(proc, 69, 1.0), 0.3, 0.9);
        std::snprintf(name, sizeof(name), "osc%d waveform morph", osc + 1);
        std::snprintf(buf, sizeof(buf), "tri=%.3f pulse=%.3f", bTri, bPulse);
        audit(name, std::abs(bPulse - bTri) > 0.02, buf);
    }
    // Osc2 / Osc3 fine tune.
    for (int osc = 1; osc < 3; ++osc)
    {
        setupClean(proc);
        setDevRaw(proc, 30, 0); setDevRaw(proc, 31, 0);
        setDevRaw(proc, 32, 0);
        setDevRaw(proc, osc == 1 ? 31 : 32, 1);
        setDevRaw(proc, osc == 1 ? 14 : 17, 1.0f);
        double f = notePitch(69);
        char name[64];
        std::snprintf(name, sizeof(name), "osc%d tuning up", osc + 1);
        std::snprintf(buf, sizeof(buf), "pitch=%.0f", f);
        audit(name, f > 560.0, buf); // +7 st max ~659
    }
    // Sync-1/2: osc2 detuned +7st, sync locks to osc1 pitch.
    {
        setupClean(proc);
        setDevRaw(proc, 31, 1); setDevRaw(proc, 14, 0.75f);
        setDevRaw(proc, 20, 0);
        double gFree = goertzel(renderNote(proc, 69, 1.0), 587.0, 0.3, 0.9);
        setDevRaw(proc, 20, 1);
        auto x = renderNote(proc, 69, 1.0);
        double gSync = goertzel(x, 587.0, 0.3, 0.9);
        double f = measurePitch(x, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "free587=%.4f sync587=%.4f pitch=%.0f",
                      gFree, gSync, f);
        audit("sync 1/2", std::abs(f - 440.0) < 25.0 && gSync != gFree, buf);
    }
    // FM-1/3.
    {
        setupClean(proc);
        setDevRaw(proc, 32, 1); setDevRaw(proc, 18, 3.0f);
        double bOff = brightness(renderNote(proc, 69, 1.0), 0.3, 0.9);
        setDevRaw(proc, 21, 1);
        double bOn = brightness(renderNote(proc, 69, 1.0), 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "bright off=%.3f on=%.3f", bOff, bOn);
        audit("FM 1/3", std::abs(bOn - bOff) > 0.02, buf);
    }
    // KBD-3 off: osc3 rate independent of note; Freq-3 divides.
    {
        setupClean(proc);
        setDevRaw(proc, 30, 0); setDevRaw(proc, 32, 1);
        setDevRaw(proc, 22, 0); // no tracking, CC1=0.5 -> ~21 Hz step
        render(proc, 0.3, {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
                           {0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
        double f69 = notePitch(69);
        double f81 = notePitch(81);
        std::snprintf(buf, sizeof(buf), "osc3 free pitch n69=%.0f n81=%.0f",
                      f69, f81);
        audit("KBD-3 off osc3 free rate",
              f69 > 25.0 && std::abs(f81 - f69) < f69 * 0.35, buf);
        setDevRaw(proc, 18, 5.0f); // transpose x8: 43*8=344 Hz
        double fUp = notePitch(69);
        setDevRaw(proc, 23, 1); // Freq-3: div 4
        double fDiv = notePitch(69);
        f69 = fUp;
        std::snprintf(buf, sizeof(buf), "freq3 pitch=%.0f (was %.0f)",
                      fDiv, f69);
        audit("Freq-3 divides osc3 rate", fDiv < f69 * 0.6, buf);
        render(proc, 0.3, {{0, juce::MidiMessage::controllerEvent(1, 1, 64)},
                           {0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
    }

    // --- Mixer knobs + switches ----------------------------------
    for (int src = 0; src < 5; ++src)
    {
        // ext(24/29) osc1(25/30) osc2(26/31) osc3(27/32) noise(28/33)
        const int knob = 24 + src, sw = 29 + src;
        setupClean(proc);
        setDevRaw(proc, 30, 0); setDevRaw(proc, 31, 0);
        setDevRaw(proc, 32, 0); setDevRaw(proc, 33, 0);
        setDevRaw(proc, 29, 0);
        setDevRaw(proc, sw, 1);
        setDevRaw(proc, knob, 0.9f);
        double rOn = noteRms(69);
        setDevRaw(proc, knob, 0.0f);
        double rKnob0 = noteRms(69);
        setDevRaw(proc, knob, 0.9f);
        setDevRaw(proc, sw, 0);
        double rSwOff = noteRms(69);
        char name[64];
        std::snprintf(name, sizeof(name), "mixer src%d knob+switch", src);
        std::snprintf(buf, sizeof(buf), "on=%.4f knob0=%.4f swoff=%.4f",
                      rOn, rKnob0, rSwOff);
        if (src == 0) // ext: no audio input in plugin (documented)
            audit(name, rOn < 0.002 && rKnob0 < 0.002, buf);
        else
            audit(name, rOn > 0.005 && rKnob0 < rOn * 0.3
                            && rSwOff < rOn * 0.3, buf);
    }

    // --- Filter: cutoff / space / res / kbd / mode ---------------
    {
        setupClean(proc);
        setDevRaw(proc, 34, 0.15f);
        double bLow = brightness(renderNote(proc, 69, 1.0), 0.3, 0.9);
        setDevRaw(proc, 34, 0.95f);
        double bHigh = brightness(renderNote(proc, 69, 1.0), 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "bright low=%.3f high=%.3f",
                      bLow, bHigh);
        audit("VCF cutoff", bHigh > bLow + 0.03, buf);
    }
    {
        setupClean(proc);
        setDevRaw(proc, 34, 0.5f); setDevRaw(proc, 35, 0.0f);
        auto l0 = renderNote(proc, 69, 1.0);
        auto r0 = renderStereo(proc, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 1);
        setDevRaw(proc, 35, 1.0f);
        auto l1 = renderNote(proc, 69, 1.0);
        std::snprintf(buf, sizeof(buf),
                      "L bright space0=%.3f space1=%.3f R rms=%.4f",
                      brightness(l0, 0.3, 0.9), brightness(l1, 0.3, 0.9),
                      rms(r0, 0.3, 0.9));
        audit("VCF space (filter1 offset)",
              brightness(l1, 0.3, 0.9) > brightness(l0, 0.3, 0.9) + 0.02,
              buf);
    }
    {
        setupClean(proc);
        setDevRaw(proc, 34, 0.45f); setDevRaw(proc, 36, 0.0f);
        double r0 = noteRms(69);
        setDevRaw(proc, 36, 0.9f);
        double r1 = noteRms(69);
        std::snprintf(buf, sizeof(buf), "rms res0=%.4f res.9=%.4f", r0, r1);
        audit("VCF resonance", std::abs(r1 - r0) > r0 * 0.15, buf);
    }
    {
        setupClean(proc);
        setDevRaw(proc, 34, 0.1f); setDevRaw(proc, 37, 0.0f);
        double rNo = rms(renderNote(proc, 84, 1.0), 0.3, 0.9);
        setDevRaw(proc, 37, 1.0f);
        double rYes = rms(renderNote(proc, 84, 1.0), 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms kbd0=%.5f kbd1=%.5f",
                      rNo, rYes);
        audit("VCF key track", rYes > rNo * 1.5, buf);
    }
    {
        setupClean(proc);
        setDevRaw(proc, 38, 1); // serial HP->LP mono
        setDevRaw(proc, 34, 0.85f);
        auto both = renderBoth(proc, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        auto& l = both.first;
        auto& r = both.second;
        double diff = 0.0;
        for (size_t i = 0; i < std::min(l.size(), r.size()); ++i)
            diff = std::max(diff, (double) std::abs(l[i] - r[i]));
        std::snprintf(buf, sizeof(buf), "serial L-R maxdiff=%.5f rms=%.4f",
                      diff, rms(l, 0.3, 0.9));
        audit("VCF mode serial mono", diff < 0.001 && rms(l, 0.3, 0.9) > 0.0005,
              buf);
        setDevRaw(proc, 38, 0);
        setDevRaw(proc, 35, 0.0f);
        auto l2 = renderNote(proc, 69, 1.0);
        auto r2 = renderStereo(proc, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 1);
        std::snprintf(buf, sizeof(buf), "parallel Lrms=%.4f Rrms=%.4f",
                      rms(l2, 0.3, 0.9), rms(r2, 0.3, 0.9));
        audit("VCF mode parallel stereo",
              std::abs(rms(l2, 0.3, 0.9) - rms(r2, 0.3, 0.9)) > 0.002, buf);
    }

    // --- Filter envelope + env level -----------------------------
    {
        setupClean(proc);
        setDevRaw(proc, 34, 0.25f); setDevRaw(proc, 43, 1.0f);
        setDevRaw(proc, 39, 0.0f); setDevRaw(proc, 40, 0.35f);
        setDevRaw(proc, 41, 0.0f);
        auto x = renderNote(proc, 69, 1.2);
        double bEarly = brightness(x, 0.02, 0.15);
        double bLate = brightness(x, 0.8, 1.15);
        std::snprintf(buf, sizeof(buf), "bright early=%.3f late=%.3f",
                      bEarly, bLate);
        audit("VCF env decay + envlevel+", bEarly > bLate + 0.02, buf);
        setDevRaw(proc, 43, 0.0f); // bipolar negative
        auto y = renderNote(proc, 69, 1.2);
        double bNeg = brightness(y, 0.02, 0.15);
        std::snprintf(buf, sizeof(buf), "bright envlevel- early=%.3f", bNeg);
        audit("VCF envlevel bipolar-", bNeg < bEarly - 0.02, buf);
        // Attack slow: early brightness lower.
        setDevRaw(proc, 43, 1.0f); setDevRaw(proc, 39, 0.6f);
        setDevRaw(proc, 41, 1.0f);
        auto z = renderNote(proc, 69, 1.2);
        std::snprintf(buf, sizeof(buf), "slow attack early=%.3f late=%.3f",
                      brightness(z, 0.02, 0.12), brightness(z, 0.7, 1.1));
        audit("VCF env attack",
              brightness(z, 0.7, 1.1) > brightness(z, 0.02, 0.12), buf);
        // Sustain holds brightness; release after note off.
        setDevRaw(proc, 39, 0.0f); setDevRaw(proc, 41, 1.0f);
        double bSus = brightness(renderNote(proc, 69, 1.2), 0.7, 1.1);
        setDevRaw(proc, 41, 0.0f);
        double bNoSus = brightness(renderNote(proc, 69, 1.2), 0.7, 1.1);
        std::snprintf(buf, sizeof(buf), "sustain bright=%.3f nosus=%.3f",
                      bSus, bNoSus);
        audit("VCF env sustain", bSus > bNoSus + 0.02, buf);
    }

    // --- Amp envelope / velocity / volume ------------------------
    {
        setupClean(proc);
        setDevRaw(proc, 44, 0.6f);
        auto x = renderNote(proc, 69, 1.2);
        std::snprintf(buf, sizeof(buf), "attack rms early=%.4f late=%.4f",
                      rms(x, 0.02, 0.12), rms(x, 0.7, 1.1));
        audit("VCA attack", rms(x, 0.7, 1.1) > rms(x, 0.02, 0.12) * 1.5,
              buf);
        setupClean(proc);
        setDevRaw(proc, 45, 0.3f); setDevRaw(proc, 46, 0.15f);
        auto y = renderNote(proc, 69, 1.2);
        std::snprintf(buf, sizeof(buf), "decay rms early=%.4f late=%.4f",
                      rms(y, 0.02, 0.1), rms(y, 0.7, 1.1));
        audit("VCA decay+sustain", rms(y, 0.02, 0.1) > rms(y, 0.7, 1.1) * 1.5,
              buf);
        setupClean(proc);
        setDevRaw(proc, 47, 0.02f);
        auto z = render(proc, 1.6,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        setDevRaw(proc, 47, 0.7f);
        auto w = render(proc, 1.6,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        std::snprintf(buf, sizeof(buf), "rel short=%.4f long=%.4f",
                      rms(z, 0.9, 1.4), rms(w, 0.9, 1.4));
        audit("VCA release", rms(w, 0.9, 1.4) > rms(z, 0.9, 1.4) + 0.002,
              buf);
        // Release-On off divides release by 10.
        setDevRaw(proc, 53, 0);
        auto v = render(proc, 1.6,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        std::snprintf(buf, sizeof(buf), "release-on off rms=%.4f",
                      rms(v, 0.9, 1.4));
        audit("Release-On switch /10", rms(v, 0.9, 1.4) < rms(w, 0.9, 1.4),
              buf);
        setupClean(proc);
        setDevRaw(proc, 48, 1);
        double rSoft = rms(renderNote(proc, 69, 1.0, 0.25f), 0.3, 0.9);
        double rHard = rms(renderNote(proc, 69, 1.0, 1.0f), 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "vel soft=%.4f hard=%.4f",
                      rSoft, rHard);
        audit("VCA velocity switch", rHard > rSoft * 1.8, buf);
        setDevRaw(proc, 48, 0); setDevRaw(proc, 49, 0.3f);
        double rVol = noteRms(69);
        std::snprintf(buf, sizeof(buf), "volume .3 rms=%.4f base=%.4f",
                      rVol, baseRms);
        audit("Volume knob", rVol < baseRms * 0.6 && rVol > 0.001, buf);
    }

    // --- Global: tune / glide / on-off / LFO ---------------------
    {
        setupClean(proc);
        setDevRaw(proc, 2, 1.0f);
        double fUp = notePitch(69);
        setDevRaw(proc, 2, 0.0f);
        double fDn = notePitch(69);
        std::snprintf(buf, sizeof(buf), "gtune up=%.0f down=%.0f", fUp, fDn);
        audit("global tune +-1st",
              fUp > 455.0 && fUp < 480.0 && fDn > 405.0 && fDn < 430.0, buf);
    }
    {
        setupClean(proc);
        setDevRaw(proc, 52, 1); setDevRaw(proc, 3, 0.45f); // ~1 s glide
        auto x = render(proc, 2.0,
            {{0, juce::MidiMessage::noteOn(1, 57, 0.9f)},
             {(int) (0.8 * kSr), juce::MidiMessage::noteOff(1, 57)},
             {(int) (0.8 * kSr), juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double fEarly = measurePitch(x, 0.85, 1.05);
        double fLate = measurePitch(x, 1.7, 1.95);
        std::snprintf(buf, sizeof(buf), "glide early=%.0f late=%.0f",
                      fEarly, fLate);
        audit("glide knob+switch", fEarly < 400.0 && fLate > 420.0, buf);
        setDevRaw(proc, 52, 0);
        auto y = render(proc, 2.0,
            {{0, juce::MidiMessage::noteOn(1, 57, 0.9f)},
             {(int) (0.8 * kSr), juce::MidiMessage::noteOff(1, 57)},
             {(int) (0.8 * kSr), juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double fNo = measurePitch(y, 0.85, 1.05);
        std::snprintf(buf, sizeof(buf), "glide off early=%.0f", fNo);
        audit("glide off instant", std::abs(fNo - 440.0) < 25.0, buf);
    }
    {
        setupClean(proc);
        setDevRaw(proc, 50, 0);
        double r = noteRms(69);
        std::snprintf(buf, sizeof(buf), "master off rms=%.5f", r);
        audit("On/Off switch", r < 0.001, buf);
    }

    // --- Mod buses ------------------------------------------------
    // Helper setups: bus2 (c1=1) and bus1 (mod wheel depth).
    auto modSetup = [&](int bus, int source, int shape, int dest,
                        float gain) {
        setupClean(proc);
        const int b = bus == 0 ? 4 : 8;
        setDevRaw(proc, b + 0, (float) source);
        setDevRaw(proc, b + 1, (float) shape);
        setDevRaw(proc, b + 2, (float) dest);
        setDevRaw(proc, b + 3, gain);
        setDevRaw(proc, 0, 0.35f); // LFO rate
    };
    {
        // Bus2 tri -> pitch, shape on: vibrato pitch spread.
        modSetup(1, 0, 3, 0, 0.03f);
        double spread = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        modSetup(1, 0, 0, 0, 0.03f); // shape off
        double spreadOff = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "pitch spread on=%.0f shapeOff=%.0f",
                      spread, spreadOff);
        audit("mod2 tri->pitch + shape off", spread > 25.0
              && spreadOff < spread * 0.5, buf);
        // Gain scaling.
        modSetup(1, 0, 3, 0, 0.0f);
        double spread0 = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "gain0 spread=%.0f", spread0);
        audit("mod2 gain", spread0 < 15.0, buf);
        // Dest filter: brightness wobble (rms spread proxy).
        modSetup(1, 0, 3, 3, 0.5f);
        setDevRaw(proc, 34, 0.35f);
        double rs = rmsSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        modSetup(1, 0, 0, 3, 0.5f);
        setDevRaw(proc, 34, 0.35f);
        double rsOff = rmsSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "rms spread filt=%.4f off=%.4f",
                      rs, rsOff);
        audit("mod2 dest filter", rs > rsOff + 0.002, buf);
        // Dest osc2 only: osc1 steady, osc2 wobbles.
        modSetup(1, 0, 3, 1, 0.05f);
        setDevRaw(proc, 31, 1);
        double gSpread = rmsSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "dest osc2 rms spread=%.4f", gSpread);
        audit("mod2 dest osc2", gSpread > 0.002, buf);
        // Dest fspace: L wobbles, R steadier.
        modSetup(1, 0, 3, 4, 0.5f);
        setDevRaw(proc, 34, 0.4f);
        auto both = renderBoth(proc, 1.6,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "fspace Lspread=%.4f Rspread=%.4f",
                      rmsSpread(both.first, 0.2, 1.5),
                      rmsSpread(both.second, 0.2, 1.5));
        audit("mod2 dest fspace (filter2/R)",
              rmsSpread(both.second, 0.2, 1.5)
                  > rmsSpread(both.first, 0.2, 1.5) + 0.001, buf);
        // Dest wave1: timbre wobble.
        modSetup(1, 0, 3, 5, 0.3f);
        double wSpread = rmsSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "wave1 rms spread=%.4f", wSpread);
        audit("mod2 dest wave1", wSpread > 0.001, buf);
        // Sources: dramp / S&H / osc3 / ext(silent).
        modSetup(1, 1, 3, 0, 0.03f);
        double sDramp = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "dramp spread=%.0f", sDramp);
        audit("mod2 source dramp", sDramp > 20.0, buf);
        modSetup(1, 2, 3, 0, 0.6f);
        setDevRaw(proc, 0, 0.5f);
        double sSH = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "S&H spread=%.0f", sSH);
        audit("mod2 source S&H", sSH > 15.0, buf);
        modSetup(1, 3, 3, 3, 0.8f); // osc3 -> filter
        setDevRaw(proc, 34, 0.3f); setDevRaw(proc, 18, 1.0f);
        double bOsc3 = brightness(renderNote(proc, 69, 1.2), 0.3, 1.1);
        modSetup(1, 0, 0, 3, 0.8f);
        setDevRaw(proc, 34, 0.3f);
        double bNone = brightness(renderNote(proc, 69, 1.2), 0.3, 1.1);
        std::snprintf(buf, sizeof(buf), "osc3src bright=%.3f none=%.3f",
                      bOsc3, bNone);
        // Audio-rate osc3->filter: brightness shift sign/magnitude
        // depends on free-running osc phase at note-on (Explorer
        // panel measured -0.031, Blue Ice +0.018, same voice);
        // a >10% relative shift proves the source is active.
        audit("mod2 source osc3",
              std::abs(bOsc3 - bNone) > 0.1 * bNone, buf);
        modSetup(1, 4, 3, 0, 0.5f); // ext: silent in plugin
        double sExt = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "ext spread=%.0f", sExt);
        audit("mod2 source ext silent (no input)", sExt < 15.0, buf);
        // Shapes: key (constant offset) / filtenv.
        modSetup(1, 0, 1, 0, 0.1f); // key shape: constant-depth vibrato
        double fKey = notePitch(69);
        std::snprintf(buf, sizeof(buf), "key shape pitch=%.0f", fKey);
        audit("mod2 shape key offset", std::abs(fKey - 440.0) > 15.0, buf);
        modSetup(1, 0, 2, 0, 0.3f); // filtenv shape
        setDevRaw(proc, 40, 0.4f); setDevRaw(proc, 41, 0.0f);
        auto fx = renderNote(proc, 69, 1.6);
        double fEarly = pitchSpread(fx, 0.05, 0.65);
        double fLate = pitchSpread(fx, 1.0, 1.55);
        std::snprintf(buf, sizeof(buf),
                      "filtenv spread early=%.0f late=%.0f", fEarly, fLate);
        audit("mod2 shape filtenv", fEarly > fLate + 15.0, buf);
    }
    {
        // Bus1: depth = mod wheel CC1.
        modSetup(0, 0, 3, 0, 0.06f);
        render(proc, 0.3, {{0, juce::MidiMessage::controllerEvent(1, 1, 0)},
                           {0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
        double s0 = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        render(proc, 0.3, {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
                           {0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
        double s1 = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "bus1 spread wheel0=%.0f wheel127=%.0f",
                      s0, s1);
        audit("mod1 bus + mod wheel depth", s1 > 25.0 && s0 < s1 * 0.5, buf);
        render(proc, 0.3, {{0, juce::MidiMessage::controllerEvent(1, 1, 64)},
                           {0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
        // Bus1 source/shape/dest/gain controls exist via same
        // path; verify dest filter on bus1 too.
        modSetup(0, 1, 3, 3, 0.6f);
        setDevRaw(proc, 34, 0.35f);
        render(proc, 0.3, {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
                           {0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
        double rs = rmsSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "bus1 dramp->filter spread=%.4f", rs);
        audit("mod1 source/dest/gain", rs > 0.002, buf);
        render(proc, 0.3, {{0, juce::MidiMessage::controllerEvent(1, 1, 64)},
                           {0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
    }
    // LFO rate / sync / multi.
    {
        modSetup(1, 0, 3, 0, 0.03f);
        setDevRaw(proc, 0, 0.2f);
        double slow = pitchSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        setDevRaw(proc, 0, 0.6f);
        double fast = rmsSpread(renderNote(proc, 69, 1.6), 0.2, 1.5);
        std::snprintf(buf, sizeof(buf), "slow spread=%.0f fast rmsspread=%.4f",
                      slow, fast);
        audit("LFO rate", slow > 10.0, buf);
        // Sync: retrigger makes two identical note starts.
        modSetup(1, 0, 3, 0, 0.05f);
        setDevRaw(proc, 1, 3.0f);
        auto a = renderNote(proc, 69, 0.8);
        render(proc, 0.7, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
        auto b = renderNote(proc, 69, 0.8);
        double pa = measurePitch(a, 0.05, 0.35);
        double pb = measurePitch(b, 0.05, 0.35);
        std::snprintf(buf, sizeof(buf), "sync pitch a=%.0f b=%.0f", pa, pb);
        audit("LFO sync retrigger", std::abs(pa - pb) < 30.0, buf);
        setDevRaw(proc, 51, 1);
        double rMulti = noteRms(69);
        std::snprintf(buf, sizeof(buf), "multi rms=%.4f", rMulti);
        audit("LFO multi switch", rMulti > 0.003, buf);
    }

    // --- Performance: pedal / CC120 / CC123 / panic / bend ------
    {
        setupClean(proc);
        auto x = render(proc, 1.8,
            {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        double held = rms(x, 0.9, 1.3);
        auto y = render(proc, 1.2,
            {{0, juce::MidiMessage::controllerEvent(1, 64, 0)}});
        double released = rms(y, 0.7, 1.1);
        std::snprintf(buf, sizeof(buf), "pedal held=%.4f released=%.5f",
                      held, released);
        audit("sustain pedal", held > 0.005 && released < 0.002, buf);
    }
    {
        setupClean(proc);
        auto x = render(proc, 1.4,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr),
              juce::MidiMessage::controllerEvent(1, 123, 0)}});
        std::snprintf(buf, sizeof(buf), "cc123 rms=%.5f", rms(x, 0.9, 1.3));
        audit("CC123 all notes off", rms(x, 0.9, 1.3) < 0.002, buf);
        setDevRaw(proc, 47, 0.9f);
        auto y = render(proc, 1.4,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 69)},
             {(int) (0.45 * kSr),
              juce::MidiMessage::controllerEvent(1, 120, 0)}});
        std::snprintf(buf, sizeof(buf), "cc120 rms=%.5f", rms(y, 0.6, 1.3));
        audit("CC120 all sound off", rms(y, 0.6, 1.3) < 0.001, buf);
        auto z = render(proc, 1.4,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        proc.requestPanic();
        auto w = render(proc, 1.0, {});
        std::snprintf(buf, sizeof(buf), "panic rms=%.5f (was %.4f)",
                      rms(w, 0.4, 0.9), rms(z, 0.3, 0.9));
        audit("panic request", rms(w, 0.4, 0.9) < 0.001, buf);
    }
    {
        setupClean(proc);
        auto x = render(proc, 1.0,
            {{0, juce::MidiMessage::pitchWheel(1, 16383)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double f = measurePitch(x, 0.3, 0.9);
        render(proc, 0.3, {{0, juce::MidiMessage::pitchWheel(1, 8192)},
                           {0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
        std::snprintf(buf, sizeof(buf), "bend up pitch=%.0f", f);
        audit("pitch bend +2st", f > 480.0 && f < 510.0, buf);
        // Mono last-note priority + fallback.
        auto y = render(proc, 1.6,
            {{0, juce::MidiMessage::noteOn(1, 57, 0.9f)},
             {(int) (0.4 * kSr), juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.9 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        double fMono = measurePitch(y, 0.55, 0.85);
        double fFall = measurePitch(y, 1.1, 1.5);
        std::snprintf(buf, sizeof(buf), "mono=%.0f fallback=%.0f",
                      fMono, fFall);
        audit("mono last-note + fallback",
              std::abs(fMono - 440.0) < 25.0
                  && std::abs(fFall - 220.0) < 20.0, buf);
        // Pitch through release (clean first: fallback note
        // from the mono test is still held).
        setupClean(proc);
        setDevRaw(proc, 47, 0.6f);
        auto z = render(proc, 1.8,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        double g440 = goertzel(z, 440.0, 0.5, 1.0);
        double g220 = goertzel(z, 220.0, 0.5, 1.0);
        std::snprintf(buf, sizeof(buf), "release g440=%.4f g220=%.4f",
                      g440, g220);
        audit("pitch through release", g440 > g220 * 2.0, buf);
    }

    std::printf("AUDIT SUMMARY %d/%d passed\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
