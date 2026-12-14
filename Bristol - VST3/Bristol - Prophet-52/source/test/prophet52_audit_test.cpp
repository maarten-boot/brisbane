// prophet52_audit_test.cpp — Bristol - Prophet-52 audit.
// Every Brighton panel device: dispatch (real Brighton mouse probe)
// -> APVTS parameter -> measured DSP effect. Bristol originals
// (brightonProphet52.c / bristolprophet.c / dimensionD.c /
// prophet5211.mem) are ground
// truth. Run from the synth folder so bitmaps/ is found:
//   ./BristolProphet52Tests [bitmapRoot]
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
static std::vector<float> render(ProphetProcessor& p, double seconds,
                                 std::vector<Event> events);
static void setParam(ProphetProcessor& p, const char* id, float norm)
{
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, norm));
}
static void setRawInt(ProphetProcessor& p, const char* id, int v, int hi)
{
    setParam(p, id, (float) v / (float) hi);
}
static float raw(ProphetProcessor& p, const char* id)
{
    return p.apvts.getRawParameterValue(id)->load();
}
// Clean baseline: Osc A ramp only at 1x, filter open, sustain 1,
// all mod destinations off, mod wheel down.
static void setupClean(ProphetProcessor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    const char* floats[] = {
        "polyModFilt", "polyModOscB", "wheelMix", "glide", "mixB",
        "mixNoise", "resonance", "vcfEnv",
        // Chorus gain 0: dimensionD dry path (1.5x, L == R).
        "chorusSpeed", "chorusDepth", "chorusPhase", "chorusGain"};
    for (auto* id : floats)
        setParam(p, id, 0.0f);
    const char* off[] = {
        "pmFreqA", "pmPwA", "pmFilter", "lfoRamp", "lfoSquare",
        "wmFreqA", "wmFreqB", "wmPwA", "wmPwB", "wmFilter",
        "oscAPulse", "oscASync", "oscBTri", "oscBPulse", "oscBLfo",
        "unison", "vcfKbd", "a440"};
    for (auto* id : off)
        setParam(p, id, 0.0f);
    const char* on[] = {"lfoTri", "oscARamp", "oscBRamp", "oscBKbd"};
    for (auto* id : on)
        setParam(p, id, 1.0f);
    setRawInt(p, "oscATranspose", 2, 5);
    setRawInt(p, "oscBTranspose", 2, 5);
    setParam(p, "oscAPW", 0.5f);
    setParam(p, "oscBPW", 0.5f);
    setParam(p, "oscBTune", 0.5f);
    setParam(p, "lfoFreq", 0.3f);
    setParam(p, "mixA", 1.0f);
    setParam(p, "cutoff", 1.0f);
    setParam(p, "vcfAttack", 0.0f);
    setParam(p, "vcfDecay", 0.1f);
    setParam(p, "vcfSustain", 1.0f);
    setParam(p, "vcfRelease", 0.1f);
    setParam(p, "vcaAttack", 0.0f);
    setParam(p, "vcaDecay", 0.1f);
    setParam(p, "vcaSustain", 1.0f);
    setParam(p, "vcaRelease", 0.1f);
    setParam(p, "masterTuning", 0.5f);
    setParam(p, "masterVolume", 1.0f);
    // Release held notes, wheel down, bend centred; let envelopes
    // finish so the next note retriggers from rest.
    render(p, 0.6, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 1, 0)},
                    {0, juce::MidiMessage::pitchWheel(1, 8192)}});
}
static std::vector<float> render(ProphetProcessor& p, double seconds,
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
static std::vector<float> renderNote(ProphetProcessor& p, int note,
                                     double seconds)
{
    return render(p, seconds,
                  {{0, juce::MidiMessage::noteOn(1, note, 0.9f)}});
}
static void renderStereo(ProphetProcessor& p, double seconds,
                         std::vector<Event> events,
                         std::vector<float>& left,
                         std::vector<float>& right)
{
    const int total = (int) (seconds * kSr);
    left.clear(); right.clear();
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
        right.insert(right.end(), buf.getReadPointer(1),
                     buf.getReadPointer(1) + n);
        pos += n;
    }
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
static double noteFreq(int note)
{
    return 440.0 * std::pow(2.0, (note - 69) / 12.0);
}

// Brighton panel probe -------------------------------------------------
static void* g_win = nullptr;
static ProphetProcessor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
        g_proc->handleBrightonMsg(controller, oper, value);
}
// Device centre in window pixels. Brighton panel 0 at (11,7),
// 730x167 px (15,25,970,540 in 1000-scale, window 753x310);
// device ax=relx*730/1000, ay=rely*167/1000, and the
// rotary configure shrinks its hit box to a min(w,h) square.
static void devXY(float relx, float rely, float relw, float relh,
                  int& x, int& y)
{
    double aw = relw * 730.0 / 1000.0, ah = relh * 167.0 / 1000.0;
    if (relw > 50.0f) { const double m = std::min(aw, ah); aw = ah = m; }
    x = (int) (11.0 + relx * 730.0 / 1000.0 + aw / 2.0);
    y = (int) (7.0 + rely * 167.0 / 1000.0 + ah / 2.0);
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

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRoot = argc > 1 ? argv[1] : ".";
    char detail[256];

    // ---- defaults = prophet5211.mem -------------------------------
    {
        ProphetProcessor p;
        bool ok = std::abs(raw(p, "polyModFilt") - 1.0f) < 0.01f
                  && std::abs(raw(p, "polyModOscB") - 0.0f) < 0.01f
                  && raw(p, "pmFreqA") < 0.5f && raw(p, "pmPwA") > 0.5f
                  && raw(p, "pmFilter") > 0.5f
                  && std::abs(raw(p, "lfoFreq") - 0.2205f) < 0.01f
                  && raw(p, "lfoTri") > 0.5f
                  && (int) raw(p, "oscATranspose") == 1
                  && (int) raw(p, "oscBTranspose") == 1
                  && raw(p, "oscARamp") < 0.5f && raw(p, "oscAPulse") > 0.5f
                  && raw(p, "oscBKbd") > 0.5f
                  && std::abs(raw(p, "cutoff") - 0.0f) < 0.01f
                  && std::abs(raw(p, "resonance") - 0.9449f) < 0.01f
                  && std::abs(raw(p, "masterVolume") - 0.9544f) < 0.01f
                  && std::abs(raw(p, "chorusSpeed") - 0.0551f) < 0.01f
                  && std::abs(raw(p, "chorusDepth") - 0.5399f) < 0.01f
                  && std::abs(raw(p, "chorusPhase") - 0.0551f) < 0.01f
                  && std::abs(raw(p, "chorusGain") - 0.5591f) < 0.01f;
        std::snprintf(detail, sizeof(detail),
                      "pmFilt %.3f cutoff %.3f reso %.3f vol %.3f",
                      raw(p, "polyModFilt"), raw(p, "cutoff"),
                      raw(p, "resonance"), raw(p, "masterVolume"));
        audit("defaults prophet5211.mem", ok, detail);
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
        double level = rms(renderNote(p, 69, 0.8), 0.3, 0.75);
        std::snprintf(detail, sizeof(detail), "default patch rms %.3f", level);
        audit("defaults sound", level > 0.005, detail);
    }

    ProphetProcessor p;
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

        // 6th note steals the oldest voice (48).
        chord.push_back({(int) (0.8 * kSr),
                         juce::MidiMessage::noteOn(1, 76, 0.9f)});
        auto sx = render(p, 1.6, chord);
        double stolen = goertzel(sx, noteFreq(48), 1.1, 1.55);
        double newest = goertzel(sx, noteFreq(76), 1.1, 1.55);
        std::snprintf(detail, sizeof(detail),
                      "after 6th note: 48 %.3f 76 %.3f", stolen, newest);
        audit("voice stealing oldest", newest > 0.01 && stolen < newest * 0.6,
              detail);

        setupClean(p); setParam(p, "mixA", 0.2f);
        double single = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        setupClean(p); setParam(p, "mixA", 0.2f);
        setParam(p, "unison", 1.0f);
        double uni = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "single rms %.3f unison rms %.3f (5 voices)",
                      single, uni);
        audit("29 unison", uni > single * 1.8, detail);
    }

    // ---- glide (unison retrigger) / master tuning / volume --------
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
        audit("28 glide", early < 480.0 && std::abs(late - 523.3) < 12.0,
              detail);

        setupClean(p); setParam(p, "masterTuning", 1.0f);
        double sharp = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setParam(p, "masterTuning", 0.0f);
        double flat = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "master tune max %.1f min %.1f Hz (~+-1st)",
                      sharp, flat);
        audit("45 master tuning",
              std::abs(sharp - 466.2) < 8.0 && std::abs(flat - 413.8) < 8.0,
              detail);

        setupClean(p); setParam(p, "masterVolume", 0.25f);
        double quiet = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p);
        double loud = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "vol .25 rms %.3f vol 1 rms %.3f", quiet, loud);
        audit("46 master volume", loud > quiet * 2.0, detail);
    }

    // ---- Osc A ------------------------------------------------------
    {
        setupClean(p); setRawInt(p, "oscATranspose", 0, 5);
        double lo = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setRawInt(p, "oscATranspose", 3, 5);
        double hi = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "transpose 0 %.1f Hz (110) 3 %.1f Hz (880)", lo, hi);
        audit("15 oscA transpose",
              std::abs(lo - 110.0) < 4.0 && std::abs(hi - 880.0) < 15.0,
              detail);

        setupClean(p);
        double rampBright = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setParam(p, "oscARamp", 0.0f);
        double silent = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "oscAPulse", 1.0f);
        auto pulseX = renderNote(p, 69, 0.5);
        double pulseBright = brightness(pulseX, 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "ramp bright %.3f off rms %.4f pulse bright %.3f",
                      rampBright, silent, pulseBright);
        audit("16/17 oscA ramp/pulse",
              silent < 0.01 && std::abs(rampBright - pulseBright) > 0.005,
              detail);

        setupClean(p); setParam(p, "oscARamp", 0.0f);
        setParam(p, "oscAPulse", 1.0f); setParam(p, "oscAPW", 0.5f);
        auto sq50 = renderNote(p, 69, 0.5);
        double h50 = goertzel(sq50, 880.0, 0.2, 0.45)
                     / std::max(1e-9, goertzel(sq50, 440.0, 0.2, 0.45));
        setParam(p, "oscAPW", 0.1f);
        auto sq10 = renderNote(p, 69, 0.5);
        double h10 = goertzel(sq10, 880.0, 0.2, 0.45)
                     / std::max(1e-9, goertzel(sq10, 440.0, 0.2, 0.45));
        std::snprintf(detail, sizeof(detail),
                      "harm2 pw.5 %.3f pw.1 %.3f", h50, h10);
        audit("18 oscA PW", h10 > h50 + 0.05, detail);

        // Sync: osc B at 880 (transpose 3), mix B off; sync pulls
        // osc A fundamental to osc B.
        setupClean(p); setRawInt(p, "oscBTranspose", 3, 5);
        double freePitch = measurePitch(renderNote(p, 69, 0.6), 0.2, 0.55);
        setParam(p, "oscASync", 1.0f);
        double syncPitch = measurePitch(renderNote(p, 69, 0.6), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "free %.1f sync %.1f Hz (B=880)", freePitch, syncPitch);
        audit("19 oscA sync",
              std::abs(freePitch - 440.0) < 8.0 && syncPitch > 700.0,
              detail);
    }

    // ---- Osc B ------------------------------------------------------
    {
        setupClean(p); setParam(p, "mixA", 0.0f); setParam(p, "mixB", 1.0f);
        double pitch = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setRawInt(p, "oscBTranspose", 3, 5);
        double hi = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setRawInt(p, "oscBTranspose", 2, 5); setParam(p, "oscBTune", 1.0f);
        double tuned = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "oscB %.1f transp3 %.1f tune max %.1f Hz (+7st)",
                      pitch, hi, tuned);
        audit("20/21 oscB transpose/tune",
              std::abs(pitch - 440.0) < 6.0 && std::abs(hi - 880.0) < 15.0
                  && std::abs(tuned - 659.3) < 15.0,
              detail);

        setupClean(p); setParam(p, "mixA", 0.0f); setParam(p, "mixB", 1.0f);
        double rampBright = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "oscBRamp", 0.0f); setParam(p, "oscBTri", 1.0f);
        double triBright = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "oscBTri", 0.0f); setParam(p, "oscBPulse", 1.0f);
        setParam(p, "oscBPW", 0.1f);
        auto pulseX = renderNote(p, 69, 0.5);
        double h10 = goertzel(pulseX, 880.0, 0.2, 0.45)
                     / std::max(1e-9, goertzel(pulseX, 440.0, 0.2, 0.45));
        setParam(p, "oscBPW", 0.5f);
        auto pulse50 = renderNote(p, 69, 0.5);
        double h50 = goertzel(pulse50, 880.0, 0.2, 0.45)
                     / std::max(1e-9, goertzel(pulse50, 440.0, 0.2, 0.45));
        std::snprintf(detail, sizeof(detail),
                      "ramp bright %.3f tri %.3f pulse harm2 pw.1 %.3f pw.5 %.3f",
                      rampBright, triBright, h10, h50);
        audit("22/23/24/25 oscB waves/PW",
              rampBright > triBright + 0.02 && h10 > h50 + 0.05, detail);

        // KBD off: fixed 0.1 step; transpose 5 => 0.1*sr/1024*8
        // ~= 34.5 Hz regardless of note.
        setupClean(p); setParam(p, "mixA", 0.0f); setParam(p, "mixB", 1.0f);
        setParam(p, "oscBKbd", 0.0f); setRawInt(p, "oscBTranspose", 5, 5);
        auto fixed60 = renderNote(p, 60, 0.8);
        auto fixed72 = renderNote(p, 72, 0.8);
        double g60 = goertzel(fixed60, 34.5, 0.3, 0.75);
        double g72 = goertzel(fixed72, 34.5, 0.3, 0.75);
        double noteG = goertzel(fixed72, noteFreq(72), 0.3, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "kbd off goertzel34.5 note60 %.3f note72 %.3f note72fund %.3f",
                      g60, g72, noteG);
        audit("27 oscB KBD off fixed", g60 > 0.01 && g72 > 0.01
                                          && noteG < g72,
              detail);

        setupClean(p); setParam(p, "mixA", 0.0f); setParam(p, "mixB", 1.0f);
        setParam(p, "oscBLfo", 1.0f);
        double lfoPitch = measurePitch(renderNote(p, 69, 0.8), 0.3, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "oscB LFO pitch %.1f Hz (440/4=110)", lfoPitch);
        audit("26 oscB LFO /4", std::abs(lfoPitch - 110.0) < 4.0, detail);
    }

    // ---- mixer --------------------------------------------------------
    {
        setupClean(p); setParam(p, "mixA", 0.0f);
        double silent = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "mixB", 1.0f);
        double bLvl = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setParam(p, "mixA", 0.0f); setParam(p, "mixNoise", 1.0f);
        double nLvl = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p);
        double aLvl = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "silent %.4f mixA %.3f mixB %.3f mixNoise %.3f",
                      silent, aLvl, bLvl, nLvl);
        audit("30/31/32 mixer", silent < 0.01 && aLvl > 0.03
                                    && bLvl > 0.03 && nLvl > 0.01,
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
        audit("33 cutoff", bright > dark + 0.03, detail);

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
        audit("34 resonance",
              std::abs(reso - noReso) > 0.01 || std::abs(resoRms - noResoRms) > 0.02,
              detail);

        // Key tracking: high note, low cutoff; KBD on (0.5) opens
        // the filter with pitch.
        setupClean(p); setParam(p, "cutoff", 0.05f);
        double kbdOff = rms(renderNote(p, 96, 0.5), 0.2, 0.45);
        setParam(p, "vcfKbd", 1.0f);
        double kbdOn = rms(renderNote(p, 96, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "note96 cutoff.1 kbd off rms %.3f on %.3f",
                      kbdOff, kbdOn);
        audit("36 VCF KBD", kbdOn > kbdOff * 1.3, detail);

        // VCF env reaches cutoff only via PolyMod-Filt (Bristol);
        // VCF-Env scales that path.
        setupClean(p); setParam(p, "cutoff", 0.05f);
        setParam(p, "vcfDecay", 0.6f); setParam(p, "vcfSustain", 0.0f);
        double envOff = brightness(renderNote(p, 69, 0.8), 0.01, 0.12);
        setParam(p, "pmFilter", 1.0f); setParam(p, "polyModFilt", 0.5f);
        setParam(p, "vcfEnv", 1.0f);
        auto envX = renderNote(p, 69, 0.8);
        double envOn = brightness(envX, 0.01, 0.12);
        double envLate = brightness(envX, 0.55, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "bright envOff %.3f pmFilt early %.3f late %.3f",
                      envOff, envOn, envLate);
        audit("35/4/0 VCF env via PolyMod",
              envOn > envOff + 0.008 && envOn > envLate, detail);
    }

    // ---- envelopes ------------------------------------------------------
    {
        // VCF ADSR through PolyMod filter brightness.
        auto vcfSetup = [&]() {
            setupClean(p); setParam(p, "cutoff", 0.05f);
            setParam(p, "pmFilter", 1.0f); setParam(p, "polyModFilt", 0.5f);
            setParam(p, "vcfEnv", 1.0f);
        };
        vcfSetup(); setParam(p, "vcfAttack", 0.6f);
        setParam(p, "vcfSustain", 1.0f);
        auto atkX = renderNote(p, 69, 1.2);
        double atkEarly = brightness(atkX, 0.02, 0.15);
        double atkLate = brightness(atkX, 0.9, 1.15);
        std::snprintf(detail, sizeof(detail),
                      "vcf attack bright early %.3f late %.3f",
                      atkEarly, atkLate);
        audit("37 VCF attack", atkLate > atkEarly + 0.008, detail);

        vcfSetup(); setParam(p, "vcfDecay", 0.15f);
        setParam(p, "vcfSustain", 0.0f);
        auto decX = renderNote(p, 69, 1.0);
        double decEarly = brightness(decX, 0.02, 0.15);
        double decLate = brightness(decX, 0.7, 0.95);
        vcfSetup(); setParam(p, "vcfDecay", 0.15f);
        setParam(p, "vcfSustain", 1.0f);
        double susLate = brightness(renderNote(p, 69, 1.0), 0.7, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "vcf decay bright early %.3f late(sus0) %.3f late(sus1) %.3f",
                      decEarly, decLate, susLate);
        audit("38/39 VCF decay/sustain",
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
        audit("40 VCF release", relBright > rel0Bright + 0.01, detail);

        setupClean(p); setParam(p, "vcaAttack", 0.6f);
        auto vaX = renderNote(p, 69, 1.2);
        double vaEarly = rms(vaX, 0.02, 0.15);
        double vaLate = rms(vaX, 0.9, 1.15);
        std::snprintf(detail, sizeof(detail),
                      "vca attack rms early %.3f late %.3f", vaEarly, vaLate);
        audit("41 VCA attack", vaLate > vaEarly * 2.0, detail);

        setupClean(p); setParam(p, "vcaDecay", 0.5f);
        setParam(p, "vcaSustain", 0.1f);
        auto vdX = renderNote(p, 69, 1.0);
        double vdEarly = rms(vdX, 0.01, 0.08);
        double vdLate = rms(vdX, 0.9, 1.0);
        std::snprintf(detail, sizeof(detail),
                      "vca decay/sustain rms early %.3f late %.3f",
                      vdEarly, vdLate);
        audit("42/43 VCA decay/sustain", vdEarly > vdLate * 1.8, detail);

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
        audit("44 VCA release + pitch kept",
              tail > 0.01 && std::abs(pitchTail - 440.0) < 8.0, detail);
    }

    // ---- PolyMod destinations -------------------------------------------
    {
        // Freq A from filter env: pitch sweeps down as env decays.
        setupClean(p); setParam(p, "pmFreqA", 1.0f);
        setParam(p, "polyModFilt", 0.3f); setParam(p, "polyModOscB", 0.0f);
        setParam(p, "vcfDecay", 0.3f); setParam(p, "vcfSustain", 0.0f);
        auto pmX = renderNote(p, 69, 1.0);
        double pmEarly = measurePitch(pmX, 0.02, 0.2);
        double pmLate = measurePitch(pmX, 0.7, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "pmFreqA env pitch early %.1f late %.1f Hz",
                      pmEarly, pmLate);
        audit("2/0 PolyMod freqA env", pmEarly > pmLate + 30.0, detail);

        // Freq A from osc B audio (FM): brightness/sidebands jump.
        setupClean(p);
        double dryBright = brightness(renderNote(p, 69, 0.6), 0.2, 0.55);
        setParam(p, "pmFreqA", 1.0f); setParam(p, "polyModOscB", 1.0f);
        setParam(p, "polyModFilt", 0.0f);
        double fmBright = brightness(renderNote(p, 69, 0.6), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "pmFreqA oscB bright dry %.3f fm %.3f",
                      dryBright, fmBright);
        audit("1 PolyMod oscB FM", std::abs(fmBright - dryBright) > 0.002,
              detail);

        // PW A from env+oscB: pulse brightness changes vs off.
        setupClean(p); setParam(p, "oscARamp", 0.0f);
        setParam(p, "oscAPulse", 1.0f);
        double pwDry = brightness(renderNote(p, 69, 0.6), 0.2, 0.55);
        setParam(p, "pmPwA", 1.0f); setParam(p, "polyModFilt", 0.2f);
        setParam(p, "polyModOscB", 0.2f);
        setParam(p, "vcfSustain", 1.0f);
        double pwMod = brightness(renderNote(p, 69, 0.6), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "pmPwA bright dry %.3f mod %.3f", pwDry, pwMod);
        audit("3 PolyMod PW A", std::abs(pwMod - pwDry) > 0.008, detail);
    }

    // ---- LFO / WheelMod ---------------------------------------------------
    auto wheelNote = [&](double seconds) {
        return render(p, seconds,
                      {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
                       {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
    };
    {
        setupClean(p); setParam(p, "wmFreqA", 1.0f);
        setParam(p, "lfoFreq", 0.7f);
        double drySpread = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        double wmSpread = pitchSpread(wheelNote(1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "wmFreqA spread wheel0 %.1f wheel127 %.1f Hz",
                      drySpread, wmSpread);
        audit("10 WheelMod freqA + CC1", wmSpread > drySpread + 3.0, detail);

        setupClean(p); setParam(p, "mixA", 0.0f); setParam(p, "mixB", 1.0f);
        setParam(p, "wmFreqB", 1.0f); setParam(p, "lfoFreq", 0.7f);
        double spreadB = pitchSpread(wheelNote(1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail), "wmFreqB spread %.1f Hz",
                      spreadB);
        audit("11 WheelMod freqB", spreadB > 3.0, detail);

        setupClean(p); setParam(p, "oscARamp", 0.0f);
        setParam(p, "oscAPulse", 1.0f); setParam(p, "lfoFreq", 0.7f);
        double pwDry = brightness(wheelNote(1.0), 0.2, 0.95);
        setParam(p, "wmPwA", 1.0f);
        double pwMod = brightness(wheelNote(1.0), 0.2, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "wmPwA bright dry %.3f mod %.3f", pwDry, pwMod);
        audit("12 WheelMod PW A", std::abs(pwMod - pwDry) > 0.004, detail);

        setupClean(p); setParam(p, "mixA", 0.0f); setParam(p, "mixB", 1.0f);
        setParam(p, "oscBRamp", 0.0f); setParam(p, "oscBPulse", 1.0f);
        setParam(p, "lfoFreq", 0.7f);
        double pwBDry = brightness(wheelNote(1.0), 0.2, 0.95);
        setParam(p, "wmPwB", 1.0f);
        double pwBMod = brightness(wheelNote(1.0), 0.2, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "wmPwB bright dry %.3f mod %.3f", pwBDry, pwBMod);
        audit("13 WheelMod PW B", std::abs(pwBMod - pwBDry) > 0.004, detail);

        setupClean(p); setParam(p, "cutoff", 0.15f);
        setParam(p, "lfoFreq", 0.7f);
        double filtDry = brightness(wheelNote(1.0), 0.2, 0.95);
        setParam(p, "wmFilter", 1.0f);
        double filtMod = brightness(wheelNote(1.0), 0.2, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "wmFilter bright dry %.3f mod %.3f", filtDry, filtMod);
        audit("14 WheelMod filter", std::abs(filtMod - filtDry) > 0.004,
              detail);

        // LFO rate + waveforms via wmFreqA spread.
        setupClean(p); setParam(p, "wmFreqA", 1.0f);
        setParam(p, "lfoFreq", 0.15f);
        double slowSpread = pitchSpread(wheelNote(1.5), 0.2, 1.4);
        setParam(p, "lfoFreq", 0.6f);
        auto fastX = wheelNote(1.5);
        double fastSpread = pitchSpread(fastX, 0.2, 1.4);
        double sideband = goertzel(fastX, 440.0 + 14.0, 0.2, 1.4);
        std::snprintf(detail, sizeof(detail),
                      "lfo slow spread %.1f fast %.1f sideband %.3f",
                      slowSpread, fastSpread, sideband);
        audit("5 LFO freq", sideband > 0.0015, detail);

        const char* waveIds[4] = {"lfoTri", "lfoSquare", "lfoRamp", nullptr};
        const char* waveNames[4] = {"tri", "square", "ramp", "sine(none)"};
        double waveSpread[4] = {0, 0, 0, 0};
        for (int w = 0; w < 4; ++w)
        {
            setupClean(p); setParam(p, "wmFreqA", 1.0f);
            setParam(p, "lfoFreq", 0.6f);
            setParam(p, "lfoTri", 0.0f);
            if (waveIds[w] != nullptr)
                setParam(p, waveIds[w], 1.0f);
            waveSpread[w] = pitchSpread(wheelNote(1.2), 0.2, 1.1);
        }
        std::snprintf(detail, sizeof(detail),
                      "lfo wave spread tri %.1f sqr %.1f ramp %.1f sine %.1f",
                      waveSpread[0], waveSpread[1], waveSpread[2],
                      waveSpread[3]);
        audit("6/7/8 LFO waves",
              waveSpread[0] > 5.0 && waveSpread[1] > 5.0
                  && waveSpread[2] > 5.0 && waveSpread[3] > 5.0,
              detail);
        (void) waveNames;

        // WheelMix 1 = noise source: Bristol noise level in wmod
        // is tiny, so LFO mod effectively disappears (verbatim).
        setupClean(p); setParam(p, "wmFreqA", 1.0f);
        setParam(p, "lfoFreq", 0.7f); setParam(p, "wheelMix", 0.0f);
        double lfoSpread = pitchSpread(wheelNote(1.2), 0.2, 1.1);
        setParam(p, "wheelMix", 1.0f);
        double noiseSpread = pitchSpread(wheelNote(1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "wheelMix0(LFO) spread %.1f wheelMix1(noise) %.1f",
                      lfoSpread, noiseSpread);
        audit("9 wheel mix", lfoSpread > noiseSpread + 3.0, detail);
    }

    // ---- bend / A-440 / pedal / CC120 / CC123 / panic ---------------------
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

        setupClean(p); setParam(p, "a440", 1.0f);
        auto aX = render(p, 0.6, {});
        double aPitch = measurePitch(aX, 0.1, 0.55);
        double aRms = rms(aX, 0.1, 0.55);
        setParam(p, "a440", 0.0f);
        double offRms = rms(render(p, 0.4, {}), 0.05, 0.35);
        std::snprintf(detail, sizeof(detail),
                      "a440 pitch %.1f rms %.3f off rms %.4f",
                      aPitch, aRms, offRms);
        audit("48 A-440", std::abs(aPitch - 440.0) < 6.0 && aRms > 0.05
                              && offRms < 0.005,
              detail);

        setupClean(p);
        auto pedalX = render(p, 1.6,
                             {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                              {(int) (0.3 * kSr),
                               juce::MidiMessage::controllerEvent(1, 64, 127)},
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
                                   && releasedLvl < heldLvl * 0.4,
              detail);

        setupClean(p); setParam(p, "vcaRelease", 0.8f);
        auto cc123X = render(p, 1.4,
                             {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                              {(int) (0.4 * kSr),
                               juce::MidiMessage::controllerEvent(1, 123, 0)}});
        double cc123Tail = rms(cc123X, 0.55, 0.8);
        auto cc120X = render(p, 1.4,
                             {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                              {(int) (0.4 * kSr),
                               juce::MidiMessage::controllerEvent(1, 120, 0)}});
        double cc120Tail = rms(cc120X, 0.45, 0.7);
        std::snprintf(detail, sizeof(detail),
                      "CC123 tail rms %.3f CC120 tail %.4f",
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


    // ---- Chorus (dimensionD stereo effect) --------------------------
    {
        auto diffRms = [](const std::vector<float>& L,
                          const std::vector<float>& R, double a, double b) {
            const int i0 = (int) (a * kSr);
            const int i1 = std::min((int) L.size(), (int) (b * kSr));
            double s = 0.0;
            for (int i = i0; i < i1; ++i)
            {
                double d = (double) L[(size_t) i] - R[(size_t) i];
                s += d * d;
            }
            return std::sqrt(s / std::max(1, i1 - i0));
        };
        auto corrLR = [](const std::vector<float>& L,
                         const std::vector<float>& R, double a, double b) {
            const int i0 = (int) (a * kSr);
            const int i1 = std::min((int) L.size(), (int) (b * kSr));
            double sl = 0, sr = 0, sll = 0, srr = 0, slr = 0;
            for (int i = i0; i < i1; ++i)
            {
                double l = L[(size_t) i], r = R[(size_t) i];
                sl += l; sr += r; sll += l * l; srr += r * r; slr += l * r;
            }
            const double n = std::max(1, i1 - i0);
            const double cov = slr / n - (sl / n) * (sr / n);
            const double vl = sll / n - (sl / n) * (sl / n);
            const double vr = srr / n - (sr / n) * (sr / n);
            return cov / std::sqrt(std::max(1e-18, vl * vr));
        };
        std::vector<float> L, R;
        std::vector<Event> note = {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}};

        // Gain 0: dry, L == R exactly (dimensionD 1.5 - gain).
        setupClean(p);
        renderStereo(p, 0.6, note, L, R);
        double dryDiff = diffRms(L, R, 0.2, 0.55);
        double dryRms = rms(L, 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "gain0 L-R rms %.5f level %.3f", dryDiff, dryRms);
        audit("50 chorus gain0 dry mono",
              dryDiff < 1e-5 && dryRms > 0.02, detail);

        // Full chorus: genuinely stereo (decorrelated L/R).
        setupClean(p);
        setParam(p, "chorusSpeed", 0.9f);
        setParam(p, "chorusDepth", 0.8f);
        setParam(p, "chorusPhase", 0.5f);
        setParam(p, "chorusGain", 0.9f);
        renderStereo(p, 1.2, note, L, R);
        double wetDiff = diffRms(L, R, 0.3, 1.15);
        double wetCorr = corrLR(L, R, 0.3, 1.15);
        std::snprintf(detail, sizeof(detail),
                      "wet L-R rms %.4f corr %.3f Lrms %.3f Rrms %.3f",
                      wetDiff, wetCorr, rms(L, 0.3, 1.15),
                      rms(R, 0.3, 1.15));
        audit("47-50 chorus stereo decorrelation",
              wetDiff > 0.01 && wetCorr < 0.98, detail);

        // Speed knob = SCAN: at 0 the cross-ramp stops, L == R
        // even with gain/depth up (dimensionD scan == 0 branch).
        setupClean(p);
        setParam(p, "chorusSpeed", 0.0f);
        setParam(p, "chorusDepth", 0.8f);
        setParam(p, "chorusPhase", 0.5f);
        setParam(p, "chorusGain", 0.9f);
        renderStereo(p, 0.8, note, L, R);
        double scan0Diff = diffRms(L, R, 0.3, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "speed0(scan) L-R rms %.5f", scan0Diff);
        audit("47 chorus speed=scan 0 mono", scan0Diff < 1e-5, detail);

        // Depth knob: deeper history scan changes the wet signal
        // (L-R content and level vs depth 0).
        setupClean(p);
        setParam(p, "chorusSpeed", 0.9f);
        setParam(p, "chorusDepth", 0.0f);
        setParam(p, "chorusPhase", 0.5f);
        setParam(p, "chorusGain", 0.9f);
        renderStereo(p, 1.0, note, L, R);
        double depth0Diff = diffRms(L, R, 0.3, 0.95);
        double depth0Rms = rms(L, 0.3, 0.95);
        setupClean(p);
        setParam(p, "chorusSpeed", 0.9f);
        setParam(p, "chorusDepth", 1.0f);
        setParam(p, "chorusPhase", 0.5f);
        setParam(p, "chorusGain", 0.9f);
        renderStereo(p, 1.0, note, L, R);
        double depth1Diff = diffRms(L, R, 0.3, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "depth0 diff %.4f rms %.3f depth1 diff %.4f",
                      depth0Diff, depth0Rms, depth1Diff);
        audit("48 chorus depth",
              std::abs(depth1Diff - depth0Diff) > 0.005, detail);

        // Phase knob = SPEED: faster sine scan modulates the
        // wet/dry balance more over time (windowed L-R rms spread).
        auto spreadForPhase = [&](float phase) {
            // Scan (Speed knob) at 0 keeps it mono; the Phase knob
            // is the dimensionD sine-scan SPEED (0.1 Hz at 0,
            // ~20 Hz at 1), so the wet delay vibrato rate and the
            // measured pitch spread grow with it.
            setupClean(p);
            setParam(p, "chorusSpeed", 0.0f);
            setParam(p, "chorusDepth", 0.9f);
            setParam(p, "chorusPhase", phase);
            setParam(p, "chorusGain", 0.9f);
            auto x = render(p, 1.2, note);
            return pitchSpread(x, 0.2, 1.1);
        };
        double slowSpread = spreadForPhase(0.0f);
        double fastSpread = spreadForPhase(1.0f);
        std::snprintf(detail, sizeof(detail),
                      "phase0 pitchspread %.1fHz phase1 %.1fHz",
                      slowSpread, fastSpread);
        audit("49 chorus phase=speed",
              fastSpread > slowSpread + 5.0, detail);

        // Gain knob: wet (L-R) content grows with gain.
        auto diffForGain = [&](float g) {
            setupClean(p);
            setParam(p, "chorusSpeed", 0.9f);
            setParam(p, "chorusDepth", 0.8f);
            setParam(p, "chorusPhase", 0.5f);
            setParam(p, "chorusGain", g);
            std::vector<float> l2, r2;
            renderStereo(p, 1.0, note, l2, r2);
            return diffRms(l2, r2, 0.3, 0.95);
        };
        double gLow = diffForGain(0.25f);
        double gHigh = diffForGain(1.0f);
        std::snprintf(detail, sizeof(detail),
                      "gain.25 diff %.4f gain1 diff %.4f", gLow, gHigh);
        audit("50 chorus gain wet level", gHigh > gLow * 1.5, detail);
    }

    // ---- Brighton panel: probes, memory, keyboard, wheels ---------------
    {
        ProphetProcessor bp;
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
            // Dump panel PNG for visual inspection.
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

            // Mouse-probe every memory device 0..50.
            static const float devs[51][5] = {
    {17, 140, 120, 120, 0},
    {66, 140, 120, 120, 0},
    {116, 160, 14, 80, 2},
    {143, 160, 14, 80, 2},
    {172, 160, 14, 80, 2},
    {66, 425, 120, 120, 0},
    {116, 445, 14, 80, 2},
    {143, 445, 14, 80, 2},
    {172, 445, 14, 80, 2},
    {17, 710, 120, 120, 0},
    {60, 730, 14, 80, 2},
    {88, 730, 14, 80, 2},
    {116, 730, 14, 80, 2},
    {143, 730, 14, 80, 2},
    {172, 730, 14, 80, 2},
    {217, 140, 120, 120, 0},
    {258, 160, 14, 80, 2},
    {287, 160, 14, 80, 2},
    {320, 140, 120, 120, 0},
    {370, 160, 14, 80, 2},
    {217, 425, 120, 120, 0},
    {262, 425, 120, 120, 0},
    {310, 445, 14, 80, 2},
    {340, 445, 14, 80, 2},
    {370, 445, 14, 80, 2},
    {410, 425, 120, 120, 0},
    {460, 445, 14, 80, 2},
    {490, 445, 14, 80, 2},
    {217, 710, 120, 120, 0},
    {287, 730, 14, 80, 2},
    {418, 140, 120, 120, 0},
    {466, 140, 120, 120, 0},
    {513, 140, 120, 120, 0},
    {565, 140, 120, 120, 0},
    {613, 140, 120, 120, 0},
    {658, 140, 120, 120, 0},
    {711, 160, 14, 80, 2},
    {565, 425, 120, 120, 0},
    {613, 425, 120, 120, 0},
    {658, 425, 120, 120, 0},
    {705, 425, 120, 120, 0},
    {761, 425, 120, 120, 0},
    {810, 425, 120, 120, 0},
    {860, 425, 120, 120, 0},
    {910, 425, 120, 120, 0},
    {761, 140, 120, 120, 0},
    {964, 710, 120, 120, 0},
    {761, 710, 120, 120, 0},
    {810, 710, 120, 120, 0},
    {860, 710, 120, 120, 0},
    {910, 710, 120, 120, 0},
            };
            static const char* ids[51] = {
                "polyModFilt", "polyModOscB", "pmFreqA", "pmPwA",
                "pmFilter", "lfoFreq", "lfoRamp", "lfoTri", "lfoSquare",
                "wheelMix", "wmFreqA", "wmFreqB", "wmPwA", "wmPwB",
                "wmFilter", "oscATranspose", "oscARamp", "oscAPulse",
                "oscAPW", "oscASync", "oscBTranspose", "oscBTune",
                "oscBRamp", "oscBTri", "oscBPulse", "oscBPW", "oscBLfo",
                "oscBKbd", "glide", "unison", "mixA", "mixB", "mixNoise",
                "cutoff", "resonance", "vcfEnv", "vcfKbd", "vcfAttack",
                "vcfDecay", "vcfSustain", "vcfRelease", "vcaAttack",
                "vcaDecay", "vcaSustain", "vcaRelease", "masterTuning",
                "masterVolume", "chorusSpeed", "chorusDepth",
                "chorusPhase", "chorusGain"};
            int probeOk = 0;
            for (int i = 0; i < 51; ++i)
            {
                const bool isKnob = devs[i][4] < 1.5f;
                const bool isTranspose = (i == 15 || i == 20);
                bp.syncingToGui = true;
                bjSetDevice(g_win, i, isTranspose ? 2.0f
                                                  : isKnob ? 0.5f : 0.0f);
                bp.syncingToGui = false;
                if (isTranspose)
                    setRawInt(bp, ids[i], 2, 5);
                else
                    setParam(bp, ids[i], isKnob ? 0.5f : 0.0f);
                const float before = raw(bp, ids[i]);
                if (isKnob)
                    dragKnob(devs[i][0], devs[i][1], devs[i][2],
                             devs[i][3], true);
                else
                    clickDev(devs[i][0], devs[i][1], devs[i][2],
                             devs[i][3]);
                const float after = raw(bp, ids[i]);
                const bool ok = std::abs(after - before) > 0.01f;
                if (ok)
                    ++probeOk;
                std::snprintf(detail, sizeof(detail),
                              "dev %d %s %.3f -> %.3f", i, ids[i], before,
                              after);
                audit((juce::String("probe ") + ids[i]).toRawUTF8(), ok,
                      detail);
            }
            std::snprintf(detail, sizeof(detail), "probes %d/51", probeOk);
            audit("brighton mouse probes all", probeOk == 51, detail);

            // Memory buttons: digits 54..61 at x=575+20*i, L 62 at
            // 360, S 63 at 390, Bank 64 at 420; all y=730, 14x80.
            auto clickDigit = [&](int d) { // 1..8
                clickDev(575.0f + 20.0f * (d - 1), 730, 14, 80);
            };
            // Bristol: digit selects + stats (PRG/FRE), L loads.
            // Load factory slot 12 (bank 10 from configure + loc 2).
            clickDigit(2);
            clickDev(360, 730, 14, 80); // L
            std::snprintf(detail, sizeof(detail),
                          "slot12 oscATransp %.0f (1) chorusDepth %.3f (0.586) chorusGain %.3f (0.606)",
                          raw(bp, "oscATranspose"), raw(bp, "chorusDepth"),
                          raw(bp, "chorusGain"));
            audit("memory load factory 12",
                  (int) raw(bp, "oscATranspose") == 1
                      && std::abs(raw(bp, "chorusDepth") - 0.586f) < 0.02f
                      && std::abs(raw(bp, "chorusGain") - 0.606f) < 0.02f,
                  detail);

            // Save / recall user slot 16 (FRE factory: the shipped
            // prophet5216.mem has a "prophet" algo header and
            // Bristol loadMemory rejects it).
            clickDigit(6); // select 16, location = 6
            bp.syncingToGui = true;
            bjSetDevice(g_win, 33, 0.33f);
            bp.syncingToGui = false;
            setParam(bp, "cutoff", 0.33f);
            clickDev(390, 730, 14, 80); // S: save slot 16
            bp.syncingToGui = true;
            bjSetDevice(g_win, 33, 0.9f);
            bp.syncingToGui = false;
            setParam(bp, "cutoff", 0.9f);
            clickDev(360, 730, 14, 80); // L: load slot 13
            std::snprintf(detail, sizeof(detail),
                          "saved cutoff recall %.3f (0.33)",
                          raw(bp, "cutoff"));
            audit("memory save/recall",
                  std::abs(raw(bp, "cutoff") - 0.33f) < 0.02f, detail);

            // Rejected factory file slot 15 (algo "prophet" header):
            // Bristol loadMemory refuses it, panel shows FRE and
            // params stay unchanged, like an empty slot. (Bank is
            // still 10 here, before the bank-select tests below.)
            {
                const float before15 = raw(bp, "cutoff");
                clickDigit(5);              // select 15 (FRE)
                clickDev(360, 730, 14, 80); // L: FRE, unchanged
                std::snprintf(detail, sizeof(detail),
                              "rejected 15 cutoff %.3f -> %.3f",
                              before15, raw(bp, "cutoff"));
                audit("memory rejected prophet-header FRE",
                      std::abs(raw(bp, "cutoff") - before15) < 0.001f,
                      detail);
            }

            // Empty slot 772 = FRE: params unchanged.
            const float beforeEmpty = raw(bp, "cutoff");
            clickDev(420, 730, 14, 80); // Bank
            clickDigit(7);              // bank 70
            clickDigit(7);              // bank 770
            clickDigit(2);              // select 772 (empty, FRE)
            clickDev(360, 730, 14, 80); // L: still FRE, unchanged
            std::snprintf(detail, sizeof(detail),
                          "empty 772 cutoff %.3f -> %.3f", beforeEmpty,
                          raw(bp, "cutoff"));
            audit("memory empty FRE",
                  std::abs(raw(bp, "cutoff") - beforeEmpty) < 0.001f,
                  detail);

            // Three-digit factory slot 886 via bank select
            // (888 is a rejected prophet-header file in Bristol).
            clickDev(420, 730, 14, 80); // Bank
            clickDigit(8);
            clickDigit(8);
            clickDigit(6); // select 886
            clickDev(360, 730, 14, 80); // L: load 886
            std::snprintf(detail, sizeof(detail),
                          "slot886 cutoff %.3f (0.398) chorusGain %.3f (0.655)",
                          raw(bp, "cutoff"), raw(bp, "chorusGain"));
            audit("memory load factory 886",
                  std::abs(raw(bp, "cutoff") - 0.398f) < 0.02f
                      && std::abs(raw(bp, "chorusGain") - 0.655f) < 0.02f,
                  detail);

            // Persistence: state roundtrip keeps params + slots.
            juce::MemoryBlock state;
            bp.getStateInformation(state);
            ProphetProcessor bp2;
            bp2.setStateInformation(state.getData(), (int) state.getSize());
            std::vector<float> slots((size_t) BJ_MEMORY_SLOTS
                                     * BJ_MEMORY_ACTIVE);
            std::vector<unsigned char> occupied((size_t) BJ_MEMORY_SLOTS);
            bjMemoryExport(slots.data(), occupied.data());
            const float saved13 = slots[(size_t) 16 * BJ_MEMORY_ACTIVE + 33];
            std::snprintf(detail, sizeof(detail),
                          "state cutoff %.3f slot16 saved cutoff %.3f occupied11 %d",
                          raw(bp2, "cutoff"), saved13, (int) occupied[11]);
            audit("state persistence",
                  std::abs(raw(bp2, "cutoff") - raw(bp, "cutoff")) < 0.001f
                      && std::abs(saved13 - 0.33f) < 0.02f
                      && occupied[11] != 0 && occupied[886] != 0 && occupied[888] == 0 && occupied[15] == 0,
                  detail);

            // Tune button (53): resets master + Osc B tuning.
            setParam(bp, "masterTuning", 0.9f);
            setParam(bp, "oscBTune", 0.9f);
            bp.syncingToGui = true;
            bjSetDevice(g_win, 45, 0.9f);
            bjSetDevice(g_win, 21, 0.9f);
            bp.syncingToGui = false;
            clickDev(971, 160, 14, 80);
            std::snprintf(detail, sizeof(detail),
                          "after Tune master %.3f oscBTune %.3f",
                          raw(bp, "masterTuning"), raw(bp, "oscBTune"));
            audit("53 Tune button",
                  std::abs(raw(bp, "masterTuning") - 0.5f) < 0.02f
                      && std::abs(raw(bp, "oscBTune") - 0.5f) < 0.02f,
                  detail);

            // A-440 button (52) dispatch.
            setParam(bp, "a440", 0.0f);
            bp.syncingToGui = true;
            bjSetDevice(g_win, 52, 0.0f);
            bp.syncingToGui = false;
            clickDev(817, 160, 14, 80);
            const float a440After = raw(bp, "a440");
            clickDev(817, 160, 14, 80);
            std::snprintf(detail, sizeof(detail),
                          "a440 click 0 -> %.0f -> %.0f", a440After,
                          raw(bp, "a440"));
            audit("52 A-440 button", a440After > 0.5f
                                         && raw(bp, "a440") < 0.5f,
                  detail);

            // MIDI channel buttons (65/66): inert, no crash.
            clickDev(870, 160, 14, 80);
            clickDev(920, 160, 14, 80);
            audit("65/66 MIDI buttons", true, "clicked, host channel covers");

            // Release button (51): all notes off.
            setupClean(bp);
            renderNote(bp, 69, 0.4);
            clickDev(971, 445, 14, 80);
            double relLvl = rms(render(bp, 0.8, {}), 0.4, 0.75);
            std::snprintf(detail, sizeof(detail),
                          "after Release rms %.4f", relLvl);
            audit("51 Release button", relLvl < 0.01, detail);

            // Panel keyboard momentary (editor re-press logic).
            setupClean(bp);
            clickXY(400, 280);
            double keyLvl = rms(render(bp, 0.6, {}), 0.15, 0.55);
            clickXY(400, 280); // toggle off
            double keyOff = rms(render(bp, 0.8, {}), 0.45, 0.75);
            std::snprintf(detail, sizeof(detail),
                          "panel key rms %.3f after release %.3f",
                          keyLvl, keyOff);
            audit("panel keyboard momentary",
                  keyLvl > 0.01 && keyOff < keyLvl * 0.4, detail);

            // Mod wheel lever (Mods panel x 11..82): drag up, then
            // wmFreqA spread must appear without MIDI CC1.
            setupClean(bp);
            setParam(bp, "wmFreqA", 1.0f);
            setParam(bp, "lfoFreq", 0.7f);
            bjMouse(g_win, 0, 59, 275, 1);
            for (int i = 1; i <= 6; ++i)
                bjMouse(g_win, 2, 59, 275 - i * 9, 1);
            bjMouse(g_win, 1, 59, 222, 1);
            double leverSpread = pitchSpread(renderNote(bp, 69, 1.2),
                                             0.2, 1.1);
            std::snprintf(detail, sizeof(detail),
                          "mod lever spread %.1f Hz", leverSpread);
            audit("panel mod wheel", leverSpread > 3.0, detail);

            // Pitch wheel lever: drag, pitch must bend.
            setupClean(bp);
            bjMouse(g_win, 0, 34, 275, 1);
            for (int i = 1; i <= 6; ++i)
                bjMouse(g_win, 2, 34, 275 - i * 9, 1);
            // Pitch lever is spring-centred (BRIGHTON_CENTER):
            // measure while held, then release.
            double leverPitch = measurePitch(renderNote(bp, 69, 0.6),
                                             0.2, 0.55);
            bjMouse(g_win, 1, 34, 222, 1);
            std::snprintf(detail, sizeof(detail),
                          "pitch lever pitch %.1f Hz (440 unbent)",
                          leverPitch);
            audit("panel pitch wheel", std::abs(leverPitch - 440.0) > 8.0,
                  detail);
        }
        g_proc = nullptr;
    }

    std::printf("AUDIT RESULT: %s (%d failures)\n",
                failures == 0 ? "ALL PASS" : "FAILURES", failures);
    return failures == 0 ? 0 : 1;
}
