// jupiter_audit_test.cpp — Bristol - Roland Jupiter-8 audit.
// Every Brighton panel device: dispatch (real Brighton mouse
// probe) -> APVTS parameter -> measured DSP effect. Bristol
// originals (brightonJupiter.c / bristoljupiter.c /
// memory/jupiter8/*.mem) are ground truth. Run from the synth
// folder so bitmaps/ is found:
//   ./BristolRolandJupiter8Tests [bitmapRoot]
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/BrightonBridge.h"
#include "device_coords.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include <memory>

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
static void setParam(JupiterProcessor& p, const char* id, float norm)
{
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, norm));
}
static void setRaw(JupiterProcessor& p, const char* id, float rawV)
{
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(param->convertTo0to1(rawV));
}
static float raw(JupiterProcessor& p, const char* id)
{
    return p.apvts.getRawParameterValue(id)->load();
}
static std::vector<float> render(JupiterProcessor& p, double seconds,
                                 std::vector<Event> events,
                                 std::vector<float>* rightOut = nullptr)
{
    const int total = (int) (seconds * kSr);
    std::vector<float> left;
    left.reserve((size_t) total);
    if (rightOut) rightOut->clear();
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
        if (rightOut)
            rightOut->insert(rightOut->end(), buf.getReadPointer(1),
                             buf.getReadPointer(1) + n);
        pos += n;
    }
    return left;
}
static std::vector<float> renderNote(JupiterProcessor& p, int note,
                                     double seconds, int ch = 1)
{
    return render(p, seconds,
                  {{0, juce::MidiMessage::controllerEvent(ch, 123, 0)},
                   {0, juce::MidiMessage::noteOn(ch, note, 0.9f)}});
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
static double ampSpread(const std::vector<float>& x, double a, double b)
{
    double lo = 1e9, hi = 0.0;
    for (int s = 0; s < 16; ++s)
    {
        double t0 = a + (b - a) * s / 16.0;
        double t1 = a + (b - a) * (s + 1) / 16.0;
        double r = rms(x, t0, t1);
        lo = std::min(lo, r);
        hi = std::max(hi, r);
    }
    return hi - lo;
}
static double diffRms(const std::vector<float>& a,
                      const std::vector<float>& b, double t0, double t1)
{
    const size_t i0 = (size_t) (t0 * kSr), i1 = (size_t) (t1 * kSr);
    double acc = 0.0; size_t n = 0;
    for (size_t i = i0; i < i1 && i < a.size() && i < b.size(); ++i)
    { const double d = a[i] - b[i]; acc += d * d; ++n; }
    return n ? std::sqrt(acc / (double) n) : 0.0;
}
static double noteFreq(int note)
{
    return 440.0 * std::pow(2.0, (note - 69) / 12.0);
}

// Clean baseline: All mode (lower only), osc1 ramp 8' only,
// filter open, sustain 1, mods off, transpose centred via
// dispatch state reset in setupCleanGlobals.
static void setupClean(JupiterProcessor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    for (int layer = 0; layer < 2; ++layer)
    {
        const std::string pre = layer == 0 ? "a_" : "b_";
        auto S = [&](const char* id, float v) {
            setParam(p, (pre + id).c_str(), v);
        };
        auto R = [&](const char* id, float v) {
            setRaw(p, (pre + id).c_str(), v);
        };
        S("lfoRate", 0.5f); S("lfoDelay", 0.0f); R("lfoWave", 0);
        S("modLfoLvl", 0.0f); S("modEnvLvl", 0.0f); R("modOscSel", 1);
        S("pwmLvl", 0.0f); R("pwmSrc", 1); S("xmodLvl", 0.0f);
        const char* off[] = {
            "osc1_2", "osc1_4", "osc1_16", "osc1Tri", "osc1Pulse",
            "osc1Square", "osc2Sub", "osc2_2", "osc2_4", "osc2_8",
            "osc2_16", "osc2Tri", "osc2Ramp", "osc2Pulse", "noise",
            "vcfEnvSel", "envInv", "xmodEnv"};
        for (auto* id : off) S(id, 0.0f);
        S("osc1_8", 1.0f); S("osc1Ramp", 1.0f);
        R("sync", 1);
        S("osc2Tune", 0.5f); S("mix", 0.0f); S("hpf", 0.0f);
        S("cutoff", 1.0f); S("resonance", 0.0f); R("vcfMode", 0);
        S("vcfEnvLvl", 0.0f); S("vcfLfo", 0.0f); S("vcfKbd", 0.0f);
        S("vcaEnv", 1.0f); S("vcaLfo", 0.0f);
        S("adsr1A", 0.0f); S("adsr1D", 0.1f);
        S("adsr1S", 1.0f); S("adsr1R", 0.1f); S("adsr1Kbd", 0.0f);
        S("adsr2A", 0.0f); S("adsr2D", 0.1f);
        S("adsr2S", 1.0f); S("adsr2R", 0.1f); S("adsr2Kbd", 0.0f);
        S("pw", 0.5f); S("layerPan", 0.5f);
        R("arpRange", 0); R("arpDir", -1); R("polyMode", 2);
    }
    setRaw(p, "keyMode", 2); // All
    setRaw(p, "splitPoint", 60);
    setParam(p, "volume", 0.9f);
    setParam(p, "balance", 0.5f);
    setParam(p, "masterTune", 0.5f);
    setParam(p, "bendSlider", 0.5f);
    setParam(p, "holdLower", 0.0f);
    setParam(p, "holdUpper", 0.0f);
    setParam(p, "arpRate", 0.9f);
    // Runtime state via dispatch: transpose 0 both, glide 0,
    // layer gains, poly1, mod enables off, depths 0, arp/seq/
    // chord off, base channel 0.
    for (int layer = 0; layer < 2; ++layer)
    {
        const int sid = layer == 0 ? BJ_SID_A : BJ_SID_B;
        p.handleBrightonMsg(127, 0, 0xb18, sid);      // transpose 0
        p.handleBrightonMsg(126, 0, 0, sid);          // glide 0
        p.handleBrightonMsg(126, 3, 7372, sid);       // gain 0.45
        p.handleBrightonMsg(126, 2, 1, sid);          // full voices
        p.handleBrightonMsg(126, 7, 0, sid);          // unison off
        p.handleBrightonMsg(64, 6, 0, sid);           // poly2 off
        p.handleBrightonMsg(126, 40, 0, sid);         // mod enable off
        p.handleBrightonMsg(64, 0, 0, sid);           // arp off
        p.handleBrightonMsg(64, 32, 0, sid);          // seq off
        p.handleBrightonMsg(64, 16, 0, sid);          // chord off
    }
    for (int oper : {23, 24, 25, 26, 27})
        p.handleBrightonMsg(126, oper, 0, BJ_SID_A);
    p.handleBrightonMsg(127, 0, 0x700, BJ_SID_A);     // channel 0
    render(p, 0.3, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 64, 0)},
                    {0, juce::MidiMessage::pitchWheel(1, 8192)}});
}

