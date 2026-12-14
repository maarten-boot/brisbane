// fix4_test.cpp — Bristol Juno JUCE fix round 4.
// Jonathan: "Check the vco vcf and tuning in this section, something
// is wrong" (TUNE section photo) + "J'aimerais travaillier le
// memory" + "Pulse dans le dco aussi". Hold field-confirmed OK:
// regression check only, no behavior change.
//
// Covers: DCO Mod / VCF Mod slider mouse drags through real
// Brighton + cap pixel positions, Tuning knob = Bristol gtune
// (+-1 semitone, was +-7), Glide knob drag, Power state/cap,
// MEMORY factory presets (juno0..7,100.mem) + save/recall/display/
// up/down/host-state through panel mouse clicks, DCO Pulse duty
// cycle / PWM ENV+LFO+MAN / mix levels, Hold regression.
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
    std::printf("AUDIT %-26s %s %s\n", what, ok ? "WORKS" : "BROKEN",
                detail);
    if (!ok)
        ++failures;
}
static constexpr double kSr = 44100.0;
static constexpr int kBlock = 512;
static constexpr double kPi = 3.14159265358979;

static void setParam(JunoProcessor& p, const char* id, float norm)
{
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, norm));
}
static float raw(JunoProcessor& p, const char* id)
{
    return p.apvts.getRawParameterValue(id)->load();
}
static void setupClean(JunoProcessor& p)
{
    p.setPlayConfigDetails(0, 2, kSr, kBlock);
    p.prepareToPlay(kSr, kBlock);
    setParam(p, "power", 1.0f);
    setParam(p, "saw", 1.0f);
    setParam(p, "pulse", 0.0f);
    setParam(p, "subLevel", 0.0f);
    setParam(p, "noiseLevel", 0.0f);
    setParam(p, "hpf", 0.0f);
    setParam(p, "cutoff", 1.0f);
    setParam(p, "resonance", 0.0f);
    setParam(p, "envAmt", 0.0f);
    setParam(p, "lfoAmt", 0.0f);
    setParam(p, "dcoLfoMod", 0.0f);
    setParam(p, "glide", 0.0f);
    setParam(p, "tune", 0.5f);
    setParam(p, "pitchBendRange", 0.471f);
    setParam(p, "wheelVcf", 0.0f);
    setParam(p, "pwmAmount", 0.0f);
    setParam(p, "pulseWidth", 1.0f);
    setParam(p, "pwmSource", 0.0f);
    setParam(p, "attack", 0.0f);
    setParam(p, "decay", 0.1f);
    setParam(p, "sustain", 1.0f);
    setParam(p, "release", 0.05f);
    setParam(p, "ampGate", 0.0f);
    setParam(p, "chorus", 0.0f);
    setParam(p, "level", 0.5f);
    setParam(p, "arpOn", 0.0f);
    setParam(p, "hold", 0.0f);
    setParam(p, "keyTranspose", 0.5f);
    setParam(p, "lfoManual", 0.0f);
    setParam(p, "lfoAuto", 1.0f);
    setParam(p, "lfoDelay", 0.0f);
    setParam(p, "envPolarity", 0.0f);
    setParam(p, "keyTrack", 0.0f);
}
struct Event { int at; juce::MidiMessage msg; };
static std::vector<float> render(JunoProcessor& p, double seconds,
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
static std::vector<float> renderNote(JunoProcessor& p, int note,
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
            { halfBest = corrs[(size_t) lag]; halfLag = lag; }
        if (halfBest > best * 0.92) { bestLag = halfLag; best = halfBest; }
        else break;
    }
    return bestLag > 0 ? kSr / bestLag : 0.0;
}
static double noteFreq(int note)
{ return 440.0 * std::pow(2.0, (note - 69) / 12.0); }
static double semis(double measured, int note)
{ return measured > 0 ? 12.0 * std::log2(measured / noteFreq(note)) : 999.0; }
static double brightness(const std::vector<float>& x, int note,
                         double a, double b)
{
    const double f0 = noteFreq(note);
    double harm = 0.0;
    for (int h = 2; h <= 8; ++h) harm += goertzel(x, f0 * h, a, b);
    return harm / std::max(1e-9, goertzel(x, f0, a, b));
}
// Fraction of samples above zero (pulse duty, DC-removed by mean).
static double duty(const std::vector<float>& x, double a, double b)
{
    const int i0 = (int) (a * kSr);
    const int i1 = std::min((int) x.size(), (int) (b * kSr));
    if (i1 <= i0) return 0.0;
    double mean = 0.0;
    for (int i = i0; i < i1; ++i) mean += x[(size_t) i];
    mean /= (i1 - i0);
    int above = 0;
    for (int i = i0; i < i1; ++i)
        if (x[(size_t) i] > mean) ++above;
    return (double) above / (i1 - i0);
}

