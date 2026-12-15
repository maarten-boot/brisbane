
// polysix_audit_test.cpp — Bristol - Korg Polysix audit.
// Every Brighton panel device: dispatch (real Brighton mouse probe)
// -> APVTS parameter -> measured DSP effect. Bristol originals
// (brightonPoly6.c / bristolpoly6.c / poly11.mem) are ground
// truth. Run from the synth folder so bitmaps/ is found:
//   ./BristolKorgPolysixTests [bitmapRoot]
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
static std::vector<float> render(PolysixProcessor& p, double seconds,
                                 std::vector<Event> events);
static void setParam(PolysixProcessor& p, const char* id, float norm)
{
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, norm));
}
static void setRawInt(PolysixProcessor& p, const char* id, int v, int hi)
{
    setParam(p, id, (float) v / (float) hi);
}
static float raw(PolysixProcessor& p, const char* id)
{
    return p.apvts.getRawParameterValue(id)->load();
}
// Clean baseline: poly, ramp 1x, sub off, filter open, sustain 1,
// chorus gain 0, MG level 0, wheels centred/default, hold off.
static void setupClean(PolysixProcessor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    setParam(p, "masterVolume", 1.0f);
    setParam(p, "masterTuning", 0.5f);
    setParam(p, "bendDepth", 0.5f);
    setRawInt(p, "transpose", 2, 3);
    setRawInt(p, "wave", 1, 3);
    setParam(p, "pwm", 0.5f);
    setParam(p, "oscTuning", 0.35f);
    setRawInt(p, "subwave", 2, 2);
    setParam(p, "noise", 0.0f);
    setParam(p, "lfoFreq", 0.5f);
    setParam(p, "lfoDelay", 0.0f);
    setParam(p, "lfoLevel", 0.0f);
    setRawInt(p, "lfoDest", 1, 2);
    setParam(p, "cutoff", 1.0f);
    setParam(p, "resonance", 0.0f);
    setParam(p, "vcfEnv", 0.0f);
    setParam(p, "vcfKbd", 0.0f);
    setParam(p, "hold", 0.0f);
    setParam(p, "modeMono", 0.0f);
    setParam(p, "modePoly", 1.0f);
    setParam(p, "vcfAttack", 0.0f);
    setParam(p, "vcfDecay", 0.1f);
    setParam(p, "vcfSustain", 1.0f);
    setParam(p, "vcfRelease", 0.1f);
    setParam(p, "vcaAttack", 0.0f);
    setParam(p, "vcaDecay", 0.1f);
    setParam(p, "vcaSustain", 1.0f);
    setParam(p, "vcaRelease", 0.1f);
    setParam(p, "ampGate", 0.0f);
    setParam(p, "ampGain", 1.0f);
    setRawInt(p, "chorusMode", 1, 3);
    setParam(p, "chorusDepth", 0.0f);
    setParam(p, "glide", 0.0f);
    render(p, 0.6, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 64, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 1, 64)},
                    {0, juce::MidiMessage::pitchWheel(1, 8192)}});
}
static std::vector<float> renderStereo(PolysixProcessor& p, double seconds,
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
static std::vector<float> render(PolysixProcessor& p, double seconds,
                                 std::vector<Event> events)
{
    return renderStereo(p, seconds, events, 0);
}
static std::vector<float> renderNote(PolysixProcessor& p, int note,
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
static PolysixProcessor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
        g_proc->handleBrightonMsg(controller, oper, value);
}
// Device centre in window pixels. Main panel (12,0) 976x560 in
// 1000-scale over 800x240 px; rotary hit box shrinks to a
// min(w,h) square (libbrighton configure).
static void devXY(float relx, float rely, float relw, float relh,
                  int& x, int& y)
{
    const double pw = 976.0 * 800.0 / 1000.0, ph = 560.0 * 240.0 / 1000.0;
    double aw = relw * pw / 1000.0, ah = relh * ph / 1000.0;
    if (relw > 50.0f) { const double m = std::min(aw, ah); aw = ah = m; }
    x = (int) (12.0 * 800.0 / 1000.0 + relx * pw / 1000.0 + aw / 2.0);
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
// Mods panel (panel 2) at (15,550), 90x435 in 1000-scale;
// mods[2] wheels at relx 290/655, rely 170, 97x620.
static void modsXY(float relx, float rely, float relw, float relh,
                   int& x, int& y)
{
    const double pw = 90.0 * 800.0 / 1000.0, ph = 435.0 * 240.0 / 1000.0;
    x = (int) (15.0 * 800.0 / 1000.0 + relx * pw / 1000.0
               + relw * pw / 2000.0);
    y = (int) (550.0 * 240.0 / 1000.0 + rely * ph / 1000.0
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

    // ---- defaults = poly11.mem ------------------------------------
    {
        PolysixProcessor p;
        bool ok = std::abs(raw(p, "masterVolume") - 0.9922f) < 0.01f
                  && std::abs(raw(p, "masterTuning") - 0.5f) < 0.01f
                  && (int) raw(p, "transpose") == 2
                  && (int) raw(p, "wave") == 2
                  && std::abs(raw(p, "pwm") - 0.9571f) < 0.01f
                  && (int) raw(p, "subwave") == 0
                  && (int) raw(p, "lfoDest") == 1
                  && std::abs(raw(p, "cutoff") - 0.4759f) < 0.01f
                  && std::abs(raw(p, "resonance") - 0.4332f) < 0.01f
                  && raw(p, "modePoly") > 0.5f
                  && raw(p, "modeMono") < 0.5f
                  && (int) raw(p, "chorusMode") == 1
                  && std::abs(raw(p, "chorusDepth") - 0.0648f) < 0.01f;
        std::snprintf(detail, sizeof(detail),
                      "cutoff %.3f reso %.3f wave %.0f chorus %.0f/%.3f",
                      raw(p, "cutoff"), raw(p, "resonance"),
                      raw(p, "wave"), raw(p, "chorusMode"),
                      raw(p, "chorusDepth"));
        audit("defaults poly11.mem", ok, detail);
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
        double level = rms(renderNote(p, 69, 0.8), 0.05, 0.45);
        std::snprintf(detail, sizeof(detail), "default patch rms %.3f", level);
        audit("defaults sound", level > 0.003, detail);
        double idle = rms(render(p, 0.5, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}}), 0.1, 0.45);
        std::snprintf(detail, sizeof(detail), "idle rms %.5f", idle);
        audit("idle silence", idle < 0.001, detail);
    }

    PolysixProcessor p;
    // ---- basic note / poly / unison / stealing ---------------------
    {
        setupClean(p);
        auto x = renderNote(p, 69, 0.6);
        double pitch = measurePitch(x, 0.2, 0.55);
        std::snprintf(detail, sizeof(detail), "A4 pitch %.1f Hz rms %.3f",
                      pitch, rms(x, 0.2, 0.55));
        audit("note A4 poly", std::abs(pitch - 440.0) < 6.0
                             && rms(x, 0.2, 0.55) > 0.02, detail);
        double single = rms(x, 0.2, 0.55);

        // 6-voice chord.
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
        audit("19 mode poly 6 voices", weakest > 0.008, detail);

        // 7th note steals the oldest (48).
        chord.push_back({(int) (0.8 * kSr),
                         juce::MidiMessage::noteOn(1, 76, 0.9f)});
        auto sx = render(p, 1.6, chord);
        double stolen = goertzel(sx, noteFreq(48), 1.1, 1.55);
        double kept = goertzel(sx, noteFreq(72), 1.1, 1.55);
        double newest = goertzel(sx, noteFreq(76), 1.1, 1.55);
        std::snprintf(detail, sizeof(detail),
                      "steal: 48 %.3f kept 72 %.3f new 76 %.3f",
                      stolen, kept, newest);
        audit("voice stealing oldest", newest > 0.008
                             && stolen < kept * 0.6, detail);

        // Poly note-off frees one voice, others keep sounding.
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
        audit("poly note-off frees voice", keptG > 0.008
                             && gone < keptG * 0.6, detail);

        // Unison (Mode Mono): 6 voices on one note, much louder.
        setupClean(p);
        setParam(p, "modeMono", 1.0f); setParam(p, "modePoly", 0.0f);
        double uni = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "single rms %.3f unison rms %.3f", single, uni);
        audit("18 mode mono unison", uni > single * 2.0, detail);
    }

    // ---- oscillator: transpose/wave/pwm/sub/noise ------------------
    {
        setupClean(p); setRawInt(p, "transpose", 0, 3);
        double low = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setRawInt(p, "transpose", 3, 3);
        double high = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "transpose 0: %.1f Hz 3: %.1f Hz", low, high);
        audit("3 osc transpose", std::abs(low - 110.0) < 5.0
                             && std::abs(high - 880.0) < 15.0, detail);

        setupClean(p); setRawInt(p, "wave", 0, 3);
        double triBr = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setRawInt(p, "wave", 1, 3);
        double rampBr = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setRawInt(p, "wave", 2, 3);
        double pulseRms = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "tri br %.3f ramp br %.3f pulse rms %.3f",
                      triBr, rampBr, pulseRms);
        audit("4 osc waveform", rampBr > triBr * 1.3 && pulseRms > 0.02,
              detail);

        // PWM knob = pulse width: narrow vs square 2nd harmonic.
        setupClean(p); setRawInt(p, "wave", 2, 3);
        setParam(p, "pwm", 0.5f);
        auto sq = renderNote(p, 69, 0.5);
        double sqH2 = goertzel(sq, 880.0, 0.2, 0.45)
                      / std::max(1e-6, goertzel(sq, 440.0, 0.2, 0.45));
        setupClean(p); setRawInt(p, "wave", 2, 3);
        setParam(p, "pwm", 0.15f);
        auto nar = renderNote(p, 69, 0.5);
        double narH2 = goertzel(nar, 880.0, 0.2, 0.45)
                       / std::max(1e-6, goertzel(nar, 440.0, 0.2, 0.45));
        std::snprintf(detail, sizeof(detail),
                      "H2/H1 width .5 %.3f width .15 %.3f", sqH2, narH2);
        audit("5 pwm width", narH2 > sqH2 + 0.1, detail);

        // Wave 3 = pulse+PWM: width sweeps, brightness spreads.
        setupClean(p); setRawInt(p, "wave", 3, 3);
        setParam(p, "pwm", 0.5f); setParam(p, "oscTuning", 0.5f);
        double pwmSpread = brightnessSpread(renderNote(p, 69, 1.2),
                                            0.2, 1.1);
        setupClean(p); setRawInt(p, "wave", 2, 3);
        setParam(p, "pwm", 0.5f);
        double noPwmSpread = brightnessSpread(renderNote(p, 69, 1.2),
                                              0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "brightness spread PWM %.3f static %.3f",
                      pwmSpread, noPwmSpread);
        audit("4 wave pulse+PWM", pwmSpread > noPwmSpread + 0.02, detail);

        // Osc-Tuning knob = PWM LFO rate (10,0 verbatim): faster
        // rate = more brightness variation segments.
        setupClean(p); setRawInt(p, "wave", 3, 3);
        setParam(p, "pwm", 0.5f); setParam(p, "oscTuning", 0.05f);
        double slowSpread = brightnessVar(renderNote(p, 69, 1.2),
                                          0.2, 1.1);
        setupClean(p); setRawInt(p, "wave", 3, 3);
        setParam(p, "pwm", 0.5f); setParam(p, "oscTuning", 0.8f);
        double fastSpread = brightnessVar(renderNote(p, 69, 1.2),
                                          0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "PWM rate slow br var %.4f fast %.4f",
                      slowSpread, fastSpread);
        audit("6 osc tuning (PWM rate)",
              std::abs(fastSpread - slowSpread) > 0.002, detail);

        // Sub oscillator -2 oct / -1 oct / off.
        setupClean(p); setRawInt(p, "subwave", 0, 2);
        auto s0 = renderNote(p, 69, 0.5);
        double sub110 = goertzel(s0, 110.0, 0.2, 0.45);
        setupClean(p); setRawInt(p, "subwave", 1, 2);
        auto s1 = renderNote(p, 69, 0.5);
        double sub220 = goertzel(s1, 220.0, 0.2, 0.45);
        double sub110b = goertzel(s1, 110.0, 0.2, 0.45);
        setupClean(p); setRawInt(p, "subwave", 2, 2);
        auto s2 = renderNote(p, 69, 0.5);
        double subOff = goertzel(s2, 110.0, 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "sub -2oct 110Hz %.3f -1oct 220Hz %.3f/110 %.3f off %.3f",
                      sub110, sub220, sub110b, subOff);
        audit("7 sub oscillator", sub110 > 0.01 && sub220 > 0.01
                             && subOff < sub110 * 0.5, detail);

        setupClean(p); setParam(p, "noise", 0.0f);
        double noNoise = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setParam(p, "noise", 1.0f);
        double withNoise = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "brightness noise off %.3f on %.3f",
                      noNoise, withNoise);
        audit("8 noise", withNoise > noNoise * 1.3, detail);
    }

    // ---- MG (LFO) ---------------------------------------------------
    {
        auto mgSetup = [&](int dest) {
            setupClean(p);
            setRawInt(p, "lfoDest", dest, 2);
            setParam(p, "lfoLevel", 1.0f);
            setParam(p, "lfoFreq", 0.45f);
            setParam(p, "lfoDelay", 0.0f);
        };
        mgSetup(2); // VCO
        double vcoSpread = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "MG->VCO pitch spread %.1f Hz", vcoSpread);
        audit("12 lfo dest VCO", vcoSpread > 8.0, detail);

        mgSetup(1); // VCF (mod amount = VCF Env knob, Bristol
                    // filter param 2 gates env+MG together)
        setParam(p, "cutoff", 0.35f);
        setParam(p, "vcfEnv", 1.0f);
        setParam(p, "vcfSustain", 0.0f);
        setParam(p, "vcfDecay", 0.05f);
        double vcfSpread = brightnessSpread(renderNote(p, 69, 1.2),
                                            0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "MG->VCF brightness spread %.3f", vcfSpread);
        audit("12 lfo dest VCF", vcfSpread > 0.02, detail);

        mgSetup(0); // VCA
        double vcaSpread = rmsSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "MG->VCA rms spread %.3f", vcaSpread);
        audit("12 lfo dest VCA", vcaSpread > 0.01, detail);

        // Level 0 = no MG.
        mgSetup(2); setParam(p, "lfoLevel", 0.0f);
        double noMg = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "MG level 0 pitch spread %.1f Hz", noMg);
        audit("11 lfo level", vcoSpread > noMg + 8.0, detail);

        // Delay: long delay keeps early pitch steady.
        mgSetup(2); setParam(p, "lfoDelay", 0.9f);
        double delayed = pitchSpread(renderNote(p, 69, 0.7), 0.05, 0.6);
        std::snprintf(detail, sizeof(detail),
                      "MG delay early pitch spread %.1f Hz", delayed);
        audit("10 lfo delay", delayed < vcoSpread * 0.6, detail);

        // Frequency: fast MG spreads brightness more per segment
        // (VCF dest, segment spread differs from slow).
        mgSetup(1); setParam(p, "cutoff", 0.35f);
        setParam(p, "vcfEnv", 1.0f); setParam(p, "vcfSustain", 0.0f);
        setParam(p, "vcfDecay", 0.05f);
        setParam(p, "lfoFreq", 0.05f);
        double slowBr = brightnessVar(renderNote(p, 69, 1.2), 0.2, 1.1);
        mgSetup(1); setParam(p, "cutoff", 0.35f);
        setParam(p, "vcfEnv", 1.0f); setParam(p, "vcfSustain", 0.0f);
        setParam(p, "vcfDecay", 0.05f);
        setParam(p, "lfoFreq", 0.85f);
        double fastBr = brightnessVar(renderNote(p, 69, 1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "MG freq slow br var %.4f fast %.4f",
                      slowBr, fastBr);
        audit("9 lfo freq", std::abs(fastBr - slowBr) > 0.002, detail);

        // Mod wheel scales MG amount (contcontroller[1]).
        mgSetup(2);
        auto mw0 = render(p, 1.2,
                          {{0, juce::MidiMessage::controllerEvent(1, 1, 0)},
                           {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double mwSpread0 = pitchSpread(mw0, 0.2, 1.1);
        mgSetup(2);
        auto mw1 = render(p, 1.2,
                          {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
                           {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double mwSpread1 = pitchSpread(mw1, 0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "mod wheel 0 spread %.1f 127 spread %.1f",
                      mwSpread0, mwSpread1);
        audit("mod wheel MG amount", mwSpread1 > mwSpread0 + 8.0, detail);
    }

    // ---- filter / envelopes / gain ---------------------------------
    {
        setupClean(p); setParam(p, "cutoff", 0.05f);
        double dark = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p);
        double bright = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "cutoff low br %.3f open br %.3f", dark, bright);
        audit("13 cutoff", bright > dark * 1.5, detail);

        setupClean(p); setParam(p, "cutoff", 0.3f);
        setParam(p, "resonance", 0.9f);
        double resBr = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setParam(p, "cutoff", 0.3f);
        double noResBr = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "resonance br %.3f vs %.3f", resBr, noResBr);
        audit("14 resonance", std::abs(resBr - noResBr) > 0.02, detail);

        PolysixProcessor ep;
        setupClean(ep); setParam(ep, "cutoff", 0.1f);
        setParam(ep, "vcfEnv", 1.0f); setParam(ep, "vcfDecay", 0.3f);
        setParam(ep, "vcfSustain", 0.0f);
        auto ex = renderNote(ep, 69, 0.8);
        double earlyBr = brightness(ex, 0.0, 0.12);
        double lateBr = brightness(ex, 0.5, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "vcf env early br %.3f late br %.3f", earlyBr, lateBr);
        audit("15 vcf env amount", earlyBr > lateBr * 1.3, detail);

        // Type-4 coff: kbd*cutoff*4*cfreq/sr vs cutoff^2*20000/sr;
        // tracking brightens only above cfreq = cutoff*5000 Hz.
        setupClean(p); setParam(p, "cutoff", 0.15f);
        setParam(p, "vcfKbd", 1.0f);
        auto kx = renderNote(p, 84, 0.5);
        double kbdHi = goertzel(kx, 3138.0, 0.2, 0.45)
                       / std::max(1e-6, goertzel(kx, 1046.0, 0.2, 0.45));
        setupClean(p); setParam(p, "cutoff", 0.15f);
        auto nkx = renderNote(p, 84, 0.5);
        double noKbdHi = goertzel(nkx, 3138.0, 0.2, 0.45)
                         / std::max(1e-6, goertzel(nkx, 1046.0, 0.2, 0.45));
        std::snprintf(detail, sizeof(detail),
                      "kbd track H3/H1 %.3f vs %.3f", kbdHi, noKbdHi);
        audit("16 vcf keyboard", kbdHi > noKbdHi * 1.15, detail);

        // Filter env ADSR each stage (brightness trajectory).
        // Fresh processor: Bristol envelopes retrigger from the
        // previous cgain, so attack tests need a cold voice.
        {
            PolysixProcessor fp;
            setupClean(fp);
            setParam(fp, "cutoff", 0.1f);
            setParam(fp, "vcfEnv", 1.0f);
            setParam(fp, "vcfAttack", 0.2f);
            setParam(fp, "vcfSustain", 1.0f);
            auto fa = renderNote(fp, 69, 0.8);
            double faEarly = brightness(fa, 0.0, 0.05);
            double faLate = brightness(fa, 0.55, 0.75);
            std::snprintf(detail, sizeof(detail),
                          "filt attack early br %.3f late %.3f",
                          faEarly, faLate);
            audit("20 filt env attack", faLate > faEarly * 1.2, detail);
        }
        auto filtEnvSetup = [&]() {
            setupClean(p);
            setParam(p, "cutoff", 0.1f);
            setParam(p, "vcfEnv", 1.0f);
        };

        PolysixProcessor fdp;
        setupClean(fdp); setParam(fdp, "cutoff", 0.1f);
        setParam(fdp, "vcfEnv", 1.0f);
        setParam(fdp, "vcfDecay", 0.3f);
        setParam(fdp, "vcfSustain", 0.0f);
        auto fd = renderNote(fdp, 69, 0.8);
        double fdEarly = brightness(fd, 0.0, 0.08);
        double fdLate = brightness(fd, 0.4, 0.7);
        std::snprintf(detail, sizeof(detail),
                      "filt decay early br %.3f late %.3f", fdEarly, fdLate);
        audit("21 filt env decay", fdEarly > fdLate * 1.2, detail);

        filtEnvSetup(); setParam(p, "vcfDecay", 0.05f);
        setParam(p, "vcfSustain", 1.0f);
        double fsLate = brightness(renderNote(p, 69, 0.8), 0.4, 0.7);
        std::snprintf(detail, sizeof(detail),
                      "filt sustain late br %.3f (decay-to-0 %.3f)",
                      fsLate, fdLate);
        audit("22 filt env sustain", fsLate > fdLate * 1.2, detail);

        filtEnvSetup(); setParam(p, "vcfSustain", 1.0f);
        setParam(p, "vcfRelease", 0.9f);
        auto fr = render(p, 1.4,
                         {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                          {(int) (0.4 * kSr),
                           juce::MidiMessage::noteOff(1, 69)}});
        // Amp release is short (0.1): sound dies, so measure
        // brightness just after note-off vs sustain-0 release.
        filtEnvSetup(); setParam(p, "vcfSustain", 1.0f);
        setParam(p, "vcfRelease", 0.0f);
        setParam(p, "vcaRelease", 0.9f);
        auto fr0 = render(p, 1.4,
                          {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                           {(int) (0.4 * kSr),
                            juce::MidiMessage::noteOff(1, 69)}});
        filtEnvSetup(); setParam(p, "vcfSustain", 1.0f);
        setParam(p, "vcfRelease", 0.9f);
        setParam(p, "vcaRelease", 0.9f);
        auto fr1 = render(p, 1.4,
                          {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                           {(int) (0.4 * kSr),
                            juce::MidiMessage::noteOff(1, 69)}});
        double frBr0 = brightness(fr0, 0.7, 1.1);
        double frBr1 = brightness(fr1, 0.7, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "filt release br long %.3f short %.3f",
                      frBr1, frBr0);
        audit("23 filt env release", frBr1 > frBr0 * 1.15, detail);

        // Amp env ADSR (fresh processor, cold envelope).
        PolysixProcessor ap;
        setupClean(ap); setParam(ap, "vcaAttack", 0.25f);
        auto aa = renderNote(ap, 69, 0.8);
        double aaEarly = rms(aa, 0.0, 0.08);
        double aaLate = rms(aa, 0.55, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "amp attack early rms %.3f late %.3f",
                      aaEarly, aaLate);
        audit("24 amp env attack", aaLate > aaEarly * 1.5, detail);

        PolysixProcessor dp;
        setupClean(dp); setParam(dp, "vcaDecay", 0.3f);
        setParam(dp, "vcaSustain", 0.0f);
        auto ad = renderNote(dp, 69, 0.8);
        double adEarly = rms(ad, 0.0, 0.08);
        double adLate = rms(ad, 0.4, 0.7);
        std::snprintf(detail, sizeof(detail),
                      "amp decay early rms %.3f late %.3f", adEarly, adLate);
        audit("25 amp env decay", adEarly > adLate * 2.0, detail);

        setupClean(p); setParam(p, "vcaDecay", 0.05f);
        setParam(p, "vcaSustain", 1.0f);
        double asLate = rms(renderNote(p, 69, 0.8), 0.4, 0.7);
        std::snprintf(detail, sizeof(detail),
                      "amp sustain late rms %.3f (decay-to-0 %.3f)",
                      asLate, adLate);
        audit("26 amp env sustain", asLate > adLate * 2.0, detail);

        setupClean(p); setParam(p, "vcaRelease", 0.9f);
        auto ar = render(p, 1.4,
                         {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                          {(int) (0.4 * kSr),
                           juce::MidiMessage::noteOff(1, 69)}});
        double arLate = rms(ar, 0.7, 1.1);
        setupClean(p); setParam(p, "vcaRelease", 0.0f);
        auto ar0 = render(p, 1.4,
                          {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                           {(int) (0.4 * kSr),
                            juce::MidiMessage::noteOff(1, 69)}});
        double ar0Late = rms(ar0, 0.7, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "amp release late rms long %.3f short %.3f",
                      arLate, ar0Late);
        audit("27 amp env release", arLate > ar0Late * 2.0
                             && arLate > 0.005, detail);

        // Amp Env/Gate: gate sustains at full despite env sustain 0.
        setupClean(p); setParam(p, "vcaSustain", 0.0f);
        setParam(p, "vcaDecay", 0.05f); setParam(p, "ampGate", 1.0f);
        double gateLate = rms(renderNote(p, 69, 0.8), 0.4, 0.7);
        std::snprintf(detail, sizeof(detail),
                      "amp gate late rms %.3f (env %.3f)",
                      gateLate, adLate);
        audit("28 amp env/gate", gateLate > adLate * 2.0, detail);

        setupClean(p); setParam(p, "ampGain", 0.25f);
        double gainLow = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p);
        double gainFull = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "amp gain .25 rms %.3f full %.3f",
                      gainLow, gainFull);
        audit("29 amp gain", gainFull > gainLow * 2.0, detail);

        setupClean(p); setParam(p, "masterVolume", 0.25f);
        double volLow = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "master vol .25 rms %.3f full %.3f",
                      volLow, gainFull);
        audit("0 master volume", gainFull > volLow * 2.0, detail);
    }

    // ---- chorus / glide / tuning / bend ----------------------------
    {
        auto chorusRender = [&](int mode, float depth, int ch) {
            // Fresh processor each time: dimensionD history/cg
            // state carries over in Bristol too.
            PolysixProcessor cp;
            setupClean(cp);
            setRawInt(cp, "chorusMode", mode, 3);
            setParam(cp, "chorusDepth", depth);
            return renderStereo(cp, 1.2,
                                {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}},
                                ch);
        };
        auto dryL = chorusRender(1, 0.0f, 0);
        auto dryR = chorusRender(1, 0.0f, 1);
        double dryDiff = 0.0;
        for (size_t i = 0; i < dryL.size(); ++i)
            dryDiff = std::max(dryDiff,
                               (double) std::abs(dryL[i] - dryR[i]));
        auto wetL = chorusRender(1, 0.8f, 0);
        auto wetR = chorusRender(1, 0.8f, 1);
        double wetDiff = 0.0, wetRms = rms(wetL, 0.3, 1.1);
        for (size_t i = (size_t) (0.3 * kSr); i < wetL.size(); ++i)
            wetDiff = std::max(wetDiff,
                               (double) std::abs(wetL[i] - wetR[i]));
        std::snprintf(detail, sizeof(detail),
                      "chorus depth0 L-R max %.4f depth.8 %.3f rms %.3f",
                      dryDiff, wetDiff, wetRms);
        audit("31 chorus depth stereo", dryDiff < 0.001
                             && wetDiff > 0.01 && wetRms > 0.01, detail);

        auto mode0L = chorusRender(0, 0.8f, 0);
        auto mode3L = chorusRender(3, 0.8f, 0);
        double modeDiff = 0.0;
        for (size_t i = (size_t) (0.3 * kSr); i < mode0L.size(); ++i)
            modeDiff = std::max(modeDiff,
                                (double) std::abs(mode0L[i] - mode3L[i]));
        std::snprintf(detail, sizeof(detail),
                      "chorus mode0 vs mode3 max diff %.3f", modeDiff);
        audit("30 chorus mode", modeDiff > 0.005, detail);

        // Glide: second note slides from first.
        setupClean(p); setParam(p, "glide", 0.35f);
        auto gx = render(p, 1.6,
                         {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                          {(int) (0.5 * kSr),
                           juce::MidiMessage::noteOff(1, 60)},
                          {(int) (0.5 * kSr),
                           juce::MidiMessage::noteOn(1, 72, 0.9f)}});
        double glideEarly = measurePitch(gx, 0.52, 0.68);
        double glideLate = measurePitch(gx, 1.25, 1.55);
        std::snprintf(detail, sizeof(detail),
                      "glide early pitch %.1f late %.1f (523 target)",
                      glideEarly, glideLate);
        audit("32 glide", glideEarly > 0.0 && glideEarly < 500.0
                             && std::abs(glideLate - 523.25) < 25.0,
              detail);

        setupClean(p); setParam(p, "masterTuning", 1.0f);
        double sharp = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setParam(p, "masterTuning", 0.0f);
        double flat = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "master tuning max %.1f Hz min %.1f Hz",
                      sharp, flat);
        audit("1 master tuning", sharp > 455.0 && sharp < 475.0
                             && flat > 405.0 && flat < 425.0, detail);

        setupClean(p); setParam(p, "bendDepth", 1.0f);
        auto bx = render(p, 0.6,
                         {{0, juce::MidiMessage::pitchWheel(1, 16383)},
                          {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double bent = measurePitch(bx, 0.2, 0.55);
        setupClean(p); setParam(p, "bendDepth", 0.0f);
        auto bx0 = render(p, 0.6,
                          {{0, juce::MidiMessage::pitchWheel(1, 16383)},
                           {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double unbent = measurePitch(bx0, 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "bend depth1 pitch %.1f depth0 %.1f",
                      bent, unbent);
        audit("2 bend depth", bent > 480.0
                             && std::abs(unbent - 440.0) < 8.0, detail);
    }

    // ---- hold / pedal / panic / CC120 / CC123 ----------------------
    {
        setupClean(p); setParam(p, "hold", 1.0f);
        auto hx = render(p, 1.4,
                         {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                          {(int) (0.4 * kSr),
                           juce::MidiMessage::noteOff(1, 69)}});
        double holdLate = rms(hx, 0.8, 1.3);
        setParam(p, "hold", 0.0f);
        double holdOff = rms(render(p, 1.0, {}), 0.5, 0.9);
        std::snprintf(detail, sizeof(detail),
                      "hold late rms %.3f after hold off %.3f",
                      holdLate, holdOff);
        audit("17 hold", holdLate > 0.02 && holdOff < holdLate * 0.4,
              detail);

        setupClean(p);
        auto px = render(p, 1.8,
                         {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
                          {0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                          {(int) (0.4 * kSr),
                           juce::MidiMessage::noteOff(1, 69)},
                          {(int) (1.0 * kSr),
                           juce::MidiMessage::controllerEvent(1, 64, 0)}});
        double pedalLate = rms(px, 0.6, 0.95);
        double pedalOff = rms(px, 1.4, 1.75);
        std::snprintf(detail, sizeof(detail),
                      "pedal held rms %.3f after pedal up %.3f",
                      pedalLate, pedalOff);
        audit("sustain pedal", pedalLate > 0.02
                             && pedalOff < pedalLate * 0.4, detail);

        setupClean(p);
        auto cx123 = render(p, 1.2,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.4 * kSr),
                              juce::MidiMessage::controllerEvent(1, 123, 0)}});
        double cc123Late = rms(cx123, 0.8, 1.15);
        std::snprintf(detail, sizeof(detail),
                      "CC123 late rms %.3f", cc123Late);
        audit("CC123 all notes off", cc123Late < 0.005, detail);

        setupClean(p); setParam(p, "vcaRelease", 0.9f);
        auto cx120 = render(p, 1.2,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.4 * kSr),
                              juce::MidiMessage::controllerEvent(1, 120, 0)}});
        double cc120Late = rms(cx120, 0.5, 1.15);
        std::snprintf(detail, sizeof(detail),
                      "CC120 late rms %.3f", cc120Late);
        audit("CC120 all sound off", cc120Late < 0.005, detail);

        setupClean(p); setParam(p, "vcaRelease", 0.9f);
        renderNote(p, 69, 0.4);
        p.requestPanic();
        double panicLate = rms(render(p, 0.8, {}), 0.1, 0.7);
        std::snprintf(detail, sizeof(detail),
                      "panic late rms %.3f", panicLate);
        audit("panic (editor close)", panicLate < 0.005, detail);
    }

    // ---- Brighton panel ---------------------------------------------
    {
        PolysixProcessor bp;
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

            // Mouse-probe every panel device 0..32.
            // {relx, rely, relw, relh, type} from brightonPoly6.c
            // locations table (type 0 knob, 2 button/threeway).
            static const float devs[33][5] = {
    {25,200,140,140,0},{74,200,140,140,0},{74,465,140,140,0},
    {123,200,140,140,0},{164,200,140,140,0},{205,200,140,140,0},
    {246,200,140,140,0},{282,210,10,180,2},{123,465,140,140,0},
    {164,465,140,140,0},{205,465,140,140,0},{246,465,140,140,0},
    {282,485,10,180,2},{328,200,140,140,0},{369,200,140,140,0},
    {410,200,140,140,0},{451,200,140,140,0},{377,465,12,140,2},
    {418,465,12,140,2},{459,465,12,140,2},{500,200,140,140,0},
    {541,200,140,140,0},{582,200,140,140,0},{623,200,140,140,0},
    {500,465,140,140,0},{541,465,140,140,0},{582,465,140,140,0},
    {623,465,140,140,0},{672,220,10,120,2},{713,200,140,140,0},
    {672,465,140,140,0},{713,465,140,140,0},{25,465,140,140,0},
            };
            static const char* ids[33] = {
                "masterVolume","masterTuning","bendDepth","transpose",
                "wave","pwm","oscTuning","subwave","noise","lfoFreq",
                "lfoDelay","lfoLevel","lfoDest","cutoff","resonance",
                "vcfEnv","vcfKbd","hold","modeMono","modePoly",
                "vcfAttack","vcfDecay","vcfSustain","vcfRelease",
                "vcaAttack","vcaDecay","vcaSustain","vcaRelease",
                "ampGate","ampGain","chorusMode","chorusDepth","glide"};
            auto stepMax = [](int i) -> int {
                switch (i) {
                    case 3: case 4: case 30: return 3;
                    default: return 0;
                }
            };
            int probeOk = 0;
            for (int i = 0; i < 33; ++i)
            {
                const bool isKnob = devs[i][4] < 1.5f;
                bool ok = false;
                float before = 0.0f, after = 0.0f;
                if (i == 17 || i == 18 || i == 19)
                {
                    // Radio set Hold/Mono/Poly: select another
                    // first, then click this one.
                    const int other = (i == 19) ? 18 : 19;
                    clickDev(devs[other][0], devs[other][1],
                             devs[other][2], devs[other][3]);
                    setParam(bp, ids[i], 0.0f);
                    before = raw(bp, ids[i]);
                    clickDev(devs[i][0], devs[i][1], devs[i][2],
                             devs[i][3]);
                    after = raw(bp, ids[i]);
                    ok = after > 0.5f;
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
            std::snprintf(detail, sizeof(detail), "probes %d/33", probeOk);
            audit("brighton mouse probes all", probeOk == 33, detail);

            // Memory buttons: save dev33 (754,465), bank dev34..41
            // (777+23k,200), location dev42..49 (777+23k,465),
            // load dev50 (754,200), MIDI dev51/52 (970,200/465).
            auto clickBank = [&](int b) { // 1..8
                clickDev(777.0f + 23.0f * (b - 1), 200, 12, 140);
            };
            auto clickLoc = [&](int l) { // 1..8
                clickDev(777.0f + 23.0f * (l - 1), 465, 12, 140);
            };
            auto clickSave = [&]() { clickDev(754, 465, 12, 140); };
            auto clickLoad = [&]() { clickDev(754, 200, 12, 140); };

            clickBank(1); clickLoc(1); clickLoad(); // factory 11
            std::snprintf(detail, sizeof(detail),
                          "slot11 cutoff %.3f (0.476) reso %.3f (0.433) "
                          "wave %.0f poly %.0f",
                          raw(bp, "cutoff"), raw(bp, "resonance"),
                          raw(bp, "wave"), raw(bp, "modePoly"));
            audit("memory load factory 11",
                  std::abs(raw(bp, "cutoff") - 0.4759f) < 0.02f
                      && std::abs(raw(bp, "resonance") - 0.4332f) < 0.02f
                      && (int) raw(bp, "wave") == 2
                      && raw(bp, "modePoly") > 0.5f,
                  detail);

            clickBank(1); clickLoc(2); clickLoad(); // factory 12
            std::snprintf(detail, sizeof(detail),
                          "slot12 cutoff %.4f (0.0004) wave %.0f (1)",
                          raw(bp, "cutoff"), raw(bp, "wave"));
            audit("memory load factory 12",
                  std::abs(raw(bp, "cutoff") - 0.0004f) < 0.02f
                      && (int) raw(bp, "wave") == 1,
                  detail);

            clickBank(2); clickLoc(2); clickLoad(); // factory 22: mono
            std::snprintf(detail, sizeof(detail),
                          "slot22 mono %.0f poly %.0f cutoff %.3f",
                          raw(bp, "modeMono"), raw(bp, "modePoly"),
                          raw(bp, "cutoff"));
            audit("memory load factory 22 mono",
                  raw(bp, "modeMono") > 0.5f
                      && std::abs(raw(bp, "cutoff") - 0.3318f) < 0.02f,
                  detail);

            // Save / recall user slot 33 (bank 3, loc 3).
            clickBank(3); clickLoc(3);
            bp.syncingToGui = true;
            bjSetDevice(g_win, 13, 0.33f);
            bp.syncingToGui = false;
            setParam(bp, "cutoff", 0.33f);
            clickSave();
            bp.syncingToGui = true;
            bjSetDevice(g_win, 13, 0.9f);
            bp.syncingToGui = false;
            setParam(bp, "cutoff", 0.9f);
            clickLoad();
            std::snprintf(detail, sizeof(detail),
                          "saved cutoff recall %.3f (0.33)",
                          raw(bp, "cutoff"));
            audit("memory save/recall",
                  std::abs(raw(bp, "cutoff") - 0.33f) < 0.02f, detail);

            // Empty slot 88 is factory (poly88, seeded as-is);
            // slot 77 empty = FRE: params unchanged.
            const float beforeEmpty = raw(bp, "cutoff");
            clickBank(7); clickLoc(7); clickLoad();
            std::snprintf(detail, sizeof(detail),
                          "empty 77 cutoff %.3f -> %.3f",
                          beforeEmpty, raw(bp, "cutoff"));
            audit("memory empty FRE",
                  std::abs(raw(bp, "cutoff") - beforeEmpty) < 0.001f,
                  detail);

            // Factory slot 88 loads (56-float file, first 33).
            clickBank(8); clickLoc(8); clickLoad();
            std::snprintf(detail, sizeof(detail),
                          "slot88 masterVolume %.3f (2.0 in file, "
                          "clamped) transpose %.0f",
                          raw(bp, "masterVolume"), raw(bp, "transpose"));
            audit("memory load factory 88 as-is",
                  raw(bp, "masterVolume") > 0.9f, detail);
            clickBank(1); clickLoc(1); clickLoad(); // back to 11

            // Persistence: state roundtrip keeps params + slots.
            juce::MemoryBlock state;
            bp.getStateInformation(state);
            PolysixProcessor bp2;
            bp2.setStateInformation(state.getData(), (int) state.getSize());
            std::vector<float> slots((size_t) BJ_MEMORY_SLOTS
                                     * BJ_MEMORY_ACTIVE);
            std::vector<unsigned char> occupied((size_t) BJ_MEMORY_SLOTS);
            bjMemoryExport(slots.data(), occupied.data());
            const float saved33 = slots[(size_t) 33 * BJ_MEMORY_ACTIVE + 13];
            int factoryCount = 0;
            const int factorySlots[] = {0,11,12,13,14,21,22,23,24,25,
                                        26,27,28,88};
            for (int s : factorySlots)
                if (occupied[(size_t) s]) ++factoryCount;
            std::snprintf(detail, sizeof(detail),
                          "state cutoff %.3f slot33 saved %.3f "
                          "factory occupied %d/14 empty77 %d",
                          raw(bp2, "cutoff"), saved33, factoryCount,
                          (int) occupied[77]);
            audit("state persistence",
                  std::abs(raw(bp2, "cutoff") - raw(bp, "cutoff")) < 0.001f
                      && std::abs(saved33 - 0.33f) < 0.02f
                      && factoryCount == 14 && occupied[77] == 0,
                  detail);

            // MIDI channel buttons: inert, no crash.
            clickDev(970, 200, 12, 140);
            clickDev(970, 465, 12, 140);
            audit("51/52 MIDI buttons", true, "clicked, host channel covers");

            // Panel keyboard (105,550,908,435 -> x>=84,y>=132 px;
            // transpose 36 from poly6Configure).
            setupClean(bp);
            clickXY(400, 190);
            auto keyX = render(bp, 0.6, {});
            double keyLvl = rms(keyX, 0.15, 0.55);
            double keyPitch = measurePitch(keyX, 0.15, 0.55);
            clickXY(400, 190); // toggle off
            double keyOff = rms(render(bp, 0.8, {}), 0.45, 0.75);
            std::snprintf(detail, sizeof(detail),
                          "panel key rms %.3f pitch %.1f after release %.3f",
                          keyLvl, keyPitch, keyOff);
            audit("panel keyboard momentary",
                  keyLvl > 0.01 && keyOff < keyLvl * 0.4, detail);

            // Mods wheels: bend (relx 290) and mod (relx 655).
            setupClean(bp);
            setParam(bp, "bendDepth", 1.0f);
            dragWheel(290, true);
            double bendPitch = measurePitch(renderNote(bp, 69, 0.6),
                                            0.2, 0.55);
            releaseWheel(290, true);
            std::snprintf(detail, sizeof(detail),
                          "bend wheel pitch %.1f Hz (440 unbent)",
                          bendPitch);
            audit("mods bend wheel", bendPitch > 455.0, detail);

            setupClean(bp);
            setRawInt(bp, "lfoDest", 2, 2);
            setParam(bp, "lfoLevel", 1.0f);
            setParam(bp, "lfoFreq", 0.45f);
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
