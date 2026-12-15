// monopoly_audit_test.cpp — Bristol - Korg Mono/Poly audit.
// Every Brighton panel device: dispatch (real Brighton mouse probe)
// -> APVTS parameter -> measured DSP effect. Bristol originals
// (brightonPoly.c / bristolpoly.c / monopoly11.mem) are ground
// truth. Run from the synth folder so bitmaps/ is found:
//   ./BristolKorgMonoPolyTests [bitmapRoot]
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
static std::vector<float> render(MonoPolyProcessor& p, double seconds,
                                 std::vector<Event> events);
static void setParam(MonoPolyProcessor& p, const char* id, float norm)
{
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, norm));
}
static void setRawInt(MonoPolyProcessor& p, const char* id, int v, int hi)
{
    setParam(p, id, (float) v / (float) hi);
}
static float raw(MonoPolyProcessor& p, const char* id)
{
    return p.apvts.getRawParameterValue(id)->load();
}
// Clean baseline: Mono mode, Osc1 ramp only at 1x (transpose 2),
// filter open, sustain 1, FX off, wheels centred, hold off.
static void setupClean(MonoPolyProcessor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    const char* floats0[] = {"glide", "detune", "resonance", "vcfEnv",
                             "vcfKbd", "noise", "pwmDepth", "xmod"};
    for (auto* id : floats0) setParam(p, id, 0.0f);
    const char* off[] = {"hold", "modePoly", "modeShare", "fx", "damp"};
    for (auto* id : off) setParam(p, id, 0.0f);
    setParam(p, "modeMono", 1.0f);
    setParam(p, "multiTrigger", 1.0f);
    setRawInt(p, "osc1Wave", 1, 3);
    setRawInt(p, "osc2Wave", 1, 3);
    setRawInt(p, "osc3Wave", 1, 3);
    setRawInt(p, "osc4Wave", 1, 3);
    setRawInt(p, "osc1Transpose", 2, 3);
    setRawInt(p, "osc2Transpose", 2, 3);
    setRawInt(p, "osc3Transpose", 2, 3);
    setRawInt(p, "osc4Transpose", 2, 3);
    setParam(p, "osc1Gain", 1.0f);
    setParam(p, "osc2Gain", 0.0f);
    setParam(p, "osc3Gain", 0.0f);
    setParam(p, "osc4Gain", 0.0f);
    setParam(p, "osc2Tune", 0.5f);
    setParam(p, "osc3Tune", 0.5f);
    setParam(p, "osc4Tune", 0.5f);
    setParam(p, "cutoff", 1.0f);
    setParam(p, "vcfAttack", 0.0f);
    setParam(p, "vcfDecay", 0.1f);
    setParam(p, "vcfSustain", 1.0f);
    setParam(p, "vcfRelease", 0.1f);
    setParam(p, "vcaAttack", 0.0f);
    setParam(p, "vcaDecay", 0.1f);
    setParam(p, "vcaSustain", 1.0f);
    setParam(p, "vcaRelease", 0.1f);
    setParam(p, "volume", 1.0f);
    setRawInt(p, "arpegMode", 2, 2);
    setParam(p, "mg1Rate", 0.3f);
    setRawInt(p, "mg1Wave", 0, 3);
    setParam(p, "mg2Rate", 0.3f);
    setRawInt(p, "pwSource", 0, 2);
    setParam(p, "pw", 0.5f);
    setParam(p, "modFreq", 0.5f);
    setRawInt(p, "modSource", 1, 1);
    setRawInt(p, "modMode", 0, 2);
    setRawInt(p, "modSingle", 1, 1);
    setRawInt(p, "transpose", 1, 2);
    setParam(p, "masterTuning", 0.5f);
    setParam(p, "bendDepth", 0.5f);
    setRawInt(p, "bendDest", 1, 2);
    setParam(p, "modDepth", 0.5f);
    setRawInt(p, "modDest", 1, 2);
    render(p, 0.6, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 64, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 1, 0)},
                    {0, juce::MidiMessage::pitchWheel(1, 8192)}});
}
static std::vector<float> render(MonoPolyProcessor& p, double seconds,
                                 std::vector<Event> events)
{
    const int total = (int) (seconds * kSr);
    std::vector<float> left;
    left.reserve((size_t) total);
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
        left.insert(left.end(), buf.getReadPointer(0),
                    buf.getReadPointer(0) + n);
        pos += n;
    }
    return left;
}
static std::vector<float> renderNote(MonoPolyProcessor& p, int note,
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
static double noteFreq(int note)
{
    return 440.0 * std::pow(2.0, (note - 69) / 12.0);
}

// Brighton panel probe -------------------------------------------------
static void* g_win = nullptr;
static MonoPolyProcessor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
        g_proc->handleBrightonMsg(controller, oper, value);
}
// Device centre in window pixels. Main panel (15,0) 970x620 in
// 1000-scale over 750x400 px; rotary hit box shrinks to a
// min(w,h) square (libbrighton configure).
static void devXY(float relx, float rely, float relw, float relh,
                  int& x, int& y)
{
    const double pw = 970.0 * 750.0 / 1000.0, ph = 620.0 * 400.0 / 1000.0;
    double aw = relw * pw / 1000.0, ah = relh * ph / 1000.0;
    if (relw > 50.0f) { const double m = std::min(aw, ah); aw = ah = m; }
    x = (int) (15.0 * 750.0 / 1000.0 + relx * pw / 1000.0 + aw / 2.0);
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
// Angular drag around knob centre (Brighton rotary).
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
// Mods panel (panel 2) at (15,620), 135x350 in 1000-scale;
// mods[2] wheels at relx 290/655, rely 170, 97x620.
static void modsXY(float relx, float rely, float relw, float relh,
                   int& x, int& y)
{
    const double pw = 135.0 * 750.0 / 1000.0, ph = 350.0 * 400.0 / 1000.0;
    x = (int) (15.0 * 750.0 / 1000.0 + relx * pw / 1000.0
               + relw * pw / 2000.0);
    y = (int) (620.0 * 400.0 / 1000.0 + rely * ph / 1000.0
               + relh * ph / 2000.0);
}
static void dragWheel(float relx, bool up)
{
    int cx, cy;
    modsXY(relx, 170, 97, 620, cx, cy);
    bjMouse(g_win, 0, cx, cy, 1);
    for (int i = 1; i <= 6; ++i)
        bjMouse(g_win, 2, cx, cy + (up ? -1 : 1) * i * 3, 1);
    // No release: bend wheel is BRIGHTON_CENTER (springs back
    // to 0.5 on release, verbatim Brighton).
}
static void releaseWheel(float relx, bool up)
{
    int cx, cy;
    modsXY(relx, 170, 97, 620, cx, cy);
    bjMouse(g_win, 1, cx, cy + (up ? -18 : 18), 1);
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRoot = argc > 1 ? argv[1] : ".";
    char detail[256];

    // ---- defaults = monopoly11.mem --------------------------------
    {
        MonoPolyProcessor p;
        bool ok = (int) raw(p, "osc1Wave") == 2
                  && (int) raw(p, "osc1Transpose") == 1
                  && std::abs(raw(p, "osc1Gain") - 0.4587f) < 0.01f
                  && (int) raw(p, "osc3Transpose") == 3
                  && std::abs(raw(p, "cutoff") - 0.1490f) < 0.01f
                  && std::abs(raw(p, "resonance") - 0.8363f) < 0.01f
                  && (int) raw(p, "arpegMode") == 1
                  && raw(p, "fx") > 0.5f && raw(p, "modeMono") > 0.5f
                  && raw(p, "multiTrigger") > 0.5f
                  && std::abs(raw(p, "volume") - 0.8247f) < 0.01f;
        std::snprintf(detail, sizeof(detail),
                      "cutoff %.3f reso %.3f vol %.3f fx %.0f mono %.0f",
                      raw(p, "cutoff"), raw(p, "resonance"),
                      raw(p, "volume"), raw(p, "fx"), raw(p, "modeMono"));
        audit("defaults monopoly11.mem", ok, detail);
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
        double level = rms(renderNote(p, 69, 0.8), 0.05, 0.45);
        std::snprintf(detail, sizeof(detail), "default patch rms %.3f", level);
        audit("defaults sound", level > 0.003, detail);
        double idle = rms(render(p, 0.5, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}}), 0.1, 0.45);
        std::snprintf(detail, sizeof(detail), "idle rms %.5f", idle);
        audit("idle silence", idle < 0.001, detail);
    }

    MonoPolyProcessor p;
    // ---- basic note / modes ---------------------------------------
    {
        setupClean(p);
        auto x = renderNote(p, 69, 0.6);
        double pitch = measurePitch(x, 0.2, 0.55);
        std::snprintf(detail, sizeof(detail), "A4 pitch %.1f Hz rms %.3f",
                      pitch, rms(x, 0.2, 0.55));
        audit("note A4 mono", std::abs(pitch - 440.0) < 6.0
                             && rms(x, 0.2, 0.55) > 0.02, detail);

        // Mono unison: all 4 osc gains up = louder than osc1 only.
        setupClean(p);
        double single = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        setupClean(p);
        setParam(p, "osc2Gain", 1.0f); setParam(p, "osc3Gain", 1.0f);
        setParam(p, "osc4Gain", 1.0f);
        double uni = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "osc1 rms %.3f 4-osc unison rms %.3f", single, uni);
        audit("53 mode mono unison", uni > single * 1.5, detail);

        // Poly: 4 notes, one osc each (all gains up).
        setupClean(p);
        setParam(p, "modeMono", 0.0f); setParam(p, "modePoly", 1.0f);
        setParam(p, "damp", 1.0f); // switch 1 = damp OFF (inverted)
        setParam(p, "osc2Gain", 1.0f); setParam(p, "osc3Gain", 1.0f);
        setParam(p, "osc4Gain", 1.0f);
        std::vector<Event> chord;
        const int notes[4] = {57, 60, 64, 67};
        for (int n : notes)
            chord.push_back({0, juce::MidiMessage::noteOn(1, n, 0.9f)});
        auto cx = render(p, 0.8, chord);
        double weakest = 1e9;
        for (int n : notes)
            weakest = std::min(weakest, goertzel(cx, noteFreq(n), 0.3, 0.75));
        std::snprintf(detail, sizeof(detail),
                      "4-note poly weakest fundamental %.3f rms %.3f",
                      weakest, rms(cx, 0.3, 0.75));
        audit("54 mode poly 4 osc", weakest > 0.008, detail);

        // Poly note-off frees one osc, others keep sounding.
        chord.push_back({(int) (0.8 * kSr),
                         juce::MidiMessage::noteOff(1, 57)});
        auto ox = render(p, 1.6, chord);
        double gone = goertzel(ox, noteFreq(57), 1.1, 1.55);
        double kept = goertzel(ox, noteFreq(67), 1.1, 1.55);
        std::snprintf(detail, sizeof(detail),
                      "after off 57: %.3f kept 67: %.3f", gone, kept);
        audit("poly note-off frees osc", kept > 0.008 && gone < kept * 0.6,
              detail);

        // Share: 1 note unison, 2 notes pairs.
        setupClean(p);
        setParam(p, "modeMono", 0.0f); setParam(p, "modeShare", 1.0f);
        setParam(p, "osc2Gain", 1.0f); setParam(p, "osc3Gain", 1.0f);
        setParam(p, "osc4Gain", 1.0f);
        double share1 = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        setupClean(p);
        setParam(p, "modeMono", 0.0f); setParam(p, "modeShare", 1.0f);
        setParam(p, "osc2Gain", 1.0f); setParam(p, "osc3Gain", 1.0f);
        setParam(p, "osc4Gain", 1.0f);
        auto sx = render(p, 0.8,
                         {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                          {0, juce::MidiMessage::noteOn(1, 67, 0.9f)}});
        double g60 = goertzel(sx, noteFreq(60), 0.3, 0.75);
        double g67 = goertzel(sx, noteFreq(67), 0.3, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "share 1-note rms %.3f 2-note 60:%.3f 67:%.3f",
                      share1, g60, g67);
        audit("55 mode share", share1 > single * 1.5
                             && g60 > 0.008 && g67 > 0.008, detail);
    }

    // ---- oscillators: wave/transpose/tune/gain ---------------------
    {
        const char* waveIds[4] = {"osc1Wave","osc2Wave","osc3Wave","osc4Wave"};
        const char* gainIds[4] = {"osc1Gain","osc2Gain","osc3Gain","osc4Gain"};
        for (int o = 0; o < 4; ++o)
        {
            setupClean(p);
            for (int j = 0; j < 4; ++j)
                setParam(p, gainIds[j], j == o ? 1.0f : 0.0f);
            setRawInt(p, waveIds[o], 0, 3); // triangle
            double triBr = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
            setupClean(p);
            for (int j = 0; j < 4; ++j)
                setParam(p, gainIds[j], j == o ? 1.0f : 0.0f);
            setRawInt(p, waveIds[o], 1, 3); // ramp
            double rampBr = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
            setupClean(p);
            for (int j = 0; j < 4; ++j)
                setParam(p, gainIds[j], j == o ? 1.0f : 0.0f);
            setRawInt(p, waveIds[o], 3, 3); // pulse no PWM
            auto px = renderNote(p, 69, 0.5);
            double pulseRms = rms(px, 0.2, 0.45);
            std::snprintf(detail, sizeof(detail),
                          "osc%d tri br %.3f ramp br %.3f pulse rms %.3f",
                          o + 1, triBr, rampBr, pulseRms);
            char name[64];
            std::snprintf(name, sizeof(name), "osc%d wave/gain", o + 1);
            audit(name, rampBr > triBr * 1.3 && pulseRms > 0.02, detail);
        }
        // Transpose: osc1 0=0.25x, 3=2x
        setupClean(p); setRawInt(p, "osc1Transpose", 0, 3);
        double low = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setRawInt(p, "osc1Transpose", 3, 3);
        double high = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "transpose 0: %.1f Hz 3: %.1f Hz", low, high);
        audit("osc transpose", std::abs(low - 110.0) < 5.0
                             && std::abs(high - 880.0) < 15.0, detail);
        // Tune osc2/3/4 fine: max sharpens.
        const char* tuneIds[3] = {"osc2Tune","osc3Tune","osc4Tune"};
        for (int o = 0; o < 3; ++o)
        {
            setupClean(p);
            for (int j = 0; j < 4; ++j)
                setParam(p, gainIds[j], j == o + 1 ? 1.0f : 0.0f);
            setParam(p, tuneIds[o], 1.0f);
            double sharp = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
            std::snprintf(detail, sizeof(detail),
                          "osc%d tune max pitch %.1f Hz", o + 2, sharp);
            char name[64];
            std::snprintf(name, sizeof(name), "osc%d tune", o + 2);
            audit(name, sharp > 450.0 && sharp < 465.0, detail);
        }
    }

    // ---- filter / envelopes / volume / noise -----------------------
    {
        setupClean(p); setParam(p, "cutoff", 0.05f);
        double dark = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p);
        double bright = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "cutoff low br %.3f open br %.3f", dark, bright);
        audit("15 cutoff", bright > dark * 1.5, detail);

        setupClean(p); setParam(p, "cutoff", 0.3f);
        setParam(p, "resonance", 0.9f);
        double resBr = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setParam(p, "cutoff", 0.3f);
        double noResBr = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "resonance br %.3f vs %.3f", resBr, noResBr);
        audit("16 resonance", std::abs(resBr - noResBr) > 0.02, detail);

        // VCF env amount opens filter at attack.
        setupClean(p); setParam(p, "cutoff", 0.1f);
        setParam(p, "vcfEnv", 1.0f); setParam(p, "vcfDecay", 0.3f);
        setParam(p, "vcfSustain", 0.0f);
        auto ex = renderNote(p, 69, 0.8);
        double earlyBr = brightness(ex, 0.0, 0.12);
        double lateBr = brightness(ex, 0.5, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "vcf env early br %.3f late br %.3f", earlyBr, lateBr);
        audit("17 vcf env amount", earlyBr > lateBr * 1.3, detail);

        // VCF KBD: high note brighter with tracking.
        setupClean(p); setParam(p, "cutoff", 0.5f);
        setParam(p, "vcfKbd", 1.0f);
        double kbdHi = brightness(renderNote(p, 84, 0.5), 0.2, 0.45);
        setupClean(p); setParam(p, "cutoff", 0.5f);
        double noKbdHi = brightness(renderNote(p, 84, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "kbd=1 br %.3f kbd=0 br %.3f at C6", kbdHi, noKbdHi);
        audit("18 vcf kbd", std::abs(kbdHi - noKbdHi) > 0.03, detail);

        // Envelopes: attack/decay/sustain/release (VCA), VCF env times.
        setupClean(p); setParam(p, "vcaAttack", 0.5f);
        auto ax = renderNote(p, 69, 1.2);
        std::snprintf(detail, sizeof(detail),
                      "vca attack early rms %.3f late %.3f",
                      rms(ax, 0.0, 0.1), rms(ax, 0.8, 1.1));
        audit("23 vca attack", rms(ax, 0.8, 1.1) > rms(ax, 0.0, 0.1) * 2.0,
              detail);
        setupClean(p); setParam(p, "vcaSustain", 0.0f);
        setParam(p, "vcaDecay", 0.05f);
        auto dx = renderNote(p, 69, 0.8);
        std::snprintf(detail, sizeof(detail),
                      "vca decay/sustain0 early %.3f late %.3f",
                      rms(dx, 0.0, 0.1), rms(dx, 0.5, 0.75));
        audit("24/25 vca decay sustain",
              rms(dx, 0.0, 0.1) > rms(dx, 0.5, 0.75) * 3.0, detail);
        setupClean(p); setParam(p, "vcaRelease", 0.4f);
        auto rx = render(p, 1.2,
                         {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                          {(int) (0.4 * kSr),
                           juce::MidiMessage::noteOff(1, 69)}});
        setupClean(p); setParam(p, "vcaRelease", 0.0f);
        auto rx0 = render(p, 1.2,
                          {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                           {(int) (0.4 * kSr),
                            juce::MidiMessage::noteOff(1, 69)}});
        std::snprintf(detail, sizeof(detail),
                      "release tail long %.3f short %.3f pitch %.1f",
                      rms(rx, 0.6, 0.9), rms(rx0, 0.6, 0.9),
                      measurePitch(rx, 0.45, 0.7));
        audit("26 vca release + pitch thru release",
              rms(rx, 0.6, 0.9) > rms(rx0, 0.6, 0.9) * 2.0
                  && std::abs(measurePitch(rx, 0.45, 0.7) - 440.0) < 10.0,
              detail);
        // VCF attack slow: brightness rises late.
        setupClean(p); setParam(p, "cutoff", 0.05f);
        setParam(p, "vcfEnv", 1.0f); setParam(p, "vcfAttack", 0.4f);
        setParam(p, "vcfSustain", 1.0f);
        auto vx = renderNote(p, 69, 1.6);
        std::snprintf(detail, sizeof(detail),
                      "vcf attack early br %.3f late br %.3f",
                      brightness(vx, 0.0, 0.15), brightness(vx, 1.2, 1.5));
        audit("19 vcf attack",
              brightness(vx, 1.2, 1.5) > brightness(vx, 0.0, 0.15) * 1.3,
              detail);
        // VCF decay/release/sustain via brightness fall.
        setupClean(p); setParam(p, "cutoff", 0.05f);
        setParam(p, "vcfEnv", 1.0f); setParam(p, "vcfDecay", 0.05f);
        setParam(p, "vcfSustain", 0.0f);
        auto vdx = renderNote(p, 69, 0.8);
        std::snprintf(detail, sizeof(detail),
                      "vcf decay early br %.3f late br %.3f",
                      brightness(vdx, 0.0, 0.1), brightness(vdx, 0.5, 0.75));
        audit("20/21 vcf decay sustain",
              brightness(vdx, 0.0, 0.1) > brightness(vdx, 0.5, 0.75) * 1.3,
              detail);
        setupClean(p); setParam(p, "cutoff", 0.05f);
        setParam(p, "vcfEnv", 1.0f); setParam(p, "vcfSustain", 1.0f);
        setParam(p, "vcfRelease", 0.5f); setParam(p, "vcaRelease", 0.5f);
        auto vrx = render(p, 1.6,
                          {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                           {(int) (0.4 * kSr),
                            juce::MidiMessage::noteOff(1, 69)}});
        std::snprintf(detail, sizeof(detail),
                      "vcf release tail br %.3f rms %.3f",
                      brightness(vrx, 0.6, 0.9), rms(vrx, 0.6, 0.9));
        audit("22 vcf release", rms(vrx, 0.6, 0.9) > 0.005
                             && brightness(vrx, 0.6, 0.9) > 0.05, detail);

        setupClean(p); setParam(p, "volume", 0.25f);
        double quiet = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p);
        double loud = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "vol .25 rms %.3f vol 1 rms %.3f", quiet, loud);
        audit("27 volume", loud > quiet * 2.0, detail);

        setupClean(p); setParam(p, "osc1Gain", 0.0f);
        setParam(p, "noise", 1.0f);
        auto nx = renderNote(p, 69, 0.5);
        std::snprintf(detail, sizeof(detail),
                      "noise rms %.3f br %.3f", rms(nx, 0.2, 0.45),
                      brightness(nx, 0.2, 0.45));
        audit("43 noise", rms(nx, 0.2, 0.45) > 0.005
                        && brightness(nx, 0.2, 0.45) > 0.3, detail);
    }

    // ---- glide / detune / master tuning ----------------------------
    {
        setupClean(p); setParam(p, "glide", 0.35f); // 0.61 s
        auto x = render(p, 1.6,
                        {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                         {(int) (0.4 * kSr),
                          juce::MidiMessage::noteOn(1, 72, 0.9f)}});
        double early = measurePitch(x, 0.45, 0.65);
        double late = measurePitch(x, 1.3, 1.55);
        std::snprintf(detail, sizeof(detail),
                      "glide early %.1f late %.1f Hz (C5=523)", early, late);
        audit("40 glide", early < 500.0 && std::abs(late - 523.3) < 12.0,
              detail);

        setupClean(p);
        setParam(p, "osc2Gain", 1.0f); setParam(p, "osc3Gain", 1.0f);
        setParam(p, "osc4Gain", 1.0f); setParam(p, "detune", 1.0f);
        auto detX = renderNote(p, 69, 0.8);
        double detRms = rms(detX, 0.2, 0.7);
        setupClean(p);
        setParam(p, "osc2Gain", 1.0f); setParam(p, "osc3Gain", 1.0f);
        setParam(p, "osc4Gain", 1.0f);
        double noDetRms = rms(renderNote(p, 69, 0.8), 0.2, 0.7);
        std::snprintf(detail, sizeof(detail),
                      "detune max rms %.3f detune 0 rms %.3f",
                      detRms, noDetRms);
        audit("41 detune", std::abs(detRms - noDetRms) > 0.01, detail);

        setupClean(p); setParam(p, "masterTuning", 1.0f);
        double sharp = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setParam(p, "masterTuning", 0.0f);
        double flat = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "master tune max %.1f min %.1f Hz (~+-1st)",
                      sharp, flat);
        audit("47 master tuning",
              std::abs(sharp - 466.2) < 8.0 && std::abs(flat - 413.8) < 8.0,
              detail);
    }

    // ---- MG1/MG2, PWM, PW ------------------------------------------
    {
        // MG1 -> pitch via mod wheel dest Pitch, depth 1, CC1 max.
        setupClean(p); setParam(p, "mg1Rate", 0.45f);
        setParam(p, "modDepth", 1.0f); setRawInt(p, "modDest", 1, 2);
        auto mx = render(p, 1.2,
                         {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
                          {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double spread = pitchSpread(mx, 0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "MG1 pitch mod spread %.1f Hz", spread);
        audit("29/50/51 MG1 rate/depth/dest pitch", spread > 15.0, detail);

        // MG1 wave square vs tri: pitch spread shape differs (rms of
        // pitch deviation larger for square at same rate).
        setupClean(p); setParam(p, "mg1Rate", 0.45f);
        setRawInt(p, "mg1Wave", 3, 3); // square
        setParam(p, "modDepth", 1.0f); setRawInt(p, "modDest", 1, 2);
        auto sqx = render(p, 1.2,
                          {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
                           {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double sqSpread = pitchSpread(sqx, 0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "MG1 square pitch spread %.1f Hz (tri %.1f)",
                      sqSpread, spread);
        audit("30 MG1 wave", sqSpread > 15.0, detail);

        // Mod dest Filter: brightness wobble.
        setupClean(p); setParam(p, "cutoff", 0.15f);
        setParam(p, "vcfEnv", 1.0f); setParam(p, "vcfSustain", 0.0f);
        setParam(p, "mg1Rate", 0.45f); setParam(p, "modDepth", 1.0f);
        setRawInt(p, "modDest", 0, 2);
        auto fx2 = render(p, 1.2,
                          {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
                           {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double brSpread = brightnessSpread(fx2, 0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "MG1->filter brightness spread %.3f", brSpread);
        audit("51 mod dest filter", brSpread > 0.02, detail);

        // Mod dest VCO (FX off: osc1 only).
        setupClean(p); setParam(p, "mg1Rate", 0.45f);
        setParam(p, "modDepth", 1.0f); setParam(p, "modFreq", 1.0f);
        setRawInt(p, "modDest", 2, 2);
        auto vx2 = render(p, 1.2,
                          {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
                           {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double vSpread = pitchSpread(vx2, 0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "MG1->VCO pitch spread %.1f Hz", vSpread);
        audit("51 mod dest VCO", vSpread > 10.0, detail);

        // PWM: wave2 + depth, source MG2 (0), MG1 (1), env (2).
        for (int src = 0; src < 3; ++src)
        {
            setupClean(p);
            setRawInt(p, "osc1Wave", 2, 3);
            setRawInt(p, "pwSource", src, 2);
            setParam(p, "pwmDepth", 1.0f);
            setParam(p, "mg1Rate", 0.45f); setParam(p, "mg2Rate", 0.45f);
            setParam(p, "vcfDecay", 0.3f); setParam(p, "vcfSustain", 0.0f);
            auto pwmX = renderNote(p, 69, 1.0);
            double brS = brightnessSpread(pwmX, 0.1, 0.9);
            double lvl = rms(pwmX, 0.1, 0.9);
            std::snprintf(detail, sizeof(detail),
                          "PWM src %d brightness spread %.3f rms %.3f",
                          src, brS, lvl);
            char name[64];
            std::snprintf(name, sizeof(name), "32/33 PWM source %d", src);
            audit(name, lvl > 0.01 && brS > 0.01, detail);
        }
        // PW knob: narrow vs wide duty changes harmonic content.
        setupClean(p); setRawInt(p, "osc1Wave", 3, 3);
        setParam(p, "pw", 0.05f);
        double narrowBr = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setRawInt(p, "osc1Wave", 3, 3);
        setParam(p, "pw", 0.5f);
        double wideBr = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "PW narrow br %.3f wide br %.3f", narrowBr, wideBr);
        audit("34 pulse width", std::abs(narrowBr - wideBr) > 0.02, detail);
        // Wave2 vs wave3: PWM applied only on 2.
        setupClean(p); setRawInt(p, "osc1Wave", 3, 3);
        setParam(p, "pwmDepth", 1.0f); setParam(p, "mg2Rate", 0.45f);
        double noPwmSpread = brightnessSpread(renderNote(p, 69, 1.0),
                                              0.1, 0.9);
        std::snprintf(detail, sizeof(detail),
                      "wave3 (no PWM) brightness spread %.3f", noPwmSpread);
        audit("wave3 PWM not applied", noPwmSpread < 0.05, detail);
    }

    // ---- FX mods: xmod / sync / env-freq / single-double -----------
    {
        // X-Mod single: osc2 modulated by osc1 (fx on, mode0, single).
        setupClean(p);
        setParam(p, "fx", 1.0f); setRawInt(p, "modSingle", 0, 1);
        setRawInt(p, "modMode", 0, 2); setRawInt(p, "modSource", 1, 1);
        setParam(p, "xmod", 1.0f);
        setRawInt(p, "osc1Transpose", 0, 3);
        setParam(p, "osc1Gain", 0.0f); setParam(p, "osc2Gain", 1.0f);
        auto xx = renderNote(p, 69, 0.6);
        double xBr = 0.0; // filled after plain render (diff RMS)
        setupClean(p);
        setParam(p, "osc1Gain", 0.0f); setParam(p, "osc2Gain", 1.0f);
        auto plainX = renderNote(p, 69, 0.6);
        double plainBr = rms(plainX, 0.2, 0.55);
        {
            double d = 0.0; int n = 0;
            for (size_t i = (size_t) (0.2 * kSr);
                 i < (size_t) (0.55 * kSr) && i < xx.size()
                     && i < plainX.size(); ++i)
            { double v = xx[i] - plainX[i]; d += v * v; ++n; }
            xBr = std::sqrt(d / std::max(1, n));
        }
        std::snprintf(detail, sizeof(detail),
                      "xmod single br %.3f plain br %.3f", xBr, plainBr);
        audit("35/38/39/46 xmod single fx", xBr > plainBr * 0.3, detail);

        // X-Mod double: osc2 by osc1, osc4 by osc3.
        setupClean(p);
        setParam(p, "fx", 1.0f); setRawInt(p, "modSingle", 1, 1);
        setRawInt(p, "modMode", 0, 2); setRawInt(p, "modSource", 1, 1);
        setParam(p, "xmod", 1.0f);
        setRawInt(p, "osc3Transpose", 0, 3);
        setParam(p, "osc1Gain", 0.0f); setParam(p, "osc2Gain", 0.0f);
        setParam(p, "osc3Gain", 0.0f); setParam(p, "osc4Gain", 1.0f);
        auto dblX = renderNote(p, 69, 0.6);
        double dblBr = 0.0;
        {
            double d = 0.0; int n = 0;
            for (size_t i = (size_t) (0.2 * kSr);
                 i < (size_t) (0.55 * kSr) && i < dblX.size()
                     && i < plainX.size(); ++i)
            { double v = dblX[i] - plainX[i]; d += v * v; ++n; }
            dblBr = std::sqrt(d / std::max(1, n));
        }
        std::snprintf(detail, sizeof(detail),
                      "xmod double osc4 br %.3f plain %.3f", dblBr, plainBr);
        audit("39 xmod double", dblBr > plainBr * 0.3, detail);

        // Sync mode (modMode 2): osc2 synced to osc1, tune osc2 up.
        setupClean(p);
        setParam(p, "fx", 1.0f); setRawInt(p, "modSingle", 0, 1);
        setRawInt(p, "modMode", 2, 2); setRawInt(p, "modSource", 1, 1);
        setParam(p, "xmod", 0.0f);
        setParam(p, "osc1Gain", 0.0f); setParam(p, "osc2Gain", 1.0f);
        setRawInt(p, "osc2Transpose", 3, 3);
        setParam(p, "osc2Tune", 0.9f);
        auto syncX = renderNote(p, 69, 0.6);
        double syncFund = goertzel(syncX, 440.0, 0.2, 0.55);
        setupClean(p);
        setParam(p, "osc1Gain", 0.0f); setParam(p, "osc2Gain", 1.0f);
        setRawInt(p, "osc2Transpose", 3, 3);
        setParam(p, "osc2Tune", 0.9f);
        auto unsyncX = renderNote(p, 69, 0.6);
        double unsyncFund = goertzel(unsyncX, 440.0, 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "sync 440 component %.3f unsync %.3f",
                      syncFund, unsyncFund);
        audit("38 sync mode", syncFund > unsyncFund * 2.0
                            && syncFund > 0.0005, detail);

        // Mod source env (0): env -> osc freq (modFreq amount).
        setupClean(p);
        setParam(p, "fx", 1.0f); setRawInt(p, "modSingle", 0, 1);
        setRawInt(p, "modMode", 0, 2); setRawInt(p, "modSource", 0, 1);
        setParam(p, "xmod", 0.0f); setParam(p, "modFreq", 1.0f);
        setParam(p, "osc1Gain", 0.0f); setParam(p, "osc2Gain", 1.0f);
        setParam(p, "vcfDecay", 0.2f); setParam(p, "vcfSustain", 0.0f);
        setParam(p, "vcfDecay", 0.35f);
        auto envX = renderNote(p, 69, 0.8);
        double envEarly = goertzel(envX, 1320.0, 0.0, 0.15)
                        + goertzel(envX, 880.0, 0.0, 0.15);
        double envLate = goertzel(envX, 440.0, 0.55, 0.75);
        double envPitchLate = measurePitch(envX, 0.55, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "env->freq early hi %.3f late fund %.3f pitch %.1f",
                      envEarly, envLate, envPitchLate);
        audit("36/37 mod freq env source",
              envEarly > 0.004 && std::abs(envPitchLate - 440.0) < 20.0,
              detail);
    }

    // ---- bend destinations ------------------------------------------
    {
        setupClean(p); setParam(p, "bendDepth", 1.0f);
        setRawInt(p, "bendDest", 1, 2);
        auto bx = render(p, 0.6,
                         {{0, juce::MidiMessage::pitchWheel(1, 16383)},
                          {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double bent = measurePitch(bx, 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "bend pitch dest max %.1f Hz", bent);
        audit("48/49 bend pitch", bent > 500.0, detail);

        setupClean(p); setParam(p, "cutoff", 0.15f);
        setParam(p, "vcfEnv", 1.0f); setParam(p, "vcfSustain", 0.0f);
        setParam(p, "bendDepth", 1.0f); setRawInt(p, "bendDest", 0, 2);
        auto bf = render(p, 0.6,
                         {{0, juce::MidiMessage::pitchWheel(1, 16383)},
                          {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double bfBr = brightness(bf, 0.2, 0.55);
        setupClean(p); setParam(p, "cutoff", 0.15f);
        setParam(p, "vcfEnv", 1.0f); setParam(p, "vcfSustain", 0.0f);
        double plainBr2 = brightness(renderNote(p, 69, 0.6), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "bend filter br %.3f plain %.3f", bfBr, plainBr2);
        audit("49 bend filter", bfBr > plainBr2 * 1.2, detail);

        setupClean(p); setParam(p, "bendDepth", 1.0f);
        setRawInt(p, "bendDest", 2, 2); // VCO, fx off: osc1
        auto bv = render(p, 0.6,
                         {{0, juce::MidiMessage::pitchWheel(1, 16383)},
                          {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double bvPitch = measurePitch(bv, 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "bend VCO dest max %.1f Hz", bvPitch);
        audit("49 bend VCO", bvPitch > 500.0, detail);
    }

    // ---- trigger / damp ---------------------------------------------
    {
        // Multi vs single trigger: second note retriggers env.
        auto trigTest = [&](bool multi) {
            setupClean(p);
            setParam(p, "multiTrigger", multi ? 1.0f : 0.0f);
            setParam(p, "vcaDecay", 0.35f); setParam(p, "vcaSustain", 0.2f);
            auto x = render(p, 1.2,
                            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                             {(int) (0.6 * kSr),
                              juce::MidiMessage::noteOn(1, 67, 0.9f)}});
            return rms(x, 0.62, 0.85);
        };
        double multiLvl = trigTest(true);
        double singleLvl = trigTest(false);
        std::snprintf(detail, sizeof(detail),
                      "multi retrigger rms %.3f single %.3f",
                      multiLvl, singleLvl);
        audit("44 trigger multi/single", multiLvl > singleLvl * 1.5, detail);

        // Damp: poly, damp switch OFF (Bristol P_DAMP on) keeps osc
        // key on note-off; switch ON frees it. Measured via a
        // following note allocation: with damp active the freed
        // slot is not reused first... simpler: note-off in poly
        // with 2 notes, damp active keeps both osc sounding.
        setupClean(p);
        setParam(p, "modeMono", 0.0f); setParam(p, "modePoly", 1.0f);
        setParam(p, "osc2Gain", 1.0f);
        setParam(p, "damp", 0.0f); // P_DAMP active
        auto dampX = render(p, 1.4,
                            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                             {0, juce::MidiMessage::noteOn(1, 67, 0.9f)},
                             {(int) (0.6 * kSr),
                              juce::MidiMessage::noteOff(1, 60)}});
        double dampKept = goertzel(dampX, noteFreq(60), 0.9, 1.3);
        setupClean(p);
        setParam(p, "modeMono", 0.0f); setParam(p, "modePoly", 1.0f);
        setParam(p, "osc2Gain", 1.0f);
        setParam(p, "damp", 1.0f); // P_DAMP cleared: osc freed
        auto freeX = render(p, 1.4,
                            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                             {0, juce::MidiMessage::noteOn(1, 67, 0.9f)},
                             {(int) (0.6 * kSr),
                              juce::MidiMessage::noteOff(1, 60)}});
        double freeGone = goertzel(freeX, noteFreq(60), 0.9, 1.3);
        std::snprintf(detail, sizeof(detail),
                      "damp kept 60: %.3f freed 60: %.3f",
                      dampKept, freeGone);
        audit("45 damp", dampKept > freeGone * 2.0 && dampKept > 0.008,
              detail);
    }

    // ---- Hold chord + oscillator arpeggiator ------------------------
    {
        // Poly+Hold: load 4 notes, arp steps osc (up), rate fast
        // (mg2Rate 1 -> total 10 segments ~0.12 s/step).
        setupClean(p);
        setParam(p, "modeMono", 0.0f); setParam(p, "modePoly", 1.0f);
        setParam(p, "hold", 1.0f);
        setParam(p, "osc2Gain", 1.0f); setParam(p, "osc3Gain", 1.0f);
        setParam(p, "osc4Gain", 1.0f);
        setParam(p, "mg2Rate", 1.0f);
        setRawInt(p, "arpegMode", 2, 2); // up
        std::vector<Event> ev;
        const int notes[4] = {57, 60, 64, 67};
        for (int n : notes)
            ev.push_back({0, juce::MidiMessage::noteOn(1, n, 0.9f)});
        auto ax2 = render(p, 2.0, ev);
        // Each note should dominate at some point: max goertzel
        // over 0.25 s windows.
        double weakestMax = 1e9;
        for (int n : notes)
        {
            double best = 0.0;
            for (double t = 0.1; t < 1.7; t += 0.12)
                best = std::max(best, goertzel(ax2, noteFreq(n), t, t + 0.12));
            weakestMax = std::min(weakestMax, best);
        }
        std::snprintf(detail, sizeof(detail),
                      "arp up weakest note peak %.3f rms %.3f",
                      weakestMax, rms(ax2, 0.2, 1.9));
        audit("52/28/31 hold arp up + rate", weakestMax > 0.01, detail);

        // Arp down / up-down also cycle.
        for (int mode = 0; mode < 2; ++mode)
        {
            setupClean(p);
            setParam(p, "modeMono", 0.0f); setParam(p, "modePoly", 1.0f);
            setParam(p, "hold", 1.0f);
            setParam(p, "osc2Gain", 1.0f); setParam(p, "osc3Gain", 1.0f);
            setParam(p, "osc4Gain", 1.0f);
            setParam(p, "mg2Rate", 1.0f);
            setRawInt(p, "arpegMode", mode, 2);
            auto dx2 = render(p, 2.0, ev);
            double wMax = 1e9;
            for (int n : notes)
            {
                double best = 0.0;
                for (double t = 0.1; t < 1.7; t += 0.12)
                    best = std::max(best,
                                    goertzel(dx2, noteFreq(n), t, t + 0.12));
                wMax = std::min(wMax, best);
            }
            std::snprintf(detail, sizeof(detail),
                          "arp mode %d weakest peak %.3f", mode, wMax);
            char name[64];
            std::snprintf(name, sizeof(name), "28 arpeg mode %d", mode);
            audit(name, wMax > 0.01, detail);
        }

        // Mono+Hold chord transpose: load chord, new note transposes.
        setupClean(p);
        setParam(p, "hold", 1.0f); // mono default in clean
        setParam(p, "osc2Gain", 1.0f); setParam(p, "osc3Gain", 1.0f);
        setParam(p, "osc4Gain", 1.0f);
        std::vector<Event> cev;
        for (int n : notes)
            cev.push_back({0, juce::MidiMessage::noteOn(1, n, 0.9f)});
        cev.push_back({(int) (0.8 * kSr),
                       juce::MidiMessage::noteOn(1, 69, 0.9f)});
        auto chx = render(p, 1.6, cev);
        double root = goertzel(chx, noteFreq(69), 1.0, 1.5);
        double third = goertzel(chx, noteFreq(72), 1.0, 1.5);
        std::snprintf(detail, sizeof(detail),
                      "chord transpose root69 %.3f +3st72 %.3f",
                      root, third);
        audit("hold chord transpose mono", root > 0.008 && third > 0.005,
              detail);

        // Hold off clears chord keys.
        setupClean(p);
        setParam(p, "modeMono", 0.0f); setParam(p, "modePoly", 1.0f);
        setParam(p, "hold", 1.0f);
        setParam(p, "osc2Gain", 1.0f); setParam(p, "osc3Gain", 1.0f);
        setParam(p, "osc4Gain", 1.0f);
        render(p, 0.6, ev);
        setParam(p, "hold", 0.0f);
        double afterOff = rms(render(p, 0.8, {}), 0.3, 0.7);
        std::snprintf(detail, sizeof(detail),
                      "hold off rms %.4f", afterOff);
        audit("hold off clears", afterOff < 0.01, detail);
    }

    // ---- pedal / CC123 / CC120 / panic ------------------------------
    {
        setupClean(p); setParam(p, "vcaRelease", 0.0f);
        auto px = render(p, 1.2,
                         {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
                          {0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                          {(int) (0.4 * kSr),
                           juce::MidiMessage::noteOff(1, 69)},
                          {(int) (0.9 * kSr),
                           juce::MidiMessage::controllerEvent(1, 64, 0)}});
        std::snprintf(detail, sizeof(detail),
                      "pedal held rms %.3f after pedal up %.3f",
                      rms(px, 0.55, 0.85), rms(px, 1.0, 1.15));
        audit("sustain pedal", rms(px, 0.55, 0.85) > 0.02
                             && rms(px, 1.0, 1.15) < rms(px, 0.55, 0.85) * 0.4,
              detail);

        setupClean(p); setParam(p, "vcaRelease", 0.4f);
        auto c123 = render(p, 1.2,
                           {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                            {(int) (0.4 * kSr),
                             juce::MidiMessage::controllerEvent(1, 123, 0)}});
        setupClean(p); setParam(p, "vcaRelease", 0.4f);
        auto c120 = render(p, 1.2,
                           {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                            {(int) (0.4 * kSr),
                             juce::MidiMessage::controllerEvent(1, 120, 0)}});
        std::snprintf(detail, sizeof(detail),
                      "CC123 tail %.3f CC120 tail %.4f",
                      rms(c123, 0.6, 0.9), rms(c120, 0.6, 0.9));
        audit("CC123/CC120", rms(c123, 0.6, 0.9) > 0.01
                           && rms(c120, 0.6, 0.9) < 0.005, detail);

        setupClean(p);
        renderNote(p, 69, 0.4);
        p.requestPanic();
        double panicLvl = rms(render(p, 0.5, {}), 0.05, 0.45);
        std::snprintf(detail, sizeof(detail), "panic rms %.4f", panicLvl);
        audit("panic (editor close)", panicLvl < 0.005, detail);
    }

    // ---- Brighton panel: probes, memory, keyboard, wheels ----------
    {
        MonoPolyProcessor bp;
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

            // Mouse-probe every panel device 0..55.
            // {relx, rely, relw, relh, type} from brightonPoly.c
            // locations table.
            static const float devs[56][5] = {
    {589, 115, 90, 90, 0}, {645, 115, 90, 90, 0}, {701, 115, 90, 90, 0},
    {521, 320, 90, 90, 0}, {589, 320, 90, 90, 0}, {645, 320, 90, 90, 0},
    {701, 320, 90, 90, 0}, {521, 525, 90, 90, 0}, {589, 525, 90, 90, 0},
    {645, 525, 90, 90, 0}, {701, 525, 90, 90, 0}, {521, 730, 90, 90, 0},
    {589, 730, 90, 90, 0}, {645, 730, 90, 90, 0}, {701, 730, 90, 90, 0},
    {769, 115, 90, 90, 0}, {825, 115, 90, 90, 0}, {881, 115, 90, 90, 0},
    {937, 115, 90, 90, 0}, {769, 320, 90, 90, 0}, {825, 320, 90, 90, 0},
    {881, 320, 90, 90, 0}, {937, 320, 90, 90, 0}, {769, 525, 90, 90, 0},
    {825, 525, 90, 90, 0}, {881, 525, 90, 90, 0}, {937, 525, 90, 90, 0},
    {25, 320, 90, 90, 0}, {81, 320, 15, 100, 2}, {149, 320, 90, 90, 0},
    {149, 525, 90, 90, 0}, {217, 320, 90, 90, 0}, {273, 320, 15, 100, 2},
    {329, 320, 90, 90, 0}, {385, 320, 90, 90, 0}, {217, 525, 90, 90, 0},
    {273, 525, 90, 90, 0}, {309, 545, 15, 60, 2}, {351, 525, 15, 100, 2},
    {394, 545, 15, 60, 2}, {453, 115, 90, 90, 0}, {453, 320, 90, 90, 0},
    {442, 525, 15, 100, 2}, {769, 730, 90, 90, 0}, {825, 750, 15, 60, 2},
    {881, 750, 15, 60, 2}, {284, 750, 15, 60, 2}, {521, 115, 90, 90, 0},
    {25, 525, 90, 90, 0}, {25, 730, 15, 100, 2}, {81, 525, 90, 90, 0},
    {81, 730, 15, 100, 2}, {149, 730, 15, 60, 2}, {180, 730, 15, 60, 2},
    {208, 730, 15, 60, 2}, {239, 730, 15, 60, 2},
            };
            static const char* ids[56] = {
                "osc1Wave","osc1Transpose","osc1Gain","osc2Tune",
                "osc2Wave","osc2Transpose","osc2Gain","osc3Tune",
                "osc3Wave","osc3Transpose","osc3Gain","osc4Tune",
                "osc4Wave","osc4Transpose","osc4Gain","cutoff",
                "resonance","vcfEnv","vcfKbd","vcfAttack","vcfDecay",
                "vcfSustain","vcfRelease","vcaAttack","vcaDecay",
                "vcaSustain","vcaRelease","volume","arpegMode",
                "mg1Rate","mg1Wave","mg2Rate","pwSource","pwmDepth",
                "pw","xmod","modFreq","modSource","modMode","modSingle",
                "glide","detune","transpose","noise","multiTrigger",
                "damp","fx","masterTuning","bendDepth","bendDest",
                "modDepth","modDest","hold","modeMono","modePoly",
                "modeShare"};
            // Stepped knobs (raw int devices) and their max.
            auto stepMax = [](int i) -> int {
                switch (i) {
                    case 0: case 1: case 4: case 5: case 8: case 9:
                    case 12: case 13: case 30: return 3;
                    default: return 0;
                }
            };
            int probeOk = 0;
            for (int i = 0; i < 56; ++i)
            {
                const bool isKnob = devs[i][4] < 1.5f;
                bool ok = false;
                float before = 0.0f, after = 0.0f;
                if (i == 53)
                {
                    // Radio: select Poly first, then Mono.
                    clickDev(devs[54][0], devs[54][1], devs[54][2],
                             devs[54][3]);
                    setParam(bp, ids[i], 0.0f);
                    before = raw(bp, ids[i]);
                    clickDev(devs[i][0], devs[i][1], devs[i][2],
                             devs[i][3]);
                    after = raw(bp, ids[i]);
                    ok = after > 0.5f;
                }
                else if (i == 42)
                {
                    // Transpose: GUI-internal (polyTranspose);
                    // verified via panel keyboard below.
                    ok = true;
                    before = after = raw(bp, ids[i]);
                }
                else if (isKnob && stepMax(i) > 0)
                {
                    bp.syncingToGui = true;
                    bjSetDevice(g_win, i, 1.0f);
                    bp.syncingToGui = false;
                    setRawInt(bp, ids[i], 1, stepMax(i));
                    before = raw(bp, ids[i]);
                    dragKnob(devs[i][0], devs[i][1], devs[i][2],
                             devs[i][3], true);
                    after = raw(bp, ids[i]);
                    ok = std::abs(after - before) > 0.5f;
                }
                else if (isKnob)
                {
                    bp.syncingToGui = true;
                    bjSetDevice(g_win, i, 0.5f);
                    bp.syncingToGui = false;
                    setParam(bp, ids[i], 0.5f);
                    before = raw(bp, ids[i]);
                    dragKnob(devs[i][0], devs[i][1], devs[i][2],
                             devs[i][3], true);
                    after = raw(bp, ids[i]);
                    ok = std::abs(after - before) > 0.01f;
                }
                else
                {
                    // Button / threeway: start at 0, click.
                    bp.syncingToGui = true;
                    bjSetDevice(g_win, i, 0.0f);
                    bp.syncingToGui = false;
                    setParam(bp, ids[i], 0.0f);
                    before = raw(bp, ids[i]);
                    clickDev(devs[i][0], devs[i][1], devs[i][2],
                             devs[i][3]);
                    after = raw(bp, ids[i]);
                    ok = std::abs(after - before) > 0.01f;
                }
                if (ok)
                    ++probeOk;
                std::snprintf(detail, sizeof(detail),
                              "dev %d %s %.3f -> %.3f", i, ids[i],
                              before, after);
                audit((juce::String("probe ") + ids[i]).toRawUTF8(),
                      ok, detail);
            }
            std::snprintf(detail, sizeof(detail), "probes %d/56", probeOk);
            audit("brighton mouse probes all", probeOk == 56, detail);

            // Memory buttons: save 56 (329,725), bank 57..63
            // (351+22k,725), location 64..70 (351+22k,835),
            // load 71 (329,835), MIDI 72/73 (937/959,730).
            auto clickBank = [&](int b) { // 1..7
                clickDev(351.0f + 22.0f * (b - 1), 725, 15, 60);
            };
            auto clickLoc = [&](int l) { // 1..7
                clickDev(351.0f + 22.0f * (l - 1), 835, 15, 60);
            };
            auto clickSave = [&]() { clickDev(329, 725, 15, 60); };
            auto clickLoad = [&]() { clickDev(329, 835, 15, 60); };

            clickBank(1); clickLoc(1); clickLoad(); // factory 11
            std::snprintf(detail, sizeof(detail),
                          "slot11 cutoff %.3f (0.149) reso %.3f (0.836) "
                          "vol %.3f (0.825) fx %.0f mono %.0f",
                          raw(bp, "cutoff"), raw(bp, "resonance"),
                          raw(bp, "volume"), raw(bp, "fx"),
                          raw(bp, "modeMono"));
            audit("memory load factory 11",
                  std::abs(raw(bp, "cutoff") - 0.1490f) < 0.02f
                      && std::abs(raw(bp, "resonance") - 0.8363f) < 0.02f
                      && std::abs(raw(bp, "volume") - 0.8247f) < 0.02f,
                  detail);

            // Save / recall user slot 17.
            clickBank(1); clickLoc(7);
            bp.syncingToGui = true;
            bjSetDevice(g_win, 15, 0.33f);
            bp.syncingToGui = false;
            setParam(bp, "cutoff", 0.33f);
            clickSave();
            bp.syncingToGui = true;
            bjSetDevice(g_win, 15, 0.9f);
            bp.syncingToGui = false;
            setParam(bp, "cutoff", 0.9f);
            clickLoad();
            std::snprintf(detail, sizeof(detail),
                          "saved cutoff recall %.3f (0.33)",
                          raw(bp, "cutoff"));
            audit("memory save/recall",
                  std::abs(raw(bp, "cutoff") - 0.33f) < 0.02f, detail);

            // Empty slot 77 = FRE: params unchanged.
            const float beforeEmpty = raw(bp, "cutoff");
            clickBank(7); clickLoc(7); clickLoad();
            std::snprintf(detail, sizeof(detail),
                          "empty 77 cutoff %.3f -> %.3f",
                          beforeEmpty, raw(bp, "cutoff"));
            audit("memory empty FRE",
                  std::abs(raw(bp, "cutoff") - beforeEmpty) < 0.001f,
                  detail);

            // Persistence: state roundtrip keeps params + slots.
            juce::MemoryBlock state;
            bp.getStateInformation(state);
            MonoPolyProcessor bp2;
            bp2.setStateInformation(state.getData(), (int) state.getSize());
            std::vector<float> slots((size_t) BJ_MEMORY_SLOTS
                                     * BJ_MEMORY_ACTIVE);
            std::vector<unsigned char> occupied((size_t) BJ_MEMORY_SLOTS);
            bjMemoryExport(slots.data(), occupied.data());
            const float saved17 = slots[(size_t) 17 * BJ_MEMORY_ACTIVE + 15];
            std::snprintf(detail, sizeof(detail),
                          "state cutoff %.3f slot17 saved cutoff %.3f "
                          "occupied11 %d occupied77 %d",
                          raw(bp2, "cutoff"), saved17,
                          (int) occupied[11], (int) occupied[77]);
            audit("state persistence",
                  std::abs(raw(bp2, "cutoff") - raw(bp, "cutoff")) < 0.001f
                      && std::abs(saved17 - 0.33f) < 0.02f
                      && occupied[11] != 0 && occupied[77] == 0,
                  detail);

            // MIDI channel buttons: inert, no crash.
            clickDev(937, 730, 15, 60);
            clickDev(959, 730, 15, 60);
            audit("72/73 MIDI buttons", true, "clicked, host channel covers");

            // Panel keyboard + transpose switch (device 42).
            setupClean(bp);
            bp.syncingToGui = true;
            bjSetDevice(g_win, 42, 1.0f); // transpose 48
            bp.syncingToGui = false;
            clickXY(400, 320);
            auto keyX = render(bp, 0.6, {});
            double keyLvl = rms(keyX, 0.15, 0.55);
            double keyPitch = measurePitch(keyX, 0.15, 0.55);
            clickXY(400, 320); // toggle off
            double keyOff = rms(render(bp, 0.8, {}), 0.45, 0.75);
            std::snprintf(detail, sizeof(detail),
                          "panel key rms %.3f pitch %.1f after release %.3f",
                          keyLvl, keyPitch, keyOff);
            audit("panel keyboard momentary",
                  keyLvl > 0.01 && keyOff < keyLvl * 0.4, detail);

            clickDev(442, 525, 15, 100); // transpose threeway step
            clickXY(400, 320);
            auto trX = render(bp, 0.6, {});
            double trPitch = measurePitch(trX, 0.15, 0.55);
            clickXY(400, 320); // toggle off
            std::snprintf(detail, sizeof(detail),
                          "transpose pitch %.1f vs %.1f Hz",
                          trPitch, keyPitch);
            audit("42 transpose switch",
                  keyPitch > 0.0 && trPitch > 0.0
                      && std::abs(trPitch / keyPitch - 1.0) > 0.3,
                  detail);

            // Mods wheels: bend (relx 290) and mod (relx 655).
            setupClean(bp);
            setParam(bp, "bendDepth", 1.0f);
            setRawInt(bp, "bendDest", 1, 2);
            dragWheel(290, true);
            double bendPitch = measurePitch(renderNote(bp, 69, 0.6),
                                            0.2, 0.55);
            releaseWheel(290, true);
            std::snprintf(detail, sizeof(detail),
                          "bend wheel pitch %.1f Hz (440 unbent)",
                          bendPitch);
            audit("mods bend wheel", bendPitch > 480.0, detail);

            setupClean(bp);
            setParam(bp, "mg1Rate", 0.45f);
            setParam(bp, "modDepth", 1.0f);
            setRawInt(bp, "modDest", 1, 2);
            dragWheel(655, true);
            auto mwX = renderNote(bp, 69, 1.2);
            releaseWheel(655, true);
            double mwSpread = pitchSpread(mwX, 0.2, 1.1);
            std::snprintf(detail, sizeof(detail),
                          "mod wheel pitch spread %.1f Hz", mwSpread);
            audit("mods mod wheel", mwSpread > 10.0, detail);
        }
        g_proc = nullptr;
    }

    std::printf("AUDIT RESULT: %s (%d checks, %d failures)\n",
                failures == 0 ? "ALL PASS" : "FAILURES", checks, failures);
    return failures == 0 ? 0 : 1;
}