// --- Brighton panel mouse probe -------------------------------------
static JunoProcessor* g_proc = nullptr;
static void onBrighton(int c, int o, int v)
{
    if (g_proc) g_proc->handleBrightonMsg(c, o, v);
}
static void* g_win = nullptr;
static void click(int x, int y)
{
    bjMouse(g_win, 0, x, y, 1);
    bjMouse(g_win, 1, x, y, 1);
    bjPump(g_win);
}
static void dragY(int x, int y0, int y1)
{
    bjMouse(g_win, 0, x, y0, 1);
    for (int i = 1; i <= 8; ++i)
        bjMouse(g_win, 2, x, y0 + (y1 - y0) * i / 8, 1);
    bjMouse(g_win, 1, x, y1, 1);
    bjPump(g_win);
}
// Hash of a framebuffer region (cap/display pixel checks).
static uint32_t regionHash(int x0, int y0, int x1, int y1)
{
    int w = 0, h = 0;
    const uint32_t* fb = bjFramebuffer(&w, &h);
    uint32_t hash = 2166136261u;
    for (int y = y0; y < y1 && y < h; ++y)
        for (int x = x0; x < x1 && x < w; ++x)
        {
            hash ^= fb[y * w + x] & 0xffffffu;
            hash *= 16777619u;
        }
    return hash;
}
static int greenPixels(int x0, int y0, int x1, int y1)
{
    int w = 0, h = 0;
    const uint32_t* fb = bjFramebuffer(&w, &h);
    int n = 0;
    for (int y = y0; y < y1 && y < h; ++y)
        for (int x = x0; x < x1 && x < w; ++x)
        {
            const uint32_t px = fb[y * w + x];
            const int r = (int) (px >> 16) & 0xff;
            const int g = (int) (px >> 8) & 0xff;
            const int b = (int) px & 0xff;
            if (g > 120 && g > r + 40 && g > b + 40) ++n;
        }
    return n;
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    char detail[320];
    const char* root = argc > 1 ? argv[1] : ".";

    // ============ TUNE: Tuning knob = Bristol gtune +-1 st ========
    {
        JunoProcessor p; setupClean(p);
        auto centre = renderNote(p, 69, 0.8);
        p.handleBrightonMsg(126, 1, 16383); // Tuning max
        auto hi = renderNote(p, 69, 0.8);
        p.handleBrightonMsg(126, 1, 0);     // Tuning min
        auto lo = renderNote(p, 69, 0.8);
        const double c = semis(measurePitch(centre, 0.2, 0.7), 69);
        const double h = semis(measurePitch(hi, 0.2, 0.7), 69);
        const double l = semis(measurePitch(lo, 0.2, 0.7), 69);
        std::snprintf(detail, sizeof(detail),
                      "centre %+.2f st, max %+.2f st, min %+.2f st "
                      "(Bristol gtune +-1; was +-7)", c, h, l);
        audit("Tuning knob (gtune)",
              std::abs(c) < 0.15 && h > 0.8 && h < 1.2
                  && l < -0.8 && l > -1.2, detail);
    }
    // DCO Mod slider: bend range 0 / default / full.
    {
        JunoProcessor p; setupClean(p);
        setParam(p, "pitchBendRange", 0.0f);
        auto flat = render(p, 0.8,
            {{0, juce::MidiMessage::pitchWheel(1, 16383)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        setParam(p, "pitchBendRange", 1.0f);
        auto wide = render(p, 0.8,
            {{0, juce::MidiMessage::pitchWheel(1, 12288)},
             {0, juce::MidiMessage::noteOn(1, 57, 0.9f)}});
        std::snprintf(detail, sizeof(detail),
                      "range0+bend %+.2f st, rangeFull+halfBend %+.2f st "
                      "(expect 0 / +12)",
                      semis(measurePitch(flat, 0.2, 0.7), 69),
                      semis(measurePitch(wide, 0.2, 0.7), 57));
        audit("DCO Mod slider",
              std::abs(semis(measurePitch(flat, 0.2, 0.7), 69)) < 0.3
                  && std::abs(semis(measurePitch(wide, 0.2, 0.7), 57)
                              - 12.0) < 0.6, detail);
    }
    // VCF Mod slider: bend wheel -> filter brightness.
    {
        JunoProcessor p; setupClean(p);
        setParam(p, "cutoff", 0.15f);
        setParam(p, "wheelVcf", 1.0f);
        setParam(p, "pitchBendRange", 0.0f);
        p.handleBrightonMsg(0xf00, 0, 0);
        auto dark = renderNote(p, 60, 0.8);
        p.handleBrightonMsg(0xf00, 0, 16383);
        auto bright = renderNote(p, 60, 0.8);
        std::snprintf(detail, sizeof(detail),
                      "bendDown brightness %.3f bendUp %.3f",
                      brightness(dark, 60, 0.2, 0.7),
                      brightness(bright, 60, 0.2, 0.7));
        audit("VCF Mod slider",
              brightness(bright, 60, 0.2, 0.7)
                  > brightness(dark, 60, 0.2, 0.7) * 1.5, detail);
    }

    // ============ Brighton mouse: TUNE section + MEMORY ===========
    {
        JunoProcessor p; setupClean(p);
        g_proc = &p;
        bjSetMidiCallback(&onBrighton);
        bjInitSynth();
        g_win = bjCreate(root);
        audit("Brighton create", g_win != nullptr, "panel window");
        if (g_win != nullptr)
        {
            bjPump(g_win);
            // Editor-style sync of TUNE defaults.
            bjSetDevice(g_win, 0, 1.0f);    // power on
            bjSetDevice(g_win, 1, 0.471f);  // DCO Mod juno0
            bjSetDevice(g_win, 2, 0.0f);    // VCF Mod juno0
            bjSetDevice(g_win, 3, 0.5f);    // Tuning centre
            bjSetDevice(g_win, 4, 0.0f);    // Glide 0
            bjPump(g_win);
            const uint32_t dcoCapMid = regionHash(50, 40, 64, 112);
            const uint32_t powerOnHash = regionHash(24, 40, 44, 90);

            dragY(57, 90, 45); // DCO Mod slider up
            const float dcoUp = raw(p, "pitchBendRange");
            const uint32_t dcoCapTop = regionHash(50, 40, 64, 112);
            dragY(57, 45, 105); // and down
            const float dcoDown = raw(p, "pitchBendRange");
            std::snprintf(detail, sizeof(detail),
                          "drag up -> %.3f, down -> %.3f, cap pixels "
                          "moved=%s", dcoUp, dcoDown,
                          dcoCapMid != dcoCapTop ? "yes" : "NO");
            audit("DCO Mod mouse+cap",
                  dcoUp > 0.9f && dcoDown < 0.1f
                      && dcoCapMid != dcoCapTop, detail);

            dragY(70, 105, 45); // VCF Mod up
            const float vcfUp = raw(p, "wheelVcf");
            dragY(70, 45, 105);
            const float vcfDown = raw(p, "wheelVcf");
            std::snprintf(detail, sizeof(detail),
                          "drag up -> %.3f, down -> %.3f",
                          vcfUp, vcfDown);
            audit("VCF Mod mouse", vcfUp > 0.9f && vcfDown < 0.1f,
                  detail);

            // Tuning knob: angular drag around knob centre (~92,52).
            bjMouse(g_win, 0, 92, 44, 1);
            bjMouse(g_win, 2, 100, 48, 1);
            bjMouse(g_win, 2, 100, 56, 1);
            bjMouse(g_win, 1, 100, 56, 1);
            bjPump(g_win);
            const float tuneAfter = raw(p, "tune");
            bjSetDevice(g_win, 3, 0.5f); // recentre
            std::snprintf(detail, sizeof(detail),
                          "knob drag -> tune %.3f, recentred %.3f",
                          tuneAfter, raw(p, "tune"));
            audit("Tuning knob mouse",
                  tuneAfter > 0.55f
                      && std::abs(raw(p, "tune") - 0.5f) < 0.02f,
                  detail);

            // Glide knob (~92,79).
            bjMouse(g_win, 0, 92, 71, 1);
            bjMouse(g_win, 2, 100, 75, 1);
            bjMouse(g_win, 2, 100, 83, 1);
            bjMouse(g_win, 1, 100, 83, 1);
            bjPump(g_win);
            const float glideAfter = raw(p, "glide");
            bjSetDevice(g_win, 4, 0.0f);
            std::snprintf(detail, sizeof(detail),
                          "knob drag -> glide %.3f", glideAfter);
            audit("Glide knob mouse", glideAfter > 0.1f, detail);

            // Power button toggle + rendering change.
            click(34, 68);
            const float powerOff = raw(p, "power");
            const uint32_t powerOffHash = regionHash(24, 40, 44, 90);
            click(34, 68);
            std::snprintf(detail, sizeof(detail),
                          "click -> power %.0f, click -> %.0f, "
                          "button pixels changed=%s",
                          powerOff, raw(p, "power"),
                          powerOnHash != powerOffHash ? "yes" : "NO");
            audit("Power button",
                  powerOff < 0.5f && raw(p, "power") > 0.5f
                      && powerOnHash != powerOffHash, detail);

            // ---- MEMORY: factory slots seeded ----
            std::vector<float> slots(
                (size_t) BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE, 0.0f);
            std::vector<unsigned char> occupied(BJ_MEMORY_SLOTS, 0);
            bjMemoryExport(slots.data(), occupied.data());
            int factoryCount = 0;
            for (int s : {0, 1, 2, 3, 4, 5, 6, 7, 100})
                if (occupied[(size_t) s]) ++factoryCount;
            std::snprintf(detail, sizeof(detail),
                          "%d/9 factory slots occupied (0-7,100), "
                          "slot1 cutoff=%.3f slot100 cutoff=%.3f",
                          factoryCount,
                          slots[(size_t) 1 * BJ_MEMORY_ACTIVE + 20],
                          slots[(size_t) 100 * BJ_MEMORY_ACTIVE + 20]);
            audit("Memory factory seed", factoryCount == 9, detail);

            // Recall factory slot 1 via digit + Load buttons.
            // Digit buttons dev39..48: two rows x=727..784 step14,
            // y=86 (0-4) / 93..100 (5-9) approx; Load dev49 (770,72).
            click(741, 86); // digit 1
            click(770, 72); // LOAD
            const float cut1 = raw(p, "cutoff");
            const int green1 = greenPixels(700, 20, 800, 55);
            auto snd1 = renderNote(p, 60, 0.8);
            // Recall factory slot 0 via MEM DOWN (digit entry
            // accumulates: 1 then 0 would be location 10, Bristol
            // junoMemory semantics).
            click(727, 113); // MEM DOWN 1 -> 0
            const float cut0 = raw(p, "cutoff");
            auto snd0 = renderNote(p, 60, 0.8);
            std::snprintf(detail, sizeof(detail),
                          "slot1 cutoff %.3f (juno1 0.538) slot0 "
                          "cutoff %.3f (juno0 0.000), brightness "
                          "%.3f vs %.3f, display green px=%d",
                          cut1, cut0,
                          brightness(snd1, 60, 0.2, 0.7),
                          brightness(snd0, 60, 0.2, 0.7), green1);
            audit("Memory factory recall",
                  std::abs(cut1 - 0.538f) < 0.03f && cut0 < 0.03f
                      && green1 > 5, detail);

            // Save current panel to slot 42, change, recall.
            bjSetDevice(g_win, 20, 0.33f); // cutoff
            bjPump(g_win);
            click(755, 86); // digit 2 -> location 2
            click(770, 72); // LOAD slot2 (factory) first
            click(727, 93); // digit 5 -> location 25? (2*10+5)
            // Use explicit slot 42: digits 4 then 2 from fresh entry
            // is location-dependent; instead save wherever we are
            // and recall the same location.
            bjSetDevice(g_win, 20, 0.33f);
            bjPump(g_win);
            click(784, 72); // SAVE
            bjSetDevice(g_win, 20, 0.95f);
            bjPump(g_win);
            const float cutChanged = raw(p, "cutoff");
            click(770, 72); // LOAD
            const float cutRecalled = raw(p, "cutoff");
            std::snprintf(detail, sizeof(detail),
                          "saved cutoff 0.33, changed to %.3f, "
                          "recalled %.3f", cutChanged, cutRecalled);
            audit("Memory save/recall",
                  cutChanged > 0.9f
                      && std::abs(cutRecalled - 0.33f) < 0.03f,
                  detail);

            // Up/down buttons walk occupied slots, no hang, display
            // updates (green pixels present, region hash changes).
            const uint32_t dispBefore = regionHash(700, 20, 800, 55);
            click(784, 113); // MEM UP
            const uint32_t dispUp = regionHash(700, 20, 800, 55);
            click(727, 113); // MEM DOWN
            const uint32_t dispDown = regionHash(700, 20, 800, 55);
            std::snprintf(detail, sizeof(detail),
                          "display hash before=%08x up=%08x down=%08x "
                          "green=%d", dispBefore, dispUp, dispDown,
                          greenPixels(700, 20, 800, 55));
            audit("Memory up/down+display",
                  dispBefore != dispUp && dispUp != dispDown
                      && greenPixels(700, 20, 800, 55) > 5, detail);

            // Host state round-trip preserves user slot + factory.
            juce::MemoryBlock state;
            p.getStateInformation(state);
            std::vector<float> before(slots.size(), 0.0f);
            std::vector<unsigned char> occBefore(BJ_MEMORY_SLOTS, 0);
            bjMemoryExport(before.data(), occBefore.data());
            // Wipe slots, restore from state.
            std::vector<float> zeros(slots.size(), 0.0f);
            std::vector<unsigned char> occZeros(BJ_MEMORY_SLOTS, 0);
            bjMemoryImport(zeros.data(), occZeros.data());
            JunoProcessor p2;
            p2.setStateInformation(state.getData(), (int) state.getSize());
            std::vector<float> after(slots.size(), 0.0f);
            std::vector<unsigned char> occAfter(BJ_MEMORY_SLOTS, 0);
            bjMemoryExport(after.data(), occAfter.data());
            audit("Memory host-state",
                  after == before && occAfter == occBefore,
                  "slots identical after save/wipe/restore");
        }
        g_proc = nullptr;
    }

    // ============ DCO Pulse =======================================
    {
        // Pulse only, MAN, amount 0: duty vs pulseWidth param.
        // junodco: cpwm +8 while wtp > width - mod, width =
        // pulseWidth*512, mod = amount*500.
        JunoProcessor p; setupClean(p);
        setParam(p, "saw", 0.0f);
        setParam(p, "pulse", 1.0f);
        setParam(p, "pwmSource", 0.0f); // MAN
        setParam(p, "pwmAmount", 0.0f);
        setParam(p, "pulseWidth", 1.0f); // width 512 -> duty ~50%
        auto sq = renderNote(p, 69, 0.8);
        setParam(p, "pulseWidth", 0.5f); // width 256 -> duty ~75%
        auto wide = renderNote(p, 69, 0.8);
        setParam(p, "pulseWidth", 0.0f); // width 25 -> duty ~98%
        auto narrow = renderNote(p, 69, 0.8);
        std::snprintf(detail, sizeof(detail),
                      "duty width1.0=%.3f width0.5=%.3f width0=%.3f "
                      "pitch %.1f Hz",
                      duty(sq, 0.2, 0.7), duty(wide, 0.2, 0.7),
                      duty(narrow, 0.2, 0.7),
                      measurePitch(sq, 0.2, 0.7));
        audit("Pulse duty vs width",
              std::abs(duty(sq, 0.2, 0.7) - 0.5) < 0.06
                  && duty(wide, 0.2, 0.7) > 0.68
                  && duty(wide, 0.2, 0.7) < 0.82
                  && duty(narrow, 0.2, 0.7) > 0.9
                  && std::abs(semis(measurePitch(sq, 0.2, 0.7), 69))
                         < 0.2, detail);
    }
    {
        // PWM amount MAN: mod = amount*500 shifts duty.
        JunoProcessor p; setupClean(p);
        setParam(p, "saw", 0.0f);
        setParam(p, "pulse", 1.0f);
        setParam(p, "pwmSource", 0.0f);
        setParam(p, "pulseWidth", 1.0f);
        setParam(p, "pwmAmount", 0.0f);
        auto d0 = renderNote(p, 69, 0.8);
        setParam(p, "pwmAmount", 1.0f); // mod 500, threshold 12
        auto d1 = renderNote(p, 69, 0.8);
        std::snprintf(detail, sizeof(detail),
                      "MAN amount0 duty %.3f amount1 duty %.3f",
                      duty(d0, 0.2, 0.7), duty(d1, 0.2, 0.7));
        audit("PWM MAN amount",
              duty(d1, 0.2, 0.7) > duty(d0, 0.2, 0.7) + 0.3, detail);
    }
    {
        // PWM ENV: duty sweeps as envelope decays.
        JunoProcessor p; setupClean(p);
        setParam(p, "saw", 0.0f);
        setParam(p, "pulse", 1.0f);
        setParam(p, "pwmSource", 1.0f); // choice index 2 = ENV (norm)
        setParam(p, "pwmAmount", 1.0f);
        setParam(p, "attack", 0.0f);
        setParam(p, "decay", 0.5f);
        setParam(p, "sustain", 0.0f);
        auto env = renderNote(p, 69, 1.2);
        const double early = duty(env, 0.02, 0.12);
        const double late = duty(env, 0.9, 1.1);
        std::snprintf(detail, sizeof(detail),
                      "ENV duty early %.3f late %.3f", early, late);
        audit("PWM ENV sweep", std::abs(early - late) > 0.15, detail);
    }
    {
        // PWM LFO: duty oscillates.
        JunoProcessor p; setupClean(p);
        setParam(p, "saw", 0.0f);
        setParam(p, "pulse", 1.0f);
        setParam(p, "pwmSource", 0.5f); // choice index 1 = LFO
        setParam(p, "pwmAmount", 1.0f);
        auto lfo = render(p, 1.6,
            {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        double lo = 1.0, hi = 0.0;
        for (double t = 0.2; t < 1.4; t += 0.01)
        {
            const double d = duty(lfo, t, t + 0.01);
            lo = std::min(lo, d); hi = std::max(hi, d);
        }
        std::snprintf(detail, sizeof(detail),
                      "LFO duty min %.3f max %.3f", lo, hi);
        audit("PWM LFO sweep", hi - lo > 0.2, detail);
    }
    {
        // Mix levels: pulse vs saw vs sub, each alone then together.
        JunoProcessor p; setupClean(p);
        setParam(p, "saw", 0.0f); setParam(p, "pulse", 1.0f);
        auto pulseOnly = renderNote(p, 60, 0.8);
        setParam(p, "pulse", 0.0f); setParam(p, "saw", 1.0f);
        auto sawOnly = renderNote(p, 60, 0.8);
        setParam(p, "saw", 0.0f); setParam(p, "subLevel", 1.0f);
        auto subOnly = renderNote(p, 60, 0.8);
        setParam(p, "saw", 1.0f); setParam(p, "pulse", 1.0f);
        auto all = renderNote(p, 60, 0.8);
        std::snprintf(detail, sizeof(detail),
                      "RMS pulse %.3f saw %.3f sub %.3f all %.3f",
                      rms(pulseOnly, 0.2, 0.7), rms(sawOnly, 0.2, 0.7),
                      rms(subOnly, 0.2, 0.7), rms(all, 0.2, 0.7));
        audit("Pulse/saw/sub mix",
              rms(pulseOnly, 0.2, 0.7) > 0.05
                  && rms(sawOnly, 0.2, 0.7) > 0.05
                  && rms(subOnly, 0.2, 0.7) > 0.05
                  && rms(all, 0.2, 0.7)
                         > rms(pulseOnly, 0.2, 0.7), detail);
    }
    {
        // Pulse button dispatch (dev14: c1 o7).
        JunoProcessor p; setupClean(p);
        p.handleBrightonMsg(1, 7, 16383);
        const bool on = raw(p, "pulse") > 0.5f;
        p.handleBrightonMsg(1, 7, 0);
        audit("Pulse button dispatch",
              on && raw(p, "pulse") < 0.5f, "c1/o7 toggles pulse");
    }

    // ============ Hold regression (field-confirmed OK) ============
    {
        JunoProcessor p; setupClean(p);
        setParam(p, "hold", 1.0f);
        auto held = render(p, 1.6,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.4 * kSr), juce::MidiMessage::noteOff(1, 60)}});
        // Hold off via panel dispatch, then silence.
        p.handleBrightonMsg(127, 0, 0xc00); // BRISTOL_HOLD|0
        auto released = render(p, 0.8, {});
        std::snprintf(detail, sizeof(detail),
                      "held RMS %.3f after key-up, hold-off RMS %.4f",
                      rms(held, 1.0, 1.5), rms(released, 0.4, 0.7));
        audit("Hold regression",
              rms(held, 1.0, 1.5) > 0.05
                  && rms(released, 0.4, 0.7) < 0.01, detail);
    }
    {
        // Hold + arp: chord arpeggiates hands-free.
        JunoProcessor p; setupClean(p);
        setParam(p, "arpOn", 1.0f);
        setParam(p, "arpRate", 0.75f);
        setParam(p, "hold", 1.0f);
        auto arp = render(p, 2.0,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 64, 0.9f)},
             {(int) (0.3 * kSr), juce::MidiMessage::noteOff(1, 60)},
             {(int) (0.3 * kSr), juce::MidiMessage::noteOff(1, 64)}});
        std::snprintf(detail, sizeof(detail),
                      "arp+hold RMS late %.3f", rms(arp, 1.5, 1.9));
        audit("Hold+arp regression", rms(arp, 1.5, 1.9) > 0.03,
              detail);
    }

    std::printf(failures == 0 ? "ALL FIX4 TESTS PASSED\n"
                              : "%d FAILURES\n", failures);
    return failures == 0 ? 0 : 1;
}
