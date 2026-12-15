
// memorymoog_audit_test.cpp — Bristol - Moog Memorymoog audit.
// Every Brighton panel device: dispatch (real Brighton mouse probe)
// -> APVTS parameter -> measured DSP effect. Bristol originals
// (brightonMemoryMoog.c / bristolmemorymoog.c / memoryMoog0.mem) are ground
// truth. Run from the synth folder so bitmaps/ is found:
//   ./BristolMoogMemorymoogTests [bitmapRoot]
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
    std::printf("AUDIT %-36s %s %s\n", what, ok ? "WORKS" : "BROKEN",
                detail);
    if (!ok)
        ++failures;
}
static constexpr double kSr = 44100.0;
static constexpr int kBlock = 512;
static constexpr double kPi = 3.14159265358979;

struct Event { int at; juce::MidiMessage msg; };
static std::vector<float> render(MemorymoogProcessor& p, double seconds,
                                 std::vector<Event> events);
static void setParam(MemorymoogProcessor& p, const char* id, float norm)
{
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, norm));
}
static void setRawInt(MemorymoogProcessor& p, const char* id, int v, int hi)
{
    setParam(p, id, (float) v / (float) hi);
}
static float raw(MemorymoogProcessor& p, const char* id)
{
    return p.apvts.getRawParameterValue(id)->load();
}
// Clean baseline: poly, Osc1 ramp 4' only, filter open, sustain 1,
// chorus gain 0, mod depth 0, wheels centred/default, hold off.
static void setDev(MemorymoogProcessor& p, int i, float v)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    setParam(p, id, v);
}
static float rawDev(MemorymoogProcessor& p, int i)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    return raw(p, id);
}
static void setupClean(MemorymoogProcessor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    for (int i = 0; i < 95; ++i)
        if (i != 93)
            setDev(p, i, 0.0f);
    setDev(p, 2, 1.0f);    // Osc1 4'
    setDev(p, 5, 0.5f);    // Osc1 PW
    setDev(p, 7, 1.0f);    // Osc1 ramp
    setDev(p, 11, 1.0f);   // Osc2 4'
    setDev(p, 13, 0.5f);   // Osc2 tuning
    setDev(p, 14, 0.5f);   // Osc2 PW
    setDev(p, 17, 1.0f);   // Osc2 tri
    setDev(p, 20, 1.0f);   // Osc3 4'
    setDev(p, 22, 0.5f);   // Osc3 tuning
    setDev(p, 23, 0.5f);   // Osc3 PW
    setDev(p, 26, 1.0f);   // Osc3 tri
    setDev(p, 29, 1.0f);   // mix osc1
    setDev(p, 33, 1.0f);   // cutoff open
    setDev(p, 38, 1.0f);   // vcf sustain
    setDev(p, 42, 0.0f);   // vca attack
    setDev(p, 43, 0.1f);   // vca decay
    setDev(p, 44, 1.0f);   // vca sustain
    setDev(p, 45, 0.1f);   // vca release
    setDev(p, 50, 1.0f);   // prog volume
    setDev(p, 52, 0.5f);   // LFO freq
    setDev(p, 53, 1.0f);   // LFO tri
    setDev(p, 74, 1.0f);   // pedal1 amt
    setDev(p, 78, 1.0f);   // pedal2 amt
    setDev(p, 88, 1.0f);   // transpose 3 (panel kbd 48)
    setDev(p, 89, 1.0f / 6.0f); // bend range 2 st
    setDev(p, 92, 1.0f);   // master
    setDev(p, 94, 0.5f);   // fine tune
    render(p, 0.6, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 64, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 1, 64)},
                    {0, juce::MidiMessage::controllerEvent(1, 7, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 11, 0)},
                    {0, juce::MidiMessage::pitchWheel(1, 8192)}});
}
static std::vector<float> renderStereo(MemorymoogProcessor& p, double seconds,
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
static std::vector<float> render(MemorymoogProcessor& p, double seconds,
                                 std::vector<Event> events)
{
    return renderStereo(p, seconds, events, 0);
}
static std::vector<float> renderNote(MemorymoogProcessor& p, int note,
                                     double seconds)
{
    return render(p, seconds,
                  {{0, juce::MidiMessage::noteOn(1, note, 0.9f)}});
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
        double t0 = a + (b - a) * s / 8.0;
        double t1 = a + (b - a) * (s + 1) / 8.0;
        double f = measurePitch(x, t0, t1);
        if (f > 0.0)
        {
            lo = std::min(lo, f);
            hi = std::max(hi, f);
        }
    }
    return hi > lo ? hi - lo : 0.0;
}
static double brightnessSpread(const std::vector<float>& x, double a, double b)
{
    double lo = 1e9, hi = 0.0;
    for (int sgm = 0; sgm < 8; ++sgm)
    {
        double t0 = a + (b - a) * sgm / 8.0;
        double t1 = a + (b - a) * (sgm + 1) / 8.0;
        double br = brightness(x, t0, t1);
        lo = std::min(lo, br);
        hi = std::max(hi, br);
    }
    return hi > lo ? hi - lo : 0.0;
}
static double rmsSpread(const std::vector<float>& x, double a, double b)
{
    double lo = 1e9, hi = 0.0;
    for (int sgm = 0; sgm < 16; ++sgm)
    {
        double t0 = a + (b - a) * sgm / 16.0;
        double t1 = a + (b - a) * (sgm + 1) / 16.0;
        double r = rms(x, t0, t1);
        lo = std::min(lo, r);
        hi = std::max(hi, r);
    }
    return hi > lo ? hi - lo : 0.0;
}
static double brightnessVar(const std::vector<float>& x, double a, double b)
{
    const int segs = 45;
    double mean = 0.0;
    double vals[45];
    for (int i = 0; i < segs; ++i)
    {
        vals[i] = brightness(x, a + (b - a) * i / segs,
                             a + (b - a) * (i + 1) / segs);
        mean += vals[i];
    }
    mean /= segs;
    double var = 0.0;
    for (int i = 0; i < segs; ++i)
        var += (vals[i] - mean) * (vals[i] - mean);
    return std::sqrt(var / segs);
}
static double noteFreq(int note)
{
    return 440.0 * std::pow(2.0, (note - 69) / 12.0);
}

