// obx_audit_test.cpp — Bristol - Oberheim OB-Xa audit.
// Every Brighton panel device: dispatch (real Brighton mouse probe)
// -> APVTS parameter -> measured DSP effect. Bristol originals
// (brightonOBXa.c / bristolobx.c / obxa11.mem) are ground
// truth. Run from the synth folder so bitmaps/ is found:
//   ./BristolOberheimObxaTests [bitmapRoot]
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/BrightonBridge.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include <memory>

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
static std::vector<float> render(ObxaProcessor& p, double seconds,
                                 std::vector<Event> events);
static void setParam(ObxaProcessor& p, const char* id, float norm)
{
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, norm));
}
static void setRawInt(ObxaProcessor& p, const char* id, int v, int hi)
{
    setParam(p, id, (float) v / (float) hi);
}
static float raw(ObxaProcessor& p, const char* id)
{
    return p.apvts.getRawParameterValue(id)->load();
}
// Clean baseline: both layers Osc1 saw only at 1x, filter open,
// sustain 1, all mod destinations off, transpose/bend centred.
static void setupClean(ObxaProcessor& p, int mode = 2)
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
        S("glide", 0.0f); S("resonance", 0.0f); S("modLevel", 0.0f);
        const char* off[] = {
            "unison", "lfoSquare", "lfoSH", "fmOsc1", "fmOsc2",
            "fmFilt", "pwmOsc1", "pwmOsc2", "osc1Pulse", "osc1Tri",
            "osc1Env", "sync", "osc2Saw", "osc2Pulse", "osc2Tri",
            "filter12_24", "vcfKbd", "mixOsc2Half", "mixOsc2Full",
            "mixNoise", "reset", "tremolo"};
        for (auto* id : off) S(id, 0.0f);
        const char* on[] = {"lfoSine", "osc1Saw", "mixOsc1"};
        for (auto* id : on) S(id, 1.0f);
        S("osc2Detune", 0.5f); S("lfoFreq", 0.3f);
        S("fmDepth", 1.0f); S("pwmDepth", 1.0f);
        setRawInt(p, (pre + "osc1Transpose").c_str(), 2, 5);
        S("osc1PW", 0.5f); S("osc2PW", 0.5f); S("oscPWPanel", 0.5f);
        setRawInt(p, (pre + "osc2Tune").c_str(), 0, 47);
        S("cutoff", 1.0f);
        S("vcfAttack", 0.0f); S("vcfDecay", 0.1f);
        S("vcfSustain", 1.0f); S("vcfRelease", 0.1f);
        S("vcaAttack", 0.0f); S("vcaDecay", 0.1f);
        S("vcaSustain", 1.0f); S("vcaRelease", 0.1f);
        S("masterVolume", 1.0f); S("balance", 0.5f);
        S("masterTuning", 0.5f);
    }
    setRawInt(p, "mode", mode, 2);
    setRawInt(p, "splitPoint", 60, 127);
    setParam(p, "transposeDown", 0.0f);
    setParam(p, "transposeUp", 0.0f);
    setParam(p, "modLfoDepth", 0.0f);
    setParam(p, "multiLfo", 0.0f);
    setParam(p, "seqRate", 0.4f);
    setRawInt(p, "arpDir", 2, 2);
    setRawInt(p, "arpRange", 0, 2);
    render(p, 0.6, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 64, 0)},
                    {0, juce::MidiMessage::pitchWheel(1, 8192)}});
}
static std::vector<float> render(ObxaProcessor& p, double seconds,
                                 std::vector<Event> events);
