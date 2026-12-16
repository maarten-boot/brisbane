/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// mini_audit_test.cpp — Bristol - Moog Minimoog device-by-device audit.
// Every Brighton panel device: dispatch (real Brighton mouse probe
// where feasible) -> APVTS parameter -> measured DSP effect.
// Bristol originals (brightonMini.c / bristolmm.c / mini0.mem) are
// ground truth. Run from the synth folder so bitmaps/ is found:
//   ./BristolMoogMinimoogTests [bitmapRoot]
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/BrightonBridge.h"
#include "../Source/BitmapManifest.h"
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

static void setParam(MiniProcessor& p, const char* id, float norm)
{
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, norm));
}
static void setRaw(MiniProcessor& p, const char* id, float rawValue)
{
    // For int params: convert raw (0..5) to normalized.
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(
            param->convertTo0to1(rawValue));
}
static float raw(MiniProcessor& p, const char* id)
{
    return p.apvts.getRawParameterValue(id)->load();
}
static void setupClean(MiniProcessor& p)
{
    p.setPlayConfigDetails(0, 2, kSr, kBlock);
    p.prepareToPlay(kSr, kBlock);
    setParam(p, "power", 1.0f);
    setParam(p, "a440", 0.0f);
    setParam(p, "tune", 0.5f);
    setParam(p, "glide", 0.0f);
    setParam(p, "modMix", 0.0f);
    setRaw(p, "osc1Transpose", 2);
    setRaw(p, "osc2Transpose", 2);
    setRaw(p, "osc3Transpose", 2);
    setParam(p, "osc2Tune", 0.5f);
    setParam(p, "osc3Tune", 0.5f);
    setRaw(p, "osc1Wave", 3);
    setRaw(p, "osc2Wave", 3);
    setRaw(p, "osc3Wave", 3);
    setParam(p, "osc1Mix", 0.8f);
    setParam(p, "osc2Mix", 0.0f);
    setParam(p, "osc3Mix", 0.0f);
    setParam(p, "noiseMix", 0.0f);
    setParam(p, "extMix", 0.0f);
    setParam(p, "mixOsc1", 1.0f);
    setParam(p, "mixOsc2", 0.0f);
    setParam(p, "mixOsc3", 0.0f);
    setParam(p, "mixNoise", 0.0f);
    setParam(p, "mixExt", 0.0f);
    setParam(p, "cutoff", 1.0f);
    setParam(p, "emphasis", 0.0f);
    setParam(p, "contour", 0.0f);
    setParam(p, "filtAttack", 0.0f);
    setParam(p, "filtDecay", 0.1f);
    setParam(p, "filtSustain", 1.0f);
    setParam(p, "attack", 0.0f);
    setParam(p, "decay", 0.1f);
    setParam(p, "sustain", 1.0f);
    setParam(p, "masterVolume", 0.8f);
    setParam(p, "noisePink", 0.0f);
    setParam(p, "oscMod1", 0.0f);
    setParam(p, "oscMod2", 0.0f);
    setParam(p, "osc3Lfo", 0.0f);
    setParam(p, "releaseSwitch", 0.0f);
    setParam(p, "multitrig", 0.0f);
    setParam(p, "filterMod", 0.0f);
    setParam(p, "filterVelocity", 0.0f);
    setParam(p, "filterKbd", 0.0f);
}
struct Event { int at; juce::MidiMessage msg; };
static std::vector<float> render(MiniProcessor& p, double seconds,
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
static std::vector<float> renderNote(MiniProcessor& p, int note,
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
static MiniProcessor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value)
{
    if (g_proc)
        g_proc->handleBrightonMsg(controller, oper, value);
}
// Device centre in window pixels: panel (15,25,970,570) in
// 1000-scale, window 700x400; locations relx/rely + relw/relh/2.
static void devXY(float relx, float rely, float relw, float relh,
                  int& x, int& y)
{
    x = (int) ((15.0f + (relx + relw / 2.0f) / 1000.0f * 970.0f)
               / 1000.0f * BJ_WIDTH);
    y = (int) ((25.0f + (rely + relh / 2.0f) / 1000.0f * 570.0f)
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

    // ---- bitmap manifest symbols unique (Revision E) ---------------
    {
        // Duplicate symbols extract the wrong bitmap content while
        // the extraction count still passes (mini_xpm blueprint vs
        // logo). Every manifest symbol must be unique and resolve.
        bool ok = true;
        int n = (int) (sizeof(kBjBitmaps) / sizeof(kBjBitmaps[0]));
        for (int i = 0; i < n && ok; ++i)
        {
            int size = 0;
            if (BinaryData::getNamedResource(kBjBitmaps[i].symbol, size)
                    == nullptr || size <= 0)
                ok = false;
            for (int j = i + 1; j < n; ++j)
                if (std::strcmp(kBjBitmaps[i].symbol,
                                kBjBitmaps[j].symbol) == 0)
                    ok = false;
        }
        std::snprintf(detail, sizeof(detail),
                      "manifest %d entries, symbols unique+resolve", n);
        audit("bitmap manifest symbols", ok, detail);
    }

    // ---- defaults = mini0.mem --------------------------------------
    {
        MiniProcessor p;
        bool ok = std::abs(raw(p, "tune") - 0.504f) < 0.01f
                  && (int) raw(p, "osc3Transpose") == 4
                  && (int) raw(p, "osc1Wave") == 3
                  && raw(p, "power") > 0.5f
                  && raw(p, "osc3Lfo") > 0.5f
                  && raw(p, "filterMod") > 0.5f
                  && std::abs(raw(p, "cutoff") - 0.479f) < 0.01f;
        std::snprintf(detail, sizeof(detail),
                      "tune %.3f osc3T %d cutoff %.3f osc3Lfo %.0f",
                      raw(p, "tune"), (int) raw(p, "osc3Transpose"),
                      raw(p, "cutoff"), raw(p, "osc3Lfo"));
        audit("defaults mini0.mem", ok, detail);
    }

    // ---- basic note / pitch / power --------------------------------
    {
        MiniProcessor p;
        setupClean(p);
        auto x = renderNote(p, 69, 0.6);
        double pitch = measurePitch(x, 0.2, 0.55);
        double level = rms(x, 0.2, 0.55);
        std::snprintf(detail, sizeof(detail), "A4 pitch %.1f Hz rms %.3f",
                      pitch, level);
        audit("note A4", std::abs(pitch - 440.0) < 6.0 && level > 0.05,
              detail);

        setParam(p, "power", 0.0f);
        auto off = renderNote(p, 69, 0.4);
        double offRms = rms(off, 0.1, 0.35);
        std::snprintf(detail, sizeof(detail), "power off rms %.4f", offRms);
        audit("power off", offRms < 0.001, detail);
    }

    // ---- tune gtune +-1 st ------------------------------------------
    {
        MiniProcessor p;
        setupClean(p);
        setParam(p, "tune", 1.0f);
        double hi = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "tune", 0.0f);
        double lo = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "tune max %.1f Hz min %.1f Hz (440*2^+-1/12)",
                      hi, lo);
        audit("tune +-1st",
              std::abs(hi - 466.2) < 8.0 && std::abs(lo - 415.3) < 8.0,
              detail);
    }

    // ---- oscillators: transpose / waveform / mix switches -----------
    {
        MiniProcessor p;
        setupClean(p);
        setRaw(p, "osc1Transpose", 3); // +1 octave
        double pitch = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail), "osc1 transpose+1oct %.1f Hz",
                      pitch);
        audit("osc transpose", std::abs(pitch - 880.0) < 12.0, detail);

        setupClean(p);
        setParam(p, "mixOsc1", 0.0f);
        double silent = rms(renderNote(p, 69, 0.4), 0.1, 0.35);
        setParam(p, "mixOsc2", 1.0f);
        setParam(p, "osc2Mix", 0.8f);
        double osc2 = rms(renderNote(p, 69, 0.4), 0.1, 0.35);
        std::snprintf(detail, sizeof(detail),
                      "mixOsc1 off rms %.4f, osc2 on rms %.3f", silent, osc2);
        audit("mix switches", silent < 0.01 && osc2 > 0.05, detail);

        setupClean(p);
        setRaw(p, "osc1Wave", 0); // sine
        auto sine = renderNote(p, 69, 0.5);
        double sineBright = brightness(sine, 0.2, 0.45);
        setRaw(p, "osc1Wave", 3); // ramp
        auto ramp = renderNote(p, 69, 0.5);
        double rampBright = brightness(ramp, 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "sine bright %.3f ramp bright %.3f",
                      sineBright, rampBright);
        audit("waveforms", rampBright > sineBright * 1.5, detail);
    }

    // ---- osc2/3 tuning ----------------------------------------------
    {
        MiniProcessor p;
        setupClean(p);
        setParam(p, "mixOsc1", 0.0f);
        setParam(p, "mixOsc2", 1.0f);
        setParam(p, "osc2Mix", 0.8f);
        setParam(p, "osc2Tune", 1.0f); // +7 st
        double pitch = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "osc2 tune max %.1f Hz (440*2^7/12=659)", pitch);
        audit("osc2 tuning", std::abs(pitch - 659.3) < 15.0, detail);
    }

    // ---- noise white/pink + mix --------------------------------------
    {
        MiniProcessor p;
        setupClean(p);
        setParam(p, "mixOsc1", 0.0f);
        setParam(p, "mixNoise", 1.0f);
        setParam(p, "noiseMix", 0.8f);
        auto white = renderNote(p, 69, 0.5);
        double whiteRms = rms(white, 0.2, 0.45);
        double whiteBright = brightness(white, 0.2, 0.45);
        setParam(p, "noisePink", 1.0f);
        auto pink = renderNote(p, 69, 0.5);
        double pinkBright = brightness(pink, 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "white rms %.3f bright %.3f pink bright %.3f",
                      whiteRms, whiteBright, pinkBright);
        audit("noise white/pink",
              whiteRms > 0.02 && pinkBright < whiteBright, detail);
    }

    // ---- filter freq / emph / contour / keytrack ---------------------
    {
        MiniProcessor p;
        setupClean(p);
        setParam(p, "cutoff", 0.05f);
        double dark = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "cutoff", 1.0f);
        double bright = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "cutoff low bright %.3f high %.3f", dark, bright);
        audit("filter freq", bright > dark * 1.5, detail);

        setupClean(p);
        setParam(p, "cutoff", 0.35f);
        setParam(p, "emphasis", 0.0f);
        double noRes = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "emphasis", 0.9f);
        double res = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "emph 0 rms %.3f emph .9 rms %.3f", noRes, res);
        audit("filter emph", std::abs(res - noRes) > 0.01, detail);

        setupClean(p);
        setParam(p, "cutoff", 0.1f);
        setParam(p, "contour", 0.0f);
        setParam(p, "filtSustain", 1.0f);
        double noContour = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "contour", 1.0f);
        double contour = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "contour 0 bright %.3f contour 1 %.3f",
                      noContour, contour);
        audit("filter contour", contour > noContour * 1.3, detail);
    }

    // ---- envelopes: attack/decay/sustain/release switch --------------
    {
        MiniProcessor p;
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
        auto decayed = renderNote(p, 69, 0.8);
        double tail = rms(decayed, 0.6, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "sustain 0 tail rms %.4f", tail);
        audit("amp decay/sustain", tail < 0.01, detail);

        // Release switch: release = decay (long) vs 1024/16383 (short)
        setupClean(p);
        setParam(p, "decay", 0.7f);
        setParam(p, "sustain", 1.0f);
        setParam(p, "releaseSwitch", 1.0f);
        auto relLong = render(p, 1.2,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        double longTail = rms(relLong, 0.7, 0.9);
        setParam(p, "releaseSwitch", 0.0f);
        auto relShort = render(p, 1.2,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 69)}});
        double shortTail = rms(relShort, 0.7, 0.9);
        std::snprintf(detail, sizeof(detail),
                      "release sw on tail %.3f off %.4f",
                      longTail, shortTail);
        audit("release switch", longTail > shortTail + 0.02, detail);
    }

    // ---- glide / legato / multitrig ----------------------------------
    {
        MiniProcessor p;
        setupClean(p);
        setParam(p, "glide", 0.7f); // 0.49*5 = 2.45 s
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

        // Multitrig off: legato change does not restrike (sustain 0,
        // decayed note stays quiet); on: restrikes.
        setupClean(p);
        setParam(p, "sustain", 0.0f);
        setParam(p, "decay", 0.05f);
        auto legato = render(p, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.5 * kSr), juce::MidiMessage::noteOn(1, 72, 0.9f)}});
        double legatoRms = rms(legato, 0.5, 0.56);
        MiniProcessor p2;
        setupClean(p2);
        setParam(p2, "sustain", 0.0f);
        setParam(p2, "decay", 0.05f);
        setParam(p2, "multitrig", 1.0f);
        auto multi = render(p2, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.5 * kSr), juce::MidiMessage::noteOn(1, 72, 0.9f)}});
        double multiRms = rms(multi, 0.5, 0.56);
        std::snprintf(detail, sizeof(detail),
                      "legato rms %.4f multitrig rms %.3f",
                      legatoRms, multiRms);
        audit("multitrig", multiRms > legatoRms + 0.005, detail);

        // Last-note priority + fallback on note-off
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

    // ---- mod bus: osc mod / filter mod / S&H / osc3 LFO --------------
    {
        MiniProcessor p;
        setupClean(p);
        // Osc3 LFO mode + osc mod 1 + mod wheel full: pitch wobbles.
        setParam(p, "osc3Lfo", 1.0f);
        setParam(p, "oscMod1", 1.0f);
        setParam(p, "osc3Mix", 0.8f); // osc3 gain feeds mod bus
        setParam(p, "modMix", 0.0f);
        auto x = render(p, 1.2,
            {{0, juce::MidiMessage::controllerEvent(1, 1, 48)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double pMin = 1e9, pMax = 0.0;
        for (int w = 0; w < 10; ++w)
        {
            double pp = measurePitch(x, 0.1 + w * 0.1, 0.2 + w * 0.1);
            pMin = std::min(pMin, pp);
            pMax = std::max(pMax, pp);
        }
        std::snprintf(detail, sizeof(detail),
                      "osc mod pitch range %.1f..%.1f Hz", pMin, pMax);
        audit("osc mod / osc3 LFO", pMax - pMin > 20.0, detail);

        // Filter mod: brightness wobbles with osc3 LFO
        setupClean(p);
        setParam(p, "osc3Lfo", 1.0f);
        setParam(p, "filterMod", 1.0f);
        setParam(p, "osc3Mix", 0.8f); // osc3 gain feeds mod bus
        setParam(p, "cutoff", 0.12f);
        setParam(p, "contour", 1.0f);
        setParam(p, "filtSustain", 0.0f);
        auto y = render(p, 1.2,
            {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double bMin = 1e9, bMax = -1e9;
        for (int w = 0; w < 10; ++w)
        {
            double b = brightness(y, 0.1 + w * 0.1, 0.2 + w * 0.1);
            bMin = std::min(bMin, b);
            bMax = std::max(bMax, b);
        }
        std::snprintf(detail, sizeof(detail),
                      "filter mod bright range %.3f..%.3f", bMin, bMax);
        audit("filter mod", bMax - bMin > 0.008, detail);

        // S&H: modMix=1 -> random steps, pitch jumps between windows
        setupClean(p);
        setParam(p, "osc3Lfo", 1.0f);
        setParam(p, "oscMod1", 1.0f);
        setParam(p, "osc3Mix", 0.8f); // osc3 gain feeds mod bus
        setParam(p, "modMix", 1.0f);
        auto z = render(p, 1.6,
            {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double s1 = measurePitch(z, 0.15, 0.4);
        double s2 = measurePitch(z, 0.9, 1.15);
        std::snprintf(detail, sizeof(detail),
                      "S&H pitch %.1f -> %.1f Hz", s1, s2);
        audit("mod S&H", std::abs(s1 - s2) > 10.0, detail);
    }

    // ---- pitch bend / mod wheel / pedal / panic / A-440 --------------
    {
        MiniProcessor p;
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
        audit("sustain pedal", held > 0.05 && released < 0.01, detail);

        setupClean(p);
        auto cc123 = render(p, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.3 * kSr),
              juce::MidiMessage::controllerEvent(1, 123, 0)}});
        double cc123Tail = rms(cc123, 0.8, 0.95);
        setupClean(p);
        auto cc120 = render(p, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
             {(int) (0.3 * kSr),
              juce::MidiMessage::controllerEvent(1, 120, 0)}});
        double cc120Tail = rms(cc120, 0.8, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "CC123 tail rms %.4f CC120 tail %.4f",
                      cc123Tail, cc120Tail);
        audit("CC123/CC120", cc123Tail < 0.01 && cc120Tail < 0.01, detail);

        setupClean(p);
        setParam(p, "a440", 1.0f);
        auto tone = render(p, 0.5, {});
        double tonePitch = measurePitch(tone, 0.1, 0.45);
        double toneRms = rms(tone, 0.1, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "A-440 pitch %.1f rms %.3f", tonePitch, toneRms);
        audit("A-440 tone",
              std::abs(tonePitch - 440.0) < 6.0 && toneRms > 0.05, detail);

        setupClean(p);
        p.requestPanic();
        auto panicked = render(p, 0.6,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        // panic consumed at first block before note; note still plays.
        // Second panic while sounding must silence.
        p.requestPanic();
        auto after = render(p, 0.4, {});
        double afterRms = rms(after, 0.1, 0.35);
        std::snprintf(detail, sizeof(detail),
                      "panic tail rms %.4f (note rms %.3f)",
                      afterRms, rms(panicked, 0.2, 0.5));
        audit("panic", afterRms < 0.01, detail);
    }

    // ---- master volume / velocity tracking ---------------------------
    {
        MiniProcessor p;
        setupClean(p);
        setParam(p, "masterVolume", 0.2f);
        double quiet = rms(renderNote(p, 69, 0.4), 0.15, 0.35);
        setParam(p, "masterVolume", 1.0f);
        double loud = rms(renderNote(p, 69, 0.4), 0.15, 0.35);
        std::snprintf(detail, sizeof(detail),
                      "master .2 rms %.3f master 1 rms %.3f", quiet, loud);
        audit("master volume", loud > quiet * 2.0, detail);

        setupClean(p);
        setParam(p, "filterKbd", 1.0f); // velocity tracking on
        auto soft = render(p, 0.4,
            {{0, juce::MidiMessage::noteOn(1, 69, 0.2f)}});
        auto hard = render(p, 0.4,
            {{0, juce::MidiMessage::noteOn(1, 69, 1.0f)}});
        double softRms = rms(soft, 0.15, 0.35);
        double hardRms = rms(hard, 0.15, 0.35);
        std::snprintf(detail, sizeof(detail),
                      "vel .2 rms %.3f vel 1 rms %.3f", softRms, hardRms);
        audit("velocity tracking", hardRms > softRms * 1.5, detail);
    }

    // ---- Brighton panel probe + memory -------------------------------
    {
        MiniProcessor p;
        setupClean(p);
        g_proc = &p;
        bjSetMidiCallback(&brightonCb);
        bjInitSynth();
        p.syncingToGui = true;
        g_win = bjCreate(bitmapRoot);
        p.syncingToGui = false;
        audit("brighton create", g_win != nullptr,
              g_win ? "miniApp window created" : "FAILED (bitmap root?)");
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
                    juce::File::tempDirectory).getChildFile("mini-panel.ppm");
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
                  w == BJ_WIDTH && h == BJ_HEIGHT && nonBlack > 100000,
                  detail);

            // Knob drag: Filter Freq (C7=673,R1=128,S1=120)
            p.syncingToGui = true;
            bjSetDevice(g_win, 16, 0.2f);
            p.syncingToGui = false;
            setParam(p, "cutoff", 0.2f);
            float before = raw(p, "cutoff");
            // Filter Freq knob centre in rendered panel ~ (480,48);
            // Brighton rotary: vertical drag.
            bjMouse(g_win, 0, 480, 58, 1);
            bjMouse(g_win, 2, 480, 48, 1);
            bjMouse(g_win, 2, 480, 38, 1);
            bjMouse(g_win, 1, 480, 38, 1);
            float after = raw(p, "cutoff");
            std::snprintf(detail, sizeof(detail),
                          "cutoff drag %.3f -> %.3f", before, after);
            audit("panel knob dispatch", after > before + 0.05f, detail);

            // Button click: Mix Osc2 (C5=472,R3=413,B1=40)
            p.syncingToGui = true;
            bjSetDevice(g_win, 30, 0.0f); // Mix Osc2 device
            p.syncingToGui = false;
            setParam(p, "mixOsc2", 0.0f);
            float mixBefore = raw(p, "mixOsc2");
            // Mix Osc2 rocker in rendered panel ~ (325,117)
            bjMouse(g_win, 0, 348, 116, 1);
            bjMouse(g_win, 1, 348, 116, 1);
            float mixAfter = raw(p, "mixOsc2");
            std::snprintf(detail, sizeof(detail),
                          "mixOsc2 click %.0f -> %.0f", mixBefore, mixAfter);
            audit("panel button dispatch", mixAfter != mixBefore, detail);

            // Memory: digit 1 (R7=889,R6-S5*2=662,S4=35,S5=60),
            // then L (889,602) loads factory slot 1: cutoff 0.232.
            clickDev(889, 662, 35, 60); // digit 1
            clickDev(889, 602, 35, 60); // L
            float slot1Cutoff = raw(p, "cutoff");
            std::snprintf(detail, sizeof(detail),
                          "memory L slot1 cutoff %.3f (mini1.mem 0.232)",
                          slot1Cutoff);
            audit("memory factory load",
                  std::abs(slot1Cutoff - 0.232f) < 0.02f, detail);

            // Save/recall: set cutoff, save to slot 21, change, load.
            clickDev(889, 662, 35, 60); // 1 -> location 11? (1*10+1)
            clickDev(889, 662, 35, 60); // 1 -> 111
            // Use bjSetDevice to set panel cutoff then S, then change.
            p.syncingToGui = true;
            bjSetDevice(g_win, 16, 0.33f);
            p.syncingToGui = false;
            clickDev(959, 602, 35, 60); // S (R7+S4*2=959)
            p.syncingToGui = true;
            bjSetDevice(g_win, 16, 0.95f);
            p.syncingToGui = false;
            clickDev(889, 602, 35, 60); // L
            float recalled = raw(p, "cutoff");
            std::snprintf(detail, sizeof(detail),
                          "memory save/recall cutoff %.3f (saved 0.33)",
                          recalled);
            audit("memory save/recall",
                  std::abs(recalled - 0.33f) < 0.02f, detail);

            // Host state round-trip preserves memory slots.
            juce::MemoryBlock state;
            p.getStateInformation(state);
            MiniProcessor p2;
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
                          "occupied slots %d (62 factory + user)", occupied);
            audit("memory persistence", occupied >= 62, detail);

            // Panel keyboard click sounds a note (keyboard panel
            // x>=105,y>=280; click a white key ~x=300,y=360)
            setupClean(p);
            bjMouse(g_win, 0, 300, 360, 1);
            auto keyNote = render(p, 0.5, {});
            bjMouse(g_win, 1, 300, 360, 1);
            double keyRms = rms(keyNote, 0.1, 0.4);
            std::snprintf(detail, sizeof(detail),
                          "panel key rms %.3f", keyRms);
            audit("panel keyboard", keyRms > 0.02, detail);
        }
        g_proc = nullptr;
    }

    std::printf("RESULT %s (%d failures)\n",
                failures == 0 ? "ALL PASS" : "FAILURES", failures);
    return failures == 0 ? 0 : 1;
}
