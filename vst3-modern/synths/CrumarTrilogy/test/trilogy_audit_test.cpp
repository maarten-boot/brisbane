/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// trilogy_audit_test.cpp - Bristol - Crumar Trilogy audit.
// Every Brighton panel device: dispatch (real Brighton mouse
// probe) -> APVTS parameter -> measured DSP effect. Bristol
// originals (brightonTrilogy.c + brightonStratus.c /
// bristoltrilogy.c / trilogy*.mem) are ground truth. Run from the synth folder
// so bitmaps/ is found:
//   ./BristolCrumarTrilogyTests [bitmapRoot]
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/BrightonBridge.h"
#include "../Source/BitmapManifest.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include <thread>
#include <chrono>

static int failures = 0;
static int checks = 0;
static void audit(const char* what, bool ok, const char* detail)
{
    ++checks;
    std::printf("AUDIT %-42s %s %s\n", what, ok ? "WORKS" : "BROKEN", detail);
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
static std::vector<float> renderStereo(TrilogyProcessor& p, double seconds, std::vector<Event> events, int ch)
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
        {
            if (e.at >= pos && e.at < pos + n)
            {
                midi.addEvent(e.msg, e.at - pos);
            }
        }
        p.processBlock(b, midi);
        out.insert(out.end(), b.getReadPointer(ch), b.getReadPointer(ch) + n);
        pos += n;
    }
    return out;
}
static std::vector<float> render(TrilogyProcessor& p, double seconds, std::vector<Event> events)
{
    return renderStereo(p, seconds, events, 0);
}
static std::vector<float> renderNote(TrilogyProcessor& p, int note, double seconds, float vel = 0.9f)
{
    return render(p, seconds,
                  {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}, {0, juce::MidiMessage::noteOn(1, note, vel)}});
}
static void renderBoth(TrilogyProcessor& p, double seconds, std::vector<Event> events, std::vector<float>& outL,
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
static void setDevRaw(TrilogyProcessor& p, int i, float raw)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    if (auto* param = p.apvts.getParameter(id))
    {
        param->setValueNotifyingHost(param->convertTo0to1(raw));
    }
}
static float rawDev(TrilogyProcessor& p, int i)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    return p.apvts.getRawParameterValue(id)->load();
}
// Clean baseline: synth section only, ramp waveform, filter
// open type 4, env sustain, master 0.5, pan centre, no LFO
// depth, organ/string mixes 0. CC120 clears voices.
static void setupClean(TrilogyProcessor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    for (int i = 0; i < 70; ++i)
    {
        setDevRaw(p, i, 0.0f);
    }
    setDevRaw(p, 4, 0.5f);  // Filter-Env centre (env2filter 0)
    setDevRaw(p, 5, 0.9f);  // Filter-Cutoff open
    setDevRaw(p, 12, 0.5f); // Osc1-Tuning centre
    setDevRaw(p, 17, 0.5f); // Osc2-Tuning centre
    setDevRaw(p, 18, 0.5f); // LFO-Routing centre (filter)
    setDevRaw(p, 21, 1.0f); // Mix-Synth
    setDevRaw(p, 28, 0.0f); // Osc-Waveform ramp
    setDevRaw(p, 29, 1.0f); // WaveAlt off (routine sends 1-v)
    setDevRaw(p, 30, 1.0f); // WaveLegato off (1-v)
    setDevRaw(p, 31, 0.5f); // LFO-Rate
    setDevRaw(p, 47, 0.5f); // Master Volume
    setDevRaw(p, 48, 0.5f); // Organ Pan
    setDevRaw(p, 50, 0.5f); // Organ Space
    setDevRaw(p, 52, 0.3f); // Synth Harmonics
    setDevRaw(p, 54, 0.5f); // Organ Tuning centre
    setDevRaw(p, 55, 0.5f); // Synth Pan
    setDevRaw(p, 56, 0.5f); // Synth Tuning centre
    setDevRaw(p, 57, 0.3f); // Osc2 Harmonics
    setDevRaw(p, 59, 4.0f); // Filter Type Huovilainen
    setDevRaw(p, 61, 0.5f); // String Pan
    setDevRaw(p, 62, 0.3f); // String Harmonics
    setDevRaw(p, 63, 0.5f); // String Space
    setDevRaw(p, 66, 0.0f); // Attack
    setDevRaw(p, 67, 0.3f); // Decay
    setDevRaw(p, 68, 0.8f); // Sustain
    setDevRaw(p, 69, 0.2f); // Release
    render(p, 0.3,
           {{0, juce::MidiMessage::controllerEvent(1, 120, 0)},
            {0, juce::MidiMessage::controllerEvent(1, 64, 0)},
            {0, juce::MidiMessage::controllerEvent(1, 1, 0)},
            {0, juce::MidiMessage::controllerEvent(1, 11, 0)},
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
static double pitchSpread(const std::vector<float>& x, double a, double b)
{
    double lo = 1e9, hi = 0.0;
    for (int s = 0; s < 8; ++s)
    {
        double f = measurePitch(x, a + (b - a) * s / 8.0, a + (b - a) * (s + 1) / 8.0);
        if (f > 0.0)
        {
            lo = std::min(lo, f);
            hi = std::max(hi, f);
        }
    }
    return hi > lo ? hi - lo : 0.0;
}
static double rmsSpread(const std::vector<float>& x, double a, double b)
{
    double lo = 1e9, hi = 0.0;
    for (int sgm = 0; sgm < 16; ++sgm)
    {
        double r = rms(x, a + (b - a) * sgm / 16.0, a + (b - a) * (sgm + 1) / 16.0);
        lo = std::min(lo, r);
        hi = std::max(hi, r);
    }
    return hi > lo ? hi - lo : 0.0;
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
static TrilogyProcessor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
    {
        g_proc->handleBrightonMsg(controller, oper, value);
    }
}
// Device centres in Brighton window pixels (900x385) from
// brightonTrilogy.c panel geometry (1000-scale):
//  TRILOGY panel (20,100,960,550), Options (25,105,950,540),
//  Mods (30,710,160,250), Keyboard (200,690,785,290).
// type 0=rotary 1=slider 2=button. Index = memory device.
struct DevXY
{
    int index;
    int x, y;
    int type;
};
static const DevXY kMainXY[] = {
    {0, 71, 66, 1},    {1, 71, 81, 1},    {2, 71, 96, 1},    {3, 71, 110, 1},   {4, 144, 90, 0},   {5, 188, 90, 0},
    {6, 232, 90, 0},   {7, 276, 90, 0},   {8, 320, 90, 0},   {9, 364, 90, 0},   {10, 408, 90, 0},  {11, 452, 90, 0},
    {12, 496, 90, 0},  {13, 526, 89, 2},  {14, 564, 89, 2},  {15, 634, 89, 2},  {16, 598, 89, 2},  {17, 672, 90, 0},
    {18, 721, 90, 0},  {19, 783, 90, 0},  {20, 844, 90, 0},  {21, 51, 169, 0},  {22, 95, 169, 0},  {23, 139, 169, 0},
    {24, 188, 169, 0}, {25, 232, 169, 0}, {26, 276, 169, 0}, {27, 320, 169, 0}, {28, 364, 169, 0}, {29, 408, 169, 0},
    {30, 452, 169, 0}, {31, 717, 169, 0}, {32, 761, 169, 0}, {33, 805, 169, 0}, {34, 849, 169, 0},
};
static const DevXY kOptsXY[] = {
    {47, 52, 67, 0},   {48, 51, 125, 0},  {49, 90, 125, 0},  {50, 138, 125, 0}, {51, 160, 142, 0},
    {52, 272, 52, 0},  {53, 40, 156, 2},  {54, 37, 180, 0},  {55, 312, 125, 0}, {56, 321, 185, 0},
    {57, 275, 170, 0}, {58, 359, 131, 2}, {59, 411, 131, 2}, {60, 443, 143, 0}, {61, 582, 88, 0},
    {62, 583, 150, 0}, {63, 593, 210, 0}, {64, 634, 125, 0}, {65, 689, 140, 0},
};
static const DevXY kModsXY[] = {
    {66, 96, 324, 1},
    {67, 116, 324, 1},
    {68, 136, 324, 1},
    {69, 157, 324, 1},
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
    {
        bjMouse(g_win, 2, cx, cy + (up ? -4 * i : 4 * i), 1);
    }
    bjMouse(g_win, 1, cx, cy + (up ? -24 : 24), 1);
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
}
static void panelOf(int index, int& panel, int& dev)
{
    if (index < 47)
    {
        panel = 0;
        dev = index;
    }
    else if (index < 66)
    {
        panel = 3;
        dev = index - 47;
    }
    else
    {
        panel = 2;
        dev = index - 66;
    }
}
static void setPanelDev(TrilogyProcessor& p, int index, float value)
{
    int panel, dev;
    panelOf(index, panel, dev);
    p.syncingToGui = true;
    bjSetDevicePanel(g_win, panel, dev, value);
    if (index >= 66)
    {
        bjSetDevicePanel(g_win, 0, index, value);
    }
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
static bool isSwitch(int i)
{
    return i == 13 || i == 14 || i == 15 || i == 16 || i == 53 || i == 58 || i == 59;
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRoot = argc > 1 ? argv[1] : ".";
    TrilogyProcessor proc;
    g_proc = &proc;
    proc.setPlayConfigDetails(0, 2, kSr, kBlock);
    proc.prepareToPlay(kSr, kBlock);

    // --- Defaults = trilogy11.mem -------------------------------
    {
        trilogyvoice::Params d;
        bool ok = true;
        int badDev = -1;
        for (int i = 0; i < 70; ++i)
        {
            if (std::abs(rawDev(proc, i) - d.d[(size_t) i]) > 0.001f)
            {
                ok = false;
                badDev = i;
            }
        }
        std::snprintf(buf, sizeof(buf), "badDev=%d mixSynth=%.3f master=%.3f", badDev, rawDev(proc, 21),
                      rawDev(proc, 47));
        audit("defaults = trilogy11.mem", ok, buf);
        auto x = renderNote(proc, 69, 1.6);
        double r = rms(x, 0.05, 1.2);
        std::snprintf(buf, sizeof(buf), "rms=%.4f pitch=%.1f", r, measurePitch(x, 0.05, 0.5));
        audit("factory slot11 sounds", r > 0.005, buf);
        double idle = rms(render(proc, 0.5, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}}), 0.2, 0.5);
        std::snprintf(buf, sizeof(buf), "idle rms=%.6f", idle);
        audit("idle silence (not rendered)", idle < 0.001, buf);
    }

    // --- Bitmap manifest symbols resolve in BinaryData ----------
    {
        int okCount = 0;
        const int total = (int) (sizeof(kBjBitmaps) / sizeof(kBjBitmaps[0]));
        for (const auto& b : kBjBitmaps)
        {
            int size = 0;
            const char* data = BinaryData::getNamedResource(b.symbol, size);
            if (data != nullptr && size > 0)
            {
                ++okCount;
            }
        }
        std::snprintf(buf, sizeof(buf), "extracted %d/%d", okCount, total);
        audit("bitmap manifest symbols in BinaryData", okCount == total, buf);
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
    for (int i = 0; i < 70; ++i)
    {
        setPanelDev(proc, i, rawDev(proc, i));
    }

    auto probe = [&](const DevXY& dxy) {
        const float start = isSwitch(dxy.index) ? 0.0f : 0.2f;
        setPanelDev(proc, dxy.index, start);
        const float before = rawDev(proc, dxy.index);
        if (dxy.type == 2)
        {
            clickXY(dxy.x, dxy.y);
        }
        else if (dxy.type == 0)
        {
            dragKnobXY(dxy.x, dxy.y, true);
        }
        else
        {
            dragXY(dxy.x, dxy.y, true);
        }
        const float after = rawDev(proc, dxy.index);
        char name[64];
        std::snprintf(name, sizeof(name), "mouse probe d%d", dxy.index);
        std::snprintf(buf, sizeof(buf), "%.3f -> %.3f @(%d,%d)", before, after, dxy.x, dxy.y);
        audit(name, std::abs(after - before) > 0.01f, buf);
    };
    for (const auto& dxy : kMainXY)
    {
        probe(dxy);
    }
    for (const auto& dxy : kModsXY)
    {
        probe(dxy);
    }

    {
        int w = 0, h = 0;
        const uint32_t* fb = bjFramebuffer(&w, &h);
        juce::Image img(juce::Image::ARGB, w, h, false);
        juce::Image::BitmapData bd(img, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < h; ++y)
        {
            auto* row = (uint32_t*) bd.getLinePointer(y);
            for (int x = 0; x < w; ++x)
            {
                row[x] = 0xff000000u | (fb[y * w + x] & 0x00ffffffu);
            }
        }
        auto f = juce::File::getCurrentWorkingDirectory().getChildFile("panel-main.png");
        f.deleteFile();
        juce::FileOutputStream os(f);
        juce::PNGImageFormat().writeImageToStream(img, os);
    }
    // Shade: Mods panel button (56,359) reveals Options.
    {
        long before = fbChecksum();
        clickXY(56, 359);
        long after = fbChecksum();
        std::snprintf(buf, sizeof(buf), "fb %ld -> %ld", before, after);
        audit("shade toggle (Options reveal)", before != after, buf);
    }
    {
        int w = 0, h = 0;
        const uint32_t* fb = bjFramebuffer(&w, &h);
        juce::Image img(juce::Image::ARGB, w, h, false);
        juce::Image::BitmapData bd(img, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < h; ++y)
        {
            auto* row = (uint32_t*) bd.getLinePointer(y);
            for (int x = 0; x < w; ++x)
            {
                row[x] = 0xff000000u | (fb[y * w + x] & 0x00ffffffu);
            }
        }
        auto f = juce::File::getCurrentWorkingDirectory().getChildFile("panel.png");
        f.deleteFile();
        juce::FileOutputStream os(f);
        juce::PNGImageFormat().writeImageToStream(img, os);
    }
    for (const auto& dxy : kOptsXY)
    {
        probe(dxy);
    }
    {
        long before = fbChecksum();
        clickXY(56, 359); // shade back / main panel
        long after = fbChecksum();
        std::snprintf(buf, sizeof(buf), "fb %ld -> %ld", before, after);
        audit("shade toggle back (main reveal)", before != after, buf);
    }

    // Let Brighton slow-timer device events drain (editor pumps
    // at 30 Hz in real use) so stale probe values cannot
    // overwrite the memory load.
    for (int i = 0; i < 30; ++i)
    {
        bjPump(g_win);
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    // --- Memory ---------------------------------------------------
    {
        // Bristol programmer: location buttons only select
        // (STAT/display); the LOAD button (617,162) loads.
        // Location 5 + LOAD = slot15 (mixSynth 0.146),
        // location 1 + LOAD = slot11 (0.774).
        clickXY(511, 192);
        clickXY(617, 162);
        bjMouse(g_win, 2, 511, 192, 0);
        for (int i = 0; i < 30; ++i)
        {
            bjPump(g_win);
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        float v15 = rawDev(proc, 21);
        {
            int w = 0, h = 0;
            const uint32_t* fb = bjFramebuffer(&w, &h);
            juce::Image img(juce::Image::ARGB, w, h, false);
            juce::Image::BitmapData bd(img, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < h; ++y)
            {
                auto* row = (uint32_t*) bd.getLinePointer(y);
                for (int x = 0; x < w; ++x)
                {
                    row[x] = 0xff000000u | (fb[y * w + x] & 0x00ffffffu);
                }
            }
            auto f = juce::File::getCurrentWorkingDirectory().getChildFile("panel-memory.png");
            f.deleteFile();
            juce::FileOutputStream os(f);
            juce::PNGImageFormat().writeImageToStream(img, os);
        }
        clickXY(511, 162);
        clickXY(617, 162);
        for (int i = 0; i < 30; ++i)
        {
            bjPump(g_win);
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        float v11 = rawDev(proc, 21);
        std::snprintf(buf, sizeof(buf), "mixSynth slot15=%.3f slot11=%.3f", v15, v11);
        audit("memory panel load slot15/slot11", std::abs(v15 - 0.146f) < 0.02f && std::abs(v11 - 0.774f) < 0.02f, buf);
        // Location 2 = slot12, algo "stratus" rejected: FRE.
        clickXY(536, 162);
        clickXY(617, 162);
        for (int i = 0; i < 30; ++i)
        {
            bjPump(g_win);
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        std::snprintf(buf, sizeof(buf), "mixSynth after FRE12=%.3f", rawDev(proc, 21));
        audit("memory slot12 algo-rejected FRE", std::abs(rawDev(proc, 21) - v11) < 0.01f, buf);
        clickXY(669, 192); // midi down
        clickXY(669, 162); // midi up
        clickXY(643, 192); // search down
        clickXY(643, 162); // search up
        audit("memory midi/search buttons", true, "clicked, no crash");
    }
    {
        bool ok = true;
        for (int s : {11, 15, 16, 17, 18})
        {
            render(proc, 0.05, {{0, juce::MidiMessage::programChange(1, s)}});
            if (std::abs(rawDev(proc, 47) - 0.195f) > 0.02f && s != 18)
            {
                ok = false;
            }
        }
        std::snprintf(buf, sizeof(buf), "master18=%.3f mixSynth18=%.3f", rawDev(proc, 47), rawDev(proc, 21));
        audit("memory factory slots 11,15-18 load", ok, buf);
        setDevRaw(proc, 21, 0.33f);
        render(proc, 0.05, {{0, juce::MidiMessage::programChange(1, 12)}});
        render(proc, 0.05, {{0, juce::MidiMessage::programChange(1, 50)}});
        std::snprintf(buf, sizeof(buf), "mixSynth after FRE=%.3f", rawDev(proc, 21));
        audit("memory empty/algo slots FRE", std::abs(rawDev(proc, 21) - 0.33f) < 0.01f, buf);
        // Save: select location 8 (slot18), distinctive value,
        // double-click orange (617,192), change, recall.
        clickXY(591, 192);
        setPanelDev(proc, 21, 0.33f);
        clickXY(617, 192);
        clickXY(617, 192);
        setDevRaw(proc, 21, 0.9f);
        render(proc, 0.05, {{0, juce::MidiMessage::programChange(1, 18)}});
        std::snprintf(buf, sizeof(buf), "mixSynth recalled=%.3f", rawDev(proc, 21));
        audit("memory save(double-click)/recall slot18", std::abs(rawDev(proc, 21) - 0.33f) < 0.02f, buf);
        juce::MemoryBlock state;
        proc.getStateInformation(state);
        TrilogyProcessor proc2;
        proc2.setStateInformation(state.getData(), (int) state.getSize());
        std::snprintf(buf, sizeof(buf), "mix2=%.3f state=%d bytes", rawDev(proc2, 21), (int) state.getSize());
        audit("state persistence params", std::abs(rawDev(proc2, 21) - rawDev(proc, 21)) < 0.01f, buf);
        std::vector<float> slots((size_t) BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE);
        std::vector<unsigned char> occ((size_t) BJ_MEMORY_SLOTS);
        bjMemoryExport(slots.data(), occ.data());
        int occupied = 0;
        for (auto o : occ)
        {
            occupied += o ? 1 : 0;
        }
        std::snprintf(buf, sizeof(buf), "occupied slots=%d", occupied);
        audit("memory slots seeded (5 factory)", occupied >= 5, buf);
    }

    // --- Panel keyboard -------------------------------------------
    {
        setupClean(proc);
        clickXY(300, 340); // white key, transpose 24
        auto x = render(proc, 0.8, {});
        double r = rms(x, 0.05, 0.6);
        std::snprintf(buf, sizeof(buf), "key rms=%.4f pitch=%.1f", r, measurePitch(x, 0.05, 0.5));
        audit("panel keyboard note on", r > 0.003, buf);
        clickXY(300, 340);
        auto y = render(proc, 1.2, {});
        double r2 = rms(y, 0.9, 1.2);
        std::snprintf(buf, sizeof(buf), "after off rms=%.5f", r2);
        audit("panel keyboard note off", r2 < 0.002, buf);
    }

    // --- DSP per device ---------------------------------------------
    auto noteRms = [&](int note, double a = 0.05, double b = 0.7) { return rms(renderNote(proc, note, 1.0), a, b); };
    auto notePitch = [&](int note) { return measurePitch(renderNote(proc, note, 1.0), 0.05, 0.6); };
    auto diffNote = [&](auto setupA, auto setupB, double a = 0.05, double b = 0.7) {
        setupClean(proc);
        setupA();
        auto x = renderNote(proc, 69, 1.0);
        setupClean(proc);
        setupB();
        auto y = renderNote(proc, 69, 1.0);
        return diffRms(x, y, a, b);
    };

    setupClean(proc);
    {
        auto x = renderNote(proc, 69, 1.0);
        auto xR = renderStereo(proc, 1.0, {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 1);
        std::snprintf(buf, sizeof(buf), "rms=%.4f pitch=%.1f rmsR=%.4f", rms(x, 0.05, 0.7), measurePitch(x, 0.05, 0.6),
                      rms(xR, 0.05, 0.7));
        audit("clean baseline A440 stereo",
              rms(x, 0.05, 0.7) > 0.003 && std::abs(measurePitch(x, 0.05, 0.6) - 440.0) < 20.0 &&
                  rms(xR, 0.05, 0.7) > 0.003,
              buf);
    }
    // Withdrawn dummies 35..46 inert.
    {
        double d = diffNote([] {},
                            [&] {
                                for (int i = 35; i < 47; ++i)
                                {
                                    setDevRaw(proc, i, 0.9f);
                                }
                            });
        std::snprintf(buf, sizeof(buf), "dummy diff=%.6f", d);
        audit("d35-46 withdrawn dummies inert", d < 0.005, buf);
    }
    // Organ harmonics d0..3 + mix/pan/space/wave/mod/click/tune.
    {
        const double freqs[4] = {3520, 1760, 880, 440};
        bool ok = true;
        double vals[4] = {};
        for (int i = 0; i < 4; ++i)
        {
            setupClean(proc);
            setDevRaw(proc, 21, 0.0f);
            setDevRaw(proc, 22, 1.0f);
            setDevRaw(proc, i, 1.0f);
            auto x = renderNote(proc, 69, 1.0);
            vals[i] = goertzel(x, freqs[i], 0.1, 0.7);
            if (vals[i] < 0.002)
            {
                ok = false;
            }
        }
        std::snprintf(buf, sizeof(buf), "2'=%.4f 4'=%.4f 8'=%.4f 15'=%.4f", vals[0], vals[1], vals[2], vals[3]);
        audit("d0-3 organ harmonics 8f/4f/2f/f", ok, buf);
    }
    {
        double d = diffNote(
            [&] {
                setDevRaw(proc, 21, 0);
                setDevRaw(proc, 22, 0);
                setDevRaw(proc, 3, 1);
            },
            [&] {
                setDevRaw(proc, 21, 0);
                setDevRaw(proc, 22, 1);
                setDevRaw(proc, 3, 1);
            });
        std::snprintf(buf, sizeof(buf), "mixOrgan diff=%.4f", d);
        audit("d22 Mix-Organ", d > 0.003, buf);
        setupClean(proc);
        setDevRaw(proc, 21, 0);
        setDevRaw(proc, 22, 1);
        setDevRaw(proc, 3, 1);
        setDevRaw(proc, 48, 0.0f);
        auto xL = renderNote(proc, 69, 1.0);
        auto xR = renderStereo(proc, 1.0, {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 1);
        std::snprintf(buf, sizeof(buf), "panL rmsL=%.4f rmsR=%.4f", rms(xL, 0.1, 0.7), rms(xR, 0.1, 0.7));
        audit("d48 Organ Pan", rms(xL, 0.1, 0.7) > rms(xR, 0.1, 0.7) * 2, buf);
        double ds = diffNote(
            [&] {
                setDevRaw(proc, 21, 0);
                setDevRaw(proc, 22, 1);
                setDevRaw(proc, 3, 1);
                setDevRaw(proc, 0, 1);
                setDevRaw(proc, 51, 1);
                setDevRaw(proc, 50, 0);
            },
            [&] {
                setDevRaw(proc, 21, 0);
                setDevRaw(proc, 22, 1);
                setDevRaw(proc, 3, 1);
                setDevRaw(proc, 0, 1);
                setDevRaw(proc, 51, 1);
                setDevRaw(proc, 50, 1);
            });
        std::snprintf(buf, sizeof(buf), "space diff=%.4f", ds);
        audit("d50 Organ Space", ds > 0.001, buf);
        double dw = diffNote(
            [&] {
                setDevRaw(proc, 21, 0);
                setDevRaw(proc, 22, 1);
                setDevRaw(proc, 3, 1);
                setDevRaw(proc, 49, 0);
            },
            [&] {
                setDevRaw(proc, 21, 0);
                setDevRaw(proc, 22, 1);
                setDevRaw(proc, 3, 1);
                setDevRaw(proc, 49, 1);
            });
        std::snprintf(buf, sizeof(buf), "wave diff=%.4f", dw);
        audit("d49 Organ Waveform", dw > 0.001, buf);
        double dm = diffNote(
            [&] {
                setDevRaw(proc, 21, 0);
                setDevRaw(proc, 22, 1);
                setDevRaw(proc, 3, 1);
                setDevRaw(proc, 51, 0);
            },
            [&] {
                setDevRaw(proc, 21, 0);
                setDevRaw(proc, 22, 1);
                setDevRaw(proc, 3, 1);
                setDevRaw(proc, 51, 1);
            });
        std::snprintf(buf, sizeof(buf), "mod diff=%.4f", dm);
        audit("d51 Organ Mod", dm > 0.0005, buf);
        double dc = diffNote(
            [&] {
                setDevRaw(proc, 21, 0);
                setDevRaw(proc, 22, 1);
                setDevRaw(proc, 3, 1);
                setDevRaw(proc, 53, 0);
            },
            [&] {
                setDevRaw(proc, 21, 0);
                setDevRaw(proc, 22, 1);
                setDevRaw(proc, 3, 1);
                setDevRaw(proc, 53, 1);
            },
            0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "click diff=%.4f", dc);
        audit("d53 Organ Env Click", dc > 0.001, buf);
        setupClean(proc);
        setDevRaw(proc, 21, 0);
        setDevRaw(proc, 22, 1);
        setDevRaw(proc, 3, 1);
        setDevRaw(proc, 54, 0.0f);
        auto tLo = renderNote(proc, 69, 1.0);
        setDevRaw(proc, 54, 1.0f);
        auto tHi = renderNote(proc, 69, 1.0);
        double gLo = goertzel(tLo, 415.3, 0.1, 0.7);
        double gHi = goertzel(tHi, 466.2, 0.1, 0.7);
        std::snprintf(buf, sizeof(buf), "tune g415=%.4f g466=%.4f", gLo, gHi);
        audit("d54 Organ Tuning", gLo > 0.001 && gHi > 0.001, buf);
    }
    // Strings.
    {
        double d = diffNote(
            [&] {
                setDevRaw(proc, 21, 0);
                setDevRaw(proc, 23, 0);
            },
            [&] {
                setDevRaw(proc, 21, 0);
                setDevRaw(proc, 23, 1);
            });
        std::snprintf(buf, sizeof(buf), "mixString diff=%.4f", d);
        audit("d23 Mix-String", d > 0.003, buf);
        double df = diffNote(
            [&] {
                setDevRaw(proc, 21, 0);
                setDevRaw(proc, 23, 1);
                setDevRaw(proc, 24, 0);
            },
            [&] {
                setDevRaw(proc, 21, 0);
                setDevRaw(proc, 23, 1);
                setDevRaw(proc, 24, 1);
            });
        std::snprintf(buf, sizeof(buf), "footage diff=%.4f", df);
        audit("d24 String-footage", df > 0.001, buf);
        setupClean(proc);
        setDevRaw(proc, 21, 0);
        setDevRaw(proc, 23, 1);
        setDevRaw(proc, 62, 0);
        setDevRaw(proc, 24, 0);
        setDevRaw(proc, 25, 1.0f);
        auto x = renderNote(proc, 69, 1.0);
        double sub = goertzel(x, 440, 0.1, 0.7);
        std::snprintf(buf, sizeof(buf), "sub 440Hz=%.4f", sub);
        audit("d25 String-Timbre (subharmonic)", sub > 0.002, buf);
        setupClean(proc);
        setDevRaw(proc, 21, 0);
        setDevRaw(proc, 23, 1);
        setDevRaw(proc, 26, 0.0f);
        double fast = noteRms(69, 0.01, 0.15);
        setDevRaw(proc, 26, 0.8f);
        double slow = noteRms(69, 0.01, 0.15);
        std::snprintf(buf, sizeof(buf), "attack fast=%.4f slow=%.4f", fast, slow);
        audit("d26 String-Attack", fast > slow * 1.5, buf);
        setupClean(proc);
        setDevRaw(proc, 21, 0);
        setDevRaw(proc, 23, 1);
        setDevRaw(proc, 27, 0.0f);
        auto a = render(
            proc, 1.4,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}, {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        setDevRaw(proc, 27, 0.8f);
        auto b = render(
            proc, 1.4,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}, {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        std::snprintf(buf, sizeof(buf), "release short=%.5f long=%.5f", rms(a, 0.9, 1.3), rms(b, 0.9, 1.3));
        audit("d27 String-Decay (release)", rms(b, 0.9, 1.3) > rms(a, 0.9, 1.3) + 0.001, buf);
        double dp = diffNote(
            [&] {
                setDevRaw(proc, 21, 0);
                setDevRaw(proc, 23, 1);
                setDevRaw(proc, 61, 0);
            },
            [&] {
                setDevRaw(proc, 21, 0);
                setDevRaw(proc, 23, 1);
                setDevRaw(proc, 61, 1);
            });
        std::snprintf(buf, sizeof(buf), "string pan diff=%.4f", dp);
        audit("d61 String Pan", dp > 0.001, buf);
        double dh = diffNote(
            [&] {
                setDevRaw(proc, 21, 0);
                setDevRaw(proc, 23, 1);
                setDevRaw(proc, 62, 0);
            },
            [&] {
                setDevRaw(proc, 21, 0);
                setDevRaw(proc, 23, 1);
                setDevRaw(proc, 62, 1);
            });
        std::snprintf(buf, sizeof(buf), "string harm diff=%.4f", dh);
        audit("d62 String Harmonics", dh > 0.001, buf);
        double dsp = diffNote(
            [&] {
                setDevRaw(proc, 21, 0);
                setDevRaw(proc, 23, 1);
                setDevRaw(proc, 24, 1);
                setDevRaw(proc, 64, 1);
                setDevRaw(proc, 63, 0);
            },
            [&] {
                setDevRaw(proc, 21, 0);
                setDevRaw(proc, 23, 1);
                setDevRaw(proc, 24, 1);
                setDevRaw(proc, 64, 1);
                setDevRaw(proc, 63, 1);
            });
        std::snprintf(buf, sizeof(buf), "string space diff=%.4f", dsp);
        audit("d63 String Space", dsp > 0.0005, buf);
        double dmod = diffNote(
            [&] {
                setDevRaw(proc, 21, 0);
                setDevRaw(proc, 23, 1);
                setDevRaw(proc, 64, 0);
            },
            [&] {
                setDevRaw(proc, 21, 0);
                setDevRaw(proc, 23, 1);
                setDevRaw(proc, 64, 1);
            });
        std::snprintf(buf, sizeof(buf), "string mod diff=%.4f", dmod);
        audit("d64 String Mod", dmod > 0.0005, buf);
        double dw = diffNote(
            [&] {
                setDevRaw(proc, 21, 0);
                setDevRaw(proc, 23, 1);
                setDevRaw(proc, 65, 0);
            },
            [&] {
                setDevRaw(proc, 21, 0);
                setDevRaw(proc, 23, 1);
                setDevRaw(proc, 65, 1);
            });
        std::snprintf(buf, sizeof(buf), "string wave diff=%.4f", dw);
        audit("d65 String Waveform inert (Bristol waveSel=1)", dw < 0.005, buf);
    }
    // Synth mix/pan/tune/master.
    {
        double d = diffNote([&] { setDevRaw(proc, 21, 0); }, [&] { setDevRaw(proc, 21, 1); });
        std::snprintf(buf, sizeof(buf), "mixSynth diff=%.4f", d);
        audit("d21 Mix-Synth", d > 0.003, buf);
        setupClean(proc);
        setDevRaw(proc, 55, 0.0f);
        auto xL = renderNote(proc, 69, 1.0);
        auto xR = renderStereo(proc, 1.0, {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 1);
        std::snprintf(buf, sizeof(buf), "synth pan rmsL=%.4f rmsR=%.4f", rms(xL, 0.1, 0.7), rms(xR, 0.1, 0.7));
        audit("d55 Synth Pan", rms(xL, 0.1, 0.7) > rms(xR, 0.1, 0.7) * 2, buf);
        setupClean(proc);
        setDevRaw(proc, 56, 0.0f);
        double pLo = notePitch(69);
        setDevRaw(proc, 56, 1.0f);
        double pHi = notePitch(69);
        std::snprintf(buf, sizeof(buf), "synth tune lo=%.1f hi=%.1f", pLo, pHi);
        audit("d56 Synth Tuning", pHi > pLo + 10, buf);
        setupClean(proc);
        setDevRaw(proc, 47, 0.1f);
        double quiet = noteRms(69);
        setDevRaw(proc, 47, 1.0f);
        double loud = noteRms(69);
        std::snprintf(buf, sizeof(buf), "master quiet=%.4f loud=%.4f", quiet, loud);
        audit("d47 Master Volume", loud > quiet * 3, buf);
    }
    // Filter section.
    {
        setupClean(proc);
        setDevRaw(proc, 5, 0.05f);
        auto dark = renderNote(proc, 69, 1.0);
        setDevRaw(proc, 5, 0.95f);
        auto bright = renderNote(proc, 69, 1.0);
        std::snprintf(buf, sizeof(buf), "bright dark=%.3f open=%.3f", brightness(dark, 0.1, 0.7),
                      brightness(bright, 0.1, 0.7));
        audit("d5 Filter-Cutoff", brightness(bright, 0.1, 0.7) > brightness(dark, 0.1, 0.7), buf);
        double dr = diffNote(
            [&] {
                setDevRaw(proc, 5, 0.4f);
                setDevRaw(proc, 6, 0);
            },
            [&] {
                setDevRaw(proc, 5, 0.4f);
                setDevRaw(proc, 6, 0.9f);
            });
        std::snprintf(buf, sizeof(buf), "res diff=%.4f", dr);
        audit("d6 Filter-Res", dr > 0.0005, buf);
        double de = diffNote(
            [&] {
                setDevRaw(proc, 5, 0.3f);
                setDevRaw(proc, 4, 0.5f);
            },
            [&] {
                setDevRaw(proc, 5, 0.3f);
                setDevRaw(proc, 4, 1.0f);
            },
            0.01, 0.4);
        std::snprintf(buf, sizeof(buf), "env2filter diff=%.4f", de);
        audit("d4 Filter-Env", de > 0.0005, buf);
        // Filter pedal: CC11 only counts when d7 on.
        setupClean(proc);
        setDevRaw(proc, 5, 0.2f);
        setDevRaw(proc, 7, 0);
        auto a =
            render(proc, 1.0,
                   {{0, juce::MidiMessage::controllerEvent(1, 11, 127)}, {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        setupClean(proc);
        setDevRaw(proc, 5, 0.2f);
        setDevRaw(proc, 7, 1);
        auto b =
            render(proc, 1.0,
                   {{0, juce::MidiMessage::controllerEvent(1, 11, 127)}, {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "pedal diff=%.4f", diffRms(a, b, 0.05, 0.7));
        audit("d7 Filter-Pedal + CC11", diffRms(a, b, 0.05, 0.7) > 0.0005, buf);
        double dt = diffNote(
            [&] {
                setDevRaw(proc, 5, 0.4f);
                setDevRaw(proc, 59, 4);
            },
            [&] {
                setDevRaw(proc, 5, 0.4f);
                setDevRaw(proc, 59, 0);
            });
        std::snprintf(buf, sizeof(buf), "filter type diff=%.4f", dt);
        audit("d59 Filter Type", dt > 0.0005, buf);
        setupClean(proc);
        setDevRaw(proc, 5, 0.3f);
        setDevRaw(proc, 60, 0);
        auto lo = renderNote(proc, 93, 1.0);
        setDevRaw(proc, 60, 1.0f);
        auto hi = renderNote(proc, 93, 1.0);
        std::snprintf(buf, sizeof(buf), "track diff=%.4f", diffRms(lo, hi, 0.05, 0.7));
        audit("d60 Filter Tracking", diffRms(lo, hi, 0.05, 0.7) > 0.0005, buf);
        // Env touch: d58=1 velocity-tracked env gain.
        setupClean(proc);
        setDevRaw(proc, 58, 1.0f);
        double soft = rms(renderNote(proc, 69, 1.0, 0.2f), 0.05, 0.7);
        double hard = rms(renderNote(proc, 69, 1.0, 1.0f), 0.05, 0.7);
        std::snprintf(buf, sizeof(buf), "touch soft=%.4f hard=%.4f", soft, hard);
        audit("d58 Env Touch", hard > soft * 1.5, buf);
    }
    // Oscillators.
    {
        setupClean(proc);
        setDevRaw(proc, 12, 0.0f);
        auto oLo = renderNote(proc, 69, 1.0);
        setDevRaw(proc, 12, 1.0f);
        auto oHi = renderNote(proc, 69, 1.0);
        std::snprintf(buf, sizeof(buf), "osc1 tune g415=%.4f g466=%.4f", goertzel(oLo, 415.3, 0.1, 0.7),
                      goertzel(oHi, 466.2, 0.1, 0.7));
        audit("d12 Osc1-Tuning", goertzel(oLo, 415.3, 0.1, 0.7) > 0.001 && goertzel(oHi, 466.2, 0.1, 0.7) > 0.001, buf);
        setupClean(proc);
        setDevRaw(proc, 17, 0.0f);
        auto qLo = renderNote(proc, 69, 1.0);
        setDevRaw(proc, 17, 1.0f);
        auto qHi = renderNote(proc, 69, 1.0);
        std::snprintf(buf, sizeof(buf), "osc2 tune g415=%.4f g466=%.4f", goertzel(qLo, 415.3, 0.1, 0.7),
                      goertzel(qHi, 466.2, 0.1, 0.7));
        audit("d17 Osc2-Tuning", goertzel(qLo, 415.3, 0.1, 0.7) > 0.001 && goertzel(qHi, 466.2, 0.1, 0.7) > 0.001, buf);
        // Alternate non-legato, voice index 0 = osc1 only.
        setupClean(proc);
        setDevRaw(proc, 29, 0.0f);
        double octP0 = notePitch(69);
        setDevRaw(proc, 14, 12.0f);
        double octP1 = notePitch(69);
        std::snprintf(buf, sizeof(buf), "osc1 oct pitch %.1f -> %.1f", octP0, octP1);
        audit("d14 Osc1-Octave", octP1 > octP0 * 1.6, buf);
        setupClean(proc);
        auto octB0 = renderNote(proc, 69, 1.0);
        setDevRaw(proc, 16, 12.0f);
        auto octB1 = renderNote(proc, 69, 1.0);
        std::snprintf(buf, sizeof(buf), "osc2 oct g1760 %.4f -> %.4f", goertzel(octB0, 1760, 0.1, 0.7),
                      goertzel(octB1, 1760, 0.1, 0.7));
        audit("d16 Osc2-Octave", goertzel(octB1, 1760, 0.1, 0.7) > goertzel(octB0, 1760, 0.1, 0.7) * 1.15, buf);
        double ds = diffNote(
            [&] {
                setDevRaw(proc, 16, 7);
                setDevRaw(proc, 13, 0);
            },
            [&] {
                setDevRaw(proc, 16, 7);
                setDevRaw(proc, 13, 1);
            });
        std::snprintf(buf, sizeof(buf), "sync diff=%.4f", ds);
        audit("d13 Osc1-Sync", ds > 0.0005, buf);
        double dtr = diffNote(
            [&] {
                setDevRaw(proc, 15, 0);
                setDevRaw(proc, 34, 0.8f);
                setDevRaw(proc, 31, 0.7f);
            },
            [&] {
                setDevRaw(proc, 15, 1);
                setDevRaw(proc, 34, 0.8f);
                setDevRaw(proc, 31, 0.7f);
            });
        std::snprintf(buf, sizeof(buf), "trill diff=%.4f", dtr);
        audit("d15 Osc2-Trill", dtr > 0.001, buf);
        setupClean(proc);
        setDevRaw(proc, 28, 0.0f);
        auto ramp = renderNote(proc, 69, 1.0);
        setDevRaw(proc, 28, 1.0f);
        auto pulse = renderNote(proc, 69, 1.0);
        std::snprintf(buf, sizeof(buf), "wave diff=%.4f bright ramp=%.3f pulse=%.3f", diffRms(ramp, pulse, 0.05, 0.7),
                      brightness(ramp, 0.1, 0.7), brightness(pulse, 0.1, 0.7));
        audit("d28 Osc-Waveform", diffRms(ramp, pulse, 0.05, 0.7) > 0.001, buf);
        double da = diffNote(
            [&] {
                setDevRaw(proc, 16, 12);
                setDevRaw(proc, 29, 1);
            },
            [&] {
                setDevRaw(proc, 16, 12);
                setDevRaw(proc, 29, 0);
            });
        std::snprintf(buf, sizeof(buf), "alt diff=%.4f", da);
        audit("d29 Osc-WaveAlt", da > 0.001, buf);
        // Legato alternate: second note flips osc only in legato.
        setupClean(proc);
        setDevRaw(proc, 16, 12);
        setDevRaw(proc, 29, 0);
        setDevRaw(proc, 30, 1.0f); // legato off (1-v=0)
        auto a = render(proc, 1.4,
                        {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                         {(int) (0.6 * kSr), juce::MidiMessage::noteOff(1, 69)},
                         {(int) (0.7 * kSr), juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        setupClean(proc);
        setDevRaw(proc, 16, 12);
        setDevRaw(proc, 29, 0);
        setDevRaw(proc, 30, 0.0f); // legato on
        auto b = render(proc, 1.4,
                        {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                         {(int) (0.6 * kSr), juce::MidiMessage::noteOff(1, 69)},
                         {(int) (0.7 * kSr), juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "alt legato diff=%.4f", diffRms(a, b, 0.75, 1.3));
        audit("d30 Osc-WaveLegato", diffRms(a, b, 0.75, 1.3) > 0.001, buf);
        double dh1 = diffNote([&] { setDevRaw(proc, 52, 0); }, [&] { setDevRaw(proc, 52, 1); });
        std::snprintf(buf, sizeof(buf), "synth harm diff=%.4f", dh1);
        audit("d52 Synth Harmonics", dh1 > 0.001, buf);
        double dh2 = diffNote([&] { setDevRaw(proc, 57, 0); }, [&] { setDevRaw(proc, 57, 1); });
        std::snprintf(buf, sizeof(buf), "osc2 harm diff=%.4f", dh2);
        audit("d57 Osc2 Harmonics", dh2 > 0.001, buf);
    }
    // Glide.
    {
        setupClean(proc);
        setDevRaw(proc, 8, 0.0f);
        setDevRaw(proc, 9, 0.15f);
        double early0 = measurePitch(renderNote(proc, 69, 1.0), 0.0, 0.15);
        setDevRaw(proc, 8, 1.0f);
        setDevRaw(proc, 11, 0.0f);
        auto g = renderNote(proc, 69, 1.5);
        double early = goertzel(g, 110, 0.0, 0.15);
        double late = measurePitch(g, 0.6, 1.0);
        std::snprintf(buf, sizeof(buf), "glide early g110=%.4f (no glide pitch %.1f) late=%.1f", early, early0, late);
        audit("d8 Glide-Amout + d11 dir A", early > 0.001 && std::abs(late - 440) < 30, buf);
        setDevRaw(proc, 11, 3.0f);
        auto g2 = renderNote(proc, 69, 1.5);
        double earlyD = measurePitch(g2, 0.02, 0.12);
        std::snprintf(buf, sizeof(buf), "glide dir D early=%.1f", earlyD);
        audit("d11 Glide-Dir D", earlyD > 470, buf);
        setDevRaw(proc, 11, 0.0f);
        setDevRaw(proc, 9, 0.05f);
        auto fast = renderNote(proc, 69, 1.0);
        setDevRaw(proc, 9, 0.9f);
        auto slow = renderNote(proc, 69, 1.0);
        std::snprintf(buf, sizeof(buf), "glide speed diff=%.4f", diffRms(fast, slow, 0.0, 0.5));
        audit("d9 Glide-Speed", diffRms(fast, slow, 0.0, 0.5) > 0.001, buf);
        // Glide-Multi (legato): held second note glides only
        // when d10=1 (GLIDE_LEGATO off).
        auto glideSecond = [&](float multi) {
            setupClean(proc);
            setDevRaw(proc, 8, 1.0f);
            setDevRaw(proc, 9, 0.4f);
            setDevRaw(proc, 10, multi);
            return render(proc, 1.6,
                          {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                           {(int) (0.8 * kSr), juce::MidiMessage::noteOn(1, 76, 0.9f)}});
        };
        auto ga = glideSecond(0.0f);
        auto gb = glideSecond(1.0f);
        std::snprintf(buf, sizeof(buf), "glide legato diff=%.4f", diffRms(ga, gb, 0.8, 1.2));
        audit("d10 Glide-Multi (legato)", diffRms(ga, gb, 0.8, 1.2) > 0.001, buf);
    }
    // LFO.
    {
        setupClean(proc);
        setDevRaw(proc, 18, 0.0f);
        setDevRaw(proc, 34, 0.0f);
        setDevRaw(proc, 31, 0.6f);
        auto flat = renderNote(proc, 69, 1.6);
        setDevRaw(proc, 34, 0.9f);
        auto vib = renderNote(proc, 69, 1.6);
        std::snprintf(buf, sizeof(buf), "lfo depth spread flat=%.1f vib=%.1f", pitchSpread(flat, 0.2, 1.4),
                      pitchSpread(vib, 0.2, 1.4));
        audit("d34 LFO-Depth + d18 routing osc", pitchSpread(vib, 0.2, 1.4) > pitchSpread(flat, 0.2, 1.4) + 3, buf);
        setupClean(proc);
        setDevRaw(proc, 18, 1.0f);
        setDevRaw(proc, 34, 0.9f);
        setDevRaw(proc, 31, 0.6f);
        auto trem = renderNote(proc, 69, 1.6);
        std::snprintf(buf, sizeof(buf), "lfo amp spread=%.4f", rmsSpread(trem, 0.2, 1.4));
        audit("d18 LFO-Routing amp", rmsSpread(trem, 0.2, 1.4) > 0.002, buf);
        double drate = diffNote(
            [&] {
                setDevRaw(proc, 18, 0);
                setDevRaw(proc, 34, 0.9f);
                setDevRaw(proc, 31, 0.2f);
            },
            [&] {
                setDevRaw(proc, 18, 0);
                setDevRaw(proc, 34, 0.9f);
                setDevRaw(proc, 31, 0.8f);
            },
            0.05, 1.0);
        // renderNote is 1.0s in diffNote; ok
        std::snprintf(buf, sizeof(buf), "lfo rate diff=%.4f", drate);
        audit("d31 LFO-Rate", drate > 0.001, buf);
        setupClean(proc);
        setDevRaw(proc, 18, 0);
        setDevRaw(proc, 34, 0.9f);
        setDevRaw(proc, 31, 0.6f);
        setDevRaw(proc, 32, 0.0f);
        auto imm = renderNote(proc, 69, 1.6);
        setDevRaw(proc, 32, 0.9f);
        auto slow = renderNote(proc, 69, 1.6);
        std::snprintf(buf, sizeof(buf), "lfo attack spread imm=%.1f slow=%.1f", pitchSpread(imm, 0.05, 0.5),
                      pitchSpread(slow, 0.05, 0.5));
        audit("d32 LFO-Attack", pitchSpread(imm, 0.05, 0.5) > pitchSpread(slow, 0.05, 0.5) + 2, buf);
        setupClean(proc);
        setDevRaw(proc, 18, 0);
        setDevRaw(proc, 34, 0.9f);
        setDevRaw(proc, 31, 0.6f);
        setDevRaw(proc, 33, 0.2f);
        auto delayed = renderNote(proc, 69, 1.6);
        std::snprintf(buf, sizeof(buf), "lfo delay early spread=%.1f late=%.1f", pitchSpread(delayed, 0.05, 0.5),
                      pitchSpread(delayed, 1.0, 1.5));
        audit("d33 LFO-Delay", pitchSpread(delayed, 1.0, 1.5) > pitchSpread(delayed, 0.05, 0.5) + 2, buf);
        double dwave = diffNote(
            [&] {
                setDevRaw(proc, 18, 0);
                setDevRaw(proc, 34, 0.9f);
                setDevRaw(proc, 31, 0.6f);
                setDevRaw(proc, 20, 0);
            },
            [&] {
                setDevRaw(proc, 18, 0);
                setDevRaw(proc, 34, 0.9f);
                setDevRaw(proc, 31, 0.6f);
                setDevRaw(proc, 20, 3);
            });
        std::snprintf(buf, sizeof(buf), "lfo wave diff=%.4f", dwave);
        audit("d20 LFO-Waveform", dwave > 0.001, buf);
        // Multi LFO: two notes, per-voice LFO phase vs single.
        auto twoNotes = [&](float multi) {
            setupClean(proc);
            setDevRaw(proc, 18, 0);
            setDevRaw(proc, 34, 0.9f);
            setDevRaw(proc, 31, 0.6f);
            setDevRaw(proc, 19, multi);
            return render(proc, 1.6,
                          {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                           {(int) (0.5 * kSr), juce::MidiMessage::noteOn(1, 76, 0.9f)}});
        };
        auto ma = twoNotes(0.0f);
        auto mb = twoNotes(1.0f);
        std::snprintf(buf, sizeof(buf), "multi lfo diff=%.4f", diffRms(ma, mb, 0.6, 1.4));
        audit("d19 LFO-Muli (multi)", diffRms(ma, mb, 0.6, 1.4) > 0.001, buf);
    }
    // Envelope d66..69.
    {
        setupClean(proc);
        setDevRaw(proc, 66, 0.0f);
        double fast = noteRms(69, 0.005, 0.1);
        setDevRaw(proc, 66, 0.8f);
        double slow = noteRms(69, 0.005, 0.1);
        std::snprintf(buf, sizeof(buf), "attack fast=%.4f slow=%.4f", fast, slow);
        audit("d66 Attack", fast > slow * 1.5, buf);
        setupClean(proc);
        setDevRaw(proc, 67, 0.0f);
        setDevRaw(proc, 68, 0.2f);
        double dFast = noteRms(69, 0.3, 0.7);
        setDevRaw(proc, 67, 0.9f);
        double dSlow = noteRms(69, 0.3, 0.7);
        std::snprintf(buf, sizeof(buf), "decay fast=%.4f slow=%.4f", dFast, dSlow);
        audit("d67 Decay", dSlow > dFast * 1.3, buf);
        setupClean(proc);
        setDevRaw(proc, 68, 0.1f);
        double sLo = noteRms(69, 0.4, 0.8);
        setDevRaw(proc, 68, 1.0f);
        double sHi = noteRms(69, 0.4, 0.8);
        std::snprintf(buf, sizeof(buf), "sustain lo=%.4f hi=%.4f", sLo, sHi);
        audit("d68 Sustain", sHi > sLo * 2, buf);
        setupClean(proc);
        setDevRaw(proc, 69, 0.0f);
        auto a = render(
            proc, 1.4,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}, {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        setDevRaw(proc, 69, 0.8f);
        auto b = render(
            proc, 1.4,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}, {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        std::snprintf(buf, sizeof(buf), "release short=%.5f long=%.5f", rms(a, 0.9, 1.3), rms(b, 0.9, 1.3));
        audit("d69 Release", rms(b, 0.9, 1.3) > rms(a, 0.9, 1.3) + 0.001, buf);
    }
    // Performance: polyphony, pedal, CC123/120, panic, bend, wheel.
    {
        setupClean(proc);
        auto chord = render(proc, 1.0,
                            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                             {0, juce::MidiMessage::noteOn(1, 64, 0.9f)},
                             {0, juce::MidiMessage::noteOn(1, 67, 0.9f)},
                             {0, juce::MidiMessage::noteOn(1, 72, 0.9f)},
                             {0, juce::MidiMessage::noteOn(1, 76, 0.9f)},
                             {0, juce::MidiMessage::noteOn(1, 79, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "chord rms=%.4f g60=%.4f g79=%.4f", rms(chord, 0.05, 0.7),
                      goertzel(chord, 261.6, 0.1, 0.7), goertzel(chord, 784.0, 0.1, 0.7));
        audit("polyphony 6-note chord", rms(chord, 0.05, 0.7) > 0.005 && goertzel(chord, 261.6, 0.1, 0.7) > 0.001, buf);
        setupClean(proc);
        auto pedal = render(proc, 1.6,
                            {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
                             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 69)},
                             {(int) (1.0 * kSr), juce::MidiMessage::controllerEvent(1, 64, 0)}});
        std::snprintf(buf, sizeof(buf), "pedal held=%.4f after=%.5f", rms(pedal, 0.6, 0.95), rms(pedal, 1.4, 1.6));
        audit("sustain pedal", rms(pedal, 0.6, 0.95) > 0.003 && rms(pedal, 1.4, 1.6) < 0.002, buf);
        setupClean(proc);
        auto cc = render(proc, 1.4,
                         {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                          {(int) (0.4 * kSr), juce::MidiMessage::controllerEvent(1, 123, 0)}});
        auto cc2 = render(proc, 1.4,
                          {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                           {(int) (0.4 * kSr), juce::MidiMessage::controllerEvent(1, 120, 0)}});
        std::snprintf(buf, sizeof(buf), "cc123 tail=%.5f cc120 tail=%.6f", rms(cc, 1.1, 1.4), rms(cc2, 0.5, 1.0));
        audit("CC123/CC120", rms(cc, 1.1, 1.4) < 0.002 && rms(cc2, 0.5, 1.0) < 0.001, buf);
        setupClean(proc);
        renderNote(proc, 69, 0.3);
        proc.requestPanic();
        double pr = rms(render(proc, 0.5, {}), 0.1, 0.5);
        std::snprintf(buf, sizeof(buf), "panic rms=%.6f", pr);
        audit("panic (editor close)", pr < 0.001, buf);
        setupClean(proc);
        auto bent = render(proc, 1.0,
                           {{0, juce::MidiMessage::pitchWheel(1, 16383)}, {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "bent pitch=%.1f", measurePitch(bent, 0.05, 0.6));
        audit("pitch wheel +2st", std::abs(measurePitch(bent, 0.05, 0.6) - 493.9) < 25, buf);
        setupClean(proc);
        auto rel = render(
            proc, 1.4,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}, {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        std::snprintf(buf, sizeof(buf), "release pitch=%.1f rms=%.4f", measurePitch(rel, 0.55, 0.9),
                      rms(rel, 0.55, 0.9));
        audit("pitch through release", std::abs(measurePitch(rel, 0.55, 0.9) - 440) < 25 && rms(rel, 0.55, 0.9) > 0.001,
              buf);
        double dwheel = diffNote(
            [&] {
                setDevRaw(proc, 34, 0.9f);
                setDevRaw(proc, 31, 0.6f);
            },
            [&] {
                setDevRaw(proc, 34, 0.9f);
                setDevRaw(proc, 31, 0.6f);
            });
        // CC1 wheel separately (diffNote has no CC):
        setupClean(proc);
        setDevRaw(proc, 34, 0.9f);
        setDevRaw(proc, 31, 0.6f);
        auto w0 = renderNote(proc, 69, 1.0);
        auto w1 =
            render(proc, 1.0,
                   {{0, juce::MidiMessage::controllerEvent(1, 1, 127)}, {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "wheel diff=%.4f (base %.6f)", diffRms(w0, w1, 0.05, 0.7), dwheel);
        audit("mod wheel CC1", diffRms(w0, w1, 0.05, 0.7) > 0.0005, buf);
    }

    std::printf("AUDIT SUMMARY %d/%d passed\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