static std::vector<float> render(ObxaProcessor& p, double seconds,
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
static std::vector<float> renderNote(ObxaProcessor& p, int note,
                                     double seconds)
{
    return render(p, seconds,
                  {{0, juce::MidiMessage::controllerEvent(1, 123, 0)},
                   {0, juce::MidiMessage::noteOn(1, note, 0.9f)}});
}
static void renderLR(ObxaProcessor& p, double seconds,
                     std::vector<Event> events,
                     std::vector<float>& left, std::vector<float>& right)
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
static ObxaProcessor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value, int chan)
{
    if (g_proc)
        g_proc->handleBrightonMsg(controller, oper, value, chan);
}
// Device centre in window pixels. OB-Xa panel 0 at (15,130),
// 970x520 in 1000-scale over 770x350 px; rotary hit box shrinks
// to a min(w,h) square (libbrighton configure).
static void devXY(float relx, float rely, float relw, float relh,
                  int& x, int& y)
{
    const double pw = 970.0 * 770.0 / 1000.0, ph = 520.0 * 350.0 / 1000.0;
    double aw = relw * pw / 1000.0, ah = relh * ph / 1000.0;
    if (relw > 50.0f) { const double m = std::min(aw, ah); aw = ah = m; }
    x = (int) (15.0 * 770.0 / 1000.0 + relx * pw / 1000.0 + aw / 2.0);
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
    auto noteOn = [](int n, float v = 0.9f, int ch = 1) {
        return juce::MidiMessage::noteOn(ch, n, v);
    };
    auto noteOff = [](int n, int ch = 1) {
        return juce::MidiMessage::noteOff(ch, n);
    };

    // ---- defaults: obxa11.mem both layers + mode/mods spare ----
    {
        auto pPtr = std::make_unique<ObxaProcessor>();
        ObxaProcessor& p = *pPtr;
        const bool ok =
            std::abs(raw(p, "a_cutoff") - 0.2853f) < 0.01f
            && std::abs(raw(p, "b_cutoff") - 0.3182f) < 0.01f
            && std::abs(raw(p, "a_osc1Transpose") - 1.0f) < 0.01f
            && std::abs(raw(p, "b_osc1Transpose")) < 0.01f
            && std::abs(raw(p, "a_osc2Tune") - 8.0f) < 0.01f
            && std::abs(raw(p, "b_osc2Tune") - 1.0f) < 0.01f
            && raw(p, "a_osc1PW") > 0.99f // damaged raw clamped
            && std::abs(raw(p, "b_osc1PW") - 0.9450f) < 0.01f
            && raw(p, "b_fmFilt") > 0.5f
            && std::abs(raw(p, "mode") - 2.0f) < 0.01f
            && raw(p, "transposeUp") > 0.5f
            && raw(p, "modLower") > 0.5f && raw(p, "modUpper") > 0.5f
            && raw(p, "modPwmBtn") > 0.5f && raw(p, "multiLfo") > 0.5f;
        std::snprintf(detail, sizeof(detail),
                      "A cutoff %.3f B cutoff %.3f mode %.0f transpUp %.0f "
                      "aPW %.3f bPW %.3f bFmFilt %.0f lower %.0f upper %.0f "
                      "pwmBtn %.0f multi %.0f aTransp %.0f bTransp %.0f "
                      "aTune %.0f bTune %.0f ok %d",
                      raw(p, "a_cutoff"), raw(p, "b_cutoff"),
                      raw(p, "mode"), raw(p, "transposeUp"),
                      raw(p, "a_osc1PW"), raw(p, "b_osc1PW"),
                      raw(p, "b_fmFilt"), raw(p, "modLower"),
                      raw(p, "modUpper"), raw(p, "modPwmBtn"),
                      raw(p, "multiLfo"), raw(p, "a_osc1Transpose"),
                      raw(p, "b_osc1Transpose"), raw(p, "a_osc2Tune"),
                      raw(p, "b_osc2Tune"), (int) ok);
        audit("defaults obxa11.mem", ok, detail);

        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
        auto x = renderNote(p, 69, 1.0);
        const double level = rms(x, 0.3, 0.9);
        const double pitch = measurePitch(x, 0.3, 0.9);
        std::snprintf(detail, sizeof(detail),
                      "rms %.3f pitch %.1f Hz (layer, transposeUp, osc transpose)",
                      level, pitch);
        audit("defaults sound", level > 0.005 && pitch > 180.0, detail);
    }

    // ---- DSP, clean baseline ----
    {
        auto pPtr = std::make_unique<ObxaProcessor>();
        ObxaProcessor& p = *pPtr;
        setupClean(p);
        auto x = renderNote(p, 69, 0.8);
        const double pitch = measurePitch(x, 0.25, 0.75);
        std::snprintf(detail, sizeof(detail), "A4 pitch %.1f Hz rms %.3f",
                      pitch, rms(x, 0.25, 0.75));
        audit("note A4 layer mode", std::abs(pitch - 440.0) < 6.0, detail);

        // Poly: 10 voices on A, B silent except note 127.
        setupClean(p, 0);
        std::vector<Event> chord;
        const int notes[10] = {48, 52, 55, 59, 62, 65, 69, 72, 76, 79};
        for (int n : notes)
            chord.push_back({0, noteOn(n)});
        auto cx = render(p, 1.0, chord);
        double weakest = 1e9;
        for (int n : notes)
            weakest = std::min(weakest, goertzel(cx, noteFreq(n), 0.4, 0.95));
        std::snprintf(detail, sizeof(detail),
                      "10-note chord weakest partial %.4f", weakest);
        audit("polyphony 10 voices (A)", weakest > 0.008, detail);

        setupClean(p, 0);
        setParam(p, "a_masterVolume", 0.0f);
        const double bSilent = rms(renderNote(p, 69, 0.6), 0.25, 0.55);
        const double b127 = rms(renderNote(p, 127, 0.6), 0.25, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "poly B rms note69 %.4f note127 %.4f", bSilent, b127);
        audit("poly B lowkey 127", bSilent < 0.003 && b127 > 0.01, detail);

        // Stealing: 11th note steals oldest in Poly.
        setupClean(p, 0);
        std::vector<Event> steal;
        for (int i = 0; i < 11; ++i)
            steal.push_back({i * 4410, noteOn(48 + i * 2)});
        auto sx = render(p, 1.6, steal);
        const double stolen = goertzel(sx, noteFreq(48), 1.1, 1.55);
        const double newest = goertzel(sx, noteFreq(68), 1.1, 1.55);
        std::snprintf(detail, sizeof(detail),
                      "stolen %.4f newest %.4f", stolen, newest);
        audit("voice stealing oldest",
              newest > 0.008 && stolen < newest * 0.6, detail);

        // Layer: both layers sound; Split: routed by split point.
        setupClean(p, 2);
        setParam(p, "a_masterVolume", 0.0f);
        const double layerB = rms(renderNote(p, 69, 0.6), 0.25, 0.55);
        setupClean(p, 2);
        setParam(p, "b_masterVolume", 0.0f);
        const double layerA = rms(renderNote(p, 69, 0.6), 0.25, 0.55);
        std::snprintf(detail, sizeof(detail), "layer A rms %.3f B rms %.3f",
                      layerA, layerB);
        audit("layer mode both", layerA > 0.03 && layerB > 0.03, detail);

        setupClean(p, 1); // split at 60
        setParam(p, "b_masterVolume", 0.0f);
        const double splitLoA = rms(renderNote(p, 48, 0.6), 0.25, 0.55);
        const double splitHiA = rms(renderNote(p, 72, 0.6), 0.25, 0.55);
        setupClean(p, 1);
        setParam(p, "a_masterVolume", 0.0f);
        const double splitLoB = rms(renderNote(p, 48, 0.6), 0.25, 0.55);
        const double splitHiB = rms(renderNote(p, 72, 0.6), 0.25, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "split60 loA %.3f hiA %.4f loB %.4f hiB %.3f",
                      splitLoA, splitHiA, splitLoB, splitHiB);
        audit("split mode routing",
              splitLoA > 0.03 && splitHiA < 0.003 && splitLoB < 0.003
                  && splitHiB > 0.03,
              detail);

        // Unison (layer A, poly).
        setupClean(p, 0);
        const double single = rms(renderNote(p, 69, 0.6), 0.25, 0.55);
        setParam(p, "a_unison", 1.0f);
        const double uni = rms(renderNote(p, 69, 0.6), 0.25, 0.55);
        std::snprintf(detail, sizeof(detail), "single %.3f unison %.3f",
                      single, uni);
        audit("1 unison", uni > single * 1.8, detail);

        // Glide.
        setupClean(p, 0);
        setParam(p, "a_unison", 1.0f);
        setParam(p, "a_glide", 0.35f);
        auto gx = render(p, 1.6,
                         {{0, noteOn(60)},
                          {(int) (0.4 * kSr), noteOn(72)}});
        const double early = measurePitch(gx, 0.45, 0.65);
        const double late = measurePitch(gx, 1.3, 1.55);
        std::snprintf(detail, sizeof(detail),
                      "glide early %.1f late %.1f Hz (523)", early, late);
        audit("0 glide", early < 480.0 && std::abs(late - 523.3) < 12.0,
              detail);

        // Master tuning / volume / balance.
        setupClean(p, 0);
        setParam(p, "a_masterTuning", 1.0f);
        const double tuned = measurePitch(renderNote(p, 69, 0.6), 0.25, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "master tune max pitch %.1f Hz (~466)", tuned);
        audit("44 master tuning", tuned > 455.0 && tuned < 480.0, detail);

        setupClean(p, 0);
        setParam(p, "a_masterVolume", 0.25f);
        const double quiet = rms(renderNote(p, 69, 0.6), 0.25, 0.55);
        setParam(p, "a_masterVolume", 1.0f);
        const double loud = rms(renderNote(p, 69, 0.6), 0.25, 0.55);
        std::snprintf(detail, sizeof(detail), "quiet %.3f loud %.3f",
                      quiet, loud);
        audit("40 master volume", loud > quiet * 2.0, detail);

        setupClean(p, 0);
        std::vector<float> L, R;
        setParam(p, "a_balance", 0.0f);
        renderLR(p, 0.6, {{0, noteOn(69)}}, L, R);
        const double balL = rms(L, 0.25, 0.55), balR = rms(R, 0.25, 0.55);
        setParam(p, "a_balance", 1.0f);
        renderLR(p, 0.6, {{0, noteOn(69)}}, L, R);
        const double balL2 = rms(L, 0.25, 0.55), balR2 = rms(R, 0.25, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "bal0 L %.3f R %.4f bal1 L %.4f R %.3f",
                      balL, balR, balL2, balR2);
        audit("43 balance pan",
              balL > 0.03 && balR < 0.003 && balL2 < 0.003 && balR2 > 0.03,
              detail);

        // Oscillators.
        setupClean(p, 0);
        setRawInt(p, "a_osc1Transpose", 3, 5);
        const double transp = measurePitch(renderNote(p, 69, 0.6), 0.25, 0.55);
        setRawInt(p, "a_osc1Transpose", 1, 5);
        const double transpLo =
            measurePitch(renderNote(p, 69, 0.6), 0.25, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "transpose 3 %.1f Hz, 1 %.1f Hz", transp, transpLo);
        audit("14 osc1 transpose",
              std::abs(transp - 880.0) < 20.0
                  && std::abs(transpLo - 220.0) < 8.0,
              detail);

        setupClean(p, 0);
        auto sawX = renderNote(p, 69, 0.6);
        setParam(p, "a_osc1Saw", 0.0f);
        setParam(p, "a_osc1Pulse", 1.0f);
        auto pulseX = renderNote(p, 69, 0.6);
        setParam(p, "a_osc1Pulse", 0.0f);
        setParam(p, "a_osc1Tri", 1.0f);
        auto triX = renderNote(p, 69, 0.6);
        std::snprintf(detail, sizeof(detail),
                      "saw bright %.3f pulse %.3f tri %.3f",
                      brightness(sawX, 0.25, 0.55),
                      brightness(pulseX, 0.25, 0.55),
                      brightness(triX, 0.25, 0.55));
        audit("17/18 osc1 saw/pulse/tri",
              rms(sawX, 0.25, 0.55) > 0.03
                  && rms(pulseX, 0.25, 0.55) > 0.02
                  && rms(triX, 0.25, 0.55) > 0.01
                  && brightness(sawX, 0.25, 0.55)
                         > brightness(triX, 0.25, 0.55) + 0.02,
              detail);

        setupClean(p, 0);
        setParam(p, "a_osc1Saw", 0.0f);
        setParam(p, "a_osc1Pulse", 1.0f);
        setParam(p, "a_osc1PW", 0.5f);
        auto sq50 = renderNote(p, 69, 0.6);
        const double h50 = goertzel(sq50, 880.0, 0.25, 0.55)
                           / std::max(1e-9, goertzel(sq50, 440.0, 0.25, 0.55));
        setParam(p, "a_osc1PW", 0.1f);
        auto sq10 = renderNote(p, 69, 0.6);
        const double h10 = goertzel(sq10, 880.0, 0.25, 0.55)
                           / std::max(1e-9, goertzel(sq10, 440.0, 0.25, 0.55));
        std::snprintf(detail, sizeof(detail),
                      "PW 2nd harm 50%% %.4f 10%% %.4f", h50, h10);
        audit("15 osc1 PW", h10 > h50 + 0.05, detail);

        setupClean(p, 0);
        setParam(p, "a_mixOsc1", 0.0f);
        setParam(p, "a_osc2Saw", 1.0f);
        setParam(p, "a_mixOsc2Full", 1.0f);
        setRawInt(p, "a_osc2Tune", 12, 47);
        const double osc2Pitch =
            measurePitch(renderNote(p, 69, 0.6), 0.25, 0.55);
        setRawInt(p, "a_osc2Tune", 0, 47);
        setParam(p, "a_osc2Detune", 1.0f);
        const double detuned = measurePitch(renderNote(p, 69, 0.6), 0.25, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "osc2 tune+12 %.1f Hz detune max %.1f Hz",
                      osc2Pitch, detuned);
        audit("16/2 osc2 tune/detune",
              std::abs(osc2Pitch - 880.0) < 20.0 && detuned > 445.0, detail);

        setupClean(p, 0);
        setParam(p, "a_mixOsc1", 0.0f);
        setParam(p, "a_osc2Pulse", 1.0f);
        setParam(p, "a_mixOsc2Full", 1.0f);
        setParam(p, "a_osc2PW", 0.5f);
        auto o2sq50 = renderNote(p, 69, 0.6);
        const double o2h50 = goertzel(o2sq50, 880.0, 0.25, 0.55)
                             / std::max(1e-9, goertzel(o2sq50, 440.0, 0.25, 0.55));
        setParam(p, "a_osc2PW", 0.1f);
        auto o2sq10 = renderNote(p, 69, 0.6);
        const double o2h10 = goertzel(o2sq10, 880.0, 0.25, 0.55)
                             / std::max(1e-9, goertzel(o2sq10, 440.0, 0.25, 0.55));
        std::snprintf(detail, sizeof(detail),
                      "osc2 pulse PW harm %.4f -> %.4f", o2h50, o2h10);
        audit("21/22 osc2 waves/PW", o2h10 > o2h50 + 0.05, detail);

        setupClean(p, 0);
        setParam(p, "a_osc2Saw", 1.0f);
        setParam(p, "a_mixOsc2Full", 1.0f);
        setRawInt(p, "a_osc2Tune", 7, 47);
        const double freeBright =
            brightness(renderNote(p, 69, 0.6), 0.25, 0.55);
        setParam(p, "a_sync", 1.0f);
        auto syncX = renderNote(p, 69, 0.6);
        const double syncPitch = measurePitch(syncX, 0.25, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "sync pitch %.1f bright %.3f -> %.3f", syncPitch,
                      freeBright, brightness(syncX, 0.25, 0.55));
        audit("20 sync",
              std::abs(syncPitch - 440.0) < 10.0
                  && std::abs(brightness(syncX, 0.25, 0.55) - freeBright)
                         > 0.005,
              detail);

        // Osc1 Env mod: filter env bends osc1 pitch.
        setupClean(p, 0);
        setParam(p, "a_mixOsc1", 0.0f);
        setParam(p, "a_osc2Saw", 1.0f);
        setParam(p, "a_mixOsc2Full", 1.0f);
        setParam(p, "a_vcfDecay", 0.5f);
        setParam(p, "a_vcfSustain", 0.0f);
        const double envDry = pitchSpread(renderNote(p, 69, 1.2), 0.1, 1.1);
        setParam(p, "a_osc1Env", 1.0f);
        const double envMod = pitchSpread(renderNote(p, 69, 1.2), 0.1, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "osc1 env pitch spread dry %.1f mod %.1f",
                      envDry, envMod);
        audit("19 osc1 env mod", envMod > envDry + 5.0, detail);

        // Mixer.
        setupClean(p, 0);
        setParam(p, "a_mixOsc1", 0.0f);
        const double mixNone = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "a_osc2Saw", 1.0f);
        setParam(p, "a_mixOsc2Half", 1.0f);
        const double mixHalf = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setParam(p, "a_mixOsc2Full", 1.0f);
        const double mixBoth = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "mix none %.4f osc2half %.3f both %.3f",
                      mixNone, mixHalf, mixBoth);
        audit("27/29/30 mixer osc",
              mixNone < 0.003 && mixHalf > 0.01 && mixBoth > mixHalf * 1.4,
              detail);

        setupClean(p, 0);
        setParam(p, "a_mixOsc1", 0.0f);
        setParam(p, "a_mixNoise", 1.0f);
        const double noiseLvl = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail), "noise rms %.3f", noiseLvl);
        audit("31 mixer noise", noiseLvl > 0.0005, detail);

        // Filter.
        setupClean(p, 0);
        setParam(p, "a_cutoff", 0.15f);
        const double dark = brightness(renderNote(p, 69, 0.6), 0.25, 0.55);
        setParam(p, "a_cutoff", 1.0f);
        const double bright = brightness(renderNote(p, 69, 0.6), 0.25, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "cutoff bright %.3f -> %.3f", dark, bright);
        audit("24 cutoff", bright > dark + 0.03, detail);

        setupClean(p, 0);
        setParam(p, "a_cutoff", 0.35f);
        auto resDryX = renderNote(p, 69, 0.6);
        setParam(p, "a_resonance", 0.9f);
        auto resWetX = renderNote(p, 69, 0.6);
        std::snprintf(detail, sizeof(detail),
                      "reso bright %.3f -> %.3f rms %.3f -> %.3f",
                      brightness(resDryX, 0.25, 0.55),
                      brightness(resWetX, 0.25, 0.55),
                      rms(resDryX, 0.25, 0.55), rms(resWetX, 0.25, 0.55));
        audit("25 resonance",
              std::abs(brightness(resWetX, 0.25, 0.55)
                       - brightness(resDryX, 0.25, 0.55)) > 0.01
                  || std::abs(rms(resWetX, 0.25, 0.55)
                              - rms(resDryX, 0.25, 0.55)) > 0.02,
              detail);

        setupClean(p, 0);
        setParam(p, "a_cutoff", 0.35f);
        const double pole24 = brightness(renderNote(p, 69, 0.6), 0.25, 0.55);
        setParam(p, "a_filter12_24", 1.0f);
        const double pole12 = brightness(renderNote(p, 69, 0.6), 0.25, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "24dB bright %.3f 12dB %.3f", pole24, pole12);
        audit("23 VCF 12/24", pole12 > pole24 + 0.01, detail);

        setupClean(p, 0);
        setParam(p, "a_cutoff", 0.3f);
        const double kbdOff = brightness(renderNote(p, 93, 0.6), 0.25, 0.55);
        setParam(p, "a_vcfKbd", 1.0f);
        const double kbdOn = brightness(renderNote(p, 93, 0.6), 0.25, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "kbd bright %.3f -> %.3f", kbdOff, kbdOn);
        audit("28 VCF KBD", kbdOn > kbdOff * 1.2, detail);

        setupClean(p, 0);
        setParam(p, "a_cutoff", 0.05f);
        setParam(p, "a_vcfDecay", 0.6f);
        setParam(p, "a_vcfSustain", 0.0f);
        const double envOff =
            brightness(renderNote(p, 69, 0.8), 0.01, 0.12);
        setParam(p, "a_modLevel", 1.0f);
        const double envOn = brightness(renderNote(p, 69, 0.8), 0.01, 0.12);
        std::snprintf(detail, sizeof(detail),
                      "mod level bright %.3f -> %.3f", envOff, envOn);
        audit("26 mod level + VCF env", envOn > envOff + 0.01, detail);

        // Envelopes.
        setupClean(p, 0);
        setParam(p, "a_cutoff", 0.15f);
        setParam(p, "a_modLevel", 1.0f);
        setParam(p, "a_vcfAttack", 0.55f);
        setParam(p, "a_vcfSustain", 1.0f);
        auto atkX = renderNote(p, 69, 1.6);
        const double atkEarly = brightness(atkX, 0.05, 0.25);
        const double atkLate = brightness(atkX, 1.2, 1.55);
        std::snprintf(detail, sizeof(detail),
                      "vcf attack bright %.3f -> %.3f", atkEarly, atkLate);
        audit("32 VCF attack", atkLate > atkEarly + 0.008, detail);

        setupClean(p, 0);
        setParam(p, "a_cutoff", 0.15f);
        setParam(p, "a_modLevel", 1.0f);
        setParam(p, "a_vcfDecay", 0.35f);
        setParam(p, "a_vcfSustain", 0.0f);
        auto decX = renderNote(p, 69, 1.4);
        std::snprintf(detail, sizeof(detail),
                      "vcf decay bright %.3f -> %.3f",
                      brightness(decX, 0.03, 0.15),
                      brightness(decX, 1.0, 1.35));
        audit("33/34 VCF decay/sustain",
              brightness(decX, 0.03, 0.15)
                  > brightness(decX, 1.0, 1.35) + 0.008,
              detail);

        setupClean(p, 0);
        setParam(p, "a_cutoff", 0.15f);
        setParam(p, "a_modLevel", 1.0f);
        setParam(p, "a_vcfSustain", 1.0f);
        setParam(p, "a_vcfRelease", 0.6f);
        setParam(p, "a_vcaRelease", 0.6f);
        auto relX = render(p, 1.6,
                           {{0, noteOn(69)}, {13230, noteOff(69)}});
        setParam(p, "a_vcfRelease", 0.0f);
        auto rel0X = render(p, 1.6,
                            {{0, noteOn(69)}, {13230, noteOff(69)}});
        std::snprintf(detail, sizeof(detail),
                      "vcf release bright %.3f vs %.3f",
                      brightness(relX, 0.45, 0.8),
                      brightness(rel0X, 0.45, 0.8));
        audit("35 VCF release",
              brightness(relX, 0.45, 0.8)
                  > brightness(rel0X, 0.45, 0.8) + 0.008,
              detail);

        setupClean(p, 0);
        setParam(p, "a_vcaAttack", 0.55f);
        auto vaX = renderNote(p, 69, 1.6);
        std::snprintf(detail, sizeof(detail), "vca attack rms %.3f -> %.3f",
                      rms(vaX, 0.02, 0.15), rms(vaX, 1.2, 1.55));
        audit("36 VCA attack",
              rms(vaX, 1.2, 1.55) > rms(vaX, 0.02, 0.15) * 2.0, detail);

        setupClean(p, 0);
        setParam(p, "a_vcaDecay", 0.35f);
        setParam(p, "a_vcaSustain", 0.1f);
        auto vdX = renderNote(p, 69, 1.4);
        std::snprintf(detail, sizeof(detail), "vca decay rms %.3f -> %.3f",
                      rms(vdX, 0.03, 0.15), rms(vdX, 1.0, 1.35));
        audit("37/38 VCA decay/sustain",
              rms(vdX, 0.03, 0.15) > rms(vdX, 1.0, 1.35) * 1.8, detail);

        setupClean(p, 0);
        setParam(p, "a_vcaRelease", 0.55f);
        auto vrX = render(p, 1.8,
                          {{0, noteOn(69)}, {13230, noteOff(69)}});
        const double tailPitch = measurePitch(vrX, 0.5, 0.9);
        std::snprintf(detail, sizeof(detail),
                      "release tail rms %.3f pitch %.1f Hz",
                      rms(vrX, 0.5, 0.9), tailPitch);
        audit("39 VCA release + pitch kept",
              rms(vrX, 0.5, 0.9) > 0.01
                  && std::abs(tailPitch - 440.0) < 12.0,
              detail);

        setupClean(p, 0);
        setParam(p, "a_vcaRelease", 0.8f);
        setParam(p, "a_vcfRelease", 0.8f);
        auto tailX = render(p, 1.8,
                            {{0, noteOn(69)}, {13230, noteOff(69)}});
        setParam(p, "a_reset", 1.0f);
        auto rstX = render(p, 1.8,
                           {{0, noteOn(69)}, {13230, noteOff(69)}});
        std::snprintf(detail, sizeof(detail),
                      "reset tail rms %.4f vs %.4f",
                      rms(rstX, 0.7, 1.2), rms(tailX, 0.7, 1.2));
        audit("41 reset min release",
              rms(rstX, 0.7, 1.2) < rms(tailX, 0.7, 1.2) * 0.4, detail);

        // Tremolo.
        setupClean(p, 0);
        setParam(p, "a_lfoFreq", 0.55f);
        auto trDry = renderNote(p, 69, 1.2);
        setParam(p, "a_tremolo", 1.0f);
        auto trWet = renderNote(p, 69, 1.2);
        auto segSpread = [](const std::vector<float>& v) {
            double lo = 1e9, hi = 0.0;
            for (int s = 0; s < 10; ++s)
            {
                const double r = rms(v, 0.15 + s * 0.1, 0.25 + s * 0.1);
                lo = std::min(lo, r);
                hi = std::max(hi, r);
            }
            return hi - lo;
        };
        std::snprintf(detail, sizeof(detail),
                      "tremolo rms spread dry %.3f wet %.3f",
                      segSpread(trDry), segSpread(trWet));
        audit("42 tremolo LFO mod VCA",
              segSpread(trWet) > segSpread(trDry) + 0.01, detail);

        // Main LFO destinations.
        setupClean(p, 0);
        setParam(p, "a_lfoFreq", 0.5f);
        const double drySpread = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        setParam(p, "a_fmOsc1", 1.0f);
        const double fmSpread = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "FM osc1 pitch spread dry %.1f wet %.1f",
                      drySpread, fmSpread);
        audit("7/8 LFO FM depth/osc1", fmSpread > drySpread + 5.0, detail);

        setupClean(p, 0);
        setParam(p, "a_lfoFreq", 0.5f);
        setParam(p, "a_mixOsc1", 0.0f);
        setParam(p, "a_osc2Saw", 1.0f);
        setParam(p, "a_mixOsc2Full", 1.0f);
        setParam(p, "a_fmOsc2", 1.0f);
        const double fm2Spread = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail), "FM osc2 spread %.1f",
                      fm2Spread);
        audit("9 LFO FM osc2", fm2Spread > 5.0, detail);

        setupClean(p, 0);
        setParam(p, "a_lfoFreq", 0.6f);
        setParam(p, "a_cutoff", 0.15f);
        setParam(p, "a_modLevel", 1.0f);
        const double filtDry =
            brightnessSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        setParam(p, "a_fmFilt", 1.0f);
        const double filtMod =
            brightnessSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "FM filter bright spread %.3f -> %.3f",
                      filtDry, filtMod);
        audit("10 LFO FM filter", filtMod > filtDry + 0.004, detail);

        setupClean(p, 0);
        setParam(p, "a_lfoFreq", 0.5f);
        setParam(p, "a_osc1Saw", 0.0f);
        setParam(p, "a_osc1Pulse", 1.0f);
        const double pwDry = brightnessSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        setParam(p, "a_pwmOsc1", 1.0f);
        const double pwMod = brightnessSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "PWM osc1 bright spread %.3f -> %.3f", pwDry, pwMod);
        audit("11/12 LFO PWM depth/osc1", pwMod > pwDry + 0.004, detail);

        setupClean(p, 0);
        setParam(p, "a_lfoFreq", 0.5f);
        setParam(p, "a_mixOsc1", 0.0f);
        setParam(p, "a_osc2Pulse", 1.0f);
        setParam(p, "a_mixOsc2Full", 1.0f);
        const double pw2Dry =
            brightnessSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        setParam(p, "a_pwmOsc2", 1.0f);
        const double pw2Mod =
            brightnessSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "PWM osc2 bright spread %.3f -> %.3f", pw2Dry, pw2Mod);
        audit("13 LFO PWM osc2", pw2Mod > pw2Dry + 0.004, detail);

        setupClean(p, 0);
        setParam(p, "a_fmOsc1", 1.0f);
        setParam(p, "a_lfoFreq", 0.15f);
        const double slowSpread =
            pitchSpread(renderNote(p, 69, 1.6), 0.2, 1.5);
        setParam(p, "a_lfoFreq", 0.65f);
        const double fastSpread =
            pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "LFO freq spread slow %.1f fast %.1f",
                      slowSpread, fastSpread);
        audit("3 LFO freq", fastSpread > 5.0 && slowSpread > 2.0, detail);

        setupClean(p, 0);
        setParam(p, "a_lfoFreq", 0.5f);
        setParam(p, "a_fmOsc1", 1.0f);
        const double sineSpread =
            pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        setParam(p, "a_lfoSine", 0.0f);
        setParam(p, "a_lfoSquare", 1.0f);
        const double sqrSpread = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "LFO sine spread %.1f square %.1f",
                      sineSpread, sqrSpread);
        audit("4/5 LFO sine/square",
              sineSpread > 5.0 && sqrSpread > 5.0, detail);

        {
            ObxaGlobal g;
            g.setSampleRate(kSr);
            ObxaVoice::Params gp;
            gp.lfoFreq = 0.8f; gp.lfoSine = false;
            gp.lfoSquare = false; gp.lfoSH = true; gp.multiLfo = false;
            g.update(gp);
            double shMax = 0.0;
            for (int b = 0; b < 200; ++b)
            {
                g.render(512, false);
                for (int i = 0; i < 512; ++i)
                    shMax = std::max(shMax,
                                     (double) std::abs(g.lfo()[i]));
            }
            std::vector<float> frozen(g.lfo(), g.lfo() + 512);
            gp.lfoSH = false;
            g.update(gp);
            g.render(512, false);
            bool same = true;
            for (int i = 0; i < 512; ++i)
                same = same && g.lfo()[i] == frozen[(size_t) i];
            std::snprintf(detail, sizeof(detail),
                          "S/H merge max %.4f frozen %d", shMax,
                          (int) same);
            audit("6 LFO S/H + all-off freeze",
                  shMax > 0.001 && shMax < 0.03 && same, detail);
        }

        // Mod LFO (dispatch enables + CC1).
        setupClean(p, 0);
        setParam(p, "modLfoRate", 0.6f);
        setParam(p, "modLfoDepth", 1.0f);
        p.handleBrightonMsg(126, 25, 16383, BJ_SID_A); // mod osc1 A
        auto modX = render(p, 1.2,
                           {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
                            {0, noteOn(69)}});
        const double modSpread = pitchSpread(modX, 0.2, 1.1);
        p.handleBrightonMsg(126, 25, 0, BJ_SID_A);
        std::snprintf(detail, sizeof(detail),
                      "mod LFO osc1 pitch spread %.1f", modSpread);
        audit("mods LFO osc1 (CC1)", modSpread > 5.0, detail);

        // Pitch bend / pedal / CC120/123 / panic.
        setupClean(p, 0);
        auto bendX = render(p, 0.8,
                            {{0, noteOn(69)},
                             {0, juce::MidiMessage::pitchWheel(1, 16383)}});
        const double bendPitch = measurePitch(bendX, 0.3, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "bend max pitch %.1f Hz (~494)", bendPitch);
        audit("pitch bend +-2st", std::abs(bendPitch - 493.9) < 12.0,
              detail);

        setupClean(p, 0);
        auto pedalX = render(p, 1.6,
                             {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
                              {0, noteOn(69)},
                              {13230, noteOff(69)},
                              {44100, juce::MidiMessage::controllerEvent(1, 64, 0)}});
        std::snprintf(detail, sizeof(detail),
                      "pedal held rms %.3f released %.4f",
                      rms(pedalX, 0.6, 0.95), rms(pedalX, 1.35, 1.55));
        audit("sustain pedal",
              rms(pedalX, 0.6, 0.95) > 0.03
                  && rms(pedalX, 1.35, 1.55) < 0.01,
              detail);

        setupClean(p, 0);
        setParam(p, "a_vcaRelease", 0.6f);
        auto cc123X = render(p, 1.2,
                             {{0, noteOn(69)},
                              {13230, juce::MidiMessage::controllerEvent(1, 123, 0)}});
        auto cc120X = render(p, 1.2,
                             {{0, noteOn(69)},
                              {13230, juce::MidiMessage::controllerEvent(1, 120, 0)}});
        std::snprintf(detail, sizeof(detail),
                      "CC123 tail %.3f CC120 tail %.4f",
                      rms(cc123X, 0.5, 0.9), rms(cc120X, 0.5, 0.9));
        audit("CC123/CC120",
              rms(cc123X, 0.5, 0.9) > 0.008
                  && rms(cc120X, 0.5, 0.9) < 0.005,
              detail);

        setupClean(p, 0);
        renderNote(p, 69, 0.3);
        p.requestPanic();
        const double panicLvl = rms(render(p, 0.5, {}), 0.1, 0.45);
        std::snprintf(detail, sizeof(detail), "panic rms %.4f", panicLvl);
        audit("panic (editor close)", panicLvl < 0.005, detail);

        // Chord / arp / seq on layer A (controller 64 dispatch).
        setupClean(p, 0);
        p.handleBrightonMsg(64, 16, 16383, BJ_SID_A); // chord on
        auto chordX = renderNote(p, 60, 0.9);
        double chordWeak = 1e9;
        for (int n : {60, 64, 67, 72})
            chordWeak = std::min(chordWeak,
                                 goertzel(chordX, noteFreq(n), 0.35, 0.85));
        p.handleBrightonMsg(64, 16, 0, BJ_SID_A);
        std::snprintf(detail, sizeof(detail),
                      "chord weakest partial %.4f", chordWeak);
        audit("48 hold = chord", chordWeak > 0.008, detail);

        setupClean(p, 0);
        setParam(p, "seqRate", 0.85f);
        p.handleBrightonMsg(64, 0, 1, BJ_SID_A); // arp on
        auto arpX = render(p, 1.6,
                           {{0, noteOn(60)}, {0, noteOn(64)}, {0, noteOn(67)}});
        p.handleBrightonMsg(64, 0, 0, BJ_SID_A);
        // Step ~0.195 s: windows centred on successive steps
        // should favour 60, then 64, then 67 (up direction).
        const double arp60a = goertzel(arpX, noteFreq(60), 0.08, 0.18);
        const double arp64b = goertzel(arpX, noteFreq(64), 0.28, 0.38);
        const double arp67c = goertzel(arpX, noteFreq(67), 0.48, 0.58);
        const double arp60c = goertzel(arpX, noteFreq(60), 0.48, 0.58);
        std::snprintf(detail, sizeof(detail),
                      "arp step partials C %.4f E %.4f G %.4f (C %.4f)",
                      arp60a, arp64b, arp67c, arp60c);
        audit("arpeggiator up",
              arp60a > 0.01 && arp64b > 0.01 && arp67c > arp60c,
              detail);

        setupClean(p, 0);
        setParam(p, "seqRate", 0.85f);
        p.handleBrightonMsg(64, 32, 1, BJ_SID_A); // seq on
        auto seqX = renderNote(p, 60, 1.8);
        p.handleBrightonMsg(64, 32, 0, BJ_SID_A);
        const double seq60 = goertzel(seqX, noteFreq(60), 0.08, 0.18);
        const double seq64 = goertzel(seqX, noteFreq(64), 0.28, 0.38);
        const double seq67 = goertzel(seqX, noteFreq(67), 0.48, 0.58);
        std::snprintf(detail, sizeof(detail),
                      "seq step partials C %.4f E %.4f G %.4f",
                      seq60, seq64, seq67);
        audit("sequencer default pattern",
              seq60 > 0.01 && seq64 > 0.01 && seq67 > 0.01, detail);

        // Learn chord + seq from host notes.
        setupClean(p, 0);
        p.handleBrightonMsg(64, 17, 1, BJ_SID_A); // chord learn
        render(p, 0.4, {{0, noteOn(60)}, {1000, noteOff(60)},
                        {2000, noteOn(63)}, {3000, noteOff(63)},
                        {4000, noteOn(67)}, {5000, noteOff(67)}});
        p.handleBrightonMsg(64, 17, 0, BJ_SID_A);
        p.handleBrightonMsg(64, 16, 16383, BJ_SID_A);
        auto learnedX = renderNote(p, 60, 0.9);
        const double learnedMinor =
            goertzel(learnedX, noteFreq(63), 0.35, 0.85);
        const double learnedMajor =
            goertzel(learnedX, noteFreq(64), 0.35, 0.85);
        p.handleBrightonMsg(64, 16, 0, BJ_SID_A);
        std::snprintf(detail, sizeof(detail),
                      "learned chord Eb %.4f E %.4f",
                      learnedMinor, learnedMajor);
        audit("chord learn", learnedMinor > learnedMajor * 1.5, detail);

        setupClean(p, 0);
        setParam(p, "seqRate", 0.85f);
        p.handleBrightonMsg(64, 38, 1, BJ_SID_A); // seq learn
        render(p, 0.4, {{0, noteOn(60)}, {1000, noteOff(60)},
                        {2000, noteOn(72)}, {3000, noteOff(72)}});
        p.handleBrightonMsg(64, 38, 0, BJ_SID_A);
        p.handleBrightonMsg(64, 32, 1, BJ_SID_A);
        auto learnedSeqX = renderNote(p, 60, 1.4);
        p.handleBrightonMsg(64, 32, 0, BJ_SID_A);
        const double ls60 = goertzel(learnedSeqX, noteFreq(60), 0.08, 0.18);
        const double ls72 = goertzel(learnedSeqX, noteFreq(72), 0.28, 0.38);
        std::snprintf(detail, sizeof(detail),
                      "learned seq partials C4 %.4f C5 %.4f", ls60, ls72);
        audit("seq learn", ls60 > 0.01 && ls72 > 0.01, detail);
    }

    // ---- Brighton panel: probes, memory, keyboard, mods ----
    {
        auto bpPtr = std::make_unique<ObxaProcessor>();
        ObxaProcessor& bp = *bpPtr;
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

            // Mouse-probe panel devices 0..44 (layer A selected).
            // {relx, rely, relw, relh, type 0 knob / 2 button}
            static const float devs[45][5] = {
                {175, 200, 110, 110, 0}, {181, 440, 17, 70, 2},
                {175, 600, 110, 110, 0}, {242, 200, 110, 110, 0},
                {248, 440, 17, 70, 2}, {248, 625, 17, 70, 2},
                {248, 805, 17, 70, 2}, {300, 200, 110, 110, 0},
                {306, 440, 17, 70, 2}, {306, 625, 17, 70, 2},
                {306, 805, 17, 70, 2}, {354, 200, 110, 110, 0},
                {360, 440, 17, 70, 2}, {360, 625, 17, 70, 2},
                {415, 200, 110, 110, 0}, {475, 200, 110, 110, 0},
                {535, 200, 110, 110, 0}, {407, 440, 17, 70, 2},
                {432, 440, 17, 70, 2}, {467, 440, 17, 70, 2},
                {492, 440, 17, 70, 2}, {527, 440, 17, 70, 2},
                {552, 440, 17, 70, 2}, {727, 440, 17, 70, 2},
                {590, 200, 110, 110, 0}, {650, 200, 110, 110, 0},
                {710, 200, 110, 110, 0}, {582, 440, 17, 70, 2},
                {607, 440, 17, 70, 2}, {642, 440, 17, 70, 2},
                {667, 440, 17, 70, 2}, {702, 440, 17, 70, 2},
                {775, 200, 110, 110, 0}, {825, 200, 110, 110, 0},
                {875, 200, 110, 110, 0}, {925, 200, 110, 110, 0},
                {775, 440, 110, 110, 0}, {825, 440, 110, 110, 0},
                {875, 440, 110, 110, 0}, {925, 440, 110, 110, 0},
                {30, 100, 110, 110, 0}, {110, 315, 17, 70, 2},
                {360, 805, 17, 70, 2}, {100, 100, 110, 110, 0},
                {30, 470, 110, 110, 0},
            };
            static const char* ids[45] = {
                "glide", "unison", "osc2Detune", "lfoFreq", "lfoSine",
                "lfoSquare", "lfoSH", "fmDepth", "fmOsc1", "fmOsc2",
                "fmFilt", "pwmDepth", "pwmOsc1", "pwmOsc2",
                "osc1Transpose", "oscPWPanel", "osc2Tune", "osc1Saw",
                "osc1Pulse", "osc1Env", "sync", "osc2Saw", "osc2Pulse",
                "filter12_24", "cutoff", "resonance", "modLevel",
                "mixOsc1", "vcfKbd", "mixOsc2Half", "mixOsc2Full",
                "mixNoise", "vcfAttack", "vcfDecay", "vcfSustain",
                "vcfRelease", "vcaAttack", "vcaDecay", "vcaSustain",
                "vcaRelease", "masterVolume", "reset", "tremolo",
                "balance", "masterTuning"};
            int probeOk = 0;
            for (int i = 0; i < 45; ++i)
            {
                const bool isKnob = devs[i][4] < 1.5f;
                const std::string id = std::string("a_") + ids[i];
                const bool isStep = (i == 14 || i == 16);
                const float devVal = i == 14 ? 2.0f
                                     : i == 16 ? 24.0f
                                     : isKnob ? 0.5f : 0.0f;
                bp.syncingToGui = true;
                bjSetDevice(g_win, i, devVal);
                bp.syncingToGui = false;
                if (i == 14) setRawInt(bp, id.c_str(), 2, 5);
                else if (i == 16) setRawInt(bp, id.c_str(), 24, 47);
                else setParam(bp, id.c_str(), isKnob ? 0.5f : 0.0f);
                if (i == 15)
                {
                    setParam(bp, "a_osc1PW", 0.5f);
                    setParam(bp, "a_osc2PW", 0.5f);
                }
                const float before = raw(bp, id.c_str());
                if (isKnob)
                    dragKnob(devs[i][0], devs[i][1], devs[i][2],
                             devs[i][3], true);
                else
                    clickDev(devs[i][0], devs[i][1], devs[i][2],
                             devs[i][3]);
                const float after = raw(bp, id.c_str());
                bool ok =
                    std::abs(after - before) > (isStep ? 0.5f : 0.01f);
                if (i == 15) // PW knob routes to pwSelect oscillator
                    ok = std::abs(raw(bp, "a_osc1PW") - 0.5f) > 0.01f
                         || std::abs(raw(bp, "a_osc2PW") - 0.5f) > 0.01f;
                if (ok)
                    ++probeOk;
                std::snprintf(detail, sizeof(detail),
                              "dev %d %s %.3f -> %.3f", i, ids[i],
                              before, after);
                audit((juce::String("probe A ") + ids[i]).toRawUTF8(),
                      ok, detail);
            }
            std::snprintf(detail, sizeof(detail), "probes %d/45", probeOk);
            audit("brighton mouse probes A", probeOk == 45, detail);

            // LayerSelect: panel now edits layer B.
            clickDev(495, 805, 17, 70); // dev 70
            const int panelLayer = bjPanelLayer();
            bp.syncingToGui = true;
            bjSetDevice(g_win, 24, 0.5f);
            bp.syncingToGui = false;
            setParam(bp, "b_cutoff", 0.5f);
            const float aCutBefore = raw(bp, "a_cutoff");
            dragKnob(590, 200, 110, 110, true);
            std::snprintf(detail, sizeof(detail),
                          "panelLayer %d b_cutoff 0.500 -> %.3f "
                          "a_cutoff %.3f -> %.3f",
                          panelLayer, raw(bp, "b_cutoff"), aCutBefore,
                          raw(bp, "a_cutoff"));
            audit("70 layer select edits B",
                  panelLayer == 1
                      && std::abs(raw(bp, "b_cutoff") - 0.5f) > 0.01f
                      && std::abs(raw(bp, "a_cutoff") - aCutBefore) < 0.001f,
                  detail);
            clickDev(495, 805, 17, 70); // back to A
            std::snprintf(detail, sizeof(detail), "panelLayer %d",
                          bjPanelLayer());
            audit("70 layer select back to A", bjPanelLayer() == 0, detail);

            // Mode buttons + split point by panel key.
            clickDev(407, 805, 17, 70); // Poly
            const int modePoly = (int) raw(bp, "mode");
            clickDev(437, 805, 17, 70); // Split
            const int modeSplit = (int) raw(bp, "mode");
            clickXY(400, 320); // panel key sets split point
            const int splitPt = (int) raw(bp, "splitPoint");
            clickDev(467, 805, 17, 70); // Layer
            const int modeLayer = (int) raw(bp, "mode");
            std::snprintf(detail, sizeof(detail),
                          "poly %d split %d splitPoint %d layer %d",
                          modePoly, modeSplit, splitPt, modeLayer);
            audit("45/46/47 mode + split key",
                  modePoly == 0 && modeSplit == 1 && splitPt >= 12
                      && splitPt <= 100 && modeLayer == 2,
                  detail);

            // Hold = chord, Function, arp dir/range, seq, rate.
            setupClean(bp, 0);
            clickDev(71, 315, 17, 70); // Hold on
            auto holdX = renderNote(bp, 60, 0.9);
            const double holdWeak =
                goertzel(holdX, noteFreq(67), 0.35, 0.85);
            clickDev(71, 315, 17, 70); // Hold off
            std::snprintf(detail, sizeof(detail),
                          "panel hold chord G partial %.4f", holdWeak);
            audit("48 hold panel chord", holdWeak > 0.008, detail);

            clickDev(29, 695, 17, 70); // Function on
            const float fnMem = bjMemParam(71);
            clickDev(29, 695, 17, 70); // Function off
            std::snprintf(detail, sizeof(detail), "function mem %.1f", fnMem);
            audit("71 function", fnMem != 0.0f, detail);

            clickDev(58, 695, 17, 70); // arp dir down (also arp on)
            const int dirDown = (int) raw(bp, "arpDir");
            clickDev(87, 695, 17, 70); // up-down
            const int dirUd = (int) raw(bp, "arpDir");
            clickDev(116, 695, 17, 70); // up
            const int dirUp = (int) raw(bp, "arpDir");
            clickDev(116, 695, 17, 70); // arp off
            std::snprintf(detail, sizeof(detail), "arpDir %d %d %d",
                          dirDown, dirUd, dirUp);
            audit("72/73/74 arp direction",
                  dirDown == 0 && dirUd == 1 && dirUp == 2, detail);

            clickDev(58, 805, 17, 70);
            const int range0 = (int) raw(bp, "arpRange");
            clickDev(87, 805, 17, 70);
            const int range1 = (int) raw(bp, "arpRange");
            clickDev(116, 805, 17, 70);
            const int range2 = (int) raw(bp, "arpRange");
            std::snprintf(detail, sizeof(detail), "arpRange %d %d %d",
                          range0, range1, range2);
            audit("76/77/78 arp range",
                  range0 == 0 && range1 == 1 && range2 == 2, detail);

            setupClean(bp, 0);
            setParam(bp, "seqRate", 0.85f);
            clickDev(29, 805, 17, 70); // Sequence on
            auto panelSeqX = renderNote(bp, 60, 1.4);
            clickDev(29, 805, 17, 70); // off
            const double ps60 = goertzel(panelSeqX, noteFreq(60), 0.08, 0.18);
            const double ps64 = goertzel(panelSeqX, noteFreq(64), 0.28, 0.38);
            std::snprintf(detail, sizeof(detail),
                          "panel seq partials C %.4f E %.4f", ps60, ps64);
            audit("75 sequence panel", ps60 > 0.01 && ps64 > 0.01,
                  detail);

            bp.syncingToGui = true;
            bjSetDevice(g_win, 79, 0.5f);
            bp.syncingToGui = false;
            setParam(bp, "seqRate", 0.5f);
            dragKnob(100, 470, 110, 110, true);
            std::snprintf(detail, sizeof(detail), "seqRate 0.500 -> %.3f",
                          raw(bp, "seqRate"));
            audit("79 seq rate knob",
                  std::abs(raw(bp, "seqRate") - 0.5f) > 0.01f, detail);

            // AutoTune resets detune + master tune both layers.
            bp.syncingToGui = true;
            bjSetDevice(g_win, 2, 0.9f);
            bjSetDevice(g_win, 44, 0.9f);
            bp.syncingToGui = false;
            setParam(bp, "a_osc2Detune", 0.9f);
            setParam(bp, "a_masterTuning", 0.9f);
            setParam(bp, "b_osc2Detune", 0.9f);
            setParam(bp, "b_masterTuning", 0.9f);
            clickDev(30, 315, 17, 70); // AutoTune checkbutton
            std::snprintf(detail, sizeof(detail),
                          "autotune A detune %.3f tune %.3f B detune %.3f",
                          raw(bp, "a_osc2Detune"),
                          raw(bp, "a_masterTuning"),
                          raw(bp, "b_osc2Detune"));
            audit("49 autotune",
                  std::abs(raw(bp, "a_osc2Detune") - 0.5f) < 0.02f
                      && std::abs(raw(bp, "a_masterTuning") - 0.5f) < 0.02f
                      && std::abs(raw(bp, "b_osc2Detune") - 0.5f) < 0.02f,
                  detail);

            // Programmer: bank 51..58 (x 562+18n), location
            // 59..66 (x 715+18n), load 50 (535), save 67 (868),
            // all y=805.
            auto clickBank = [&](int b) {
                clickDev(562.0f + 18.0f * (b - 1), 805, 17, 70);
            };
            auto clickLoc = [&](int l) {
                clickDev(715.0f + 18.0f * (l - 1), 805, 17, 70);
            };
            auto clickLoad = [&]() { clickDev(535, 805, 17, 70); };
            auto clickSave = [&]() { clickDev(868, 805, 17, 70); };

            clickBank(1); clickLoc(2); clickLoad(); // factory 12
            std::snprintf(detail, sizeof(detail),
                          "slot12 A cutoff %.3f (0.116) transp %.0f (2) "
                          "tune %.0f (31) B cutoff %.3f (0.786)",
                          raw(bp, "a_cutoff"), raw(bp, "a_osc1Transpose"),
                          raw(bp, "a_osc2Tune"), raw(bp, "b_cutoff"));
            audit("memory load factory 12",
                  std::abs(raw(bp, "a_cutoff") - 0.116f) < 0.02f
                      && (int) raw(bp, "a_osc1Transpose") == 2
                      && (int) raw(bp, "a_osc2Tune") == 31
                      && std::abs(raw(bp, "b_cutoff") - 0.786f) < 0.02f,
                  detail);

            clickBank(8); clickLoc(8); clickLoad(); // factory 88
            std::snprintf(detail, sizeof(detail),
                          "slot88 A cutoff %.3f (0.101) mode %.0f (2)",
                          raw(bp, "a_cutoff"), raw(bp, "mode"));
            audit("memory load factory 88",
                  std::abs(raw(bp, "a_cutoff") - 0.101f) < 0.02f
                      && (int) raw(bp, "mode") == 2,
                  detail);

            // Save / recall user slot 18: both layers + mode.
            clickBank(1); clickLoc(8);
            bp.syncingToGui = true;
            bjSetDevice(g_win, 24, 0.33f);
            bp.syncingToGui = false;
            setParam(bp, "a_cutoff", 0.33f);
            clickDev(495, 805, 17, 70); // panel -> B
            bp.syncingToGui = true;
            bjSetDevice(g_win, 24, 0.66f);
            bp.syncingToGui = false;
            setParam(bp, "b_cutoff", 0.66f);
            clickDev(495, 805, 17, 70); // panel -> A
            clickDev(407, 805, 17, 70); // Poly mode saved in spare
            clickSave();
            bp.syncingToGui = true;
            bjSetDevice(g_win, 24, 0.9f);
            bp.syncingToGui = false;
            setParam(bp, "a_cutoff", 0.9f);
            setParam(bp, "b_cutoff", 0.1f);
            clickDev(467, 805, 17, 70); // Layer
            clickLoad();
            std::snprintf(detail, sizeof(detail),
                          "recall A cutoff %.3f B cutoff %.3f mode %.0f",
                          raw(bp, "a_cutoff"), raw(bp, "b_cutoff"),
                          raw(bp, "mode"));
            audit("memory save/recall dual+mode",
                  std::abs(raw(bp, "a_cutoff") - 0.33f) < 0.02f
                      && std::abs(raw(bp, "b_cutoff") - 0.66f) < 0.02f
                      && (int) raw(bp, "mode") == 0,
                  detail);

            // Empty slot 87 = FRE: params unchanged.
            const float beforeEmpty = raw(bp, "a_cutoff");
            clickBank(8); clickLoc(7); clickLoad();
            std::snprintf(detail, sizeof(detail),
                          "empty 87 A cutoff %.3f -> %.3f",
                          beforeEmpty, raw(bp, "a_cutoff"));
            audit("memory empty FRE",
                  std::abs(raw(bp, "a_cutoff") - beforeEmpty) < 0.001f,
                  detail);

            // Persistence: state roundtrip keeps params + slots.
            juce::MemoryBlock state;
            bp.getStateInformation(state);
            auto bp2Ptr = std::make_unique<ObxaProcessor>();
            ObxaProcessor& bp2 = *bp2Ptr;
            bp2.setStateInformation(state.getData(), (int) state.getSize());
            std::vector<float> slots((size_t) BJ_MEMORY_SLOTS
                                     * BJ_MEMORY_ACTIVE);
            std::vector<unsigned char> occupied((size_t) BJ_MEMORY_SLOTS);
            bjMemoryExport(slots.data(), occupied.data());
            const float saved18 = slots[(size_t) 18 * BJ_MEMORY_ACTIVE + 24];
            std::snprintf(detail, sizeof(detail),
                          "state A cutoff %.3f slot18 saved %.3f "
                          "occupied11 %d occupied88 %d",
                          raw(bp2, "a_cutoff"), saved18,
                          (int) occupied[11], (int) occupied[88]);
            audit("state persistence",
                  std::abs(raw(bp2, "a_cutoff") - raw(bp, "a_cutoff")) < 0.001f
                      && std::abs(saved18 - 0.33f) < 0.02f
                      && occupied[11] != 0 && occupied[88] != 0,
                  detail);

            // MIDI channel buttons 68/69.
            setupClean(bp, 0);
            clickDev(915, 805, 17, 70); // dev68 channel up -> base 1
            const double ch1Lvl = rms(renderNote(bp, 69, 0.5), 0.2, 0.45);
            auto ch2X = render(bp, 0.5,
                               {{0, juce::MidiMessage::noteOn(2, 69, 0.9f)}});
            const double ch2Lvl = rms(ch2X, 0.2, 0.45);
            clickDev(943, 805, 17, 70); // dev69 channel down -> base 0
            std::snprintf(detail, sizeof(detail),
                          "midi ch up: host ch1 rms %.4f ch2 %.3f",
                          ch1Lvl, ch2Lvl);
            audit("68/69 MIDI channel buttons",
                  ch1Lvl < 0.003 && ch2Lvl > 0.03, detail);

            // ---- Mods panel probes ----
            // 0 rate knob, 3 depth knob (panel-2 coords).
            auto dragModsKnob = [&](float relx, float rely) {
                int cx, cy;
                modsXY(relx, rely, 180, 180, cx, cy);
                const int r = 4;
                bjMouse(g_win, 0, cx - r, cy + r, 1);
                for (int i = 1; i <= 8; ++i)
                {
                    const double ang = -0.75 * kPi + 1.5 * kPi * i / 8.0;
                    bjMouse(g_win, 2, cx + (int) (r * std::sin(ang)),
                            cy - (int) (r * std::cos(ang)), 1);
                }
                bjMouse(g_win, 1, cx + r, cy + r, 1);
            };
            bp.syncingToGui = true;
            bjSetDevicePanel(g_win, 2, 0, 0.5f);
            bjSetDevicePanel(g_win, 2, 3, 0.5f);
            bp.syncingToGui = false;
            setParam(bp, "modLfoRate", 0.5f);
            setParam(bp, "modLfoDepth", 0.5f);
            dragModsKnob(70, 100);
            dragModsKnob(760, 100);
            std::snprintf(detail, sizeof(detail),
                          "mod rate 0.500 -> %.3f depth 0.500 -> %.3f",
                          raw(bp, "modLfoRate"), raw(bp, "modLfoDepth"));
            audit("mods 0/3 rate+depth knobs",
                  std::abs(raw(bp, "modLfoRate") - 0.5f) > 0.01f
                      && std::abs(raw(bp, "modLfoDepth") - 0.5f) > 0.01f,
                  detail);

            // 1 Lower / 2 Upper / 6/7/8 buttons / 9 narrow / 12 multi.
            auto probeModsBtn = [&](const char* id, float x, float y,
                                    const char* name) {
                const float before = raw(bp, id);
                clickMods(x, y, 130, 140);
                const float after = raw(bp, id);
                std::snprintf(detail, sizeof(detail), "%s %.0f -> %.0f",
                              id, before, after);
                audit(name, std::abs(after - before) > 0.5f, detail);
                clickMods(x, y, 130, 140); // restore
            };
            probeModsBtn("modLower", 525, 100, "mods 1 lower");
            probeModsBtn("modUpper", 380, 100, "mods 2 upper");
            probeModsBtn("modOsc1Btn", 25, 750, "mods 6 osc1");
            probeModsBtn("modOsc2Btn", 170, 750, "mods 7 osc2");
            probeModsBtn("modPwmBtn", 380, 750, "mods 8 pwm");
            {
                // Narrow sends no dispatch; poll happens on the
                // next mods message (editor reconciles live).
                const float before = raw(bp, "modNarrow");
                clickMods(525, 750, 130, 140);
                clickMods(525, 100, 130, 140); // lower off: poll
                clickMods(525, 100, 130, 140); // lower restore
                const float after = raw(bp, "modNarrow");
                std::snprintf(detail, sizeof(detail),
                              "modNarrow %.0f -> %.0f", before, after);
                audit("mods 9 narrow",
                      std::abs(after - before) > 0.5f, detail);
                clickMods(525, 750, 130, 140);
                clickMods(525, 100, 130, 140);
                clickMods(525, 100, 130, 140);
            }
            {
                const float before = raw(bp, "multiLfo");
                clickMods(115, 465, 110, 130);
                const float after = raw(bp, "multiLfo");
                std::snprintf(detail, sizeof(detail), "multi %.0f -> %.0f",
                              before, after);
                audit("mods 12 multi LFO",
                      std::abs(after - before) > 0.5f, detail);
                clickMods(115, 465, 110, 130);
            }

            // 4 bend slider (lower+upper on): pitch bends.
            setupClean(bp, 2);
            bp.syncingToGui = true;
            bjSetDevicePanel(g_win, 2, 1, 1.0f);
            bjSetDevicePanel(g_win, 2, 2, 1.0f);
            bjSetDevicePanel(g_win, 2, 9, 0.0f); // narrow off
            if (bjMemParam(134) != 0.0f)
                clickMods(525, 750, 130, 140);
            bp.syncingToGui = false;
            int sx, sy;
            modsXY(385, 280, 100, 450, sx, sy);
            dragModsSlider(385, true);
            const double bendPitch =
                measurePitch(renderNote(bp, 69, 0.6), 0.25, 0.55);
            releaseMouse(sx, sy - 18);
            std::snprintf(detail, sizeof(detail),
                          "bend slider pitch %.1f Hz (440 unbent)",
                          bendPitch);
            audit("mods 4 bend slider", bendPitch > 470.0, detail);

            // Narrow compresses bend.
            if (bjMemParam(134) == 0.0f)
                clickMods(525, 750, 130, 140); // narrow on
            modsXY(385, 280, 100, 450, sx, sy);
            dragModsSlider(385, true);
            const double narrowPitch =
                measurePitch(renderNote(bp, 69, 0.6), 0.25, 0.55);
            releaseMouse(sx, sy - 18);
            if (bjMemParam(134) != 0.0f)
                clickMods(525, 750, 130, 140); // narrow off
            std::snprintf(detail, sizeof(detail),
                          "narrow bend pitch %.1f vs wide %.1f",
                          narrowPitch, bendPitch);
            audit("mods narrow bend range",
                  narrowPitch > 445.0 && narrowPitch < bendPitch - 8.0,
                  detail);

            // 5 mod slider = CC1 both layers (mod PWM audible).
            setupClean(bp, 0);
            setParam(bp, "a_osc1Saw", 0.0f);
            setParam(bp, "a_osc1Pulse", 1.0f);
            setParam(bp, "modLfoRate", 0.6f);
            setParam(bp, "modLfoDepth", 1.0f);
            bp.syncingToGui = true;
            bjSetDevicePanel(g_win, 2, 1, 0.0f); // lower off
            bjSetDevicePanel(g_win, 2, 2, 1.0f); // upper on
            bjSetDevicePanel(g_win, 2, 8, 1.0f); // mod PWM on
            bp.syncingToGui = false;
            modsXY(520, 280, 100, 450, sx, sy);
            dragModsSlider(520, true);
            const double modSpread =
                brightnessSpread(renderNote(bp, 69, 1.2), 0.2, 1.1);
            releaseMouse(sx, sy - 18);
            std::snprintf(detail, sizeof(detail),
                          "mod slider PWM bright spread %.3f", modSpread);
            audit("mods 5 mod slider CC1", modSpread > 0.004, detail);

            // 10/11 transpose down/up.
            setupClean(bp, 0);
            clickMods(860, 750, 130, 140); // transpose up
            const double upPitch =
                measurePitch(renderNote(bp, 69, 0.6), 0.25, 0.55);
            clickMods(715, 750, 130, 140); // transpose down
            const double downPitch =
                measurePitch(renderNote(bp, 69, 0.6), 0.25, 0.55);
            clickMods(715, 750, 130, 140); // off
            std::snprintf(detail, sizeof(detail),
                          "transpose up %.1f down %.1f Hz",
                          upPitch, downPitch);
            audit("mods 10/11 transpose",
                  std::abs(upPitch - 880.0) < 25.0
                      && std::abs(downPitch - 220.0) < 10.0,
                  detail);

            // 13 copy layer A -> B.
            bp.syncingToGui = true;
            bjSetDevice(g_win, 24, 0.33f);
            bp.syncingToGui = false;
            setParam(bp, "a_cutoff", 0.33f);
            setParam(bp, "b_cutoff", 0.9f);
            clickMods(800, 465, 110, 130); // copy checkbutton
            std::snprintf(detail, sizeof(detail),
                          "copy b_cutoff 0.900 -> %.3f (a 0.33)",
                          raw(bp, "b_cutoff"));
            audit("mods 13 copy layer",
                  std::abs(raw(bp, "b_cutoff") - 0.33f) < 0.02f, detail);

            // Panel keyboard momentary.
            setupClean(bp, 2);
            clickXY(400, 300);
            auto keyX = render(bp, 0.6, {});
            const double keyLvl = rms(keyX, 0.15, 0.55);
            const double keyPitch = measurePitch(keyX, 0.15, 0.55);
            clickXY(400, 300); // toggle off
            const double keyOff = rms(render(bp, 0.8, {}), 0.45, 0.75);
            std::snprintf(detail, sizeof(detail),
                          "panel key rms %.3f pitch %.1f after %.4f",
                          keyLvl, keyPitch, keyOff);
            audit("panel keyboard momentary",
                  keyLvl > 0.01 && keyOff < keyLvl * 0.4, detail);
        }
        g_proc = nullptr;
    }

    std::printf("AUDIT RESULT: %s (%d failures)\n",
                failures == 0 ? "ALL PASS" : "FAILURES", failures);
    return failures == 0 ? 0 : 1;
}
