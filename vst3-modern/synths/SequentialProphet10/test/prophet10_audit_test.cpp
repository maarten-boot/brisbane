// prophet10_audit_test.cpp — Bristol - Sequential Prophet-10 audit.
// Every Brighton panel device: dispatch (real Brighton mouse probe)
// -> APVTS parameter -> measured DSP effect, for both manuals,
// plus Dual/Layer/Poly modes, balance/panning, arp/seq/chord,
// memory, pedal/panic/keyboard. Bristol originals
// (brightonProphet10.c / bristolprophet.c / prophet11+12.mem) are
// ground truth. Run from the synth folder so bitmaps/ is found:
//   ./BristolSequentialProphet10Tests [bitmapRoot]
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
    std::printf("AUDIT %-38s %s %s\n", what, ok ? "WORKS" : "BROKEN",
                detail);
    if (!ok)
        ++failures;
}
static constexpr double kSr = 44100.0;
static constexpr int kBlock = 512;
static constexpr double kPi = 3.14159265358979;

struct Event { int at; juce::MidiMessage msg; };
struct Stereo { std::vector<float> l, r; };
static Stereo render(Prophet10Processor& p, double seconds,
                     std::vector<Event> events);
static void setParam(Prophet10Processor& p, const char* id, float norm)
{
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, norm));
}
static void setRawInt(Prophet10Processor& p, const char* id, int v, int hi)
{
    setParam(p, id, (float) v / (float) hi);
}
static float raw(Prophet10Processor& p, const char* id)
{
    return p.apvts.getRawParameterValue(id)->load();
}
static juce::String lid(int layer, const char* base)
{
    return juce::String(layer == 0 ? "u_" : "l_") + base;
}
static void setL(Prophet10Processor& p, int layer, const char* base, float v)
{
    setParam(p, lid(layer, base).toRawUTF8(), v);
}
static void setLInt(Prophet10Processor& p, int layer, const char* base,
                    int v, int hi)
{
    setRawInt(p, lid(layer, base).toRawUTF8(), v, hi);
}
static float rawL(Prophet10Processor& p, int layer, const char* base)
{
    return raw(p, lid(layer, base).toRawUTF8());
}
// Clean baseline per layer: Osc A ramp only at 1x, filter open,
// sustain 1, all mod destinations off. Dual mode, master vol 1,
// balance centred (tests set balance to isolate a manual),
// tuning centred, A-440 off, wheels/pedal reset on both channels.
static void setupClean(Prophet10Processor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    for (int layer = 0; layer < 2; ++layer)
    {
        const char* floats[] = {
            "polyModFilt", "polyModOscB", "wheelMix", "glide", "mixB",
            "mixNoise", "resonance", "vcfEnv"};
        for (auto* id : floats)
            setL(p, layer, id, 0.0f);
        const char* off[] = {
            "pmFreqA", "pmPwA", "pmFilter", "lfoRamp", "lfoSquare",
            "wmFreqA", "wmFreqB", "wmPwA", "wmPwB", "wmFilter",
            "oscAPulse", "oscASync", "oscBTri", "oscBPulse", "oscBLfo",
            "unison", "vcfKbd"};
        for (auto* id : off)
            setL(p, layer, id, 0.0f);
        const char* on[] = {"lfoTri", "oscARamp", "oscBRamp", "oscBKbd"};
        for (auto* id : on)
            setL(p, layer, id, 1.0f);
        setLInt(p, layer, "oscATranspose", 2, 5);
        setLInt(p, layer, "oscBTranspose", 2, 5);
        setL(p, layer, "oscAPW", 0.5f);
        setL(p, layer, "oscBPW", 0.5f);
        setL(p, layer, "oscBTune", 0.5f);
        setL(p, layer, "lfoFreq", 0.3f);
        setL(p, layer, "mixA", 1.0f);
        setL(p, layer, "cutoff", 1.0f);
        setL(p, layer, "vcfAttack", 0.0f);
        setL(p, layer, "vcfDecay", 0.1f);
        setL(p, layer, "vcfSustain", 1.0f);
        setL(p, layer, "vcfRelease", 0.1f);
        setL(p, layer, "vcaAttack", 0.0f);
        setL(p, layer, "vcaDecay", 0.1f);
        setL(p, layer, "vcaSustain", 1.0f);
        setL(p, layer, "vcaRelease", 0.1f);
        setL(p, layer, "layerTuning", 0.5f);
        setL(p, layer, "layerVolume", 1.0f);
        setL(p, layer, "layerPanning", 0.5f);
    }
    setRawInt(p, "mode", 0, 2); // Dual
    p.applyGuiMode(0);
    setParam(p, "masterVolume", 1.0f);
    setParam(p, "masterBalance", 0.5f);
    setParam(p, "masterTune", 0.5f);
    setParam(p, "a440", 0.0f);
    std::vector<Event> reset;
    for (int ch = 1; ch <= 2; ++ch)
    {
        reset.push_back({0, juce::MidiMessage::controllerEvent(ch, 123, 0)});
        reset.push_back({0, juce::MidiMessage::controllerEvent(ch, 64, 0)});
        reset.push_back({0, juce::MidiMessage::controllerEvent(ch, 1, 0)});
        reset.push_back({0, juce::MidiMessage::pitchWheel(ch, 8192)});
    }
    render(p, 0.6, reset);
}
static Stereo render(Prophet10Processor& p, double seconds,
                     std::vector<Event> events)
{
    const int total = (int) (seconds * kSr);
    Stereo out;
    out.l.reserve((size_t) total);
    out.r.reserve((size_t) total);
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
        out.l.insert(out.l.end(), buf.getReadPointer(0),
                     buf.getReadPointer(0) + n);
        out.r.insert(out.r.end(), buf.getReadPointer(1),
                     buf.getReadPointer(1) + n);
        pos += n;
    }
    return out;
}
static std::vector<float> renderNote(Prophet10Processor& p, int note,
                                     double seconds, int channel = 1)
{
    return render(p, seconds,
                  {{0, juce::MidiMessage::noteOn(channel, note, 0.9f)}}).l;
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
static Prophet10Processor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value, int chan)
{
    if (g_proc)
        g_proc->handleBrightonMsg(controller, oper, value, chan);
}
// Panel geometry (brightonProphet10.c pro10App resources, 1000-scale
// in a 745x410 window): panel0 (15,5,970,500), upper keys
// (148,505,860,240), upper mods (15,505,135,240), lower keys
// (153,745,850,240), lower mods (18,745,136,240).
struct PanelGeom { double x, y, w, h; };
static const PanelGeom kPanels[5] = {
    {15.0 / 1000 * 745, 5.0 / 1000 * 410, 970.0 / 1000 * 745,
     500.0 / 1000 * 410},
    {148.0 / 1000 * 745, 505.0 / 1000 * 410, 860.0 / 1000 * 745,
     240.0 / 1000 * 410},
    {15.0 / 1000 * 745, 505.0 / 1000 * 410, 135.0 / 1000 * 745,
     240.0 / 1000 * 410},
    {153.0 / 1000 * 745, 745.0 / 1000 * 410, 850.0 / 1000 * 745,
     240.0 / 1000 * 410},
    {18.0 / 1000 * 745, 745.0 / 1000 * 410, 136.0 / 1000 * 745,
     240.0 / 1000 * 410},
};
static void devXY(int panel, float relx, float rely, float relw, float relh,
                  int& x, int& y)
{
    const auto& g = kPanels[panel];
    double aw = relw * g.w / 1000.0, ah = relh * g.h / 1000.0;
    if (relw > 50.0f && panel == 0)
    { const double m = std::min(aw, ah); aw = ah = m; }
    x = (int) (g.x + relx * g.w / 1000.0 + aw / 2.0);
    y = (int) (g.y + rely * g.h / 1000.0 + ah / 2.0);
}
static void clickXY(int x, int y)
{
    bjMouse(g_win, 0, x, y, 1);
    bjMouse(g_win, 1, x, y, 1);
}
static void clickDev(float relx, float rely, float relw, float relh,
                     int panel = 0)
{
    int x, y;
    devXY(panel, relx, rely, relw, relh, x, y);
    clickXY(x, y);
}
// Angular drag around knob centre (Brighton rotary).
static void dragKnob(float relx, float rely, float relw, float relh,
                     bool up, int panel = 0)
{
    int cx, cy;
    devXY(panel, relx, rely, relw, relh, cx, cy);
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

    // ---- defaults: upper prophet11, lower prophet12, globals ------
    {
        Prophet10Processor p;
        bool ok = std::abs(rawL(p, 0, "polyModFilt") - 0.9938f) < 0.01f
                  && (int) rawL(p, 0, "oscATranspose") == 1
                  && std::abs(rawL(p, 0, "layerVolume") - 0.9922f) < 0.01f
                  && std::abs(rawL(p, 0, "layerPanning") - 0.5f) < 0.01f
                  && (int) rawL(p, 1, "oscATranspose") == 4
                  && (int) rawL(p, 1, "oscBTranspose") == 3
                  && std::abs(rawL(p, 1, "cutoff") - 0.0635f) < 0.01f
                  && std::abs(rawL(p, 1, "layerPanning") - 0.5384f) < 0.01f
                  && (int) raw(p, "mode") == 0
                  && std::abs(raw(p, "masterVolume") - 0.8f) < 0.01f
                  && std::abs(raw(p, "masterBalance") - 0.5f) < 0.01f
                  && std::abs(raw(p, "masterTune") - 0.5f) < 0.01f
                  && raw(p, "panelUpper") > 0.5f;
        std::snprintf(detail, sizeof(detail),
                      "uTransp %.0f lTransp %.0f lCut %.3f mode %.0f vol %.2f",
                      rawL(p, 0, "oscATranspose"),
                      rawL(p, 1, "oscATranspose"), rawL(p, 1, "cutoff"),
                      raw(p, "mode"), raw(p, "masterVolume"));
        audit("defaults 11/12/globals", ok, detail);
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
        double upLvl = rms(renderNote(p, 69, 0.8, 1), 0.3, 0.75);
        double loLvl = rms(renderNote(p, 69, 0.8, 2), 0.3, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "dual default upper(ch1) rms %.3f lower(ch2) %.3f",
                      upLvl, loLvl);
        audit("defaults sound both manuals",
              upLvl > 0.003 && loLvl > 0.003, detail);
    }

    Prophet10Processor p;
    const int U = 0, Lr = 1;
    // ---- upper: basic note / polyphony / stealing / unison --------
    {
        setupClean(p); setParam(p, "masterBalance", 1.0f);
        auto x = renderNote(p, 69, 0.6);
        double pitch = measurePitch(x, 0.2, 0.55);
        std::snprintf(detail, sizeof(detail), "A4 pitch %.1f Hz rms %.3f",
                      pitch, rms(x, 0.2, 0.55));
        audit("upper note A4", std::abs(pitch - 440.0) < 6.0
                                   && rms(x, 0.2, 0.55) > 0.03, detail);

        setupClean(p); setParam(p, "masterBalance", 1.0f);
        std::vector<Event> chord;
        const int notes[5] = {48, 55, 60, 64, 67};
        for (int n : notes)
            chord.push_back({0, juce::MidiMessage::noteOn(1, n, 0.9f)});
        auto cx = render(p, 0.8, chord).l;
        double weakest = 1e9;
        for (int n : notes)
            weakest = std::min(weakest, goertzel(cx, noteFreq(n), 0.3, 0.75));
        std::snprintf(detail, sizeof(detail),
                      "5-note chord weakest fundamental %.3f", weakest);
        audit("upper polyphony 5", weakest > 0.01, detail);

        chord.push_back({(int) (0.8 * kSr),
                         juce::MidiMessage::noteOn(1, 76, 0.9f)});
        auto sx = render(p, 1.6, chord).l;
        double stolen = goertzel(sx, noteFreq(48), 1.1, 1.55);
        double newest = goertzel(sx, noteFreq(76), 1.1, 1.55);
        std::snprintf(detail, sizeof(detail),
                      "after 6th note: 48 %.3f 76 %.3f", stolen, newest);
        audit("upper stealing oldest",
              newest > 0.01 && stolen < newest * 0.6, detail);

        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "mixA", 0.2f);
        double single = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "mixA", 0.2f); setL(p, U, "unison", 1.0f);
        double uni = rms(renderNote(p, 69, 0.6), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "single rms %.3f unison rms %.3f (5 voices)",
                      single, uni);
        audit("U29 unison", uni > single * 1.8, detail);
    }

    // ---- modes: dual isolation / layer / poly 10 / lowkey ---------
    {
        // Dual: upper transpose 2 (440), lower transpose 3 (880).
        setupClean(p);
        setLInt(p, Lr, "oscATranspose", 3, 5);
        double ch1 = measurePitch(renderNote(p, 69, 0.6, 1), 0.2, 0.55);
        setupClean(p);
        setLInt(p, Lr, "oscATranspose", 3, 5);
        double ch2 = measurePitch(renderNote(p, 69, 0.6, 2), 0.2, 0.55);
        setupClean(p);
        double ch3 = rms(renderNote(p, 69, 0.6, 3), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "dual ch1 %.1f ch2 %.1f ch3 rms %.4f", ch1, ch2, ch3);
        audit("mode Dual channel split",
              std::abs(ch1 - 440.0) < 8.0 && std::abs(ch2 - 880.0) < 15.0
                  && ch3 < 0.005,
              detail);

        // Layer: one channel plays both manuals.
        setupClean(p);
        setRawInt(p, "mode", 1, 2); p.applyGuiMode(1);
        setLInt(p, Lr, "oscATranspose", 3, 5);
        auto lx = renderNote(p, 69, 0.6, 1);
        double g440 = goertzel(lx, 440.0, 0.2, 0.55);
        setupClean(p);
        setRawInt(p, "mode", 1, 2); p.applyGuiMode(1);
        setLInt(p, Lr, "oscATranspose", 3, 5);
        setL(p, U, "cutoff", 0.05f); // kill upper + its harmonic 2
        auto lx2 = renderNote(p, 69, 0.6, 1);
        double g880 = goertzel(lx2, 880.0, 0.2, 0.55);
        setupClean(p);
        setRawInt(p, "mode", 1, 2); p.applyGuiMode(1);
        double ch2lvl = rms(renderNote(p, 69, 0.6, 2), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "layer ch1 440 %.3f 880 %.3f ch2 rms %.4f",
                      g440, g880, ch2lvl);
        audit("mode Layer both manuals",
              g440 > 0.01 && g880 > 0.01 && ch2lvl < 0.005, detail);

        // Poly: upper 10 voices, 11th steals oldest.
        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setRawInt(p, "mode", 2, 2); p.applyGuiMode(2);
        std::vector<Event> chord;
        const int notes[10] = {41, 48, 53, 57, 60, 64, 67, 72, 76, 79};
        for (int n : notes)
            chord.push_back({0, juce::MidiMessage::noteOn(1, n, 0.9f)});
        auto cx = render(p, 0.8, chord).l;
        double weakest = 1e9;
        for (int n : notes)
            weakest = std::min(weakest, goertzel(cx, noteFreq(n), 0.3, 0.75));
        chord.push_back({(int) (0.8 * kSr),
                         juce::MidiMessage::noteOn(1, 84, 0.9f)});
        auto sx = render(p, 1.6, chord).l;
        double stolen = goertzel(sx, noteFreq(41), 1.1, 1.55);
        double newest = goertzel(sx, noteFreq(84), 1.1, 1.55);
        std::snprintf(detail, sizeof(detail),
                      "10-note weakest %.3f after 11th: 41 %.3f 84 %.3f",
                      weakest, stolen, newest);
        audit("mode Poly 10 voices + steal",
              weakest > 0.005 && newest > 0.005 && stolen < newest * 0.7,
              detail);

        // Poly lower lowkey 127: balance to lower only; note 60
        // silent, note 126 silent, note 127 sounds (Bristol
        // lowkey<=key check, pro10DLP BRISTOL_LOWKEY|127).
        setupClean(p); setParam(p, "masterBalance", 0.0f);
        setRawInt(p, "mode", 2, 2); p.applyGuiMode(2);
        double n60 = rms(renderNote(p, 60, 0.5, 1), 0.2, 0.45);
        double n126 = rms(renderNote(p, 126, 0.5, 1), 0.2, 0.45);
        double n127 = rms(renderNote(p, 127, 0.5, 1), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "poly lower rms note60 %.4f note126 %.4f note127 %.3f",
                      n60, n126, n127);
        audit("mode Poly lower lowkey127",
              n60 < 0.005 && n126 < 0.005 && n127 > 0.01, detail);
    }

    // ---- balance / panning / tuning / layer volume ----------------
    {
        setupClean(p); setParam(p, "masterBalance", 1.0f);
        auto upOnly = render(p, 0.6,
                             {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                              {0, juce::MidiMessage::noteOn(2, 69, 0.9f)}});
        setupClean(p); setParam(p, "masterBalance", 0.0f);
        auto loOnly = render(p, 0.6,
                             {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                              {0, juce::MidiMessage::noteOn(2, 69, 0.9f)}});
        setupClean(p); setParam(p, "masterVolume", 0.25f);
        double quiet = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p);
        double loud = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "bal1 rms %.3f bal0 %.3f vol.25 %.3f vol1 %.3f",
                      rms(upOnly.l, 0.2, 0.55), rms(loOnly.l, 0.2, 0.55),
                      quiet, loud);
        audit("54/55 master vol/balance",
              rms(upOnly.l, 0.2, 0.55) > 0.03
                  && rms(loOnly.l, 0.2, 0.55) > 0.03
                  && loud > quiet * 2.0,
              detail);
        // Balance really selects manual: upper 440 vs lower 880.
        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setLInt(p, Lr, "oscATranspose", 3, 5);
        setL(p, U, "cutoff", 0.05f); // kill upper harmonic 2
        auto bx = render(p, 0.6,
                         {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                          {0, juce::MidiMessage::noteOn(2, 69, 0.9f)}}).l;
        double b440 = goertzel(bx, 440.0, 0.2, 0.55);
        double b880 = goertzel(bx, 880.0, 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "balance=upper: 440 %.3f 880 %.3f", b440, b880);
        audit("55 balance selects upper", b440 > b880 * 3.0, detail);

        // Layer panning: pan 0 = left only, pan 1 = right only.
        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "layerPanning", 0.0f);
        auto panL = render(p, 0.6,
                           {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        setL(p, U, "layerPanning", 1.0f);
        auto panR = render(p, 0.6,
                           {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        std::snprintf(detail, sizeof(detail),
                      "pan0 L %.3f R %.4f pan1 L %.4f R %.3f",
                      rms(panL.l, 0.2, 0.55), rms(panL.r, 0.2, 0.55),
                      rms(panR.l, 0.2, 0.55), rms(panR.r, 0.2, 0.55));
        audit("47 layer panning",
              rms(panL.l, 0.2, 0.55) > 0.03 && rms(panL.r, 0.2, 0.55) < 0.005
                  && rms(panR.r, 0.2, 0.55) > 0.03
                  && rms(panR.l, 0.2, 0.55) < 0.005,
              detail);

        // Layer tuning + master tune combine (pro10Tune clamp).
        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "layerTuning", 1.0f);
        double sharp = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setParam(p, "masterTune", 0.0f);
        double flat = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "layerTuning", 1.0f); setParam(p, "masterTune", 1.0f);
        double clamped = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "layerTune max %.1f masterTune min %.1f both max %.1f (clamp ~466)",
                      sharp, flat, clamped);
        audit("45/56 layer+master tuning",
              std::abs(sharp - 466.2) < 8.0 && std::abs(flat - 413.8) < 8.0
                  && std::abs(clamped - 466.2) < 8.0,
              detail);

        setupClean(p); setParam(p, "masterBalance", 0.0f);
        setL(p, Lr, "layerVolume", 0.25f);
        double loQuiet = rms(renderNote(p, 69, 0.5, 2), 0.2, 0.45);
        setL(p, Lr, "layerVolume", 1.0f);
        double loLoud = rms(renderNote(p, 69, 0.5, 2), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "lower layerVol .25 rms %.3f 1 rms %.3f",
                      loQuiet, loLoud);
        audit("46 lower layer volume", loLoud > loQuiet * 2.0, detail);
    }

    // ---- upper glide ------------------------------------------------
    {
        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "unison", 1.0f); setL(p, U, "glide", 0.35f);
        auto x = render(p, 1.6,
                        {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                         {(int) (0.4 * kSr),
                          juce::MidiMessage::noteOn(1, 72, 0.9f)}}).l;
        double early = measurePitch(x, 0.45, 0.65);
        double late = measurePitch(x, 1.3, 1.55);
        std::snprintf(detail, sizeof(detail),
                      "glide early %.1f late %.1f Hz (C5=523)", early, late);
        audit("U28 glide", early < 480.0 && std::abs(late - 523.3) < 12.0,
              detail);
    }

    // ---- upper Osc A --------------------------------------------------
    {
        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setLInt(p, U, "oscATranspose", 0, 5);
        double lo = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setLInt(p, U, "oscATranspose", 3, 5);
        double hi = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "transpose 0 %.1f Hz (110) 3 %.1f Hz (880)", lo, hi);
        audit("U15 oscA transpose",
              std::abs(lo - 110.0) < 4.0 && std::abs(hi - 880.0) < 15.0,
              detail);

        setupClean(p); setParam(p, "masterBalance", 1.0f);
        double rampBright = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setL(p, U, "oscARamp", 0.0f);
        double silent = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setL(p, U, "oscAPulse", 1.0f);
        double pulseBright = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "ramp bright %.3f off rms %.4f pulse bright %.3f",
                      rampBright, silent, pulseBright);
        audit("U16/17 oscA ramp/pulse",
              silent < 0.01 && std::abs(rampBright - pulseBright) > 0.005,
              detail);

        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "oscARamp", 0.0f); setL(p, U, "oscAPulse", 1.0f);
        setL(p, U, "oscAPW", 0.5f);
        auto sq50 = renderNote(p, 69, 0.5);
        double h50 = goertzel(sq50, 880.0, 0.2, 0.45)
                     / std::max(1e-9, goertzel(sq50, 440.0, 0.2, 0.45));
        setL(p, U, "oscAPW", 0.1f);
        auto sq10 = renderNote(p, 69, 0.5);
        double h10 = goertzel(sq10, 880.0, 0.2, 0.45)
                     / std::max(1e-9, goertzel(sq10, 440.0, 0.2, 0.45));
        std::snprintf(detail, sizeof(detail),
                      "harm2 pw.5 %.3f pw.1 %.3f", h50, h10);
        audit("U18 oscA PW", h10 > h50 + 0.05, detail);

        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setLInt(p, U, "oscBTranspose", 3, 5);
        double freePitch = measurePitch(renderNote(p, 69, 0.6), 0.2, 0.55);
        setL(p, U, "oscASync", 1.0f);
        double syncPitch = measurePitch(renderNote(p, 69, 0.6), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "free %.1f sync %.1f Hz (B=880)", freePitch, syncPitch);
        audit("U19 oscA sync",
              std::abs(freePitch - 440.0) < 8.0 && syncPitch > 700.0,
              detail);
    }

    // ---- upper Osc B --------------------------------------------------
    {
        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "mixA", 0.0f); setL(p, U, "mixB", 1.0f);
        double pitch = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setLInt(p, U, "oscBTranspose", 3, 5);
        double hi = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        setLInt(p, U, "oscBTranspose", 2, 5); setL(p, U, "oscBTune", 1.0f);
        double tuned = measurePitch(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "oscB %.1f transp3 %.1f tune max %.1f Hz (+7st)",
                      pitch, hi, tuned);
        audit("U20/21 oscB transpose/tune",
              std::abs(pitch - 440.0) < 6.0 && std::abs(hi - 880.0) < 15.0
                  && std::abs(tuned - 659.3) < 15.0,
              detail);

        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "mixA", 0.0f); setL(p, U, "mixB", 1.0f);
        double rampBright = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setL(p, U, "oscBRamp", 0.0f); setL(p, U, "oscBTri", 1.0f);
        double triBright = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setL(p, U, "oscBTri", 0.0f); setL(p, U, "oscBPulse", 1.0f);
        setL(p, U, "oscBPW", 0.1f);
        auto pulseX = renderNote(p, 69, 0.5);
        double h10 = goertzel(pulseX, 880.0, 0.2, 0.45)
                     / std::max(1e-9, goertzel(pulseX, 440.0, 0.2, 0.45));
        setL(p, U, "oscBPW", 0.5f);
        auto pulse50 = renderNote(p, 69, 0.5);
        double h50 = goertzel(pulse50, 880.0, 0.2, 0.45)
                     / std::max(1e-9, goertzel(pulse50, 440.0, 0.2, 0.45));
        std::snprintf(detail, sizeof(detail),
                      "ramp bright %.3f tri %.3f pulse harm2 pw.1 %.3f pw.5 %.3f",
                      rampBright, triBright, h10, h50);
        audit("U22/23/24/25 oscB waves/PW",
              rampBright > triBright + 0.02 && h10 > h50 + 0.05, detail);

        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "mixA", 0.0f); setL(p, U, "mixB", 1.0f);
        setL(p, U, "oscBKbd", 0.0f); setLInt(p, U, "oscBTranspose", 5, 5);
        auto fixed60 = renderNote(p, 60, 0.8);
        auto fixed72 = renderNote(p, 72, 0.8);
        double g60 = goertzel(fixed60, 34.5, 0.3, 0.75);
        double g72 = goertzel(fixed72, 34.5, 0.3, 0.75);
        double noteG = goertzel(fixed72, noteFreq(72), 0.3, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "kbd off goertzel34.5 note60 %.3f note72 %.3f fund %.3f",
                      g60, g72, noteG);
        audit("U27 oscB KBD off fixed",
              g60 > 0.01 && g72 > 0.01 && noteG < g72, detail);

        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "mixA", 0.0f); setL(p, U, "mixB", 1.0f);
        setL(p, U, "oscBLfo", 1.0f);
        double lfoPitch = measurePitch(renderNote(p, 69, 0.8), 0.3, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "oscB LFO pitch %.1f Hz (440/4=110)", lfoPitch);
        audit("U26 oscB LFO /4", std::abs(lfoPitch - 110.0) < 4.0, detail);
    }

    // ---- upper mixer / filter -----------------------------------------
    {
        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "mixA", 0.0f);
        double silent = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setL(p, U, "mixB", 1.0f);
        double bLvl = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "mixA", 0.0f); setL(p, U, "mixNoise", 1.0f);
        double nLvl = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setParam(p, "masterBalance", 1.0f);
        double aLvl = rms(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "silent %.4f mixA %.3f mixB %.3f mixNoise %.3f",
                      silent, aLvl, bLvl, nLvl);
        audit("U30/31/32 mixer", silent < 0.01 && aLvl > 0.03
                                     && bLvl > 0.03 && nLvl > 0.01,
              detail);

        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "cutoff", 0.05f);
        double dark = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        setupClean(p); setParam(p, "masterBalance", 1.0f);
        double bright = brightness(renderNote(p, 69, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "cutoff .05 bright %.3f cutoff 1 bright %.3f",
                      dark, bright);
        audit("U33 cutoff", bright > dark + 0.03, detail);

        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "cutoff", 0.35f);
        auto noResoX = renderNote(p, 69, 0.6);
        double noReso = brightness(noResoX, 0.25, 0.55);
        double noResoRms = rms(noResoX, 0.25, 0.55);
        setL(p, U, "resonance", 0.9f);
        auto resoX = renderNote(p, 69, 0.6);
        double reso = brightness(resoX, 0.25, 0.55);
        double resoRms = rms(resoX, 0.25, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "reso 0 bright %.3f rms %.3f reso .9 bright %.3f rms %.3f",
                      noReso, noResoRms, reso, resoRms);
        audit("U34 resonance",
              std::abs(reso - noReso) > 0.01
                  || std::abs(resoRms - noResoRms) > 0.02,
              detail);

        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "cutoff", 0.05f);
        double kbdOff = rms(renderNote(p, 96, 0.5), 0.2, 0.45);
        setL(p, U, "vcfKbd", 1.0f);
        double kbdOn = rms(renderNote(p, 96, 0.5), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "note96 cutoff.05 kbd off rms %.3f on %.3f",
                      kbdOff, kbdOn);
        audit("U36 VCF KBD", kbdOn > kbdOff * 1.3, detail);

        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "cutoff", 0.05f);
        setL(p, U, "vcfDecay", 0.6f); setL(p, U, "vcfSustain", 0.0f);
        double envOff = brightness(renderNote(p, 69, 0.8), 0.01, 0.12);
        setL(p, U, "pmFilter", 1.0f); setL(p, U, "polyModFilt", 0.5f);
        setL(p, U, "vcfEnv", 1.0f);
        auto envX = renderNote(p, 69, 0.8);
        double envOn = brightness(envX, 0.01, 0.12);
        double envLate = brightness(envX, 0.55, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "bright envOff %.3f pmFilt early %.3f late %.3f",
                      envOff, envOn, envLate);
        audit("U35/4/0 VCF env via PolyMod",
              envOn > envOff + 0.008 && envOn > envLate, detail);
    }

    // ---- upper envelopes ----------------------------------------------
    {
        auto vcfSetup = [&]() {
            setupClean(p); setParam(p, "masterBalance", 1.0f);
            setL(p, U, "cutoff", 0.05f);
            setL(p, U, "pmFilter", 1.0f); setL(p, U, "polyModFilt", 0.5f);
            setL(p, U, "vcfEnv", 1.0f);
        };
        vcfSetup(); setL(p, U, "vcfAttack", 0.6f);
        setL(p, U, "vcfSustain", 1.0f);
        auto atkX = renderNote(p, 69, 1.2);
        double atkEarly = brightness(atkX, 0.02, 0.15);
        double atkLate = brightness(atkX, 0.9, 1.15);
        std::snprintf(detail, sizeof(detail),
                      "vcf attack bright early %.3f late %.3f",
                      atkEarly, atkLate);
        audit("U37 VCF attack", atkLate > atkEarly + 0.008, detail);

        vcfSetup(); setL(p, U, "vcfDecay", 0.15f);
        setL(p, U, "vcfSustain", 0.0f);
        auto decX = renderNote(p, 69, 1.0);
        double decEarly = brightness(decX, 0.02, 0.15);
        double decLate = brightness(decX, 0.7, 0.95);
        vcfSetup(); setL(p, U, "vcfDecay", 0.15f);
        setL(p, U, "vcfSustain", 1.0f);
        double susLate = brightness(renderNote(p, 69, 1.0), 0.7, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "vcf decay bright early %.3f late(sus0) %.3f late(sus1) %.3f",
                      decEarly, decLate, susLate);
        audit("U38/39 VCF decay/sustain",
              decEarly > decLate + 0.02 && susLate > decLate + 0.02, detail);

        vcfSetup(); setL(p, U, "vcfSustain", 1.0f);
        setL(p, U, "vcfRelease", 0.7f);
        setL(p, U, "vcaRelease", 0.7f); setL(p, U, "vcaSustain", 1.0f);
        auto relX = render(p, 1.4,
                           {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                            {(int) (0.4 * kSr),
                             juce::MidiMessage::noteOff(1, 69)}}).l;
        double relBright = brightness(relX, 0.45, 0.7);
        vcfSetup(); setL(p, U, "vcfSustain", 1.0f);
        setL(p, U, "vcfRelease", 0.0f);
        setL(p, U, "vcaRelease", 0.7f); setL(p, U, "vcaSustain", 1.0f);
        auto rel0X = render(p, 1.4,
                            {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                             {(int) (0.4 * kSr),
                              juce::MidiMessage::noteOff(1, 69)}}).l;
        double rel0Bright = brightness(rel0X, 0.45, 0.7);
        std::snprintf(detail, sizeof(detail),
                      "vcf release bright slow %.3f fast %.3f",
                      relBright, rel0Bright);
        audit("U40 VCF release", relBright > rel0Bright + 0.01, detail);

        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "vcaAttack", 0.6f);
        auto vaX = renderNote(p, 69, 1.2);
        double vaEarly = rms(vaX, 0.02, 0.15);
        double vaLate = rms(vaX, 0.9, 1.15);
        std::snprintf(detail, sizeof(detail),
                      "vca attack rms early %.3f late %.3f", vaEarly, vaLate);
        audit("U41 VCA attack", vaLate > vaEarly * 2.0, detail);

        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "vcaDecay", 0.5f); setL(p, U, "vcaSustain", 0.1f);
        auto vdX = renderNote(p, 69, 1.0);
        double vdEarly = rms(vdX, 0.01, 0.08);
        double vdLate = rms(vdX, 0.9, 1.0);
        std::snprintf(detail, sizeof(detail),
                      "vca decay/sustain rms early %.3f late %.3f",
                      vdEarly, vdLate);
        audit("U42/43 VCA decay/sustain", vdEarly > vdLate * 1.8, detail);

        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "vcaRelease", 0.7f);
        auto vrX = render(p, 1.4,
                          {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                           {(int) (0.4 * kSr),
                            juce::MidiMessage::noteOff(1, 69)}}).l;
        double tail = rms(vrX, 0.6, 0.9);
        double pitchTail = measurePitch(vrX, 0.5, 0.8);
        std::snprintf(detail, sizeof(detail),
                      "vca release tail rms %.3f pitch %.1f Hz (kept)",
                      tail, pitchTail);
        audit("U44 VCA release + pitch kept",
              tail > 0.01 && std::abs(pitchTail - 440.0) < 8.0, detail);
    }

    // ---- upper PolyMod / LFO / WheelMod -------------------------------
    {
        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "pmFreqA", 1.0f);
        setL(p, U, "polyModFilt", 0.3f); setL(p, U, "polyModOscB", 0.0f);
        setL(p, U, "vcfDecay", 0.3f); setL(p, U, "vcfSustain", 0.0f);
        auto pmX = renderNote(p, 69, 1.0);
        double pmEarly = measurePitch(pmX, 0.02, 0.2);
        double pmLate = measurePitch(pmX, 0.7, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "pmFreqA env pitch early %.1f late %.1f Hz",
                      pmEarly, pmLate);
        audit("U2/0 PolyMod freqA env", pmEarly > pmLate + 30.0, detail);

        setupClean(p); setParam(p, "masterBalance", 1.0f);
        double dryBright = brightness(renderNote(p, 69, 0.6), 0.2, 0.55);
        setL(p, U, "pmFreqA", 1.0f); setL(p, U, "polyModOscB", 1.0f);
        setL(p, U, "polyModFilt", 0.0f);
        double fmBright = brightness(renderNote(p, 69, 0.6), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "pmFreqA oscB bright dry %.3f fm %.3f",
                      dryBright, fmBright);
        audit("U1 PolyMod oscB FM", std::abs(fmBright - dryBright) > 0.002,
              detail);

        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "oscARamp", 0.0f); setL(p, U, "oscAPulse", 1.0f);
        double pwDry = brightness(renderNote(p, 69, 0.6), 0.2, 0.55);
        setL(p, U, "pmPwA", 1.0f); setL(p, U, "polyModFilt", 0.2f);
        setL(p, U, "polyModOscB", 0.2f); setL(p, U, "vcfSustain", 1.0f);
        double pwMod = brightness(renderNote(p, 69, 0.6), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "pmPwA bright dry %.3f mod %.3f", pwDry, pwMod);
        audit("U3 PolyMod PW A", std::abs(pwMod - pwDry) > 0.008, detail);
    }
    auto wheelNote = [&](double seconds, int channel = 1) {
        return render(p, seconds,
                      {{0, juce::MidiMessage::controllerEvent(channel, 1, 127)},
                       {0, juce::MidiMessage::noteOn(channel, 69, 0.9f)}}).l;
    };
    {
        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "wmFreqA", 1.0f); setL(p, U, "lfoFreq", 0.7f);
        double drySpread = pitchSpread(renderNote(p, 69, 1.2), 0.2, 1.1);
        double wmSpread = pitchSpread(wheelNote(1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "wmFreqA spread wheel0 %.1f wheel127 %.1f Hz",
                      drySpread, wmSpread);
        audit("U10 WheelMod freqA + CC1", wmSpread > drySpread + 3.0, detail);

        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "mixA", 0.0f); setL(p, U, "mixB", 1.0f);
        setL(p, U, "wmFreqB", 1.0f); setL(p, U, "lfoFreq", 0.7f);
        double spreadB = pitchSpread(wheelNote(1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail), "wmFreqB spread %.1f Hz",
                      spreadB);
        audit("U11 WheelMod freqB", spreadB > 3.0, detail);

        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "oscARamp", 0.0f); setL(p, U, "oscAPulse", 1.0f);
        setL(p, U, "lfoFreq", 0.7f);
        double pwDry = brightness(wheelNote(1.0), 0.2, 0.95);
        setL(p, U, "wmPwA", 1.0f);
        double pwMod = brightness(wheelNote(1.0), 0.2, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "wmPwA bright dry %.3f mod %.3f", pwDry, pwMod);
        audit("U12 WheelMod PW A", std::abs(pwMod - pwDry) > 0.004, detail);

        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "mixA", 0.0f); setL(p, U, "mixB", 1.0f);
        setL(p, U, "oscBRamp", 0.0f); setL(p, U, "oscBPulse", 1.0f);
        setL(p, U, "lfoFreq", 0.7f);
        double pwBDry = brightness(wheelNote(1.0), 0.2, 0.95);
        setL(p, U, "wmPwB", 1.0f);
        double pwBMod = brightness(wheelNote(1.0), 0.2, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "wmPwB bright dry %.3f mod %.3f", pwBDry, pwBMod);
        audit("U13 WheelMod PW B", std::abs(pwBMod - pwBDry) > 0.004, detail);

        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "cutoff", 0.15f); setL(p, U, "lfoFreq", 0.7f);
        double filtDry = brightness(wheelNote(1.0), 0.2, 0.95);
        setL(p, U, "wmFilter", 1.0f);
        double filtMod = brightness(wheelNote(1.0), 0.2, 0.95);
        std::snprintf(detail, sizeof(detail),
                      "wmFilter bright dry %.3f mod %.3f", filtDry, filtMod);
        audit("U14 WheelMod filter", std::abs(filtMod - filtDry) > 0.004,
              detail);

        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "wmFreqA", 1.0f); setL(p, U, "lfoFreq", 0.6f);
        auto fastX = wheelNote(1.5);
        double sideband = goertzel(fastX, 440.0 + 14.0, 0.2, 1.4);
        std::snprintf(detail, sizeof(detail),
                      "lfo fast sideband %.3f", sideband);
        audit("U5 LFO freq", sideband > 0.0015, detail);

        const char* waveIds[4] = {"lfoTri", "lfoSquare", "lfoRamp", nullptr};
        double waveSpread[4] = {0, 0, 0, 0};
        for (int w = 0; w < 4; ++w)
        {
            setupClean(p); setParam(p, "masterBalance", 1.0f);
            setL(p, U, "wmFreqA", 1.0f); setL(p, U, "lfoFreq", 0.6f);
            setL(p, U, "lfoTri", 0.0f);
            if (waveIds[w] != nullptr)
                setL(p, U, waveIds[w], 1.0f);
            waveSpread[w] = pitchSpread(wheelNote(1.2), 0.2, 1.1);
        }
        std::snprintf(detail, sizeof(detail),
                      "lfo wave spread tri %.1f sqr %.1f ramp %.1f sine %.1f",
                      waveSpread[0], waveSpread[1], waveSpread[2],
                      waveSpread[3]);
        audit("U6/7/8 LFO waves",
              waveSpread[0] > 3.0 && waveSpread[1] > 3.0
                  && waveSpread[2] > 3.0 && waveSpread[3] > 3.0,
              detail);

        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "wmFreqA", 1.0f); setL(p, U, "lfoFreq", 0.7f);
        setL(p, U, "wheelMix", 0.0f);
        double lfoSpread = pitchSpread(wheelNote(1.2), 0.2, 1.1);
        setL(p, U, "wheelMix", 1.0f);
        double noiseSpread = pitchSpread(wheelNote(1.2), 0.2, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "wheelMix0(LFO) spread %.1f wheelMix1(noise) %.1f",
                      lfoSpread, noiseSpread);
        audit("U9 wheel mix", lfoSpread > noiseSpread + 3.0, detail);
    }

    // ---- bend / A-440 / pedal / CC per layer --------------------------
    {
        setupClean(p); setParam(p, "masterBalance", 1.0f);
        auto bendX = render(p, 0.6,
                            {{0, juce::MidiMessage::pitchWheel(1, 16383)},
                             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}).l;
        double bendPitch = measurePitch(bendX, 0.2, 0.55);
        // Bend on ch2 must not bend upper in Dual.
        setupClean(p); setParam(p, "masterBalance", 1.0f);
        auto bend2X = render(p, 0.6,
                             {{0, juce::MidiMessage::pitchWheel(2, 16383)},
                              {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}}).l;
        double bend2Pitch = measurePitch(bend2X, 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "bend ch1 %.1f Hz (+2st) bend ch2 upper %.1f Hz",
                      bendPitch, bend2Pitch);
        audit("pitch bend per manual",
              std::abs(bendPitch - 493.9) < 10.0
                  && std::abs(bend2Pitch - 440.0) < 8.0,
              detail);

        setupClean(p); setParam(p, "a440", 1.0f);
        auto aX = render(p, 0.6, {}).l;
        double aPitch = measurePitch(aX, 0.1, 0.55);
        double aRms = rms(aX, 0.1, 0.55);
        setParam(p, "a440", 0.0f);
        double offRms = rms(render(p, 0.4, {}).l, 0.05, 0.35);
        std::snprintf(detail, sizeof(detail),
                      "a440 pitch %.1f rms %.3f off rms %.4f",
                      aPitch, aRms, offRms);
        audit("49 A-440", std::abs(aPitch - 440.0) < 6.0 && aRms > 0.05
                              && offRms < 0.005,
              detail);

        // Pedal on lower channel holds lower only.
        setupClean(p); setParam(p, "masterBalance", 0.0f);
        auto pedalX = render(p, 1.6,
                             {{0, juce::MidiMessage::noteOn(2, 69, 0.9f)},
                              {(int) (0.3 * kSr),
                               juce::MidiMessage::controllerEvent(2, 64, 127)},
                              {(int) (0.4 * kSr),
                               juce::MidiMessage::noteOff(2, 69)},
                              {(int) (1.0 * kSr),
                               juce::MidiMessage::controllerEvent(2, 64, 0)}}).l;
        double heldLvl = rms(pedalX, 0.7, 0.95);
        double releasedLvl = rms(pedalX, 1.35, 1.55);
        std::snprintf(detail, sizeof(detail),
                      "lower pedal held rms %.3f after up %.3f",
                      heldLvl, releasedLvl);
        audit("sustain pedal lower",
              heldLvl > 0.03 && releasedLvl < heldLvl * 0.4, detail);

        setupClean(p); setParam(p, "masterBalance", 1.0f);
        setL(p, U, "vcaRelease", 0.8f);
        auto cc123X = render(p, 1.4,
                             {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                              {(int) (0.4 * kSr),
                               juce::MidiMessage::controllerEvent(1, 123, 0)}}).l;
        double cc123Tail = rms(cc123X, 0.55, 0.8);
        auto cc120X = render(p, 1.4,
                             {{0, juce::MidiMessage::noteOn(1, 69, 0.9f)},
                              {(int) (0.4 * kSr),
                               juce::MidiMessage::controllerEvent(1, 120, 0)}}).l;
        double cc120Tail = rms(cc120X, 0.45, 0.7);
        std::snprintf(detail, sizeof(detail),
                      "CC123 tail rms %.3f CC120 tail %.4f",
                      cc123Tail, cc120Tail);
        audit("CC123/CC120", cc123Tail > 0.01 && cc120Tail < 0.005,
              detail);

        setupClean(p);
        renderNote(p, 69, 0.4, 1);
        renderNote(p, 69, 0.4, 2);
        p.requestPanic();
        double panicLvl = rms(render(p, 0.5, {}).l, 0.05, 0.45);
        std::snprintf(detail, sizeof(detail), "panic rms %.4f", panicLvl);
        audit("panic (editor close)", panicLvl < 0.005, detail);
    }

    // ---- lower layer DSP spot checks ----------------------------------
    {
        setupClean(p); setParam(p, "masterBalance", 0.0f);
        double pitch = measurePitch(renderNote(p, 69, 0.6, 2), 0.2, 0.55);
        setL(p, Lr, "cutoff", 0.05f);
        double dark = brightness(renderNote(p, 69, 0.5, 2), 0.2, 0.45);
        setL(p, Lr, "cutoff", 1.0f);
        double bright = brightness(renderNote(p, 69, 0.5, 2), 0.2, 0.45);
        setLInt(p, Lr, "oscATranspose", 3, 5);
        double hi = measurePitch(renderNote(p, 69, 0.5, 2), 0.2, 0.45);
        std::snprintf(detail, sizeof(detail),
                      "lower pitch %.1f dark %.3f bright %.3f transp3 %.1f",
                      pitch, dark, bright, hi);
        audit("lower note/cutoff/transpose",
              std::abs(pitch - 440.0) < 8.0 && bright > dark + 0.03
                  && std::abs(hi - 880.0) < 15.0,
              detail);

        setupClean(p); setParam(p, "masterBalance", 0.0f);
        setL(p, Lr, "mixA", 0.2f);
        double single = rms(renderNote(p, 69, 0.6, 2), 0.2, 0.55);
        setL(p, Lr, "unison", 1.0f);
        double uni = rms(renderNote(p, 69, 0.6, 2), 0.2, 0.55);
        std::snprintf(detail, sizeof(detail),
                      "lower single %.3f unison %.3f", single, uni);
        audit("L29 unison", uni > single * 1.8, detail);

        // Lower chord polyphony + stealing (5 voices).
        setupClean(p); setParam(p, "masterBalance", 0.0f);
        std::vector<Event> chord;
        const int notes[5] = {48, 55, 60, 64, 67};
        for (int n : notes)
            chord.push_back({0, juce::MidiMessage::noteOn(2, n, 0.9f)});
        auto cx = render(p, 0.8, chord).l;
        double weakest = 1e9;
        for (int n : notes)
            weakest = std::min(weakest, goertzel(cx, noteFreq(n), 0.3, 0.75));
        std::snprintf(detail, sizeof(detail),
                      "lower 5-note weakest %.3f", weakest);
        audit("lower polyphony 5", weakest > 0.01, detail);
    }

    // ---- arp / seq / chord via controller-64 dispatch -----------------
    auto arpMsg = [&](int layer, int oper, int value) {
        p.handleBrightonMsg(64, oper, value,
                            layer == 0 ? BJ_SID_UPPER : BJ_SID_LOWER);
    };
    {
        // Upper arp up, range 1 octave, fast rate.
        setupClean(p); setParam(p, "masterBalance", 1.0f);
        arpMsg(U, 1, 2);            // dir up
        arpMsg(U, 2, 0);            // range 1 octave
        arpMsg(U, 3, 14000);        // rate fast (~0.11 s/step)
        arpMsg(U, 5, 16383);        // trigger on
        arpMsg(U, 0, 16383);        // arp on
        auto ax = render(p, 1.2,
                         {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                          {0, juce::MidiMessage::noteOn(1, 64, 0.9f)},
                          {0, juce::MidiMessage::noteOn(1, 67, 0.9f)}}).l;
        double first = measurePitch(ax, 0.01, 0.09);
        double later = measurePitch(ax, 0.35, 0.55);
        double spread = pitchSpread(ax, 0.05, 1.1);
        arpMsg(U, 0, 0);
        double offLvl = rms(render(p, 0.8,
                                   {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}}).l,
                            0.4, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "arp up first %.1f (C4 262) later %.1f spread %.1f off rms %.4f",
                      first, later, spread, offLvl);
        audit("arp upper up/range/rate",
              std::abs(first - 261.6) < 15.0 && spread > 50.0
                  && offLvl < 0.01,
              detail);

        // Arp direction down: first step is highest note.
        setupClean(p); setParam(p, "masterBalance", 1.0f);
        arpMsg(U, 1, 0); arpMsg(U, 2, 0); arpMsg(U, 3, 14000);
        arpMsg(U, 0, 16383);
        auto dx = render(p, 0.8,
                         {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                          {0, juce::MidiMessage::noteOn(1, 64, 0.9f)},
                          {0, juce::MidiMessage::noteOn(1, 67, 0.9f)}}).l;
        double dfirst = measurePitch(dx, 0.01, 0.09);
        arpMsg(U, 0, 0);
        render(p, 0.5, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
        std::snprintf(detail, sizeof(detail),
                      "arp down first %.1f Hz (G4 392)", dfirst);
        audit("arp direction down", std::abs(dfirst - 392.0) < 20.0, detail);

        // Lower arp independent of upper.
        setupClean(p); setParam(p, "masterBalance", 0.0f);
        arpMsg(Lr, 1, 2); arpMsg(Lr, 2, 0); arpMsg(Lr, 3, 14000);
        arpMsg(Lr, 0, 16383);
        auto lx = render(p, 1.0,
                         {{0, juce::MidiMessage::noteOn(2, 60, 0.9f)},
                          {0, juce::MidiMessage::noteOn(2, 67, 0.9f)}}).l;
        double lspread = pitchSpread(lx, 0.05, 0.95);
        arpMsg(Lr, 0, 0);
        render(p, 0.5, {{0, juce::MidiMessage::controllerEvent(2, 123, 0)}});
        std::snprintf(detail, sizeof(detail),
                      "lower arp spread %.1f Hz", lspread);
        audit("arp lower independent", lspread > 50.0, detail);

        // Sequencer learn + play (upper): learn 60,64,67 then hold
        // 60 and hear the offsets step.
        setupClean(p); setParam(p, "masterBalance", 1.0f);
        arpMsg(U, 38, 16383); // seq learn
        render(p, 0.9,
               {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                {(int) (0.15 * kSr), juce::MidiMessage::noteOff(1, 60)},
                {(int) (0.3 * kSr), juce::MidiMessage::noteOn(1, 64, 0.9f)},
                {(int) (0.45 * kSr), juce::MidiMessage::noteOff(1, 64)},
                {(int) (0.6 * kSr), juce::MidiMessage::noteOn(1, 67, 0.9f)},
                {(int) (0.75 * kSr), juce::MidiMessage::noteOff(1, 67)}});
        arpMsg(U, 38, 0);
        arpMsg(U, 33, 2); arpMsg(U, 34, 0); arpMsg(U, 35, 14000);
        arpMsg(U, 32, 16383); // seq play
        auto sx = renderNote(p, 60, 1.2, 1);
        double sFirst = measurePitch(sx, 0.01, 0.09);
        double sSpread = pitchSpread(sx, 0.05, 1.1);
        arpMsg(U, 32, 0);
        render(p, 0.5, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
        std::snprintf(detail, sizeof(detail),
                      "seq first %.1f (262) spread %.1f", sFirst, sSpread);
        audit("sequencer learn/play upper",
              std::abs(sFirst - 261.6) < 15.0 && sSpread > 50.0, detail);

        // Chord learn + play (lower): learn 60,64,67; one note
        // plays all three.
        setupClean(p); setParam(p, "masterBalance", 0.0f);
        arpMsg(Lr, 17, 16383); // chord learn
        render(p, 0.9,
               {{0, juce::MidiMessage::noteOn(2, 60, 0.9f)},
                {(int) (0.15 * kSr), juce::MidiMessage::noteOff(2, 60)},
                {(int) (0.3 * kSr), juce::MidiMessage::noteOn(2, 64, 0.9f)},
                {(int) (0.45 * kSr), juce::MidiMessage::noteOff(2, 64)},
                {(int) (0.6 * kSr), juce::MidiMessage::noteOn(2, 67, 0.9f)},
                {(int) (0.75 * kSr), juce::MidiMessage::noteOff(2, 67)}});
        arpMsg(Lr, 17, 0);
        arpMsg(Lr, 16, 16383); // chord play
        auto chx = renderNote(p, 60, 0.8, 2);
        double c60 = goertzel(chx, noteFreq(60), 0.3, 0.75);
        double c64 = goertzel(chx, noteFreq(64), 0.3, 0.75);
        double c67 = goertzel(chx, noteFreq(67), 0.3, 0.75);
        arpMsg(Lr, 16, 0);
        std::snprintf(detail, sizeof(detail),
                      "chord goertzel 60 %.3f 64 %.3f 67 %.3f",
                      c60, c64, c67);
        audit("chord learn/play lower",
              c60 > 0.01 && c64 > 0.01 && c67 > 0.01, detail);
    }

    // ---- Brighton panel: probes both manuals, memory, wheels ------
    {
        Prophet10Processor bp;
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
            audit("brighton panel paint 745x410",
                  w == BJ_WIDTH && h == BJ_HEIGHT && nonBlack > 50000,
                  detail);
            {
                juce::Image img(juce::Image::ARGB, w, h, false);
                juce::Image::BitmapData bd(img,
                                           juce::Image::BitmapData::writeOnly);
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

            static const float devs[100][5] = {
                {26, 75, 95, 95, 0}, // 0 PolyMod-Filt
                {76, 75, 95, 95, 0}, // 1 PolyMod-OscB
                {125, 95, 14, 80, 2}, // 2 PolyMod-FreqA
                {155, 95, 14, 80, 2}, // 3 PolyMod-PW-S
                {184, 95, 14, 80, 2}, // 4 PolyMod-Filt
                {76, 305, 95, 95, 0}, // 5 LFO-Freq
                {125, 330, 14, 80, 2}, // 6 LFO-Ramp
                {155, 330, 14, 80, 2}, // 7 LFO-Tri
                {184, 330, 14, 80, 2}, // 8 LFO-Square
                {26, 535, 95, 95, 0}, // 9 Wheel-Mix
                {66, 560, 14, 80, 2}, // 10 Wheel-FreqA
                {95, 560, 14, 80, 2}, // 11 Wheel-FreqB
                {125, 560, 14, 80, 2}, // 12 Wheel-PW-A
                {155, 560, 14, 80, 2}, // 13 Wheel-PW-B
                {184, 560, 14, 80, 2}, // 14 Wheel-Filt
                {235, 75, 95, 95, 0}, // 15 OscA-Transpose
                {275, 95, 14, 80, 2}, // 16 OscA-Ramp
                {305, 95, 14, 80, 2}, // 17 OscA-Pule
                {340, 75, 95, 95, 0}, // 18 OscA-PW
                {390, 95, 14, 80, 2}, // 19 OscA-Sync
                {235, 305, 95, 95, 0}, // 20 OscB-Transpose
                {280, 305, 95, 95, 0}, // 21 OscB-Tune
                {330, 330, 14, 80, 2}, // 22 OscB-Ramp
                {360, 330, 14, 80, 2}, // 23 OscB-Tri
                {390, 330, 14, 80, 2}, // 24 OscB-Pulse
                {430, 305, 95, 95, 0}, // 25 OscB-PW
                {480, 330, 14, 80, 2}, // 26 OscB-LFO
                {510, 330, 14, 80, 2}, // 27 OscB-KBD
                {235, 535, 95, 95, 0}, // 28 Glide
                {305, 535, 14, 80, 2}, // 29 Unison
                {442, 75, 95, 95, 0}, // 30 Mix-OscA
                {490, 75, 95, 95, 0}, // 31 Mix-OscB
                {538, 75, 95, 95, 0}, // 32 Mix-Noise
                {595, 75, 95, 95, 0}, // 33 VCF-Cutoff
                {642, 75, 95, 95, 0}, // 34 VCF-Resonance
                {688, 75, 95, 95, 0}, // 35 VCF-Envelope
                {741, 95, 14, 80, 2}, // 36 VCF-KBD
                {595, 305, 95, 95, 0}, // 37 VCF-Attack
                {642, 305, 95, 95, 0}, // 38 VCF-Decay
                {688, 305, 95, 95, 0}, // 39 VCF-Sustain
                {735, 305, 95, 95, 0}, // 40 VCF-Release
                {595, 535, 95, 95, 0}, // 41 VCA-Attack
                {642, 535, 95, 95, 0}, // 42 VCA-Decay
                {688, 535, 95, 95, 0}, // 43 VCA-Sustain
                {735, 535, 95, 95, 0}, // 44 VCA-Release
                {900, 305, 95, 95, 0}, // 45 LayerTuning
                {800, 305, 95, 95, 0}, // 46 LayerVolume
                {850, 305, 95, 95, 0}, // 47 LayerPanning
                {860, 785, 14, 80, 2}, // 48 Release
                {955, 305, 14, 80, 2}, // 49 A-440
                {957, 785, 14, 80, 2}, // 50 Retune
                {460, 535, 14, 80, 2}, // 51 Mode-Dual
                {495, 535, 14, 80, 2}, // 52 Mode-Layer
                {530, 535, 14, 80, 2}, // 53 Mode-Split
                {735, 785, 95, 95, 0}, // 54 MasterVolume
                {800, 785, 95, 95, 0}, // 55 MasterPan
                {900, 785, 95, 95, 0}, // 56 MasterTune
                {855, 535, 14, 80, 2}, // 57 
                {905, 535, 14, 80, 2}, // 58 
                {735, 535, 95, 95, 0}, // 59 
                {735, 535, 95, 95, 0}, // 60 
                {735, 535, 95, 95, 0}, // 61 
                {735, 535, 95, 95, 0}, // 62 
                {735, 535, 95, 95, 0}, // 63 
                {735, 535, 95, 95, 0}, // 64 
                {735, 535, 95, 95, 0}, // 65 
                {735, 535, 95, 95, 0}, // 66 
                {735, 535, 95, 95, 0}, // 67 
                {735, 535, 95, 95, 0}, // 68 
                {735, 535, 95, 95, 0}, // 69 
                {735, 535, 95, 95, 0}, // 70 
                {480, 785, 14, 65, 2}, // 71 
                {501, 785, 14, 65, 2}, // 72 
                {522, 785, 14, 65, 2}, // 73 
                {543, 785, 14, 65, 2}, // 74 
                {564, 785, 14, 65, 2}, // 75 
                {585, 785, 14, 65, 2}, // 76 
                {606, 785, 14, 65, 2}, // 77 
                {627, 785, 14, 65, 2}, // 78 
                {265, 785, 14, 65, 2}, // 79 
                {295, 785, 14, 65, 2}, // 80 
                {325, 785, 14, 65, 2}, // 81 
                {480, 880, 14, 65, 2}, // 82 
                {501, 880, 14, 65, 2}, // 83 
                {522, 880, 14, 65, 2}, // 84 
                {543, 880, 14, 65, 2}, // 85 
                {564, 880, 14, 65, 2}, // 86 
                {585, 880, 14, 65, 2}, // 87 
                {606, 880, 14, 65, 2}, // 88 
                {627, 880, 14, 65, 2}, // 89 
                {265, 880, 14, 65, 2}, // 90 
                {295, 880, 14, 65, 2}, // 91 
                {325, 880, 14, 65, 2}, // 92 
                {910, 95, 14, 80, 2}, // 93 
                {960, 95, 14, 80, 2}, // 94 
                {213, 785, 14, 65, 2}, // 95 Upper
                {213, 880, 14, 65, 2}, // 96 Lower
                {30, 785, 143, 150, 4}, // 97 
                {345, 785, 130, 65, 3}, // 98 
                {345, 880, 130, 65, 3}, // 99 
            };
            static const char* ids[48] = {
                "polyModFilt", "polyModOscB", "pmFreqA", "pmPwA",
                "pmFilter", "lfoFreq", "lfoRamp", "lfoTri", "lfoSquare",
                "wheelMix", "wmFreqA", "wmFreqB", "wmPwA", "wmPwB",
                "wmFilter", "oscATranspose", "oscARamp", "oscAPulse",
                "oscAPW", "oscASync", "oscBTranspose", "oscBTune",
                "oscBRamp", "oscBTri", "oscBPulse", "oscBPW", "oscBLfo",
                "oscBKbd", "glide", "unison", "mixA", "mixB", "mixNoise",
                "cutoff", "resonance", "vcfEnv", "vcfKbd", "vcfAttack",
                "vcfDecay", "vcfSustain", "vcfRelease", "vcaAttack",
                "vcaDecay", "vcaSustain", "vcaRelease", "layerTuning",
                "layerVolume", "layerPanning"};
            auto probeManual = [&](int layer) {
                int okCount = 0;
                for (int i = 0; i < 48; ++i)
                {
                    const bool isKnob = devs[i][4] < 1.5f;
                    const bool isTranspose = (i == 15 || i == 20);
                    bp.syncingToGui = true;
                    bjSetDevice(g_win, i, isTranspose ? 2.0f
                                                      : isKnob ? 0.5f : 0.0f);
                    bp.syncingToGui = false;
                    if (isTranspose)
                        setLInt(bp, layer, ids[i], 2, 5);
                    else
                        setL(bp, layer, ids[i], isKnob ? 0.5f : 0.0f);
                    const float before = rawL(bp, layer, ids[i]);
                    const float otherBefore = rawL(bp, 1 - layer, ids[i]);
                    if (isKnob)
                        dragKnob(devs[i][0], devs[i][1], devs[i][2],
                                 devs[i][3], true);
                    else
                        clickDev(devs[i][0], devs[i][1], devs[i][2],
                                 devs[i][3]);
                    const float after = rawL(bp, layer, ids[i]);
                    const float otherAfter = rawL(bp, 1 - layer, ids[i]);
                    const bool ok = std::abs(after - before) > 0.01f
                                    && std::abs(otherAfter - otherBefore)
                                           < 0.001f;
                    if (ok)
                        ++okCount;
                    std::snprintf(detail, sizeof(detail),
                                  "dev %d %s %.3f -> %.3f other %.3f",
                                  i, ids[i], before, after, otherAfter);
                    audit((juce::String(layer == 0 ? "probe U " : "probe L ")
                           + ids[i]).toRawUTF8(),
                          ok, detail);
                }
                return okCount;
            };
            int upOk = probeManual(0);
            std::snprintf(detail, sizeof(detail), "upper probes %d/48", upOk);
            audit("brighton upper probes all", upOk == 48, detail);

            clickDev(devs[96][0], devs[96][1], devs[96][2], devs[96][3]);
            std::snprintf(detail, sizeof(detail),
                          "after Lower click bjPanelUpper %d", bjPanelUpper());
            audit("96 Lower select", bjPanelUpper() == 0, detail);
            int loOk = probeManual(1);
            std::snprintf(detail, sizeof(detail), "lower probes %d/48", loOk);
            audit("brighton lower probes all", loOk == 48, detail);
            clickDev(devs[95][0], devs[95][1], devs[95][2], devs[95][3]);
            audit("95 Upper select", bjPanelUpper() == 1, "bjPanelUpper 1");

            // Globals 54/55/56 knob probes.
            setupClean(bp);
            bp.syncingToGui = true;
            bjSetDevice(g_win, 54, 0.5f);
            bjSetDevice(g_win, 55, 0.5f);
            bjSetDevice(g_win, 56, 0.5f);
            bp.syncingToGui = false;
            setParam(bp, "masterVolume", 0.5f);
            setParam(bp, "masterBalance", 0.5f);
            setParam(bp, "masterTune", 0.5f);
            dragKnob(devs[54][0], devs[54][1], devs[54][2], devs[54][3],
                     true);
            std::snprintf(detail, sizeof(detail),
                          "masterVolume 0.5 -> %.3f balance %.3f",
                          raw(bp, "masterVolume"), raw(bp, "masterBalance"));
            audit("probe 54 MasterVolume",
                  raw(bp, "masterVolume") > 0.55f
                      && std::abs(raw(bp, "masterBalance") - 0.5f) < 0.02f,
                  detail);
            dragKnob(devs[55][0], devs[55][1], devs[55][2], devs[55][3],
                     true);
            std::snprintf(detail, sizeof(detail),
                          "masterBalance 0.5 -> %.3f", raw(bp, "masterBalance"));
            audit("probe 55 MasterPan/balance",
                  raw(bp, "masterBalance") > 0.55f, detail);
            dragKnob(devs[56][0], devs[56][1], devs[56][2], devs[56][3],
                     true);
            std::snprintf(detail, sizeof(detail),
                          "masterTune 0.5 -> %.3f", raw(bp, "masterTune"));
            audit("probe 56 MasterTune", raw(bp, "masterTune") > 0.55f,
                  detail);

            // Mode buttons 51/52/53.
            clickDev(devs[52][0], devs[52][1], devs[52][2], devs[52][3]);
            float modeLayer = raw(bp, "mode");
            clickDev(devs[53][0], devs[53][1], devs[53][2], devs[53][3]);
            float modePoly = raw(bp, "mode");
            clickDev(devs[51][0], devs[51][1], devs[51][2], devs[51][3]);
            float modeDual = raw(bp, "mode");
            std::snprintf(detail, sizeof(detail),
                          "mode clicks Layer %.0f Poly %.0f Dual %.0f",
                          modeLayer, modePoly, modeDual);
            audit("51/52/53 mode buttons",
                  (int) modeLayer == 1 && (int) modePoly == 2
                      && (int) modeDual == 0,
                  detail);

            // A-440 button 49.
            setParam(bp, "a440", 0.0f);
            bp.syncingToGui = true;
            bjSetDevice(g_win, 49, 0.0f);
            bp.syncingToGui = false;
            clickDev(devs[49][0], devs[49][1], devs[49][2], devs[49][3]);
            float a440On = raw(bp, "a440");
            clickDev(devs[49][0], devs[49][1], devs[49][2], devs[49][3]);
            std::snprintf(detail, sizeof(detail), "a440 0 -> %.0f -> %.0f",
                          a440On, raw(bp, "a440"));
            audit("49 A-440 button",
                  a440On > 0.5f && raw(bp, "a440") < 0.5f, detail);

            // Release button 48: both manuals off.
            setupClean(bp);
            renderNote(bp, 69, 0.4, 1);
            renderNote(bp, 69, 0.4, 2);
            clickDev(devs[48][0], devs[48][1], devs[48][2], devs[48][3]);
            double relLvl = rms(render(bp, 0.8, {}).l, 0.4, 0.75);
            std::snprintf(detail, sizeof(detail),
                          "after Release rms %.4f", relLvl);
            audit("48 Release button", relLvl < 0.01, detail);

            // Retune button 50: Osc B + layer tuning reset both.
            setupClean(bp);
            setL(bp, 0, "oscBTune", 0.9f); setL(bp, 0, "layerTuning", 0.9f);
            setL(bp, 1, "oscBTune", 0.9f); setL(bp, 1, "layerTuning", 0.9f);
            bp.syncingToGui = true;
            bjSetDevice(g_win, 21, 0.9f);
            bjSetDevice(g_win, 45, 0.9f);
            bp.syncingToGui = false;
            clickDev(devs[50][0], devs[50][1], devs[50][2], devs[50][3]);
            std::snprintf(detail, sizeof(detail),
                          "retune uOscB %.3f uLayer %.3f lOscB %.3f lLayer %.3f",
                          rawL(bp, 0, "oscBTune"), rawL(bp, 0, "layerTuning"),
                          rawL(bp, 1, "oscBTune"), rawL(bp, 1, "layerTuning"));
            audit("50 Retune button",
                  std::abs(rawL(bp, 0, "oscBTune") - 0.5f) < 0.02f
                      && std::abs(rawL(bp, 0, "layerTuning") - 0.5f) < 0.02f
                      && std::abs(rawL(bp, 1, "oscBTune") - 0.5f) < 0.02f
                      && std::abs(rawL(bp, 1, "layerTuning") - 0.5f) < 0.02f,
                  detail);

            // MIDI channel buttons 93/94: base channel shift.
            setupClean(bp);
            clickDev(devs[94][0], devs[94][1], devs[94][2], devs[94][3]);
            double ch1Lvl = rms(renderNote(bp, 69, 0.5, 1), 0.2, 0.45);
            double ch2Lvl = rms(renderNote(bp, 69, 0.5, 2), 0.2, 0.45);
            clickDev(devs[93][0], devs[93][1], devs[93][2], devs[93][3]);
            double ch1Back = rms(renderNote(bp, 69, 0.5, 1), 0.2, 0.45);
            std::snprintf(detail, sizeof(detail),
                          "ch+1: ch1 rms %.4f ch2 %.3f restored ch1 %.3f",
                          ch1Lvl, ch2Lvl, ch1Back);
            audit("93/94 MIDI channel buttons",
                  ch1Lvl < 0.005 && ch2Lvl > 0.03 && ch1Back > 0.03,
                  detail);

            // Chord record/play buttons 57/58 (selected upper).
            setupClean(bp); setParam(bp, "masterBalance", 1.0f);
            clickDev(devs[57][0], devs[57][1], devs[57][2], devs[57][3]);
            render(bp, 0.9,
                   {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                    {(int) (0.15 * kSr), juce::MidiMessage::noteOff(1, 60)},
                    {(int) (0.3 * kSr), juce::MidiMessage::noteOn(1, 64, 0.9f)},
                    {(int) (0.45 * kSr), juce::MidiMessage::noteOff(1, 64)},
                    {(int) (0.6 * kSr), juce::MidiMessage::noteOn(1, 67, 0.9f)},
                    {(int) (0.75 * kSr), juce::MidiMessage::noteOff(1, 67)}});
            clickDev(devs[57][0], devs[57][1], devs[57][2], devs[57][3]);
            clickDev(devs[58][0], devs[58][1], devs[58][2], devs[58][3]);
            auto chordX = renderNote(bp, 60, 0.8, 1);
            double cg64 = goertzel(chordX, noteFreq(64), 0.3, 0.75);
            double cg67 = goertzel(chordX, noteFreq(67), 0.3, 0.75);
            clickDev(devs[58][0], devs[58][1], devs[58][2], devs[58][3]);
            std::snprintf(detail, sizeof(detail),
                          "panel chord goertzel 64 %.3f 67 %.3f", cg64, cg67);
            audit("57/58 chord rec/play buttons",
                  cg64 > 0.01 && cg67 > 0.01, detail);

            // Memory upper row: load factory 12 into upper only.
            setupClean(bp);
            setL(bp, 1, "cutoff", 0.77f);
            clickDev(devs[72][0], devs[72][1], devs[72][2], devs[72][3]);
            clickDev(devs[79][0], devs[79][1], devs[79][2], devs[79][3]);
            std::snprintf(detail, sizeof(detail),
                          "upper slot12 transp %.0f cutoff %.3f lower cutoff %.3f",
                          rawL(bp, 0, "oscATranspose"), rawL(bp, 0, "cutoff"),
                          rawL(bp, 1, "cutoff"));
            audit("memory upper load 12",
                  (int) rawL(bp, 0, "oscATranspose") == 4
                      && std::abs(rawL(bp, 0, "cutoff") - 0.0635f) < 0.02f
                      && std::abs(rawL(bp, 1, "cutoff") - 0.77f) < 0.01f,
                  detail);

            // Save/recall user slot 13 (upper).
            clickDev(devs[73][0], devs[73][1], devs[73][2], devs[73][3]);
            bp.syncingToGui = true;
            bjSetDevice(g_win, 33, 0.33f);
            bp.syncingToGui = false;
            setL(bp, 0, "cutoff", 0.33f);
            clickDev(devs[80][0], devs[80][1], devs[80][2], devs[80][3]);
            bp.syncingToGui = true;
            bjSetDevice(g_win, 33, 0.9f);
            bp.syncingToGui = false;
            setL(bp, 0, "cutoff", 0.9f);
            clickDev(devs[79][0], devs[79][1], devs[79][2], devs[79][3]);
            std::snprintf(detail, sizeof(detail),
                          "upper slot13 recall cutoff %.3f (0.33)",
                          rawL(bp, 0, "cutoff"));
            audit("memory upper save/recall",
                  std::abs(rawL(bp, 0, "cutoff") - 0.33f) < 0.02f, detail);

            // Empty slot 772 = FRE.
            const float beforeEmpty = rawL(bp, 0, "cutoff");
            clickDev(devs[81][0], devs[81][1], devs[81][2], devs[81][3]);
            clickDev(devs[77][0], devs[77][1], devs[77][2], devs[77][3]);
            clickDev(devs[77][0], devs[77][1], devs[77][2], devs[77][3]);
            clickDev(devs[72][0], devs[72][1], devs[72][2], devs[72][3]);
            clickDev(devs[79][0], devs[79][1], devs[79][2], devs[79][3]);
            std::snprintf(detail, sizeof(detail),
                          "empty 772 cutoff %.3f -> %.3f", beforeEmpty,
                          rawL(bp, 0, "cutoff"));
            audit("memory empty FRE",
                  std::abs(rawL(bp, 0, "cutoff") - beforeEmpty) < 0.001f,
                  detail);

            // Bank-select factory 888 into upper.
            clickDev(devs[81][0], devs[81][1], devs[81][2], devs[81][3]);
            clickDev(devs[78][0], devs[78][1], devs[78][2], devs[78][3]);
            clickDev(devs[78][0], devs[78][1], devs[78][2], devs[78][3]);
            clickDev(devs[78][0], devs[78][1], devs[78][2], devs[78][3]);
            clickDev(devs[79][0], devs[79][1], devs[79][2], devs[79][3]);
            std::snprintf(detail, sizeof(detail),
                          "upper slot888 cutoff %.3f (0.398)",
                          rawL(bp, 0, "cutoff"));
            audit("memory upper load 888",
                  std::abs(rawL(bp, 0, "cutoff") - 0.398f) < 0.02f, detail);

            // Memory lower row: load factory 12 into lower only,
            // then save/recall lower slot 14.
            const float upperCutBefore = rawL(bp, 0, "cutoff");
            clickDev(devs[83][0], devs[83][1], devs[83][2], devs[83][3]);
            clickDev(devs[90][0], devs[90][1], devs[90][2], devs[90][3]);
            std::snprintf(detail, sizeof(detail),
                          "lower slot12 transp %.0f cutoff %.3f upper cutoff %.3f panelUpper %d",
                          rawL(bp, 1, "oscATranspose"), rawL(bp, 1, "cutoff"),
                          rawL(bp, 0, "cutoff"), bjPanelUpper());
            audit("memory lower load 12",
                  (int) rawL(bp, 1, "oscATranspose") == 4
                      && std::abs(rawL(bp, 1, "cutoff") - 0.0635f) < 0.02f
                      && std::abs(rawL(bp, 0, "cutoff") - upperCutBefore)
                             < 0.001f,
                  detail);
            clickDev(devs[85][0], devs[85][1], devs[85][2], devs[85][3]);
            bp.syncingToGui = true;
            bjSetDevice(g_win, 33, 0.44f);
            bp.syncingToGui = false;
            setL(bp, 1, "cutoff", 0.44f);
            clickDev(devs[91][0], devs[91][1], devs[91][2], devs[91][3]);
            bp.syncingToGui = true;
            bjSetDevice(g_win, 33, 0.9f);
            bp.syncingToGui = false;
            setL(bp, 1, "cutoff", 0.9f);
            clickDev(devs[90][0], devs[90][1], devs[90][2], devs[90][3]);
            std::snprintf(detail, sizeof(detail),
                          "lower slot14 recall cutoff %.3f (0.44)",
                          rawL(bp, 1, "cutoff"));
            audit("memory lower save/recall",
                  std::abs(rawL(bp, 1, "cutoff") - 0.44f) < 0.02f, detail);
            clickDev(devs[95][0], devs[95][1], devs[95][2], devs[95][3]);

            // Persistence roundtrip.
            juce::MemoryBlock state;
            bp.getStateInformation(state);
            Prophet10Processor bp2;
            bp2.setStateInformation(state.getData(), (int) state.getSize());
            std::vector<float> slots((size_t) BJ_MEMORY_SLOTS
                                     * BJ_MEMORY_ACTIVE);
            std::vector<unsigned char> occupied((size_t) BJ_MEMORY_SLOTS);
            bjMemoryExport(slots.data(), occupied.data());
            int occupiedCount = 0;
            for (auto o : occupied)
                if (o) ++occupiedCount;
            const float saved13 = slots[(size_t) 13 * BJ_MEMORY_ACTIVE + 33];
            std::snprintf(detail, sizeof(detail),
                          "state uCut %.3f/%.3f slot13 %.3f occupied %d (66 factory, 13/14 overwritten)",
                          rawL(bp2, 0, "cutoff"), rawL(bp, 0, "cutoff"),
                          saved13, occupiedCount);
            audit("state persistence",
                  std::abs(rawL(bp2, 0, "cutoff") - rawL(bp, 0, "cutoff"))
                          < 0.001f
                      && std::abs(saved13 - 0.33f) < 0.02f
                      && occupied[11] != 0 && occupied[12] != 0
                      && occupied[888] != 0 && occupiedCount >= 66,
                  detail);

            // Panel keyboards momentary, both manuals.
            setupClean(bp); setParam(bp, "masterBalance", 1.0f);
            clickXY(400, 290);
            double upKeyLvl = rms(render(bp, 0.6, {}).l, 0.15, 0.55);
            clickXY(400, 290);
            double upKeyOff = rms(render(bp, 0.8, {}).l, 0.45, 0.75);
            setupClean(bp); setParam(bp, "masterBalance", 0.0f);
            clickXY(400, 388);
            double loKeyLvl = rms(render(bp, 0.6, {}).l, 0.15, 0.55);
            clickXY(400, 388);
            double loKeyOff = rms(render(bp, 0.8, {}).l, 0.45, 0.75);
            std::snprintf(detail, sizeof(detail),
                          "upper key %.3f->%.3f lower key %.3f->%.3f",
                          upKeyLvl, upKeyOff, loKeyLvl, loKeyOff);
            audit("panel keyboards momentary",
                  upKeyLvl > 0.01 && upKeyOff < upKeyLvl * 0.4
                      && loKeyLvl > 0.01 && loKeyOff < loKeyLvl * 0.4,
                  detail);

            // Upper mods: pitch slider bends upper (held), selector
            // for lower pitch routing.
            setupClean(bp); setParam(bp, "masterBalance", 1.0f);
            bjMouse(g_win, 0, 30, 280, 1);
            for (int i = 1; i <= 6; ++i)
                bjMouse(g_win, 2, 30, 280 - i * 9, 1);
            double bentPitch = measurePitch(renderNote(bp, 69, 0.6, 1),
                                            0.2, 0.55);
            bjMouse(g_win, 1, 30, 231, 1);
            std::snprintf(detail, sizeof(detail),
                          "panel pitch slider upper pitch %.1f Hz", bentPitch);
            audit("upper mods pitch slider", bentPitch > 465.0, detail);

            // Lower pitch selector off -> lower unbent; on -> bent.
            clickDev(580, 560, 90, 135, 2); // lower pitch selector off
            setupClean(bp); setParam(bp, "masterBalance", 0.0f);
            bjMouse(g_win, 0, 30, 280, 1);
            for (int i = 1; i <= 6; ++i)
                bjMouse(g_win, 2, 30, 280 - i * 9, 1);
            double unbentPitch = measurePitch(renderNote(bp, 69, 0.6, 2),
                                              0.2, 0.55);
            bjMouse(g_win, 1, 30, 231, 1);
            clickDev(580, 560, 90, 135, 2); // selector back on
            bjMouse(g_win, 0, 30, 280, 1);
            for (int i = 1; i <= 6; ++i)
                bjMouse(g_win, 2, 30, 280 - i * 9, 1);
            double bentLower = measurePitch(renderNote(bp, 69, 0.6, 2),
                                            0.2, 0.55);
            bjMouse(g_win, 1, 30, 231, 1);
            std::snprintf(detail, sizeof(detail),
                          "lower pitch selector off %.1f on %.1f Hz",
                          unbentPitch, bentLower);
            audit("upper mods pitch selectors",
                  std::abs(unbentPitch - 440.0) < 10.0 && bentLower > 465.0,
                  detail);

            // Mod slider -> wmFreqA spread.
            setupClean(bp); setParam(bp, "masterBalance", 1.0f);
            setL(bp, 0, "wmFreqA", 1.0f); setL(bp, 0, "lfoFreq", 0.7f);
            bjMouse(g_win, 0, 50, 280, 1);
            for (int i = 1; i <= 6; ++i)
                bjMouse(g_win, 2, 50, 280 - i * 9, 1);
            bjMouse(g_win, 1, 50, 231, 1);
            double modSpread = pitchSpread(renderNote(bp, 69, 1.2, 1),
                                           0.2, 1.1);
            std::snprintf(detail, sizeof(detail),
                          "panel mod slider spread %.1f Hz", modSpread);
            audit("upper mods mod slider", modSpread > 3.0, detail);

            // Lower mods panel: rate knob + upper arp button.
            setupClean(bp); setParam(bp, "masterBalance", 1.0f);
            dragKnob(300, 520, 220, 220, true, 4);
            clickDev(260, 122, 90, 140, 4); // upper arp on
            auto arpX = render(bp, 1.2,
                               {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                                {0, juce::MidiMessage::noteOn(1, 64, 0.9f)},
                                {0, juce::MidiMessage::noteOn(1, 67, 0.9f)}}).l;
            double arpSpread = pitchSpread(arpX, 0.05, 1.1);
            clickDev(260, 122, 90, 140, 4); // arp off
            render(bp, 0.5,
                   {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
            std::snprintf(detail, sizeof(detail),
                          "panel arp spread %.1f Hz", arpSpread);
            audit("lower mods arp+rate", arpSpread > 50.0, detail);

            // Direction up + range 1 + trigger toggle buttons.
            clickDev(860, 122, 90, 140, 4); // dir up (dev4)
            clickDev(60, 830, 90, 140, 4);  // range 1 octave (dev7)
            clickDev(860, 420, 90, 140, 4); // upper trigger off (dev9)
            clickDev(860, 420, 90, 140, 4); // trigger back on
            clickDev(260, 122, 90, 140, 4); // upper arp on
            auto dirX = render(bp, 0.8,
                               {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                                {0, juce::MidiMessage::noteOn(1, 64, 0.9f)},
                                {0, juce::MidiMessage::noteOn(1, 67, 0.9f)}}).l;
            double dirFirst = measurePitch(dirX, 0.01, 0.09);
            clickDev(260, 122, 90, 140, 4);
            render(bp, 0.5,
                   {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
            std::snprintf(detail, sizeof(detail),
                          "panel arp dir-up first %.1f Hz (262)", dirFirst);
            audit("lower mods dir/range/trigger",
                  std::abs(dirFirst - 261.6) < 20.0, detail);

            // Sequencer panel buttons: upper rec/play.
            setupClean(bp); setParam(bp, "masterBalance", 1.0f);
            clickDev(660, 625, 90, 140, 4); // upper seq rec on
            render(bp, 0.9,
                   {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
                    {(int) (0.15 * kSr), juce::MidiMessage::noteOff(1, 60)},
                    {(int) (0.3 * kSr), juce::MidiMessage::noteOn(1, 64, 0.9f)},
                    {(int) (0.45 * kSr), juce::MidiMessage::noteOff(1, 64)},
                    {(int) (0.6 * kSr), juce::MidiMessage::noteOn(1, 67, 0.9f)},
                    {(int) (0.75 * kSr), juce::MidiMessage::noteOff(1, 67)}});
            clickDev(660, 625, 90, 140, 4); // rec off
            clickDev(860, 625, 90, 140, 4); // upper seq play on
            auto seqX = renderNote(bp, 60, 1.2, 1);
            double seqSpread = pitchSpread(seqX, 0.05, 1.1);
            clickDev(860, 625, 90, 140, 4); // play off
            render(bp, 0.5,
                   {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
            std::snprintf(detail, sizeof(detail),
                          "panel seq spread %.1f Hz", seqSpread);
            audit("lower mods seq rec/play", seqSpread > 50.0, detail);

            // Lower arp panel button.
            setupClean(bp); setParam(bp, "masterBalance", 0.0f);
            clickDev(60, 122, 90, 140, 4); // lower arp on
            auto lArpX = render(bp, 1.0,
                                {{0, juce::MidiMessage::noteOn(2, 60, 0.9f)},
                                 {0, juce::MidiMessage::noteOn(2, 67, 0.9f)}}).l;
            double lArpSpread = pitchSpread(lArpX, 0.05, 0.95);
            clickDev(60, 122, 90, 140, 4);
            render(bp, 0.5,
                   {{0, juce::MidiMessage::controllerEvent(2, 123, 0)}});
            std::snprintf(detail, sizeof(detail),
                          "panel lower arp spread %.1f Hz", lArpSpread);
            audit("lower mods lower arp", lArpSpread > 50.0, detail);

            bjDestroy(g_win);
            g_win = nullptr;
            g_proc = nullptr;
        }
    }

    std::printf("AUDIT TOTAL %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
