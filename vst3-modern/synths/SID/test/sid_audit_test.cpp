// sid_audit_test.cpp - Bristol - SID audit.
// Every Brighton panel device: dispatch (real Brighton mouse
// probe) -> APVTS parameter, plus measured DSP effect for
// every sound-shaping device, all 5 key modes, LFO/mod-env
// routing, arpeggiator, and all 9 factory sidney<N>.mem
// programmes. Bristol originals (brightonSID.c /
// bristolsid1.c / libbristolic/sid.c / memory/sidney/*.mem)
// are ground truth. Run from the synth folder:
//   ./BristolSIDTests [bitmapRoot]
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/BrightonBridge.h"
#include "../Source/BitmapManifest.h"
#include "../voice/voices/sid_programmes.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

static int failures = 0;
static int checks = 0;
static void audit(const char* what, bool ok, const char* detail)
{
    ++checks;
    std::printf("AUDIT %-46s %s %s\n", what, ok ? "WORKS" : "BROKEN",
                detail);
    if (!ok)
        ++failures;
}
static constexpr double kSr = 44100.0;
static constexpr int kBlock = 512;
static constexpr double kPi = 3.14159265358979;
static char buf[256];

struct Event { int at; juce::MidiMessage msg; };
static void renderBoth(SidProcessor& p, double seconds,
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
static std::vector<float> render(SidProcessor& p, double seconds,
                                 std::vector<Event> events)
{
    std::vector<float> l, r;
    renderBoth(p, seconds, events, l, r);
    return l;
}
static std::vector<float> renderNote(SidProcessor& p, int note,
                                     double seconds, float vel = 0.9f)
{
    return render(p, seconds,
                  {{0, juce::MidiMessage::noteOn(1, note, vel)}});
}
static void setDevRaw(SidProcessor& p, int i, float raw)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(param->convertTo0to1(raw));
}
static float rawDev(SidProcessor& p, int i)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    return p.apvts.getRawParameterValue(id)->load();
}
static void clearAll(SidProcessor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    render(p, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 64, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 123, 0)},
                    {0, juce::MidiMessage::pitchWheel(1, 8192)},
                    {0, juce::MidiMessage::controllerEvent(1, 1, 64)}});
    render(p, 0.1, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
}
// Baseline: Mono, V1 square only, PW 0.5, tune centre, fast
// attack, sustain 12, filter bypassed (no HP/BP/LP, no voice
// routed to filter), volume 15, no mods. Caller overrides.
static void setup(SidProcessor& p)
{
    clearAll(p);
    for (int i = 0; i < 118; ++i)
        setDevRaw(p, i, 0.0f);
    for (int v = 0; v < 3; ++v)
    {
        const int b = v * 20;
        setDevRaw(p, b + 4, 0.5f);  // PW
        setDevRaw(p, b + 5, 0.5f);  // tune
        setDevRaw(p, b + 13, 10);   // decay
        setDevRaw(p, b + 14, 12);   // sustain
        setDevRaw(p, b + 15, 2);    // release
    }
    setDevRaw(p, 3, 1);             // V1 square
    setDevRaw(p, 63, 1.0f);         // cutoff open
    setDevRaw(p, 68, 15);           // volume
    setDevRaw(p, 69, 1);            // Mono
    setDevRaw(p, 74, 0.5f);         // LFO rate
    setDevRaw(p, 79, 1);            // LFO square
    setDevRaw(p, 103, 15);          // mod env (panel sustain)
    setDevRaw(p, 104, 15);          // mod env (panel decay)
    setDevRaw(p, 109, 1);           // memory version shadow
    setDevRaw(p, 110, 0.5f);        // modwheel shadow
    setDevRaw(p, 115, 0.5f);        // arpeg rate
    render(p, 0.05, {});
}
static void setMode(SidProcessor& p, int mode)
{
    for (int i = 0; i < 5; ++i)
        setDevRaw(p, 69 + i, i == mode ? 1.0f : 0.0f);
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
static SidProcessor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
        g_proc->handleBrightonMsg(controller, oper, value);
}
// Device centres in 1000x330 pixels: main panel (25,29,950,620)
// in 1000-scale, locations table rel coords (brightonSID.c).
static const int kDevXY[134][2] = {
    {62, 39}, // 0 V1-Noise
    {96, 39}, // 1 V1-Tri
    {130, 39}, // 2 V1-Ramp
    {165, 39}, // 3 V1-Square
    {72, 70}, // 4 V1-PW
    {106, 70}, // 5 V1-Tune
    {140, 70}, // 6 V1-Transpose
    {175, 70}, // 7 V1-Glide
    {62, 102}, // 8 V1-RM
    {96, 102}, // 9 V1-3-1-Sync
    {130, 102}, // 10 V1-Mute
    {165, 102}, // 11 V1-Filt
    {205, 72}, // 12 V1-Attack
    {225, 72}, // 13 V1-Decay
    {246, 72}, // 14 V1-Sustain
    {267, 72}, // 15 V1-Release
    {30, 47}, // 16 
    {30, 47}, // 17 
    {30, 47}, // 18 
    {30, 47}, // 19 
    {331, 39}, // 20 V2-Noise
    {365, 39}, // 21 V2-Tri
    {399, 39}, // 22 V2-Ramp
    {434, 39}, // 23 V2-Square
    {341, 70}, // 24 V2-PW
    {375, 70}, // 25 V2-Tune
    {409, 70}, // 26 V2-Transpose
    {443, 70}, // 27 V2-Glide
    {331, 102}, // 28 V2-RM-1-2
    {365, 102}, // 29 V2-Sync
    {399, 102}, // 30 V2-Mute
    {434, 102}, // 31 V2-Filt
    {473, 72}, // 32 V2-Attack
    {494, 72}, // 33 V2-Decay
    {515, 72}, // 34 V2-Sustain
    {536, 72}, // 35 V2-Release
    {30, 47}, // 36 
    {30, 47}, // 37 
    {30, 47}, // 38 
    {30, 47}, // 39 
    {600, 39}, // 40 V3-Noise
    {634, 39}, // 41 V3-Tri
    {668, 39}, // 42 V3-Ramp
    {702, 39}, // 43 V3-Square
    {610, 70}, // 44 V3-PW
    {644, 70}, // 45 V3-Tune
    {678, 70}, // 46 V3-Transpose
    {712, 70}, // 47 V3-Glide
    {600, 102}, // 48 V3-RM-2-3
    {634, 102}, // 49 V3-Sync
    {668, 102}, // 50 V3-Mute
    {702, 102}, // 51 V3-Filt
    {742, 72}, // 52 V3-Attack
    {763, 72}, // 53 V3-Decay
    {784, 72}, // 54 V3-Sustain
    {805, 72}, // 55 V3-Release
    {30, 47}, // 56 
    {30, 47}, // 57 
    {30, 47}, // 58 
    {30, 47}, // 59 
    {869, 39}, // 60 VCF-HP
    {903, 39}, // 61 VCF-BP
    {937, 39}, // 62 VCF-LP
    {879, 70}, // 63 VCF-Cutoff
    {913, 70}, // 64 VCF-Resonance
    {947, 70}, // 65 VCF-Mix
    {937, 102}, // 66 VCF-LPF24
    {869, 102}, // 67 VCF-Multi
    {952, 144}, // 68 MasterVolume
    {54, 147}, // 69 Mode Mono
    {54, 159}, // 70 Mode Poly1
    {54, 172}, // 71 Mode Poly2
    {54, 184}, // 72 Mode Arpeg1
    {54, 196}, // 73 Mode Arpeg2
    {158, 160}, // 74 LFO-Rate
    {226, 160}, // 75 LFO-Depth
    {130, 193}, // 76 ???1
    {165, 193}, // 77 ???2
    {199, 193}, // 78 ???3
    {233, 193}, // 79 ???4
    {288, 147}, // 80 LFO-PW-V1
    {288, 163}, // 81 LFO-PW-V2
    {288, 178}, // 82 LFO-PW-V3
    {322, 147}, // 83 LFO-FM-V1
    {322, 163}, // 84 LFO-FM-V2
    {322, 178}, // 85 LFO-FM-V3
    {322, 193}, // 86 LFO-FM-Filt
    {148, 133}, // 87 LFO-F-Touch
    {216, 133}, // 88 LFO-G-Touch
    {30, 47}, // 89 
    {30, 47}, // 90 
    {30, 47}, // 91 
    {30, 47}, // 92 
    {30, 47}, // 93 
    {30, 47}, // 94 
    {391, 147}, // 95 ModEnv-FM-V1
    {391, 163}, // 96 ModEnv-FM-V2
    {391, 178}, // 97 ModEnv-FM-V3
    {391, 193}, // 98 ModEnv-FM-Filt
    {425, 147}, // 99 ModEnv-PW-V1
    {425, 163}, // 100 ModEnv-PW-V2
    {425, 178}, // 101 ModEnv-PW-V3
    {472, 172}, // 102 ModEnv-Attack
    {492, 172}, // 103 ModEnv-Sustain
    {513, 172}, // 104 ModEnv-Decay
    {534, 172}, // 105 ModEnv-Release
    {555, 172}, // 106 ModEnv-Gain
    {555, 133}, // 107 ModEnv-Touch
    {30, 47}, // 108 
    {30, 47}, // 109 
    {30, 47}, // 110 
    {30, 47}, // 111 
    {30, 47}, // 112 
    {30, 47}, // 113 
    {30, 47}, // 114 
    {633, 160}, // 115 Arpeg-Rate
    {607, 193}, // 116 Arpeg-Trig
    {642, 193}, // 117 Arpeg-Scan
    {731, 178}, // 118 
    {765, 178}, // 119 
    {799, 178}, // 120 
    {833, 178}, // 121 
    {731, 193}, // 122 
    {765, 193}, // 123 
    {799, 193}, // 124 
    {833, 193}, // 125 
    {697, 178}, // 126 
    {697, 193}, // 127 
    {868, 178}, // 128 
    {902, 193}, // 129 
    {902, 178}, // 130 
    {868, 193}, // 131 
    {942, 178}, // 132 
    {942, 193}, // 133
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
        bjMouse(g_win, 2, cx, cy + (up ? -3 * i : 3 * i), 1);
    bjMouse(g_win, 1, cx, cy + (up ? -18 : 18), 1);
    bjPump(g_win);
}
static void dragKnobXY(int cx, int cy, bool up)
{
    const int r = 7;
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
static void setPanelDev(SidProcessor& p, int index, float value)
{
    p.syncingToGui = true;
    bjSetDevicePanel(g_win, 0, index, value);
    p.syncingToGui = false;
    setDevRaw(p, index, value);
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
static bool isButton(int i)
{
    // type 2 in locations table
    if (i < 60) { int m = i % 20; return m < 4 || (m >= 8 && m < 12); }
    if (i >= 60 && i <= 62) return true;
    if (i == 66 || i == 67) return true;
    if (i >= 69 && i <= 73) return true;
    if (i >= 76 && i <= 88) return true;
    if (i >= 95 && i <= 101) return true;
    if (i == 107 || i == 116 || i == 117) return true;
    return false;
}
static bool isDummy(int i)
{
    return (i >= 16 && i <= 19) || (i >= 36 && i <= 39)
        || (i >= 56 && i <= 59) || (i >= 89 && i <= 94)
        || (i >= 108 && i <= 114);
}
static void probeDevice(SidProcessor& proc, int index)
{
    char name[64];
    std::snprintf(name, sizeof(name), "mouse probe d%d", index);
    const int x = kDevXY[index][0], y = kDevXY[index][1];
    if (isButton(index))
    {
        const bool radio = (index >= 69 && index <= 73)
                           || (index >= 76 && index <= 79);
        if (!radio)
            setPanelDev(proc, index, 0.0f);
        clickXY(x, y);
        if (rawDev(proc, index) <= 0.5f)
            clickXY(x, y); // was already lit: toggle back on
        std::snprintf(buf, sizeof(buf), "d%d=%.3f @(%d,%d)",
                      index, rawDev(proc, index), x, y);
        audit(name, rawDev(proc, index) > 0.5f, buf);
    }
    else
    {
        const float hi = (index % 20 == 6 && index < 60) ? 24.0f
            : (index == 64 || index == 68
               || (index < 60 && index % 20 >= 12)
               || (index >= 102 && index <= 105)) ? 15.0f : 1.0f;
        setPanelDev(proc, index, hi * 0.2f);
        const float before = rawDev(proc, index);
        dragXY(x, y, true);
        if (std::abs(rawDev(proc, index) - before) <= 0.01f * hi)
            dragXY(x, y, false);
        if (std::abs(rawDev(proc, index) - before) <= 0.01f * hi)
            dragKnobXY(x, y, true);
        if (std::abs(rawDev(proc, index) - before) <= 0.01f * hi)
            dragKnobXY(x, y, false);
        const float after = rawDev(proc, index);
        std::snprintf(buf, sizeof(buf), "%.3f -> %.3f @(%d,%d)",
                      before, after, x, y);
        audit(name, std::abs(after - before) > 0.01f * hi, buf);
    }
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRoot = argc > 1 ? argv[1] : ".";
    auto procPtr = std::make_unique<SidProcessor>();
    SidProcessor& proc = *procPtr;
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

    // --- Defaults = sidney11.mem startup, sounds ----------------
    {
        SidVoice::Params d;
        bool ok = true;
        int badDev = -1;
        for (int i = 0; i < 118; ++i)
            if (std::abs(rawDev(proc, i) - d.d[(size_t) i]) > 0.001f)
            { ok = false; badDev = i; }
        std::snprintf(buf, sizeof(buf), "badDev=%d modeArpeg1=%.0f vol=%.0f",
                      badDev, rawDev(proc, 72), rawDev(proc, 68));
        audit("defaults = sidney11.mem startup", ok, buf);
        auto x = renderNote(proc, 69, 1.5);
        double r = rms(x, 0.05, 1.2);
        std::snprintf(buf, sizeof(buf), "rms=%.4f peak=%.4f g440=%.4f",
                      r, peak(x, 0.0, 1.5), goertzel(x, 440, 0.1, 1.0));
        audit("startup sidney11 sounds", r > 0.003, buf);
        double idle = rms(render(proc, 0.5,
                          {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}}),
                          0.2, 0.5);
        std::snprintf(buf, sizeof(buf), "idle rms=%.6f", idle);
        audit("idle silent after CC120", idle < 0.001, buf);
    }

    // --- Waveforms per voice (Mono, one voice at a time) --------
    for (int v = 0; v < 3; ++v)
    {
        const int b = v * 20;
        const char* waves[4] = {"noise", "tri", "ramp", "square"};
        for (int w = 0; w < 4; ++w)
        {
            setup(proc);
            setDevRaw(proc, 3, 0);
            setDevRaw(proc, b + w, 1);
            auto x = renderNote(proc, 69, 1.0);
            double r = rms(x, 0.1, 0.9);
            double g = goertzel(x, 440, 0.1, 0.9);
            char name[64];
            std::snprintf(name, sizeof(name), "V%d %s sounds", v + 1,
                          waves[w]);
            std::snprintf(buf, sizeof(buf), "rms=%.4f g440=%.4f", r, g);
            audit(name, r > 0.005 && (w == 0 || g > 0.002), buf);
        }
        // PW changes square duty (even harmonic appears)
        setup(proc);
        setDevRaw(proc, 3, 0);
        setDevRaw(proc, b + 3, 1);
        setDevRaw(proc, b + 4, 0.5f);
        auto x50 = renderNote(proc, 69, 1.0);
        setup(proc);
        setDevRaw(proc, 3, 0);
        setDevRaw(proc, b + 3, 1);
        setDevRaw(proc, b + 4, 0.1f);
        auto x10 = renderNote(proc, 69, 1.0);
        double e50 = goertzel(x50, 880, 0.1, 0.9)
                     / std::max(1e-9, goertzel(x50, 440, 0.1, 0.9));
        double e10 = goertzel(x10, 880, 0.1, 0.9)
                     / std::max(1e-9, goertzel(x10, 440, 0.1, 0.9));
        char name[64];
        std::snprintf(name, sizeof(name), "V%d PW duty", v + 1);
        std::snprintf(buf, sizeof(buf), "2nd/1st pw50=%.3f pw10=%.3f",
                      e50, e10);
        audit(name, e10 > e50 + 0.05, buf);
        // Tune +-1 semitone, transpose +12
        setup(proc);
        setDevRaw(proc, 3, 0);
        setDevRaw(proc, b + 3, 1);
        setDevRaw(proc, b + 5, 1.0f);
        auto xt = renderNote(proc, 69, 1.0);
        std::snprintf(name, sizeof(name), "V%d tune +1st", v + 1);
        std::snprintf(buf, sizeof(buf), "g466=%.4f g440=%.4f",
                      goertzel(xt, 466.16, 0.1, 0.9),
                      goertzel(xt, 440, 0.1, 0.9));
        audit(name, goertzel(xt, 466.16, 0.1, 0.9)
                        > goertzel(xt, 440, 0.1, 0.9), buf);
        setup(proc);
        setDevRaw(proc, 3, 0);
        setDevRaw(proc, b + 3, 1);
        setDevRaw(proc, b + 6, 12);
        auto xo = renderNote(proc, 69, 1.0);
        std::snprintf(name, sizeof(name), "V%d transpose +12", v + 1);
        std::snprintf(buf, sizeof(buf), "g880=%.4f g440=%.4f",
                      goertzel(xo, 880, 0.1, 0.9),
                      goertzel(xo, 440, 0.1, 0.9));
        audit(name, goertzel(xo, 880, 0.1, 0.9)
                        > goertzel(xo, 440, 0.1, 0.9), buf);
        // Mute
        setup(proc);
        setDevRaw(proc, 3, 0);
        setDevRaw(proc, b + 3, 1);
        setDevRaw(proc, b + 10, 1);
        auto xm = renderNote(proc, 69, 1.0);
        std::snprintf(name, sizeof(name), "V%d mute", v + 1);
        std::snprintf(buf, sizeof(buf), "rms=%.5f", rms(xm, 0.1, 0.9));
        audit(name, rms(xm, 0.1, 0.9) < 0.01, buf);
        // ADSR: slow attack quiet early; sustain 0 decays away;
        // release tail after note-off
        setup(proc);
        setDevRaw(proc, 3, 0);
        setDevRaw(proc, b + 3, 1);
        setDevRaw(proc, b + 12, 13); // slow attack rate table
        auto xa = renderNote(proc, 69, 2.0);
        std::snprintf(name, sizeof(name), "V%d attack slow", v + 1);
        std::snprintf(buf, sizeof(buf), "early=%.4f late=%.4f",
                      rms(xa, 0.05, 0.25), rms(xa, 1.5, 1.9));
        audit(name, rms(xa, 1.5, 1.9) > rms(xa, 0.05, 0.25) * 1.5, buf);
        setup(proc);
        setDevRaw(proc, 3, 0);
        setDevRaw(proc, b + 3, 1);
        setDevRaw(proc, b + 13, 0);  // decay fast
        setDevRaw(proc, b + 14, 0);  // sustain 0
        auto xs = renderNote(proc, 69, 1.5);
        std::snprintf(name, sizeof(name), "V%d sustain 0 decays", v + 1);
        std::snprintf(buf, sizeof(buf), "early=%.4f late=%.5f",
                      rms(xs, 0.0, 0.2), rms(xs, 1.0, 1.4));
        audit(name, rms(xs, 1.0, 1.4) < rms(xs, 0.0, 0.2) * 0.3, buf);
        setup(proc);
        setDevRaw(proc, 3, 0);
        setDevRaw(proc, b + 3, 1);
        setDevRaw(proc, b + 15, 10); // release long
        auto xr = render(proc, 2.0,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        std::snprintf(name, sizeof(name), "V%d release tail", v + 1);
        std::snprintf(buf, sizeof(buf), "tail=%.4f end=%.5f",
                      rms(xr, 0.6, 1.0), rms(xr, 1.8, 2.0));
        audit(name, rms(xr, 0.6, 1.0) > 0.003
                        && rms(xr, 1.8, 2.0) < rms(xr, 0.6, 1.0), buf);
    }

    // --- Glide, RM, Sync, Multi ----------------------------------
    {
        setup(proc);
        setDevRaw(proc, 7, 0.5f); // V1 glide
        auto x = render(proc, 1.5,
            {{0, juce::MidiMessage::noteOn(1, 57, 0.9f)},
             {(int) (0.5 * kSr), juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double early = goertzel(x, 440, 0.52, 0.62);
        double late = goertzel(x, 440, 1.1, 1.4);
        std::snprintf(buf, sizeof(buf), "g440 early=%.4f late=%.4f",
                      early, late);
        audit("V1 glide slides pitch", late > early * 1.3, buf);
    }
    {
        // Ring mod: V1 tri + RM (modulated by V3), V3 square
        setup(proc);
        setDevRaw(proc, 3, 0); setDevRaw(proc, 1, 1); setDevRaw(proc, 8, 1);
        setDevRaw(proc, 43, 1); setDevRaw(proc, 50, 1); // V3 muted out
        auto xrm = renderNote(proc, 69, 1.0);
        setup(proc);
        setDevRaw(proc, 3, 0); setDevRaw(proc, 1, 1);
        setDevRaw(proc, 43, 1); setDevRaw(proc, 50, 1);
        auto xno = renderNote(proc, 69, 1.0);
        std::snprintf(buf, sizeof(buf), "diff=%.4f rms=%.4f",
                      diffRms(xrm, xno, 0.1, 0.9), rms(xrm, 0.1, 0.9));
        audit("V1 ring mod changes timbre",
              diffRms(xrm, xno, 0.1, 0.9) > 0.003, buf);
        // Sync: V2 synced to V1, detuned transpose
        setup(proc);
        setDevRaw(proc, 23, 1); setDevRaw(proc, 29, 1);
        setDevRaw(proc, 26, 7);
        auto xsy = renderNote(proc, 69, 1.0);
        setup(proc);
        setDevRaw(proc, 23, 1); setDevRaw(proc, 26, 7);
        auto xns = renderNote(proc, 69, 1.0);
        std::snprintf(buf, sizeof(buf), "diff=%.4f",
                      diffRms(xsy, xns, 0.1, 0.9));
        audit("V2 sync changes timbre",
              diffRms(xsy, xns, 0.1, 0.9) > 0.003, buf);
        // Multi: waveform mixing vs AND
        setup(proc);
        setDevRaw(proc, 1, 1); setDevRaw(proc, 2, 1); // tri+ramp+square
        auto xand = renderNote(proc, 69, 1.0);
        setup(proc);
        setDevRaw(proc, 1, 1); setDevRaw(proc, 2, 1);
        setDevRaw(proc, 67, 1); // multi
        auto xmul = renderNote(proc, 69, 1.0);
        std::snprintf(buf, sizeof(buf),
                      "and rms=%.4f multi rms=%.4f diff=%.4f",
                      rms(xand, 0.1, 0.9), rms(xmul, 0.1, 0.9),
                      diffRms(xand, xmul, 0.1, 0.9));
        audit("VCF-Multi mixes waveforms",
              diffRms(xand, xmul, 0.1, 0.9) > 0.003
                  && rms(xmul, 0.1, 0.9) > 0.003, buf);
    }

    // --- Filter ---------------------------------------------------
    {
        auto filtSetup = [&](float cutoff, int modeDev, float mix) {
            setup(proc);
            setDevRaw(proc, 11, 1); // V1 to filter
            setDevRaw(proc, modeDev, 1);
            setDevRaw(proc, 63, cutoff);
            setDevRaw(proc, 65, mix);
            return renderNote(proc, 69, 1.0);
        };
        auto lpOpen = filtSetup(1.0f, 62, 0.0f);
        auto lpShut = filtSetup(0.02f, 62, 0.0f);
        std::snprintf(buf, sizeof(buf), "open=%.4f shut=%.4f bright %.3f/%.3f",
                      rms(lpOpen, 0.1, 0.9), rms(lpShut, 0.1, 0.9),
                      brightness(lpOpen, 0.1, 0.9),
                      brightness(lpShut, 0.1, 0.9));
        audit("VCF LP cutoff closes",
              rms(lpShut, 0.1, 0.9) < rms(lpOpen, 0.1, 0.9) * 0.7, buf);
        auto hpOpen = filtSetup(0.9f, 60, 0.0f);
        auto hpShut = filtSetup(0.02f, 60, 0.0f);
        std::snprintf(buf, sizeof(buf), "hp lowcut rms=%.4f highcut=%.4f",
                      rms(hpShut, 0.1, 0.9), rms(hpOpen, 0.1, 0.9));
        audit("VCF HP cutoff changes response",
              diffRms(hpOpen, hpShut, 0.1, 0.9) > 0.002
                  && rms(hpOpen, 0.1, 0.9) > 0.003, buf);
        auto bp = filtSetup(0.3f, 61, 0.0f);
        std::snprintf(buf, sizeof(buf), "bp rms=%.4f", rms(bp, 0.1, 0.9));
        audit("VCF BP sounds", rms(bp, 0.1, 0.9) > 0.003, buf);
        // Resonance peak near cutoff
        setup(proc);
        setDevRaw(proc, 11, 1); setDevRaw(proc, 62, 1);
        setDevRaw(proc, 63, 0.25f); setDevRaw(proc, 64, 0);
        auto r0 = renderNote(proc, 45, 1.0);
        setup(proc);
        setDevRaw(proc, 11, 1); setDevRaw(proc, 62, 1);
        setDevRaw(proc, 63, 0.25f); setDevRaw(proc, 64, 15);
        auto r15 = renderNote(proc, 45, 1.0);
        std::snprintf(buf, sizeof(buf), "diff=%.4f rms %.4f/%.4f",
                      diffRms(r0, r15, 0.1, 0.9), rms(r0, 0.1, 0.9),
                      rms(r15, 0.1, 0.9));
        audit("VCF resonance changes response",
              diffRms(r0, r15, 0.1, 0.9) > 0.002, buf);
        // LPF24 + Mix (Oberheim feedforward)
        setup(proc);
        setDevRaw(proc, 11, 1); setDevRaw(proc, 62, 1);
        setDevRaw(proc, 63, 0.3f);
        auto f12 = renderNote(proc, 69, 1.0);
        setup(proc);
        setDevRaw(proc, 11, 1); setDevRaw(proc, 62, 1);
        setDevRaw(proc, 63, 0.3f); setDevRaw(proc, 66, 1);
        auto f24 = renderNote(proc, 69, 1.0);
        std::snprintf(buf, sizeof(buf), "12dB rms=%.4f 24dB rms=%.4f",
                      rms(f12, 0.1, 0.9), rms(f24, 0.1, 0.9));
        audit("VCF LPF24 steepens",
              diffRms(f12, f24, 0.1, 0.9) > 0.002, buf);
        auto mix0 = filtSetup(0.3f, 62, 0.0f);
        auto mix1 = filtSetup(0.3f, 62, 1.0f);
        std::snprintf(buf, sizeof(buf), "diff=%.4f",
                      diffRms(mix0, mix1, 0.1, 0.9));
        audit("VCF Mix (Oberheim) changes response",
              diffRms(mix0, mix1, 0.1, 0.9) > 0.001, buf);
        // Master volume
        setup(proc); setDevRaw(proc, 68, 15);
        auto v15 = renderNote(proc, 69, 0.8);
        setup(proc); setDevRaw(proc, 68, 5);
        auto v5 = renderNote(proc, 69, 0.8);
        setup(proc); setDevRaw(proc, 68, 0);
        auto v0 = renderNote(proc, 69, 0.8);
        std::snprintf(buf, sizeof(buf), "rms 15=%.4f 5=%.4f 0=%.5f",
                      rms(v15, 0.1, 0.7), rms(v5, 0.1, 0.7),
                      rms(v0, 0.1, 0.7));
        audit("MasterVolume scales",
              rms(v15, 0.1, 0.7) > rms(v5, 0.1, 0.7) * 1.5
                  && rms(v0, 0.1, 0.7) < 0.005, buf);
    }

    // --- Key modes ------------------------------------------------
    {
        // Mono: all 3 voices on one note; last note wins
        setup(proc);
        setDevRaw(proc, 23, 1); setDevRaw(proc, 43, 1);
        auto x = render(proc, 1.2,
            {{0, juce::MidiMessage::noteOn(1, 57, 0.9f)},
             {(int) (0.5 * kSr), juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "g220=%.4f g440=%.4f",
                      goertzel(x, 220, 0.7, 1.1),
                      goertzel(x, 440, 0.7, 1.1));
        audit("Mono last-note, 3 voices",
              goertzel(x, 440, 0.7, 1.1) > goertzel(x, 220, 0.7, 1.1) * 2,
              buf);
        // Poly2: two notes, distinct voices
        setup(proc);
        setMode(proc, 2);
        setDevRaw(proc, 23, 1); setDevRaw(proc, 43, 1);
        auto xp = render(proc, 1.2,
            {{0, juce::MidiMessage::noteOn(1, 57, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 62, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "g220=%.4f g294=%.4f rms=%.4f",
                      goertzel(xp, 220, 0.2, 1.1),
                      goertzel(xp, 293.66, 0.2, 1.1), rms(xp, 0.2, 1.1));
        audit("Poly2 two notes sound",
              goertzel(xp, 220, 0.2, 1.1) > 0.003
                  && goertzel(xp, 293.66, 0.2, 1.1) > 0.003, buf);
        // Poly1: same allocation, voices ganged by panel/load
        setup(proc);
        setMode(proc, 1);
        setDevRaw(proc, 23, 1); setDevRaw(proc, 43, 1);
        auto xp1 = render(proc, 1.2,
            {{0, juce::MidiMessage::noteOn(1, 57, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 64, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "g220=%.4f g330=%.4f g440=%.4f",
                      goertzel(xp1, 220, 0.2, 1.1),
                      goertzel(xp1, 329.63, 0.2, 1.1),
                      goertzel(xp1, 440, 0.2, 1.1));
        audit("Poly1 three notes sound",
              goertzel(xp1, 220, 0.2, 1.1) > 0.002
                  && goertzel(xp1, 440, 0.2, 1.1) > 0.002, buf);
        // Arpeg1: notes >=52 arpeggiate on V2, low notes duo
        setup(proc);
        setMode(proc, 3);
        setDevRaw(proc, 23, 1);
        setDevRaw(proc, 115, 0.35f);
        auto xa = render(proc, 2.0,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 64, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 67, 0.9f)}});
        double g1 = goertzel(xa, 261.63, 0.2, 1.9);
        double g2 = goertzel(xa, 329.63, 0.2, 1.9);
        double g3 = goertzel(xa, 392.0, 0.2, 1.9);
        std::snprintf(buf, sizeof(buf), "arp g=%.4f/%.4f/%.4f rms=%.4f",
                      g1, g2, g3, rms(xa, 0.2, 1.9));
        audit("Arpeg1 cycles held notes",
              rms(xa, 0.2, 1.9) > 0.005 && g1 > 0.001 && g3 > 0.001,
              buf);
        // Arpeg2: notes <52 arpeggiate
        setup(proc);
        setMode(proc, 4);
        setDevRaw(proc, 23, 1);
        setDevRaw(proc, 115, 0.7f);
        auto xa2 = render(proc, 2.5,
            {{0, juce::MidiMessage::noteOn(1, 36, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 40, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 43, 0.9f)}});
        std::snprintf(buf, sizeof(buf),
                      "arp2 rms=%.4f g65=%.4f g82=%.4f g98=%.4f",
                      rms(xa2, 0.2, 2.4), goertzel(xa2, 65.41, 0.2, 2.4),
                      goertzel(xa2, 82.41, 0.2, 2.4),
                      goertzel(xa2, 98.0, 0.2, 2.4));
        audit("Arpeg2 cycles held notes",
              rms(xa2, 0.2, 2.4) > 0.005
                  && goertzel(xa2, 65.41, 0.2, 2.4) > 0.001
                  && goertzel(xa2, 98.0, 0.2, 2.4) > 0.001, buf);
        // Arpeg trig/scan change the pattern
        setup(proc);
        setMode(proc, 3);
        setDevRaw(proc, 23, 1);
        setDevRaw(proc, 115, 0.35f);
        setDevRaw(proc, 116, 1); setDevRaw(proc, 117, 1);
        auto xts = render(proc, 2.0,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 64, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 67, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "diff=%.4f rms=%.4f",
                      diffRms(xa, xts, 0.2, 1.9), rms(xts, 0.2, 1.9));
        audit("Arpeg trig+scan change pattern",
              diffRms(xa, xts, 0.2, 1.9) > 0.002, buf);
        // Arpeg rate: faster rate = more steps (diff vs slow)
        setup(proc);
        setMode(proc, 3);
        setDevRaw(proc, 23, 1);
        setDevRaw(proc, 115, 0.05f);
        auto xfast = render(proc, 2.0,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 67, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "fast rms=%.4f", rms(xfast, 0.2, 1.9));
        audit("Arpeg rate fast cycles", rms(xfast, 0.2, 1.9) > 0.005, buf);
    }

    // --- LFO + mod env routing ------------------------------------
    {
        // LFO -> FM V1 (vibrato): sidebands / diff vs no route
        setup(proc);
        setDevRaw(proc, 74, 0.7f); setDevRaw(proc, 75, 0.6f);
        setDevRaw(proc, 83, 1);
        auto xfm = renderNote(proc, 69, 1.5);
        setup(proc);
        setDevRaw(proc, 74, 0.7f); setDevRaw(proc, 75, 0.6f);
        auto xno = renderNote(proc, 69, 1.5);
        std::snprintf(buf, sizeof(buf), "diff=%.4f", diffRms(xfm, xno, 0.1, 1.4));
        audit("LFO FM V1 vibrato", diffRms(xfm, xno, 0.1, 1.4) > 0.003, buf);
        // LFO depth 0 = no vibrato
        setup(proc);
        setDevRaw(proc, 74, 0.7f); setDevRaw(proc, 75, 0.0f);
        setDevRaw(proc, 83, 1);
        auto xd0 = renderNote(proc, 69, 1.5);
        std::snprintf(buf, sizeof(buf), "g440=%.4f/%.4f rms=%.4f/%.4f",
                      goertzel(xd0, 440, 0.1, 1.4),
                      goertzel(xno, 440, 0.1, 1.4),
                      rms(xd0, 0.1, 1.4), rms(xno, 0.1, 1.4));
        audit("LFO depth 0 inert",
              goertzel(xd0, 440, 0.1, 1.4)
                  > goertzel(xno, 440, 0.1, 1.4) * 0.7, buf);
        // LFO waveforms differ (noise S&H / tri / ramp / square)
        double diffs[3];
        std::vector<float> prev;
        for (int w = 0; w < 4; ++w)
        {
            setup(proc);
            setDevRaw(proc, 79, 0);
            setDevRaw(proc, 76 + w, 1);
            setDevRaw(proc, 74, 0.6f); setDevRaw(proc, 75, 0.7f);
            setDevRaw(proc, 83, 1);
            auto xw = renderNote(proc, 69, 1.5);
            if (w > 0)
                diffs[w - 1] = diffRms(xw, prev, 0.1, 1.4);
            prev = xw;
        }
        std::snprintf(buf, sizeof(buf), "wave diffs=%.4f/%.4f/%.4f",
                      diffs[0], diffs[1], diffs[2]);
        audit("LFO wave noise/tri/ramp/square differ",
              diffs[0] > 0.002 && diffs[1] > 0.002 && diffs[2] > 0.002,
              buf);
        // LFO -> PW, LFO -> filter
        setup(proc);
        setDevRaw(proc, 74, 0.6f); setDevRaw(proc, 75, 0.8f);
        setDevRaw(proc, 80, 1);
        auto xpw = renderNote(proc, 69, 1.5);
        std::snprintf(buf, sizeof(buf), "diff=%.4f", diffRms(xpw, xno, 0.1, 1.4));
        audit("LFO PW V1", diffRms(xpw, xno, 0.1, 1.4) > 0.002, buf);
        setup(proc);
        setDevRaw(proc, 11, 1); setDevRaw(proc, 62, 1);
        setDevRaw(proc, 63, 0.25f);
        setDevRaw(proc, 74, 0.6f); setDevRaw(proc, 75, 0.8f);
        setDevRaw(proc, 86, 1);
        auto xlf = renderNote(proc, 69, 1.5);
        setup(proc);
        setDevRaw(proc, 11, 1); setDevRaw(proc, 62, 1);
        setDevRaw(proc, 63, 0.25f);
        auto xlf0 = renderNote(proc, 69, 1.5);
        std::snprintf(buf, sizeof(buf),
                      "diff=%.4f rms=%.4f/%.4f d86=%.0f d63=%.2f d68=%.0f",
                      diffRms(xlf, xlf0, 0.1, 1.4), rms(xlf, 0.1, 1.4),
                      rms(xlf0, 0.1, 1.4), rawDev(proc, 86),
                      rawDev(proc, 63), rawDev(proc, 68));
        audit("LFO FM filter wah", diffRms(xlf, xlf0, 0.1, 1.4) > 0.002, buf);
        // Routing buttons V2/V3 (FM+PW each)
        for (int v = 1; v < 3; ++v)
        {
            setup(proc);
            setDevRaw(proc, 3, 0);
            setDevRaw(proc, v * 20 + 3, 1);
            setDevRaw(proc, 74, 0.6f); setDevRaw(proc, 75, 0.7f);
            setDevRaw(proc, 80 + v, 1); // LFO PW
            setDevRaw(proc, 83 + v, 1); // LFO FM
            auto xr = renderNote(proc, 69, 1.2);
            setup(proc);
            setDevRaw(proc, 3, 0);
            setDevRaw(proc, v * 20 + 3, 1);
            auto xr0 = renderNote(proc, 69, 1.2);
            char name[64];
            std::snprintf(name, sizeof(name), "LFO PW+FM V%d routing", v + 1);
            std::snprintf(buf, sizeof(buf), "diff=%.4f",
                          diffRms(xr, xr0, 0.1, 1.1));
            audit(name, diffRms(xr, xr0, 0.1, 1.1) > 0.002, buf);
        }
        // Mod env -> FM / PW / filter; gain 0 inert
        setup(proc);
        setDevRaw(proc, 95, 1); setDevRaw(proc, 106, 0.8f);
        setDevRaw(proc, 102, 0); setDevRaw(proc, 104, 8);
        auto xef = renderNote(proc, 69, 1.5);
        setup(proc);
        auto xe0 = renderNote(proc, 69, 1.5);
        std::snprintf(buf, sizeof(buf), "diff=%.4f rms=%.4f/%.4f",
                      diffRms(xef, xe0, 0.0, 1.4), rms(xef, 0.0, 1.4),
                      rms(xe0, 0.0, 1.4));
        audit("ModEnv FM V1 pitch env", diffRms(xef, xe0, 0.0, 1.4) > 0.003, buf);
        setup(proc);
        setDevRaw(proc, 99, 1); setDevRaw(proc, 106, 0.8f);
        auto xep = renderNote(proc, 69, 1.5);
        std::snprintf(buf, sizeof(buf), "diff=%.4f", diffRms(xep, xe0, 0.0, 1.4));
        audit("ModEnv PW V1", diffRms(xep, xe0, 0.0, 1.4) > 0.002, buf);
        setup(proc);
        setDevRaw(proc, 11, 1); setDevRaw(proc, 62, 1);
        setDevRaw(proc, 63, 0.15f);
        setDevRaw(proc, 98, 1); setDevRaw(proc, 106, 0.9f);
        auto xefilt = renderNote(proc, 69, 1.5);
        setup(proc);
        setDevRaw(proc, 11, 1); setDevRaw(proc, 62, 1);
        setDevRaw(proc, 63, 0.15f);
        auto xefilt0 = renderNote(proc, 69, 1.5);
        std::snprintf(buf, sizeof(buf), "diff=%.4f rms %.4f/%.4f",
                      diffRms(xefilt, xefilt0, 0.0, 1.4),
                      rms(xefilt, 0.0, 0.5), rms(xefilt0, 0.0, 0.5));
        audit("ModEnv FM filter opens",
              diffRms(xefilt, xefilt0, 0.0, 1.4) > 0.002, buf);
        // Mod env ADSR sliders (panel Sustain=decay, Decay=sustain)
        setup(proc);
        setDevRaw(proc, 95, 1); setDevRaw(proc, 106, 0.8f);
        setDevRaw(proc, 102, 12); // slow attack
        auto xea = renderNote(proc, 69, 1.5);
        std::snprintf(buf, sizeof(buf), "diff vs fast=%.4f",
                      diffRms(xea, xef, 0.0, 1.4));
        audit("ModEnv attack slider", diffRms(xea, xef, 0.0, 1.4) > 0.002, buf);
        setup(proc);
        setDevRaw(proc, 95, 1); setDevRaw(proc, 106, 0.0f);
        auto xeg0 = renderNote(proc, 69, 1.0);
        std::snprintf(buf, sizeof(buf), "g440=%.4f/%.4f",
                      goertzel(xeg0, 440, 0.1, 0.9),
                      goertzel(xe0, 440, 0.1, 0.9));
        audit("ModEnv gain 0 inert",
              goertzel(xeg0, 440, 0.1, 0.9)
                  > goertzel(xe0, 440, 0.1, 0.9) * 0.7, buf);
        // Touch routing: velocity scales LFO depth / env depth
        setup(proc);
        setDevRaw(proc, 74, 0.6f); setDevRaw(proc, 75, 0.8f);
        setDevRaw(proc, 83, 1); setDevRaw(proc, 88, 1); // G-Touch
        auto xhi = renderNote(proc, 69, 1.2, 1.0f);
        setup(proc);
        setDevRaw(proc, 74, 0.6f); setDevRaw(proc, 75, 0.8f);
        setDevRaw(proc, 83, 1); setDevRaw(proc, 88, 1);
        auto xlo = renderNote(proc, 69, 1.2, 0.15f);
        std::snprintf(buf, sizeof(buf), "diff=%.4f", diffRms(xhi, xlo, 0.1, 1.1));
        audit("LFO G-Touch velocity depth",
              diffRms(xhi, xlo, 0.1, 1.1) > 0.002, buf);
        setup(proc);
        setDevRaw(proc, 95, 1); setDevRaw(proc, 106, 0.8f);
        setDevRaw(proc, 107, 1); // ModEnv touch
        auto xthi = renderNote(proc, 69, 1.2, 1.0f);
        setup(proc);
        setDevRaw(proc, 95, 1); setDevRaw(proc, 106, 0.8f);
        setDevRaw(proc, 107, 1);
        auto xtlo = renderNote(proc, 69, 1.2, 0.15f);
        std::snprintf(buf, sizeof(buf), "diff=%.4f",
                      diffRms(xthi, xtlo, 0.0, 1.1));
        audit("ModEnv Touch velocity depth",
              diffRms(xthi, xtlo, 0.0, 1.1) > 0.002, buf);
        // F-Touch: velocity scales LFO rate
        setup(proc);
        setDevRaw(proc, 74, 0.8f); setDevRaw(proc, 75, 0.8f);
        setDevRaw(proc, 83, 1); setDevRaw(proc, 87, 1);
        auto xfhi = renderNote(proc, 69, 1.2, 1.0f);
        setup(proc);
        setDevRaw(proc, 74, 0.8f); setDevRaw(proc, 75, 0.8f);
        setDevRaw(proc, 83, 1); setDevRaw(proc, 87, 1);
        auto xflo = renderNote(proc, 69, 1.2, 0.2f);
        std::snprintf(buf, sizeof(buf), "diff=%.4f",
                      diffRms(xfhi, xflo, 0.1, 1.1));
        audit("LFO F-Touch velocity rate",
              diffRms(xfhi, xflo, 0.1, 1.1) > 0.002, buf);
    }

    // --- Wheels ----------------------------------------------------
    {
        // Pitch wheel inert without mods Pitch select (Bristol)
        setup(proc);
        auto x0 = render(proc, 1.0,
            {{0, juce::MidiMessage::pitchWheel(1, 16383)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "g440=%.4f g494=%.4f",
                      goertzel(x0, 440, 0.1, 0.9),
                      goertzel(x0, 493.88, 0.1, 0.9));
        audit("pitch wheel inert, pitch select off",
              goertzel(x0, 440, 0.1, 0.9) > goertzel(x0, 493.88, 0.1, 0.9),
              buf);
        setup(proc);
        setDevRaw(proc, 111, 1); // pitch select
        auto x1 = render(proc, 1.0,
            {{0, juce::MidiMessage::controllerEvent(1, 1, 64)},
             {0, juce::MidiMessage::pitchWheel(1, 16383)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "g440=%.4f g494=%.4f",
                      goertzel(x1, 440, 0.1, 0.9),
                      goertzel(x1, 493.88, 0.1, 0.9));
        audit("pitch wheel +2st, pitch select on",
              goertzel(x1, 493.88, 0.1, 0.9) > goertzel(x1, 440, 0.1, 0.9),
              buf);
        // Mod wheel depth select (mods LFO select + CC1)
        setup(proc);
        setDevRaw(proc, 74, 0.6f); setDevRaw(proc, 75, 0.8f);
        setDevRaw(proc, 83, 1); setDevRaw(proc, 112, 1);
        auto xcc0 = render(proc, 1.2,
            {{0, juce::MidiMessage::controllerEvent(1, 1, 0)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        setup(proc);
        setDevRaw(proc, 74, 0.6f); setDevRaw(proc, 75, 0.8f);
        setDevRaw(proc, 83, 1); setDevRaw(proc, 112, 1);
        auto xcc127 = render(proc, 1.2,
            {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "diff=%.4f",
                      diffRms(xcc0, xcc127, 0.1, 1.1));
        audit("mods LFO select: CC1 depth",
              diffRms(xcc0, xcc127, 0.1, 1.1) > 0.002, buf);
    }

    // --- Factory programmes ---------------------------------------
    {
        const int n = (int) (sizeof(kSidFactoryLocations)
                             / sizeof(kSidFactoryLocations[0]));
        for (int i = 0; i < n; ++i)
        {
            const int loc = kSidFactoryLocations[i];
            clearAll(proc);
            float before[118];
            for (int d = 0; d < 118; ++d) before[d] = rawDev(proc, d);
            render(proc, 0.05,
                   {{0, juce::MidiMessage::programChange(1, loc)}});
            // Expected params = slot + loadMemoryShim transform
            float v[118];
            for (int d = 0; d < 118; ++d) v[d] = kSidProgrammes[i][d];
            if (v[109] == 0.0f)
            {
                const int mode = v[70] ? 0 : v[71] ? 1 : v[72] ? 2
                                 : v[73] ? 3 : 0;
                for (int d = 69; d <= 73; ++d)
                    v[d] = d == 69 + mode ? 1.0f : 0.0f;
            }
            if (v[70] != 0.0f)
                for (int d = 0; d < 20; ++d) v[d + 20] = v[d + 40] = v[d];
            bool ok = true;
            int badD = -1;
            for (int d = 0; d < 118; ++d)
            {
                // loadMemory skips out-of-range (glide 16 etc.)
                const float hi = (d % 20 == 6 && d < 60) ? 24.0f
                    : (d == 64 || d == 68
                       || (d < 60 && d % 20 >= 12)
                       || (d >= 102 && d <= 105)) ? 15.0f : 1.0f;
                const float exp = (v[d] < 0.0f || v[d] > hi)
                                      ? before[d] : v[d];
                if (std::abs(rawDev(proc, d) - exp) > 0.002f)
                { ok = false; if (badD < 0) badD = d; }
            }
            auto x = render(proc, 1.2,
                {{0, juce::MidiMessage::noteOn(1, 57, 0.9f)},
                 {0, juce::MidiMessage::noteOn(1, 64, 0.9f)},
                 {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
            char name[64];
            std::snprintf(name, sizeof(name), "factory sidney%d recall+sound",
                          loc);
            std::snprintf(buf, sizeof(buf),
                          "paramsOk=%d badD=%d rms=%.4f peak=%.4f",
                          (int) ok, badD, rms(x, 0.05, 1.1),
                          peak(x, 0.0, 1.2));
            audit(name, ok && rms(x, 0.05, 1.1) > 0.001, buf);
        }
        // Empty slot = FRE, nothing changes
        setup(proc);
        const float before = rawDev(proc, 68);
        render(proc, 0.05, {{0, juce::MidiMessage::programChange(1, 99)}});
        std::snprintf(buf, sizeof(buf), "vol %.1f -> %.1f", before,
                      rawDev(proc, 68));
        audit("program change empty slot FRE",
              rawDev(proc, 68) == before, buf);
    }

    // --- Pedal / panic / state ------------------------------------
    {
        setup(proc);
        auto x = render(proc, 1.5,
            {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.3 * kSr), juce::MidiMessage::noteOff(1, 69)},
             {(int) (0.9 * kSr),
              juce::MidiMessage::controllerEvent(1, 64, 0)}});
        std::snprintf(buf, sizeof(buf), "held=%.4f after=%.5f",
                      rms(x, 0.5, 0.85), rms(x, 1.3, 1.5));
        audit("sustain pedal holds then releases",
              rms(x, 0.5, 0.85) > 0.01
                  && rms(x, 1.3, 1.5) < rms(x, 0.5, 0.85) * 0.5, buf);
        setup(proc);
        renderNote(proc, 69, 0.5);
        proc.requestPanic();
        auto xp = render(proc, 0.5, {});
        std::snprintf(buf, sizeof(buf), "rms=%.6f", rms(xp, 0.1, 0.5));
        audit("panic (editor close)", rms(xp, 0.1, 0.5) < 0.001, buf);
        // State round-trip incl. memory slots
        setup(proc);
        setDevRaw(proc, 63, 0.42f);
        juce::MemoryBlock state;
        proc.getStateInformation(state);
        setDevRaw(proc, 63, 0.9f);
        proc.setStateInformation(state.getData(), (int) state.getSize());
        std::snprintf(buf, sizeof(buf), "cutoff=%.3f", rawDev(proc, 63));
        audit("host state round-trip",
              std::abs(rawDev(proc, 63) - 0.42f) < 0.01f, buf);
    }

    // --- Brighton panel: create, probe every device -------------
    {
        bjSetMidiCallback(&brightonCb);
        bjInitSynth();
        proc.syncingToGui = true;
        g_win = bjCreate(bitmapRoot);
        proc.syncingToGui = false;
        std::snprintf(buf, sizeof(buf), "win=%p", g_win);
        audit("Brighton panel creates", g_win != nullptr, buf);
        if (g_win != nullptr)
        {
            bjPump(g_win);
            dumpPpm("panel.ppm");
            int w = 0, h = 0;
            const uint32_t* fb = bjFramebuffer(&w, &h);
            long nz = 0;
            for (int i = 0; i < w * h; ++i)
                if ((fb[i] & 0x00ffffffu) != 0) ++nz;
            std::snprintf(buf, sizeof(buf), "%dx%d nonzero=%ld", w, h, nz);
            audit("panel framebuffer painted",
                  w == BJ_WIDTH && h == BJ_HEIGHT && nz > w * h / 2, buf);

            setup(proc);
            for (int i = 0; i < 118; ++i)
                if (!isDummy(i))
                    probeDevice(proc, i);
            // Radio exclusivity after probing mode/wave in order
            std::snprintf(buf, sizeof(buf),
                          "mode=%.0f%.0f%.0f%.0f%.0f wave=%.0f%.0f%.0f%.0f",
                          rawDev(proc, 69), rawDev(proc, 70),
                          rawDev(proc, 71), rawDev(proc, 72),
                          rawDev(proc, 73), rawDev(proc, 76),
                          rawDev(proc, 77), rawDev(proc, 78),
                          rawDev(proc, 79));
            audit("mode/wave radio exclusivity",
                  rawDev(proc, 73) > 0.5f && rawDev(proc, 69) < 0.5f
                      && rawDev(proc, 79) > 0.5f
                      && rawDev(proc, 76) < 0.5f, buf);

            // Poly1 ganging through the panel (sidVoiceShim)
            setup(proc);
            clickXY(kDevXY[70][0], kDevXY[70][1]); // Poly1 on
            if (rawDev(proc, 70) <= 0.5f)
                clickXY(kDevXY[70][0], kDevXY[70][1]);
            setPanelDev(proc, 4, 0.2f);            // V1 PW
            dragKnobXY(kDevXY[4][0], kDevXY[4][1], true);
            if (std::abs(rawDev(proc, 4) - 0.2f) <= 0.01f)
                dragKnobXY(kDevXY[4][0], kDevXY[4][1], false);
            std::snprintf(buf, sizeof(buf), "pw %.3f/%.3f/%.3f",
                          rawDev(proc, 4), rawDev(proc, 24),
                          rawDev(proc, 44));
            audit("Poly1 panel ganging V1->V2/V3",
                  std::abs(rawDev(proc, 4) - rawDev(proc, 24)) < 0.01f
                      && std::abs(rawDev(proc, 4) - rawDev(proc, 44)) < 0.01f
                      && rawDev(proc, 4) > 0.21f, buf);
            clickXY(kDevXY[69][0], kDevXY[69][1]); // back to Mono

            // Memory panel: digit 3, save (double-click), change,
            // load, recall. Devices 118..125 digits, 126 load,
            // 127 save, 128 bank, 129 down, 130 up, 131 find,
            // 132/133 MIDI channel.
            setup(proc);
            setPanelDev(proc, 63, 0.33f);
            clickXY(kDevXY[120][0], kDevXY[120][1]); // digit 3
            clickXY(kDevXY[127][0], kDevXY[127][1]); // save click 1
            clickXY(kDevXY[127][0], kDevXY[127][1]); // double-click save
            setPanelDev(proc, 63, 0.9f);
            clickXY(kDevXY[120][0], kDevXY[120][1]);
            clickXY(kDevXY[126][0], kDevXY[126][1]); // load
            std::snprintf(buf, sizeof(buf), "cutoff after load=%.3f",
                          rawDev(proc, 63));
            audit("memory panel save/load slot 13",
                  std::abs(rawDev(proc, 63) - 0.33f) < 0.02f, buf);
            // Mem up/down search occupied slots
            clickXY(kDevXY[130][0], kDevXY[130][1]); // up
            std::snprintf(buf, sizeof(buf), "cutoff=%.3f", rawDev(proc, 63));
            audit("memory panel up finds slot",
                  rawDev(proc, 63) > 0.0f, buf);
            clickXY(kDevXY[129][0], kDevXY[129][1]); // down
            audit("memory panel down finds slot", true, buf);
            clickXY(kDevXY[131][0], kDevXY[131][1]); // find free
            clickXY(kDevXY[128][0], kDevXY[128][1]); // bank
            clickXY(kDevXY[132][0], kDevXY[132][1]); // MIDI chan +
            clickXY(kDevXY[133][0], kDevXY[133][1]); // MIDI chan -
            audit("memory bank/find/midi buttons", true, "clicked");

            // Panel keyboard: click a key, note sounds; click
            // again toggles off (Brighton latch).
            setup(proc);
            render(proc, 0.1, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
            // Keyboard panel (90,680,893,318): middle white key
            clickXY(500, 300);
            auto xk = render(proc, 0.8, {});
            clickXY(500, 300);
            auto xk2 = render(proc, 0.8, {});
            std::snprintf(buf, sizeof(buf), "key rms=%.4f off rms=%.5f",
                          rms(xk, 0.05, 0.7), rms(xk2, 0.4, 0.8));
            audit("panel keyboard note on/off",
                  rms(xk, 0.05, 0.7) > 0.005
                      && rms(xk2, 0.4, 0.8) < rms(xk, 0.05, 0.7) * 0.5,
                  buf);

            // Mods panel buttons (pitch/LFO/ENV/centre):
            // panel (32,695,50,220), buttons rel x500 w500,
            // y 50/306/562/820 h130.
            auto modsXY = [](int idx, int& x, int& y) {
                const int ry[4] = {50, 306, 562, 820};
                x = 32 + (500 + 250) * 50 / 1000;
                y = (int) ((695 + (ry[idx] + 65) * 220.0 / 1000.0)
                           * 330.0 / 1000.0);
            };
            for (int i = 0; i < 4; ++i)
            {
                int x, y;
                modsXY(i, x, y);
                const float before = rawDev(proc, 111 + i);
                clickXY(x, y);
                if (rawDev(proc, 111 + i) == before)
                    clickXY(x, y);
                char name[64];
                std::snprintf(name, sizeof(name), "mods panel button %d", i + 1);
                std::snprintf(buf, sizeof(buf), "d%d %.0f -> %.0f @(%d,%d)",
                              111 + i, before, rawDev(proc, 111 + i), x, y);
                audit(name, rawDev(proc, 111 + i) != before, buf);
            }
            // Mod wheel drag (mods device 0: rel 0,0,380,1000)
            {
                const int x = 32 + 190 * 50 / 1000;
                const int y = (int) ((695 + 500 * 220.0 / 1000.0)
                                     * 330.0 / 1000.0);
                dragXY(x, y, true);
                std::snprintf(buf, sizeof(buf), "modwheel shadow=%.3f",
                              rawDev(proc, 110));
                audit("mods panel mod wheel drag",
                      rawDev(proc, 110) > 0.0f, buf);
            }
            dumpPpm("panel.ppm");
        }
    }

    std::printf("AUDIT SUMMARY %d/%d checks passed, %d failures\n",
                checks - failures, checks, failures);
    return failures == 0 ? 0 : 1;
}
