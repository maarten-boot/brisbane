// arp2600_audit_test.cpp — Bristol - ARP 2600 audit.
// Every Brighton panel device: dispatch (real Brighton mouse
// probe) -> APVTS parameter -> measured DSP effect, including
// semi-modular patch selections. Bristol originals
// (brightonArp2600.c / bristolarp2600.c / arp26000.mem) are
// ground truth. Run from the synth folder so bitmaps/ is found:
//   ./BristolArp2600Tests [bitmapRoot]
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
    std::printf("AUDIT %-40s %s %s\n", what, ok ? "WORKS" : "BROKEN",
                detail);
    if (!ok)
        ++failures;
}
static constexpr double kSr = 44100.0;
static constexpr int kBlock = 512;
static constexpr double kPi = 3.14159265358979;

struct Event { int at; juce::MidiMessage msg; };
static std::vector<float> renderStereo(Arp2600Processor& p, double seconds,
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
static std::vector<float> render(Arp2600Processor& p, double seconds,
                                 std::vector<Event> events)
{
    return renderStereo(p, seconds, events, 0);
}
static std::vector<float> renderNote(Arp2600Processor& p, int note,
                                     double seconds)
{
    return render(p, seconds,
                  {{0, juce::MidiMessage::noteOn(1, note, 0.9f)}});
}
static void setDevRaw(Arp2600Processor& p, int i, float raw)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(param->convertTo0to1(raw));
}
static float rawDev(Arp2600Processor& p, int i)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    return p.apvts.getRawParameterValue(id)->load();
}
// Clean baseline: VCO1 square -> VCF (open) -> VCA (ADSR) ->
// mixer lvl2 -> pan centre, chorus/reverb dry-ish, no patches.
static void setupClean(Arp2600Processor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    for (int i = 0; i < 122; ++i)
        setDevRaw(p, i, 0.0f);
    setDevRaw(p, 3, 2.0f);   // VCO1 transpose x1
    setDevRaw(p, 9, 0.5f);   // VCO1 coarse
    setDevRaw(p, 10, 0.5f);  // VCO1 fine
    setDevRaw(p, 11, 2.0f);  // VCO2 transpose
    setDevRaw(p, 17, 0.5f);
    setDevRaw(p, 18, 0.5f);
    setDevRaw(p, 19, 0.5f);  // VCO2 PW
    setDevRaw(p, 20, 2.0f);  // VCO3 transpose
    setDevRaw(p, 26, 0.5f);
    setDevRaw(p, 27, 0.5f);
    setDevRaw(p, 28, 0.5f);  // VCO3 PW
    setDevRaw(p, 30, 1.0f);  // VCF mix2 = VCO1 square
    setDevRaw(p, 37, 1.0f);  // cutoff open
    setDevRaw(p, 41, 1.0f);  // ADSR sustain
    setDevRaw(p, 42, 0.1f);  // ADSR release
    setDevRaw(p, 44, 0.1f);  // AR release
    setDevRaw(p, 45, 1.0f);  // AR gate = keyboard
    setDevRaw(p, 46, 1.0f);  // VCA mix1 = VCF
    setDevRaw(p, 49, 1.0f);  // VCA mod2 = ADSR
    setDevRaw(p, 51, 1.0f);  // mixer lvl2 = VCA
    setDevRaw(p, 63, 0.5f);  // noise white/pink mid
    setDevRaw(p, 66, 0.5f);  // LFO rate
    setDevRaw(p, 68, 1.0f);  // program volume
    setDevRaw(p, 69, 0.5f);  // pan centre
    setDevRaw(p, 198, 1.0f); // global volume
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
static double noteFreq(int note)
{
    return 440.0 * std::pow(2.0, (note - 69) / 12.0);
}
static char buf[256];

// Brighton panel probe -------------------------------------------------
static void* g_win = nullptr;
static Arp2600Processor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
        g_proc->handleBrightonMsg(controller, oper, value);
}
// Device centres in window pixels (panel 0,0,1000,1000 over
// 886x500; brightonArp2600.c locations table). type 1=slider,
// 2=button, 3=display.
struct DevXY { int index; float x, y; int type; };
static const DevXY kDevXY[] = {
    {0, 26.1f, 222.5f, 1},
    {1, 63.4f, 222.5f, 1},
    {2, 101.9f, 222.5f, 1},
    {3, 122.7f, 112.5f, 1},
    {4, 122.7f, 224.8f, 2},
    {5, 150.6f, 222.5f, 1},
    {6, 171.9f, 222.5f, 1},
    {7, 193.1f, 222.5f, 1},
    {8, 167.5f, 88.5f, 2},
    {9, 168.3f, 46.0f, 1},
    {10, 168.3f, 67.5f, 1},
    {11, 212.2f, 112.5f, 1},
    {12, 212.2f, 224.8f, 2},
    {13, 240.5f, 222.5f, 1},
    {14, 261.0f, 222.5f, 1},
    {15, 282.2f, 222.5f, 1},
    {16, 303.5f, 222.5f, 1},
    {17, 267.6f, 46.0f, 1},
    {18, 267.6f, 67.5f, 1},
    {19, 267.6f, 90.0f, 1},
    {20, 323.8f, 112.5f, 1},
    {21, 323.8f, 224.8f, 2},
    {22, 352.2f, 222.5f, 1},
    {23, 373.5f, 222.5f, 1},
    {24, 394.7f, 222.5f, 1},
    {25, 415.1f, 222.5f, 1},
    {26, 379.2f, 46.0f, 1},
    {27, 379.2f, 67.5f, 1},
    {28, 379.2f, 90.0f, 1},
    {29, 441.7f, 222.5f, 1},
    {30, 463.0f, 222.5f, 1},
    {31, 484.2f, 222.5f, 1},
    {32, 505.5f, 222.5f, 1},
    {33, 526.8f, 222.5f, 1},
    {34, 546.1f, 222.5f, 1},
    {35, 568.4f, 222.5f, 1},
    {36, 589.6f, 222.5f, 1},
    {37, 519.1f, 46.0f, 1},
    {38, 519.1f, 67.5f, 1},
    {39, 614.9f, 76.0f, 1},
    {40, 636.1f, 76.0f, 1},
    {41, 656.5f, 76.0f, 1},
    {42, 677.8f, 76.0f, 1},
    {43, 614.9f, 222.5f, 1},
    {44, 677.8f, 222.5f, 1},
    {45, 630.8f, 243.2f, 2},
    {46, 705.2f, 222.5f, 1},
    {47, 725.6f, 222.5f, 1},
    {48, 746.9f, 222.5f, 1},
    {49, 768.5f, 222.5f, 1},
    {50, 796.0f, 222.5f, 1},
    {51, 817.4f, 222.5f, 1},
    {52, 838.5f, 148.5f, 1},
    {53, 859.9f, 148.5f, 1},
    {54, 538.2f, 400.0f, 1},
    {55, 556.0f, 400.0f, 1},
    {56, 573.6f, 400.0f, 1},
    {57, 591.4f, 400.0f, 1},
    {58, 616.1f, 400.0f, 1},
    {59, 634.0f, 400.0f, 1},
    {60, 652.1f, 400.0f, 1},
    {61, 669.8f, 400.0f, 1},
    {62, 636.1f, 194.8f, 2},
    {63, 93.9f, 400.0f, 1},
    {64, 115.2f, 400.0f, 1},
    {65, 446.1f, 400.0f, 1},
    {66, 468.2f, 400.0f, 1},
    {67, 474.9f, 463.5f, 2},
    {68, 742.4f, 67.5f, 1},
    {69, 832.8f, 67.5f, 1},
    {70, 63.8f, 51.5f, 3},
    {71, 111.7f, 51.5f, 3},
    {72, 261.4f, 363.0f, 1},
    {73, 261.4f, 391.0f, 1},
    {74, 261.4f, 418.0f, 1},
    {75, 261.4f, 448.0f, 1},
    {76, 742.4f, 89.0f, 1},
    {77, 46.0f, 7.5f, 1},
    {78, 46.0f, 7.5f, 1},
    {79, 46.0f, 7.5f, 1},
    {80, 46.0f, 7.5f, 1},
    {81, 46.0f, 7.5f, 1},
    {82, 102.8f, 110.2f, 2},
    {83, 102.8f, 143.8f, 2},
    {84, 46.1f, 223.2f, 2},
    {85, 193.1f, 128.2f, 2},
    {86, 193.1f, 161.8f, 2},
    {87, 282.6f, 128.2f, 2},
    {88, 282.6f, 161.8f, 2},
    {89, 303.9f, 128.2f, 2},
    {90, 303.9f, 161.8f, 2},
    {91, 393.4f, 128.2f, 2},
    {92, 393.4f, 161.8f, 2},
    {93, 414.6f, 128.2f, 2},
    {94, 414.6f, 161.8f, 2},
    {95, 590.1f, 147.2f, 2},
    {96, 678.7f, 147.2f, 2},
    {97, 656.5f, 194.8f, 2},
    {98, 770.8f, 147.2f, 2},
    {99, 804.5f, 121.2f, 2},
    {100, 134.7f, 402.2f, 2},
    {101, 415.5f, 402.2f, 2},
    {102, 501.5f, 336.8f, 2},
    {103, 501.5f, 456.8f, 2},
    {104, 794.7f, 173.2f, 2},
    {105, 816.0f, 173.2f, 2},
    {106, 369.4f, 370.8f, 2},
    {107, 369.4f, 399.8f, 2},
    {108, 369.4f, 419.8f, 2},
    {109, 369.4f, 446.8f, 2},
    {110, 856.7f, 256.2f, 2},
    {111, 31.9f, 361.8f, 2},
    {112, 31.9f, 389.8f, 2},
    {113, 31.9f, 416.8f, 2},
    {114, 31.9f, 446.8f, 2},
    {115, 5.3f, 3.8f, 2},
    {116, 5.3f, 3.8f, 2},
    {117, 5.3f, 3.8f, 2},
    {118, 5.3f, 3.8f, 2},
    {119, 5.3f, 3.8f, 2},
    {120, 5.3f, 3.8f, 2},
    {121, 5.3f, 3.8f, 2},
    {122, 802.7f, 453.8f, 2},
    {123, 26.6f, 279.8f, 2},
    {124, 64.7f, 279.8f, 2},
    {125, 102.8f, 279.8f, 2},
    {126, 129.3f, 279.8f, 2},
    {127, 150.6f, 279.8f, 2},
    {128, 171.9f, 279.8f, 2},
    {129, 193.1f, 279.8f, 2},
    {130, 219.7f, 279.8f, 2},
    {131, 241.0f, 279.8f, 2},
    {132, 261.4f, 279.8f, 2},
    {133, 282.6f, 279.8f, 2},
    {134, 303.9f, 279.8f, 2},
    {135, 330.5f, 279.8f, 2},
    {136, 351.7f, 279.8f, 2},
    {137, 373.0f, 279.8f, 2},
    {138, 393.4f, 279.8f, 2},
    {139, 414.6f, 279.8f, 2},
    {140, 442.1f, 279.8f, 2},
    {141, 462.5f, 279.8f, 2},
    {142, 483.7f, 279.8f, 2},
    {143, 505.0f, 279.8f, 2},
    {144, 526.3f, 279.8f, 2},
    {145, 546.6f, 279.8f, 2},
    {146, 567.9f, 279.8f, 2},
    {147, 589.2f, 279.8f, 2},
    {148, 614.0f, 147.2f, 2},
    {149, 634.4f, 279.8f, 2},
    {150, 655.6f, 279.8f, 2},
    {151, 676.9f, 279.8f, 2},
    {152, 704.4f, 279.8f, 2},
    {153, 725.6f, 279.8f, 2},
    {154, 746.9f, 279.8f, 2},
    {155, 768.1f, 279.8f, 2},
    {156, 794.7f, 279.8f, 2},
    {157, 816.0f, 279.8f, 2},
    {158, 836.4f, 279.8f, 2},
    {159, 794.7f, 93.8f, 2},
    {160, 856.7f, 93.8f, 2},
    {161, 501.5f, 380.8f, 2},
    {162, 501.5f, 402.2f, 2},
    {163, 415.5f, 336.8f, 2},
    {164, 292.4f, 446.8f, 2},
    {165, 487.3f, 435.8f, 2},
    {166, 816.0f, 93.8f, 2},
    {167, 179.8f, 361.8f, 2},
    {168, 179.8f, 389.8f, 2},
    {169, 179.8f, 416.8f, 2},
    {170, 179.8f, 446.8f, 2},
    {171, 326.0f, 348.8f, 2},
    {172, 326.0f, 376.8f, 2},
    {173, 326.0f, 404.8f, 2},
    {174, 847.0f, 361.8f, 2},
    {175, 847.0f, 389.8f, 2},
    {176, 847.0f, 416.8f, 2},
    {177, 847.0f, 446.8f, 2},
    {178, 802.7f, 453.8f, 2},
    {179, 802.7f, 453.8f, 2},
    {180, 802.7f, 453.8f, 2},
    {181, 802.7f, 453.8f, 2},
    {182, 724.3f, 424.0f, 2},
    {183, 777.4f, 424.0f, 2},
    {184, 750.9f, 424.0f, 2},
    {185, 724.3f, 371.5f, 2},
    {186, 750.9f, 371.5f, 2},
    {187, 777.4f, 371.5f, 2},
    {188, 724.3f, 389.0f, 2},
    {189, 750.9f, 389.0f, 2},
    {190, 777.4f, 389.0f, 2},
    {191, 724.3f, 406.5f, 2},
    {192, 750.9f, 406.5f, 2},
    {193, 777.4f, 406.5f, 2},
    {194, 724.3f, 441.5f, 2},
    {195, 777.4f, 441.5f, 2},
    {196, 724.3f, 459.0f, 2},
    {197, 777.4f, 459.0f, 2},
    {198, 742.4f, 46.0f, 1},
    {199, 750.4f, 341.5f, 3},
    {200, 750.4f, 354.0f, 3},
};
static void clickDev(int index)
{
    const auto& d = kDevXY[index];
    bjMouse(g_win, 0, (int) d.x, (int) d.y, 1);
    bjMouse(g_win, 1, (int) d.x, (int) d.y, 1);
}
// Vertical slider drag: press centre, move up (value up in
// Brighton sliders), release. Horizontal volume sliders drag
// right.
static void dragDev(int index, bool up)
{
    const auto& d = kDevXY[index];
    const int cx = (int) d.x, cy = (int) d.y;
    bjMouse(g_win, 0, cx, cy, 1);
    for (int i = 1; i <= 8; ++i)
    {
        const bool horiz = index == 68 || index == 198 || index == 69
                           || index == 76 || (index >= 72 && index <= 75)
                           || index == 9 || index == 10 || index == 17
                           || index == 18 || index == 19 || index == 26
                           || index == 27 || index == 28 || index == 37
                           || index == 38;
        if (horiz)
            bjMouse(g_win, 2, cx + (up ? 6 : -6) * i, cy, 1);
        else
            bjMouse(g_win, 2, cx, cy + (up ? -10 : 10) * i, 1);
    }
    bjMouse(g_win, 1, cx, cy, 1);
}
static void setPanelDev(Arp2600Processor& p, int index, float value)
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
    Arp2600Processor proc;
    g_proc = &proc;
    proc.setPlayConfigDetails(0, 2, kSr, kBlock);
    proc.prepareToPlay(kSr, kBlock);

    // --- Defaults = arp26000.mem --------------------------------
    {
        Arp2600Voice::Params d;
        bool ok = true;
        for (int i = 0; i < 122; ++i)
            if (std::abs(rawDev(proc, i) - d.d[(size_t) i]) > 0.001f)
                ok = false;
        std::snprintf(buf, sizeof(buf),
                      "d37=%.3f d68=%.3f patch83=%.0f patch107=%.0f d198=%.2f",
                      rawDev(proc, 37), rawDev(proc, 68),
                      rawDev(proc, 83), rawDev(proc, 107),
                      rawDev(proc, 198));
        audit("defaults = arp26000.mem", ok
              && std::abs(rawDev(proc, 198) - 0.8f) < 0.001f, buf);
    }
    // Default patch renders sound (slot 0).
    {
        auto x = renderNote(proc, 57, 1.0);
        double r = rms(x, 0.3, 0.9);
        double g = goertzel(x, 220.0, 0.3, 0.9)
                   + goertzel(x, 440.0, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.4f g220+440=%.4f", r, g);
        audit("factory slot0 audible", r > 0.005, buf);
    }

    // --- Brighton panel creation (bitmap guard path) ------------
    bjSetMidiCallback(&brightonCb);
    bjInitSynth();
    proc.syncingToGui = true;
    g_win = bjCreate(bitmapRoot);
    proc.syncingToGui = false;
    audit("brighton panel create", g_win != nullptr,
          g_win ? "886x500 arp2600App" : "bjCreate failed");
    if (g_win == nullptr)
    {
        std::printf("AUDIT SUMMARY %d/%d passed\n", checks - failures,
                    checks);
        return 1;
    }
    // Framebuffer painted (not blank).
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
              w == 886 && h == 500 && nonzero > 100000, buf);
    }

    // --- Mouse probes: every control device 0..76 + 198 ---------
    for (int i = 0; i <= 76; ++i)
    {
        if (i >= 77)
            break;
        const float mid = (i == 3 || i == 11 || i == 20) ? 2.0f
                          : (i == 4 || i == 12 || i == 21) ? 1.0f
                                                            : 0.5f;
        setPanelDev(proc, i, mid);
        const float before = rawDev(proc, i);
        if (kDevXY[i].type == 2)
            clickDev(i);
        else
            dragDev(i, true);
        const float after = rawDev(proc, i);
        char name[64];
        std::snprintf(name, sizeof(name), "mouse device %d", i);
        std::snprintf(buf, sizeof(buf), "%.3f -> %.3f", before, after);
        audit(name, std::abs(after - before) > 0.01f, buf);
        // Restore panel+param to mid for the next probe.
        setPanelDev(proc, i, mid);
    }
    {
        setPanelDev(proc, 198, 0.5f);
        const float before = rawDev(proc, 198);
        dragDev(198, true);
        std::snprintf(buf, sizeof(buf), "%.3f -> %.3f", before,
                      rawDev(proc, 198));
        audit("mouse device 198 global volume",
              rawDev(proc, 198) > before + 0.01f, buf);
    }
    // Withdrawn dummies 77..81: params exist, memory roundtrip,
    // no DSP (dispatch operators -5..-1 in Bristol).
    {
        setDevRaw(proc, 78, 1.0f);
        std::snprintf(buf, sizeof(buf), "d78=%.2f", rawDev(proc, 78));
        audit("dummy devices 77-81 params", rawDev(proc, 78) > 0.99f,
              buf);
        setDevRaw(proc, 78, 0.0f);
    }

    setupClean(proc);
    // Baseline pitch/RMS.
    double baseRms, basePitch;
    {
        auto x = renderNote(proc, 69, 1.0);
        baseRms = rms(x, 0.3, 0.9);
        basePitch = measurePitch(x, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.4f pitch=%.1f",
                      baseRms, basePitch);
        audit("clean baseline A440", baseRms > 0.01
              && std::abs(basePitch - 440.0) < 15.0, buf);
    }
    auto noteRms = [&](int note, double a, double b) {
        auto x = renderNote(proc, note, 1.0);
        return rms(x, a, b);
    };
    auto notePitch = [&](int note) {
        auto x = renderNote(proc, note, 1.0);
        return measurePitch(x, 0.3, 0.9);
    };

    // --- Oscillators ---------------------------------------------
    // Transpose steps (3/11/20): x0.25/0.5/1/2/4.
    {
        setDevRaw(proc, 3, 3.0f);
        double f = notePitch(69);
        std::snprintf(buf, sizeof(buf), "pitch=%.1f (880 exp)", f);
        audit("VCO1 transpose step3", std::abs(f - 880.0) < 30.0, buf);
        setDevRaw(proc, 3, 1.0f);
        f = notePitch(69);
        std::snprintf(buf, sizeof(buf), "pitch=%.1f (220 exp)", f);
        audit("VCO1 transpose step1", std::abs(f - 220.0) < 15.0, buf);
        setupClean(proc);
    }
    // Coarse/fine tune.
    {
        setDevRaw(proc, 9, 1.0f);
        double f = notePitch(69);
        std::snprintf(buf, sizeof(buf), "pitch=%.1f (>440 exp)", f);
        audit("VCO1 coarse tune up", f > 470.0, buf);
        setupClean(proc);
        setDevRaw(proc, 10, 1.0f);
        f = notePitch(69);
        std::snprintf(buf, sizeof(buf), "pitch=%.1f (~466 exp)", f);
        audit("VCO1 fine tune up", f > 450.0 && f < 490.0, buf);
        setupClean(proc);
    }
    // Tracking switch: fixed 220-ish regardless of note; LFO rate.
    {
        setDevRaw(proc, 4, 1.0f);
        double f1 = notePitch(57), f2 = notePitch(81);
        std::snprintf(buf, sizeof(buf), "note57=%.1f note81=%.1f", f1,
                      f2);
        audit("VCO1 tracking fixed", std::abs(f1 - f2) < 20.0
              && f1 > 150.0 && f1 < 320.0, buf);
        setDevRaw(proc, 4, 2.0f);
        auto x = renderNote(proc, 69, 1.0);
        double r = rms(x, 0.3, 0.9);
        double g = goertzel(x, 440.0, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.4f g440=%.4f", r, g);
        audit("VCO1 tracking LFO-rate", g < r * 0.3, buf);
        setupClean(proc);
    }
    // VCO2/VCO3 audible through filter mix (saw/square/tri paths).
    {
        setDevRaw(proc, 30, 0.0f);
        setDevRaw(proc, 31, 1.0f); // VCO2 square
        double r = noteRms(69, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.4f", r);
        audit("VCO2 square via mix3", r > 0.01, buf);
        setDevRaw(proc, 31, 0.0f);
        setDevRaw(proc, 32, 1.0f); // VCO3 saw (named 3TRI)
        r = noteRms(69, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.4f", r);
        audit("VCO3 saw via mix4", r > 0.01, buf);
        setupClean(proc);
    }
    // PW sliders change timbre (VCO2/VCO3 square duty).
    {
        setDevRaw(proc, 30, 0.0f);
        setDevRaw(proc, 31, 1.0f);
        setDevRaw(proc, 19, 0.05f);
        auto x1 = renderNote(proc, 69, 1.0);
        setDevRaw(proc, 19, 0.5f);
        auto x2 = renderNote(proc, 69, 1.0);
        double b1 = brightness(x1, 0.3, 0.9), b2 = brightness(x2, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "bright pw.05=%.3f pw.5=%.3f",
                      b1, b2);
        audit("VCO2 PW", std::abs(b1 - b2) > 0.02, buf);
        setupClean(proc);
        setDevRaw(proc, 30, 0.0f);
        // VCO3 square only reachable via patch: output12 -> VCF
        // mix input 19 (connect 20), gain d31.
        setDevRaw(proc, 31, 1.0f);
        setDevRaw(proc, 82 + 12, 20.0f);
        setDevRaw(proc, 28, 0.05f);
        x1 = renderNote(proc, 69, 1.0);
        setDevRaw(proc, 28, 0.5f);
        x2 = renderNote(proc, 69, 1.0);
        b1 = brightness(x1, 0.3, 0.9); b2 = brightness(x2, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "bright pw.05=%.3f pw.5=%.3f",
                      b1, b2);
        audit("VCO3 PW (patched square)", std::abs(b1 - b2) > 0.02, buf);
        setupClean(proc);
    }
    // Sync VCO2 to VCO1 (device 8): detuned VCO2 locks.
    {
        setDevRaw(proc, 30, 0.0f);
        setDevRaw(proc, 31, 1.0f);
        setDevRaw(proc, 17, 0.62f); // detune VCO2
        double fOff = notePitch(69);
        setDevRaw(proc, 8, 1.0f);
        double fOn = notePitch(69);
        std::snprintf(buf, sizeof(buf), "syncOff=%.1f syncOn=%.1f",
                      fOff, fOn);
        audit("VCO2 sync to VCO1",
              (std::abs(fOn - 440.0) < 25.0
               || std::abs(fOn - 220.0) < 15.0)
                  && std::abs(fOff - fOn) > 40.0, buf);
        setupClean(proc);
    }
    // FM mod gains: SH (5/13), ADSR (6/14/23), VCO2sin (7),
    // VCO1sqr (15), noise (22), VCO2sin->VCO3 (24).
    {
        setDevRaw(proc, 64, 1.0f); // noise level for S&H
        setDevRaw(proc, 65, 1.0f); // LFO level
        setDevRaw(proc, 66, 0.8f);
        setDevRaw(proc, 5, 0.5f);  // VCO1 FM1 = S&H
        auto x = renderNote(proc, 69, 1.5);
        double sp = pitchSpread(x, 0.2, 1.4);
        std::snprintf(buf, sizeof(buf), "pitchSpread=%.1f", sp);
        audit("VCO1 FM Mod1 S&H", sp > 30.0, buf);
        setupClean(proc);
        setDevRaw(proc, 6, 0.3f);  // VCO1 FM2 = ADSR (pitch env)
        double f = notePitch(69);
        std::snprintf(buf, sizeof(buf), "pitch=%.1f (>440 exp)", f);
        audit("VCO1 FM Mod2 ADSR", f > 470.0, buf);
        setupClean(proc);
        setDevRaw(proc, 7, 0.2f);  // VCO1 FM3 = VCO2 sine direct
        x = renderNote(proc, 69, 1.0);
        double b = brightness(x, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "bright=%.3f", b);
        audit("VCO1 FM Mod3 VCO2sin", b > 0.15, buf);
        setupClean(proc);
    }
    {
        // VCO2 FM gains via mix3 square.
        auto fmTest = [&](int dev, const char* name, bool noise) {
            setupClean(proc);
            setDevRaw(proc, 30, 0.0f);
            setDevRaw(proc, 31, 1.0f);
            if (noise) { setDevRaw(proc, 64, 1.0f); setDevRaw(proc, 65, 1.0f); setDevRaw(proc, 66, 0.8f); }
            setDevRaw(proc, dev, 0.4f);
            auto x = renderNote(proc, 69, 1.5);
            double sp = pitchSpread(x, 0.2, 1.4);
            double f = measurePitch(x, 0.3, 0.9);
            double b = brightness(x, 0.3, 0.9);
            std::snprintf(buf, sizeof(buf),
                          "spread=%.1f pitch=%.1f bright=%.3f", sp, f, b);
            audit(name, sp > 20.0 || std::abs(f - 440.0) > 30.0
                            || b > 0.20, buf);
        };
        fmTest(13, "VCO2 FM Mod1 S&H", true);
        fmTest(14, "VCO2 FM Mod2 ADSR", false);
        fmTest(15, "VCO2 FM Mod3 VCO1sqr", false);
        // VCO3 FM gains via mix4 saw.
        auto fm3Test = [&](int dev, const char* name) {
            setupClean(proc);
            setDevRaw(proc, 30, 0.0f);
            setDevRaw(proc, 32, 1.0f);
            setDevRaw(proc, 64, 1.0f);
            setDevRaw(proc, dev, 0.4f);
            auto x = renderNote(proc, 69, 1.5);
            double sp = pitchSpread(x, 0.2, 1.4);
            double f = measurePitch(x, 0.3, 0.9);
            double b = brightness(x, 0.3, 0.9);
            std::snprintf(buf, sizeof(buf),
                          "spread=%.1f pitch=%.1f bright=%.3f", sp, f, b);
            audit(name, sp > 20.0 || std::abs(f - 440.0) > 30.0
                            || b > 0.20, buf);
        };
        fm3Test(22, "VCO3 FM Mod1 noise");
        fm3Test(23, "VCO3 FM Mod2 ADSR");
        fm3Test(24, "VCO3 FM Mod3 VCO2sin");
        setupClean(proc);
    }
    // PWM gains (16 VCO2 noise PWM, 25 VCO3 tri PWM).
    {
        setupClean(proc);
        setDevRaw(proc, 30, 0.0f);
        setDevRaw(proc, 31, 1.0f);
        setDevRaw(proc, 64, 1.0f);
        auto x1 = renderNote(proc, 69, 1.0);
        setDevRaw(proc, 16, 1.0f);
        auto x2 = renderNote(proc, 69, 1.0);
        double s1 = rmsSpread(x1, 0.2, 0.9), s2 = rmsSpread(x2, 0.2, 0.9);
        std::snprintf(buf, sizeof(buf), "rmsSpread off=%.4f on=%.4f", s1, s2);
        audit("VCO2 PWM gain", s2 > s1 + 0.005, buf);
        setupClean(proc);
        setDevRaw(proc, 30, 0.0f);
        setDevRaw(proc, 31, 1.0f);
        setDevRaw(proc, 82 + 12, 20.0f); // VCO3 square -> mix3 in
        x1 = renderNote(proc, 69, 1.0);
        setDevRaw(proc, 25, 1.0f);
        x2 = renderNote(proc, 69, 1.0);
        s1 = brightness(x1, 0.2, 0.9); s2 = brightness(x2, 0.2, 0.9);
        std::snprintf(buf, sizeof(buf), "bright off=%.3f on=%.3f", s1, s2);
        audit("VCO3 PWM gain", std::abs(s2 - s1) > 0.008, buf);
        setupClean(proc);
    }

    // --- Filter section -------------------------------------------
    {
        // Mix gains 29 (ringmod), 33 (noise) + cutoff/resonance.
        setupClean(proc);
        setDevRaw(proc, 1, 1.0f); setDevRaw(proc, 2, 1.0f);
        setDevRaw(proc, 29, 1.0f);
        auto x = renderNote(proc, 69, 1.0);
        double r = rms(x, 0.3, 0.9);
        double b = brightness(x, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.4f bright=%.3f", r, b);
        audit("VCF mix1 ringmod + RM levels", r > 0.01 && b > 0.14, buf);
        setupClean(proc);
        setDevRaw(proc, 30, 0.0f);
        setDevRaw(proc, 64, 1.0f);
        setDevRaw(proc, 33, 1.0f);
        r = noteRms(69, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.4f", r);
        audit("VCF mix5 noise", r > 0.005, buf);
        setupClean(proc);
        setDevRaw(proc, 37, 0.15f);
        auto xc = renderNote(proc, 69, 1.0);
        double bc = brightness(xc, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "bright=%.3f", bc);
        audit("VCF cutoff low darkens", bc < 0.12, buf);
        setupClean(proc);
        setDevRaw(proc, 37, 0.45f);
        setDevRaw(proc, 38, 0.0f);
        double r0 = noteRms(69, 0.3, 0.9);
        setDevRaw(proc, 38, 1.0f);
        double r1 = noteRms(69, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms res0=%.4f res1=%.4f", r0, r1);
        audit("VCF resonance", std::abs(r1 - r0) > r0 * 0.15, buf);
        setupClean(proc);
    }
    {
        // Filter mods: KBD (34), ADSR (35), VCO2 sine (36).
        setDevRaw(proc, 37, 0.2f);
        double r0 = noteRms(81, 0.3, 0.9);
        setDevRaw(proc, 34, 1.0f);
        double r1 = noteRms(81, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms kbd0=%.4f kbd1=%.4f", r0, r1);
        audit("VCF mod1 KBD track", r1 > r0 * 1.3, buf);
        setupClean(proc);
        setDevRaw(proc, 37, 0.2f);
        r0 = noteRms(69, 0.3, 0.9);
        setDevRaw(proc, 35, 1.0f);
        r1 = noteRms(69, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms adsr0=%.4f adsr1=%.4f", r0, r1);
        audit("VCF mod2 ADSR", r1 > r0 * 1.3, buf);
        setupClean(proc);
        setDevRaw(proc, 37, 0.4f);
        auto x1 = renderNote(proc, 69, 1.0);
        setDevRaw(proc, 36, 1.0f);
        auto x2 = renderNote(proc, 69, 1.0);
        double s1 = rmsSpread(x1, 0.2, 0.9), s2 = rmsSpread(x2, 0.2, 0.9);
        std::snprintf(buf, sizeof(buf), "rmsSpread off=%.4f on=%.4f", s1, s2);
        audit("VCF mod3 VCO2sin", s2 > s1 + 0.0002, buf);
        setupClean(proc);
    }
    // --- Envelopes -------------------------------------------------
    {
        setDevRaw(proc, 39, 0.9f); // slow ADSR attack
        double r = noteRms(69, 0.0, 0.15);
        std::snprintf(buf, sizeof(buf), "early rms=%.4f base=%.4f", r, baseRms);
        audit("ADSR attack slow", r < baseRms * 0.5, buf);
        setupClean(proc);
        setDevRaw(proc, 40, 0.0f); // fast decay
        setDevRaw(proc, 41, 0.2f); // low sustain
        r = noteRms(69, 0.5, 0.9);
        std::snprintf(buf, sizeof(buf), "sustain rms=%.4f", r);
        audit("ADSR decay+sustain", r < baseRms * 0.6 && r > 0.001, buf);
        setupClean(proc);
        setDevRaw(proc, 42, 0.9f); // long release
        auto x = render(proc, 2.0,
                        {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                         {(int) (0.5 * kSr),
                          juce::MidiMessage::noteOff(1, 69)}});
        r = rms(x, 1.2, 1.8);
        std::snprintf(buf, sizeof(buf), "release tail rms=%.4f", r);
        audit("ADSR release long", r > 0.005, buf);
        setupClean(proc);
    }
    {
        // AR envelope through VCA mod1 (48), ADSR mod off.
        setDevRaw(proc, 49, 0.0f);
        setDevRaw(proc, 48, 1.0f);
        double r = noteRms(69, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.4f", r);
        audit("AR env via VCA mod1", r > 0.01, buf);
        setupClean(proc);
        setDevRaw(proc, 49, 0.0f);
        setDevRaw(proc, 48, 1.0f);
        setDevRaw(proc, 43, 0.9f);
        r = noteRms(69, 0.0, 0.15);
        std::snprintf(buf, sizeof(buf), "early rms=%.4f", r);
        audit("AR attack slow", r < baseRms * 0.5, buf);
        setupClean(proc);
        setDevRaw(proc, 49, 0.0f);
        setDevRaw(proc, 48, 1.0f);
        setDevRaw(proc, 44, 0.9f);
        auto x = render(proc, 2.0,
                        {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                         {(int) (0.5 * kSr),
                          juce::MidiMessage::noteOff(1, 69)}});
        r = rms(x, 1.2, 1.8);
        std::snprintf(buf, sizeof(buf), "AR tail rms=%.4f", r);
        audit("AR release long", r > 0.005, buf);
        setupClean(proc);
        // AR gate multi (45=0): clock retriggers AR.
        setDevRaw(proc, 49, 0.0f);
        setDevRaw(proc, 48, 1.0f);
        setDevRaw(proc, 45, 0.0f);
        setDevRaw(proc, 65, 1.0f);
        setDevRaw(proc, 66, 0.7f);
        x = renderNote(proc, 69, 1.5);
        double sp = rmsSpread(x, 0.2, 1.4);
        std::snprintf(buf, sizeof(buf), "rmsSpread=%.4f", sp);
        audit("AR gate multi clock retrigger", sp > 0.01, buf);
        setupClean(proc);
    }
    // --- VCA / mixer / volume / pan --------------------------------
    {
        setDevRaw(proc, 46, 0.0f); // VCA mix1 VCF off (baseline on? d46 default 0 in clean)
        setDevRaw(proc, 47, 1.0f); // VCA mix2 ringmod
        setDevRaw(proc, 1, 1.0f); setDevRaw(proc, 2, 1.0f);
        double r = noteRms(69, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.4f", r);
        audit("VCA mix2 ringmod", r > 0.005, buf);
        setupClean(proc);
        setDevRaw(proc, 50, 1.0f); // mixer lvl1 = VCF direct
        setDevRaw(proc, 51, 0.0f);
        r = noteRms(69, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.4f (ungated VCF)", r);
        audit("mixer lvl1 VCF", r > 0.01, buf);
        setupClean(proc);
        setDevRaw(proc, 68, 0.3f);
        r = noteRms(69, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.4f base=%.4f", r, baseRms);
        audit("program volume", r < baseRms * 0.6, buf);
        setupClean(proc);
        setDevRaw(proc, 198, 0.3f);
        r = noteRms(69, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.4f", r);
        audit("global volume 198", r < baseRms * 0.6, buf);
        setupClean(proc);
        setDevRaw(proc, 69, 0.0f); // pan left
        auto xl = renderStereo(proc, 1.0,
                               {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 0);
        auto xr = renderStereo(proc, 1.0,
                               {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 1);
        double rl = rms(xl, 0.3, 0.9), rr = rms(xr, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "L=%.4f R=%.4f", rl, rr);
        audit("pan left", rl > rr * 3.0, buf);
        setupClean(proc);
        // VCA initial volume drone (no note).
        setDevRaw(proc, 76, 1.0f);
        auto x = render(proc, 1.0, {});
        r = rms(x, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "drone rms=%.4f", r);
        audit("VCA initial vol drone", r > 0.005, buf);
        setupClean(proc);
    }
    // --- Chorus / reverb / FX returns ------------------------------
    {
        setDevRaw(proc, 57, 1.0f); // chorus gain
        setDevRaw(proc, 55, 0.8f); // depth
        setDevRaw(proc, 54, 0.5f); // speed
        setDevRaw(proc, 56, 0.5f); // scan
        auto xl = renderStereo(proc, 1.5,
                               {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 0);
        auto xr = renderStereo(proc, 1.5,
                               {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 1);
        double diff = 0.0;
        for (size_t i = (size_t) (0.3 * kSr); i < xl.size(); ++i)
            diff += std::abs(xl[i] - xr[i]);
        diff /= (double) xl.size();
        std::snprintf(buf, sizeof(buf), "L-R meanabs=%.5f", diff);
        audit("chorus stereo width", diff > 0.001, buf);
        setupClean(proc);
        // Reverb tail after note off; returns 52/53, wet 61.
        setDevRaw(proc, 58, 0.5f);
        setDevRaw(proc, 59, 0.9f);
        setDevRaw(proc, 60, 0.5f);
        setDevRaw(proc, 61, 1.0f);
        setDevRaw(proc, 52, 1.0f);
        setDevRaw(proc, 53, 1.0f);
        auto x = render(proc, 2.5,
                        {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                         {(int) (0.5 * kSr),
                          juce::MidiMessage::noteOff(1, 69)}});
        double tail = rms(x, 1.5, 2.4);
        std::snprintf(buf, sizeof(buf), "reverb tail rms=%.5f", tail);
        audit("reverb tail + FX returns", tail > 0.0005, buf);
        setupClean(proc);
        // FX return zero kills wet (dry halved by reverb verbatim).
        setDevRaw(proc, 61, 1.0f);
        setDevRaw(proc, 59, 0.9f);
        x = render(proc, 2.5,
                   {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                    {(int) (0.5 * kSr),
                     juce::MidiMessage::noteOff(1, 69)}});
        tail = rms(x, 1.5, 2.4);
        std::snprintf(buf, sizeof(buf), "tail rms=%.6f", tail);
        audit("FX returns zero = dry only", tail < 0.0005, buf);
        setupClean(proc);
    }
    // --- Noise / LFO ------------------------------------------------
    {
        setDevRaw(proc, 30, 0.0f);
        setDevRaw(proc, 33, 1.0f);
        setDevRaw(proc, 64, 1.0f);
        setDevRaw(proc, 63, 1.0f); // white (lp coeff 1)
        auto xw = renderNote(proc, 69, 1.0);
        setDevRaw(proc, 63, 0.05f); // pink
        auto xp = renderNote(proc, 69, 1.0);
        double bw = brightness(xw, 0.3, 0.9), bp = brightness(xp, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "bright white=%.3f pink=%.3f", bw, bp);
        audit("noise white/pink", bw > bp * 1.5, buf);
        setupClean(proc);
        // LFO level/rate via clock -> AR multi gate (measured
        // above) and via patch clock->VCF mod input.
        setDevRaw(proc, 37, 0.4f);
        setDevRaw(proc, 35, 1.0f);
        setDevRaw(proc, 82 + 19, 24.0f); // clock out -> filt ADSR in (23+1)
        setDevRaw(proc, 65, 1.0f);
        setDevRaw(proc, 66, 0.6f);
        auto x = renderNote(proc, 69, 1.5);
        double sp = rmsSpread(x, 0.2, 1.4);
        std::snprintf(buf, sizeof(buf), "rmsSpread=%.4f", sp);
        audit("LFO clock patched to VCF mod", sp > 0.005, buf);
        setupClean(proc);
        // LFO sync: retrigger resets phase (two notes same shape).
        setDevRaw(proc, 67, 1.0f);
        setDevRaw(proc, 45, 0.0f);
        setDevRaw(proc, 49, 0.0f);
        setDevRaw(proc, 48, 1.0f);
        setDevRaw(proc, 65, 1.0f);
        setDevRaw(proc, 66, 0.5f);
        auto x1 = renderNote(proc, 69, 1.0);
        auto x2 = renderNote(proc, 69, 1.0);
        double d = 0.0;
        for (size_t i = 0; i < x1.size(); ++i)
            d += std::abs(x1[i] - x2[i]);
        d /= (double) x1.size();
        std::snprintf(buf, sizeof(buf), "repeat meanabs diff=%.5f", d);
        audit("LFO sync repeatable", d < 0.01, buf);
        setupClean(proc);
    }
    // --- Ringmod DC mode / env follower quirk -----------------------
    {
        setDevRaw(proc, 30, 0.0f);
        setDevRaw(proc, 29, 1.0f); // ringmod into VCF
        setDevRaw(proc, 1, 1.0f);
        setDevRaw(proc, 2, 0.0f);  // DC mode
        double r = noteRms(69, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.4f", r);
        audit("ringmod DC mode (in2 lvl 0)", r > 0.005, buf);
        setupClean(proc);
    }
    // --- Glide -------------------------------------------------------
    {
        setDevRaw(proc, 71, 0.5f);
        auto x = render(proc, 2.0,
                        {{0, juce::MidiMessage::noteOn(1, 57, 0.9f)},
                         {(int) (0.8 * kSr),
                          juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double fEarly = measurePitch(x, 0.85, 1.05);
        double fLate = measurePitch(x, 1.6, 1.95);
        std::snprintf(buf, sizeof(buf), "early=%.1f late=%.1f", fEarly, fLate);
        audit("glide portamento", fEarly < 420.0 && fLate > fEarly + 20.0, buf);
        setupClean(proc);
    }

    // --- Patching via mouse (arp2600IOSelect) -----------------------
    {
        setupClean(proc);
        // Click VCO3 saw output (device 82+11=93) then VCF mix3
        // input (device 122+19+1=142): param d93 = 20, sound
        // changes from VCO1 square to VCO3 saw.
        setDevRaw(proc, 30, 0.0f);
        setDevRaw(proc, 31, 1.0f);
        clickDev(93);
        clickDev(142);
        std::snprintf(buf, sizeof(buf), "d93=%.0f (20 exp)", rawDev(proc, 93));
        audit("mouse patch output->input", rawDev(proc, 93) == 20.0f, buf);
        double r = noteRms(69, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.4f", r);
        audit("patched VCO3 saw audible", r > 0.01, buf);
        // Re-click connected output clears to normalled.
        clickDev(93);
        std::snprintf(buf, sizeof(buf), "d93=%.0f (0 exp)", rawDev(proc, 93));
        audit("mouse patch clear output", rawDev(proc, 93) == 0.0f, buf);
        // Patch again, then click input alone clears it.
        clickDev(93);
        clickDev(142);
        clickDev(142);
        std::snprintf(buf, sizeof(buf), "d93=%.0f (0 exp)", rawDev(proc, 93));
        audit("mouse patch clear via input", rawDev(proc, 93) == 0.0f, buf);
        setupClean(proc);
    }
    {
        // Patch noise output (82+18=100) into VCO1 FM1 input
        // (122+4+1=127): random pitch.
        setDevRaw(proc, 64, 1.0f);
        setDevRaw(proc, 5, 0.5f);
        clickDev(100);
        clickDev(127);
        std::snprintf(buf, sizeof(buf), "d100=%.0f (5 exp)", rawDev(proc, 100));
        audit("mouse patch noise->FM1", rawDev(proc, 100) == 5.0f, buf);
        auto x = renderNote(proc, 69, 1.5);
        double sp = pitchSpread(x, 0.2, 1.4);
        double b = brightness(x, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "pitchSpread=%.1f bright=%.3f",
                      sp, b);
        audit("patched noise FM audible", sp > 30.0 || b > 0.15, buf);
        clickDev(100); // clear
        setupClean(proc);
    }
    // --- Voltage processors / lag / switch (patched) ----------------
    {
        // ADSR -> VP mix1 in1 (input44, connect45) gain d72,
        // VP mix1 out (24) -> VCF mod2 input (23, connect24):
        // inverted env opens/closes filter.
        setupClean(proc);
        setDevRaw(proc, 37, 0.5f);
        setDevRaw(proc, 35, 1.0f);
        setDevRaw(proc, 72, 1.0f);
        setDevRaw(proc, 82 + 14, 45.0f); // ADSR out -> VP1 in1
        setDevRaw(proc, 82 + 24, 24.0f); // VP mix1 -> VCF mod2
        double r = noteRms(69, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.4f", r);
        audit("voltage processor mix1", r > 0.003, buf);
        setupClean(proc);
        // Lag: clock -> lag in (47, connect48), lag out (27) ->
        // VCF mod2; lag rate d75 changes smoothing.
        setDevRaw(proc, 37, 0.4f);
        setDevRaw(proc, 35, 1.0f);
        setDevRaw(proc, 65, 1.0f);
        setDevRaw(proc, 66, 0.6f);
        setDevRaw(proc, 82 + 19, 48.0f);
        setDevRaw(proc, 82 + 27, 24.0f);
        setDevRaw(proc, 75, 1.0f);
        auto x1 = renderNote(proc, 69, 1.5);
        setDevRaw(proc, 75, 0.0f);
        auto x2 = renderNote(proc, 69, 1.5);
        double s1 = rmsSpread(x1, 0.2, 1.4), s2 = rmsSpread(x2, 0.2, 1.4);
        std::snprintf(buf, sizeof(buf), "spread lagFast=%.4f lagSlow=%.4f", s1, s2);
        audit("lag processor rate", s1 > s2 + 0.002, buf);
        setupClean(proc);
        // Electroswitch: VCO1 sqr -> switch1 (38, connect39),
        // noise -> switch2 (39, connect40), switch out (21) ->
        // VCF mix3 in (19, connect20); clock normalled.
        setDevRaw(proc, 30, 0.0f);
        setDevRaw(proc, 31, 1.0f);
        setDevRaw(proc, 64, 1.0f);
        setDevRaw(proc, 65, 1.0f);
        setDevRaw(proc, 66, 0.55f);
        setDevRaw(proc, 82 + 4, 39.0f);
        setDevRaw(proc, 82 + 18, 40.0f);
        setDevRaw(proc, 82 + 21, 20.0f);
        auto x = renderNote(proc, 69, 1.5);
        double sp = rmsSpread(x, 0.2, 1.4);
        std::snprintf(buf, sizeof(buf), "rmsSpread=%.4f", sp);
        audit("electronic switch", sp > 0.005, buf);
        setupClean(proc);
    }
    // --- Voice-level: preamp/input gain, env follower ---------------
    {
        Arp2600Voice voice;
        voice.setSampleRate(kSr);
        Arp2600Voice::Params vp;
        for (int i = 0; i < 122; ++i) vp.d[(size_t) i] = 0.0f;
        vp.d[3] = vp.d[11] = vp.d[20] = 2.0f;
        vp.d[9] = vp.d[10] = vp.d[17] = vp.d[18] = 0.5f;
        vp.d[26] = vp.d[27] = 0.5f;
        vp.d[70] = 1.0f; // input gain
        vp.d[0] = 0.5f;  // env follower gain
        voice.update(vp);
        const int n = 4096;
        std::vector<float> gate(n, 1.0f), trig(n, 0.0f),
            pitch(n, 0.5f), ext(n), fx(n), pan(n), li(n), ri(n);
        for (int i = 0; i < n; ++i)
            ext[(size_t) i] = 0.5f * std::sin(2.0 * kPi * 220.0 * i / kSr);
        voice.render(gate.data(), trig.data(), pitch.data(),
                     ext.data(), n, fx.data(), pan.data(), li.data(),
                     ri.data());
        double pre = 0.0;
        const float* preBuf = voice.outputBuffer(0);
        for (int i = 0; i < n; ++i) pre += std::abs(preBuf[i]);
        pre /= n;
        std::snprintf(buf, sizeof(buf), "preamp meanabs=%.4f", pre);
        audit("preamp + input gain (voice)", pre > 0.1, buf);
        vp.d[70] = 0.0f;
        voice.update(vp);
        voice.render(gate.data(), trig.data(), pitch.data(),
                     ext.data(), n, fx.data(), pan.data(), li.data(),
                     ri.data());
        pre = 0.0;
        for (int i = 0; i < n; ++i) pre += std::abs(preBuf[i]);
        pre /= n;
        std::snprintf(buf, sizeof(buf), "preamp meanabs=%.6f", pre);
        audit("input gain zero = silent preamp", pre < 0.001, buf);
        // Env follower: Bristol verbatim dead state (output 0).
        const float* fol = voice.outputBuffer(2);
        double fmax = 0.0;
        for (int i = 0; i < n; ++i)
            fmax = std::max(fmax, (double) std::abs(fol[i]));
        std::snprintf(buf, sizeof(buf), "follower max=%.6f", fmax);
        audit("env follower Bristol quirk (dead)", fmax == 0.0, buf);
        // Patch table resolution.
        vp.d[82 + 11] = 20.0f;
        voice.update(vp);
        std::snprintf(buf, sizeof(buf), "input19 source=%d (11 exp)",
                      voice.inputSource(19));
        audit("voice patch table", voice.inputSource(19) == 11, buf);
    }
    // --- Memory: digit/L/S/down/up mouse, FRE, persistence ----------
    {
        setupClean(proc);
        setPanelDev(proc, 37, 0.33f);
        // Type location 5 (digit button 189), S (183) save,
        // change cutoff, digit 5 + L (182) load.
        clickDev(185); clickDev(184); clickDev(184); // location 100
        clickDev(183); // S save
        setPanelDev(proc, 37, 0.9f);
        clickDev(185); clickDev(184); clickDev(184); // 100->1->10->100
        clickDev(182); // L load
        std::snprintf(buf, sizeof(buf), "d37=%.3f (0.33 exp)",
                      rawDev(proc, 37));
        audit("memory save/recall mouse",
              std::abs(rawDev(proc, 37) - 0.33f) < 0.02f, buf);
        // Down/Up scan loads occupied slots.
        clickDev(195); // Up from 100 wraps to factory slot 0
        std::snprintf(buf, sizeof(buf), "d37=%.3f d83=%.0f",
                      rawDev(proc, 37), rawDev(proc, 83));
        audit("memory Up scan factory slot",
              rawDev(proc, 83) == 14.0f, buf); // slot0 patch (1,14)
        clickDev(194); // Down from 0 wraps to saved slot 100
        std::snprintf(buf, sizeof(buf), "d37=%.3f d83=%.0f",
                      rawDev(proc, 37), rawDev(proc, 83));
        audit("memory Down scan",
              std::abs(rawDev(proc, 37) - 0.33f) < 0.02f, buf);
        // FRE: type 999 (digit 9 x3) then L: load fails, params
        // unchanged (display FRE in Brighton).
        const float before = rawDev(proc, 37);
        for (int i = 0; i < 3; ++i)
            clickDev(193); // 100->9->99->999
        clickDev(182);
        std::snprintf(buf, sizeof(buf), "d37=%.3f before=%.3f",
                      rawDev(proc, 37), before);
        audit("memory empty = FRE no load",
              std::abs(rawDev(proc, 37) - before) < 0.001f, buf);
        setupClean(proc);
    }
    {
        // Host state persistence incl. memory slots + patches.
        setupClean(proc);
        setDevRaw(proc, 37, 0.42f);
        setDevRaw(proc, 82 + 11, 20.0f);
        juce::MemoryBlock state;
        proc.getStateInformation(state);
        Arp2600Processor proc2;
        proc2.setPlayConfigDetails(0, 2, kSr, kBlock);
        proc2.prepareToPlay(kSr, kBlock);
        proc2.setStateInformation(state.getData(), (int) state.getSize());
        std::snprintf(buf, sizeof(buf), "d37=%.3f d93=%.0f",
                      rawDev(proc2, 37), rawDev(proc2, 93));
        audit("state persistence params+patch",
              std::abs(rawDev(proc2, 37) - 0.42f) < 0.001f
                  && rawDev(proc2, 93) == 20.0f, buf);
        setupClean(proc);
    }
    // --- Pedal / CC120 / CC123 / panic / manual start ---------------
    {
        auto x = render(proc, 2.0,
                        {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                         {(int) (0.3 * kSr),
                          juce::MidiMessage::controllerEvent(1, 64, 127)},
                         {(int) (0.5 * kSr),
                          juce::MidiMessage::noteOff(1, 69)},
                         {(int) (1.2 * kSr),
                          juce::MidiMessage::controllerEvent(1, 64, 0)}});
        double held = rms(x, 0.8, 1.1), after = rms(x, 1.7, 1.95);
        std::snprintf(buf, sizeof(buf), "pedalHeld=%.4f after=%.5f",
                      held, after);
        audit("sustain pedal", held > 0.01 && after < held * 0.3, buf);
        setupClean(proc);
        x = render(proc, 1.5,
                   {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                    {(int) (0.5 * kSr),
                     juce::MidiMessage::controllerEvent(1, 123, 0)}});
        double tail = rms(x, 1.0, 1.4);
        std::snprintf(buf, sizeof(buf), "tail=%.5f", tail);
        audit("CC123 all notes off", tail < 0.005, buf);
        setupClean(proc);
        x = render(proc, 1.5,
                   {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                    {(int) (0.5 * kSr),
                     juce::MidiMessage::controllerEvent(1, 120, 0)}});
        tail = rms(x, 0.55, 1.4);
        std::snprintf(buf, sizeof(buf), "tail=%.5f", tail);
        audit("CC120 all sound off", tail < 0.002, buf);
        setupClean(proc);
        renderNote(proc, 69, 0.5);
        proc.requestPanic();
        x = render(proc, 0.5, {});
        tail = rms(x, 0.1, 0.45);
        std::snprintf(buf, sizeof(buf), "tail=%.5f", tail);
        audit("panic request", tail < 0.002, buf);
        setupClean(proc);
    }
    {
        // Manual Start mouse: press = KEYON note 40, press again
        // = KEYOFF (editor makes it momentary; here raw Brighton).
        setupClean(proc);
        setPanelDev(proc, 62, 0.0f); // ensure button off
        clickDev(62);
        auto x = render(proc, 0.8, {});
        double r = rms(x, 0.2, 0.7);
        double f = measurePitch(x, 0.2, 0.7);
        std::snprintf(buf, sizeof(buf), "rms=%.4f pitch=%.1f (82 exp)",
                      r, f);
        audit("manual start KEYON note40", r > 0.005 && f > 60 && f < 110,
              buf);
        clickDev(62);
        x = render(proc, 0.8, {});
        r = rms(x, 0.4, 0.75);
        std::snprintf(buf, sizeof(buf), "rms=%.5f", r);
        audit("manual start KEYOFF", r < 0.005, buf);
        setupClean(proc);
        // MIDI channel buttons (196/197): Brighton-internal,
        // must not disturb params.
        const float before = rawDev(proc, 37);
        clickDev(197);
        clickDev(197);
        clickDev(196);
        std::snprintf(buf, sizeof(buf), "d37=%.3f", rawDev(proc, 37));
        audit("MIDI channel buttons", rawDev(proc, 37) == before, buf);
    }
    // Pitch bend + mod wheel (fixed tracking step scale).
    {
        auto x = render(proc, 1.0,
                        {{0, juce::MidiMessage::pitchWheel(1, 16383)},
                         {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double f = measurePitch(x, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "pitch=%.1f (~494 exp)", f);
        audit("pitch bend +2st", f > 470.0 && f < 520.0, buf);
        setupClean(proc);
    }

    std::printf("AUDIT SUMMARY %d/%d passed, %d failures\n",
                checks - failures, checks, failures);
    return failures == 0 ? 0 : 1;
}