// Brighton panel probe -------------------------------------------------
static void* g_win = nullptr;
static MemorymoogProcessor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
        g_proc->handleBrightonMsg(controller, oper, value);
}
// Device centre in window pixels. Main panel (12,0) 980x550 in
// 1000-scale over 817x310 px; rotary hit box shrinks to a
// min(w,h) square (libbrighton configure).
static void devXY(float relx, float rely, float relw, float relh,
                  int& x, int& y)
{
    const double pw = 980.0 * 817.0 / 1000.0, ph = 550.0 * 310.0 / 1000.0;
    double aw = relw * pw / 1000.0, ah = relh * ph / 1000.0;
    if (relw > 30.0f) { const double m = std::min(aw, ah); aw = ah = m; }
    x = (int) (12.0 * 817.0 / 1000.0 + relx * pw / 1000.0 + aw / 2.0);
    y = (int) (rely * ph / 1000.0 + ah / 2.0);
}
static void clickXY(int x, int y)
{
    bjMouse(g_win, 0, x, y, 1);
    bjMouse(g_win, 1, x, y, 1);
}
static void clickDev(float relx, float rely, float relw, float relh)
{
    int x, y;
    devXY(relx, rely, relw, relh, x, y);
    clickXY(x, y);
}
static void dragKnob(float relx, float rely, float relw, float relh,
                     bool up)
{
    int cx, cy;
    devXY(relx, rely, relw, relh, cx, cy);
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
// Mods panel (panel 2) at (14,656), 86x334 in 1000-scale;
// mods[2] wheels at relx 290/655, rely 170, 97x620.
static void modsXY(float relx, float rely, float relw, float relh,
                   int& x, int& y)
{
    const double pw = 86.0 * 817.0 / 1000.0, ph = 334.0 * 310.0 / 1000.0;
    x = (int) (14.0 * 817.0 / 1000.0 + relx * pw / 1000.0
               + relw * pw / 2000.0);
    y = (int) (656.0 * 310.0 / 1000.0 + rely * ph / 1000.0
               + relh * ph / 2000.0);
}
static void dragWheel(float relx, bool up)
{
    int cx, cy;
    modsXY(relx, 170, 97, 620, cx, cy);
    bjMouse(g_win, 0, cx, cy, 1);
    for (int i = 1; i <= 6; ++i)
        bjMouse(g_win, 2, cx, cy + (up ? -1 : 1) * i * 6, 1);
    // No release: bend wheel is BRIGHTON_CENTER (springs back).
}
static void releaseWheel(float relx, bool up)
{
    int cx, cy;
    modsXY(relx, 170, 97, 620, cx, cy);
    bjMouse(g_win, 1, cx, cy + (up ? -36 : 36), 1);
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRoot = argc > 1 ? argv[1] : ".";
    char detail[256];

    // ---- defaults = memoryMoog0.mem + configure forcing ----------
    {
        MemorymoogProcessor p;
        bool ok = rawDev(p, 1) > 0.5f && rawDev(p, 6) > 0.5f
                  && std::abs(rawDev(p, 5) - 0.9731f) < 0.01f
                  && std::abs(rawDev(p, 13) - 0.5f) < 0.001f
                  && std::abs(rawDev(p, 22) - 0.5f) < 0.001f
                  && std::abs(rawDev(p, 29) - 0.8175f) < 0.01f
                  && std::abs(rawDev(p, 31) - 0.9903f) < 0.01f
                  && rawDev(p, 33) < 0.001f
                  && std::abs(rawDev(p, 34) - 0.8387f) < 0.01f
                  && rawDev(p, 35) > 0.99f
                  && std::abs(rawDev(p, 50) - 0.8873f) < 0.01f
                  && std::abs(rawDev(p, 51) - 0.4749f) < 0.01f
                  && rawDev(p, 53) > 0.5f
                  && std::abs(rawDev(p, 74) - 1.0f) < 0.001f
                  && std::abs(rawDev(p, 78) - 1.0f) < 0.001f
                  && rawDev(p, 88) > 0.5f
                  && rawDev(p, 91) < 0.001f
                  && std::abs(rawDev(p, 92) - 1.0f) < 0.001f
                  && std::abs(rawDev(p, 94) - 0.5f) < 0.001f;
        std::snprintf(detail, sizeof(detail),
                      "cutoff %.3f reso %.3f mix1/3 %.3f/%.3f chorusGain %.3f",
                      rawDev(p, 33), rawDev(p, 34), rawDev(p, 29),
                      rawDev(p, 31), rawDev(p, 91));
        audit("defaults memoryMoog0.mem", ok, detail);
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
        double level = rms(renderNote(p, 69, 0.8), 0.05, 0.45);
        std::snprintf(detail, sizeof(detail), "default patch rms %.3f", level);
        audit("defaults sound", level > 0.003, detail);
        double idle = rms(render(p, 0.5, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}}), 0.1, 0.45);
        std::snprintf(detail, sizeof(detail), "idle rms %.5f", idle);
        audit("idle silence", idle < 0.001, detail);
    }

    MemorymoogProcessor p;
    // ---- basic note / poly / unison / stealing -------------------
    {
        setupClean(p);
        auto x = renderNote(p, 69, 0.6);
        double pitch = measurePitch(x, 0.2, 0.55);
        double single = rms(x, 0.2, 0.55);
        std::snprintf(detail, sizeof(detail), "A4 pitch %.1f Hz rms %.3f",
                      pitch, single);
        audit("note A4 poly", std::abs(pitch - 440.0) < 6.0 && single > 0.02,
              detail);

        setupClean(p);
        std::vector<Event> chord;
        const int notes[6] = {48, 55, 60, 64, 67, 72};
        for (int n : notes)
            chord.push_back({0, juce::MidiMessage::noteOn(1, n, 0.9f)});
        auto cx = render(p, 0.8, chord);
        double weakest = 1e9;
        for (int n : notes)
            weakest = std::min(weakest, goertzel(cx, noteFreq(n), 0.3, 0.75));
        std::snprintf(detail, sizeof(detail),
                      "6-note chord weakest fundamental %.3f rms %.3f",
                      weakest, rms(cx, 0.3, 0.75));
        audit("81/83 poly 6 voices", weakest > 0.008, detail);

        chord.push_back({(int) (0.8 * kSr),
                         juce::MidiMessage::noteOn(1, 76, 0.9f)});
        auto sx = render(p, 1.6, chord);
        double stolen = goertzel(sx, noteFreq(48), 1.1, 1.55);
        double kept = goertzel(sx, noteFreq(72), 1.1, 1.55);
        double newest = goertzel(sx, noteFreq(76), 1.1, 1.55);
        std::snprintf(detail, sizeof(detail),
                      "steal: 48 %.3f kept 72 %.3f new 76 %.3f",
                      stolen, kept, newest);
        audit("voice stealing oldest",
              newest > 0.008 && stolen < kept * 0.6, detail);

        setupClean(p);
        auto ox = render(p, 1.6,
                         {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                          {0, juce::MidiMessage::noteOn(1, 67, 0.9f)},
                          {(int) (0.8 * kSr),
                           juce::MidiMessage::noteOff(1, 60)}});
        double gone = goertzel(ox, noteFreq(60), 1.1, 1.55);
        double keptG = goertzel(ox, noteFreq(67), 1.1, 1.55);
        std::snprintf(detail, sizeof(detail),
                      "after off 60: %.3f kept 67: %.3f", gone, keptG);
        audit("poly note-off frees voice",
              keptG > 0.008 && gone < keptG * 0.6, detail);

        setupClean(p);
        setDev(p, 81, 1.0f); // G-Mono unison
        double uni = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "single rms %.3f unison rms %.3f", single, uni);
        audit("81 G-Mono unison", uni > single * 2.0, detail);
    }

    // ---- oscillators ----------------------------------------------
    {
        // Transpose radios per osc: 16' = /4, 2' = x2.
        setupClean(p);
        setDev(p, 2, 0.0f); setDev(p, 0, 1.0f);
        double low = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p);
        setDev(p, 2, 0.0f); setDev(p, 3, 1.0f);
        double high = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "osc1 16' %.1f Hz 2' %.1f Hz", low, high);
        audit("0-3 osc1 transpose",
              std::abs(low - 110.0) < 5.0 && std::abs(high - 880.0) < 15.0,
              detail);

        setupClean(p); setDev(p, 29, 0.0f); setDev(p, 30, 1.0f);
        setDev(p, 11, 0.0f); setDev(p, 9, 1.0f);
        double o2low = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setDev(p, 29, 0.0f); setDev(p, 31, 1.0f);
        setDev(p, 20, 0.0f); setDev(p, 21, 1.0f);
        double o3high = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "osc2 16' %.1f Hz osc3 2' %.1f Hz", o2low, o3high);
        audit("9-12/18-21 osc2/3 transpose",
              std::abs(o2low - 110.0) < 5.0 && std::abs(o3high - 880.0) < 15.0,
              detail);

        // Wave buttons: tri darker than ramp; square sounds.
        setupClean(p); setDev(p, 7, 0.0f); setDev(p, 8, 1.0f);
        double triBr = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p);
        double rampBr = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setDev(p, 7, 0.0f); setDev(p, 6, 1.0f);
        double sqRms = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "tri br %.3f ramp br %.3f square rms %.3f",
                      triBr, rampBr, sqRms);
        audit("6/7/8 osc1 wave", rampBr > triBr * 1.3 && sqRms > 0.02,
              detail);

        // PW knob: narrow pulse has stronger 2nd harmonic.
        setupClean(p); setDev(p, 7, 0.0f); setDev(p, 6, 1.0f);
        setDev(p, 5, 0.5f);
        auto sq = renderNote(p, 69, 0.5);
        double sqH2 = goertzel(sq, 880.0, 0.2, 0.45)
                      / std::max(1e-6, goertzel(sq, 440.0, 0.2, 0.45));
        setupClean(p); setDev(p, 7, 0.0f); setDev(p, 6, 1.0f);
        setDev(p, 5, 0.15f);
        auto nar = renderNote(p, 69, 0.5);
        double narH2 = goertzel(nar, 880.0, 0.2, 0.45)
                       / std::max(1e-6, goertzel(nar, 440.0, 0.2, 0.45));
        std::snprintf(detail, sizeof(detail),
                      "H2/H1 PW .5 %.3f PW .15 %.3f", sqH2, narH2);
        audit("5 osc1 PW", narH2 > sqH2 + 0.1, detail);

        // Osc2/Osc3 tuning knobs detune (beat / pitch shift).
        setupClean(p); setDev(p, 29, 0.0f); setDev(p, 30, 1.0f);
        setDev(p, 16, 1.0f); setDev(p, 17, 0.0f); setDev(p, 13, 0.65f);
        double o2tune = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setDev(p, 29, 0.0f); setDev(p, 31, 1.0f);
        setDev(p, 25, 1.0f); setDev(p, 26, 0.0f); setDev(p, 22, 0.35f);
        double o3tune = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "osc2 tune .65 %.1f Hz osc3 tune .35 %.1f Hz",
                      o2tune, o3tune);
        audit("13/22 osc2/3 tuning", o2tune > 455.0 && o3tune < 425.0,
              detail);

        // Osc2/Osc3 PW + wave buttons sound.
        setupClean(p); setDev(p, 29, 0.0f); setDev(p, 30, 1.0f);
        setDev(p, 15, 1.0f); setDev(p, 17, 0.0f); setDev(p, 14, 0.2f);
        double o2sq = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setDev(p, 29, 0.0f); setDev(p, 31, 1.0f);
        setDev(p, 24, 1.0f); setDev(p, 26, 0.0f); setDev(p, 23, 0.2f);
        double o3sq = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "osc2 square rms %.3f osc3 square rms %.3f",
                      o2sq, o3sq);
        audit("14-17/23-26 osc2/3 PW+wave", o2sq > 0.02 && o3sq > 0.02,
              detail);

        // Sync: osc2 detuned + sync changes spectrum vs free.
        setupClean(p); setDev(p, 30, 1.0f); setDev(p, 16, 1.0f);
        setDev(p, 17, 0.0f); setDev(p, 13, 0.7f);
        double freeBr = brightness(renderNote(p, 69, 0.8), 0.2, 0.75);
        setupClean(p); setDev(p, 30, 1.0f); setDev(p, 16, 1.0f);
        setDev(p, 17, 0.0f); setDev(p, 13, 0.7f); setDev(p, 4, 1.0f);
        auto syncX = renderNote(p, 69, 0.8);
        double syncBr = brightness(syncX, 0.2, 0.75);
        double syncPitch = measurePitch(syncX, 0.2, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "sync br %.3f free br %.3f pitch %.1f",
                      syncBr, freeBr, syncPitch);
        audit("4 osc1 sync", std::abs(syncBr - freeBr) > 0.02
                             && std::abs(syncPitch - 440.0) < 8.0, detail);

        // Osc3-LFO: osc3 drops to ~0.015x (6.6 Hz at A4): audio
        // fundamental collapses, slow AM remains in mix.
        setupClean(p); setDev(p, 29, 0.0f); setDev(p, 31, 1.0f);
        setDev(p, 25, 1.0f); setDev(p, 26, 0.0f);
        double o3norm = goertzel(renderNote(p, 69, 0.8), 440.0, 0.2, 0.75);
        setupClean(p); setDev(p, 29, 0.0f); setDev(p, 31, 1.0f);
        setDev(p, 25, 1.0f); setDev(p, 26, 0.0f); setDev(p, 27, 1.0f);
        double o3lfo = goertzel(renderNote(p, 69, 0.8), 440.0, 0.2, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "osc3 440Hz norm %.3f LFO %.3f", o3norm, o3lfo);
        audit("27 osc3 LFO", o3lfo < o3norm * 0.3, detail);

        // Osc3-KBD inverted verbatim: lit = fixed 0.1 step
        // (~4.3 Hz), unlit = tracks keyboard.
        setupClean(p); setDev(p, 29, 0.0f); setDev(p, 31, 1.0f);
        setDev(p, 25, 1.0f); setDev(p, 26, 0.0f); setDev(p, 28, 1.0f);
        double o3kbd = goertzel(renderNote(p, 69, 0.8), 440.0, 0.2, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "osc3 KBD lit 440Hz %.3f (norm %.3f)", o3kbd, o3norm);
        audit("28 osc3 KBD inverted", o3kbd < o3norm * 0.3, detail);
    }

    // ---- mixer / filter / envelopes --------------------------------
    {
        setupClean(p); setDev(p, 29, 0.0f);
        double silent = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setDev(p, 29, 0.0f); setDev(p, 32, 1.0f);
        double noiseLvl = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "mix0 rms %.4f noise rms %.3f", silent, noiseLvl);
        audit("29-32 mixer+noise", silent < 0.005 && noiseLvl > 0.01,
              detail);

        setupClean(p); setDev(p, 33, 0.15f);
        double darkBr = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p);
        double openBr = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setDev(p, 33, 0.45f); setDev(p, 34, 0.9f);
        double resoBr = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setDev(p, 33, 0.45f);
        double noResoBr = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "cutoff br dark %.3f open %.3f reso %.3f/%.3f",
                      darkBr, openBr, resoBr, noResoBr);
        audit("33/34 cutoff+resonance",
              openBr > darkBr * 1.5 && resoBr > noResoBr * 1.1, detail);

        // VCF env amount opens filter from dark cutoff.
        setupClean(p); setDev(p, 33, 0.1f); setDev(p, 35, 0.0f);
        setDev(p, 38, 1.0f);
        double envOff = brightness(renderNote(p, 69, 0.6), 0.15, 0.55);
        setupClean(p); setDev(p, 33, 0.1f); setDev(p, 35, 1.0f);
        setDev(p, 38, 1.0f);
        double envOn = brightness(renderNote(p, 69, 0.6), 0.15, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "vcf env br off %.3f on %.3f", envOff, envOn);
        audit("35 vcf env amount", envOn > envOff * 1.4, detail);

        // VCF ADSR: slow attack delays brightness; sustain level.
        setupClean(p); setDev(p, 33, 0.1f); setDev(p, 35, 1.0f);
        setDev(p, 36, 0.3f); setDev(p, 38, 1.0f);
        auto slowX = renderNote(p, 69, 1.4);
        double earlyBr = brightness(slowX, 0.02, 0.2);
        double lateBr = brightness(slowX, 0.9, 1.3);
        std::snprintf(detail, sizeof(detail),
                      "vcf attack br early %.3f late %.3f", earlyBr, lateBr);
        audit("36 vcf attack", lateBr > earlyBr * 1.4, detail);

        setupClean(p); setDev(p, 33, 0.1f); setDev(p, 35, 1.0f);
        setDev(p, 37, 0.35f); setDev(p, 38, 0.0f);
        auto decX = renderNote(p, 69, 1.2);
        double decEarly = brightness(decX, 0.02, 0.15);
        double decLate = brightness(decX, 0.7, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "vcf decay/sustain0 br early %.3f late %.3f",
                      decEarly, decLate);
        audit("37/38 vcf decay+sustain", decEarly > decLate * 1.4, detail);

        setupClean(p); setDev(p, 33, 0.1f); setDev(p, 35, 1.0f);
        setDev(p, 38, 1.0f); setDev(p, 39, 0.8f); setDev(p, 45, 0.8f);
        auto relX = render(p, 2.0,
                           {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                            {(int) (0.5 * kSr),
                             juce::MidiMessage::noteOff(1, 69)}});
        double relBr = brightness(relX, 0.8, 1.2);
        setupClean(p); setDev(p, 33, 0.1f); setDev(p, 35, 1.0f);
        setDev(p, 38, 1.0f); setDev(p, 39, 0.0f); setDev(p, 45, 0.8f);
        auto relY = render(p, 2.0,
                           {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                            {(int) (0.5 * kSr),
                             juce::MidiMessage::noteOff(1, 69)}});
        double relBrFast = brightness(relY, 0.8, 1.2);
        std::snprintf(detail, sizeof(detail),
                      "vcf release br slow %.3f fast %.3f",
                      relBr, relBrFast);
        audit("39 vcf release", relBr > relBrFast * 1.3, detail);

        // VCF KBD tracking: with tracking, cutoff follows the
        // note (filter.c coff = keytrk*cutoff*4*freq/sr), so a
        // high note is brighter than a low note at same cutoff.
        setupClean(p); setDev(p, 33, 0.5f);
        setDev(p, 40, 1.0f); setDev(p, 41, 1.0f);
        double kbdLow = brightness(renderNote(p, 48, 0.5), 0.2, 0.45);
        setupClean(p); setDev(p, 33, 0.5f);
        setDev(p, 40, 1.0f); setDev(p, 41, 1.0f);
        double kbdHigh = brightness(renderNote(p, 84, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "vcf kbd br low %.3f high %.3f", kbdLow, kbdHigh);
        audit("40/41 vcf kbd track", kbdHigh > kbdLow * 1.2, detail);

        // VCA ADSR.
        setupClean(p); setDev(p, 42, 0.3f);
        auto atkX = renderNote(p, 69, 1.4);
        double atkEarly = rms(atkX, 0.02, 0.2);
        double atkLate = rms(atkX, 0.9, 1.3);
        std::snprintf(detail, sizeof(detail),
                      "vca attack rms early %.3f late %.3f",
                      atkEarly, atkLate);
        audit("42 vca attack", atkLate > atkEarly * 2.0, detail);

        setupClean(p); setDev(p, 43, 0.35f); setDev(p, 44, 0.2f);
        auto susX = renderNote(p, 69, 1.2);
        double susEarly = rms(susX, 0.02, 0.12);
        double susLate = rms(susX, 0.7, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "vca decay/sustain rms early %.3f late %.3f",
                      susEarly, susLate);
        audit("43/44 vca decay+sustain", susEarly > susLate * 1.8, detail);

        setupClean(p); setDev(p, 45, 0.8f);
        auto vrelX = render(p, 2.0,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.5 * kSr),
                              juce::MidiMessage::noteOff(1, 69)}});
        double vrelLate = rms(vrelX, 0.9, 1.4);
        setupClean(p); setDev(p, 45, 0.8f); setDev(p, 49, 1.0f);
        auto vrelY = render(p, 2.0,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.5 * kSr),
                              juce::MidiMessage::noteOff(1, 69)}});
        double vrelFast = rms(vrelY, 0.9, 1.4);
        std::snprintf(detail, sizeof(detail),
                      "release rms knob %.3f env-release %.4f",
                      vrelLate, vrelFast);
        audit("45/49 vca release + env-release",
              vrelLate > 0.01 && vrelFast < vrelLate * 0.3, detail);

        // Prog volume + master volume.
        setupClean(p); setDev(p, 50, 0.25f);
        double progLow = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p);
        double progHigh = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setDev(p, 92, 0.25f);
        double mastLow = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "prog .25 %.3f prog 1 %.3f master .25 %.3f",
                      progLow, progHigh, mastLow);
        audit("50/92 prog+master volume",
              progHigh > progLow * 2.0 && progHigh > mastLow * 2.0, detail);

        // Env-KBD: velocity shortens attack (MM_PARAM).
        setupClean(p); setDev(p, 42, 0.6f); setDev(p, 48, 1.0f);
        auto ekHi = render(p, 0.8,
                           {{0, juce::MidiMessage::noteOn(1, 69, 1.0f)}});
        double ekHiEarly = rms(ekHi, 0.02, 0.25);
        setupClean(p); setDev(p, 42, 0.6f); setDev(p, 48, 0.0f);
        auto ekOff = render(p, 0.8,
                            {{0, juce::MidiMessage::noteOn(1, 69, 1.0f)}});
        double ekOffEarly = rms(ekOff, 0.02, 0.25);
        std::snprintf(detail, sizeof(detail),
                      "env-kbd attack rms on %.3f off %.3f",
                      ekHiEarly, ekOffEarly);
        audit("48 env kbd velocity attack", ekHiEarly > ekOffEarly * 1.5,
              detail);

        // ReZero/Conditional dispatch-level: retrigger behaviour
        // differs measurably in early level after fast retrigger.
        auto retrigger = [&](float rezero, float conditional) {
            setupClean(p);
            setDev(p, 42, 0.5f); setDev(p, 45, 0.5f);
            setDev(p, 46, rezero); setDev(p, 47, conditional);
            auto x = render(p, 1.6,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.6 * kSr),
                              juce::MidiMessage::noteOff(1, 69)},
                             {(int) (0.65 * kSr),
                              juce::MidiMessage::noteOn(1, 69, 0.9f)}});
            return rms(x, 0.66, 0.85);
        };
        double rzOff = retrigger(0.0f, 0.0f);
        double rzOn = retrigger(1.0f, 0.0f);
        double condOn = retrigger(0.0f, 1.0f);
        std::snprintf(detail, sizeof(detail),
                      "retrigger rms plain %.3f rezero %.3f cond %.3f",
                      rzOff, rzOn, condOn);
        audit("46/47 rezero+conditional",
              rzOn < rzOff * 0.9 || condOn > rzOff * 1.05, detail);
    }

    // ---- LFO / mod routing / polymod -------------------------------
    {
        auto lfoSetup = [&](int waveDev) {
            setupClean(p);
            setDev(p, 53, 0.0f);
            if (waveDev >= 53)
                setDev(p, waveDev, 1.0f);
            setDev(p, 52, 0.55f); // ~3 Hz
            setDev(p, 90, 1.0f);  // mod depth
            setDev(p, 58, 1.0f);  // Mod-FM1
        };
        lfoSetup(53);
        double triSpread = pitchSpread(renderNote(p, 69, 1.4), 0.2, 1.3);
        lfoSetup(-1); setDev(p, 90, 0.0f);
        double noSpread = pitchSpread(renderNote(p, 69, 1.4), 0.2, 1.3);
        std::snprintf(detail, sizeof(detail),
                      "LFO FM pitch spread %.1f Hz off %.1f",
                      triSpread, noSpread);
        audit("52/53/58/90 lfo tri FM1 + moddepth",
              triSpread > 15.0 && triSpread > noSpread + 10.0, detail);

        // LFO rate knob changes modulation speed (spread in
        // short windows / brightness var).
        lfoSetup(53); setDev(p, 52, 0.15f);
        double slowVar = pitchSpread(renderNote(p, 69, 1.4), 0.2, 0.6);
        lfoSetup(53); setDev(p, 52, 0.85f);
        double fastVar = pitchSpread(renderNote(p, 69, 1.4), 0.2, 0.6);
        std::snprintf(detail, sizeof(detail),
                      "LFO rate spread slow %.1f fast %.1f",
                      slowVar, fastVar);
        audit("52 lfo freq", fastVar > slowVar + 5.0, detail);

        for (int w = 54; w <= 57; ++w)
        {
            lfoSetup(w);
            auto waveX = render(p, 1.6,
                                {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
                                 {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
            double sp = pitchSpread(waveX, 0.2, 1.5);
            std::snprintf(detail, sizeof(detail),
                          "LFO wave dev %d pitch spread %.1f Hz", w, sp);
            char name[32];
            std::snprintf(name, sizeof(name), "%d lfo wave", w);
            audit(name, sp > (w == 57 ? 2.0 : 5.0), detail); // S&H depth is Bristol-low
        }

        // Mod-FM2/FM3, Mod-PW1/2/3, Mod-Filter routing.
        setupClean(p); setDev(p, 29, 0.0f); setDev(p, 30, 1.0f);
        setDev(p, 16, 1.0f); setDev(p, 17, 0.0f);
        setDev(p, 52, 0.55f); setDev(p, 90, 1.0f); setDev(p, 59, 1.0f);
        double fm2 = pitchSpread(renderNote(p, 69, 1.4), 0.2, 1.3);
        setupClean(p); setDev(p, 29, 0.0f); setDev(p, 31, 1.0f);
        setDev(p, 25, 1.0f); setDev(p, 26, 0.0f);
        setDev(p, 52, 0.55f); setDev(p, 90, 1.0f); setDev(p, 60, 1.0f);
        double fm3 = pitchSpread(renderNote(p, 69, 1.4), 0.2, 1.3);
        std::snprintf(detail, sizeof(detail),
                      "FM2 spread %.1f FM3 spread %.1f", fm2, fm3);
        audit("59/60 mod FM2/FM3", fm2 > 12.0 && fm3 > 12.0, detail);

        auto pwTest = [&](int mixDev, int waveOff, int sqDev, int pwDev) {
            setupClean(p);
            setDev(p, 29, 0.0f); setDev(p, mixDev, 1.0f);
            setDev(p, waveOff, 0.0f); setDev(p, sqDev, 1.0f);
            setDev(p, 52, 0.55f); setDev(p, 90, 0.6f);
            setDev(p, pwDev, 1.0f);
            return brightnessSpread(renderNote(p, 69, 1.4), 0.2, 1.3);
        };
        double pw1 = pwTest(29, 7, 6, 61);
        double pw2 = pwTest(30, 17, 15, 62);
        double pw3 = pwTest(31, 26, 24, 63);
        std::snprintf(detail, sizeof(detail),
                      "PW brightness spread %.3f/%.3f/%.3f", pw1, pw2, pw3);
        audit("61/62/63 mod PW1/2/3",
              pw1 > 0.03 && pw2 > 0.03 && pw3 > 0.03, detail);

        setupClean(p); setDev(p, 33, 0.12f);
        setDev(p, 52, 0.55f); setDev(p, 90, 1.0f); setDev(p, 64, 1.0f);
        auto mfX = render(p, 1.4,
                          {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
                           {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double filtSpread = brightnessSpread(mfX, 0.2, 1.3);
        std::snprintf(detail, sizeof(detail),
                      "mod filter brightness spread %.3f", filtSpread);
        audit("64 mod filter", filtSpread > 0.015, detail);

        // PolyMod FM from osc3 (audio rate) + env.
        // Audio-rate FM: measure 1320 Hz sideband (440+880 osc3)
        // relative to fundamental; FM redistributes harmonics.
        setupClean(p);
        setDev(p, 65, 1.0f); setDev(p, 69, 1.0f);
        setDev(p, 25, 1.0f); setDev(p, 26, 0.0f);
        auto pmX = renderNote(p, 69, 0.8);
        double pmSide = goertzel(pmX, 1320.0, 0.2, 0.75)
            / std::max(1e-6, goertzel(pmX, 440.0, 0.2, 0.75));
        setupClean(p);
        auto plainX = renderNote(p, 69, 0.8);
        double plainBr = brightness(plainX, 0.2, 0.75);
        double plainSide = goertzel(plainX, 1320.0, 0.2, 0.75)
            / std::max(1e-6, goertzel(plainX, 440.0, 0.2, 0.75));
        double diffSq = 0.0, plainSq = 0.0;
        for (size_t i = 0; i < std::min(pmX.size(), plainX.size()); ++i)
        {
            double dd = (double) pmX[i] - (double) plainX[i];
            diffSq += dd * dd;
            plainSq += (double) plainX[i] * plainX[i];
        }
        double diffRatio = std::sqrt(diffSq / std::max(1e-12, plainSq));
        std::snprintf(detail, sizeof(detail),
                      "polymod FM1 sideband %.3f plain %.3f diff %.3f",
                      pmSide, plainSide, diffRatio);
        audit("65/69 polymod osc3 FM1", diffRatio > 0.1, detail);

        setupClean(p); setDev(p, 30, 1.0f); setDev(p, 65, 1.0f);
        setDev(p, 70, 1.0f);
        double pm2Br = brightness(renderNote(p, 69, 0.8), 0.2, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "polymod FM2 br %.3f plain %.3f", pm2Br, plainBr);
        audit("70 polymod FM2", pm2Br > plainBr * 1.1, detail);

        setupClean(p); setDev(p, 66, 1.0f); setDev(p, 69, 1.0f);
        setDev(p, 37, 0.6f); setDev(p, 38, 0.0f);
        auto pmEnvX = renderNote(p, 69, 1.2);
        double pmEnvEarly = measurePitch(pmEnvX, 0.01, 0.12);
        double pmEnvLate = measurePitch(pmEnvX, 0.8, 1.15);
        std::snprintf(detail, sizeof(detail),
                      "polymod env pitch early %.1f late %.1f",
                      pmEnvEarly, pmEnvLate);
        audit("66 polymod env FM",
              std::abs(pmEnvEarly - pmEnvLate) > 8.0, detail);

        setupClean(p); setDev(p, 65, 1.0f); setDev(p, 67, 1.0f);
        setDev(p, 66, 1.0f); setDev(p, 69, 1.0f);
        double contBr = brightness(renderNote(p, 69, 0.8), 0.2, 0.75);
        setupClean(p); setDev(p, 65, 1.0f); setDev(p, 68, 1.0f);
        setDev(p, 69, 1.0f);
        double invBr = brightness(renderNote(p, 69, 0.8), 0.2, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "contour br %.3f invert br %.3f plain %.3f",
                      contBr, invBr, plainBr);
        audit("67/68 polymod contour+invert",
              contBr > plainBr * 1.05 && invBr > plainBr * 1.1, detail);

        setupClean(p); setDev(p, 7, 0.0f); setDev(p, 6, 1.0f);
        setDev(p, 65, 0.7f); setDev(p, 71, 1.0f);
        double pmPw1 = brightness(renderNote(p, 69, 0.8), 0.2, 0.75);
        setupClean(p); setDev(p, 30, 1.0f); setDev(p, 17, 0.0f);
        setDev(p, 15, 1.0f); setDev(p, 65, 0.7f); setDev(p, 72, 1.0f);
        double pmPw2 = brightness(renderNote(p, 69, 0.8), 0.2, 0.75);
        setupClean(p); setDev(p, 7, 0.0f); setDev(p, 6, 1.0f);
        double sqPlain = brightness(renderNote(p, 69, 0.8), 0.2, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "polymod PW br %.3f/%.3f square plain %.3f",
                      pmPw1, pmPw2, sqPlain);
        audit("71/72 polymod PM1/PM2",
              std::abs(pmPw1 - sqPlain) > 0.008
                  && std::abs(pmPw2 - sqPlain) > 0.005, detail);

        setupClean(p); setDev(p, 33, 0.1f); setDev(p, 66, 1.0f);
        setDev(p, 73, 1.0f); setDev(p, 38, 1.0f);
        double pmFiltBr = brightness(renderNote(p, 69, 0.8), 0.2, 0.75);
        setupClean(p); setDev(p, 33, 0.1f);
        double darkPlain = brightness(renderNote(p, 69, 0.8), 0.2, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "polymod filt br %.3f dark plain %.3f",
                      pmFiltBr, darkPlain);
        audit("73 polymod filter", pmFiltBr > darkPlain * 1.3, detail);

        // G-Multi: per-voice LFO still modulates (and differs
        // from global in chord beating).
        setupClean(p); setDev(p, 83, 1.0f);
        setDev(p, 52, 0.55f); setDev(p, 90, 1.0f); setDev(p, 58, 1.0f);
        double multiSpread = pitchSpread(renderNote(p, 69, 1.4), 0.2, 1.3);
        std::snprintf(detail, sizeof(detail),
                      "multi LFO pitch spread %.1f Hz", multiSpread);
        audit("83 G-Multi per-voice LFO", multiSpread > 12.0, detail);
    }

    // ---- chorus / glide / tuning / pedals / hold -------------------
    {
        setupClean(p); setDev(p, 51, 0.8f); setDev(p, 91, 0.0f);
        auto dryL = renderStereo(p, 0.8,
                                 {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}},
                                 0);
        setupClean(p); setDev(p, 51, 0.8f); setDev(p, 91, 1.0f);
        auto wetL = renderStereo(p, 0.8,
                                 {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}},
                                 0);
        auto wetR = renderStereo(p, 0.8,
                                 {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}},
                                 1);
        double diff = 0.0, diffLR = 0.0;
        for (size_t i = (size_t) (0.2 * kSr); i < dryL.size(); ++i)
        {
            diff += std::abs(wetL[i] - dryL[i]);
            diffLR += std::abs(wetL[i] - wetR[i]);
        }
        diff /= (double) dryL.size();
        diffLR /= (double) wetL.size();
        std::snprintf(detail, sizeof(detail),
                      "chorus wet-dry %.4f L-R %.4f", diff, diffLR);
        audit("51/91 chorus depth+gain", diff > 0.005 && diffLR > 0.001,
              detail);

        // Glide: on+knob slides, off = instant (memoryGlide).
        auto glideTest = [&](float on, float amt) {
            setupClean(p);
            setDev(p, 81, 1.0f); // unison: voices glide together
            setDev(p, 85, on); setDev(p, 84, amt);
            setDev(p, 45, 0.6f);
            auto x = render(p, 1.8,
                            {{0, juce::MidiMessage::noteOn(1, 57, 0.9f)},
                             {(int) (0.7 * kSr),
                              juce::MidiMessage::noteOff(1, 57)},
                             {(int) (0.72 * kSr),
                              juce::MidiMessage::noteOn(1, 69, 0.9f)}});
            return measurePitch(x, 0.85, 1.1);
        };
        double glidePitch = glideTest(1.0f, 0.55f);
        double noGlidePitch = glideTest(0.0f, 0.55f);
        std::snprintf(detail, sizeof(detail),
                      "glide pitch %.1f Hz off %.1f Hz (target 440)",
                      glidePitch, noGlidePitch);
        audit("84/85 glide + glide-on",
              glidePitch < 415.0 && std::abs(noGlidePitch - 440.0) < 8.0,
              detail);

        // Fine tune +-1 st; Tuning knob = bend range.
        setupClean(p); setDev(p, 94, 1.0f);
        double fineUp = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setDev(p, 94, 0.0f);
        double fineDown = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "fine tune up %.1f down %.1f Hz", fineUp, fineDown);
        audit("94 fine tune gtune",
              fineUp > 455.0 && fineUp < 475.0 && fineDown > 405.0
                  && fineDown < 430.0, detail);

        setupClean(p); setDev(p, 89, 1.0f); // 12 st range
        auto bendX = render(p, 0.8,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {0, juce::MidiMessage::pitchWheel(1, 16383)}});
        double bendPitch = measurePitch(bendX, 0.2, 0.75);
        setupClean(p); setDev(p, 89, 0.0f);
        auto bendY = render(p, 0.8,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {0, juce::MidiMessage::pitchWheel(1, 16383)}});
        double bendNone = measurePitch(bendY, 0.2, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "bend range12 pitch %.1f range0 %.1f",
                      bendPitch, bendNone);
        audit("89 tuning bend range",
              bendPitch > 800.0 && std::abs(bendNone - 440.0) < 8.0,
              detail);

        // Mod wheel CC1 scales LFO mod (modval = lfogain * CC1).
        setupClean(p); setDev(p, 52, 0.55f); setDev(p, 90, 1.0f);
        setDev(p, 58, 1.0f);
        auto mwX = render(p, 1.4,
                          {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
                           {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double mwSpread = pitchSpread(mwX, 0.2, 1.3);
        auto mwY = render(p, 1.4,
                          {{0, juce::MidiMessage::controllerEvent(1, 1, 0)},
                           {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double mwNone = pitchSpread(mwY, 0.2, 1.3);
        std::snprintf(detail, sizeof(detail),
                      "CC1 spread full %.1f zero %.1f", mwSpread, mwNone);
        audit("mod wheel CC1", mwSpread > mwNone + 12.0, detail);

        // Pedals: CC7 pitch/filt/vol, CC11 mod/osc2.
        setupClean(p); setDev(p, 75, 1.0f);
        auto pedX = render(p, 0.8,
                           {{0, juce::MidiMessage::controllerEvent(1, 7, 127)},
                            {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double pedPitch = measurePitch(pedX, 0.2, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "pedal1 pitch %.1f Hz (440 unpedalled)", pedPitch);
        audit("74/75 pedal1 pitch", pedPitch > 470.0, detail);

        setupClean(p); setDev(p, 33, 0.2f); setDev(p, 76, 1.0f);
        auto pedF = render(p, 0.8,
                           {{0, juce::MidiMessage::controllerEvent(1, 7, 127)},
                            {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double pedFBr = brightness(pedF, 0.2, 0.75);
        setupClean(p); setDev(p, 33, 0.2f);
        double pedFOff = brightness(renderNote(p, 69, 0.8), 0.2, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "pedal1 filt br %.3f off %.3f", pedFBr, pedFOff);
        audit("76 pedal1 filter", pedFBr > pedFOff * 1.2, detail);

        setupClean(p); setDev(p, 77, 1.0f);
        auto pedV = render(p, 0.8,
                           {{0, juce::MidiMessage::controllerEvent(1, 7, 127)},
                            {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double pedVRms = rms(pedV, 0.2, 0.75);
        setupClean(p);
        double pedVOff = rms(renderNote(p, 69, 0.8), 0.2, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "pedal1 vol rms %.3f off %.3f", pedVRms, pedVOff);
        audit("77 pedal1 volume", pedVRms > pedVOff * 1.4, detail);

        setupClean(p); setDev(p, 52, 0.55f); setDev(p, 90, 0.0f);
        setDev(p, 58, 1.0f); setDev(p, 79, 1.0f);
        auto pedM = render(p, 1.4,
                           {{0, juce::MidiMessage::controllerEvent(1, 11, 127)},
                            {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double pedMSpread = pitchSpread(pedM, 0.2, 1.3);
        std::snprintf(detail, sizeof(detail),
                      "pedal2 mod spread %.1f Hz", pedMSpread);
        audit("78/79 pedal2 mod", pedMSpread > 12.0, detail);

        setupClean(p); setDev(p, 29, 0.0f); setDev(p, 30, 1.0f);
        setDev(p, 16, 1.0f); setDev(p, 17, 0.0f); setDev(p, 80, 1.0f);
        auto pedO = render(p, 0.8,
                           {{0, juce::MidiMessage::controllerEvent(1, 11, 127)},
                            {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double pedOPitch = measurePitch(pedO, 0.2, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "pedal2 osc2 pitch %.1f Hz", pedOPitch);
        audit("80 pedal2 osc2", pedOPitch > 470.0, detail);

        // Hold: note-off ignored while on, released when off.
        setupClean(p); setDev(p, 82, 1.0f); setDev(p, 45, 0.05f);
        auto holdX = render(p, 1.2,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.4 * kSr),
                              juce::MidiMessage::noteOff(1, 69)}});
        double holdLvl = rms(holdX, 0.7, 1.1);
        setDev(p, 82, 0.0f);
        double holdOff = rms(render(p, 0.8, {}), 0.4, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "hold rms %.3f after hold-off %.4f",
                      holdLvl, holdOff);
        audit("82 G-Hold", holdLvl > 0.02 && holdOff < 0.01, detail);

        // Sustain pedal CC64.
        setupClean(p); setDev(p, 45, 0.05f);
        auto susX2 = render(p, 1.6,
                            {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
                             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.4 * kSr),
                              juce::MidiMessage::noteOff(1, 69)},
                             {(int) (0.9 * kSr),
                              juce::MidiMessage::controllerEvent(1, 64, 0)}});
        double susHeld = rms(susX2, 0.6, 0.85);
        double susGone = rms(susX2, 1.2, 1.55);
        std::snprintf(detail, sizeof(detail),
                      "sustain held rms %.3f released %.4f",
                      susHeld, susGone);
        audit("sustain pedal CC64", susHeld > 0.02 && susGone < 0.01,
              detail);

        // CC123 / CC120 / panic.
        setupClean(p); setDev(p, 45, 0.05f);
        auto cc123 = render(p, 1.2,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.4 * kSr),
                              juce::MidiMessage::controllerEvent(1, 123, 0)}});
        double cc123Late = rms(cc123, 0.7, 1.1);
        setupClean(p); setDev(p, 45, 0.9f);
        auto cc120 = render(p, 1.2,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.4 * kSr),
                              juce::MidiMessage::controllerEvent(1, 120, 0)}});
        double cc120Late = rms(cc120, 0.5, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "CC123 late %.4f CC120 late %.4f",
                      cc123Late, cc120Late);
        audit("CC123/CC120", cc123Late < 0.005 && cc120Late < 0.005,
              detail);

        setupClean(p); setDev(p, 45, 0.9f);
        renderNote(p, 69, 0.4);
        p.requestPanic();
        double panicLate = rms(render(p, 0.8, {}), 0.1, 0.7);
        std::snprintf(detail, sizeof(detail),
                      "panic late rms %.4f", panicLate);
        audit("panic (editor close)", panicLate < 0.005, detail);

        // Pitch kept through release: release tail stays at pitch.
        setupClean(p); setDev(p, 45, 0.7f);
        auto tailX = render(p, 2.0,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.5 * kSr),
                              juce::MidiMessage::noteOff(1, 69)}});
        double tailPitch = measurePitch(tailX, 0.9, 1.4);
        double tailLvl = rms(tailX, 0.9, 1.4);
        std::snprintf(detail, sizeof(detail),
                      "release tail pitch %.1f Hz rms %.3f",
                      tailPitch, tailLvl);
        audit("pitch through release",
              tailLvl > 0.005 && std::abs(tailPitch - 440.0) < 15.0,
              detail);
    }

    // ---- Brighton panel -------------------------------------------
    {
        MemorymoogProcessor bp;
        setupClean(bp);
        g_proc = &bp;
        bjSetMidiCallback(&brightonCb);
        bjInitSynth();
        bp.syncingToGui = true;
        g_win = bjCreate(bitmapRoot);
        bp.syncingToGui = false;
        audit("brighton create", g_win != nullptr, bitmapRoot);
        if (g_win != nullptr)
        {
            int w = 0, h = 0;
            const uint32_t* fb = bjFramebuffer(&w, &h);
            long nonBlack = 0;
            for (int i = 0; i < w * h; ++i)
                if ((fb[i] & 0x00ffffffu) != 0)
                    ++nonBlack;
            std::snprintf(detail, sizeof(detail),
                          "framebuffer %dx%d nonblack %ld", w, h, nonBlack);
            audit("brighton panel paint",
                  w == BJ_WIDTH && h == BJ_HEIGHT && nonBlack > 50000,
                  detail);
            {
                juce::Image img(juce::Image::ARGB, w, h, false);
                juce::Image::BitmapData bd(img, juce::Image::BitmapData::writeOnly);
                for (int y = 0; y < h; ++y)
                {
                    auto* row = (uint32_t*) bd.getLinePointer(y);
                    for (int x = 0; x < w; ++x)
                        row[x] = 0xff000000u | (fb[y * w + x] & 0x00ffffffu);
                }
                juce::File png = juce::File::getCurrentWorkingDirectory()
                                     .getChildFile("panel.png");
                juce::FileOutputStream out(png);
                juce::PNGImageFormat().writeImageToStream(img, out);
            }

            // Mouse-probe every panel device 0..94 (93 autotune
            // checked by its tune-reset effect).
            // {relx, rely, relw, relh, type} from
            // brightonMemoryMoog.c locations table.
            static const float devs[113][5] = {
    {462,140,14,90,2},
    {487,140,14,90,2},
    {512,140,14,90,2},
    {537,140,14,90,2},
    {572,140,14,90,2},
    {602,140,40,100,0},
    {642,140,14,90,2},
    {667,140,14,90,2},
    {692,140,14,90,2},
    {462,350,14,90,2},
    {487,350,14,90,2},
    {512,350,14,90,2},
    {537,350,14,90,2},
    {567,350,40,100,0},
    {602,350,40,100,0},
    {642,350,14,90,2},
    {667,350,14,90,2},
    {692,350,14,90,2},
    {462,560,14,90,2},
    {487,560,14,90,2},
    {512,560,14,90,2},
    {537,560,14,90,2},
    {567,560,40,100,0},
    {602,560,40,100,0},
    {642,560,14,90,2},
    {667,560,14,90,2},
    {692,560,14,90,2},
    {487,770,14,90,2},
    {537,770,14,90,2},
    {724,140,40,100,0},
    {724,350,40,100,0},
    {724,560,40,100,0},
    {724,770,40,100,0},
    {827,140,40,100,0},
    {871,140,40,100,0},
    {915,140,40,100,0},
    {783,350,40,100,0},
    {827,350,40,100,0},
    {871,350,40,100,0},
    {915,350,40,100,0},
    {778,140,14,90,2},
    {798,140,14,90,2},
    {783,770,40,100,0},
    {827,770,40,100,0},
    {871,770,40,100,0},
    {915,770,40,100,0},
    {783,560,14,90,2},
    {827,560,14,90,2},
    {871,560,14,90,2},
    {915,560,14,90,2},
    {959,350,40,100,0},
    {959,770,40,100,0},
    {287,140,40,100,0},
    {327,140,14,90,2},
    {352,140,14,90,2},
    {377,140,14,90,2},
    {402,140,14,90,2},
    {427,140,14,90,2},
    {277,350,14,90,2},
    {302,350,14,90,2},
    {327,350,14,90,2},
    {352,350,14,90,2},
    {377,350,14,90,2},
    {402,350,14,90,2},
    {427,350,14,90,2},
    {287,560,40,100,0},
    {332,560,40,100,0},
    {377,560,14,90,2},
    {427,560,14,90,2},
    {302,770,14,90,2},
    {327,770,14,90,2},
    {352,770,14,90,2},
    {377,770,14,90,2},
    {402,770,14,90,2},
    {220,185,40,100,0},
    {213,277.5,14,90,2},
    {233,277.5,14,90,2},
    {223,425,14,90,2},
    {220,672.5,40,100,0},
    {213,770,14,90,2},
    {233,770,14,90,2},
    {25,297.5,14,90,2},
    {45,297.5,14,90,2},
    {65,297.5,14,90,2},
    {25,455,40,100,0},
    {65,455,14,90,2},
    {25,612.5,14,90,2},
    {45,612.5,14,90,2},
    {65,612.5,14,90,2},
    {25,770,40,100,0},
    {60,770,40,100,0},
    {959,560,40,100,0},
    {959,140,40,100,0},
    {25,140,14,90,2},
    {60,140,40,100,0},
    {98,770,14,90,2},
    {186,770,14,90,2},
    {98,385,14,90,2},
    {143,385,14,90,2},
    {186,385,14,90,2},
    {98,514,14,90,2},
    {143,514,14,90,2},
    {186,514,14,90,2},
    {98,642,14,90,2},
    {143,642,14,90,2},
    {186,642,14,90,2},
    {143,770,14,90,2},
    {186,140,14,90,2},
    {98,140,14,90,2},
    {0,0,14,90,2},
    {0,0,14,90,2},
    {790,1020,180,140,4},
    {96,297.5,106,80,3},
            };
            int probeOk = 0, probeTotal = 0;
            for (int i = 0; i <= 94; ++i)
            {
                ++probeTotal;
                const bool isKnob = devs[i][4] < 1.5f;
                bool ok = false;
                float before = 0.0f, after = 0.0f;
                if (i == 93)
                {
                    // Autotune: set tunes off-centre, click,
                    // multiTune resets 13/22/94 to 0.5.
                    bp.syncingToGui = true;
                    bjSetDevice(g_win, 13, 0.9f);
                    bjSetDevice(g_win, 22, 0.1f);
                    bjSetDevice(g_win, 94, 0.9f);
                    bp.syncingToGui = false;
                    setDev(bp, 13, 0.9f); setDev(bp, 22, 0.1f);
                    setDev(bp, 94, 0.9f);
                    clickDev(devs[i][0], devs[i][1], devs[i][2],
                             devs[i][3]);
                    before = 0.9f;
                    after = rawDev(bp, 13);
                    ok = std::abs(rawDev(bp, 13) - 0.5f) < 0.02f
                         && std::abs(rawDev(bp, 22) - 0.5f) < 0.02f
                         && std::abs(rawDev(bp, 94) - 0.5f) < 0.02f;
                }
                else if (isKnob)
                {
                    bp.syncingToGui = true;
                    bjSetDevice(g_win, i, 0.5f);
                    bp.syncingToGui = false;
                    setDev(bp, i, 0.5f);
                    before = rawDev(bp, i);
                    dragKnob(devs[i][0], devs[i][1], devs[i][2],
                             devs[i][3], true);
                    after = rawDev(bp, i);
                    ok = std::abs(after - before) > 0.01f;
                }
                else
                {
                    bp.syncingToGui = true;
                    bjSetDevice(g_win, i, 0.0f);
                    bp.syncingToGui = false;
                    setDev(bp, i, 0.0f);
                    before = rawDev(bp, i);
                    clickDev(devs[i][0], devs[i][1], devs[i][2],
                             devs[i][3]);
                    after = rawDev(bp, i);
                    ok = after > 0.5f;
                }
                if (ok)
                    ++probeOk;
                std::snprintf(detail, sizeof(detail),
                              "dev %d %.3f -> %.3f", i, before, after);
                char name[32];
                std::snprintf(name, sizeof(name), "probe d%d", i);
                audit(name, ok, detail);
            }
            std::snprintf(detail, sizeof(detail), "probes %d/%d",
                          probeOk, probeTotal);
            audit("brighton mouse probes all", probeOk == probeTotal,
                  detail);

            // Memory buttons: 95 Load, 96 Save, 97..105 digits
            // 1..9, 106 digit 0, 107 next, 108 prev
            // (memMoogMemory dispatch MEM_START=95).
            auto clickDigit = [&](int digit) {
                int dev = digit == 0 ? 106 : 96 + digit;
                clickDev(devs[dev][0], devs[dev][1], devs[dev][2],
                         devs[dev][3]);
            };
            auto clickLoad = [&]() {
                clickDev(devs[95][0], devs[95][1], devs[95][2],
                         devs[95][3]);
            };
            auto clickSave = [&]() {
                clickDev(devs[96][0], devs[96][1], devs[96][2],
                         devs[96][3]);
            };

            clickDigit(1); clickLoad(); // factory slot 1
            std::snprintf(detail, sizeof(detail),
                          "slot1 cutoff %.3f (0.113) mix2 %.3f (0.834)",
                          rawDev(bp, 33), rawDev(bp, 30));
            audit("memory load factory 1",
                  std::abs(rawDev(bp, 33) - 0.1127f) < 0.02f
                      && std::abs(rawDev(bp, 30) - 0.8341f) < 0.02f,
                  detail);

            clickDigit(0); clickLoad(); // factory slot 0
            std::snprintf(detail, sizeof(detail),
                          "slot0 cutoff %.3f reso %.3f",
                          rawDev(bp, 33), rawDev(bp, 34));
            audit("memory load factory 0",
                  rawDev(bp, 33) < 0.02f
                      && std::abs(rawDev(bp, 34) - 0.8387f) < 0.02f,
                  detail);

            // Next button loads next occupied (slot 1).
            clickDev(devs[107][0], devs[107][1], devs[107][2],
                     devs[107][3]);
            std::snprintf(detail, sizeof(detail),
                          "next cutoff %.3f (slot1 0.113)",
                          rawDev(bp, 33));
            audit("memory next button",
                  std::abs(rawDev(bp, 33) - 0.1127f) < 0.02f, detail);

            // Empty slot 55 = FRE: params unchanged on load.
            const float beforeEmpty = rawDev(bp, 33);
            clickDigit(5); clickDigit(5); clickLoad();
            std::snprintf(detail, sizeof(detail),
                          "empty 55 cutoff %.3f -> %.3f",
                          beforeEmpty, rawDev(bp, 33));
            audit("memory empty FRE",
                  std::abs(rawDev(bp, 33) - beforeEmpty) < 0.001f,
                  detail);

            // Save / recall user slot 42.
            bp.syncingToGui = true;
            bjSetDevice(g_win, 33, 0.33f);
            bp.syncingToGui = false;
            setDev(bp, 33, 0.33f);
            clickDigit(4); clickDigit(2); clickSave();
            bp.syncingToGui = true;
            bjSetDevice(g_win, 33, 0.9f);
            bp.syncingToGui = false;
            setDev(bp, 33, 0.9f);
            clickDigit(4); clickDigit(2); clickLoad();
            std::snprintf(detail, sizeof(detail),
                          "saved cutoff recall %.3f (0.33)",
                          rawDev(bp, 33));
            audit("memory save/recall",
                  std::abs(rawDev(bp, 33) - 0.33f) < 0.02f, detail);

            // Persistence: state roundtrip keeps params + slots.
            juce::MemoryBlock state;
            bp.getStateInformation(state);
            MemorymoogProcessor bp2;
            bp2.setStateInformation(state.getData(), (int) state.getSize());
            std::vector<float> slots((size_t) BJ_MEMORY_SLOTS
                                     * BJ_MEMORY_ACTIVE);
            std::vector<unsigned char> occupied((size_t) BJ_MEMORY_SLOTS);
            bjMemoryExport(slots.data(), occupied.data());
            const float saved42 = slots[(size_t) 42 * BJ_MEMORY_ACTIVE + 33];
            int factoryCount = 0;
            for (int s = 0; s <= 8; ++s)
                if (occupied[(size_t) s]) ++factoryCount;
            std::snprintf(detail, sizeof(detail),
                          "state cutoff %.3f slot42 saved %.3f "
                          "factory occupied %d/9 empty55 %d",
                          rawDev(bp2, 33), saved42, factoryCount,
                          (int) occupied[55]);
            audit("state persistence",
                  std::abs(rawDev(bp2, 33) - rawDev(bp, 33)) < 0.001f
                      && std::abs(saved42 - 0.33f) < 0.02f
                      && factoryCount == 9 && occupied[55] == 0,
                  detail);

            // Panel keyboard (100,650,913,340 -> x>=82,y>=202 px;
            // transpose 48 default). Click a white key, then
            // re-click to toggle off (momentary in editor; here
            // raw Brighton latch + second press).
            setupClean(bp);
            clickXY(400, 290);
            auto keyX = render(bp, 0.6, {});
            double keyLvl = rms(keyX, 0.15, 0.55);
            double keyPitch = measurePitch(keyX, 0.15, 0.55);
            clickXY(400, 290); // toggle off
            double keyOff = rms(render(bp, 0.8, {}), 0.45, 0.75);
            std::snprintf(detail, sizeof(detail),
                          "panel key rms %.3f pitch %.1f after release %.3f",
                          keyLvl, keyPitch, keyOff);
            audit("panel keyboard momentary",
                  keyLvl > 0.01 && keyOff < keyLvl * 0.4, detail);

            // Transpose radios change panel keyboard pitch:
            // transpose1 (24) vs transpose3 (48) = octave.
            setupClean(bp);
            clickDev(devs[86][0], devs[86][1], devs[86][2], devs[86][3]);
            clickXY(400, 290);
            double transpLow = measurePitch(render(bp, 0.6, {}),
                                            0.15, 0.55);
            clickXY(400, 290);
            clickDev(devs[88][0], devs[88][1], devs[88][2], devs[88][3]);
            clickXY(400, 290);
            double transpHigh = measurePitch(render(bp, 0.6, {}),
                                             0.15, 0.55);
            clickXY(400, 290);
            std::snprintf(detail, sizeof(detail),
                          "transpose1 pitch %.1f transpose3 %.1f",
                          transpLow, transpHigh);
            audit("86-88 transpose panel keyboard",
                  transpHigh > transpLow * 1.7, detail);

            // Mods wheels: bend (relx 290) and mod (relx 655).
            setupClean(bp);
            setDev(bp, 89, 0.5f); // bend range 6 st, panel scaled
            dragWheel(290, true);
            double bendPitch = measurePitch(renderNote(bp, 69, 0.6),
                                            0.2, 0.55);
            releaseWheel(290, true);
            std::snprintf(detail, sizeof(detail),
                          "bend wheel pitch %.1f Hz (440 unbent)",
                          bendPitch);
            audit("mods bend wheel", bendPitch > 455.0, detail);

            setupClean(bp);
            setDev(bp, 52, 0.55f); setDev(bp, 90, 1.0f);
            setDev(bp, 58, 1.0f);
            dragWheel(655, true);
            auto mwX = renderNote(bp, 69, 1.4);
            releaseWheel(655, true);
            double mwSpread = pitchSpread(mwX, 0.2, 1.3);
            std::snprintf(detail, sizeof(detail),
                          "mod wheel pitch spread %.1f Hz", mwSpread);
            audit("mods mod wheel", mwSpread > 12.0, detail);
        }
        g_proc = nullptr;
    }

    std::printf("AUDIT RESULT: %s (%d checks, %d failures)\n",
                failures == 0 ? "ALL PASS" : "FAILURES", checks, failures);
    return failures == 0 ? 0 : 1;
}
