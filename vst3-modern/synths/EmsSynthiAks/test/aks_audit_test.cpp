// aks_audit_test.cpp — Bristol - EMS Synthi AKS audit.
// Panel devices: dispatch (real Brighton mouse probe) -> APVTS
// parameter -> measured DSP effect, including pin-matrix
// patching. Bristol originals (brightonSAks.c / bristolaks.c /
// aks*.mem) are ground truth. Run from the synth folder so
// bitmaps/ is found:  ./BristolEmsSynthiAksTests [bitmapRoot]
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
static char buf[256];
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

struct Event { int at; juce::MidiMessage msg; };
// Render stereo; if inputHz > 0, feed a sine into the audio
// input (INPUT_1/2 matrix outputs).
static std::vector<float> renderStereo(AksProcessor& p, double seconds,
                                       std::vector<Event> events, int ch,
                                       double inputHz = 0.0)
{
    const int total = (int) (seconds * kSr);
    std::vector<float> out;
    out.reserve((size_t) total);
    int pos = 0;
    while (pos < total)
    {
        const int n = std::min(kBlock, total - pos);
        juce::AudioBuffer<float> buffer(2, n);
        buffer.clear();
        if (inputHz > 0.0)
            for (int c = 0; c < 2; ++c)
            {
                float* w = buffer.getWritePointer(c);
                for (int i = 0; i < n; ++i)
                    w[i] = 0.5f * (float) std::sin(
                        2.0 * kPi * inputHz * (pos + i) / kSr);
            }
        juce::MidiBuffer midi;
        for (auto& e : events)
            if (e.at >= pos && e.at < pos + n)
                midi.addEvent(e.msg, e.at - pos);
        p.processBlock(buffer, midi);
        out.insert(out.end(), buffer.getReadPointer(ch),
                   buffer.getReadPointer(ch) + n);
        pos += n;
    }
    return out;
}
static std::vector<float> render(AksProcessor& p, double seconds,
                                 std::vector<Event> events = {})
{
    return renderStereo(p, seconds, events, 0);
}
static void setDevRaw(AksProcessor& p, int i, float raw)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(param->convertTo0to1(raw));
}
static float rawDev(AksProcessor& p, int i)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    return p.apvts.getRawParameterValue(id)->load();
}
static int pinDev(int out, int in) { return 59 + out * 16 + in; }
// Matrix indices (bristolaks.h).
enum { O_CH1, O_CH2, O_OSC1, O_OSC2, O_OSC3S, O_OSC3T, O_NOISE,
       O_IN1, O_IN2, O_VCF, O_ADSR, O_VCA, O_RM, O_REV, O_H, O_V };
enum { I_CH1, I_METER, I_CH2, I_ENV, I_RM1, I_RM2, I_REV, I_FILT,
       I_OSC1, I_OSC2, I_OSC3, I_DECAY, I_REVMIX, I_VCF, I_CH1LVL,
       I_CH2LVL };

