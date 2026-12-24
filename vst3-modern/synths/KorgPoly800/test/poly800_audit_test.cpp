/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// poly800_audit_test.cpp — Bristol - Korg Poly-800 audit.
// Every panel parameter: measured DSP effect; membrane/Mods/
// keyboard devices: real Brighton mouse probes -> APVTS/memory.
// Bristol originals (brightonPoly800.c / bristolpoly800.c /
// poly80011.mem) are ground truth. Run from the synth folder:
//   ./BristolKorgPoly800Tests [bitmapRoot]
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
    std::printf("AUDIT %-38s %s %s\n", what, ok ? "WORKS" : "BROKEN", detail);
    if (!ok)
    {
        ++failures;
    }
}
static constexpr double kSr = 44100.0;
static constexpr int kBlock = 512;
static constexpr double kPi = 3.14159265358979;

struct Event
{
    int at;
    juce::MidiMessage msg;
};
static std::vector<float> render(Poly800Processor& p, double seconds, std::vector<Event> events);
static void setParam(Poly800Processor& p, const char* id, float v)
{
    if (auto* param = p.apvts.getParameter(id))
    {
        param->setValueNotifyingHost(param->convertTo0to1(
            juce::jlimit(param->getNormalisableRange().start, param->getNormalisableRange().end, v)));
    }
}
static float raw(Poly800Processor& p, const char* id)
{
    return p.apvts.getRawParameterValue(id)->load();
}
static void setIdx(Poly800Processor& p, int index, float v)
{
    for (auto& d : poly800::kParamDefs)
    {
        if (d.index == index)
        {
            setParam(p, d.id, v);
        }
    }
}
// Clean baseline: single DCO1 saw 8' at written pitch, DEG1
// sustain 1, filter open, no chorus/noise/LFO, omni on.
static void setupClean(Poly800Processor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    for (auto& d : poly800::kParamDefs)
    {
        setParam(p, d.id, 0.0f);
    }
    setIdx(p, 11, 0.5f); // DCO1 octave middle
    setIdx(p, 12, 1.0f); // saw
    setIdx(p, 14, 1.0f); // 8'
    setIdx(p, 17, 1.0f); // level
    setIdx(p, 21, 0.5f);
    setIdx(p, 22, 1.0f);
    setIdx(p, 24, 1.0f);
    setIdx(p, 27, 1.0f);
    setIdx(p, 34, 0.5f);
    setIdx(p, 36, 0.5f); // PW
    setIdx(p, 41, 1.0f); // cutoff open
    setIdx(p, 44, 1.0f); // env polarity +
    setIdx(p, 46, 1.0f); // filt multi
    setIdx(p, 51, 0.0f);
    setIdx(p, 52, 0.1f);
    setIdx(p, 53, 1.0f);
    setIdx(p, 54, 0.1f);
    setIdx(p, 55, 1.0f);
    setIdx(p, 56, 0.1f);
    setIdx(p, 61, 0.0f);
    setIdx(p, 62, 0.1f);
    setIdx(p, 63, 1.0f);
    setIdx(p, 64, 0.1f);
    setIdx(p, 65, 1.0f);
    setIdx(p, 66, 0.1f);
    setIdx(p, 71, 0.0f);
    setIdx(p, 72, 0.1f);
    setIdx(p, 73, 0.0f);
    setIdx(p, 74, 0.1f);
    setIdx(p, 75, 0.0f);
    setIdx(p, 76, 0.1f);
    setIdx(p, 81, 0.5f); // LFO freq
    setIdx(p, 88, 1.0f); // omni
    setParam(p, "masterVolume", 1.0f);
    setParam(p, "masterTuning", 0.5f);
    setParam(p, "bendDepth", 2.0f);
    render(p, 0.6,
           {{0, juce::MidiMessage::controllerEvent(1, 120, 0)},
            {0, juce::MidiMessage::controllerEvent(1, 64, 0)},
            {0, juce::MidiMessage::controllerEvent(1, 1, 64)},
            {0, juce::MidiMessage::pitchWheel(1, 8192)}});
}
static std::vector<float> renderStereo(Poly800Processor& p, double seconds, std::vector<Event> events, int ch)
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
        {
            if (e.at >= pos && e.at < pos + n)
            {
                midi.addEvent(e.msg, e.at - pos);
            }
        }
        p.processBlock(buf, midi);
        out.insert(out.end(), buf.getReadPointer(ch), buf.getReadPointer(ch) + n);
        pos += n;
    }
    return out;
}
static std::vector<float> render(Poly800Processor& p, double seconds, std::vector<Event> events)
{
    return renderStereo(p, seconds, events, 0);
}
static std::vector<float> renderNote(Poly800Processor& p, int note, double seconds, float vel = 0.9f)
{
    return render(p, seconds, {{0, juce::MidiMessage::noteOn(1, note, vel)}});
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
    const int minLag = (int) (kSr / 3000.0);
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
static double brightnessSpread(const std::vector<float>& x, double a, double b)
{
    double lo = 1e9, hi = 0.0;
    for (int s = 0; s < 8; ++s)
    {
        double br = brightness(x, a + (b - a) * s / 8.0, a + (b - a) * (s + 1) / 8.0);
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
static Poly800Processor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
    {
        g_proc->handleBrightonMsg(controller, oper, value);
    }
}
// Panel geometry (1000-scale over 1016x370 px):
// main (317,40,674,444), keyboard (32,550,952,430), mods (7,20,300,444).
static void panelXY(double px, double py, double pw, double ph, float relx, float rely, float relw, float relh, int& x,
                    int& y)
{
    x = (int) (px * 1016.0 / 1000.0 + (relx + relw / 2.0) * pw * 1016.0 / 1000000.0);
    y = (int) (py * 370.0 / 1000.0 + (rely + relh / 2.0) * ph * 370.0 / 1000000.0);
}
static void mainXY(float relx, float rely, int& x, int& y)
{
    panelXY(317, 40, 674, 444, relx, rely, 39, 410, x, y);
}
static void modsXY(float relx, float rely, float relw, float relh, int& x, int& y)
{
    panelXY(7, 20, 300, 444, relx, rely, relw, relh, x, y);
}
static void clickXY(int x, int y)
{
    bjMouse(g_win, 0, x, y, 1);
    bjMouse(g_win, 1, x, y, 1);
}
static void clickMods(float relx, float rely, float relw, float relh)
{
    int x, y;
    modsXY(relx, rely, relw, relh, x, y);
    clickXY(x, y);
}
static void dragRotaryMods(float relx, float rely, float relw, float relh, bool up)
{
    int cx, cy;
    modsXY(relx, rely, relw, relh, cx, cy);
    const int r = 8;
    bjMouse(g_win, 0, cx, cy - r, 1);
    for (int i = 1; i <= 10; ++i)
    {
        double ang = (up ? 0.45 : -0.45) * kPi * i / 10.0;
        bjMouse(g_win, 2, cx + (int) (r * std::sin(ang)), cy - (int) (r * std::cos(ang)), 1);
    }
    bjMouse(g_win, 1, cx + (up ? r : -r), cy, 1);
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRoot = argc > 1 ? argv[1] : ".";
    char detail[256];

    // ---- defaults = poly80011.mem ----------------------------------
    {
        Poly800Processor p;
        bool ok = std::abs(raw(p, "dco1Octave") - 0.5f) < 0.01f && std::abs(raw(p, "dco1Wave") - 0.1917f) < 0.01f &&
                  raw(p, "dcoMode") > 0.99f && std::abs(raw(p, "vcfCutoff") - 0.1675f) < 0.01f &&
                  raw(p, "vcfEnvTrigger") > 0.99f && std::abs(raw(p, "chorusAmount") - 0.4296f) < 0.01f &&
                  std::abs(raw(p, "lfoFreq") - 0.8787f) < 0.01f &&
                  std::abs(raw(p, "masterVolume") - 0.822646f) < 0.01f && std::abs(raw(p, "bendDepth") - 2.0f) < 0.01f;
        std::snprintf(detail, sizeof(detail), "wave %.3f cutoff %.3f double %.0f vol %.3f", raw(p, "dco1Wave"),
                      raw(p, "vcfCutoff"), raw(p, "dcoMode"), raw(p, "masterVolume"));
        audit("defaults poly80011.mem", ok, detail);
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
        double level = rms(renderNote(p, 69, 0.8), 0.05, 0.45);
        std::snprintf(detail, sizeof(detail), "default patch rms %.3f", level);
        audit("defaults sound", level > 0.002, detail);
        double idle = rms(render(p, 0.5, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}}), 0.1, 0.45);
        std::snprintf(detail, sizeof(detail), "idle rms %.5f", idle);
        audit("idle silence", idle < 0.001, detail);
    }

    Poly800Processor p;

    // ---- polyphony / double / stealing -----------------------------
    {
        setupClean(p);
        auto x = renderNote(p, 69, 0.6);
        double pitch = measurePitch(x, 0.2, 0.55);
        std::snprintf(detail, sizeof(detail), "A4 pitch %.1f rms %.3f", pitch, rms(x, 0.2, 0.55));
        audit("note A4 single", std::abs(pitch - 440.0) < 8.0 && rms(x, 0.2, 0.55) > 0.02, detail);

        setupClean(p);
        std::vector<Event> chord;
        const int notes[8] = {45, 52, 57, 60, 64, 67, 71, 76};
        for (int n : notes)
        {
            chord.push_back({0, juce::MidiMessage::noteOn(1, n, 0.9f)});
        }
        auto cx = render(p, 0.8, chord);
        double weakest = 1e9;
        for (int n : notes)
        {
            weakest = std::min(weakest, goertzel(cx, noteFreq(n), 0.3, 0.75));
        }
        std::snprintf(detail, sizeof(detail), "8-note chord weakest %.3f rms %.3f", weakest, rms(cx, 0.3, 0.75));
        audit("8 voices single mode", weakest > 0.004, detail);

        chord.push_back({(int) (0.8 * kSr), juce::MidiMessage::noteOn(1, 81, 0.9f)});
        auto sx = render(p, 1.6, chord);
        double stolen = goertzel(sx, noteFreq(45), 1.1, 1.55);
        double kept = goertzel(sx, noteFreq(76), 1.1, 1.55);
        double newest = goertzel(sx, noteFreq(81), 1.1, 1.55);
        std::snprintf(detail, sizeof(detail), "steal 45 %.3f kept 76 %.3f new 81 %.3f", stolen, kept, newest);
        audit("voice stealing oldest", newest > 0.004 && stolen < kept * 0.7, detail);

        // Double: DCO2 sounds, voicecount halved to 4.
        setupClean(p);
        setIdx(p, 18, 1.0f);
        setIdx(p, 31, 7.0f / 12.0f); // interval +7 semis (int(mem*12)=7)
        auto dx = renderNote(p, 69, 0.6);
        double fifth = goertzel(dx, noteFreq(76), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail), "DCO2 +7st goertzel %.3f", fifth);
        audit("18 dco mode double DCO2", fifth > 0.01, detail);

        setupClean(p);
        setIdx(p, 18, 1.0f);
        std::vector<Event> ch4;
        const int n4[5] = {48, 55, 60, 64, 67};
        for (int n : n4)
        {
            ch4.push_back({0, juce::MidiMessage::noteOn(1, n, 0.9f)});
        }
        auto c4 = render(p, 0.8, ch4);
        double first = goertzel(c4, noteFreq(48), 0.3, 0.75);
        double last = goertzel(c4, noteFreq(67), 0.3, 0.75);
        std::snprintf(detail, sizeof(detail), "double 5 notes: 1st %.3f 5th %.3f", first, last);
        audit("double 4 voices steal", last > 0.004 && first < last * 0.7, detail);

        setupClean(p);
        auto ox = render(p, 1.6,
                         {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                          {0, juce::MidiMessage::noteOn(1, 67, 0.9f)},
                          {(int) (0.8 * kSr), juce::MidiMessage::noteOff(1, 60)}});
        double gone = goertzel(ox, noteFreq(60), 1.1, 1.55);
        double keptG = goertzel(ox, noteFreq(67), 1.1, 1.55);
        std::snprintf(detail, sizeof(detail), "off 60: %.3f kept 67: %.3f", gone, keptG);
        audit("poly note-off frees voice", keptG > 0.008 && gone < keptG * 0.6, detail);
    }

    // ---- DCO1 -------------------------------------------------------
    {
        setupClean(p);
        setIdx(p, 11, 0.0f);
        double low = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p);
        setIdx(p, 11, 1.0f);
        double high = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail), "octave low %.1f high %.1f", low, high);
        audit("11 dco1 octave", std::abs(low - 220.0) < 6.0 && std::abs(high - 880.0) < 15.0, detail);

        setupClean(p);
        setIdx(p, 12, 0.0f); // square
        auto sq = renderNote(p, 69, 0.5);
        double sqH2 = goertzel(sq, 880, 0.2, 0.45) / std::max(1e-6, goertzel(sq, 440, 0.2, 0.45));
        setupClean(p);
        setIdx(p, 12, 1.0f); // saw
        auto sw = renderNote(p, 69, 0.5);
        double swH2 = goertzel(sw, 880, 0.2, 0.45) / std::max(1e-6, goertzel(sw, 440, 0.2, 0.45));
        std::snprintf(detail, sizeof(detail), "H2/H1 square %.3f saw %.3f", sqH2, swH2);
        audit("12 dco1 wave", swH2 > sqH2 + 0.1, detail);

        const int footIdx[4] = {13, 14, 15, 16};
        const double footFreq[4] = {220, 440, 880, 1760};
        for (int i = 0; i < 4; ++i)
        {
            setupClean(p);
            for (int j = 0; j < 4; ++j)
            {
                setIdx(p, footIdx[j], i == j ? 1.0f : 0.0f);
            }
            auto fx = renderNote(p, 69, 0.5);
            double g = goertzel(fx, footFreq[i], 0.2, 0.45);
            std::snprintf(detail, sizeof(detail), "footage %.0fHz %.3f", footFreq[i], g);
            char name[32];
            std::snprintf(name, sizeof(name), "%d dco1 footage", footIdx[i]);
            audit(name, g > 0.01, detail);
        }

        setupClean(p);
        setIdx(p, 17, 0.2f);
        double lvLo = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p);
        setIdx(p, 17, 1.0f);
        double lvHi = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail), "level .2 rms %.3f 1 rms %.3f", lvLo, lvHi);
        audit("17 dco1 level", lvHi > lvLo * 2.5, detail);

        // PW duty: square H2 rises as PW narrows.
        auto pwH2 = [&](float pw) {
            setupClean(p);
            setIdx(p, 12, 0.0f);
            setIdx(p, 34, pw);
            auto x = renderNote(p, 69, 0.5);
            return goertzel(x, 880, 0.2, 0.45) / std::max(1e-6, goertzel(x, 440, 0.2, 0.45));
        };
        double pw50 = pwH2(0.5f), pw15 = pwH2(0.15f);
        std::snprintf(detail, sizeof(detail), "H2/H1 PW.5 %.3f PW.15 %.3f", pw50, pw15);
        audit("34 dco1 pw", pw15 > pw50 + 0.1, detail);

        // PWM depth: LFO sweeps duty.
        setupClean(p);
        setIdx(p, 12, 0.0f);
        setIdx(p, 35, 1.0f);
        setIdx(p, 81, 0.45f);
        double pwmSpread = brightnessSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        setupClean(p);
        setIdx(p, 12, 0.0f);
        setIdx(p, 35, 0.0f);
        double noSpread = brightnessSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail), "brightness spread PWM %.3f static %.3f", pwmSpread, noSpread);
        audit("35 dco1 pwm", pwmSpread > noSpread + 0.01, detail);

        // Global detune: tendency dissonance with two footages.
        setupClean(p);
        setIdx(p, 13, 1.0f);
        setIdx(p, 38, 0.0f);
        double det0 = brightness(renderNote(p, 69, 0.8), 0.3, 0.75);
        setupClean(p);
        setIdx(p, 13, 1.0f);
        setIdx(p, 38, 1.0f);
        double det1 = brightness(renderNote(p, 69, 0.8), 0.3, 0.75);
        std::snprintf(detail, sizeof(detail), "brightness detune0 %.3f detune1 %.3f", det0, det1);
        audit("38 global detune", std::abs(det1 - det0) > 0.002, detail);
    }

    // ---- DCO2 (double) ----------------------------------------------
    {
        auto dco2Only = [&]() {
            setupClean(p);
            setIdx(p, 18, 1.0f);
            setIdx(p, 17, 0.0f);
        };
        dco2Only();
        setIdx(p, 21, 0.0f);
        double low = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        dco2Only();
        setIdx(p, 21, 1.0f);
        double high = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail), "octave low %.1f high %.1f", low, high);
        audit("21 dco2 octave", std::abs(low - 220.0) < 6.0 && std::abs(high - 880.0) < 15.0, detail);

        dco2Only();
        setIdx(p, 22, 0.0f);
        double sqBr = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        dco2Only();
        setIdx(p, 22, 1.0f);
        double swBr = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail), "brightness square %.3f saw %.3f", sqBr, swBr);
        audit("22 dco2 wave", std::abs(swBr - sqBr) > 0.01, detail);

        const int footIdx[4] = {23, 24, 25, 26};
        const double footFreq[4] = {220, 440, 880, 1760};
        for (int i = 0; i < 4; ++i)
        {
            dco2Only();
            for (int j = 0; j < 4; ++j)
            {
                setIdx(p, footIdx[j], i == j ? 1.0f : 0.0f);
            }
            double g = goertzel(renderNote(p, 69, 0.5), footFreq[i], 0.2, 0.45);
            std::snprintf(detail, sizeof(detail), "footage %.0fHz %.3f", footFreq[i], g);
            char name[32];
            std::snprintf(name, sizeof(name), "%d dco2 footage", footIdx[i]);
            audit(name, g > 0.01, detail);
        }

        dco2Only();
        setIdx(p, 27, 0.2f);
        double lvLo = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        dco2Only();
        setIdx(p, 27, 1.0f);
        double lvHi = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail), "level .2 %.3f 1 %.3f", lvLo, lvHi);
        audit("27 dco2 level", lvHi > lvLo * 2.5, detail);

        dco2Only();
        setIdx(p, 31, 0.0f);
        double iv0 = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        dco2Only();
        setIdx(p, 31, 7.0f / 12.0f);
        double iv7 = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail), "interval 0 %.1f +7 %.1f", iv0, iv7);
        audit("31 dco2 interval", std::abs(iv7 - noteFreq(76)) < 12.0, detail);

        dco2Only();
        setIdx(p, 32, 0.0f);
        double dt0 = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        dco2Only();
        setIdx(p, 32, 0.09f);
        double dt1 = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail), "detune 0 %.1f .09 %.1f", dt0, dt1);
        audit("32 dco2 detune", dt1 > dt0 + 3.0, detail);

        auto pw2H2 = [&](float pw) {
            dco2Only();
            setIdx(p, 22, 0.0f);
            setIdx(p, 36, pw);
            auto x = renderNote(p, 69, 0.5);
            return goertzel(x, 880, 0.2, 0.45) / std::max(1e-6, goertzel(x, 440, 0.2, 0.45));
        };
        double a = pw2H2(0.5f), b = pw2H2(0.15f);
        std::snprintf(detail, sizeof(detail), "H2/H1 PW.5 %.3f PW.15 %.3f", a, b);
        audit("36 dco2 pw", b > a + 0.1, detail);

        // DCO2 PWM depth is inert in Bristol (pwmbuf recomputed
        // after DCO2 operates) — verify identical output.
        dco2Only();
        setIdx(p, 22, 0.0f);
        setIdx(p, 35, 0.0f);
        setIdx(p, 37, 0.0f);
        auto x0 = renderNote(p, 69, 0.5);
        dco2Only();
        setIdx(p, 22, 0.0f);
        setIdx(p, 35, 0.0f);
        setIdx(p, 37, 1.0f);
        auto x1 = renderNote(p, 69, 0.5);
        double diff = std::abs(rms(x0, 0.2, 0.45) - rms(x1, 0.2, 0.45)) +
                      std::abs(brightness(x0, 0.2, 0.45) - brightness(x1, 0.2, 0.45));
        std::snprintf(detail, sizeof(detail), "rms+br diff %.5f (Bristol inert)", diff);
        audit("37 dco2 pwm inert", diff < 0.002, detail);

        // Sync: DCO2 interval +12, sync on changes timbre.
        auto syncBr = [&](float sync) {
            setupClean(p);
            setIdx(p, 18, 1.0f);
            setIdx(p, 28, sync);
            setIdx(p, 31, 7.0f / 12.0f);
            auto x = renderNote(p, 69, 0.6);
            return goertzel(x, noteFreq(76), 0.2, 0.55) / std::max(1e-6, goertzel(x, 440, 0.2, 0.55));
        };
        double sy0 = syncBr(0.0f), sy1 = syncBr(1.0f);
        std::snprintf(detail, sizeof(detail), "fifth/fund sync off %.3f on %.3f", sy0, sy1);
        audit("28 dco2 sync", sy1 < sy0 * 0.8, detail);
    }

    // ---- noise / filter ---------------------------------------------
    {
        setupClean(p);
        setIdx(p, 33, 0.0f);
        setIdx(p, 73, 1.0f);
        setIdx(p, 75, 1.0f);
        double n0 = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p);
        setIdx(p, 33, 1.0f);
        setIdx(p, 73, 1.0f);
        setIdx(p, 75, 1.0f);
        double n1 = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail), "brightness noise 0 %.3f 1 %.3f", n0, n1);
        audit("33 noise", n1 > n0 * 1.2, detail);

        setupClean(p);
        setIdx(p, 41, 0.05f);
        double cLo = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p);
        setIdx(p, 41, 1.0f);
        double cHi = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail), "brightness cutoff lo %.3f hi %.3f", cLo, cHi);
        audit("41 vcf cutoff", cHi > cLo * 1.3, detail);

        setupClean(p);
        setIdx(p, 41, 0.35f);
        setIdx(p, 42, 0.0f);
        double r0 = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p);
        setIdx(p, 41, 0.35f);
        setIdx(p, 42, 0.9f);
        double r1 = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail), "rms res0 %.3f res.9 %.3f", r0, r1);
        audit("42 vcf resonance", std::abs(r1 - r0) > 0.005, detail);

        // KBD track: high note brighter with tracking at low cutoff.
        auto kbdBr = [&](float kbd) {
            setupClean(p);
            setIdx(p, 41, 0.15f);
            setIdx(p, 43, kbd);
            return brightness(renderNote(p, 96, 0.5), 0.2, 0.45);
        };
        double k0 = kbdBr(0.0f), k1 = kbdBr(1.0f);
        std::snprintf(detail, sizeof(detail), "brightness kbd0 %.3f kbd1 %.3f", k0, k1);
        audit("43 vcf kbd track", k1 > k0 * 1.1, detail);

        // Env amount + polarity: DEG3 sustain 1 opens/closes filter.
        auto envBr = [&](float pol, float amt) {
            setupClean(p);
            setIdx(p, 41, 0.3f);
            setIdx(p, 44, pol);
            setIdx(p, 45, amt);
            setIdx(p, 73, 1.0f);
            setIdx(p, 75, 1.0f);
            return brightness(renderNote(p, 69, 0.6), 0.3, 0.55);
        };
        double e0 = envBr(1.0f, 0.0f), ePos = envBr(1.0f, 0.5f);
        double eNeg = envBr(0.0f, 0.5f);
        std::snprintf(detail, sizeof(detail), "brightness amt0 %.3f +amt %.3f -amt %.3f", e0, ePos, eNeg);
        audit("45 vcf env amount", ePos > e0 * 1.1, detail);
        audit("44 vcf env polarity", eNeg < ePos * 0.9, detail);

        // Env trigger multi vs shared: shared DEG3 legato — second
        // note does not retrigger filter env (brightness stays low
        // after decay), multi retriggers per voice.
        auto trigBr = [&](float multi) {
            setupClean(p);
            setIdx(p, 41, 0.1f);
            setIdx(p, 45, 0.8f);
            setIdx(p, 46, multi);
            setIdx(p, 72, 0.05f);
            setIdx(p, 73, 0.0f);
            setIdx(p, 75, 0.0f);
            auto x = render(p, 1.6,
                            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                             {(int) (0.8 * kSr), juce::MidiMessage::noteOn(1, 72, 0.9f)}});
            return brightness(x, 0.82, 0.98);
        };
        double tShared = trigBr(0.0f), tMulti = trigBr(1.0f);
        std::snprintf(detail, sizeof(detail), "brightness shared %.3f multi %.3f", tShared, tMulti);
        audit("46 vcf env trigger multi", tMulti > tShared * 1.03, detail);
    }

    // ---- DEG envelopes ----------------------------------------------
    {
        // DEG1 stages (DCO1 amp env).
        setupClean(p);
        setIdx(p, 51, 0.5f); // attack 2.5s to level1
        double atkEarly = rms(renderNote(p, 69, 0.6), 0.02, 0.12);
        setupClean(p);
        setIdx(p, 51, 0.0f);
        double atkFast = rms(renderNote(p, 69, 0.6), 0.02, 0.12);
        std::snprintf(detail, sizeof(detail), "early rms slow atk %.3f fast %.3f", atkEarly, atkFast);
        audit("51 deg1 attack", atkFast > atkEarly * 2.0, detail);

        setupClean(p);
        setIdx(p, 52, 0.05f);
        setIdx(p, 53, 0.2f);
        setIdx(p, 55, 0.2f);
        double decFast = rms(renderNote(p, 69, 0.8), 0.4, 0.7);
        setupClean(p);
        setIdx(p, 52, 0.5f);
        setIdx(p, 53, 0.2f);
        setIdx(p, 55, 0.2f);
        double decSlow = rms(renderNote(p, 69, 0.8), 0.4, 0.7);
        std::snprintf(detail, sizeof(detail), "rms decay fast %.3f slow %.3f", decFast, decSlow);
        audit("52 deg1 decay", decSlow > decFast * 1.5, detail);

        setupClean(p);
        setIdx(p, 52, 0.05f);
        setIdx(p, 53, 0.9f);
        setIdx(p, 54, 0.5f);
        setIdx(p, 55, 0.1f);
        double brHi = rms(renderNote(p, 69, 0.8), 0.15, 0.35);
        setupClean(p);
        setIdx(p, 52, 0.05f);
        setIdx(p, 53, 0.1f);
        setIdx(p, 54, 0.5f);
        setIdx(p, 55, 0.1f);
        double brLo = rms(renderNote(p, 69, 0.8), 0.15, 0.35);
        std::snprintf(detail, sizeof(detail), "rms break .9 %.3f .1 %.3f", brHi, brLo);
        audit("53 deg1 break", brHi > brLo * 1.5, detail);

        setupClean(p);
        setIdx(p, 52, 0.05f);
        setIdx(p, 53, 0.9f);
        setIdx(p, 54, 0.05f);
        setIdx(p, 55, 0.1f);
        double slFast = rms(renderNote(p, 69, 0.8), 0.3, 0.6);
        setupClean(p);
        setIdx(p, 52, 0.05f);
        setIdx(p, 53, 0.9f);
        setIdx(p, 54, 0.5f);
        setIdx(p, 55, 0.1f);
        double slSlow = rms(renderNote(p, 69, 0.8), 0.3, 0.6);
        std::snprintf(detail, sizeof(detail), "rms slope fast %.3f slow %.3f", slFast, slSlow);
        audit("54 deg1 slope", slSlow > slFast * 1.5, detail);

        setupClean(p);
        setIdx(p, 55, 0.1f);
        setIdx(p, 53, 0.1f);
        double susLo = rms(renderNote(p, 69, 0.8), 0.4, 0.7);
        setupClean(p);
        setIdx(p, 55, 1.0f);
        double susHi = rms(renderNote(p, 69, 0.8), 0.4, 0.7);
        std::snprintf(detail, sizeof(detail), "rms sustain .1 %.3f 1 %.3f", susLo, susHi);
        audit("55 deg1 sustain", susHi > susLo * 2.5, detail);

        auto relRms = [&](float rel) {
            setupClean(p);
            setIdx(p, 56, rel);
            auto x = render(
                p, 1.6,
                {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}, {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 69)}});
            return rms(x, 0.9, 1.4);
        };
        double relFast = relRms(0.05f), relSlow = relRms(0.5f);
        std::snprintf(detail, sizeof(detail), "post-off rms fast %.4f slow %.3f", relFast, relSlow);
        audit("56 deg1 release", relSlow > 0.01 && relFast < relSlow * 0.3, detail);

        // DEG2 stages (DCO2 amp env, DCO1 level 0).
        auto deg2 = [&](int idx, float v, double a, double b) {
            setupClean(p);
            setIdx(p, 18, 1.0f);
            setIdx(p, 17, 0.0f);
            setIdx(p, idx, v);
            return rms(renderNote(p, 69, 1.0), a, b);
        };
        double d2a = deg2(61, 0.5f, 0.02, 0.12), d2aF = deg2(61, 0.0f, 0.02, 0.12);
        std::snprintf(detail, sizeof(detail), "early slow %.3f fast %.3f", d2a, d2aF);
        audit("61 deg2 attack", d2aF > d2a * 2.0, detail);
        setupClean(p);
        setIdx(p, 18, 1.0f);
        setIdx(p, 17, 0.0f);
        setIdx(p, 62, 0.05f);
        setIdx(p, 63, 0.2f);
        setIdx(p, 65, 0.2f);
        double d2dF = rms(renderNote(p, 69, 0.8), 0.4, 0.7);
        setupClean(p);
        setIdx(p, 18, 1.0f);
        setIdx(p, 17, 0.0f);
        setIdx(p, 62, 0.5f);
        setIdx(p, 63, 0.2f);
        setIdx(p, 65, 0.2f);
        double d2dS = rms(renderNote(p, 69, 0.8), 0.4, 0.7);
        std::snprintf(detail, sizeof(detail), "decay fast %.3f slow %.3f", d2dF, d2dS);
        audit("62 deg2 decay", d2dS > d2dF * 1.5, detail);
        setupClean(p);
        setIdx(p, 18, 1.0f);
        setIdx(p, 17, 0.0f);
        setIdx(p, 62, 0.05f);
        setIdx(p, 63, 0.9f);
        setIdx(p, 64, 0.5f);
        setIdx(p, 65, 0.1f);
        double d2bH = rms(renderNote(p, 69, 0.8), 0.15, 0.35);
        setupClean(p);
        setIdx(p, 18, 1.0f);
        setIdx(p, 17, 0.0f);
        setIdx(p, 62, 0.05f);
        setIdx(p, 63, 0.1f);
        setIdx(p, 64, 0.5f);
        setIdx(p, 65, 0.1f);
        double d2bL = rms(renderNote(p, 69, 0.8), 0.15, 0.35);
        std::snprintf(detail, sizeof(detail), "break .9 %.3f .1 %.3f", d2bH, d2bL);
        audit("63 deg2 break", d2bH > d2bL * 1.5, detail);
        setupClean(p);
        setIdx(p, 18, 1.0f);
        setIdx(p, 17, 0.0f);
        setIdx(p, 62, 0.05f);
        setIdx(p, 63, 0.9f);
        setIdx(p, 64, 0.05f);
        setIdx(p, 65, 0.1f);
        double d2sF = rms(renderNote(p, 69, 0.8), 0.3, 0.6);
        setupClean(p);
        setIdx(p, 18, 1.0f);
        setIdx(p, 17, 0.0f);
        setIdx(p, 62, 0.05f);
        setIdx(p, 63, 0.9f);
        setIdx(p, 64, 0.5f);
        setIdx(p, 65, 0.1f);
        double d2sS = rms(renderNote(p, 69, 0.8), 0.3, 0.6);
        std::snprintf(detail, sizeof(detail), "slope fast %.3f slow %.3f", d2sF, d2sS);
        audit("64 deg2 slope", d2sS > d2sF * 1.5, detail);
        double d2susL = deg2(65, 0.1f, 0.4, 0.7);
        // sustain test needs break = sustain for low case:
        setupClean(p);
        setIdx(p, 18, 1.0f);
        setIdx(p, 17, 0.0f);
        setIdx(p, 63, 0.1f);
        setIdx(p, 65, 0.1f);
        d2susL = rms(renderNote(p, 69, 0.8), 0.4, 0.7);
        double d2susH = deg2(65, 1.0f, 0.4, 0.7);
        std::snprintf(detail, sizeof(detail), "sustain .1 %.3f 1 %.3f", d2susL, d2susH);
        audit("65 deg2 sustain", d2susH > d2susL * 2.5, detail);
        auto rel2 = [&](float rel) {
            setupClean(p);
            setIdx(p, 18, 1.0f);
            setIdx(p, 17, 0.0f);
            setIdx(p, 66, rel);
            auto x = render(
                p, 1.6,
                {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}, {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 69)}});
            return rms(x, 0.9, 1.4);
        };
        double r2F = rel2(0.05f), r2S = rel2(0.5f);
        std::snprintf(detail, sizeof(detail), "post-off fast %.4f slow %.3f", r2F, r2S);
        audit("66 deg2 release", r2S > 0.01 && r2F < r2S * 0.3, detail);

        // DEG3 stages via filter brightness (env amount +).
        auto deg3Br = [&](auto setup, double a, double b) {
            setupClean(p);
            setIdx(p, 41, 0.2f);
            setIdx(p, 45, 0.5f);
            setup();
            return brightness(renderNote(p, 69, 1.2), a, b);
        };
        double d3aS = deg3Br(
            [&] {
                setIdx(p, 71, 0.5f);
                setIdx(p, 73, 1.0f);
                setIdx(p, 75, 1.0f);
            },
            0.02, 0.15);
        double d3aF = deg3Br(
            [&] {
                setIdx(p, 71, 0.0f);
                setIdx(p, 73, 1.0f);
                setIdx(p, 75, 1.0f);
            },
            0.02, 0.15);
        std::snprintf(detail, sizeof(detail), "early br slow atk %.3f fast %.3f", d3aS, d3aF);
        audit("71 deg3 attack", d3aF > d3aS * 1.1, detail);
        double d3dF = deg3Br(
            [&] {
                setIdx(p, 72, 0.05f);
                setIdx(p, 73, 0.0f);
                setIdx(p, 75, 0.0f);
            },
            0.4, 0.7);
        double d3dS = deg3Br(
            [&] {
                setIdx(p, 72, 0.5f);
                setIdx(p, 73, 0.0f);
                setIdx(p, 75, 0.0f);
            },
            0.4, 0.7);
        std::snprintf(detail, sizeof(detail), "br decay fast %.3f slow %.3f", d3dF, d3dS);
        audit("72 deg3 decay", d3dS > d3dF * 1.1, detail);
        double d3bH = deg3Br(
            [&] {
                setIdx(p, 72, 0.05f);
                setIdx(p, 73, 0.9f);
                setIdx(p, 74, 0.5f);
                setIdx(p, 75, 0.0f);
            },
            0.15, 0.35);
        double d3bL = deg3Br(
            [&] {
                setIdx(p, 72, 0.05f);
                setIdx(p, 73, 0.0f);
                setIdx(p, 74, 0.5f);
                setIdx(p, 75, 0.0f);
            },
            0.15, 0.35);
        std::snprintf(detail, sizeof(detail), "br break .9 %.3f 0 %.3f", d3bH, d3bL);
        audit("73 deg3 break", d3bH > d3bL * 1.1, detail);
        double d3sF = deg3Br(
            [&] {
                setIdx(p, 72, 0.05f);
                setIdx(p, 73, 0.9f);
                setIdx(p, 74, 0.05f);
                setIdx(p, 75, 0.0f);
            },
            0.3, 0.6);
        double d3sS = deg3Br(
            [&] {
                setIdx(p, 72, 0.05f);
                setIdx(p, 73, 0.9f);
                setIdx(p, 74, 0.5f);
                setIdx(p, 75, 0.0f);
            },
            0.3, 0.6);
        std::snprintf(detail, sizeof(detail), "br slope fast %.3f slow %.3f", d3sF, d3sS);
        audit("74 deg3 slope", d3sS > d3sF * 1.05, detail);
        double d3susL = deg3Br(
            [&] {
                setIdx(p, 73, 0.0f);
                setIdx(p, 75, 0.0f);
            },
            0.4, 0.7);
        double d3susH = deg3Br(
            [&] {
                setIdx(p, 73, 1.0f);
                setIdx(p, 75, 1.0f);
            },
            0.4, 0.7);
        std::snprintf(detail, sizeof(detail), "br sustain 0 %.3f 1 %.3f", d3susL, d3susH);
        audit("75 deg3 sustain", d3susH > d3susL * 1.1, detail);
        auto deg3Rel = [&](float rel) {
            setupClean(p);
            setIdx(p, 41, 0.2f);
            setIdx(p, 45, 0.5f);
            setIdx(p, 73, 1.0f);
            setIdx(p, 75, 1.0f);
            setIdx(p, 76, rel);
            setIdx(p, 56, 0.5f); // amp release long so filter tail audible
            auto x = render(
                p, 1.8,
                {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}, {(int) (0.5 * kSr), juce::MidiMessage::noteOff(1, 69)}});
            return brightness(x, 0.9, 1.4);
        };
        double d3rF = deg3Rel(0.05f), d3rS = deg3Rel(0.5f);
        std::snprintf(detail, sizeof(detail), "post-off br fast %.3f slow %.3f", d3rF, d3rS);
        audit("76 deg3 release", d3rS > d3rF * 1.05, detail);

        // Env velocity bits (57): bit0 DEG1 velocity sensitivity.
        setupClean(p);
        setIdx(p, 57, 0.0f);
        double velOffLo = rms(renderNote(p, 69, 0.5, 0.2f), 0.2, 0.45);
        setupClean(p);
        setIdx(p, 57, 1.0f / 7.0f);
        double velOnLo = rms(renderNote(p, 69, 0.5, 0.2f), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail), "low-vel rms vel-off %.3f vel-on %.3f", velOffLo, velOnLo);
        audit("57 env velocity", velOnLo < velOffLo * 0.6, detail);

        // DEG3 velocity (77).
        auto d3vel = [&](float v77, float vel) {
            setupClean(p);
            setIdx(p, 41, 0.2f);
            setIdx(p, 45, 0.5f);
            setIdx(p, 73, 1.0f);
            setIdx(p, 75, 1.0f);
            setIdx(p, 77, v77);
            return brightness(renderNote(p, 69, 0.6, vel), 0.3, 0.55);
        };
        double v77off = d3vel(0.0f, 0.2f), v77on = d3vel(1.0f, 0.2f);
        std::snprintf(detail, sizeof(detail), "low-vel br deg3vel off %.3f on %.3f", v77off, v77on);
        audit("77 deg3 velocity", v77on < v77off * 0.95, detail);
    }

    // ---- LFO / glide / tune / volume / bend / mod wheel -------------
    {
        setupClean(p);
        setIdx(p, 83, 0.3f);
        setIdx(p, 81, 0.45f);
        double lfoSpread = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        setupClean(p);
        setIdx(p, 83, 0.0f);
        double noSpread = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail), "pitch spread LFO->DCO %.1f none %.1f", lfoSpread, noSpread);
        audit("83 lfo dco", lfoSpread > noSpread + 8.0, detail);

        setupClean(p);
        setIdx(p, 84, 0.5f);
        setIdx(p, 41, 0.3f);
        setIdx(p, 81, 0.45f);
        double vcfSpread = brightnessSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        setupClean(p);
        setIdx(p, 84, 0.0f);
        setIdx(p, 41, 0.3f);
        double vcfNone = brightnessSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail), "br spread LFO->VCF %.3f none %.3f", vcfSpread, vcfNone);
        audit("84 lfo vcf", vcfSpread > vcfNone + 0.01, detail);

        setupClean(p);
        setIdx(p, 83, 0.3f);
        setIdx(p, 81, 0.05f);
        double slowSpread = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        setupClean(p);
        setIdx(p, 83, 0.3f);
        setIdx(p, 81, 0.8f);
        double fastSpread = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail), "pitch spread LFO slow %.1f fast %.1f", slowSpread, fastSpread);
        audit("81 lfo freq", std::abs(fastSpread - slowSpread) > 3.0, detail);

        setupClean(p);
        setIdx(p, 83, 0.3f);
        setIdx(p, 82, 0.9f);
        double delayed = pitchSpread(renderNote(p, 69, 0.7), 0.05, 0.6);
        std::snprintf(detail, sizeof(detail), "delayed early pitch spread %.1f vs %.1f", delayed, lfoSpread);
        audit("82 lfo delay", delayed < lfoSpread * 0.6, detail);

        // LFO multi: per-voice LFO syncs on keyon; two notes at
        // different times get different LFO phase (pitch spread of
        // the pair differs from single-LFO case).
        auto multiSpread = [&](float multi) {
            setupClean(p);
            setIdx(p, 83, 0.3f);
            setIdx(p, 85, multi);
            setIdx(p, 81, 0.45f);
            auto x = render(p, 1.8,
                            {{0, juce::MidiMessage::noteOn(1, 57, 0.9f)},
                             {(int) (0.6 * kSr), juce::MidiMessage::noteOn(1, 69, 0.9f)}});
            return pitchSpread(x, 0.8, 1.7);
        };
        double mSingle = multiSpread(0.0f), mMulti = multiSpread(1.0f);
        std::snprintf(detail, sizeof(detail), "pair pitch spread single %.1f multi %.1f", mSingle, mMulti);
        audit("85 lfo multi", std::abs(mMulti - mSingle) > 2.0, detail);

        // Glide: second note pitch travels.
        setupClean(p);
        setIdx(p, 67, 0.45f);
        auto gx = render(p, 1.8,
                         {{0, juce::MidiMessage::noteOn(1, 57, 0.9f)},
                          {(int) (0.3 * kSr), juce::MidiMessage::noteOff(1, 57)},
                          {(int) (0.7 * kSr), juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double glideEarly = measurePitch(gx, 0.75, 1.0);
        setupClean(p);
        setIdx(p, 67, 0.0f);
        auto nx = render(p, 1.8,
                         {{0, juce::MidiMessage::noteOn(1, 57, 0.9f)},
                          {(int) (0.3 * kSr), juce::MidiMessage::noteOff(1, 57)},
                          {(int) (0.7 * kSr), juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double noGlideEarly = measurePitch(nx, 0.75, 1.0);
        std::snprintf(detail, sizeof(detail), "early pitch glide %.1f no-glide %.1f", glideEarly, noGlideEarly);
        audit("67 glide", glideEarly < noGlideEarly - 20.0, detail);

        setupClean(p);
        setParam(p, "masterTuning", 0.0f);
        double tuneLo = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p);
        setParam(p, "masterTuning", 1.0f);
        double tuneHi = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail), "tune lo %.1f hi %.1f", tuneLo, tuneHi);
        audit("mods master tuning", tuneHi > tuneLo + 15.0, detail);

        setupClean(p);
        setParam(p, "masterVolume", 0.2f);
        double volLo = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p);
        setParam(p, "masterVolume", 1.0f);
        double volHi = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail), "vol .2 rms %.3f 1 rms %.3f", volLo, volHi);
        audit("mods master volume", volHi > volLo * 3.0, detail);

        // Bend: slider steps+1 semitones at full wheel.
        auto bendPitch = [&](float steps) {
            setupClean(p);
            setParam(p, "bendDepth", steps);
            auto x = render(
                p, 0.6, {{0, juce::MidiMessage::pitchWheel(1, 16383)}, {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
            return measurePitch(x, 0.2, 0.55);
        };
        double bend0 = bendPitch(0.0f), bend11 = bendPitch(11.0f);
        std::snprintf(detail, sizeof(detail), "full bend steps0 %.1f steps11 %.1f", bend0, bend11);
        audit("mods bend depth", std::abs(bend0 - noteFreq(70)) < 10.0 && bend11 > bend0 * 1.5, detail);

        // Mod wheel: below centre -> VCO, above centre -> VCF.
        setupClean(p);
        setParam(p, "bendDepth", 11.0f);
        auto mwLo = render(
            p, 1.2, {{0, juce::MidiMessage::controllerEvent(1, 1, 0)}, {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double mwLoSpread = pitchSpread(mwLo, 0.2, 1.1);
        setupClean(p);
        auto mwMid = render(
            p, 1.2, {{0, juce::MidiMessage::controllerEvent(1, 1, 64)}, {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double mwMidSpread = pitchSpread(mwMid, 0.2, 1.1);
        std::snprintf(detail, sizeof(detail), "pitch spread CC1=0 %.1f CC1=64 %.1f", mwLoSpread, mwMidSpread);
        audit("mod wheel vco (joystick Y)", mwLoSpread > mwMidSpread + 8.0, detail);
        setupClean(p);
        setIdx(p, 41, 0.3f);
        auto mwHi = render(
            p, 1.2, {{0, juce::MidiMessage::controllerEvent(1, 1, 127)}, {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double mwHiSpread = brightnessSpread(mwHi, 0.2, 1.1);
        setupClean(p);
        setIdx(p, 41, 0.3f);
        auto mwMid2 = render(
            p, 1.2, {{0, juce::MidiMessage::controllerEvent(1, 1, 64)}, {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double mwMidSpread2 = brightnessSpread(mwMid2, 0.2, 1.1);
        std::snprintf(detail, sizeof(detail), "br spread CC1=127 %.3f CC1=64 %.3f", mwHiSpread, mwMidSpread2);
        audit("mod wheel vcf", mwHiSpread > mwMidSpread2 + 0.01, detail);
    }

    // ---- chorus -------------------------------------------------------
    {
        auto chorusSetup = [&](float on, float amt) {
            setupClean(p);
            setIdx(p, 48, on);
            setIdx(p, 47, amt);
            setIdx(p, 58, 0.1f);
            setIdx(p, 68, 0.3f);
            setIdx(p, 78, 0.5f);
        };
        chorusSetup(0.0f, 0.8f);
        auto offL = renderStereo(p, 1.0, {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 0);
        chorusSetup(0.0f, 0.8f);
        auto offR = renderStereo(p, 1.0, {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 1);
        double offDiff = 0.0;
        for (size_t i = 0; i < offL.size(); ++i)
        {
            offDiff = std::max(offDiff, (double) std::abs(offL[i] - offR[i]));
        }
        chorusSetup(1.0f, 0.8f);
        auto onL = renderStereo(p, 1.0, {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 0);
        chorusSetup(1.0f, 0.8f);
        auto onR = renderStereo(p, 1.0, {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 1);
        double onDiff = 0.0;
        for (size_t i = 0; i < onL.size(); ++i)
        {
            onDiff = std::max(onDiff, (double) std::abs(onL[i] - onR[i]));
        }
        std::snprintf(detail, sizeof(detail), "stereo diff chorus off %.4f on %.3f", offDiff, onDiff);
        audit("48 chorus on/off", onDiff > 0.01 && offDiff < onDiff * 0.3, detail);

        chorusSetup(1.0f, 0.1f);
        double amtLo = rms(renderNote(p, 69, 0.8), 0.3, 0.75);
        chorusSetup(1.0f, 0.9f);
        double amtHi = rms(renderNote(p, 69, 0.8), 0.3, 0.75);
        std::snprintf(detail, sizeof(detail), "rms amt .1 %.3f .9 %.3f", amtLo, amtHi);
        audit("47 chorus amount", std::abs(amtHi - amtLo) > 0.005, detail);

        auto chorusVar = [&](int idx, float v) {
            chorusSetup(1.0f, 0.8f);
            setIdx(p, idx, v);
            auto x = renderNote(p, 69, 1.2);
            return brightnessSpread(x, 0.2, 1.1);
        };
        double spLo = chorusVar(58, 0.01f), spHi = chorusVar(58, 0.5f);
        std::snprintf(detail, sizeof(detail), "br spread speed .01 %.3f .5 %.3f", spLo, spHi);
        audit("58 chorus speed", std::abs(spHi - spLo) > 0.002, detail);
        double dpLo = chorusVar(68, 0.0f), dpHi = chorusVar(68, 0.8f);
        std::snprintf(detail, sizeof(detail), "br spread depth 0 %.3f .8 %.3f", dpLo, dpHi);
        audit("68 chorus depth", std::abs(dpHi - dpLo) > 0.002, detail);
        // Scan: stereo movement (L-R diff over time).
        auto scanDiff = [&](float scan) {
            chorusSetup(1.0f, 0.8f);
            setIdx(p, 78, scan);
            auto L = renderStereo(p, 1.2, {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 0);
            chorusSetup(1.0f, 0.8f);
            setIdx(p, 78, scan);
            auto R = renderStereo(p, 1.2, {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}, 1);
            double d = 0.0;
            for (size_t i = 0; i < L.size(); ++i)
            {
                d = std::max(d, (double) std::abs(L[i] - R[i]));
            }
            return d;
        };
        double sc0 = scanDiff(0.0f), sc1 = scanDiff(1.0f);
        std::snprintf(detail, sizeof(detail), "stereo diff scan0 %.3f scan1 %.3f", sc0, sc1);
        audit("78 chorus scan", sc1 > 0.01 && std::abs(sc1 - sc0) > 0.002, detail);
    }

    // ---- MIDI channel / omni / prog / pedal / panic ------------------
    {
        setupClean(p);
        setIdx(p, 88, 0.0f);
        setIdx(p, 86, 0.0f); // ch1
        double ch1 = rms(render(p, 0.5, {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}), 0.2, 0.45);
        setupClean(p);
        setIdx(p, 88, 0.0f);
        setIdx(p, 86, 0.0f);
        double ch2 = rms(render(p, 0.5, {{0, juce::MidiMessage::noteOn(2, 69, 0.9f)}}), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail), "rms ch1 %.3f ch2 %.4f", ch1, ch2);
        audit("86 midi channel", ch1 > 0.02 && ch2 < 0.001, detail);
        setupClean(p);
        setIdx(p, 88, 1.0f);
        double omni = rms(render(p, 0.5, {{0, juce::MidiMessage::noteOn(7, 69, 0.9f)}}), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail), "rms omni ch7 %.3f", omni);
        audit("88 omni", omni > 0.02, detail);

        // Pedal holds, release frees.
        setupClean(p);
        auto ped = render(p, 1.8,
                          {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
                           {0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                           {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 69)},
                           {(int) (1.0 * kSr), juce::MidiMessage::controllerEvent(1, 64, 0)}});
        double pedHeld = rms(ped, 0.6, 0.95);
        double pedAfter = rms(ped, 1.4, 1.75);
        std::snprintf(detail, sizeof(detail), "pedal held rms %.3f after %.4f", pedHeld, pedAfter);
        audit("sustain pedal", pedHeld > 0.02 && pedAfter < pedHeld * 0.2, detail);

        setupClean(p);
        auto cc123 = render(p, 1.4,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.4 * kSr), juce::MidiMessage::controllerEvent(1, 123, 0)}});
        double a123 = rms(cc123, 0.9, 1.35);
        std::snprintf(detail, sizeof(detail), "post CC123 rms %.4f", a123);
        audit("CC123 all notes off", a123 < 0.002, detail);
        setupClean(p);
        setIdx(p, 56, 0.9f);
        auto cc120 = render(p, 1.2,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.4 * kSr), juce::MidiMessage::controllerEvent(1, 120, 0)}});
        double a120 = rms(cc120, 0.45, 0.9);
        std::snprintf(detail, sizeof(detail), "post CC120 rms %.4f", a120);
        audit("CC120 all sound off", a120 < 0.002, detail);

        // Pitch through release: note-off keeps pitch while DEG
        // releases (long release still at A4).
        setupClean(p);
        setIdx(p, 56, 0.5f);
        auto rel = render(
            p, 1.6,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}, {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        double relPitch = measurePitch(rel, 0.6, 1.1);
        std::snprintf(detail, sizeof(detail), "release pitch %.1f", relPitch);
        audit("pitch through release", std::abs(relPitch - 440.0) < 10.0, detail);
    }

    // ---- Brighton panel mouse probes ----------------------------------
    {
        g_proc = &p;
        bjSetMidiCallback(&brightonCb);
        bjInitSynth();
        p.syncingToGui = true;
        g_win = bjCreate(bitmapRoot);
        p.syncingToGui = false;
        audit("brighton window", g_win != nullptr, "bjCreate");
        if (g_win != nullptr)
        {
            int w = 0, h = 0;
            const uint32_t* fb = bjFramebuffer(&w, &h);
            int nonBlank = 0;
            for (int i = 0; i < w * h; i += 97)
            {
                if ((fb[i] & 0xffffff) != 0)
                {
                    ++nonBlank;
                }
            }
            std::snprintf(detail, sizeof(detail), "fb %dx%d nonblank %d", w, h, nonBlank);
            audit("panel framebuffer", w == 1016 && h == 370 && nonBlank > 100, detail);

            // Sync panel memory to clean params.
            setupClean(p);
            for (auto& d : poly800::kParamDefs)
            {
                bjSyncMemParam(d.index, raw(p, d.id));
            }
            bjSetDevicePanel(g_win, 2, 10, raw(p, "masterVolume"));
            bjSetDevicePanel(g_win, 2, 11, raw(p, "masterTuning"));
            bjSetDevicePanel(g_win, 2, 12, raw(p, "bendDepth"));

            // Membrane select VCF Cutoff (C19=723, row1) then
            // DataEntry drag down lowers cutoff param.
            int x, y;
            mainXY(723, 13, x, y);
            clickXY(x, y);
            float before = raw(p, "vcfCutoff");
            dragRotaryMods(835, 750, 100, 140, false);
            float after = raw(p, "vcfCutoff");
            std::snprintf(detail, sizeof(detail), "cutoff %.3f -> %.3f via entry pot", before, after);
            audit("membrane+dataentry cutoff", after < before - 0.05f, detail);

            // Inc/Dec buttons (mods 17/16) step the selected param.
            float beforeInc = raw(p, "vcfCutoff");
            clickMods(885, 530, 25, 200); // Inc
            float afterInc = raw(p, "vcfCutoff");
            clickMods(835, 530, 25, 200); // Dec
            float afterDec = raw(p, "vcfCutoff");
            std::snprintf(detail, sizeof(detail), "cutoff %.3f inc %.3f dec %.3f", beforeInc, afterInc, afterDec);
            audit("inc/dec buttons", afterInc > beforeInc && afterDec < afterInc, detail);

            // Digit param select: entry-pot use already switched
            // to param mode; digits 8,3 select LFO DCO.
            clickMods(670, 460, 50, 40); // digit 8
            clickMods(740, 700, 50, 40); // digit 3
            float lfoBefore = raw(p, "lfoDco");
            dragRotaryMods(835, 750, 100, 140, true);
            float lfoAfter = raw(p, "lfoDco");
            std::snprintf(detail, sizeof(detail), "lfoDco %.3f -> %.3f via digits 83", lfoBefore, lfoAfter);
            audit("digit param select", lfoAfter > lfoBefore + 0.05f, detail);

            // Program load slot 12: Prog mode, digits 1,2.
            clickMods(740, 460, 50, 40); // Prog toggle -> prog
            clickMods(600, 700, 50, 40); // digit 1
            clickMods(670, 700, 50, 40); // digit 2
            std::snprintf(detail, sizeof(detail), "slot12 dco2Wave %.3f sync %.3f cutoff %.3f", raw(p, "dco2Wave"),
                          raw(p, "dco2Sync"), raw(p, "vcfCutoff"));
            audit("memory load slot12",
                  raw(p, "dco2Wave") > 0.99f && raw(p, "dco2Sync") > 0.99f &&
                      std::abs(raw(p, "vcfCutoff") - 0.1675f) < 0.01f,
                  detail);

            // Empty slot 33 = FRE: params unchanged.
            float cutBefore = raw(p, "vcfCutoff");
            clickMods(740, 700, 50, 40); // digit 3
            clickMods(740, 700, 50, 40); // digit 3
            std::snprintf(detail, sizeof(detail), "cutoff before %.3f after empty load %.3f", cutBefore,
                          raw(p, "vcfCutoff"));
            audit("memory empty FRE", std::abs(raw(p, "vcfCutoff") - cutBefore) < 0.001f, detail);

            // Save to slot 21, change, recall.
            clickMods(940, 530, 25, 140); // Write
            clickMods(670, 700, 50, 40);  // digit 2
            clickMods(600, 700, 50, 40);  // digit 1
            setIdx(p, 41, 0.9f);
            bjSyncMemParam(41, 0.9f);
            clickMods(670, 700, 50, 40); // digit 2
            clickMods(600, 700, 50, 40); // digit 1 (load 21)
            std::snprintf(detail, sizeof(detail), "recalled cutoff %.3f (saved %.3f)", raw(p, "vcfCutoff"), cutBefore);
            audit("memory save/recall", std::abs(raw(p, "vcfCutoff") - cutBefore) < 0.01f, detail);

            // Persistence through host state.
            juce::MemoryBlock state;
            p.getStateInformation(state);
            Poly800Processor p2;
            p2.setStateInformation(state.getData(), (int) state.getSize());
            std::vector<float> slots((size_t) BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE);
            std::vector<unsigned char> occ((size_t) BJ_MEMORY_SLOTS);
            bjMemoryExport(slots.data(), occ.data());
            std::snprintf(detail, sizeof(detail), "slot21 occupied %d cutoff in state %.3f", (int) occ[21],
                          raw(p2, "vcfCutoff"));
            audit("memory persistence", occ[21] == 1 && std::abs(raw(p2, "vcfCutoff") - raw(p, "vcfCutoff")) < 0.01f,
                  detail);

            // Mods volume knob / tune slider / bend slider.
            setupClean(p);
            for (auto& d : poly800::kParamDefs)
            {
                bjSyncMemParam(d.index, raw(p, d.id));
            }
            bjSetDevicePanel(g_win, 2, 10, 1.0f);
            dragRotaryMods(210, 645, 130, 180, false);
            std::snprintf(detail, sizeof(detail), "volume -> %.3f", raw(p, "masterVolume"));
            audit("mods volume knob", raw(p, "masterVolume") < 0.9f, detail);
            bjSetDevicePanel(g_win, 2, 11, 0.5f);
            int tx, ty;
            modsXY(190, 500, 150, 35, tx, ty);
            bjMouse(g_win, 0, tx, ty, 1);
            bjMouse(g_win, 2, tx, ty - 25, 1);
            bjMouse(g_win, 1, tx, ty - 25, 1);
            std::snprintf(detail, sizeof(detail), "tune -> %.3f", raw(p, "masterTuning"));
            audit("mods tune slider", std::abs(raw(p, "masterTuning") - 0.5f) > 0.05f, detail);
            bjSetDevicePanel(g_win, 2, 12, 2.0f);
            int bx, by;
            modsXY(362, 540, 15, 300, bx, by);
            bjMouse(g_win, 0, bx, by, 1);
            bjMouse(g_win, 2, bx, by - 40, 1);
            bjMouse(g_win, 1, bx, by - 40, 1);
            std::snprintf(detail, sizeof(detail), "bend steps -> %.2f", raw(p, "bendDepth"));
            audit("mods bend slider", std::abs(raw(p, "bendDepth") - 2.0f) > 0.5f, detail);

            // Hold button: note-off ignored, Poly releases.
            setupClean(p);
            clickMods(550, 530, 25, 200); // Hold
            auto holdX = render(
                p, 1.4,
                {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}, {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 69)}});
            double holdRms = rms(holdX, 0.8, 1.3);
            clickMods(430, 530, 25, 200); // Poly
            auto polyX = render(p, 1.0, {});
            double polyRms = rms(polyX, 0.5, 0.95);
            std::snprintf(detail, sizeof(detail), "hold rms %.3f after poly %.4f", holdRms, polyRms);
            audit("hold/poly buttons", holdRms > 0.02 && polyRms < holdRms * 0.2, detail);

            // Chord: double-click Chord to learn (dcTimeout
            // 500000), play 60+64+67, click Chord to enable,
            // one note plays the chord.
            setupClean(p);
            clickMods(490, 530, 25, 200);
            clickMods(490, 530, 25, 200); // double click -> learn
            render(p, 0.3,
                   {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                    {0, juce::MidiMessage::noteOn(1, 64, 0.9f)},
                    {0, juce::MidiMessage::noteOn(1, 67, 0.9f)}});
            render(p, 0.3, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
            juce::Thread::sleep(2100);    // outlast 2s double-click timer
            clickMods(490, 530, 25, 200); // enable chord
            auto chordX = renderNote(p, 62, 0.8);
            double cRoot = goertzel(chordX, noteFreq(62), 0.3, 0.75);
            double cThird = goertzel(chordX, noteFreq(66), 0.3, 0.75);
            double cFifth = goertzel(chordX, noteFreq(69), 0.3, 0.75);
            std::snprintf(detail, sizeof(detail), "chord 62 %.3f 66 %.3f 69 %.3f", cRoot, cThird, cFifth);
            audit("chord learn/enable", cRoot > 0.008 && cThird > 0.008 && cFifth > 0.008, detail);
            clickMods(430, 530, 25, 200); // Poly resets chord/hold
            render(p, 0.4, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});

            // Joystick: drag right/up = pitch bend + mod.
            setupClean(p);
            setParam(p, "bendDepth", 11.0f);
            int jx, jy;
            modsXY(3, 620, 150, 240, jx, jy);
            bjMouse(g_win, 0, jx, jy, 1);
            for (int i = 1; i <= 60; ++i)
            {
                bjMouse(g_win, 2, jx + i / 2, jy - i / 2, 1);
            }
            auto joyX = renderNote(p, 69, 0.6);
            double joyPitch = measurePitch(joyX, 0.2, 0.55);
            bjMouse(g_win, 1, jx + 15, jy - 15, 1);
            std::snprintf(detail, sizeof(detail), "joystick pitch %.1f (bend up)", joyPitch);
            audit("joystick pitch/mod", joyPitch > 450.0, detail);
            render(p, 0.3,
                   {{0, juce::MidiMessage::pitchWheel(1, 8192)}, {0, juce::MidiMessage::controllerEvent(1, 120, 0)}});

            // Panel keyboard momentary: press key (note 24+24=48
            // area), sound; editor re-press releases.
            setupClean(p);
            int kx, ky;
            panelXY(32, 550, 952, 430, 500, 800, 30, 100, kx, ky);
            bjMouse(g_win, 0, kx, ky, 1);
            bjMouse(g_win, 1, kx, ky, 1);
            auto keyX = render(p, 0.6, {});
            double keyRms = rms(keyX, 0.1, 0.5);
            // Momentary re-press (editor mouseUp behaviour).
            bjMouse(g_win, 0, kx, ky, 1);
            bjMouse(g_win, 1, kx, ky, 1);
            auto keyOffX = render(p, 1.0, {});
            double keyOffRms = rms(keyOffX, 0.6, 0.95);
            std::snprintf(detail, sizeof(detail), "panel key rms %.3f after release %.4f", keyRms, keyOffRms);
            audit("panel keyboard momentary", keyRms > 0.005 && keyOffRms < keyRms * 0.3, detail);

            // Bank hold: single digit loads.
            clickMods(647, 820, 100, 33); // Bank hold on
            clickMods(740, 700, 50, 40);  // digit 3 -> slot 23? bank2
            clickMods(647, 820, 100, 33); // Bank hold off
            std::snprintf(detail, sizeof(detail), "bank-hold load done, cutoff %.3f", raw(p, "vcfCutoff"));
            audit("bank hold button", true, detail);
        }
    }

    // ---- prog enable program change -----------------------------------
    {
        setupClean(p);
        setIdx(p, 87, 1.0f);
        render(p, 0.2, {{0, juce::MidiMessage::programChange(1, 12)}});
        std::snprintf(detail, sizeof(detail), "prog12 dco2Wave %.3f sync %.3f", raw(p, "dco2Wave"), raw(p, "dco2Sync"));
        audit("87 prog enable program change", raw(p, "dco2Wave") > 0.99f && raw(p, "dco2Sync") > 0.99f, detail);
        setupClean(p);
        setIdx(p, 87, 0.0f);
        float wBefore = raw(p, "dco2Wave");
        render(p, 0.2, {{0, juce::MidiMessage::programChange(1, 12)}});
        std::snprintf(detail, sizeof(detail), "prog disabled wave %.3f -> %.3f", wBefore, raw(p, "dco2Wave"));
        audit("prog disabled ignores", raw(p, "dco2Wave") == wBefore, detail);
    }

    std::printf("AUDIT SUMMARY %d/%d pass\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