// Brighton panel probe -------------------------------------------------
static void* g_win = nullptr;
static bool g_logDispatch = false;
static JupiterProcessor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value, int chan)
{
    if (g_proc)
        if (g_logDispatch)
            std::printf("  dispatch c=%d o=%d v=%d chan=%d\n",
                        controller, oper, value, chan);
        g_proc->handleBrightonMsg(controller, oper, value, chan);
}
static void clickXY(int x, int y)
{
    bjMouse(g_win, 0, x, y, 1);
    bjMouse(g_win, 1, x, y, 1);
    bjPump(g_win);
}
static void clickDev(int dev) { clickXY(kDevXY[dev].x, kDevXY[dev].y); }
static void dragSlider(int dev, bool up)
{
    const int cx = kDevXY[dev].x, cy = kDevXY[dev].y;
    bjMouse(g_win, 0, cx, cy, 1);
    for (int i = 1; i <= 10; ++i)
        bjMouse(g_win, 2, cx, cy + (up ? -1 : 1) * i * 4, 1);
    bjMouse(g_win, 1, cx, cy + (up ? -40 : 40), 1);
    bjPump(g_win);
}
static void dragModsSlider(int idx, bool up)
{
    const int cx = kModsXY[idx].x, cy = kModsXY[idx].y;
    bjMouse(g_win, 0, cx, cy, 1);
    for (int i = 1; i <= 10; ++i)
        bjMouse(g_win, 2, cx, cy + (up ? -1 : 1) * i * 3, 1);
    bjMouse(g_win, 1, cx, cy + (up ? -30 : 30), 1);
    bjPump(g_win);
}
static void dragKnobXY(int cx, int cy, bool up)
{
    bjMouse(g_win, 0, cx, cy, 1);
    for (int i = 1; i <= 10; ++i)
        bjMouse(g_win, 2, cx + (up ? i * 8 : -i * 8),
                cy + (up ? -1 : 1) * i * 2, 1);
    bjMouse(g_win, 1, cx + (up ? 80 : -80), cy + (up ? -20 : 20), 1);
    bjPump(g_win);
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRoot = argc > 1 ? argv[1] : ".";
    char detail[512];
    auto noteOn = [](int n, float v = 0.9f, int ch = 1) {
        return juce::MidiMessage::noteOn(ch, n, v);
    };
    auto noteOff = [](int n, int ch = 1) {
        return juce::MidiMessage::noteOff(ch, n);
    };

    // ---- defaults: slot 11 lower + slot 12 upper, Dual/Poly1 ----
    {
        auto pPtr = std::make_unique<JupiterProcessor>();
        JupiterProcessor& p = *pPtr;
        const bool ok =
            std::abs(raw(p, "a_cutoff") - 0.3889f) < 0.01f
            && std::abs(raw(p, "b_cutoff") - 0.2037f) < 0.01f
            && std::abs(raw(p, "a_lfoRate") - 0.6481f) < 0.01f
            && std::abs(raw(p, "b_lfoRate") - 0.0556f) < 0.01f
            && raw(p, "a_osc1_2") > 0.5f && raw(p, "b_osc1_16") > 0.5f
            && raw(p, "a_pwmSrc") == 2.0f
            && std::abs(raw(p, "keyMode")) < 0.5f
            && raw(p, "a_polyMode") == 2.0f
            && raw(p, "a_arpDir") == -1.0f
            && raw(p, "a_arpRange") == 2.0f
            && raw(p, "b_arpRange") == 3.0f
            && raw(p, "modEnLower") > 0.5f
            && raw(p, "modEnUpper") < 0.5f
            && std::abs(raw(p, "volume") - 0.9f) < 0.01f
            && std::abs(raw(p, "balance") - 0.5f) < 0.01f
            && std::abs(raw(p, "bendVcoDepth") - 0.35f) < 0.01f
            && raw(p, "transposeUpper") == 2.0f;
        std::snprintf(detail, sizeof(detail),
                      "aCut %.3f bCut %.3f aLfo %.3f bLfo %.3f keyMode %.0f "
                      "poly %.0f arpDir %.0f ranges %.0f/%.0f vol %.2f ok %d",
                      raw(p, "a_cutoff"), raw(p, "b_cutoff"),
                      raw(p, "a_lfoRate"), raw(p, "b_lfoRate"),
                      raw(p, "keyMode"), raw(p, "a_polyMode"),
                      raw(p, "a_arpDir"), raw(p, "a_arpRange"),
                      raw(p, "b_arpRange"), raw(p, "volume"), (int) ok);
        audit("defaults slot11/12", ok, detail);
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
        auto x = renderNote(p, 60, 1.0);
        const double level = rms(x, 0.3, 0.9);
        std::snprintf(detail, sizeof(detail),
                      "dual default rms %.3f peak-ish pitch %.1f",
                      level, measurePitch(x, 0.3, 0.9));
        audit("defaults sound (dual)", level > 0.005, detail);
        auto idle = render(p, 0.5,
                           {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
        std::snprintf(detail, sizeof(detail), "idle rms %.6f",
                      rms(idle, 0.1, 0.5));
        audit("idle silence", rms(idle, 0.1, 0.5) < 1e-4, detail);
    }

    // ---- DSP clean baseline ----
    {
        auto pPtr = std::make_unique<JupiterProcessor>();
        JupiterProcessor& p = *pPtr;
        setupClean(p);
        auto x = renderNote(p, 69, 1.0);
        const double pitch = measurePitch(x, 0.3, 0.9);
        const double level = rms(x, 0.3, 0.9);
        std::snprintf(detail, sizeof(detail),
                      "pitch %.1f Hz rms %.3f", pitch, level);
        audit("osc1 ramp 8' A440", std::abs(pitch - 440.0) < 12.0
              && level > 0.01, detail);

        // Footages: 16' = 220, 4' = 880, 2' = 1760 (osc1)
        setParam(p, "a_osc1_8", 0.0f); setParam(p, "a_osc1_16", 1.0f);
        double f16 = measurePitch(renderNote(p, 69, 0.8), 0.3, 0.7);
        setParam(p, "a_osc1_16", 0.0f); setParam(p, "a_osc1_4", 1.0f);
        double f4 = measurePitch(renderNote(p, 69, 0.8), 0.3, 0.7);
        setParam(p, "a_osc1_4", 0.0f); setParam(p, "a_osc1_2", 1.0f);
        double f2 = measurePitch(renderNote(p, 69, 0.8), 0.3, 0.7);
        setParam(p, "a_osc1_2", 0.0f); setParam(p, "a_osc1_8", 1.0f);
        std::snprintf(detail, sizeof(detail),
                      "16' %.0f 4' %.0f 2' %.0f Hz", f16, f4, f2);
        audit("osc1 footages", std::abs(f16 - 220) < 10
              && std::abs(f4 - 880) < 25 && std::abs(f2 - 1760) < 50,
              detail);

        // Waveforms: tri darker than ramp, square/pulse sound
        const double rampBright = brightness(x, 0.3, 0.9);
        setParam(p, "a_osc1Ramp", 0.0f); setParam(p, "a_osc1Tri", 1.0f);
        auto xt = renderNote(p, 69, 0.8);
        setParam(p, "a_osc1Tri", 0.0f); setParam(p, "a_osc1Square", 1.0f);
        auto xs = renderNote(p, 69, 0.8);
        setParam(p, "a_osc1Square", 0.0f); setParam(p, "a_osc1Pulse", 1.0f);
        auto xp = renderNote(p, 69, 0.8);
        setParam(p, "a_osc1Pulse", 0.0f); setParam(p, "a_osc1Ramp", 1.0f);
        std::snprintf(detail, sizeof(detail),
                      "bright ramp %.3f tri %.3f sqr rms %.3f pulse rms %.3f",
                      rampBright, brightness(xt, 0.3, 0.7),
                      rms(xs, 0.3, 0.7), rms(xp, 0.3, 0.7));
        audit("osc1 waveforms", brightness(xt, 0.3, 0.7) < rampBright
              && rms(xs, 0.3, 0.7) > 0.01 && rms(xp, 0.3, 0.7) > 0.01,
              detail);

        // PW changes pulse timbre/level
        setParam(p, "a_osc1Ramp", 0.0f); setParam(p, "a_osc1Pulse", 1.0f);
        setParam(p, "a_pw", 0.5f);
        double pwMid = rms(renderNote(p, 69, 0.8), 0.3, 0.7);
        setParam(p, "a_pw", 0.05f);
        double pwNarrow = rms(renderNote(p, 69, 0.8), 0.3, 0.7);
        setParam(p, "a_pw", 0.5f);
        setParam(p, "a_osc1Pulse", 0.0f); setParam(p, "a_osc1Ramp", 1.0f);
        std::snprintf(detail, sizeof(detail),
                      "pw .5 rms %.3f pw .05 rms %.3f", pwMid, pwNarrow);
        audit("pulse width", pwNarrow < pwMid * 0.8, detail);

        // Osc2 + mix + tune + sub
        setParam(p, "a_mix", 1.0f);
        double silent = rms(renderNote(p, 69, 0.6), 0.3, 0.5);
        setParam(p, "a_osc2_8", 1.0f); setParam(p, "a_osc2Ramp", 1.0f);
        double osc2 = rms(renderNote(p, 69, 0.6), 0.3, 0.5);
        setParam(p, "a_osc2Tune", 1.0f);
        double tuned = measurePitch(renderNote(p, 69, 0.8), 0.3, 0.7);
        setParam(p, "a_osc2Tune", 0.5f);
        setParam(p, "a_osc2_8", 0.0f); setParam(p, "a_osc2Sub", 1.0f);
        double sub = measurePitch(renderNote(p, 69, 0.8), 0.3, 0.7);
        setParam(p, "a_osc2Sub", 0.0f); setParam(p, "a_mix", 0.0f);
        std::snprintf(detail, sizeof(detail),
                      "mix1 no-osc2 rms %.4f osc2 %.3f tune+1st %.0f sub %.0f",
                      silent, osc2, tuned, sub);
        audit("osc2 mix/tune/sub", silent < 0.002 && osc2 > 0.01
              && tuned > 455.0 && tuned < 480.0
              && std::abs(sub - 110.0) < 8.0, detail);

        // Noise button (oscs off via mix to empty osc2)
        setParam(p, "a_mix", 1.0f); setParam(p, "a_noise", 1.0f);
        double noiseLvl = rms(renderNote(p, 69, 0.8), 0.3, 0.7);
        setParam(p, "a_noise", 0.0f); setParam(p, "a_mix", 0.0f);
        std::snprintf(detail, sizeof(detail), "noise rms %.5f", noiseLvl);
        audit("noise", noiseLvl > 0.0002, detail);

        // HPF + cutoff + resonance + filter modes
        setParam(p, "a_hpf", 1.0f);
        double hpfLvl = rms(renderNote(p, 45, 0.8), 0.3, 0.7);
        setParam(p, "a_hpf", 0.0f);
        double noHpf = rms(renderNote(p, 45, 0.8), 0.3, 0.7);
        setParam(p, "a_cutoff", 0.1f);
        auto xc = renderNote(p, 69, 0.8);
        setParam(p, "a_cutoff", 1.0f); setParam(p, "a_resonance", 0.9f);
        setParam(p, "a_cutoff", 0.5f);
        auto xr = renderNote(p, 69, 0.8);
        setParam(p, "a_resonance", 0.0f); setParam(p, "a_cutoff", 1.0f);
        std::snprintf(detail, sizeof(detail),
                      "hpf %.3f/%.3f cutoff bright %.3f vs %.3f reso bright %.3f",
                      hpfLvl, noHpf, brightness(xc, 0.3, 0.7), rampBright,
                      brightness(xr, 0.3, 0.7));
        audit("hpf/cutoff/resonance", hpfLvl < noHpf * 0.7
              && brightness(xc, 0.3, 0.7) < rampBright * 0.8
              && rms(xr, 0.3, 0.7) > 0.005, detail);
        setRaw(p, "a_vcfMode", 1); // HP
        double hpLvl = rms(renderNote(p, 45, 0.8), 0.3, 0.7);
        setRaw(p, "a_vcfMode", 2); // BP
        double bpLvl = rms(renderNote(p, 69, 0.8), 0.3, 0.7);
        setRaw(p, "a_vcfMode", 0);
        std::snprintf(detail, sizeof(detail),
                      "HP rms %.3f (LP %.3f) BP rms %.3f", hpLvl, noHpf,
                      bpLvl);
        audit("vcf modes HP/BP", hpLvl < noHpf && bpLvl > 0.002, detail);

        // VCF env amount + env select + LFO + KBD
        setParam(p, "a_cutoff", 0.2f); setParam(p, "a_vcfEnvLvl", 0.0f);
        double envOff = brightness(renderNote(p, 69, 0.8), 0.05, 0.3);
        setParam(p, "a_vcfEnvLvl", 1.0f);
        double envOn = brightness(renderNote(p, 69, 0.8), 0.05, 0.3);
        setParam(p, "a_vcfEnvSel", 1.0f);
        double env2On = brightness(renderNote(p, 69, 0.8), 0.05, 0.3);
        setParam(p, "a_vcfEnvSel", 0.0f); setParam(p, "a_vcfEnvLvl", 0.0f);
        setParam(p, "a_vcfLfo", 1.0f); setParam(p, "a_lfoRate", 0.8f);
        setParam(p, "a_cutoff", 0.5f);
        auto xvl = renderNote(p, 69, 1.5);
        double vlSpread = ampSpread(xvl, 0.3, 1.4);
        setParam(p, "a_vcfLfo", 0.0f);
        setParam(p, "a_cutoff", 0.3f); setParam(p, "a_vcfKbd", 0.0f);
        double kbdOff = brightness(renderNote(p, 96, 0.8), 0.3, 0.7);
        setParam(p, "a_vcfKbd", 1.0f);
        double kbdOn = brightness(renderNote(p, 96, 0.8), 0.3, 0.7);
        setParam(p, "a_vcfKbd", 0.0f); setParam(p, "a_cutoff", 1.0f);
        std::snprintf(detail, sizeof(detail),
                      "vcfEnv bright %.3f->%.3f env2 %.3f vcfLfo spread %.3f "
                      "kbd %.3f->%.3f",
                      envOff, envOn, env2On, vlSpread, kbdOff, kbdOn);
        audit("vcf env/sel/lfo/kbd", envOn > envOff
              && env2On > envOff && vlSpread > 0.002 && kbdOn > kbdOff,
              detail);

        // VCA env amount + LFO
        setParam(p, "a_vcaEnv", 0.0f);
        double vcaOff = rms(renderNote(p, 69, 0.6), 0.3, 0.5);
        setParam(p, "a_vcaEnv", 1.0f); setParam(p, "a_vcaLfo", 0.8f);
        setParam(p, "a_lfoRate", 0.8f);
        auto xva = renderNote(p, 69, 1.5);
        double vaSpread = ampSpread(xva, 0.3, 1.4);
        setParam(p, "a_vcaLfo", 0.0f);
        std::snprintf(detail, sizeof(detail),
                      "vcaEnv0 rms %.4f vcaLfo spread %.3f", vcaOff,
                      vaSpread);
        audit("vca env/lfo", vcaOff < 0.002 && vaSpread > 0.01, detail);

        // ADSR2 attack/decay/sustain/release (amp env)
        setParam(p, "a_adsr2A", 0.3f);
        auto xa = renderNote(p, 69, 1.5);
        double atkEarly = rms(xa, 0.02, 0.15);
        double atkLate = rms(xa, 1.0, 1.4);
        setParam(p, "a_adsr2A", 0.0f);
        setParam(p, "a_adsr2S", 0.2f); setParam(p, "a_adsr2D", 0.5f);
        auto xd = renderNote(p, 69, 1.0);
        double decPeak = rms(xd, 0.005, 0.03);
        double susLvl = rms(xd, 0.6, 0.9);
        setParam(p, "a_adsr2S", 1.0f);
        auto xrel = render(p, 1.5,
                           {{0, noteOn(69)},
                            {(int) (0.5 * kSr), noteOff(69)}});
        double relTail = rms(xrel, 1.2, 1.45);
        setParam(p, "a_adsr2R", 0.9f);
        auto xrel2 = render(p, 1.5,
                            {{0, noteOn(69)},
                             {(int) (0.5 * kSr), noteOff(69)}});
        double relTail2 = rms(xrel2, 1.2, 1.45);
        setParam(p, "a_adsr2R", 0.1f);
        std::snprintf(detail, sizeof(detail),
                      "atk %.3f->%.3f decay/sus %.3f/%.3f rel %.4f/%.3f",
                      atkEarly, atkLate, decPeak, susLvl, relTail,
                      relTail2);
        audit("adsr2 stages", atkEarly < atkLate * 0.7
              && susLvl < decPeak * 0.7 && relTail2 > relTail + 0.005,
              detail);

        // ADSR1 via VCF env + invert + KBD velocity
        setParam(p, "a_cutoff", 0.2f); setParam(p, "a_vcfEnvLvl", 1.0f);
        setParam(p, "a_adsr1S", 0.0f); setParam(p, "a_adsr1D", 0.05f);
        double e1Sus0 = brightness(renderNote(p, 69, 1.0), 0.6, 0.9);
        setParam(p, "a_adsr1S", 1.0f);
        double e1Sus1 = brightness(renderNote(p, 69, 1.0), 0.6, 0.9);
        setParam(p, "a_envInv", 1.0f);
        double e1Inv = brightness(renderNote(p, 69, 1.0), 0.6, 0.9);
        setParam(p, "a_envInv", 0.0f);
        setParam(p, "a_vcfEnvLvl", 0.0f); setParam(p, "a_cutoff", 1.0f);
        setParam(p, "a_adsr2Kbd", 1.0f);
        double velSoft = rms(render(p, 0.8, {{0, noteOn(69, 0.2f)}}),
                             0.3, 0.7);
        double velHard = rms(render(p, 0.8, {{0, noteOn(69, 1.0f)}}),
                             0.3, 0.7);
        setParam(p, "a_adsr2Kbd", 0.0f);
        std::snprintf(detail, sizeof(detail),
                      "adsr1 sus bright %.3f->%.3f inv %.3f vel %.3f/%.3f",
                      e1Sus0, e1Sus1, e1Inv, velSoft, velHard);
        audit("adsr1/invert/kbd", e1Sus1 > e1Sus0 && e1Inv < e1Sus1
              && velHard > velSoft * 1.5, detail);

        // LFO rate/waveform/delay + mod levels + target select
        setParam(p, "a_modLfoLvl", 0.0f); setParam(p, "a_lfoRate", 0.9f);
        setParam(p, "a_lfoDelay", 0.0f);
        auto xfm0 = renderNote(p, 69, 1.5);
        setParam(p, "a_modLfoLvl", 1.0f);
        auto xfm = renderNote(p, 69, 1.5);
        double fmSpread = diffRms(xfm, xfm0, 0.3, 1.4) * 1000.0;
        setParam(p, "a_lfoDelay", 1.0f);
        auto xfd = renderNote(p, 69, 1.5);
        double fdSpread = diffRms(xfd, xfm0, 0.05, 0.5) * 1000.0;
        setParam(p, "a_lfoDelay", 0.0f);
        setRaw(p, "a_lfoWave", 2); // square
        auto xfw = renderNote(p, 69, 1.5);
        double fwSpread = diffRms(xfw, xfm0, 0.3, 1.4) * 1000.0;
        setRaw(p, "a_lfoWave", 0);
        setParam(p, "a_modLfoLvl", 0.0f); setParam(p, "a_modEnvLvl", 0.5f);
        auto xfe = renderNote(p, 69, 1.0);
        double fePitch = measurePitch(xfe, 0.05, 0.3);
        setParam(p, "a_modEnvLvl", 0.0f);
        // Target select: osc2 only -> osc1 pitch steady
        setParam(p, "a_modLfoLvl", 1.0f); setRaw(p, "a_modOscSel", 0);
        auto xt1 = renderNote(p, 69, 1.5);
        double t1Spread = diffRms(xt1, xfm0, 0.3, 1.4) * 1000.0;
        setRaw(p, "a_modOscSel", 2);
        auto xt2 = renderNote(p, 69, 1.5);
        double t2Spread = diffRms(xt2, xfm0, 0.3, 1.4) * 1000.0;
        setRaw(p, "a_modOscSel", 1); setParam(p, "a_modLfoLvl", 0.0f);
        std::snprintf(detail, sizeof(detail),
                      "fm spread %.0f delay %.0f sqr %.0f envFM pitch %.0f "
                      "sel osc2 %.0f osc1 %.0f",
                      fmSpread, fdSpread, fwSpread, fePitch, t1Spread,
                      t2Spread);
        audit("lfo/mod/target", fmSpread > 0.5 && fdSpread < fmSpread
              && fwSpread > 0.5 && t2Spread > t1Spread + 0.5, detail);

        // PWM amount/source
        setParam(p, "a_osc1Ramp", 0.0f); setParam(p, "a_osc1Pulse", 1.0f);
        setParam(p, "a_pwmLvl", 0.0f); setRaw(p, "a_pwmSrc", 1);
        auto xp0 = renderNote(p, 69, 1.2);
        setParam(p, "a_pwmLvl", 1.0f); setParam(p, "a_lfoRate", 0.8f);
        auto xp1 = renderNote(p, 69, 1.2);
        setRaw(p, "a_pwmSrc", 0); // env
        auto xp2 = renderNote(p, 69, 1.2);
        setRaw(p, "a_pwmSrc", 2); // manual
        auto xp3 = renderNote(p, 69, 1.2);
        setParam(p, "a_pwmLvl", 0.0f);
        setParam(p, "a_osc1Pulse", 0.0f); setParam(p, "a_osc1Ramp", 1.0f);
        std::snprintf(detail, sizeof(detail),
                      "pwm ampSpread off %.3f lfo %.3f env rms %.3f man rms %.3f",
                      ampSpread(xp0, 0.05, 0.6),
                      diffRms(xp1, xp0, 0.05, 0.6),
                      rms(xp2, 0.3, 1.1), rms(xp3, 0.3, 1.1));
        audit("pwm amt/source",
              diffRms(xp1, xp0, 0.05, 0.6) > 0.002
              && rms(xp2, 0.3, 1.1) > 0.005
              && rms(xp3, 0.3, 1.1) > 0.005, detail);

        // XMod amount + env switch + sync
        setParam(p, "a_mix", 0.5f);
        setParam(p, "a_osc2_8", 1.0f); setParam(p, "a_osc2Ramp", 1.0f);
        setParam(p, "a_osc2Tune", 0.65f);
        setParam(p, "a_xmodLvl", 0.0f);
        auto xx0 = renderNote(p, 69, 1.0);
        setParam(p, "a_xmodLvl", 1.0f);
        auto xx1 = renderNote(p, 69, 1.0);
        setParam(p, "a_xmodEnv", 1.0f);
        auto xx2 = renderNote(p, 69, 1.0);
        setParam(p, "a_xmodEnv", 0.0f); setParam(p, "a_xmodLvl", 0.0f);
        setRaw(p, "a_sync", 0); // osc2 syncs to osc1
        auto xsy = renderNote(p, 69, 1.0);
        setRaw(p, "a_sync", 2); // osc1 syncs to osc2
        auto xsy2 = renderNote(p, 69, 1.0);
        setRaw(p, "a_sync", 1);
        setParam(p, "a_osc2Tune", 0.5f); setParam(p, "a_mix", 0.0f);
        std::snprintf(detail, sizeof(detail),
                      "xmod bright %.3f->%.3f env %.3f sync rms %.3f/%.3f",
                      brightness(xx0, 0.3, 0.9), brightness(xx1, 0.3, 0.9),
                      brightness(xx2, 0.3, 0.9), rms(xsy, 0.3, 0.9),
                      rms(xsy2, 0.3, 0.9));
        audit("xmod/sync",
              std::abs(brightness(xx1, 0.3, 0.9)
                       - brightness(xx0, 0.3, 0.9)) > 0.001
              && diffRms(xx1, xx0, 0.3, 0.9) > 0.002
              && rms(xsy, 0.3, 0.9) > 0.01
              && rms(xsy2, 0.3, 0.9) > 0.01, detail);

        // Layer pan / volume / balance / master tune
        std::vector<float> right;
        setParam(p, "a_layerPan", 0.0f);
        auto xpl = render(p, 0.8, {{0, noteOn(69)}}, &right);
        double panL = rms(xpl, 0.3, 0.7), panR = rms(right, 0.3, 0.7);
        setParam(p, "a_layerPan", 1.0f);
        auto xpr = render(p, 0.8, {{0, noteOn(69)}}, &right);
        double panL2 = rms(xpr, 0.3, 0.7), panR2 = rms(right, 0.3, 0.7);
        setParam(p, "a_layerPan", 0.5f);
        // Volume/balance via dispatch gains (jupiterVolume)
        p.handleBrightonMsg(126, 3, 0, BJ_SID_A);
        double volOff = rms(renderNote(p, 69, 0.6), 0.3, 0.5);
        p.handleBrightonMsg(126, 3, 7372, BJ_SID_A);
        setParam(p, "masterTune", 1.0f);
        double tuneUp = measurePitch(renderNote(p, 69, 0.8), 0.3, 0.7);
        setParam(p, "masterTune", 0.5f);
        std::snprintf(detail, sizeof(detail),
                      "pan L %.3f/%.3f R %.3f/%.3f volOff %.4f tune %.0f",
                      panL, panR, panL2, panR2, volOff, tuneUp);
        audit("pan/volume/tune", panL > panR * 3 && panR2 > panL2 * 3
              && volOff < 0.002 && tuneUp > 455.0, detail);
    }

    // ---- modes / polyphony / stealing ----
    {
        auto pPtr = std::make_unique<JupiterProcessor>();
        JupiterProcessor& p = *pPtr;
        setupClean(p);
        // All mode: 8 notes lower, upper silent on base channel
        std::vector<Event> ev;
        for (int i = 0; i < 8; ++i)
            ev.push_back({0, noteOn(48 + i * 4)});
        auto x8 = render(p, 1.0, ev);
        double g48 = goertzel(x8, noteFreq(48), 0.4, 0.9);
        double g76 = goertzel(x8, noteFreq(76), 0.4, 0.9);
        std::snprintf(detail, sizeof(detail),
                      "8 notes rms %.3f g48 %.4f g76 %.4f",
                      rms(x8, 0.4, 0.9), g48, g76);
        audit("all mode 8 voices", g48 > 0.002 && g76 > 0.002, detail);
        // Upper direct channel (base+1)
        setParam(p, "b_osc1_8", 1.0f); setParam(p, "b_osc1Ramp", 1.0f);
        setParam(p, "b_cutoff", 1.0f); setParam(p, "b_mix", 0.0f);
        setParam(p, "b_vcaEnv", 1.0f); setParam(p, "b_adsr2S", 1.0f);
        p.handleBrightonMsg(126, 3, 7372, BJ_SID_B);
        auto xu = render(p, 0.8, {{0, noteOn(72, 0.9f, 2)}});
        std::snprintf(detail, sizeof(detail), "upper ch2 rms %.3f",
                      rms(xu, 0.3, 0.7));
        audit("upper direct channel", rms(xu, 0.3, 0.7) > 0.01, detail);
        // Dual: both layers on base channel (upper +12 transpose
        // was reset to 0 in setupClean; set b osc different pitch
        // via footage 4')
        setRaw(p, "keyMode", 0);
        setParam(p, "b_osc1_8", 0.0f); setParam(p, "b_osc1_4", 1.0f);
        auto xd = renderNote(p, 60, 1.0);
        double g60 = goertzel(xd, noteFreq(60), 0.4, 0.9);
        double g72 = goertzel(xd, noteFreq(72), 0.4, 0.9);
        std::snprintf(detail, sizeof(detail),
                      "dual g60 %.4f g72(upper 4') %.4f", g60, g72);
        audit("dual mode layers", g60 > 0.002 && g72 > 0.002, detail);
        // Split at 60: 48 lower only, 72 upper only
        setRaw(p, "keyMode", 1); setRaw(p, "splitPoint", 60);
        auto xlo = renderNote(p, 48, 0.8);
        auto xhi = renderNote(p, 72, 0.8);
        double loG = goertzel(xlo, noteFreq(60), 0.3, 0.7);
        double hiG = goertzel(xhi, noteFreq(84), 0.3, 0.7);
        double hiWrong = goertzel(xhi, noteFreq(72), 0.3, 0.7);
        std::snprintf(detail, sizeof(detail),
                      "split lo g60 %.4f hi g84 %.4f g72 %.4f",
                      loG, hiG, hiWrong);
        audit("split mode", loG > 0.002 && hiG > 0.002 && hiWrong < hiG * 0.3, detail);
        setRaw(p, "keyMode", 2);
        // Solo: last note wins, one voice
        p.handleBrightonMsg(126, 2, 2, BJ_SID_A);
        auto xso = render(p, 1.0, {{0, noteOn(60)},
                                   {(int) (0.3 * kSr), noteOn(64)}});
        double so60 = goertzel(xso, noteFreq(60), 0.6, 0.95);
        double so64 = goertzel(xso, noteFreq(64), 0.6, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "solo g60 %.4f g64 %.4f polyMode %.0f",
                      so60, so64, raw(p, "a_polyMode"));
        audit("solo mode", so64 > 0.002 && so60 < so64 * 0.5
              && raw(p, "a_polyMode") == 0.0f, detail);
        // Uni: stacked voices louder than solo
        double soloLvl = rms(renderNote(p, 60, 0.8), 0.3, 0.7);
        p.handleBrightonMsg(126, 2, 1, BJ_SID_A);
        p.handleBrightonMsg(126, 7, 1, BJ_SID_A);
        double uniLvl = rms(renderNote(p, 60, 0.8), 0.3, 0.7);
        p.handleBrightonMsg(126, 7, 0, BJ_SID_A);
        std::snprintf(detail, sizeof(detail),
                      "solo rms %.3f uni rms %.3f polyMode %.0f",
                      soloLvl, uniLvl, raw(p, "a_polyMode"));
        audit("uni mode", uniLvl > soloLvl * 1.8, detail);
        // Poly2: polyphonic, no stuck notes
        p.handleBrightonMsg(64, 6, 1, BJ_SID_A);
        auto xp2 = render(p, 1.2,
                          {{0, noteOn(60)}, {0, noteOn(64)},
                           {(int) (0.5 * kSr), noteOff(60)},
                           {(int) (0.5 * kSr), noteOff(64)}});
        double p2a = goertzel(xp2, noteFreq(60), 0.2, 0.45);
        double p2tail = rms(xp2, 1.0, 1.15);
        p.handleBrightonMsg(64, 6, 0, BJ_SID_A);
        std::snprintf(detail, sizeof(detail),
                      "poly2 g60 %.4f tail %.4f polyMode %.0f",
                      p2a, p2tail, raw(p, "a_polyMode"));
        audit("poly2 mode", p2a > 0.002 && p2tail < 0.01, detail);
        // Stealing: 9th note in All mode steals oldest
        std::vector<Event> ev9;
        for (int i = 0; i < 9; ++i)
            ev9.push_back({i * 2000, noteOn(40 + i * 3)});
        auto xst = render(p, 1.2, ev9);
        double stolen = goertzel(xst, noteFreq(40), 0.7, 1.1);
        double newest = goertzel(xst, noteFreq(64), 0.7, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "steal g40 %.4f g64 %.4f", stolen, newest);
        audit("voice stealing", newest > 0.002
              && stolen < newest, detail);
    }

    // ---- arp / seq / chord ----
    {
        auto pPtr = std::make_unique<JupiterProcessor>();
        JupiterProcessor& p = *pPtr;
        setupClean(p);
        setParam(p, "arpRate", 0.95f);
        p.handleBrightonMsg(64, 3, 15564, BJ_SID_A); // rate .95
        p.handleBrightonMsg(64, 2, 0, BJ_SID_A);     // range 1 oct
        p.handleBrightonMsg(64, 1, 2, BJ_SID_A);     // up
        p.handleBrightonMsg(64, 0, 1, BJ_SID_A);     // enable
        auto xa = render(p, 2.0, {{0, noteOn(60)}, {0, noteOn(64)}});
        double a60 = goertzel(xa, noteFreq(60), 0.2, 1.9);
        double a64 = goertzel(xa, noteFreq(64), 0.2, 1.9);
        double a72 = goertzel(xa, noteFreq(72), 0.2, 1.9);
        std::snprintf(detail, sizeof(detail),
                      "arp up g60 %.4f g64 %.4f g72 %.4f dir %.0f",
                      a60, a64, a72, raw(p, "a_arpDir"));
        audit("arp up 1oct", a60 > 0.0005 && a64 > 0.0005
              && a72 < a60, detail);
        p.handleBrightonMsg(64, 2, 3, BJ_SID_A); // 4 octaves
        auto xa4 = render(p, 3.0, {{0, noteOn(48)}});
        double a84 = goertzel(xa4, noteFreq(84), 0.2, 2.9);
        std::snprintf(detail, sizeof(detail),
                      "arp 4oct g84 %.4f range %.0f", a84,
                      raw(p, "a_arpRange"));
        audit("arp range 4oct", a84 > 0.0005, detail);
        p.handleBrightonMsg(64, 2, 0, BJ_SID_A);
        p.handleBrightonMsg(64, 1, 0, BJ_SID_A); // down
        auto xad = render(p, 2.0, {{0, noteOn(60)}, {0, noteOn(67)}});
        double d67 = goertzel(xad, noteFreq(67), 0.05, 0.6);
        p.handleBrightonMsg(64, 1, 1, BJ_SID_A); // up/down
        auto xau = render(p, 2.0, {{0, noteOn(60)}, {0, noteOn(64)},
                                   {0, noteOn(67)}});
        double u67 = goertzel(xau, noteFreq(67), 0.2, 1.9);
        p.handleBrightonMsg(64, 1, 3, BJ_SID_A); // random
        auto xar = render(p, 2.0, {{0, noteOn(60)}, {0, noteOn(64)},
                                   {0, noteOn(67)}});
        double r60 = goertzel(xar, noteFreq(60), 0.2, 1.9);
        double r67 = goertzel(xar, noteFreq(67), 0.2, 1.9);
        p.handleBrightonMsg(64, 0, 0, BJ_SID_A);
        auto xoff = render(p, 1.0, {{0, noteOn(60)},
                                    {(int) (0.4 * kSr), noteOff(60)}});
        std::snprintf(detail, sizeof(detail),
                      "down g67 %.4f updn g67 %.4f rand %.4f/%.4f "
                      "off tail %.4f",
                      d67, u67, r60, r67, rms(xoff, 0.8, 0.95));
        audit("arp down/updn/random/off", d67 > 0.001 && u67 > 0.001
              && r60 > 0.0005 && r67 > 0.0005
              && rms(xoff, 0.8, 0.95) < 0.01, detail);
        // Sequencer: fill pattern 0,4,7 via reseq/keys
        p.handleBrightonMsg(64, 38, 1, BJ_SID_A);
        for (int o : {0, 4, 7})
            p.handleBrightonMsg(64, 39, o, BJ_SID_A);
        p.handleBrightonMsg(64, 38, 0, BJ_SID_A);
        p.handleBrightonMsg(64, 32, 1, BJ_SID_A);
        auto xsq = render(p, 2.5, {{0, noteOn(60)}});
        double s64 = goertzel(xsq, noteFreq(64), 0.2, 2.4);
        double s67 = goertzel(xsq, noteFreq(67), 0.2, 2.4);
        p.handleBrightonMsg(64, 32, 0, BJ_SID_A);
        std::snprintf(detail, sizeof(detail),
                      "seq g64 %.4f g67 %.4f", s64, s67);
        audit("sequencer pattern", s64 > 0.0005 && s67 > s64 * 0.05, detail);
        // Chord: fill 0,4,7, enable, one key -> chord
        p.handleBrightonMsg(64, 17, 1, BJ_SID_A);
        for (int o : {0, 4, 7})
            p.handleBrightonMsg(64, 18, o, BJ_SID_A);
        p.handleBrightonMsg(64, 17, 0, BJ_SID_A);
        p.handleBrightonMsg(64, 16, 1, BJ_SID_A);
        auto xch = renderNote(p, 60, 1.0);
        double c64 = goertzel(xch, noteFreq(64), 0.4, 0.9);
        double c67 = goertzel(xch, noteFreq(67), 0.4, 0.9);
        const float holdOn = raw(p, "holdLower");
        p.handleBrightonMsg(64, 16, 0, BJ_SID_A);
        std::snprintf(detail, sizeof(detail),
                      "chord g64 %.4f g67 %.4f hold %.0f",
                      c64, c67, holdOn);
        audit("chord hold lower", c64 > 0.002 && c67 > 0.002, detail);
        // Chord learn via reseq arm + played notes
        p.handleBrightonMsg(64, 17, 1, BJ_SID_A);
        render(p, 0.8, {{0, noteOn(60)}, {1000, noteOff(60)},
                        {2000, noteOn(63)}, {3000, noteOff(63)},
                        {4000, noteOn(67)}, {5000, noteOff(67)}});
        p.handleBrightonMsg(64, 17, 0, BJ_SID_A);
        p.handleBrightonMsg(64, 16, 1, BJ_SID_A);
        auto xcl = renderNote(p, 60, 1.0);
        double cl63 = goertzel(xcl, noteFreq(63), 0.4, 0.9);
        p.handleBrightonMsg(64, 16, 0, BJ_SID_A);
        std::snprintf(detail, sizeof(detail), "chord learn g63 %.4f",
                      cl63);
        audit("chord learn", cl63 > 0.002, detail);
    }

    // ---- pedal / panic / pitch through release / state ----
    {
        auto pPtr = std::make_unique<JupiterProcessor>();
        JupiterProcessor& p = *pPtr;
        setupClean(p);
        auto xped = render(p, 2.0,
                           {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
                            {0, noteOn(60)},
                            {(int) (0.4 * kSr), noteOff(60)},
                            {(int) (1.2 * kSr),
                             juce::MidiMessage::controllerEvent(1, 64, 0)}});
        double pedHold = rms(xped, 0.8, 1.1);
        double pedRel = rms(xped, 1.7, 1.95);
        auto x120 = render(p, 1.2,
                           {{0, noteOn(60)},
                            {(int) (0.4 * kSr),
                             juce::MidiMessage::controllerEvent(1, 120, 0)}});
        auto x123 = render(p, 1.2,
                           {{0, noteOn(60)},
                            {(int) (0.4 * kSr),
                             juce::MidiMessage::controllerEvent(1, 123, 0)}});
        std::snprintf(detail, sizeof(detail),
                      "pedal hold %.3f rel %.4f cc120 %.4f cc123 %.4f",
                      pedHold, pedRel, rms(x120, 0.6, 1.1),
                      rms(x123, 0.9, 1.15));
        audit("pedal/cc120/cc123", pedHold > 0.01 && pedRel < 0.01
              && rms(x120, 0.6, 1.1) < 0.002
              && rms(x123, 0.9, 1.15) < 0.01, detail);
        // Pitch through release: bend after note-off must not
        // retune the releasing voice
        setParam(p, "a_adsr2R", 0.9f);
        auto xpr = render(p, 1.6,
                          {{0, noteOn(69)},
                           {(int) (0.4 * kSr), noteOff(69)},
                           {(int) (0.45 * kSr),
                            juce::MidiMessage::pitchWheel(1, 16383)}});
        double relPitch = measurePitch(xpr, 0.6, 1.2);
        setParam(p, "a_adsr2R", 0.1f);
        std::snprintf(detail, sizeof(detail),
                      "release pitch %.0f Hz (bend after off)", relPitch);
        audit("pitch through release", std::abs(relPitch - 440) < 20,
              detail);
        // Panic request
        render(p, 0.3, {{0, noteOn(60)}});
        p.requestPanic();
        auto xpan = render(p, 0.6, {});
        std::snprintf(detail, sizeof(detail), "panic rms %.5f",
                      rms(xpan, 0.1, 0.5));
        audit("panic", rms(xpan, 0.1, 0.5) < 0.002, detail);
        // State save/recall incl memory slots
        setParam(p, "a_cutoff", 0.123f);
        juce::MemoryBlock state;
        p.getStateInformation(state);
        setParam(p, "a_cutoff", 0.9f);
        p.setStateInformation(state.getData(), (int) state.getSize());
        std::snprintf(detail, sizeof(detail),
                      "state cutoff %.3f (saved 0.123) bytes %d",
                      raw(p, "a_cutoff"), (int) state.getSize());
        audit("host state persistence",
              std::abs(raw(p, "a_cutoff") - 0.123f) < 0.01f, detail);
    }

    // ---- mods depths / glide / transpose via dispatch ----
    {
        auto pPtr = std::make_unique<JupiterProcessor>();
        JupiterProcessor& p = *pPtr;
        setupClean(p);
        // Mod enable lower + bend depth + bend slider
        p.handleBrightonMsg(126, 40, 1, BJ_SID_A);
        p.handleBrightonMsg(126, 23, 16383, BJ_SID_A); // bendVco1 depth 1
        setParam(p, "bendSlider", 1.0f);
        double bent = measurePitch(renderNote(p, 69, 0.8), 0.3, 0.7);
        setParam(p, "bendSlider", 0.5f);
        double centred = measurePitch(renderNote(p, 69, 0.8), 0.3, 0.7);
        p.handleBrightonMsg(126, 23, 0, BJ_SID_A);
        // LFO2 -> VCO depth
        setParam(p, "lfo2Delay", 0.0f);
        auto xl20 = renderNote(p, 69, 2.0);
        p.handleBrightonMsg(126, 26, 16383, BJ_SID_A);
        auto xl2 = renderNote(p, 69, 2.0);
        double l2Spread = diffRms(xl2, xl20, 0.4, 1.9) * 1000.0;
        p.handleBrightonMsg(126, 26, 0, BJ_SID_A);
        // LFO2 -> VCF + bend -> VCF
        setParam(p, "a_cutoff", 0.4f);
        p.handleBrightonMsg(126, 27, 16383, BJ_SID_A);
        auto xl2f = renderNote(p, 69, 2.0);
        double l2fSpread = ampSpread(xl2f, 0.4, 1.9);
        p.handleBrightonMsg(126, 27, 0, BJ_SID_A);
        p.handleBrightonMsg(126, 25, 16383, BJ_SID_A);
        setParam(p, "bendSlider", 1.0f);
        double bendBright = brightness(renderNote(p, 69, 0.8), 0.3, 0.7);
        setParam(p, "bendSlider", 0.5f);
        double centreBright = brightness(renderNote(p, 69, 0.8), 0.3, 0.7);
        p.handleBrightonMsg(126, 25, 0, BJ_SID_A);
        setParam(p, "a_cutoff", 1.0f);
        p.handleBrightonMsg(126, 40, 0, BJ_SID_A);
        std::snprintf(detail, sizeof(detail),
                      "bend %.0f/%.0f lfo2vco spread %.0f lfo2vcf %.3f "
                      "bendvcf bright %.3f/%.3f",
                      bent, centred, l2Spread, l2fSpread, bendBright,
                      centreBright);
        audit("mods bend/lfo2 depths", bent > centred + 30.0
              && l2Spread > 0.5 && bendBright > centreBright, detail);
        // Glide lower
        p.handleBrightonMsg(126, 0, 12000, BJ_SID_A);
        auto xgl = render(p, 1.6, {{0, noteOn(60)},
                                   {(int) (0.5 * kSr), noteOff(60)},
                                   {(int) (0.5 * kSr), noteOn(72)}});
        double glideEarly = goertzel(xgl, noteFreq(72), 0.55, 0.75)
                            / (goertzel(xgl, noteFreq(60), 0.55, 0.75)
                               + 1e-9);
        double glideLate = goertzel(xgl, noteFreq(72), 1.3, 1.55)
                           / (goertzel(xgl, noteFreq(60), 1.3, 1.55)
                              + 1e-9);
        p.handleBrightonMsg(126, 0, 0, BJ_SID_A);
        std::snprintf(detail, sizeof(detail),
                      "glide g72/g60 early %.2f late %.2f",
                      glideEarly, glideLate);
        audit("glide", glideLate > glideEarly * 2.0
              && glideLate > 1.0, detail);
        // Transpose lower +12 via dispatch
        p.handleBrightonMsg(127, 0, 0xb18 + 12, BJ_SID_A);
        double transp = measurePitch(renderNote(p, 60, 0.8), 0.3, 0.7);
        p.handleBrightonMsg(127, 0, 0xb18, BJ_SID_A);
        std::snprintf(detail, sizeof(detail),
                      "transpose+12 pitch %.0f (expect %.0f)",
                      transp, noteFreq(72));
        audit("transpose", std::abs(transp - noteFreq(72)) < 15.0,
              detail);
    }

    // ---- Brighton panel: probes, memory, keyboard, mods ----
    {
        auto bpPtr = std::make_unique<JupiterProcessor>();
        JupiterProcessor& bp = *bpPtr;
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
                          "framebuffer %dx%d nonblack %ld panelLayer %d",
                          w, h, nonBlack, bjPanelLayer());
            audit("brighton panel paint",
                  w == BJ_WIDTH && h == BJ_HEIGHT && nonBlack > 50000,
                  detail);
            {
                juce::Image img(juce::Image::ARGB, w, h, false);
                juce::Image::BitmapData bd(
                    img, juce::Image::BitmapData::writeOnly);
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
            // Select lower layer for probes.
            bp.syncingToGui = true;
            bjSetDevicePanel(g_win, 0, 105, 0.0f);
            bp.syncingToGui = false;
            setRaw(bp, "panelLayer", 0);

            // Mouse-probe layer devices 0..52.
            static const char* ids[53] = {
                "lfoRate", "lfoDelay", "lfoWave", "modLfoLvl",
                "modEnvLvl", "modOscSel", "pwmLvl", "pwmSrc", "xmodLvl",
                "osc1_2", "osc1_4", "osc1_8", "osc1_16", "osc1Tri",
                "osc1Ramp", "osc1Pulse", "osc1Square", "sync", "osc2Sub",
                "osc2_2", "osc2_4", "osc2_8", "osc2_16", "osc2Tune",
                "osc2Tri", "osc2Ramp", "osc2Pulse", "noise", "mix",
                "hpf", "cutoff", "resonance", "vcfMode", "vcfEnvLvl",
                "vcfEnvSel", "vcfLfo", "vcfKbd", "vcaEnv", "vcaLfo",
                "adsr1A", "adsr1D", "adsr1S", "adsr1R", "adsr1Kbd",
                "envInv", "adsr2A", "adsr2D", "adsr2S", "adsr2R",
                "adsr2Kbd", "pw", "xmodEnv", "layerPan"};
            // type: 0 slider, 1 button/switch, 2 rotary
            static const int types[53] = {
                0, 0, 2, 0, 0, 1, 0, 1, 0,
                1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
                1, 1, 1, 1, 2, 1, 1, 1, 1, 2,
                0, 0, 0, 1, 0, 1, 0, 0, 0, 0,
                0, 0, 0, 0, 0, 1, 0, 0, 0, 0,
                0, 0, 1, 2};
            int probeOk = 0;
            for (int i = 0; i < 53; ++i)
            {
                const std::string id = std::string("a_") + ids[i];
                const bool stepped = (i == 2 || i == 5 || i == 7
                                      || i == 17 || i == 32);
                bp.syncingToGui = true;
                bjSetDevicePanel(g_win, 0, i,
                                 types[i] == 0 ? 0.5f : 0.0f);
                bp.syncingToGui = false;
                if (stepped)
                    setRaw(bp, id.c_str(), 0);
                else
                    setParam(bp, id.c_str(), types[i] == 0 ? 0.5f : 0.0f);
                const float before = raw(bp, id.c_str());
                if (i == 23 || i == 28) g_logDispatch = false;
                if (types[i] == 0)
                    dragSlider(i, true);
                else if (types[i] == 2)
                    dragKnobXY(kDevXY[i].x, kDevXY[i].y,
                               !(i == 23 || i == 28));
                else
                    clickDev(i);
                const float after = raw(bp, id.c_str());
                g_logDispatch = false;
                const bool ok = std::abs(after - before)
                                > (stepped ? 0.5f : 0.01f);
                if (ok)
                    ++probeOk;
                else
                    std::printf("  probe dev %d %s before %.3f after %.3f mem %.3f layer %d\n",
                                i, ids[i], before, after, bjMemParam(i), bjPanelLayer());
            }
            std::snprintf(detail, sizeof(detail),
                          "layer devices probed %d/53", probeOk);
            audit("panel layer devices mouse", probeOk == 53, detail);

            // Arp range/mode, poly, hold, mod enable, key mode
            clickDev(53); // arp 1 oct
            const float arpRange = raw(bp, "a_arpRange");
            clickDev(57); // arp up
            const float arpDir = raw(bp, "a_arpDir");
            clickDev(57); // arp off
            const float arpOff = raw(bp, "a_arpDir");
            clickDev(61); // solo
            const float polySolo = raw(bp, "a_polyMode");
            clickDev(62); // uni
            const float polyUni = raw(bp, "a_polyMode");
            clickDev(64); // poly2
            const float poly2 = raw(bp, "a_polyMode");
            clickDev(63); // poly1
            clickDev(93); // Hold Upper (Bristol bug: lower chord)
            const float holdBug = raw(bp, "holdLower");
            clickDev(93);
            clickDev(94); // mod layer 1 toggle
            const float modEn = raw(bp, "modEnLower");
            clickDev(94);
            juce::Thread::sleep(600);
            clickDev(97); // split
            const float keySplit = raw(bp, "keyMode");
            clickDev(98); // all
            const float keyAll = raw(bp, "keyMode");
            clickDev(96); // dual
            const float keyDual = raw(bp, "keyMode");
            std::snprintf(detail, sizeof(detail),
                          "arpRange %.0f arpDir %.0f->%.0f poly %.0f/%.0f/%.0f "
                          "holdUpper->lower %.0f modEn %.0f key %.0f/%.0f/%.0f",
                          arpRange, arpDir, arpOff, polySolo, polyUni,
                          poly2, holdBug, modEn, keySplit, keyAll, keyDual);
            audit("panel arp/poly/hold/key",
                  arpRange == 0.0f && arpDir == 2.0f && arpOff == -1.0f
                  && polySolo == 0.0f && polyUni == 1.0f
                  && poly2 == 3.0f && holdBug > 0.5f
                  && keySplit == 1.0f && keyAll == 2.0f
                  && keyDual == 0.0f, detail);

            // Arp rate slider, int/ext, volume/balance/tune knobs,
            // tune button, layer select
            bp.syncingToGui = true;
            bjSetDevicePanel(g_win, 0, 99, 0.5f);
            bjSetDevicePanel(g_win, 0, 100, 0.0f);
            bjSetDevicePanel(g_win, 0, 101, 0.5f);
            bjSetDevicePanel(g_win, 0, 102, 0.5f);
            bjSetDevicePanel(g_win, 0, 103, 0.5f);
            bp.syncingToGui = false;
            setParam(bp, "arpRate", 0.5f);
            setParam(bp, "arpIntExt", 0.0f);
            dragSlider(99, true);
            const float arpRate = raw(bp, "arpRate");
            clickDev(100);
            const float intExtMem = bjMemParam(100);
            dragKnobXY(kDevXY[101].x, kDevXY[101].y, true);
            const float volMem = bjMemParam(101);
            dragKnobXY(kDevXY[102].x, kDevXY[102].y, true);
            const float balMem = bjMemParam(102);
            dragKnobXY(kDevXY[103].x, kDevXY[103].y, true);
            const float tuneParam = raw(bp, "masterTune");
            clickDev(104); // Tune: osc2 tune + master tune to 0.5
            const float tunedOsc2 = raw(bp, "a_osc2Tune");
            clickDev(105); // layer select upper
            const int layerUpper = bjPanelLayer();
            clickDev(105); // back to lower
            const int layerLower = bjPanelLayer();
            std::snprintf(detail, sizeof(detail),
                          "arpRate %.2f intExt %.0f volMem %.2f balMem %.2f "
                          "tune %.2f osc2Tune %.2f layer %d->%d",
                          arpRate, intExtMem, volMem, balMem, tuneParam,
                          tunedOsc2, layerUpper, layerLower);
            audit("panel rate/volume/tune/layer",
                  arpRate > 0.55f && intExtMem > 0.5f
                  && volMem > 0.55f && balMem > 0.55f
                  && std::abs(tunedOsc2 - 0.5f) < 0.05f
                  && layerUpper == 1 && layerLower == 0, detail);

            // Mods panel: depth sliders, switches, knobs,
            // transpose switches, bend slider
            int modsOk = 0;
            for (int i = 0; i < 4; ++i)
            {
                bp.syncingToGui = true;
                bjSetDevicePanel(g_win, 2, i, 0.5f);
                bp.syncingToGui = false;
                const float before = bjMemParam(65 + i);
                dragModsSlider(i, true);
                if (bjMemParam(65 + i) > before + 0.01f)
                    ++modsOk;
            }
            for (int i = 4; i < 9; ++i)
            {
                const float before = bjMemParam(65 + i);
                clickXY(kModsXY[i].x, kModsXY[i].y);
                if (std::abs(bjMemParam(65 + i) - before) > 0.5f)
                    ++modsOk;
            }
            for (int i = 9; i < 11; ++i)
            {
                bp.syncingToGui = true;
                bjSetDevicePanel(g_win, 2, i, 0.5f);
                bp.syncingToGui = false;
                const float before = bjMemParam(65 + i);
                dragKnobXY(kModsXY[i].x, kModsXY[i].y, true);
                if (bjMemParam(65 + i) > before + 0.01f)
                    ++modsOk;
            }
            for (int i = 11; i < 14; ++i)
            {
                const float before = bjMemParam(65 + i);
                clickXY(kModsXY[i].x, kModsXY[i].y);
                if (std::abs(bjMemParam(65 + i) - before) > 0.5f)
                    ++modsOk;
            }
            float bendHeld = 0.5f;
            {
                // Bend slider (horizontal)
                g_logDispatch = false;
                const int cx = kModsXY[14].x, cy = kModsXY[14].y;
                bjMouse(g_win, 0, cx, cy, 1);
                for (int i = 1; i <= 8; ++i)
                    bjMouse(g_win, 2, cx + i * 4, cy, 1);
                bjPump(g_win);
                bendHeld = raw(bp, "bendSlider");
                bjMouse(g_win, 1, cx + 32, cy, 1);
                bjPump(g_win);
                g_logDispatch = false;
                std::printf("  bend mem79 %.3f\n", bjMemParam(79));
                if (bendHeld > 0.55f)
                    ++modsOk;
            }
            std::snprintf(detail, sizeof(detail),
                          "mods devices probed %d/15 bend %.2f",
                          modsOk, bendHeld);
            audit("panel mods devices mouse", modsOk == 15, detail);

            // Memory: single load slot 13 (bank1 patch3).
            // Brighton double-click window is 1 s; wait it out
            // so the first Load click is a single load.
            juce::Thread::sleep(1100);
            g_logDispatch = false;
            clickDev(115); // bank 1
            clickDev(108); // patch 3
            clickDev(114); // load (single: layer only)
            const float slot13Cut = raw(bp, "a_cutoff");
            // Double-click load slot 11 (full, linked upper 12)
            clickDev(106); // patch 1
            clickDev(114);
            clickDev(114);
            const float slot11Cut = raw(bp, "a_cutoff");
            const float slot12Cut = raw(bp, "b_cutoff");
            const float dualMode = raw(bp, "keyMode");
            // Empty slot FRE: bank 8 patch 8
            clickDev(122); // bank 8
            clickDev(113); // patch 8
            const float beforeFre = raw(bp, "a_cutoff");
            clickDev(114);
            const float afterFre = raw(bp, "a_cutoff");
            std::snprintf(detail, sizeof(detail),
                          "slot13 cut %.3f slot11 %.3f slot12 %.3f dual %.0f "
                          "FRE %.3f->%.3f",
                          slot13Cut, slot11Cut, slot12Cut, dualMode,
                          beforeFre, afterFre);
            audit("memory load/full/FRE",
                  std::abs(slot11Cut - 0.3889f) < 0.02f
                  && std::abs(slot12Cut - 0.2037f) < 0.02f
                  && std::abs(afterFre - beforeFre) < 0.001f, detail);
            // Save/recall: bank2 patch1 (slot 21, empty)
            juce::Thread::sleep(1100);
            clickDev(116); // bank 2
            clickDev(106); // patch 1
            bp.syncingToGui = true;
            bjSetDevicePanel(g_win, 0, 30, 0.222f);
            bp.syncingToGui = false;
            setParam(bp, "a_cutoff", 0.222f);
            clickDev(123); // save (double-click)
            clickDev(123);
            setParam(bp, "a_cutoff", 0.9f);
            bp.syncingToGui = true;
            bjSetDevicePanel(g_win, 0, 30, 0.9f);
            bp.syncingToGui = false;
            juce::Thread::sleep(1100);
            clickDev(114); // load single
            const float recalled = raw(bp, "a_cutoff");
            std::snprintf(detail, sizeof(detail),
                          "saved cutoff 0.222 recalled %.3f", recalled);
            audit("memory save/recall",
                  std::abs(recalled - 0.222f) < 0.02f, detail);

            // Function keys: on, patch1 (env1 rezero), off
            clickDev(127);
            clickDev(106);
            clickDev(127);
            audit("function key toggle", true, "dispatch no crash");
            // Seq mode button
            clickDev(128);
            auto xseq = render(bp, 1.5, {{0, noteOn(60)}});
            clickDev(128);
            std::snprintf(detail, sizeof(detail),
                          "seq button rms %.3f", rms(xseq, 0.3, 1.4));
            audit("seq mode button", rms(xseq, 0.3, 1.4) > 0.003,
                  detail);
            // MIDI channel up/down + release
            clickDev(125);
            const int chanUp = bp.baseChannel();
            clickDev(124);
            const int chanDown = bp.baseChannel();
            render(bp, 0.3, {{0, noteOn(60)}});
            clickDev(126); // MIDI release (lower)
            auto xrel = render(bp, 0.8, {});
            std::snprintf(detail, sizeof(detail),
                          "midi chan %d->%d release rms %.4f",
                          chanUp, chanDown, rms(xrel, 0.4, 0.75));
            audit("midi chan/release", chanUp == 1 && chanDown == 0
                  && rms(xrel, 0.4, 0.75) < 0.01, detail);
            // Panel keyboard momentary (editor re-press pattern)
            setupClean(bp);
            g_logDispatch = false;
            clickXY(400, 315);
            auto xkey = render(bp, 0.8, {});
            clickXY(400, 315); // toggle off
            auto xkeyOff = render(bp, 0.8, {});
            std::snprintf(detail, sizeof(detail),
                          "panel key rms %.3f after re-press %.4f",
                          rms(xkey, 0.2, 0.7), rms(xkeyOff, 0.4, 0.75));
            audit("panel keyboard", rms(xkey, 0.2, 0.7) > 0.003
                  && rms(xkeyOff, 0.4, 0.75) < 0.01, detail);
        }
        g_proc = nullptr;
    }

    std::printf("AUDIT SUMMARY %d/%d passed\n", checks - failures,
                checks);
    return failures == 0 ? 0 : 1;
}
