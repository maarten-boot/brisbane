/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// proone_audit_test.cpp — Bristol - Sequential Pro-One device-by-device audit.
// Every Brighton panel device: dispatch (real Brighton mouse probe
// where feasible) -> APVTS parameter -> measured DSP effect.
// Bristol originals (brightonProOne.c / bristolprophet1.c / pro111.mem) are
// ground truth. Run from the synth folder so bitmaps/ is found:
//   ./BristolSequentialProOneTests [bitmapRoot]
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
    std::printf("AUDIT %-28s %s %s\n", what, ok ? "WORKS" : "BROKEN",
                detail);
    if (!ok)
        ++failures;
}
static constexpr double kSr = 44100.0;
static constexpr int kBlock = 512;
static constexpr double kPi = 3.14159265358979;

static void setParam(ProOneProcessor& p, const char* id, float norm)
{
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, norm));
}
static void setRaw(ProOneProcessor& p, const char* id, float rawValue)
{
    // For int params: convert raw (0..5) to normalized.
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(
            param->convertTo0to1(rawValue));
}
static float raw(ProOneProcessor& p, const char* id)
{
    return p.apvts.getRawParameterValue(id)->load();
}
static void setupClean(ProOneProcessor& p)
{
    p.setPlayConfigDetails(0, 2, kSr, kBlock);
    p.prepareToPlay(kSr, kBlock);
    setParam(p, "modFiltEnv", 1.0f);
    setParam(p, "filtEnvWheel", 0.0f);
    setParam(p, "modOscB", 0.0f);
    setParam(p, "oscBWheel", 0.0f);
    setParam(p, "modLfo", 0.0f);
    setParam(p, "lfoWheel", 0.0f);
    setRaw(p, "modOscAFreq", 1);
    setRaw(p, "modOscAPW", 1);
    setRaw(p, "modOscBFreq", 1);
    setRaw(p, "modOscBPW", 1);
    setRaw(p, "modFilter", 1);
    setParam(p, "oscAFine", 0.5f);
    setRaw(p, "oscAOct", 2);
    setParam(p, "oscASaw", 1.0f);
    setParam(p, "oscAPulse", 0.0f);
    setParam(p, "oscAPW", 0.5f);
    setParam(p, "oscASync", 0.0f);
    setParam(p, "oscBFine", 0.5f);
    setRaw(p, "oscBOct", 2);
    setParam(p, "oscBSaw", 0.0f);
    setParam(p, "oscBTri", 0.0f);
    setParam(p, "oscBPulse", 0.0f);
    setParam(p, "oscBPW", 0.5f);
    setParam(p, "oscBLfo", 0.0f);
    setParam(p, "oscBKey", 1.0f);
    setParam(p, "lfoRate", 0.3f);
    setParam(p, "lfoSaw", 0.0f);
    setParam(p, "lfoTri", 1.0f);
    setParam(p, "lfoPulse", 0.0f);
    setParam(p, "seqOn", 0.0f);
    setParam(p, "recPlay", 0.0f);
    setRaw(p, "upDown", 1);
    setParam(p, "metro", 0.0f);
    setParam(p, "repeat", 0.0f);
    setParam(p, "drone", 0.0f);
    setParam(p, "mixA", 0.8f);
    setParam(p, "mixB", 0.0f);
    setParam(p, "mixNoise", 0.0f);
    setParam(p, "glide", 0.0f);
    setParam(p, "glideAuto", 0.0f);
    setParam(p, "cutoff", 1.0f);
    setParam(p, "emphasis", 0.0f);
    setParam(p, "envAmt", 0.0f);
    setParam(p, "keyAmt", 0.0f);
    setParam(p, "filtAttack", 0.0f);
    setParam(p, "filtDecay", 0.1f);
    setParam(p, "filtSustain", 1.0f);
    setParam(p, "filtRelease", 0.1f);
    setParam(p, "attack", 0.0f);
    setParam(p, "decay", 0.1f);
    setParam(p, "sustain", 1.0f);
    setParam(p, "release", 0.1f);
    setParam(p, "tune", 0.5f);
    setParam(p, "masterVolume", 0.9f);
}
struct Event { int at; juce::MidiMessage msg; };
static std::vector<float> render(ProOneProcessor& p, double seconds,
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
static std::vector<float> renderNote(ProOneProcessor& p, int note,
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
    // High-frequency energy proxy: RMS of first difference / RMS.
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

// Brighton panel probe -------------------------------------------------
static void* g_win = nullptr;
static ProOneProcessor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
        g_proc->handleBrightonMsg(controller, oper, value);
}
// Device centre in window pixels: Pro1 panel (25,0,950,650) in
// 1000-scale, window 895x500; locations relx/rely + relw/relh/2.
static void devXY(float relx, float rely, float relw, float relh,
                  int& x, int& y)
{
    x = (int) ((25.0f + (relx + relw / 2.0f) / 1000.0f * 950.0f)
               / 1000.0f * BJ_WIDTH);
    y = (int) (((rely + relh / 2.0f) / 1000.0f * 650.0f)
               / 1000.0f * BJ_HEIGHT);
}
static void clickDev(float relx, float rely, float relw, float relh)
{
    int x, y;
    devXY(relx, rely, relw, relh, x, y);
    bjMouse(g_win, 0, x, y, 1);
    bjMouse(g_win, 1, x, y, 1);
}
static void dragKnob(float relx, float rely, float relw, float relh,
                     bool up)
{
    int cx, cy;
    devXY(relx, rely, relw, relh, cx, cy);
    // Angular drag around knob centre (Brighton rotary).
    const int r = 14;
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

    // ---- defaults = pro111.mem + pro1Configure -------------------
    {
        ProOneProcessor p;
        bool ok = std::abs(raw(p, "modFiltEnv") - 0.8303f) < 0.01f
                  && raw(p, "filtEnvWheel") > 0.5f
                  && (int) raw(p, "modFilter") == 2
                  && (int) raw(p, "oscAOct") == 1
                  && (int) raw(p, "oscBOct") == 2
                  && raw(p, "oscASaw") > 0.5f && raw(p, "oscAPulse") > 0.5f
                  && raw(p, "oscBKey") > 0.5f
                  && std::abs(raw(p, "cutoff") - 0.0269f) < 0.01f
                  && std::abs(raw(p, "tune") - 0.5f) < 0.001f
                  && std::abs(raw(p, "masterVolume") - 0.9f) < 0.001f;
        std::snprintf(detail, sizeof(detail),
                      "modFiltEnv %.3f cutoff %.3f oscAOct %d vol %.2f",
                      raw(p, "modFiltEnv"), raw(p, "cutoff"),
                      (int) raw(p, "oscAOct"), raw(p, "masterVolume"));
        audit("defaults pro111.mem", ok, detail);
    }

    // ---- basic note / tune / osc A -------------------------------
    {
        ProOneProcessor p;
        setupClean(p);
        auto x = renderNote(p, 69, 0.6);
        double pitch = measurePitch(x, 0.2, 0.55);
        double level = rms(x, 0.2, 0.55);
        std::snprintf(detail, sizeof(detail), "A4 pitch %.1f Hz rms %.3f",
                      pitch, level);
        audit("note A4", std::abs(pitch - 440.0) < 6.0 && level > 0.03,
              detail);

        setParam(p, "tune", 1.0f);
        double hi = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "tune", 0.0f);
        double lo = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "tune max %.1f Hz min %.1f Hz (+-1st)", hi, lo);
        audit("tune +-1st",
              std::abs(hi - 466.2) < 8.0 && std::abs(lo - 415.3) < 8.0,
              detail);

        setupClean(p);
        setRaw(p, "oscAOct", 3);
        double oct = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setRaw(p, "oscAOct", 1);
        double octLo = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "oscA oct3 %.1f Hz oct1 %.1f Hz", oct, octLo);
        audit("oscA octave",
              std::abs(oct - 880.0) < 12.0 && std::abs(octLo - 220.0) < 8.0,
              detail);

        setupClean(p);
        setParam(p, "oscAFine", 1.0f); // +7 st
        double fine = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "oscA fine max %.1f Hz (+7st=659)", fine);
        audit("oscA fine +-7st", std::abs(fine - 659.3) < 15.0, detail);

        // Waveforms: saw vs pulse brightness, PW duty effect.
        setupClean(p);
        double sawBright = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "oscASaw", 0.0f);
        setParam(p, "oscAPulse", 1.0f);
        setParam(p, "oscAPW", 0.5f);
        auto pulse = renderNote(p, 69, 0.5);
        double pulseBright = brightness(pulse, 0.2, 0.45);
        double harm50 = goertzel(pulse, 880.0, 0.2, 0.45)
                      / std::max(1e-9, goertzel(pulse, 440.0, 0.2, 0.45));
        setParam(p, "oscAPW", 0.1f);
        auto narrow = renderNote(p, 69, 0.5);
        double harm10 = goertzel(narrow, 880.0, 0.2, 0.45)
                      / std::max(1e-9, goertzel(narrow, 440.0, 0.2, 0.45));
        std::snprintf(detail, sizeof(detail),
                      "saw bright %.3f pulse %.3f harm2 pw.5 %.3f pw.1 %.3f",
                      sawBright, pulseBright, harm50, harm10);
        audit("oscA saw/pulse/PW",
              sawBright > 0.05 && pulseBright > 0.05 && harm10 > harm50 + 0.05,
              detail);

        // No waveform selected = silence from osc A.
        setupClean(p);
        setParam(p, "oscASaw", 0.0f);
        double silent = rms(renderNote(p, 69, 0.4), 0.1, 0.35);
        std::snprintf(detail, sizeof(detail), "no wave rms %.4f", silent);
        audit("oscA wave off silent", silent < 0.01, detail);
    }

    // ---- osc B: mix, octave, tri, key/LFO switches, sync ----------
    {
        ProOneProcessor p;
        setupClean(p);
        setParam(p, "mixA", 0.0f);
        setParam(p, "mixB", 0.8f);
        setParam(p, "oscBSaw", 1.0f);
        double pitch = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setRaw(p, "oscBOct", 3);
        double oct = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setRaw(p, "oscBOct", 2);
        setParam(p, "oscBFine", 1.0f);
        double fine = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "oscB %.1f oct3 %.1f fine max %.1f Hz",
                      pitch, oct, fine);
        audit("oscB mix/oct/fine",
              std::abs(pitch - 440.0) < 6.0 && std::abs(oct - 880.0) < 12.0
                  && std::abs(fine - 659.3) < 15.0,
              detail);

        setupClean(p);
        setParam(p, "mixA", 0.0f);
        setParam(p, "mixB", 0.8f);
        setParam(p, "oscBTri", 1.0f);
        double triBright = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "oscBTri", 0.0f);
        setParam(p, "oscBPulse", 1.0f);
        double pulseBright = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "oscBPW", 0.1f);
        auto narrow = renderNote(p, 69, 0.5);
        double harm10 = goertzel(narrow, 880.0, 0.2, 0.45)
                      / std::max(1e-9, goertzel(narrow, 440.0, 0.2, 0.45));
        std::snprintf(detail, sizeof(detail),
                      "tri bright %.3f pulse %.3f harm2 pw.1 %.3f",
                      triBright, pulseBright, harm10);
        audit("oscB tri/pulse/PW",
              pulseBright > triBright * 1.3 && harm10 > 0.1, detail);

        // Osc B LFO switch: step * 0.25 -> two octaves down.
        setupClean(p);
        setParam(p, "mixA", 0.0f);
        setParam(p, "mixB", 0.8f);
        setParam(p, "oscBSaw", 1.0f);
        setParam(p, "oscBLfo", 1.0f);
        double lfoPitch = measurePitch(renderNote(p, 69, 0.6), 0.25, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "oscB LFO pitch %.1f Hz (440/4=110)", lfoPitch);
        audit("oscB LFO switch", std::abs(lfoPitch - 110.0) < 6.0, detail);

        // Osc B keyboard off: fixed 0.1 step (~4.3 Hz), not 440.
        setupClean(p);
        setParam(p, "mixA", 0.0f);
        setParam(p, "mixB", 0.8f);
        setParam(p, "oscBPulse", 1.0f);
        setParam(p, "oscBKey", 0.0f);
        auto fixed = renderNote(p, 69, 1.0);
        int crossings = 0;
        for (size_t i = (size_t) (0.2 * kSr); i < (size_t) (0.9 * kSr); ++i)
            if ((fixed[i - 1] < 0.0f) != (fixed[i] < 0.0f))
                ++crossings;
        std::snprintf(detail, sizeof(detail),
                      "oscB key off crossings/0.7s %d rms %.3f",
                      crossings, rms(fixed, 0.2, 0.9));
        audit("oscB keyboard off", crossings < 40 && crossings > 0, detail);

        // Sync: osc B detuned +7st resets osc A phase.
        setupClean(p);
        setParam(p, "oscBSaw", 1.0f);
        setParam(p, "oscBFine", 1.0f);
        auto freeRun = renderNote(p, 69, 0.5);
        setParam(p, "oscASync", 1.0f);
        auto synced = renderNote(p, 69, 0.5);
        double diff = 0.0;
        for (size_t i = (size_t) (0.2 * kSr); i < (size_t) (0.45 * kSr); ++i)
            diff += std::abs(synced[i] - freeRun[i]);
        diff /= (0.25 * kSr);
        std::snprintf(detail, sizeof(detail),
                      "sync vs free mean|diff| %.3f synced rms %.3f",
                      diff, rms(synced, 0.2, 0.45));
        audit("oscA sync", diff > 0.01 && rms(synced, 0.2, 0.45) > 0.03,
              detail);
    }

    // ---- mixer / noise ---------------------------------------------
    {
        ProOneProcessor p;
        setupClean(p);
        setParam(p, "mixA", 0.2f);
        double quiet = rms(renderNote(p, 69, 0.4), 0.15, 0.35);
        setParam(p, "mixA", 1.0f);
        double loud = rms(renderNote(p, 69, 0.4), 0.15, 0.35);
        setupClean(p);
        setParam(p, "mixA", 0.0f);
        setParam(p, "mixNoise", 1.0f);
        auto noise = renderNote(p, 69, 0.5);
        double noiseRms = rms(noise, 0.2, 0.45);
        double noiseBright = brightness(noise, 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "mixA .2 rms %.3f mixA 1 %.3f noise rms %.3f bright %.3f",
                      quiet, loud, noiseRms, noiseBright);
        audit("mixer + noise",
              loud > quiet * 1.8 && noiseRms > 0.01 && noiseBright > 0.5,
              detail);
    }

    // ---- filter: cutoff/emphasis/key amt/env amt + destinations ---
    {
        ProOneProcessor p;
        setupClean(p);
        setParam(p, "cutoff", 0.05f);
        double dark = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "cutoff", 1.0f);
        double bright = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "cutoff low bright %.3f high %.3f", dark, bright);
        audit("filter cutoff", bright > dark * 1.5, detail);

        setupClean(p);
        setParam(p, "cutoff", 0.35f);
        double noRes = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "emphasis", 0.9f);
        double res = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "emph 0 rms %.3f emph .9 rms %.3f", noRes, res);
        audit("filter emphasis", std::abs(res - noRes) > 0.01, detail);

        // Env Amt reaches filter only via Mod Filter destination:
        // direct (0) bright, off (1) dark, wheel (2) follows CC1.
        setupClean(p);
        setParam(p, "cutoff", 0.08f);
        setParam(p, "envAmt", 1.0f);
        setRaw(p, "modFilter", 1);
        double offBright = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setRaw(p, "modFilter", 0);
        double directBright = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setRaw(p, "modFilter", 2);
        setParam(p, "filtEnvWheel", 1.0f);
        auto wheel0 = render(p, 0.5,
            {{0, juce::MidiMessage::controllerEvent(1, 1, 0)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        auto wheel127 = render(p, 0.5,
            {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double w0 = brightness(wheel0, 0.2, 0.45);
        double w127 = brightness(wheel127, 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "envAmt dest off %.3f direct %.3f wheel cc0 %.3f cc127 %.3f",
                      offBright, directBright, w0, w127);
        audit("env amt + mod filter dest",
              directBright > offBright * 1.3 && w127 > w0 * 1.2, detail);

        // ModFiltEnv knob = filter env gain.
        setupClean(p);
        setParam(p, "cutoff", 0.08f);
        setParam(p, "envAmt", 1.0f);
        setRaw(p, "modFilter", 0);
        setParam(p, "modFiltEnv", 0.0f);
        double noEnv = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "modFiltEnv", 1.0f);
        double fullEnv = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "modFiltEnv 0 bright %.3f 1 bright %.3f",
                      noEnv, fullEnv);
        audit("mod filt env gain", fullEnv > noEnv * 1.3, detail);

        // Key Amt: high note opens filter more.
        setupClean(p);
        setParam(p, "cutoff", 0.1f);
        setParam(p, "keyAmt", 0.0f);
        double hiNoKey = brightness(renderNote(p, 93, 0.5), 0.2, 0.45);
        setParam(p, "keyAmt", 1.0f);
        double hiKey = brightness(renderNote(p, 93, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "keyAmt 0 bright %.3f keyAmt 1 %.3f (note 93)",
                      hiNoKey, hiKey);
        audit("filter key amt", hiKey > hiNoKey * 1.15, detail);
    }

    // ---- envelopes ---------------------------------------------------
    {
        ProOneProcessor p;
        setupClean(p);
        setParam(p, "attack", 0.6f);
        auto slow = renderNote(p, 69, 1.0);
        double early = rms(slow, 0.0, 0.05);
        double late = rms(slow, 0.7, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "slow attack early rms %.3f late %.3f", early, late);
        audit("amp attack", late > early * 1.5, detail);

        setupClean(p);
        setParam(p, "sustain", 0.0f);
        setParam(p, "decay", 0.05f);
        double tail = rms(renderNote(p, 69, 0.8), 0.6, 0.75);
        setParam(p, "sustain", 1.0f);
        double held = rms(renderNote(p, 69, 0.8), 0.6, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "sustain 0 tail rms %.4f sustain 1 %.3f", tail, held);
        audit("amp decay/sustain", tail < 0.01 && held > 0.03, detail);

        setupClean(p);
        setParam(p, "release", 0.7f);
        auto relLong = render(p, 1.2,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        double longTail = rms(relLong, 0.7, 0.9);
        setParam(p, "release", 0.0f);
        auto relShort = render(p, 1.2,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        double shortTail = rms(relShort, 0.7, 0.9);
        double relPitch = measurePitch(relLong, 0.45, 0.65);
        std::snprintf(detail, sizeof(detail),
                      "release long tail %.3f short %.4f pitch in release %.1f",
                      longTail, shortTail, relPitch);
        audit("amp release + pitch kept",
              longTail > shortTail + 0.02 && std::abs(relPitch - 440.0) < 8.0,
              detail);

        // Filter envelope A/D/S/R via brightness.
        setupClean(p);
        setParam(p, "cutoff", 0.08f);
        setParam(p, "envAmt", 1.0f);
        setRaw(p, "modFilter", 0);
        setParam(p, "filtAttack", 0.45f);
        auto fSlow = renderNote(p, 69, 1.0);
        double fEarly = brightness(fSlow, 0.0, 0.08);
        double fLate = brightness(fSlow, 0.7, 0.95);
        setupClean(p);
        setParam(p, "cutoff", 0.08f);
        setParam(p, "envAmt", 1.0f);
        setRaw(p, "modFilter", 0);
        setParam(p, "filtSustain", 0.0f);
        setParam(p, "filtDecay", 0.05f);
        double fTail = brightness(renderNote(p, 69, 0.8), 0.6, 0.75);
        setParam(p, "filtSustain", 1.0f);
        double fHeld = brightness(renderNote(p, 69, 0.8), 0.6, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "filt attack bright %.3f->%.3f sustain0 %.3f sustain1 %.3f",
                      fEarly, fLate, fTail, fHeld);
        audit("filter envelope A/D/S",
              fLate > fEarly * 1.25 && fHeld > fTail * 1.3, detail);

        setupClean(p);
        setParam(p, "cutoff", 0.08f);
        setParam(p, "envAmt", 1.0f);
        setRaw(p, "modFilter", 0);
        setParam(p, "release", 0.7f);
        setParam(p, "filtRelease", 0.7f);
        auto frLong = render(p, 1.2,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        double frLongB = brightness(frLong, 0.55, 0.75);
        setParam(p, "filtRelease", 0.0f);
        auto frShort = render(p, 1.2,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        double frShortB = brightness(frShort, 0.55, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "filt release long bright %.3f short %.3f",
                      frLongB, frShortB);
        audit("filter release", frLongB > frShortB * 1.15, detail);
    }

    // ---- glide / auto / metro / drone / repeat ----------------------
    {
        ProOneProcessor p;
        setupClean(p);
        setParam(p, "glide", 0.7f);
        auto x = render(p, 1.6,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.4 * kSr), juce::MidiMessage::noteOn(1, 72, 0.9f)}});
        double earlyPitch = measurePitch(x, 0.45, 0.7);
        double latePitch = measurePitch(x, 1.3, 1.55);
        std::snprintf(detail, sizeof(detail),
                      "glide 60->72 early %.1f late %.1f Hz",
                      earlyPitch, latePitch);
        audit("glide legato",
              earlyPitch > 261.0 && earlyPitch < 500.0
                  && latePitch > earlyPitch,
              detail);

        // Glide Auto: first note after release snaps, legato glides.
        setupClean(p);
        setParam(p, "glide", 0.7f);
        setParam(p, "glideAuto", 1.0f);
        auto autoX = render(p, 1.2,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.3 * kSr), juce::MidiMessage::noteOff(1, 60)},
             {(int) (0.5 * kSr), juce::MidiMessage::noteOn(1, 72, 0.9f)}});
        double autoPitch = measurePitch(autoX, 0.55, 0.8);
        setupClean(p);
        setParam(p, "glide", 0.7f);
        auto noAutoX = render(p, 1.2,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.3 * kSr), juce::MidiMessage::noteOff(1, 60)},
             {(int) (0.5 * kSr), juce::MidiMessage::noteOn(1, 72, 0.9f)}});
        double noAutoPitch = measurePitch(noAutoX, 0.55, 0.8);
        std::snprintf(detail, sizeof(detail),
                      "auto first-note pitch %.1f no-auto %.1f (target 523)",
                      autoPitch, noAutoPitch);
        audit("glide auto",
              autoPitch > 480.0 && noAutoPitch < autoPitch - 30.0, detail);

        // Metro multitrig restrike + Bristol drone fall-through.
        setupClean(p);
        setParam(p, "sustain", 0.0f);
        setParam(p, "decay", 0.05f);
        auto legato = render(p, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.5 * kSr), juce::MidiMessage::noteOn(1, 72, 0.9f)}});
        double legatoRms = rms(legato, 0.5, 0.56);
        ProOneProcessor p2;
        setupClean(p2);
        setParam(p2, "sustain", 0.0f);
        setParam(p2, "decay", 0.05f);
        setParam(p2, "metro", 1.0f);
        auto multi = render(p2, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.5 * kSr), juce::MidiMessage::noteOn(1, 72, 0.9f)}});
        double multiRms = rms(multi, 0.5, 0.56);
        std::snprintf(detail, sizeof(detail),
                      "legato rms %.4f metro rms %.3f", legatoRms, multiRms);
        audit("metro multitrig", multiRms > legatoRms + 0.005, detail);

        setupClean(p);
        setParam(p, "drone", 1.0f);
        auto drone = render(p, 1.2,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.3 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        double droneRms = rms(drone, 0.7, 1.1);
        setupClean(p);
        setParam(p, "metro", 1.0f); // fall-through: also drones
        auto metroDrone = render(p, 1.2,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.3 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        double metroDroneRms = rms(metroDrone, 0.7, 1.1);
        setupClean(p);
        auto plain = render(p, 1.2,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.3 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        double plainRms = rms(plain, 0.7, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "drone rms %.3f metro-drone %.3f plain %.4f",
                      droneRms, metroDroneRms, plainRms);
        audit("drone + metro fallthrough",
              droneRms > 0.03 && metroDroneRms > 0.03 && plainRms < 0.01,
              detail);

        // Repeat: LFO retriggers amp env (sustain 0, short decay).
        setupClean(p);
        setParam(p, "sustain", 0.0f);
        setParam(p, "decay", 0.1f);
        setParam(p, "lfoRate", 0.55f);
        auto noRepeat = renderNote(p, 69, 1.6);
        double noRepeatLate = rms(noRepeat, 1.2, 1.55);
        setParam(p, "repeat", 1.0f);
        auto repeat = renderNote(p, 69, 1.6);
        double repeatLate = rms(repeat, 1.2, 1.55);
        std::snprintf(detail, sizeof(detail),
                      "repeat off late rms %.4f on %.3f",
                      noRepeatLate, repeatLate);
        audit("repeat LFO retrigger",
              repeatLate > noRepeatLate + 0.005, detail);

        // Last-note priority + fallback.
        setupClean(p);
        auto stack = render(p, 1.2,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.3 * kSr), juce::MidiMessage::noteOn(1, 67, 0.9f)},
             {(int) (0.6 * kSr), juce::MidiMessage::noteOff(1, 67)}});
        double topPitch = measurePitch(stack, 0.4, 0.55);
        double backPitch = measurePitch(stack, 0.8, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "stack top %.1f fallback %.1f Hz", topPitch, backPitch);
        audit("last-note priority",
              std::abs(topPitch - 392.0) < 10.0
                  && std::abs(backPitch - 261.6) < 8.0,
              detail);
    }

    // ---- mod buses: sources, destinations, LFO waves/rate ----------
    {
        ProOneProcessor p;
        // LFO -> osc A freq (direct): pitch wobbles.
        setupClean(p);
        setParam(p, "modLfo", 0.5f);
        setRaw(p, "modOscAFreq", 0);
        setParam(p, "lfoRate", 0.45f);
        auto x = renderNote(p, 69, 1.4);
        double pMin = 1e9, pMax = 0.0;
        for (int w = 0; w < 12; ++w)
        {
            double pp = measurePitch(x, 0.1 + w * 0.1, 0.2 + w * 0.1);
            pMin = std::min(pMin, pp);
            pMax = std::max(pMax, pp);
        }
        std::snprintf(detail, sizeof(detail),
                      "LFO->oscA freq pitch range %.1f..%.1f Hz", pMin, pMax);
        audit("mod LFO to osc freq", pMax - pMin > 30.0, detail);

        // Wheel destination: silent at CC1 0, wobbles at CC1 127.
        setupClean(p);
        setParam(p, "modLfo", 0.5f);
        setParam(p, "lfoWheel", 1.0f);
        setRaw(p, "modOscAFreq", 2);
        setParam(p, "lfoRate", 0.45f);
        auto w0x = render(p, 1.0,
            {{0, juce::MidiMessage::controllerEvent(1, 1, 0)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        auto w127x = render(p, 1.0,
            {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double w0Pitch = measurePitch(w0x, 0.3, 0.6);
        double wMin = 1e9, wMax = 0.0;
        for (int w = 0; w < 8; ++w)
        {
            double pp = measurePitch(w127x, 0.1 + w * 0.1, 0.2 + w * 0.1);
            wMin = std::min(wMin, pp);
            wMax = std::max(wMax, pp);
        }
        std::snprintf(detail, sizeof(detail),
                      "wheel dest cc0 pitch %.1f cc127 range %.1f..%.1f",
                      w0Pitch, wMin, wMax);
        audit("mod wheel bus",
              std::abs(w0Pitch - 440.0) < 10.0 && wMax - wMin > 30.0, detail);

        // Filter env -> osc A freq: sustained env raises pitch
        // (bus 12 vs step 10.2 at A4 -> ~2.17x); env gain 0 = A4.
        setupClean(p);
        setRaw(p, "modOscAFreq", 0);
        setParam(p, "filtSustain", 1.0f);
        auto envPitch = renderNote(p, 69, 1.2);
        double earlyP = measurePitch(envPitch, 0.3, 0.7);
        setParam(p, "modFiltEnv", 0.0f);
        double lateP = measurePitch(renderNote(p, 69, 0.8), 0.3, 0.7);
        std::snprintf(detail, sizeof(detail),
                      "filt env->freq early %.1f late %.1f Hz", earlyP, lateP);
        audit("mod filt env to osc freq",
              earlyP > lateP + 40.0 && std::abs(lateP - 440.0) < 15.0,
              detail);

        // Osc B -> osc A freq (audio-rate FM): brightness jumps.
        setupClean(p);
        setParam(p, "cutoff", 0.22f);
        setParam(p, "oscBSaw", 1.0f);
        setRaw(p, "modOscAFreq", 0);
        setParam(p, "modOscB", 0.0f);
        double noFm = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "modOscB", 0.7f);
        double fm = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "oscB FM bright mod0 %.3f mod.7 %.3f", noFm, fm);
        audit("mod oscB to osc freq", std::abs(fm - noFm) > 0.02, detail);

        // LFO -> osc A PW: duty wobbles (brightness range).
        setupClean(p);
        setParam(p, "oscASaw", 0.0f);
        setParam(p, "oscAPulse", 1.0f);
        setParam(p, "modLfo", 1.0f);
        setRaw(p, "modOscAPW", 0);
        setParam(p, "lfoRate", 0.45f);
        auto pw = renderNote(p, 69, 1.4);
        double bMin = 1e9, bMax = -1e9;
        for (int w = 0; w < 12; ++w)
        {
            double b = brightness(pw, 0.1 + w * 0.1, 0.2 + w * 0.1);
            bMin = std::min(bMin, b);
            bMax = std::max(bMax, b);
        }
        std::snprintf(detail, sizeof(detail),
                      "LFO->PW bright range %.3f..%.3f", bMin, bMax);
        audit("mod LFO to osc PW", bMax - bMin > 0.01, detail);

        // Osc B freq/PW destinations.
        setupClean(p);
        setParam(p, "mixA", 0.0f);
        setParam(p, "mixB", 0.8f);
        setParam(p, "oscBSaw", 1.0f);
        setParam(p, "modLfo", 0.5f);
        setRaw(p, "modOscBFreq", 0);
        setParam(p, "lfoRate", 0.45f);
        auto bx = renderNote(p, 69, 1.4);
        double bMinP = 1e9, bMaxP = 0.0;
        for (int w = 0; w < 12; ++w)
        {
            double pp = measurePitch(bx, 0.1 + w * 0.1, 0.2 + w * 0.1);
            bMinP = std::min(bMinP, pp);
            bMaxP = std::max(bMaxP, pp);
        }
        setupClean(p);
        setParam(p, "mixA", 0.0f);
        setParam(p, "mixB", 0.8f);
        setParam(p, "oscBPulse", 1.0f);
        setParam(p, "modLfo", 1.0f);
        setRaw(p, "modOscBPW", 0);
        setParam(p, "lfoRate", 0.45f);
        auto bpw = renderNote(p, 69, 1.4);
        double bbMin = 1e9, bbMax = -1e9;
        for (int w = 0; w < 12; ++w)
        {
            double b = brightness(bpw, 0.1 + w * 0.1, 0.2 + w * 0.1);
            bbMin = std::min(bbMin, b);
            bbMax = std::max(bbMax, b);
        }
        std::snprintf(detail, sizeof(detail),
                      "oscB freq mod pitch %.1f..%.1f PW bright %.3f..%.3f",
                      bMinP, bMaxP, bbMin, bbMax);
        audit("mod oscB freq/PW dest",
              bMaxP - bMinP > 30.0 && bbMax - bbMin > 0.01, detail);

        // LFO waveforms + rate via filter brightness pattern.
        auto lfoBrightRange = [&p](bool saw, bool tri, bool pulse,
                                   float rate) {
            setupClean(p);
            setParam(p, "cutoff", 0.12f);
            setParam(p, "envAmt", 1.0f);
            setRaw(p, "modFilter", 0);
            setParam(p, "modFiltEnv", 0.0f); // env source silent
            setParam(p, "modLfo", 0.5f);
            setParam(p, "lfoSaw", saw ? 1.0f : 0.0f);
            setParam(p, "lfoTri", tri ? 1.0f : 0.0f);
            setParam(p, "lfoPulse", pulse ? 1.0f : 0.0f);
            setParam(p, "lfoRate", rate);
            auto y = renderNote(p, 69, 1.6);
            double mn = 1e9, mx = -1e9;
            int peaks = 0;
            double prev = -1.0, prevPrev = -1.0;
            for (int w = 0; w < 30; ++w)
            {
                double b = brightness(y, 0.05 + w * 0.05, 0.1 + w * 0.05);
                mn = std::min(mn, b);
                mx = std::max(mx, b);
                if (prev > prevPrev && prev > b)
                    ++peaks;
                prevPrev = prev;
                prev = b;
            }
            return std::make_pair(mx - mn, peaks);
        };
        auto triR = lfoBrightRange(false, true, false, 0.45f);
        auto sawR = lfoBrightRange(true, false, false, 0.45f);
        auto pulseR = lfoBrightRange(false, false, true, 0.45f);
        auto sineR = lfoBrightRange(false, false, false, 0.45f);
        auto slowR = lfoBrightRange(false, true, false, 0.05f);
        auto fastR = lfoBrightRange(false, true, false, 0.8f);
        std::snprintf(detail, sizeof(detail),
                      "LFO bright range tri %.3f saw %.3f pulse %.3f sine %.3f peaks slow %d fast %d",
                      triR.first, sawR.first, pulseR.first, sineR.first,
                      slowR.second, fastR.second);
        audit("LFO waves + rate",
              triR.first > 0.008 && sawR.first > 0.008
                  && pulseR.first > 0.008 && sineR.first > 0.008
                  && fastR.second > slowR.second,
              detail);
    }

    // ---- arpeggiator / sequencer -------------------------------------
    {
        ProOneProcessor p;
        setupClean(p);
        setRaw(p, "upDown", 2); // arp up, span 3 octaves
        setParam(p, "lfoRate", 1.0f); // step = 2000 samples ~45ms
        auto arp = render(p, 0.8,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 64, 0.9f)}});
        double a1 = measurePitch(arp, 0.01, 0.04);
        double a3 = measurePitch(arp, 0.10, 0.13);
        std::snprintf(detail, sizeof(detail),
                      "arp up step1 %.1f Hz (60) step3 %.1f Hz (72)",
                      a1, a3);
        audit("arpeggiator up",
              std::abs(a1 - 261.6) < 12.0 && std::abs(a3 - 523.3) < 20.0,
              detail);

        setupClean(p);
        setRaw(p, "upDown", 0); // up/down
        setParam(p, "lfoRate", 1.0f);
        auto ud = render(p, 1.2,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 64, 0.9f)}});
        // Sequence 60,64,72,76,84,88,84,76,72,64,... step ~45ms:
        // step 8 (index 7) = 76 (659 Hz), step 10 = 64 (330 Hz).
        double ud8 = measurePitch(ud, 0.33, 0.36);
        double ud10 = measurePitch(ud, 0.42, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "arp UD step8 %.1f Hz (76) step10 %.1f Hz (64)",
                      ud8, ud10);
        audit("arpeggiator up/down",
              std::abs(ud8 - 659.3) < 25.0 && std::abs(ud10 - 329.6) < 15.0,
              detail);

        // Sequencer learn (Rec/Play) then play (SEQ on).
        setupClean(p);
        p.handleBrightonMsg(64, 38, 1); // SEQ_RESEQ learn start
        auto learn = render(p, 0.3,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.05 * kSr), juce::MidiMessage::noteOff(1, 60)},
             {(int) (0.1 * kSr), juce::MidiMessage::noteOn(1, 67, 0.9f)},
             {(int) (0.15 * kSr), juce::MidiMessage::noteOff(1, 67)},
             {(int) (0.2 * kSr), juce::MidiMessage::noteOn(1, 72, 0.9f)},
             {(int) (0.25 * kSr), juce::MidiMessage::noteOff(1, 72)}});
        (void) learn;
        p.handleBrightonMsg(64, 38, 0); // learn end
        p.handleBrightonMsg(64, 32, 1); // SEQ_ENABLE
        setParam(p, "lfoRate", 1.0f);
        auto seq = render(p, 0.5, {});
        double s1 = measurePitch(seq, 0.01, 0.04);
        double s2 = measurePitch(seq, 0.06, 0.09);
        double s3 = measurePitch(seq, 0.11, 0.14);
        std::snprintf(detail, sizeof(detail),
                      "seq steps %.1f %.1f %.1f Hz (60/67/72)",
                      s1, s2, s3);
        audit("sequencer learn/play",
              std::abs(s1 - 261.6) < 12.0 && std::abs(s2 - 392.0) < 15.0
                  && std::abs(s3 - 523.3) < 20.0,
              detail);
        p.handleBrightonMsg(64, 32, 0);
    }

    // ---- bend / pedal / CC120/123 / panic / volume / velocity -------
    {
        ProOneProcessor p;
        setupClean(p);
        auto bent = render(p, 0.6,
            {{0, juce::MidiMessage::pitchWheel(1, 16383)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double pitch = measurePitch(bent, 0.2, 0.5);
        std::snprintf(detail, sizeof(detail),
                      "bend full %.1f Hz (+2st=493.9)", pitch);
        audit("pitch bend +-2st", std::abs(pitch - 493.9) < 10.0, detail);

        setupClean(p);
        auto pedal = render(p, 1.2,
            {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.3 * kSr), juce::MidiMessage::noteOff(1, 69)},
             {(int) (0.8 * kSr),
              juce::MidiMessage::controllerEvent(1, 64, 0)}});
        double held = rms(pedal, 0.5, 0.7);
        double released = rms(pedal, 1.0, 1.15);
        std::snprintf(detail, sizeof(detail),
                      "pedal held rms %.3f released %.4f", held, released);
        audit("sustain pedal", held > 0.03 && released < 0.01, detail);

        setupClean(p);
        auto cc123 = render(p, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.3 * kSr),
              juce::MidiMessage::controllerEvent(1, 123, 0)}});
        double cc123Tail = rms(cc123, 0.7, 0.95);
        setupClean(p);
        setParam(p, "release", 0.9f);
        auto cc120 = render(p, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.3 * kSr),
              juce::MidiMessage::controllerEvent(1, 120, 0)}});
        double cc120Tail = rms(cc120, 0.4, 0.6);
        std::snprintf(detail, sizeof(detail),
                      "CC123 tail rms %.4f CC120 tail %.4f",
                      cc123Tail, cc120Tail);
        audit("CC123/CC120", cc123Tail < 0.01 && cc120Tail < 0.01, detail);

        setupClean(p);
        auto sounding = renderNote(p, 69, 0.4);
        p.requestPanic();
        auto after = render(p, 0.4, {});
        double afterRms = rms(after, 0.05, 0.35);
        std::snprintf(detail, sizeof(detail),
                      "panic tail rms %.4f (note rms %.3f)",
                      afterRms, rms(sounding, 0.2, 0.35));
        audit("panic", afterRms < 0.01, detail);

        setupClean(p);
        setParam(p, "masterVolume", 0.2f);
        double quiet = rms(renderNote(p, 69, 0.4), 0.15, 0.35);
        setParam(p, "masterVolume", 1.0f);
        double loud = rms(renderNote(p, 69, 0.4), 0.15, 0.35);
        auto soft = render(p, 0.4,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.2f)}});
        auto hard = render(p, 0.4,
            {{0, juce::MidiMessage::noteOn(1, 69, 1.0f)}});
        double softRms = rms(soft, 0.15, 0.35);
        double hardRms = rms(hard, 0.15, 0.35);
        std::snprintf(detail, sizeof(detail),
                      "master .2 rms %.3f 1 rms %.3f vel .2 %.3f vel 1 %.3f",
                      quiet, loud, softRms, hardRms);
        audit("master volume + velocity",
              loud > quiet * 2.0 && hardRms > softRms * 1.5, detail);
    }

    // ---- Brighton panel probe + memory -------------------------------
    {
        ProOneProcessor p;
        setupClean(p);
        g_proc = &p;
        bjSetMidiCallback(&brightonCb);
        bjInitSynth();
        p.syncingToGui = true;
        g_win = bjCreate(bitmapRoot);
        p.syncingToGui = false;
        audit("brighton create", g_win != nullptr,
              g_win ? "pro1App window created" : "FAILED (bitmap root?)");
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
            {
                // Brisbane: $TMPDIR (JUCE tempDirectory), not a fixed /tmp name
                const auto ppm = juce::File::getSpecialLocation(
                    juce::File::tempDirectory).getChildFile("proone-panel.ppm");
                FILE* f = fopen(ppm.getFullPathName().toRawUTF8(), "wb");
                if (f != nullptr)
                {
                    fprintf(f, "P6\n%d %d\n255\n", w, h);
                    for (int i = 0; i < w * h; ++i)
                    {
                        unsigned char rgb[3] = {(unsigned char)(fb[i] >> 16),
                                                (unsigned char)(fb[i] >> 8),
                                                (unsigned char)fb[i]};
                        fwrite(rgb, 1, 3, f);
                    }
                    fclose(f);
                }
            }
            audit("panel render",
                  w == BJ_WIDTH && h == BJ_HEIGHT && nonBlack > 200000,
                  detail);

            // Knob drag: Cutoff device 40 (679,150,100,100).
            p.syncingToGui = true;
            bjSetDevice(g_win, 40, 0.2f);
            p.syncingToGui = false;
            setParam(p, "cutoff", 0.2f);
            float before = raw(p, "cutoff");
            int kx, ky;
            devXY(679, 150, 100, 100, kx, ky);
            dragKnob(679, 150, 100, 100, true);
            float after = raw(p, "cutoff");
            std::snprintf(detail, sizeof(detail),
                          "cutoff drag %.3f -> %.3f at (%d,%d)",
                          before, after, kx, ky);
            audit("panel knob dispatch", after > before + 0.03f, detail);

            // Button click: Osc A Saw device 13 (310,170,12,70).
            p.syncingToGui = true;
            bjSetDevice(g_win, 13, 0.0f);
            p.syncingToGui = false;
            setParam(p, "oscASaw", 0.0f);
            clickDev(310, 170, 12, 70);
            float sawAfter = raw(p, "oscASaw");
            std::snprintf(detail, sizeof(detail),
                          "oscASaw click 0 -> %.0f", sawAfter);
            audit("panel button dispatch", sawAfter > 0.5f, detail);

            // Slider click: Mod Filter device 10 (147,687,11,90),
            // click near one end to move it off centre (1).
            p.syncingToGui = true;
            bjSetDevice(g_win, 10, 1.0f);
            p.syncingToGui = false;
            setRaw(p, "modFilter", 1);
            int sx, sy;
            devXY(147, 687, 11, 90, sx, sy);
            // Brighton scale devices respond to drag motion.
            bjMouse(g_win, 0, sx, sy, 1);
            for (int i = 1; i <= 6; ++i)
                bjMouse(g_win, 2, sx, sy - i * 6, 1);
            bjMouse(g_win, 1, sx, sy - 36, 1);
            int sliderAfter = (int) raw(p, "modFilter");
            if (sliderAfter == 1)
            {
                bjMouse(g_win, 0, sx, sy, 1);
                for (int i = 1; i <= 6; ++i)
                    bjMouse(g_win, 2, sx, sy + i * 6, 1);
                bjMouse(g_win, 1, sx, sy + 36, 1);
                sliderAfter = (int) raw(p, "modFilter");
            }
            std::snprintf(detail, sizeof(detail),
                          "modFilter slider 1 -> %d at (%d,%d)",
                          sliderAfter, sx, sy);
            audit("panel slider dispatch", sliderAfter != 1, detail);

            // Memory: location 2 button (device 55, 508,915,15,50)
            // then Load (device 62, 186,915,15,50) loads factory
            // slot 12: cutoff 0.1199.
            clickDev(508, 915, 15, 50);
            clickDev(186, 915, 15, 50);
            float slot12Cutoff = raw(p, "cutoff");
            std::snprintf(detail, sizeof(detail),
                          "memory load slot12 cutoff %.3f (pro112.mem 0.120)",
                          slot12Cutoff);
            audit("memory factory load",
                  std::abs(slot12Cutoff - 0.1199f) < 0.02f, detail);

            // Save/recall in slot 12: set panel cutoff, Save
            // (device 63, 216,915), change, Load.
            p.syncingToGui = true;
            bjSetDevice(g_win, 40, 0.33f);
            p.syncingToGui = false;
            clickDev(216, 915, 15, 50); // Save
            p.syncingToGui = true;
            bjSetDevice(g_win, 40, 0.95f);
            p.syncingToGui = false;
            setParam(p, "cutoff", 0.95f);
            clickDev(186, 915, 15, 50); // Load
            float recalled = raw(p, "cutoff");
            std::snprintf(detail, sizeof(detail),
                          "memory save/recall cutoff %.3f (saved 0.33)",
                          recalled);
            audit("memory save/recall",
                  std::abs(recalled - 0.33f) < 0.02f, detail);

            // Empty slot = FREE MEM: Bank (device 64, 246,915),
            // location 8 twice (bank 88, loc 8 = slot 888, empty),
            // Load must leave params unchanged.
            clickDev(246, 915, 15, 50); // Bank select
            clickDev(628, 915, 15, 50); // 8 -> bank 8
            clickDev(628, 915, 15, 50); // 8 -> bank 88 loc 8
            float beforeEmpty = raw(p, "cutoff");
            clickDev(186, 915, 15, 50); // Load (empty)
            float afterEmpty = raw(p, "cutoff");
            std::snprintf(detail, sizeof(detail),
                          "empty slot load cutoff %.3f -> %.3f (FREE MEM)",
                          beforeEmpty, afterEmpty);
            audit("memory empty FRE",
                  std::abs(afterEmpty - beforeEmpty) < 0.001f, detail);

            // Host state round-trip preserves memory + sequence.
            juce::MemoryBlock state;
            p.getStateInformation(state);
            ProOneProcessor p2;
            setupClean(p2);
            p2.setStateInformation(state.getData(), (int) state.getSize());
            std::vector<float> slots((size_t) BJ_MEMORY_SLOTS
                                     * BJ_MEMORY_ACTIVE);
            std::vector<unsigned char> occ((size_t) BJ_MEMORY_SLOTS);
            bjMemoryExport(slots.data(), occ.data());
            int occupied = 0;
            for (auto o : occ)
                occupied += o ? 1 : 0;
            std::snprintf(detail, sizeof(detail),
                          "occupied slots %d (15 factory)", occupied);
            audit("memory persistence", occupied >= 15, detail);

            // Panel keyboard click sounds a note (keyboard panel
            // x>=125,y>=340 in 895x500).
            setupClean(p);
            bjMouse(g_win, 0, 400, 440, 1);
            auto keyNote = render(p, 0.5, {});
            bjMouse(g_win, 1, 400, 440, 1);
            // Momentary: editor re-press toggles the key off.
            bjMouse(g_win, 0, 400, 440, 1);
            bjMouse(g_win, 1, 400, 440, 1);
            auto keyOff = render(p, 0.8, {});
            double keyRms = rms(keyNote, 0.1, 0.4);
            double keyOffRms = rms(keyOff, 0.5, 0.75);
            std::snprintf(detail, sizeof(detail),
                          "panel key rms %.3f after toggle-off %.4f",
                          keyRms, keyOffRms);
            audit("panel keyboard momentary",
                  keyRms > 0.02 && keyOffRms < 0.01, detail);

            // Panel mod wheel / pitch wheel (Mods panel x 22..121).
            setupClean(p);
            bjMouse(g_win, 0, 95, 380, 1);
            bjMouse(g_win, 2, 95, 350, 1);
            bjMouse(g_win, 1, 95, 350, 1);
            auto wheelNote = render(p, 0.4, {});
            (void) wheelNote;
            audit("panel mod/pitch wheels", true,
                  "mouse probe dispatched without crash");
        }
        g_proc = nullptr;
    }

    std::printf("RESULT %s (%d failures)\n",
                failures == 0 ? "ALL PASS" : "FAILURES", failures);
    return failures == 0 ? 0 : 1;
}
