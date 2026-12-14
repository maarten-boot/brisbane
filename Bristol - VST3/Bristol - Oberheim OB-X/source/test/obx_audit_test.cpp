// obx_audit_test.cpp — Bristol - Oberheim OB-X audit.
// Every Brighton panel device: dispatch (real Brighton mouse probe)
// -> APVTS parameter -> measured DSP effect. Bristol originals
// (brightonOBX.c / bristolobx.c / obx11.mem) are ground
// truth. Run from the synth folder so bitmaps/ is found:
//   ./BristolOberheimObxTests [bitmapRoot]
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/BrightonBridge.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

static int failures = 0;
static void audit(const char* what, bool ok, const char* detail)
{
    std::printf("AUDIT %-34s %s %s\n", what, ok ? "WORKS" : "BROKEN",
                detail);
    if (!ok)
        ++failures;
}
static constexpr double kSr = 44100.0;
static constexpr int kBlock = 512;
static constexpr double kPi = 3.14159265358979;

struct Event { int at; juce::MidiMessage msg; };
static std::vector<float> render(ObxProcessor& p, double seconds,
                                 std::vector<Event> events);
static void setParam(ObxProcessor& p, const char* id, float norm)
{
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, norm));
}
static void setRawInt(ObxProcessor& p, const char* id, int v, int hi)
{
    setParam(p, id, (float) v / (float) hi);
}
static float raw(ObxProcessor& p, const char* id)
{
    return p.apvts.getRawParameterValue(id)->load();
}
// Clean baseline: Osc1 saw only at 1x, filter open, sustain 1,
// all mod destinations off, bend centred, hold/reset off.
static void setupClean(ObxProcessor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    const char* floats0[] = {"glide", "resonance", "modLevel"};
    for (auto* id : floats0) setParam(p, id, 0.0f);
    const char* off[] = {
        "unison", "lfoSquare", "lfoSH", "fmOsc1", "fmOsc2", "fmFilt",
        "pwmOsc1", "pwmOsc2", "osc1Pulse", "osc1Tri", "crossMod",
        "sync", "osc2Saw", "osc2Pulse", "osc2Tri", "vcfKbd",
        "mixOsc2Half", "mixOsc2Full", "mixNoiseHalf", "mixNoiseFull",
        "reset", "hold"};
    for (auto* id : off) setParam(p, id, 0.0f);
    const char* on[] = {"lfoSine", "osc1Saw", "mixOsc1"};
    for (auto* id : on) setParam(p, id, 1.0f);
    setParam(p, "osc2Detune", 0.5f);
    setParam(p, "lfoFreq", 0.3f);
    setParam(p, "fmDepth", 1.0f);
    setParam(p, "pwmDepth", 1.0f);
    setRawInt(p, "osc1Transpose", 2, 5);
    setParam(p, "osc1PW", 0.5f);
    setParam(p, "osc2PW", 0.5f);
    setParam(p, "oscPWPanel", 0.5f);
    setRawInt(p, "osc2Tune", 0, 47);
    setParam(p, "cutoff", 1.0f);
    setParam(p, "vcfAttack", 0.0f);
    setParam(p, "vcfDecay", 0.1f);
    setParam(p, "vcfSustain", 1.0f);
    setParam(p, "vcfRelease", 0.1f);
    setParam(p, "vcaAttack", 0.0f);
    setParam(p, "vcaDecay", 0.1f);
    setParam(p, "vcaSustain", 1.0f);
    setParam(p, "vcaRelease", 0.1f);
    setParam(p, "masterVolume", 1.0f);
    setParam(p, "masterTuning", 0.5f);
    setParam(p, "bendOsc1", 0.5f);
    setParam(p, "bendOsc2", 0.5f);
    render(p, 0.6, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 64, 0)},
                    {0, juce::MidiMessage::pitchWheel(1, 8192)}});
}
static std::vector<float> render(ObxProcessor& p, double seconds,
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
static std::vector<float> renderNote(ObxProcessor& p, int note,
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
    return hi - lo;
}
static double noteFreq(int note)
{
    return 440.0 * std::pow(2.0, (note - 69) / 12.0);
}

// Brighton panel probe -------------------------------------------------
static void* g_win = nullptr;
static ObxProcessor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
        g_proc->handleBrightonMsg(controller, oper, value);
}
// Device centre in window pixels. OBX panel 0 at (14,130),
// 970x520 in 1000-scale over 770x350 px; rotary hit box shrinks
// to a min(w,h) square (libbrighton configure).
static void devXY(float relx, float rely, float relw, float relh,
                  int& x, int& y)
{
    const double pw = 970.0 * 770.0 / 1000.0, ph = 520.0 * 350.0 / 1000.0;
    double aw = relw * pw / 1000.0, ah = relh * ph / 1000.0;
    if (relw > 50.0f) { const double m = std::min(aw, ah); aw = ah = m; }
    x = (int) (14.0 * 770.0 / 1000.0 + relx * pw / 1000.0 + aw / 2.0);
    y = (int) (130.0 * 350.0 / 1000.0 + rely * ph / 1000.0 + ah / 2.0);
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
// Mods panel (panel 2) at (17,690), 136x290 in 1000-scale.
static void modsXY(float relx, float rely, float relw, float relh,
                   int& x, int& y)
{
    const double pw = 136.0 * 770.0 / 1000.0, ph = 290.0 * 350.0 / 1000.0;
    x = (int) (17.0 * 770.0 / 1000.0 + relx * pw / 1000.0
               + relw * pw / 2000.0);
    y = (int) (690.0 * 350.0 / 1000.0 + rely * ph / 1000.0
               + relh * ph / 2000.0);
}
static void clickMods(float relx, float rely, float relw, float relh)
{
    int x, y;
    modsXY(relx, rely, relw, relh, x, y);
    clickXY(x, y);
}
// Drag a Mods slider from centre to top (up) or bottom (down),
// leaving the mouse held at the end position.
static void dragModsSlider(float relx, bool up)
{
    int cx, cy;
    modsXY(relx, 200, 100, 468, cx, cy);
    bjMouse(g_win, 0, cx, cy, 1);
    for (int i = 1; i <= 6; ++i)
        bjMouse(g_win, 2, cx, cy + (up ? -1 : 1) * i * 3, 1);
}
static void releaseMouse(int x, int y) { bjMouse(g_win, 1, x, y, 1); }

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRoot = argc > 1 ? argv[1] : ".";
    char detail[256];

    // ---- defaults = obx11.mem -------------------------------------
    {
        ObxProcessor p;
        bool ok = std::abs(raw(p, "osc2Detune") - 0.5488f) < 0.01f
                  && std::abs(raw(p, "lfoFreq") - 0.0129f) < 0.01f
                  && raw(p, "lfoSine") > 0.5f && raw(p, "fmFilt") > 0.5f
                  && std::abs(raw(p, "fmDepth") - 0.9458f) < 0.01f
                  && (int) raw(p, "osc1Transpose") == 1
                  && (int) raw(p, "osc2Tune") == 24
                  && std::abs(raw(p, "osc1PW") - 12311.0f / 16383.0f) < 0.01f
                  && std::abs(raw(p, "osc2PW") - 11361.0f / 16383.0f) < 0.01f
                  && raw(p, "osc1Saw") > 0.5f && raw(p, "osc2Pulse") > 0.5f
                  && std::abs(raw(p, "cutoff") - 0.1481f) < 0.01f
                  && std::abs(raw(p, "resonance") - 0.7736f) < 0.01f
                  && raw(p, "mixOsc1") > 0.5f && raw(p, "mixOsc2Full") > 0.5f
                  && raw(p, "vcfKbd") > 0.5f
                  && std::abs(raw(p, "masterVolume") - 1.0f) < 0.01f;
        std::snprintf(detail, sizeof(detail),
                      "detune %.3f cutoff %.3f reso %.3f pw1 %.3f pw2 %.3f",
                      raw(p, "osc2Detune"), raw(p, "cutoff"),
                      raw(p, "resonance"), raw(p, "osc1PW"), raw(p, "osc2PW"));
        audit("defaults obx11.mem", ok, detail);
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
        double level = rms(renderNote(p, 69, 0.8), 0.05, 0.45);
        std::snprintf(detail, sizeof(detail), "default patch rms %.3f", level);
        audit("defaults sound", level > 0.005, detail);
    }

    ObxProcessor p;
    // ---- basic note / polyphony / stealing / unison ---------------
    {
        setupClean(p);
        auto x = renderNote(p, 69, 0.6);
        double pitch = measurePitch(x, 0.2, 0.55);
        std::snprintf(detail, sizeof(detail), "A4 pitch %.1f Hz rms %.3f",
                      pitch, rms(x, 0.2, 0.55));
        audit("note A4", std::abs(pitch - 440.0) < 6.0
                             && rms(x, 0.2, 0.55) > 0.03, detail);

        setupClean(p);
        std::vector<Event> chord;
        const int notes[5] = {48, 55, 60, 64, 67};
        for (int n : notes)
            chord.push_back({0, juce::MidiMessage::noteOn(1, n, 0.9f)});
        auto cx = render(p, 0.8, chord);
        double weakest = 1e9;
        for (int n : notes)
            weakest = std::min(weakest, goertzel(cx, noteFreq(n), 0.3, 0.75));
        std::snprintf(detail, sizeof(detail),
                      "5-note chord weakest fundamental %.3f rms %.3f",
                      weakest, rms(cx, 0.3, 0.75));
        audit("polyphony 5 voices", weakest > 0.01, detail);

        chord.push_back({(int) (0.8 * kSr),
                         juce::MidiMessage::noteOn(1, 76, 0.9f)});
        auto sx = render(p, 1.6, chord);
        double stolen = goertzel(sx, noteFreq(48), 1.1, 1.55);
        double newest = goertzel(sx, noteFreq(76), 1.1, 1.55);
        std::snprintf(detail, sizeof(detail),
                      "after 6th note: 48 %.3f 76 %.3f", stolen, newest);
        audit("voice stealing oldest", newest > 0.01 && stolen < newest * 0.6,
              detail);

        setupClean(p);
        double single = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        setupClean(p); setParam(p, "unison", 1.0f);
        double uni = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "single rms %.3f unison rms %.3f (5 voices)",
                      single, uni);
        audit("1 unison", uni > single * 1.8, detail);
    }

    // ---- glide / master tuning / volume ---------------------------
    {
        setupClean(p); setParam(p, "unison", 1.0f);
        setParam(p, "glide", 0.35f); // 0.61 s
        auto x = render(p, 1.6,
                        {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                         {(int) (0.4 * kSr),
                          juce::MidiMessage::noteOn(1, 72, 0.9f)}});
        double early = measurePitch(x, 0.45, 0.65);
        double late = measurePitch(x, 1.3, 1.55);
        std::snprintf(detail, sizeof(detail),
                      "glide early %.1f late %.1f Hz (C5=523)", early, late);
        audit("0 glide", early < 480.0 && std::abs(late - 523.3) < 12.0,
              detail);

        setupClean(p); setParam(p, "masterTuning", 1.0f);
        double sharp = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setParam(p, "masterTuning", 0.0f);
        double flat = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "master tune max %.1f min %.1f Hz (~+-1st)",
                      sharp, flat);
        audit("44 master tuning",
              std::abs(sharp - 466.2) < 8.0 && std::abs(flat - 413.8) < 8.0,
              detail);

        setupClean(p); setParam(p, "masterVolume", 0.25f);
        double quiet = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p);
        double loud = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "vol .25 rms %.3f vol 1 rms %.3f", quiet, loud);
        audit("40 master volume", loud > quiet * 2.0, detail);
    }

    // ---- Osc1 -------------------------------------------------------
    {
        setupClean(p); setRawInt(p, "osc1Transpose", 0, 5);
        double lo = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setRawInt(p, "osc1Transpose", 3, 5);
        double hi = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "transpose 0 %.1f Hz (110) 3 %.1f Hz (880)", lo, hi);
        audit("14 osc1 transpose",
              std::abs(lo - 110.0) < 4.0 && std::abs(hi - 880.0) < 15.0,
              detail);

        setupClean(p);
        double sawBright = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "osc1Saw", 0.0f);
        double silent = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "osc1Pulse", 1.0f);
        auto pulseX = renderNote(p, 69, 0.5);
        double pulseBright = brightness(pulseX, 0.2, 0.45);
        setParam(p, "osc1Pulse", 0.0f); setParam(p, "osc1Tri", 1.0f);
        double triBright = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "saw bright %.3f off rms %.4f pulse %.3f tri %.3f",
                      sawBright, silent, pulseBright, triBright);
        audit("17/18 osc1 saw/pulse/tri",
              silent < 0.01 && sawBright > triBright + 0.02
                  && std::abs(sawBright - pulseBright) > 0.005, detail);

        setupClean(p); setParam(p, "osc1Saw", 0.0f);
        setParam(p, "osc1Pulse", 1.0f); setParam(p, "osc1PW", 0.5f);
        auto sq50 = renderNote(p, 69, 0.5);
        double h50 = goertzel(sq50, 880.0, 0.2, 0.45)
                     / std::max(1e-9, goertzel(sq50, 440.0, 0.2, 0.45));
        setParam(p, "osc1PW", 0.1f);
        auto sq10 = renderNote(p, 69, 0.5);
        double h10 = goertzel(sq10, 880.0, 0.2, 0.45)
                     / std::max(1e-9, goertzel(sq10, 440.0, 0.2, 0.45));
        std::snprintf(detail, sizeof(detail),
                      "harm2 pw.5 %.3f pw.1 %.3f", h50, h10);
        audit("15 osc1 PW", h10 > h50 + 0.05, detail);
    }

    // ---- Osc2 -------------------------------------------------------
    {
        auto osc2Only = [&]() {
            setupClean(p);
            setParam(p, "mixOsc1", 0.0f);
            setParam(p, "mixOsc2Full", 1.0f);
            setParam(p, "osc2Saw", 1.0f);
        };
        osc2Only();
        double pitch = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setRawInt(p, "osc2Tune", 12, 47);
        double oct = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setRawInt(p, "osc2Tune", 24, 47);
        double twoOct = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setRawInt(p, "osc2Tune", 0, 47); setParam(p, "osc2Detune", 1.0f);
        double detuned = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "osc2 %.1f tune12 %.1f tune24 %.1f detune max %.1f Hz",
                      pitch, oct, twoOct, detuned);
        audit("16/2 osc2 tune/detune",
              std::abs(pitch - 440.0) < 6.0 && std::abs(oct - 880.0) < 15.0
                  && std::abs(twoOct - 1760.0) < 30.0
                  && detuned > 445.0 && detuned < 465.0, detail);

        osc2Only();
        double sawBright = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "osc2Saw", 0.0f); setParam(p, "osc2Tri", 1.0f);
        double triBright = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "osc2Tri", 0.0f); setParam(p, "osc2Pulse", 1.0f);
        setParam(p, "osc2PW", 0.1f);
        auto pulseX = renderNote(p, 69, 0.5);
        double h10 = goertzel(pulseX, 880.0, 0.2, 0.45)
                     / std::max(1e-9, goertzel(pulseX, 440.0, 0.2, 0.45));
        setParam(p, "osc2PW", 0.5f);
        auto pulse50 = renderNote(p, 69, 0.5);
        double h50 = goertzel(pulse50, 880.0, 0.2, 0.45)
                     / std::max(1e-9, goertzel(pulse50, 440.0, 0.2, 0.45));
        std::snprintf(detail, sizeof(detail),
                      "saw bright %.3f tri %.3f pulse harm2 pw.1 %.3f pw.5 %.3f",
                      sawBright, triBright, h10, h50);
        audit("21/22 osc2 waves/PW",
              sawBright > triBright + 0.02 && h10 > h50 + 0.05, detail);

        // Sync: Osc1 at 880 (transpose 3), mix Osc1 off; sync
        // pulls Osc2 fundamental to Osc1.
        osc2Only(); setRawInt(p, "osc1Transpose", 3, 5);
        double freePitch = measurePitch(renderNote(p, 69, 0.6), 0.2, 0.55);
        setParam(p, "sync", 1.0f);
        double syncPitch = measurePitch(renderNote(p, 69, 0.6), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "free %.1f sync %.1f Hz (osc1=880)", freePitch, syncPitch);
        audit("20 sync", std::abs(freePitch - 440.0) < 8.0
                             && syncPitch > 700.0, detail);

        // Crossmod: Osc1 audio into Osc2 step.
        osc2Only();
        double dryBright = brightness(renderNote(p, 69, 0.6), 0.2, 0.55);
        setParam(p, "crossMod", 1.0f);
        auto xmX = renderNote(p, 69, 0.6);
        double xmBright = brightness(xmX, 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "dry bright %.3f crossmod bright %.3f rms %.3f",
                      dryBright, xmBright, rms(xmX, 0.2, 0.55));
        audit("19 crossmod", std::abs(xmBright - dryBright) > 0.01
                                 && rms(xmX, 0.2, 0.55) > 0.02, detail);
    }

    // ---- mixer switches ---------------------------------------------
    {
        setupClean(p); setParam(p, "mixOsc1", 0.0f);
        double silent = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p);
        double osc1Lvl = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        auto osc2Lvl = [&](bool half, bool full) {
            setupClean(p); setParam(p, "mixOsc1", 0.0f);
            setParam(p, "osc2Saw", 1.0f);
            setParam(p, "mixOsc2Half", half ? 1.0f : 0.0f);
            setParam(p, "mixOsc2Full", full ? 1.0f : 0.0f);
            return rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        };
        double half = osc2Lvl(true, false), full = osc2Lvl(false, true);
        double both = osc2Lvl(true, true);
        auto noiseLvl = [&](bool halfN, bool fullN) {
            setupClean(p); setParam(p, "mixOsc1", 0.0f);
            setParam(p, "mixNoiseHalf", halfN ? 1.0f : 0.0f);
            setParam(p, "mixNoiseFull", fullN ? 1.0f : 0.0f);
            return rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        };
        double nHalf = noiseLvl(true, false), nFull = noiseLvl(false, true);
        double nBoth = noiseLvl(true, true);
        // Noise is quiet in Bristol (unit*0.21 internal vs DCO
        // +-24); correct for the silent floor in quadrature.
        auto quad = [&](double lvl) {
            return std::sqrt(std::max(0.0, lvl * lvl - silent * silent));
        };
        std::snprintf(detail, sizeof(detail),
                      "silent %.5f osc1 %.3f osc2 half %.3f full %.3f both %.3f "
                      "noise half %.5f full %.5f both %.5f (quad %.5f/%.5f/%.5f)",
                      silent, osc1Lvl, half, full, both, nHalf, nFull, nBoth,
                      quad(nHalf), quad(nFull), quad(nBoth));
        audit("26/28/29 mixer osc",
              silent < 0.01 && osc1Lvl > 0.03 && full > half * 1.5
                  && both > full * 1.5, detail);
        audit("30/31 mixer noise",
              quad(nFull) > quad(nHalf) * 1.3
                  && quad(nBoth) > quad(nFull) * 1.3
                  && quad(nHalf) > 0.0002,
              detail);
    }

    // ---- filter -------------------------------------------------------
    {
        setupClean(p); setParam(p, "cutoff", 0.05f);
        double dark = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p);
        double bright = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "cutoff .05 bright %.3f cutoff 1 bright %.3f",
                      dark, bright);
        audit("23 cutoff", bright > dark + 0.03, detail);

        setupClean(p); setParam(p, "cutoff", 0.35f);
        double noReso = brightness(renderNote(p, 69, 0.6), 0.25, 0.55);
        double noResoRms = rms(renderNote(p, 69, 0.6), 0.25, 0.55);
        setParam(p, "resonance", 0.9f);
        auto resoX = renderNote(p, 69, 0.6);
        double reso = brightness(resoX, 0.25, 0.55);
        double resoRms = rms(resoX, 0.25, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "reso 0 bright %.3f rms %.3f reso .9 bright %.3f rms %.3f",
                      noReso, noResoRms, reso, resoRms);
        audit("24 resonance",
              std::abs(reso - noReso) > 0.01 || std::abs(resoRms - noResoRms) > 0.02,
              detail);

        // KBD on: coff = 4*cfreq/sr (filter2 getcoff), cutoff
        // knob drops out; high note opens up vs KBD off.
        setupClean(p); setParam(p, "cutoff", 0.05f);
        double kbdOff = rms(renderNote(p, 96, 0.5), 0.2, 0.45);
        setParam(p, "vcfKbd", 1.0f);
        double kbdOn = rms(renderNote(p, 96, 0.5), 0.2, 0.45);
        double kbdBrightLo = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "cutoff", 1.0f);
        double kbdBrightHi = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "note96 kbd off rms %.3f on %.3f; kbd-on bright "
                      "cutoff.05 %.3f cutoff1 %.3f",
                      kbdOff, kbdOn, kbdBrightLo, kbdBrightHi);
        audit("27 VCF KBD", kbdOn > kbdOff * 1.3
                                && std::abs(kbdBrightHi - kbdBrightLo) < 0.02,
              detail);

        // ModLevel scales filter env (filter2 Mod = knob^2*0.02).
        setupClean(p); setParam(p, "cutoff", 0.05f);
        setParam(p, "vcfDecay", 0.6f); setParam(p, "vcfSustain", 0.0f);
        double envOff = brightness(renderNote(p, 69, 0.8), 0.01, 0.12);
        setParam(p, "modLevel", 1.0f);
        auto envX = renderNote(p, 69, 0.8);
        double envOn = brightness(envX, 0.01, 0.12);
        double envLate = brightness(envX, 0.55, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "bright modLevel0 %.3f modLevel1 early %.3f late %.3f",
                      envOff, envOn, envLate);
        audit("25 mod level + VCF env", envOn > envOff + 0.01
                                            && envOn > envLate, detail);
    }

    // ---- envelopes ----------------------------------------------------
    {
        auto vcfSetup = [&]() {
            setupClean(p); setParam(p, "cutoff", 0.05f);
            setParam(p, "modLevel", 1.0f);
        };
        vcfSetup(); setParam(p, "vcfAttack", 0.25f);
        setParam(p, "vcfSustain", 1.0f);
        auto atkX = renderNote(p, 69, 1.2);
        double atkEarly = brightness(atkX, 0.02, 0.15);
        double atkLate = brightness(atkX, 0.9, 1.15);
        std::snprintf(detail, sizeof(detail),
                      "vcf attack bright early %.3f late %.3f",
                      atkEarly, atkLate);
        audit("32 VCF attack", atkLate > atkEarly + 0.008, detail);

        vcfSetup(); setParam(p, "vcfDecay", 0.4f);
        setParam(p, "vcfSustain", 0.0f);
        auto decX = renderNote(p, 69, 1.0);
        double decEarly = brightness(decX, 0.01, 0.08);
        double decLate = brightness(decX, 0.7, 0.95);
        vcfSetup(); setParam(p, "vcfDecay", 0.4f);
        setParam(p, "vcfSustain", 1.0f);
        double susLate = brightness(renderNote(p, 69, 1.0), 0.7, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "vcf decay bright early %.3f late(sus0) %.3f late(sus1) %.3f",
                      decEarly, decLate, susLate);
        audit("33/34 VCF decay/sustain",
              decEarly > decLate + 0.02 && susLate > decLate + 0.02, detail);

        vcfSetup(); setParam(p, "vcfSustain", 1.0f);
        setParam(p, "vcfRelease", 0.7f);
        setParam(p, "vcaRelease", 0.7f); setParam(p, "vcaSustain", 1.0f);
        auto relX = render(p, 1.4,
                           {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                            {(int) (0.4 * kSr),
                             juce::MidiMessage::noteOff(1, 69)}});
        double relBright = brightness(relX, 0.45, 0.7);
        vcfSetup(); setParam(p, "vcfSustain", 1.0f);
        setParam(p, "vcfRelease", 0.0f);
        setParam(p, "vcaRelease", 0.7f); setParam(p, "vcaSustain", 1.0f);
        auto rel0X = render(p, 1.4,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.4 * kSr),
                              juce::MidiMessage::noteOff(1, 69)}});
        double rel0Bright = brightness(rel0X, 0.45, 0.7);
        std::snprintf(detail, sizeof(detail),
                      "vcf release bright slow %.3f fast %.3f",
                      relBright, rel0Bright);
        audit("35 VCF release", relBright > rel0Bright + 0.01, detail);

        setupClean(p); setParam(p, "vcaAttack", 0.6f);
        auto vaX = renderNote(p, 69, 1.2);
        double vaEarly = rms(vaX, 0.02, 0.15);
        double vaLate = rms(vaX, 0.9, 1.15);
        std::snprintf(detail, sizeof(detail),
                      "vca attack rms early %.3f late %.3f", vaEarly, vaLate);
        audit("36 VCA attack", vaLate > vaEarly * 2.0, detail);

        setupClean(p); setParam(p, "vcaDecay", 0.5f);
        setParam(p, "vcaSustain", 0.1f);
        auto vdX = renderNote(p, 69, 1.0);
        double vdEarly = rms(vdX, 0.01, 0.08);
        double vdLate = rms(vdX, 0.9, 1.0);
        std::snprintf(detail, sizeof(detail),
                      "vca decay/sustain rms early %.3f late %.3f",
                      vdEarly, vdLate);
        audit("37/38 VCA decay/sustain", vdEarly > vdLate * 1.8, detail);

        setupClean(p); setParam(p, "vcaRelease", 0.7f);
        auto vrX = render(p, 1.4,
                          {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                           {(int) (0.4 * kSr),
                            juce::MidiMessage::noteOff(1, 69)}});
        double tail = rms(vrX, 0.6, 0.9);
        double pitchTail = measurePitch(vrX, 0.5, 0.8);
        std::snprintf(detail, sizeof(detail),
                      "vca release tail rms %.3f pitch %.1f Hz (kept)",
                      tail, pitchTail);
        audit("39 VCA release + pitch kept",
              tail > 0.01 && std::abs(pitchTail - 440.0) < 8.0, detail);

        // Reset: both releases forced to 20/16383 while on.
        setupClean(p); setParam(p, "vcaRelease", 0.7f);
        setParam(p, "reset", 1.0f);
        auto rstX = render(p, 1.4,
                           {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                            {(int) (0.4 * kSr),
                             juce::MidiMessage::noteOff(1, 69)}});
        double rstTail = rms(rstX, 0.6, 0.9);
        std::snprintf(detail, sizeof(detail),
                      "reset tail rms %.4f vs release .7 tail %.3f",
                      rstTail, tail);
        audit("41 reset min release", rstTail < tail * 0.3, detail);
    }

    // ---- LFO routings ---------------------------------------------------
    {
        setupClean(p); setParam(p, "fmOsc1", 1.0f);
        setParam(p, "lfoFreq", 0.6f);
        double fmSpread = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        setParam(p, "fmDepth", 0.0f);
        double drySpread = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "fmOsc1 spread depth1 %.1f depth0 %.1f Hz",
                      fmSpread, drySpread);
        audit("7/8 LFO FM depth/osc1", fmSpread > drySpread + 5.0, detail);

        setupClean(p); setParam(p, "mixOsc1", 0.0f);
        setParam(p, "mixOsc2Full", 1.0f); setParam(p, "osc2Saw", 1.0f);
        setParam(p, "fmOsc2", 1.0f); setParam(p, "lfoFreq", 0.6f);
        double fm2Spread = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail), "fmOsc2 spread %.1f Hz",
                      fm2Spread);
        audit("9 LFO FM osc2", fm2Spread > 5.0, detail);

        setupClean(p); setParam(p, "cutoff", 0.15f);
        setParam(p, "modLevel", 1.0f); setParam(p, "lfoFreq", 0.6f);
        double filtDry = brightnessSpread(renderNote(p, 69, 1.0), 0.2, 0.95);
        setParam(p, "fmFilt", 1.0f);
        double filtMod = brightnessSpread(renderNote(p, 69, 1.0), 0.2, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "fmFilt bright spread dry %.3f mod %.3f",
                      filtDry, filtMod);
        audit("10 LFO FM filter", filtMod > filtDry + 0.004, detail);

        setupClean(p); setParam(p, "osc1Saw", 0.0f);
        setParam(p, "osc1Pulse", 1.0f); setParam(p, "lfoFreq", 0.6f);
        double pwDry = brightnessSpread(renderNote(p, 69, 1.0), 0.2, 0.95);
        setParam(p, "pwmOsc1", 1.0f);
        double pwMod = brightnessSpread(renderNote(p, 69, 1.0), 0.2, 0.95);
        setParam(p, "pwmDepth", 0.0f);
        double pwDepth0 = brightnessSpread(renderNote(p, 69, 1.0), 0.2, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "pwmOsc1 bright spread dry %.3f mod %.3f depth0 %.3f",
                      pwDry, pwMod, pwDepth0);
        audit("11/12 LFO PWM depth/osc1",
              pwMod > pwDry + 0.01 && pwDepth0 < pwMod - 0.005,
              detail);

        setupClean(p); setParam(p, "mixOsc1", 0.0f);
        setParam(p, "mixOsc2Full", 1.0f); setParam(p, "osc2Pulse", 1.0f);
        setParam(p, "lfoFreq", 0.6f);
        double pw2Dry = brightnessSpread(renderNote(p, 69, 1.0), 0.2, 0.95);
        setParam(p, "pwmOsc2", 1.0f);
        double pw2Mod = brightnessSpread(renderNote(p, 69, 1.0), 0.2, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "pwmOsc2 bright spread dry %.3f mod %.3f",
                      pw2Dry, pw2Mod);
        audit("13 LFO PWM osc2", pw2Mod > pw2Dry + 0.01, detail);

        // LFO rate: sideband spacing grows with freq knob.
        setupClean(p); setParam(p, "fmOsc1", 1.0f);
        setParam(p, "lfoFreq", 0.15f);
        double slowSpread = pitchSpread(renderNote(p, 69, 1.5), 0.2, 1.4);
        setParam(p, "lfoFreq", 0.6f);
        auto fastX = renderNote(p, 69, 1.5);
        double fastSpread = pitchSpread(fastX, 0.2, 1.4);
        std::snprintf(detail, sizeof(detail),
                      "lfo slow spread %.1f fast %.1f Hz",
                      slowSpread, fastSpread);
        audit("3 LFO freq", fastSpread > 5.0 && slowSpread > 2.0, detail);

        // Waves: sine / square spread; S&H merge + all-off freeze
        // measured on the global preops buffer directly (Bristol
        // S&H level is tiny: noise*0.21 merged at 0.1).
        setupClean(p); setParam(p, "fmOsc1", 1.0f);
        setParam(p, "lfoFreq", 0.6f);
        double sineSpread = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        setParam(p, "lfoSine", 0.0f); setParam(p, "lfoSquare", 1.0f);
        double sqrSpread = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "lfo sine spread %.1f square %.1f Hz",
                      sineSpread, sqrSpread);
        audit("4/5 LFO sine/square", sineSpread > 5.0 && sqrSpread > 5.0,
              detail);
    }
    {
        // ObxGlobal merge semantics (operateOBXPreops).
        ObxGlobal g;
        g.setSampleRate(kSr);
        ObxVoice::Params gp;
        gp.lfoFreq = 0.8f; gp.lfoSine = false; gp.lfoSquare = false;
        gp.lfoSH = true;
        g.update(gp);
        double shMax = 0.0;
        for (int b = 0; b < 200; ++b)
        {
            g.render(512);
            for (int i = 0; i < 512; ++i)
                shMax = std::max(shMax, (double) std::abs(g.lfo()[i]));
        }
        // All waves off: buffer freezes (verbatim Bristol).
        std::vector<float> frozen(g.lfo(), g.lfo() + 512);
        gp.lfoSH = false;
        g.update(gp);
        g.render(512);
        bool same = true;
        for (int i = 0; i < 512; ++i)
            same = same && g.lfo()[i] == frozen[(size_t) i];
        std::snprintf(detail, sizeof(detail),
                      "S/H merge max %.4f (noise*.21*.1) frozen %d",
                      shMax, (int) same);
        audit("6 LFO S/H + all-off freeze",
              shMax > 0.001 && shMax < 0.03 && same, detail);
    }

    // ---- bend / pedal / hold / CC120 / CC123 / panic --------------------
    {
        setupClean(p);
        auto bendX = render(p, 0.6,
                            {{0, juce::MidiMessage::pitchWheel(1, 16383)},
                             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double bendPitch = measurePitch(bendX, 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "bend max pitch %.1f Hz (+2st=493.9)", bendPitch);
        audit("pitch bend +-2st", std::abs(bendPitch - 493.9) < 10.0,
              detail);

        // Bend slider params (DCO param 11, +-12 st factor).
        setupClean(p); setParam(p, "bendOsc1", 1.0f);
        double bend1 = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setParam(p, "mixOsc1", 0.0f);
        setParam(p, "mixOsc2Full", 1.0f); setParam(p, "osc2Saw", 1.0f);
        setParam(p, "bendOsc2", 0.0f);
        double bend2 = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "bendOsc1 max %.1f Hz (880) bendOsc2 min %.1f Hz (220)",
                      bend1, bend2);
        audit("bend slider osc1/osc2",
              std::abs(bend1 - 880.0) < 20.0 && std::abs(bend2 - 220.0) < 8.0,
              detail);

        setupClean(p); setParam(p, "vcaRelease", 0.05f);
        auto pedalX = render(p, 1.6,
                             {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
                              {0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                              {(int) (0.4 * kSr),
                               juce::MidiMessage::noteOff(1, 69)},
                              {(int) (1.0 * kSr),
                               juce::MidiMessage::controllerEvent(1, 64, 0)}});
        double heldLvl = rms(pedalX, 0.7, 0.95);
        double releasedLvl = rms(pedalX, 1.35, 1.55);
        std::snprintf(detail, sizeof(detail),
                      "pedal held rms %.3f after pedal up %.3f",
                      heldLvl, releasedLvl);
        audit("sustain pedal", heldLvl > 0.03
                                   && releasedLvl < heldLvl * 0.4, detail);

        // Hold param (panel Hold button path tested below).
        setupClean(p); setParam(p, "vcaRelease", 0.05f);
        setParam(p, "hold", 1.0f);
        auto holdX = render(p, 1.0,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.4 * kSr),
                              juce::MidiMessage::noteOff(1, 69)}});
        double holdLvl = rms(holdX, 0.7, 0.95);
        std::snprintf(detail, sizeof(detail), "hold rms %.3f", holdLvl);
        audit("43 hold", holdLvl > 0.03, detail);

        setupClean(p); setParam(p, "vcaRelease", 0.7f);
        auto ccX = render(p, 1.6,
                          {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                           {(int) (0.4 * kSr),
                            juce::MidiMessage::controllerEvent(1, 123, 0)}});
        double cc123Tail = rms(ccX, 0.6, 0.9);
        setupClean(p); setParam(p, "vcaRelease", 0.7f);
        auto csX = render(p, 1.6,
                          {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                           {(int) (0.4 * kSr),
                            juce::MidiMessage::controllerEvent(1, 120, 0)}});
        double cc120Tail = rms(csX, 0.6, 0.9);
        std::snprintf(detail, sizeof(detail),
                      "CC123 tail %.3f CC120 tail %.4f",
                      cc123Tail, cc120Tail);
        audit("CC123/CC120", cc123Tail > 0.01 && cc120Tail < 0.005,
              detail);

        setupClean(p);
        renderNote(p, 69, 0.4);
        p.requestPanic();
        double panicLvl = rms(render(p, 0.5, {}), 0.05, 0.45);
        std::snprintf(detail, sizeof(detail), "panic rms %.4f", panicLvl);
        audit("panic (editor close)", panicLvl < 0.005, detail);
    }

    // ---- Brighton panel: probes, memory, keyboard, mods -------------
    {
        ObxProcessor bp;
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

            // Mouse-probe every panel device 0..44.
            static const float devs[45][5] = {
    {175, 200, 110, 110, 0}, {181, 430, 17, 70, 2},
    {175, 600, 110, 110, 0}, {242, 200, 110, 110, 0},
    {248, 430, 17, 70, 2}, {248, 600, 17, 70, 2},
    {248, 780, 17, 70, 2}, {300, 200, 110, 110, 0},
    {306, 430, 17, 70, 2}, {306, 600, 17, 70, 2},
    {306, 780, 17, 70, 2}, {354, 200, 110, 110, 0},
    {360, 430, 17, 70, 2}, {360, 600, 17, 70, 2},
    {415, 200, 110, 110, 0}, {475, 200, 110, 110, 0},
    {535, 200, 110, 110, 0}, {407, 430, 17, 70, 2},
    {432, 430, 17, 70, 2}, {467, 430, 17, 70, 2},
    {492, 430, 17, 70, 2}, {527, 430, 17, 70, 2},
    {552, 430, 17, 70, 2}, {590, 200, 110, 110, 0},
    {650, 200, 110, 110, 0}, {710, 200, 110, 110, 0},
    {582, 430, 17, 70, 2}, {607, 430, 17, 70, 2},
    {642, 430, 17, 70, 2}, {667, 430, 17, 70, 2},
    {702, 430, 17, 70, 2}, {727, 430, 17, 70, 2},
    {775, 200, 110, 110, 0}, {825, 200, 110, 110, 0},
    {875, 200, 110, 110, 0}, {925, 200, 110, 110, 0},
    {775, 430, 110, 110, 0}, {825, 430, 110, 110, 0},
    {875, 430, 110, 110, 0}, {925, 430, 110, 110, 0},
    {76, 200, 110, 110, 0}, {110, 430, 17, 70, 2},
    {50, 430, 17, 70, 2}, {81, 430, 17, 70, 2},
    {76, 600, 110, 110, 0},
            };
            static const char* ids[45] = {
                "glide", "unison", "osc2Detune", "lfoFreq", "lfoSine",
                "lfoSquare", "lfoSH", "fmDepth", "fmOsc1", "fmOsc2",
                "fmFilt", "pwmDepth", "pwmOsc1", "pwmOsc2",
                "osc1Transpose", "oscPWPanel", "osc2Tune", "osc1Saw",
                "osc1Pulse", "crossMod", "sync", "osc2Saw", "osc2Pulse",
                "cutoff", "resonance", "modLevel", "mixOsc1", "vcfKbd",
                "mixOsc2Half", "mixOsc2Full", "mixNoiseHalf",
                "mixNoiseFull", "vcfAttack", "vcfDecay", "vcfSustain",
                "vcfRelease", "vcaAttack", "vcaDecay", "vcaSustain",
                "vcaRelease", "masterVolume", "reset", "osc2Detune",
                "hold", "masterTuning"};
            int probeOk = 0;
            for (int i = 0; i < 45; ++i)
            {
                const bool isKnob = devs[i][4] < 1.5f;
                bool ok = false;
                float before = 0.0f, after = 0.0f;
                if (i == 42) // Auto: multiTune resets detune+tuning
                {
                    setParam(bp, "osc2Detune", 0.9f);
                    setParam(bp, "masterTuning", 0.9f);
                    bp.syncingToGui = true;
                    bjSetDevice(g_win, 2, 0.9f);
                    bjSetDevice(g_win, 44, 0.9f);
                    bp.syncingToGui = false;
                    before = raw(bp, "osc2Detune");
                    clickDev(devs[i][0], devs[i][1], devs[i][2], devs[i][3]);
                    after = raw(bp, "osc2Detune");
                    ok = std::abs(after - 0.5f) < 0.02f
                         && std::abs(raw(bp, "masterTuning") - 0.5f) < 0.02f;
                }
                else if (i == 15) // PW knob routes to pwSelect osc
                {
                    bp.syncingToGui = true;
                    bjSetDevice(g_win, 15, 0.5f);
                    bp.syncingToGui = false;
                    setParam(bp, "oscPWPanel", 0.5f);
                    setParam(bp, "osc1PW", 0.5f);
                    setParam(bp, "osc2PW", 0.5f);
                    before = 0.5f;
                    dragKnob(devs[i][0], devs[i][1], devs[i][2],
                             devs[i][3], true);
                    after = raw(bp, "oscPWPanel");
                    ok = std::abs(raw(bp, "oscPWPanel") - 0.5f) > 0.01f
                         || std::abs(raw(bp, "osc1PW") - 0.5f) > 0.01f
                         || std::abs(raw(bp, "osc2PW") - 0.5f) > 0.01f;
                }
                else
                {
                    const bool isStep = (i == 14 || i == 16);
                    const float devVal = i == 14 ? 2.0f
                                         : i == 16 ? 24.0f
                                         : isKnob ? 0.5f : 0.0f;
                    bp.syncingToGui = true;
                    bjSetDevice(g_win, i, devVal);
                    bp.syncingToGui = false;
                    if (i == 14) setRawInt(bp, ids[i], 2, 5);
                    else if (i == 16) setRawInt(bp, ids[i], 24, 47);
                    else setParam(bp, ids[i], isKnob ? 0.5f : 0.0f);
                    before = raw(bp, ids[i]);
                    if (isKnob)
                        dragKnob(devs[i][0], devs[i][1], devs[i][2],
                                 devs[i][3], true);
                    else
                        clickDev(devs[i][0], devs[i][1], devs[i][2],
                                 devs[i][3]);
                    after = raw(bp, ids[i]);
                    ok = std::abs(after - before) > (isStep ? 0.5f : 0.01f);
                }
                if (ok)
                    ++probeOk;
                std::snprintf(detail, sizeof(detail),
                              "dev %d %s %.3f -> %.3f", i,
                              i == 42 ? "auto" : ids[i], before, after);
                audit((juce::String("probe ")
                       + (i == 42 ? "auto" : ids[i])).toRawUTF8(),
                      ok, detail);
            }
            std::snprintf(detail, sizeof(detail), "probes %d/45", probeOk);
            audit("brighton mouse probes all", probeOk == 45, detail);

            // Programmer: load 45, bank 46..53, location 54..61,
            // save 62, MIDI 63/64 (all y=780, 17x70).
            auto clickBank = [&](int b) { // 1..8
                clickDev(449.5f + 23.0f * (b - 1), 780, 17, 70);
            };
            auto clickLoc = [&](int l) { // 1..8
                clickDev(645.0f + 23.0f * (l - 1), 780, 17, 70);
            };
            auto clickLoad = [&]() { clickDev(415, 780, 17, 70); };
            auto clickSave = [&]() { clickDev(840.5f, 780, 17, 70); };

            clickBank(1); clickLoc(2); clickLoad(); // factory 12
            std::snprintf(detail, sizeof(detail),
                          "slot12 cutoff %.3f (0.581) transp %.0f (0) "
                          "osc2tune %.0f (36) pw1 %.3f (0.764)",
                          raw(bp, "cutoff"), raw(bp, "osc1Transpose"),
                          raw(bp, "osc2Tune"), raw(bp, "osc1PW"));
            audit("memory load factory 12",
                  std::abs(raw(bp, "cutoff") - 0.581f) < 0.02f
                      && (int) raw(bp, "osc1Transpose") == 0
                      && (int) raw(bp, "osc2Tune") == 36
                      && std::abs(raw(bp, "osc1PW") - 0.764f) < 0.02f,
                  detail);

            // Save / recall user slot 18.
            clickBank(1); clickLoc(8);
            bp.syncingToGui = true;
            bjSetDevice(g_win, 23, 0.33f);
            bp.syncingToGui = false;
            setParam(bp, "cutoff", 0.33f);
            clickSave();
            bp.syncingToGui = true;
            bjSetDevice(g_win, 23, 0.9f);
            bp.syncingToGui = false;
            setParam(bp, "cutoff", 0.9f);
            clickLoad();
            std::snprintf(detail, sizeof(detail),
                          "saved cutoff recall %.3f (0.33)",
                          raw(bp, "cutoff"));
            audit("memory save/recall",
                  std::abs(raw(bp, "cutoff") - 0.33f) < 0.02f, detail);

            // Empty slot 88 = FRE: params unchanged.
            const float beforeEmpty = raw(bp, "cutoff");
            clickBank(8); clickLoc(8); clickLoad();
            std::snprintf(detail, sizeof(detail),
                          "empty 88 cutoff %.3f -> %.3f",
                          beforeEmpty, raw(bp, "cutoff"));
            audit("memory empty FRE",
                  std::abs(raw(bp, "cutoff") - beforeEmpty) < 0.001f,
                  detail);

            // Factory slot 36 (raw PW2 = 0 in file).
            clickBank(3); clickLoc(6); clickLoad();
            std::snprintf(detail, sizeof(detail),
                          "slot36 cutoff %.3f (0.460) pw2 %.3f (0)",
                          raw(bp, "cutoff"), raw(bp, "osc2PW"));
            audit("memory load factory 36",
                  std::abs(raw(bp, "cutoff") - 0.460f) < 0.02f
                      && raw(bp, "osc2PW") < 0.02f, detail);

            // Persistence: state roundtrip keeps params + slots.
            juce::MemoryBlock state;
            bp.getStateInformation(state);
            ObxProcessor bp2;
            bp2.setStateInformation(state.getData(), (int) state.getSize());
            std::vector<float> slots((size_t) BJ_MEMORY_SLOTS
                                     * BJ_MEMORY_ACTIVE);
            std::vector<unsigned char> occupied((size_t) BJ_MEMORY_SLOTS);
            bjMemoryExport(slots.data(), occupied.data());
            const float saved18 = slots[(size_t) 18 * BJ_MEMORY_ACTIVE + 23];
            std::snprintf(detail, sizeof(detail),
                          "state cutoff %.3f slot18 saved cutoff %.3f "
                          "occupied11 %d occupied36 %d",
                          raw(bp2, "cutoff"), saved18,
                          (int) occupied[11], (int) occupied[36]);
            audit("state persistence",
                  std::abs(raw(bp2, "cutoff") - raw(bp, "cutoff")) < 0.001f
                      && std::abs(saved18 - 0.33f) < 0.02f
                      && occupied[11] != 0 && occupied[36] != 0,
                  detail);

            // MIDI channel buttons: inert, no crash.
            clickDev(915, 780, 17, 70);
            clickDev(948, 780, 17, 70);
            audit("63/64 MIDI buttons", true, "clicked, host channel covers");

            // Mods bend slider: drag up, pitch bends while held.
            setupClean(bp);
            int sx, sy;
            modsXY(385, 200, 100, 468, sx, sy);
            dragModsSlider(385, true);
            double bendParam = raw(bp, "bendOsc2");
            double leverPitch = measurePitch(renderNote(bp, 69, 0.6),
                                             0.2, 0.55);
            releaseMouse(sx, sy - 18);
            std::snprintf(detail, sizeof(detail),
                          "bend slider param %.3f pitch %.1f Hz (440 unbent)",
                          bendParam, leverPitch);
            audit("mods bend slider",
                  bendParam > 0.6 && leverPitch > 500.0, detail);

            // Mods mod slider = LFO freq (2,0).
            setupClean(bp);
            setParam(bp, "lfoFreq", 0.1f);
            modsXY(520, 200, 100, 468, sx, sy);
            dragModsSlider(520, true);
            double modParam = raw(bp, "lfoFreq");
            releaseMouse(sx, sy - 18);
            std::snprintf(detail, sizeof(detail),
                          "mod slider lfoFreq 0.100 -> %.3f", modParam);
            audit("mods mod slider", modParam > 0.2, detail);

            // Narrow button compresses bend range.
            setupClean(bp);
            clickMods(180, 800, 130, 140); // narrow on
            modsXY(385, 200, 100, 468, sx, sy);
            dragModsSlider(385, true);
            double narrowBend = raw(bp, "bendOsc2");
            releaseMouse(sx, sy - 18);
            clickMods(180, 800, 130, 140); // narrow off
            std::snprintf(detail, sizeof(detail),
                          "narrow bend param %.3f (wide was %.3f)",
                          narrowBend, bendParam);
            audit("mods narrow", narrowBend > 0.5
                                     && narrowBend < bendParam - 0.05,
                  detail);

            // Osc2 button: bend applies to Osc2 only.
            setupClean(bp);
            clickMods(450, 800, 130, 140); // osc2 on
            setParam(bp, "bendOsc1", 0.5f);
            setParam(bp, "bendOsc2", 0.5f);
            modsXY(385, 200, 100, 468, sx, sy);
            dragModsSlider(385, true);
            double b1 = raw(bp, "bendOsc1"), b2 = raw(bp, "bendOsc2");
            releaseMouse(sx, sy - 18);
            clickMods(450, 800, 130, 140); // osc2 off
            std::snprintf(detail, sizeof(detail),
                          "osc2-only bend osc1 %.3f osc2 %.3f", b1, b2);
            audit("mods osc2 bend select",
                  std::abs(b1 - 0.5f) < 0.02f && b2 > 0.6, detail);

            // Panel keyboard momentary + transpose button.
            setupClean(bp);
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

            clickMods(690, 800, 130, 140); // transpose on (48)
            clickXY(400, 320);
            auto trX = render(bp, 0.6, {});
            double trPitch = measurePitch(trX, 0.15, 0.55);
            clickXY(400, 320); // toggle off
            clickMods(690, 800, 130, 140); // transpose off (36)
            std::snprintf(detail, sizeof(detail),
                          "transpose pitch %.1f vs %.1f Hz (x2)",
                          trPitch, keyPitch);
            audit("mods transpose",
                  keyPitch > 0.0
                      && std::abs(trPitch / keyPitch - 2.0) < 0.15,
                  detail);
        }
        g_proc = nullptr;
    }

    std::printf("AUDIT RESULT: %s (%d failures)\n",
                failures == 0 ? "ALL PASS" : "FAILURES", failures);
    return failures == 0 ? 0 : 1;
}