// Clean baseline: osc1 sine (coarse centre, fine 0) pin value 4
// -> Ch1, channel 1 level/pan centre, output filter open,
// everything else zero. Envelope off=1 (no auto cycle) unless
// a test sets it.
static void setupClean(AksProcessor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(2, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    for (int i = 0; i < AksVoice::kDevices; ++i)
        setDevRaw(p, i, 0.0f);
    setDevRaw(p, 4, 0.5f);  // osc1 coarse centre = x1
    setDevRaw(p, 6, 0.5f);  // osc1 waveform
    setDevRaw(p, 7, 1.0f);  // osc1 sine level
    setDevRaw(p, 12, 1.0f); // env off = manual (no auto)
    setDevRaw(p, 14, 1.0f); // signal level
    setDevRaw(p, 15, 0.5f); // osc2 coarse
    setDevRaw(p, 17, 0.5f);
    setDevRaw(p, 22, 0.5f); // osc3 coarse
    setDevRaw(p, 24, 0.5f);
    setDevRaw(p, 31, 1.0f); // output filter 1 open
    setDevRaw(p, 32, 1.0f); // output filter 2 open
    setDevRaw(p, 35, 0.5f); // chan1 level
    setDevRaw(p, 36, 0.5f); // chan1 pan
    setDevRaw(p, 37, 0.5f); // chan2 pan
    setDevRaw(p, 38, 0.5f); // chan2 level
    setDevRaw(p, pinDev(O_OSC1, I_CH1), 4.0f);
    render(p, 0.3, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 64, 0)},
                    {0, juce::MidiMessage::pitchWheel(1, 8192)},
                    {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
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
static double peak(const std::vector<float>& x)
{
    double m = 0.0;
    for (float v : x) m = std::max(m, (double) std::abs(v));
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
static double measurePitch(const std::vector<float>& x, double a, double b)
{
    const int i0 = (int) (a * kSr);
    const int i1 = std::min((int) x.size(), (int) (b * kSr));
    if (i1 - i0 < 512) return 0.0;
    double mean = 0.0;
    for (int i = i0; i < i1; ++i) mean += x[(size_t) i];
    mean /= (i1 - i0);
    const int minLag = (int) (kSr / 4000.0);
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
    for (int lag = minLag + 1; lag < maxLag; ++lag)
        if (corrs[(size_t) lag] > 0.9 * best
            && corrs[(size_t) lag] >= corrs[(size_t) lag - 1]
            && corrs[(size_t) lag] >= corrs[(size_t) lag + 1])
            return kSr / lag;
    return 0.0;
}
static double brightness(const std::vector<float>& x, double a, double b)
{
    double lo = goertzel(x, 440.0, a, b) + goertzel(x, 880.0, a, b);
    double hi = 0.0;
    for (double f = 1760.0; f <= 7040.0; f += 440.0)
        hi += goertzel(x, f, a, b);
    return hi / std::max(1e-9, lo + hi);
}

// --- Brighton mouse probes -------------------------------------
static void* g_win = nullptr;
static AksProcessor* g_proc = nullptr;
static void brightonCb(int c, int o, int v)
{
    if (g_proc) g_proc->handleBrightonMsg(c, o, v);
}
// Knob centres in window px from brightonSAks.c locations
// (relx/1000*700, rely/1000*500, centre of device rect).
static const float kKnobXY[40][2] = {
    {300,83},{362,83},{424,83},{485,83},
    {84,153},{86,153},{146,153},{208,153},{269,153},
    {331,153},{392,153},{454,153},{516,153},{577,153},{639,153},
    {84,223},{86,223},{146,223},{208,223},{269,223},
    {577,223},{639,223},
    {84,293},{86,293},{146,293},{208,293},{269,293},
    {577,293},{639,293},
    {84,363},{146,363},{208,363},{269,363},{567,363},{639,363},
    {84,433},{146,433},{208,433},{269,433},
    {303,83},
};
static void clickXY(int x, int y)
{
    bjMouse(g_win, 0, x, y, 1);
    bjMouse(g_win, 1, x, y, 1);
}
static void dragXY(int x, int y, int dx, int dy)
{
    bjMouse(g_win, 0, x, y, 1);
    for (int i = 1; i <= 8; ++i)
        bjMouse(g_win, 2, x + dx * i / 8, y + dy * i / 8, 1);
    bjMouse(g_win, 1, x + dx, y + dy, 1);
}
static void setPanelDev(AksProcessor& p, int index, float value)
{
    p.syncingToGui = true;
    bjSetDevice(g_win, index, value);
    p.syncingToGui = false;
    if (index < AksVoice::kDevices)
        setDevRaw(p, index, value);
}
// Pin centre px: PATCHBUS PSPX 508, PS1 250/16.1, PSPY 500,
// PS2 349/16.1 in 1000-scale.
static void pinXY(int out, int in, int& x, int& y)
{
    x = (int) ((508.0 + 15.528 * in + 7.76) * 0.7);
    y = (int) ((500.0 + 21.677 * out + 10.84) * 0.5);
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRoot = argc > 1 ? argv[1] : ".";
    AksProcessor proc;
    g_proc = &proc;
    proc.setPlayConfigDetails(2, 2, kSr, kBlock);
    proc.prepareToPlay(kSr, kBlock);

    // --- Bitmap manifest vs BinaryData (grey-screen guard) -----
    {
        int ok = 0;
        const int total = (int) (sizeof(kBjBitmaps) / sizeof(kBjBitmaps[0]));
        for (const auto& b : kBjBitmaps)
        {
            int size = 0;
            const char* data = BinaryData::getNamedResource(b.symbol, size);
            if (data != nullptr && size > 0)
                ++ok;
            else
                std::printf("  missing bitmap symbol %s (%s)\n",
                            b.symbol, b.relPath);
        }
        std::snprintf(buf, sizeof(buf), "%d/%d symbols in BinaryData",
                      ok, total);
        audit("bitmap manifest == BinaryData", ok == total, buf);
    }
    // --- Defaults = aks1.mem, startup sounding ------------------
    {
        AksVoice::Params d;
        bool ok = true;
        for (int i = 0; i < AksVoice::kDevices; ++i)
            if (std::abs(rawDev(proc, i) - d.d[(size_t) i]) > 0.001f)
            { ok = false; std::printf("default mismatch d%d param=%.4f params=%.4f\n", i, rawDev(proc, i), d.d[(size_t) i]); }
        std::snprintf(buf, sizeof(buf), "d0=%.3f d35=%.3f pinVcaCh2=%.0f",
                      rawDev(proc, 0), rawDev(proc, 35),
                      rawDev(proc, pinDev(O_VCA, I_CH2)));
        audit("defaults = aks1.mem", ok, buf);
        auto xl = renderStereo(proc, 1.5, {}, 0);
        auto xr = renderStereo(proc, 1.5, {}, 1);
        double rl = rms(xl, 0.5, 1.4), rr = rms(xr, 0.5, 1.4);
        std::snprintf(buf, sizeof(buf), "rmsL=%.4f rmsR=%.4f peak=%.3f",
                      rl, rr, std::max(peak(xl), peak(xr)));
        audit("startup sounding (drone, no note)",
              rl > 0.005 && rr > 0.005 && peak(xl) < 1.0, buf);
    }
    // --- Brighton panel creation --------------------------------
    bjSetMidiCallback(&brightonCb);
    bjInitSynth();
    proc.syncingToGui = true;
    g_win = bjCreate(bitmapRoot);
    proc.syncingToGui = false;
    audit("brighton panel create", g_win != nullptr,
          g_win ? "700x500 sAksApp" : "bjCreate failed");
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
        std::snprintf(buf, sizeof(buf), "%dx%d nonzero=%ld", w, h, nonzero);
        audit("panel framebuffer painted",
              w == 700 && h == 500 && nonzero > 100000, buf);
    }
    // --- Mouse probes: knobs 0..39 ------------------------------
    for (int i = 0; i < 40; ++i)
    {
        setPanelDev(proc, i, 0.5f);
        const float before = rawDev(proc, i);
        int x = (int) kKnobXY[i][0], y = (int) kKnobXY[i][1];
        // Hollow outer knobs (5,16,23,39): grab the top of the ring.
        if (i == 5 || i == 16 || i == 23 || i == 39)
            y -= 20;
        // Pan knobs 36/37 are BRIGHTON_NOTCH: small drags snap to 0.5.
        dragXY(x, y, (i == 36 || i == 37) ? 70 : 0, (i == 36 || i == 37) ? -70 : -60);
        const float after = rawDev(proc, i);
        char name[64];
        std::snprintf(name, sizeof(name), "mouse knob %d", i);
        std::snprintf(buf, sizeof(buf), "%.3f -> %.3f", before, after);
        audit(name, std::abs(after - before) > 0.01f, buf);
        setPanelDev(proc, i, 0.5f);
    }
    // --- Mouse probes: pins cycle 4,3,2,1,0 ---------------------
    {
        const int pins[][2] = {{O_OSC1, I_CH1}, {O_VCF, I_OSC2},
                               {O_ADSR, I_DECAY}, {O_H, I_CH2},
                               {O_REV, I_REVMIX}, {O_NOISE, I_FILT}};
        for (auto& pr : pins)
        {
            const int dev = pinDev(pr[0], pr[1]);
            setPanelDev(proc, dev, 0.0f);
            int x, y;
            pinXY(pr[0], pr[1], x, y);
            clickXY(x, y);
            const float v1 = rawDev(proc, dev);
            clickXY(x, y);
            const float v2 = rawDev(proc, dev);
            char name[64];
            std::snprintf(name, sizeof(name), "mouse pin %d->%d",
                          pr[0], pr[1]);
            std::snprintf(buf, sizeof(buf), "0 -> %.0f -> %.0f (4,3 exp)",
                          v1, v2);
            audit(name, v1 == 4.0f && v2 == 3.0f, buf);
            setPanelDev(proc, dev, 0.0f);
        }
    }
    // --- Mouse: monitor switches, joystick, trigger -------------
    {
        setPanelDev(proc, 317, 0.0f);
        clickXY(104, 100); // device 317: 130,190,37,18 -> centre
        std::snprintf(buf, sizeof(buf), "d317=%.0f (2 exp, threeway)",
                      rawDev(proc, 317));
        audit("mouse monitor switch 1", rawDev(proc, 317) == 2.0f, buf);
        setPanelDev(proc, 317, 0.0f);
        setPanelDev(proc, 318, 0.0f);
        clickXY(608, 100); // device 318: 850,190,37,18
        std::snprintf(buf, sizeof(buf), "d318=%.0f (2 exp)",
                      rawDev(proc, 318));
        audit("mouse monitor switch 2", rawDev(proc, 318) == 2.0f, buf);
        setPanelDev(proc, 318, 0.0f);
        // Joystick touch panel device 315: 810,814,79,128.
        setPanelDev(proc, 315, 0.5f);
        setPanelDev(proc, 316, 0.5f);
        dragXY(595, 439, 40, -40);
        std::snprintf(buf, sizeof(buf), "joyH=%.3f joyV=%.3f",
                      rawDev(proc, 315), rawDev(proc, 316));
        audit("mouse joystick",
              std::abs(rawDev(proc, 315) - 0.5f) > 0.02f
                  || std::abs(rawDev(proc, 316) - 0.5f) > 0.02f, buf);
        setPanelDev(proc, 315, 0.5f);
        setPanelDev(proc, 316, 0.5f);
    }
    // --- Clean baseline ------------------------------------------
    setupClean(proc);
    {
        auto x = render(proc, 1.0);
        double r = rms(x, 0.3, 0.9), f = measurePitch(x, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.4f pitch=%.1f", r, f);
        audit("clean baseline osc1 sine A440",
              r > 0.01 && std::abs(f - 440.0) < 15.0, buf);
    }
    auto cleanRms = [&](double a = 0.3, double b = 0.9) {
        return rms(render(proc, 1.0), a, b);
    };
    // --- Oscillators ---------------------------------------------
    {
        setDevRaw(proc, 4, 0.65f);
        double f = measurePitch(render(proc, 1.0), 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "pitch=%.1f (>440 exp)", f);
        audit("osc1 coarse up", f > 600.0, buf);
        setupClean(proc);
        setDevRaw(proc, 4, 0.35f);
        f = measurePitch(render(proc, 1.0), 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "pitch=%.1f (<440 exp)", f);
        audit("osc1 coarse down", f < 320.0 && f > 100.0, buf);
        setupClean(proc);
        setDevRaw(proc, 5, 1.0f);
        f = measurePitch(render(proc, 1.0), 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "pitch=%.1f (440..510 exp)", f);
        audit("osc1 fine up", f > 450.0 && f < 530.0, buf);
        setupClean(proc);
        // Waveform distortion: sine halves skewed -> harmonics.
        auto x1 = render(proc, 1.0);
        setDevRaw(proc, 6, 0.1f);
        auto x2 = render(proc, 1.0);
        std::snprintf(buf, sizeof(buf), "bright %.3f -> %.3f",
                      brightness(x1, 0.3, 0.9), brightness(x2, 0.3, 0.9));
        audit("osc1 waveform distort",
              brightness(x2, 0.3, 0.9) > brightness(x1, 0.3, 0.9) + 0.02,
              buf);
        setupClean(proc);
        setDevRaw(proc, 7, 0.0f);
        double r0 = cleanRms();
        setDevRaw(proc, 8, 1.0f); // tri level (folded output)
        double r1 = cleanRms();
        std::snprintf(buf, sizeof(buf), "rms sine0=%.4f tri=%.4f", r0, r1);
        audit("osc1 sine/tri levels", r0 < 0.002 && r1 > 0.01, buf);
        setupClean(proc);
    }
    // Osc2 / osc3 through their own pins.
    for (int osc = 2; osc <= 3; ++osc)
    {
        setupClean(proc);
        setDevRaw(proc, pinDev(O_OSC1, I_CH1), 0.0f);
        const int base = osc == 2 ? 15 : 22;
        setDevRaw(proc, base + 3, 1.0f); // pulse/square level
        setDevRaw(proc, pinDev(osc == 2 ? O_OSC2 : O_OSC3S, I_CH1), 4.0f);
        double r = cleanRms();
        double f = measurePitch(render(proc, 1.0), 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "rms=%.4f pitch=%.1f", r, f);
        char name[64];
        std::snprintf(name, sizeof(name), "osc%d pulse/square pin", osc);
        audit(name, r > 0.01 && std::abs(f - 440.0) < 20.0, buf);
        // Tri level alone.
        setDevRaw(proc, base + 3, 0.0f);
        setDevRaw(proc, base + 4, 1.0f);
        if (osc == 3)
        {
            setDevRaw(proc, pinDev(O_OSC3S, I_CH1), 0.0f);
            setDevRaw(proc, pinDev(O_OSC3T, I_CH1), 4.0f);
        }
        r = cleanRms();
        std::snprintf(buf, sizeof(buf), "rms=%.4f", r);
        std::snprintf(name, sizeof(name), "osc%d tri level", osc);
        audit(name, r > 0.01, buf);
        // Coarse + waveform.
        setDevRaw(proc, base, 0.65f);
        f = measurePitch(render(proc, 1.0), 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "pitch=%.1f (>440 exp)", f);
        std::snprintf(name, sizeof(name), "osc%d coarse up", osc);
        audit(name, f > 600.0, buf);
        setupClean(proc);
        setDevRaw(proc, pinDev(O_OSC1, I_CH1), 0.0f);
        setDevRaw(proc, base + 3, 1.0f);
        setDevRaw(proc, pinDev(osc == 2 ? O_OSC2 : O_OSC3S, I_CH1), 4.0f);
        setDevRaw(proc, base + 2, 0.1f); // narrow pulse
        double bNarrow = brightness(render(proc, 1.0), 0.3, 0.9);
        setDevRaw(proc, base + 2, 0.5f);
        double bSquare = brightness(render(proc, 1.0), 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "bright narrow=%.3f square=%.3f",
                      bNarrow, bSquare);
        std::snprintf(name, sizeof(name), "osc%d waveform (pulse width)",
                      osc);
        audit(name, std::abs(bNarrow - bSquare) > 0.02, buf);
        setupClean(proc);
    }
    // --- Filter ---------------------------------------------------
    {
        setupClean(proc);
        setDevRaw(proc, pinDev(O_OSC1, I_CH1), 0.0f);
        setDevRaw(proc, 6, 0.1f); // harmonic-rich source
        setDevRaw(proc, pinDev(O_OSC1, I_FILT), 4.0f);
        setDevRaw(proc, pinDev(O_VCF, I_CH1), 4.0f);
        setDevRaw(proc, 2, 1.0f); // filter gain
        setDevRaw(proc, 0, 0.05f);
        setDevRaw(proc, 39, 0.0f);
        auto xDark = render(proc, 1.0);
        setDevRaw(proc, 0, 1.0f);
        auto xOpen = render(proc, 1.0);
        std::snprintf(buf, sizeof(buf),
                      "rms dark=%.4f open=%.4f bright %.3f->%.3f",
                      rms(xDark, 0.3, 0.9), rms(xOpen, 0.3, 0.9),
                      brightness(xDark, 0.3, 0.9),
                      brightness(xOpen, 0.3, 0.9));
        audit("filter cutoff",
              rms(xOpen, 0.3, 0.9) > rms(xDark, 0.3, 0.9) * 1.5, buf);
        setDevRaw(proc, 0, 0.6f);
        double rNoRes = cleanRms();
        setDevRaw(proc, 1, 0.8f); // resonance/emphasis
        double rRes = cleanRms();
        std::snprintf(buf, sizeof(buf), "rms res0=%.4f res.8=%.4f",
                      rNoRes, rRes);
        audit("filter resonance", std::abs(rRes - rNoRes) > 0.002, buf);
        setDevRaw(proc, 1, 0.0f);
        setDevRaw(proc, 2, 0.0f);
        double rGain0 = cleanRms();
        std::snprintf(buf, sizeof(buf), "rms gain0=%.5f", rGain0);
        audit("filter gain zero", rGain0 < 0.002, buf);
        setDevRaw(proc, 2, 1.0f);
        setDevRaw(proc, 0, 0.0f);
        setDevRaw(proc, 39, 0.0f);
        double rFine0 = cleanRms();
        setDevRaw(proc, 39, 1.0f); // fine adds 1/512 to coeff
        double rFine1 = cleanRms();
        std::snprintf(buf, sizeof(buf), "rms fine0=%.5f fine1=%.5f",
                      rFine0, rFine1);
        audit("filter fine", rFine1 > rFine0 + 0.0005, buf);
        // Filter CV pin: trapezoid -> Filter CV opens it.
        setupClean(proc);
        setDevRaw(proc, pinDev(O_OSC1, I_CH1), 0.0f);
        setDevRaw(proc, pinDev(O_OSC1, I_FILT), 4.0f);
        setDevRaw(proc, pinDev(O_VCF, I_CH1), 4.0f);
        setDevRaw(proc, 2, 1.0f);
        setDevRaw(proc, 0, 0.0f);
        setDevRaw(proc, 39, 0.0f);
        double rNoCv = cleanRms();
        setDevRaw(proc, 13, 1.0f); // trapezoid level x4
        setDevRaw(proc, 9, 0.0f);  // fast attack
        setDevRaw(proc, 10, 1.0f); // long on
        setDevRaw(proc, pinDev(O_ADSR, I_VCF), 4.0f);
        auto xCv = render(proc, 1.0,
                          {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "rms noCV=%.5f CV=%.4f",
                      rNoCv, rms(xCv, 0.3, 0.9));
        audit("pin trapezoid->filter CV",
              rms(xCv, 0.3, 0.9) > rNoCv + 0.003, buf);
        setupClean(proc);
    }
    // --- Envelope / VCA ------------------------------------------
    {
        setupClean(proc);
        setDevRaw(proc, pinDev(O_OSC1, I_CH1), 0.0f);
        setDevRaw(proc, pinDev(O_OSC1, I_ENV), 4.0f);
        setDevRaw(proc, pinDev(O_VCA, I_CH1), 4.0f);
        setDevRaw(proc, 9, 0.0f);   // attack fast
        setDevRaw(proc, 10, 0.2f);  // on 0.5 s
        setDevRaw(proc, 11, 0.02f); // decay ~0.3 s
        setDevRaw(proc, 12, 1.0f);  // off manual
        auto x = render(proc, 2.0,
                        {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "rms on=%.4f decayed=%.5f",
                      rms(x, 0.1, 0.4), rms(x, 1.5, 1.9));
        audit("env attack/on/decay via VCA pin",
              rms(x, 0.1, 0.4) > 0.01 && rms(x, 1.5, 1.9) < 0.002, buf);
        // Signal level scales VCA output.
        setDevRaw(proc, 14, 0.0f);
        auto x0 = render(proc, 1.0,
                         {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "rms signal0=%.5f",
                      rms(x0, 0.1, 0.4));
        audit("signal level zero", rms(x0, 0.1, 0.4) < 0.002, buf);
        setDevRaw(proc, 14, 1.0f);
        // Slow attack: early quiet, late loud.
        setDevRaw(proc, 9, 1.0f); // 1 s attack
        setDevRaw(proc, 10, 1.0f);
        auto xa = render(proc, 2.0,
                         {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "rms early=%.4f late=%.4f",
                      rms(xa, 0.02, 0.15), rms(xa, 1.2, 1.8));
        audit("env attack time",
              rms(xa, 1.2, 1.8) > rms(xa, 0.02, 0.15) * 2.0, buf);
        // Auto-retrigger cycle (off < 1): sound returns.
        setupClean(proc);
        setDevRaw(proc, pinDev(O_OSC1, I_CH1), 0.0f);
        setDevRaw(proc, pinDev(O_OSC1, I_ENV), 4.0f);
        setDevRaw(proc, pinDev(O_VCA, I_CH1), 4.0f);
        setDevRaw(proc, 9, 0.0f);
        setDevRaw(proc, 10, 0.04f); // on 0.1 s
        setDevRaw(proc, 11, 0.01f); // decay fast
        setDevRaw(proc, 12, 0.04f); // off 0.2 s, auto
        auto xc = render(proc, 2.0,
                         {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "rms cycle1=%.4f cycleN=%.4f",
                      rms(xc, 0.0, 0.2), rms(xc, 1.6, 2.0));
        audit("env auto-retrigger (off<1)",
              rms(xc, 1.6, 2.0) > 0.003, buf);
        // Trapezoid pin direct + level knob.
        setupClean(proc);
        setDevRaw(proc, pinDev(O_OSC1, I_CH1), 0.0f);
        setDevRaw(proc, pinDev(O_ADSR, I_CH1), 4.0f);
        setDevRaw(proc, 9, 0.0f);
        setDevRaw(proc, 10, 1.0f);
        setDevRaw(proc, 13, 0.0f);
        auto xt0 = render(proc, 1.0,
                          {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        setDevRaw(proc, 13, 1.0f);
        auto xt1 = render(proc, 1.0,
                          {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "rms trap0=%.5f trap1=%.4f",
                      rms(xt0, 0.3, 0.9), rms(xt1, 0.3, 0.9));
        audit("pin trapezoid->ch1 + level",
              rms(xt0, 0.3, 0.9) < 0.002 && rms(xt1, 0.3, 0.9) > 0.01,
              buf);
        // Decay pin: trapezoid into Decay speeds decay (cgain).
        setupClean(proc);
        setDevRaw(proc, pinDev(O_OSC1, I_CH1), 0.0f);
        setDevRaw(proc, pinDev(O_OSC1, I_ENV), 4.0f);
        setDevRaw(proc, pinDev(O_VCA, I_CH1), 4.0f);
        setDevRaw(proc, 9, 0.0f);
        setDevRaw(proc, 10, 0.0f);
        setDevRaw(proc, 11, 0.01f); // decay ~0.15 s; pin adds cgain
        auto xd0 = render(proc, 1.0,
                          {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        setDevRaw(proc, 13, 1.0f);
        setDevRaw(proc, pinDev(O_ADSR, I_DECAY), 4.0f);
        auto xd1 = render(proc, 1.0,
                          {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "tail rms noPin=%.4f pin=%.4f",
                      rms(xd0, 0.3, 0.6), rms(xd1, 0.3, 0.6));
        audit("pin trapezoid->decay",
              rms(xd1, 0.3, 0.6) > rms(xd0, 0.3, 0.6) * 1.5, buf);
        setupClean(proc);
    }
    // --- Ring mod / noise / reverb --------------------------------
    {
        setupClean(proc);
        setDevRaw(proc, pinDev(O_OSC1, I_CH1), 0.0f);
        setDevRaw(proc, 18, 1.0f); // osc2 pulse level
        setDevRaw(proc, 15, 0.56f);
        setDevRaw(proc, pinDev(O_OSC1, I_RM1), 4.0f);
        setDevRaw(proc, pinDev(O_OSC2, I_RM2), 4.0f);
        setDevRaw(proc, pinDev(O_RM, I_CH1), 4.0f);
        setDevRaw(proc, 3, 0.0f); // ring mod gain 0
        double r0 = cleanRms();
        setDevRaw(proc, 3, 1.0f);
        double r1 = cleanRms();
        std::snprintf(buf, sizeof(buf), "rms gain0=%.5f gain1=%.4f", r0, r1);
        audit("ring mod pins + gain", r0 < 0.002 && r1 > 0.003, buf);
        setupClean(proc);
        setDevRaw(proc, pinDev(O_OSC1, I_CH1), 0.0f);
        setDevRaw(proc, pinDev(O_NOISE, I_CH1), 4.0f);
        setDevRaw(proc, 29, 1.0f); // noise filter open
        setDevRaw(proc, 30, 0.0f);
        double rn0 = cleanRms();
        setDevRaw(proc, 30, 0.5f);
        auto xn = render(proc, 1.0);
        std::snprintf(buf, sizeof(buf), "rms lvl0=%.5f lvl.5=%.4f bright=%.3f",
                      rn0, rms(xn, 0.3, 0.9), brightness(xn, 0.3, 0.9));
        audit("noise pin + level",
              rn0 < 0.002 && rms(xn, 0.3, 0.9) > 0.003, buf);
        setDevRaw(proc, 29, 0.02f); // pink-ish lowpass
        auto xp = render(proc, 1.0);
        std::snprintf(buf, sizeof(buf), "bright open=%.3f filtered=%.3f",
                      brightness(xn, 0.3, 0.9), brightness(xp, 0.3, 0.9));
        audit("noise filter knob",
              brightness(xp, 0.3, 0.9) < brightness(xn, 0.3, 0.9), buf);
        setupClean(proc);
        setDevRaw(proc, pinDev(O_OSC1, I_CH1), 0.0f);
        setDevRaw(proc, pinDev(O_OSC1, I_REV), 4.0f);
        setDevRaw(proc, pinDev(O_REV, I_CH1), 4.0f);
        setDevRaw(proc, 20, 0.6f); // reverb compound
        setDevRaw(proc, 21, 0.0f); // reverb level 0
        double rv0 = cleanRms();
        setDevRaw(proc, 21, 1.0f);
        double rv1 = cleanRms();
        std::snprintf(buf, sizeof(buf), "rms lvl0=%.5f lvl1=%.4f", rv0, rv1);
        audit("reverb pins + level", rv0 < 0.002 && rv1 > 0.003, buf);
        setDevRaw(proc, 20, 0.0f);
        double rvShort = cleanRms();
        std::snprintf(buf, sizeof(buf), "rms revKnob0=%.4f revKnob.6=%.4f",
                      rvShort, rv1);
        audit("reverb compound knob", std::abs(rvShort - rv1) > 0.001, buf);
        // Revermix pin: DC trapezoid as mod scales feedback.
        setDevRaw(proc, 20, 0.6f);
        setDevRaw(proc, 13, 1.0f);
        setDevRaw(proc, 9, 0.0f);
        setDevRaw(proc, 10, 1.0f);
        setDevRaw(proc, pinDev(O_ADSR, I_REVMIX), 4.0f);
        auto xrm = render(proc, 1.0,
                          {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "rms noMix=%.4f mixPin=%.4f",
                      rv1, rms(xrm, 0.3, 0.9));
        audit("pin trapezoid->reverbmix",
              std::abs(rms(xrm, 0.3, 0.9) - rv1) > 0.001, buf);
        setupClean(proc);
    }
    // --- Pin values: invert / levels ------------------------------
    {
        setupClean(proc);
        auto xPos = render(proc, 1.0);
        setDevRaw(proc, pinDev(O_OSC1, I_CH1), 1.0f); // invert
        auto xInv = render(proc, 1.0);
        double corr = 0.0;
        for (int i = (int) (0.3 * kSr); i < (int) (0.9 * kSr); ++i)
            corr += (double) xPos[(size_t) i] * xInv[(size_t) i];
        std::snprintf(buf, sizeof(buf), "corr=%.2f rmsInv=%.4f", corr,
                      rms(xInv, 0.3, 0.9));
        audit("pin value 1 = invert", corr < 0.0
              && rms(xInv, 0.3, 0.9) > 0.01, buf);
        double r4 = rms(xPos, 0.3, 0.9);
        setDevRaw(proc, pinDev(O_OSC1, I_CH1), 3.0f); // 0.25
        double r3 = cleanRms();
        setDevRaw(proc, pinDev(O_OSC1, I_CH1), 2.0f); // 0.931
        double r2 = cleanRms();
        setDevRaw(proc, pinDev(O_OSC1, I_CH1), 0.0f);
        double r0 = cleanRms();
        std::snprintf(buf, sizeof(buf),
                      "rms pin4=%.4f pin2=%.4f pin3=%.4f pin0=%.5f",
                      r4, r2, r3, r0);
        audit("pin values 4/2/3/0 levels",
              r2 > r4 && r4 > r3 * 2.0 && r3 > 0.002 && r0 < 0.001, buf); // Bristol nominal pin2=0.931 > pin4=0.9
        setupClean(proc);
    }
    // --- All 256 pins: param -> matrix gain (voice level) ---------
    {
        AksVoice voice;
        voice.setSampleRate(kSr);
        bool ok = true;
        for (int out = 0; out < 16 && ok; ++out)
            for (int in = 0; in < 16; ++in)
            {
                AksVoice::Params vp;
                for (auto& v : vp.d) v = 0.0f;
                vp.d[(size_t) pinDev(out, in)] = 4.0f;
                voice.update(vp);
                if (std::abs(voice.pinGain(out, in) - 0.9f) > 0.001f)
                    ok = false;
                vp.d[(size_t) pinDev(out, in)] = 1.0f;
                voice.update(vp);
                if (voice.pinGain(out, in) != -1.0f)
                    ok = false;
            }
        audit("all 256 pins matrix gains", ok, "4->0.9, 1->-1 each");
    }
    // --- Every output source audible to Ch1 (where meaningful) ----
    {
        struct Src { int out; const char* name; };
        const Src srcs[] = {{O_OSC1, "osc1"}, {O_OSC2, "osc2"},
                            {O_OSC3S, "osc3sqr"}, {O_OSC3T, "osc3tri"},
                            {O_NOISE, "noise"}, {O_VCF, "filter"},
                            {O_ADSR, "trapezoid"}, {O_VCA, "envelope"},
                            {O_RM, "ringmod"}, {O_REV, "reverb"},
                            {O_H, "joyH"}, {O_V, "joyV"}};
        for (auto& s : srcs)
        {
            setupClean(proc);
            setDevRaw(proc, pinDev(O_OSC1, I_CH1), 0.0f);
            setDevRaw(proc, 18, 1.0f); setDevRaw(proc, 19, 1.0f);
            setDevRaw(proc, 25, 1.0f); setDevRaw(proc, 26, 1.0f);
            setDevRaw(proc, 29, 1.0f); setDevRaw(proc, 30, 0.5f);
            setDevRaw(proc, 2, 1.0f);  setDevRaw(proc, 0, 1.0f);
            setDevRaw(proc, 13, 1.0f); setDevRaw(proc, 9, 0.0f);
            setDevRaw(proc, 10, 1.0f); setDevRaw(proc, 3, 1.0f);
            setDevRaw(proc, 20, 0.6f); setDevRaw(proc, 21, 1.0f);
            setDevRaw(proc, 33, 1.0f); setDevRaw(proc, 34, 1.0f);
            setDevRaw(proc, 315, 1.0f); setDevRaw(proc, 316, 1.0f);
            // Feed the module under test.
            setDevRaw(proc, pinDev(O_OSC1, I_FILT), 4.0f);
            setDevRaw(proc, pinDev(O_OSC1, I_ENV), 4.0f);
            setDevRaw(proc, pinDev(O_OSC1, I_RM1), 4.0f);
            setDevRaw(proc, pinDev(O_OSC2, I_RM2), 4.0f);
            setDevRaw(proc, pinDev(O_OSC1, I_REV), 4.0f);
            setDevRaw(proc, pinDev(s.out, I_CH1), 4.0f);
            auto x = render(proc, 1.0,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
            double r = rms(x, 0.3, 0.9);
            char name[64];
            std::snprintf(name, sizeof(name), "output %s -> ch1 pin",
                          s.name);
            std::snprintf(buf, sizeof(buf), "rms=%.4f", r);
            audit(name, r > 0.003, buf);
        }
        setupClean(proc);
    }
    // --- FM pins: osc2 -> osc1 freq, joystick -> osc1 -------------
    {
        setupClean(proc);
        setDevRaw(proc, 18, 1.0f);
        setDevRaw(proc, 15, 0.62f); // osc2 faster
        auto x0 = render(proc, 1.0);
        setDevRaw(proc, pinDev(O_OSC2, I_OSC1), 4.0f);
        auto x1 = render(proc, 1.0);
        double diff = 0.0;
        for (size_t i = (size_t) (0.3 * kSr); i < (size_t) (0.9 * kSr); ++i)
            diff = std::max(diff, (double) std::abs(x0[i] - x1[i]));
        std::snprintf(buf, sizeof(buf), "max waveform diff=%.3f", diff);
        audit("pin osc2->osc1 FM", diff > 0.05, buf);
        setupClean(proc);
        setDevRaw(proc, 33, 1.0f); // joy H range x8
        setDevRaw(proc, 315, 1.0f);
        setDevRaw(proc, pinDev(O_H, I_OSC1), 4.0f);
        double f = measurePitch(render(proc, 1.0), 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "pitch=%.1f (shifted exp)", f);
        audit("pin joyH->osc1 + range knob",
              std::abs(f - 440.0) > 40.0, buf);
        setupClean(proc);
        setDevRaw(proc, 34, 1.0f);
        setDevRaw(proc, 316, 1.0f);
        setDevRaw(proc, pinDev(O_V, I_OSC1), 4.0f);
        f = measurePitch(render(proc, 1.0), 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "pitch=%.1f (shifted exp)", f);
        audit("pin joyV->osc1 + range knob",
              std::abs(f - 440.0) > 40.0, buf);
        setupClean(proc);
    }
    // --- Channels: level/pan/output filter/monitor/level pins -----
    {
        setupClean(proc);
        auto xl = renderStereo(proc, 1.0, {}, 0);
        auto xr = renderStereo(proc, 1.0, {}, 1);
        std::snprintf(buf, sizeof(buf), "rmsL=%.4f rmsR=%.4f",
                      rms(xl, 0.3, 0.9), rms(xr, 0.3, 0.9));
        audit("chan1 pan centre", rms(xl, 0.3, 0.9) > 0.01
              && std::abs(rms(xl, 0.3, 0.9) - rms(xr, 0.3, 0.9)) < 0.002,
              buf);
        setDevRaw(proc, 36, 0.0f); // pan left
        xl = renderStereo(proc, 1.0, {}, 0);
        xr = renderStereo(proc, 1.0, {}, 1);
        std::snprintf(buf, sizeof(buf), "rmsL=%.4f rmsR=%.5f",
                      rms(xl, 0.3, 0.9), rms(xr, 0.3, 0.9));
        audit("chan1 pan left", rms(xl, 0.3, 0.9) > 0.01
              && rms(xr, 0.3, 0.9) < 0.001, buf);
        setupClean(proc);
        setDevRaw(proc, 35, 0.0f); // chan1 level 0 (lvl pin none)
        double r0 = cleanRms();
        std::snprintf(buf, sizeof(buf), "rms=%.5f", r0);
        audit("chan1 level zero", r0 < 0.001, buf);
        // Ch1 Level pin: trapezoid DC adds to level.
        setDevRaw(proc, 13, 1.0f);
        setDevRaw(proc, 9, 0.0f);
        setDevRaw(proc, 10, 1.0f);
        setDevRaw(proc, pinDev(O_ADSR, I_CH1LVL), 4.0f);
        auto xlv = render(proc, 1.0,
                          {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "rms=%.4f", rms(xlv, 0.3, 0.9));
        audit("pin trapezoid->ch1 level", rms(xlv, 0.3, 0.9) > 0.003, buf);
        setupClean(proc);
        setDevRaw(proc, 31, 0.0f); // output filter 1 closed (tof)
        render(proc, 0.5);
        auto xf = render(proc, 0.5);
        double mean = 0.0;
        for (float v : xf) mean += v;
        mean /= (double) xf.size();
        double var = 0.0;
        for (float v : xf) var += (v - mean) * (v - mean);
        double ac = std::sqrt(var / (double) xf.size());
        std::snprintf(buf, sizeof(buf),
                      "ac=%.5f dc=%.3f (Bristol tof coeff 0 freezes)", ac, mean);
        audit("output filter 1 closed", ac < 0.001, buf);
        setupClean(proc);
        // Channel 2 path + pan/level/output filter 2.
        setDevRaw(proc, pinDev(O_OSC1, I_CH1), 0.0f);
        setDevRaw(proc, pinDev(O_OSC1, I_CH2), 4.0f);
        setDevRaw(proc, 37, 1.0f); // pan right
        xl = renderStereo(proc, 1.0, {}, 0);
        xr = renderStereo(proc, 1.0, {}, 1);
        std::snprintf(buf, sizeof(buf), "rmsL=%.5f rmsR=%.4f",
                      rms(xl, 0.3, 0.9), rms(xr, 0.3, 0.9));
        audit("chan2 pin + pan right", rms(xr, 0.3, 0.9) > 0.01
              && rms(xl, 0.3, 0.9) < 0.001, buf);
        setDevRaw(proc, 38, 0.0f);
        xr = renderStereo(proc, 1.0, {}, 1);
        std::snprintf(buf, sizeof(buf), "rmsR=%.5f", rms(xr, 0.3, 0.9));
        audit("chan2 level zero", rms(xr, 0.3, 0.9) < 0.001, buf);
        setDevRaw(proc, 38, 0.5f);
        setDevRaw(proc, 32, 0.0f);
        render(proc, 0.5);
        xr = renderStereo(proc, 1.0, {}, 1);
        std::snprintf(buf, sizeof(buf), "rmsR=%.5f", rms(xr, 0.3, 0.9));
        audit("output filter 2 closed", rms(xr, 0.3, 0.9) < 0.003, buf);
        setupClean(proc);
        // Monitor switch 1 = 2: meter pin -> left.
        setDevRaw(proc, pinDev(O_OSC1, I_CH1), 0.0f);
        setDevRaw(proc, pinDev(O_OSC1, I_METER), 4.0f);
        setDevRaw(proc, 317, 2.0f);
        xl = renderStereo(proc, 1.0, {}, 0);
        xr = renderStereo(proc, 1.0, {}, 1);
        std::snprintf(buf, sizeof(buf), "rmsL=%.4f rmsR=%.5f",
                      rms(xl, 0.3, 0.9), rms(xr, 0.3, 0.9));
        audit("monitor switch1=2 meter pin",
              rms(xl, 0.3, 0.9) > 0.005 && rms(xr, 0.3, 0.9) < 0.001, buf);
        setDevRaw(proc, 317, 1.0f); // mute
        xl = renderStereo(proc, 1.0, {}, 0);
        std::snprintf(buf, sizeof(buf), "rmsL=%.5f", rms(xl, 0.3, 0.9));
        audit("monitor switch1=1 mute", rms(xl, 0.3, 0.9) < 0.001, buf);
        setupClean(proc);
        // Monitor switch 2 = 2: ch2 -> envelope trigger.
        setDevRaw(proc, pinDev(O_OSC1, I_CH1), 0.0f);
        setDevRaw(proc, pinDev(O_OSC1, I_ENV), 4.0f);
        setDevRaw(proc, pinDev(O_VCA, I_CH1), 4.0f);
        setDevRaw(proc, 9, 0.0f);
        setDevRaw(proc, 10, 0.04f);
        setDevRaw(proc, 11, 0.01f);
        setDevRaw(proc, 12, 1.0f); // manual: only trigger fires
        setDevRaw(proc, 13, 1.0f);
        setDevRaw(proc, pinDev(O_ADSR, I_CH2), 4.0f);
        setDevRaw(proc, 318, 2.0f);
        auto xt = render(proc, 2.0,
                         {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "rms early=%.4f late=%.4f",
                      rms(xt, 0.0, 0.3), rms(xt, 1.2, 1.9));
        audit("monitor switch2=2 trigger feed",
              rms(xt, 0.0, 0.3) > 0.003, buf);
        setupClean(proc);
    }
    // --- Host audio input -> INPUT_1/2 ----------------------------
    {
        setupClean(proc);
        setDevRaw(proc, pinDev(O_OSC1, I_CH1), 0.0f);
        setDevRaw(proc, pinDev(O_IN1, I_CH1), 4.0f);
        setDevRaw(proc, 27, 0.0f); // input 1 gain 0
        auto x0 = renderStereo(proc, 1.0, {}, 0, 330.0);
        setDevRaw(proc, 27, 0.5f);
        auto x1 = renderStereo(proc, 1.0, {}, 0, 330.0);
        std::snprintf(buf, sizeof(buf), "rms gain0=%.5f gain.5=%.4f g330=%.4f",
                      rms(x0, 0.3, 0.9), rms(x1, 0.3, 0.9),
                      goertzel(x1, 330.0, 0.3, 0.9));
        audit("host input1 pin + gain",
              rms(x0, 0.3, 0.9) < 0.001 && rms(x1, 0.3, 0.9) > 0.005,
              buf);
        setDevRaw(proc, pinDev(O_IN1, I_CH1), 0.0f);
        setDevRaw(proc, pinDev(O_IN2, I_CH1), 4.0f);
        setDevRaw(proc, 28, 0.5f);
        auto x2 = renderStereo(proc, 1.0, {}, 0, 330.0);
        std::snprintf(buf, sizeof(buf), "rms=%.4f", rms(x2, 0.3, 0.9));
        audit("host input2 pin + gain", rms(x2, 0.3, 0.9) > 0.005, buf);
        setupClean(proc);
    }
    // --- MIDI: pitch, bend, fallback, pedal, panic ----------------
    {
        setupClean(proc);
        auto x = render(proc, 1.0,
                        {{0, juce::MidiMessage::noteOn(1, 57, 0.9f)}});
        double f = measurePitch(x, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "pitch=%.1f (220 exp)", f);
        audit("midi note pitch", std::abs(f - 220.0) < 10.0, buf);
        x = render(proc, 1.0,
                   {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                    {0, juce::MidiMessage::pitchWheel(1, 16383)}});
        f = measurePitch(x, 0.3, 0.9);
        std::snprintf(buf, sizeof(buf), "pitch=%.1f (~494 exp)", f);
        audit("pitch wheel +2st", f > 470.0 && f < 520.0, buf);
        render(proc, 0.2, {{0, juce::MidiMessage::pitchWheel(1, 8192)}});
        // Last-note priority + fallback.
        x = render(proc, 1.6,
                   {{0, juce::MidiMessage::noteOn(1, 57, 0.9f)},
                    {(int) (0.5 * kSr),
                     juce::MidiMessage::noteOn(1, 69, 0.9f)},
                    {(int) (1.0 * kSr),
                     juce::MidiMessage::noteOff(1, 69)}});
        double fMid = measurePitch(x, 0.6, 0.95);
        double fBack = measurePitch(x, 1.1, 1.55);
        std::snprintf(buf, sizeof(buf), "mid=%.1f back=%.1f", fMid, fBack);
        audit("last-note + fallback",
              std::abs(fMid - 440.0) < 15.0 && std::abs(fBack - 220.0) < 10.0,
              buf);
        // CC120 panic silences envelope path, then auto resumes.
        setupClean(proc);
        setDevRaw(proc, pinDev(O_OSC1, I_CH1), 0.0f);
        setDevRaw(proc, pinDev(O_OSC1, I_ENV), 4.0f);
        setDevRaw(proc, pinDev(O_VCA, I_CH1), 4.0f);
        setDevRaw(proc, 9, 0.0f);
        setDevRaw(proc, 10, 1.0f);
        setDevRaw(proc, 12, 1.0f);
        x = render(proc, 1.6,
                   {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                    {(int) (0.6 * kSr),
                     juce::MidiMessage::controllerEvent(1, 120, 0)}});
        std::snprintf(buf, sizeof(buf), "rms before=%.4f after=%.5f",
                      rms(x, 0.2, 0.55), rms(x, 0.8, 1.5));
        audit("CC120 panic", rms(x, 0.2, 0.55) > 0.01
              && rms(x, 0.8, 1.5) < 0.002, buf);
        setupClean(proc);
    }
    // --- Trigger button mouse --------------------------------------
    {
        setupClean(proc);
        setDevRaw(proc, pinDev(O_OSC1, I_CH1), 0.0f);
        setDevRaw(proc, pinDev(O_OSC1, I_ENV), 4.0f);
        setDevRaw(proc, pinDev(O_VCA, I_CH1), 4.0f);
        setDevRaw(proc, 9, 0.0f);
        setDevRaw(proc, 10, 0.2f);
        setDevRaw(proc, 11, 0.02f);
        setDevRaw(proc, 12, 1.0f);
        render(proc, 1.5); // envelope decays to silence (manual)
        double rSilent = cleanRms(0.0, 0.5);
        clickXY(657, 433); // trigger device 319 centre
        auto x = render(proc, 1.0);
        std::snprintf(buf, sizeof(buf), "rms silent=%.5f triggered=%.4f",
                      rSilent, rms(x, 0.05, 0.45));
        audit("mouse trigger button",
              rms(x, 0.05, 0.45) > 0.005, buf);
        clickXY(657, 433); // toggle back off (KEYOFF, env ignores)
        setupClean(proc);
    }
    // --- Memory: factory load, FRE, save/recall, persistence -------
    // Memory buttons: load (306,186) save (362,186) digits
    // 1-9 grid (306/334/362, 87/120/154), 0 (334,186),
    // up (260,154) down (260,186); centres x*0.7, y*0.5 + half.
    auto memClick = [](int relx, int rely) {
        clickXY((int) ((relx + 8) * 0.7), (int) ((rely + 10) * 0.5));
    };
    {
        // Load slot 1 by digit+load: params become aks1.mem.
        setupClean(proc);
        memClick(306, 87);  // digit 1 -> location 1 (STAT)
        memClick(306, 186); // load
        AksVoice::Params d;
        bool ok = std::abs(rawDev(proc, 0) - d.d[0]) < 0.01f
               && rawDev(proc, pinDev(O_VCA, I_CH2)) == 1.0f;
        std::snprintf(buf, sizeof(buf), "d0=%.3f pinVcaCh2=%.0f",
                      rawDev(proc, 0), rawDev(proc, pinDev(O_VCA, I_CH2)));
        audit("memory load slot1 (mouse)", ok, buf);
        auto x = render(proc, 1.0);
        std::snprintf(buf, sizeof(buf), "rms=%.4f", rms(x, 0.3, 0.9));
        audit("memory slot1 audible", rms(x, 0.3, 0.9) > 0.005, buf);
        // Slot 0: loads (aks0.mem) but has no output pin.
        memClick(334, 186); // digit 0
        memClick(306, 186); // load
        std::snprintf(buf, sizeof(buf), "d0=%.3f (0.779 exp)",
                      rawDev(proc, 0));
        audit("memory load slot0 (mouse)",
              std::abs(rawDev(proc, 0) - 0.7792f) < 0.01f, buf);
        // Slot 2 (short file, padded) and 999.
        memClick(334, 87);  // digit 2
        memClick(306, 186);
        std::snprintf(buf, sizeof(buf), "d0=%.3f (0.015 exp)",
                      rawDev(proc, 0));
        audit("memory load slot2 short file",
              std::abs(rawDev(proc, 0) - 0.0145f) < 0.01f, buf);
        memClick(362, 154); memClick(362, 154); memClick(362, 154);
        memClick(306, 186); // load 999
        std::snprintf(buf, sizeof(buf), "d4=%.3f (0.630 exp)",
                      rawDev(proc, 4));
        audit("memory load slot999 short file",
              std::abs(rawDev(proc, 4) - 0.6297f) < 0.01f, buf);
        // FRE: empty slot 55 load leaves params unchanged.
        const float before = rawDev(proc, 4);
        memClick(334, 120); memClick(334, 120); // 55
        memClick(306, 186);
        std::snprintf(buf, sizeof(buf), "d4 %.3f -> %.3f", before,
                      rawDev(proc, 4));
        audit("memory FRE empty slot",
              std::abs(rawDev(proc, 4) - before) < 0.001f, buf);
        // Save/recall slot 7.
        setupClean(proc);
        setPanelDev(proc, 0, 0.123f);
        memClick(306, 154); // digit 7
        memClick(362, 186); // save
        setPanelDev(proc, 0, 0.9f);
        memClick(306, 154); // digit 7 (location resets after save)
        memClick(306, 186); // load
        std::snprintf(buf, sizeof(buf), "d0=%.3f (0.123 exp)",
                      rawDev(proc, 0));
        audit("memory save/recall slot7",
              std::abs(rawDev(proc, 0) - 0.123f) < 0.01f, buf);
        // Persistence through host state.
        juce::MemoryBlock state;
        proc.getStateInformation(state);
        AksProcessor proc2;
        proc2.setPlayConfigDetails(2, 2, kSr, kBlock);
        proc2.prepareToPlay(kSr, kBlock);
        proc2.setStateInformation(state.getData(), (int) state.getSize());
        std::snprintf(buf, sizeof(buf), "d0=%.3f", rawDev(proc2, 0));
        audit("state persistence params",
              std::abs(rawDev(proc2, 0) - 0.123f) < 0.01f, buf);
        // Memory slots persisted: export and check slot 7.
        std::vector<float> slots((size_t) BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE);
        std::vector<unsigned char> occ((size_t) BJ_MEMORY_SLOTS);
        bjMemoryExport(slots.data(), occ.data());
        std::snprintf(buf, sizeof(buf), "slot7 occ=%d d0=%.3f slot1 occ=%d",
                      (int) occ[7], slots[(size_t) 7 * BJ_MEMORY_ACTIVE],
                      (int) occ[1]);
        audit("memory slots persisted",
              occ[7] && std::abs(slots[(size_t) 7 * BJ_MEMORY_ACTIVE]
                                 - 0.123f) < 0.01f && occ[1], buf);
        setupClean(proc);
    }
    std::printf("AUDIT SUMMARY %d/%d passed\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
