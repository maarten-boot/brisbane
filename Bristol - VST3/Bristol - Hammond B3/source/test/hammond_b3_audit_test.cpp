// hammond_b3_audit_test.cpp - Bristol - Hammond B3 audit.
// Every Brighton panel device: dispatch (real Brighton mouse
// probe where reachable) -> APVTS parameter -> measured DSP
// effect. Bristol originals (brightonHammondB3.c /
// bristolhammond.c / hammond.c / thesermon.c /
// hammondchorus.c / reverb.c / rotary.c / hammondB30..22.mem)
// are ground truth. Run from the synth folder:
//   ./BristolHammondB3Tests [bitmapRoot]
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/BrightonBridge.h"
#include "../Source/BitmapManifest.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

static int failures = 0;
static int checks = 0;
static void audit(const char* what, bool ok, const char* detail)
{
    ++checks;
    std::printf("AUDIT %-46s %s %s\n", what, ok ? "WORKS" : "BROKEN",
                detail);
    if (!ok)
        ++failures;
}
static constexpr double kSr = 44100.0;
static constexpr int kBlock = 512;
static constexpr double kPi = 3.14159265358979;
static char buf[512];

struct Event { int at; juce::MidiMessage msg; };
static void renderBoth(HammondB3Processor& p, double seconds,
                       std::vector<Event> events,
                       std::vector<float>& outL,
                       std::vector<float>& outR)
{
    const int total = (int) (seconds * kSr);
    outL.clear(); outR.clear();
    int pos = 0;
    while (pos < total)
    {
        const int n = std::min(kBlock, total - pos);
        juce::AudioBuffer<float> b(2, n);
        juce::MidiBuffer midi;
        for (auto& e : events)
            if (e.at >= pos && e.at < pos + n)
                midi.addEvent(e.msg, e.at - pos);
        p.processBlock(b, midi);
        outL.insert(outL.end(), b.getReadPointer(0),
                    b.getReadPointer(0) + n);
        outR.insert(outR.end(), b.getReadPointer(1),
                    b.getReadPointer(1) + n);
        pos += n;
    }
}
static std::vector<float> render(HammondB3Processor& p, double seconds,
                                 std::vector<Event> events)
{
    std::vector<float> l, r;
    renderBoth(p, seconds, events, l, r);
    return l;
}
static void setDevRaw(HammondB3Processor& p, int i, float raw)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(param->convertTo0to1(raw));
}
static float rawDev(HammondB3Processor& p, int i)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    return p.apvts.getRawParameterValue(id)->load();
}
static void clearAll(HammondB3Processor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    render(p, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 64, 0)},
                    {0, juce::MidiMessage::controllerEvent(2, 64, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 123, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 1, 64)},
                    {0, juce::MidiMessage::controllerEvent(1, 4, 127)},
                    {0, juce::MidiMessage::pitchWheel(1, 8192)}});
    render(p, 0.1, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
}
// Controlled baseline from hammondB30.mem opts, preacher /
// vibra / reverb / bright / perc / click off, drawbars zero,
// volume 0.5, Leslie type 1 high set. Caller sets device
// under test.
static void setup(HammondB3Processor& p)
{
    clearAll(p);
    float base[77] = {};
    for (int i = 0; i < 77; ++i) base[i] = 0.0f;
    base[18] = 1; base[20] = 3; base[35] = 1;
    base[39] = 0.33f; base[40] = 0.0f;
    base[41] = 0.98f; base[42] = 0.42f; base[43] = 0.31f;
    base[44] = 0.0f;
    base[45] = 0.37f; base[46] = 0.35f; base[47] = 0.64f;
    base[48] = 0.38f; base[49] = 0.94f; base[50] = 0.38f;
    base[51] = 0.06f; base[52] = 0.68f;
    base[53] = 0.016f; base[54] = 0.016f;
    base[57] = 1; base[58] = 0.66f; base[59] = 0.20f;
    base[60] = 0.66f; base[61] = 0.20f;
    base[62] = 0.60f; base[63] = 0.82f; base[64] = 0.85f;
    base[65] = 0.11f; base[66] = 0.85f;
    base[75] = 0.5f; base[76] = 0;
    for (int i = 0; i < 77; ++i)
        setDevRaw(p, i, base[i]);
}
static double rms(const std::vector<float>& x, double a, double b)
{
    const int i0 = (int) (a * kSr);
    const int i1 = std::min((int) x.size(), (int) (b * kSr));
    if (i1 <= i0) return 0.0;
    double s = 0.0;
    for (int i = i0; i < i1; ++i)
        s += (double) x[(size_t) i] * x[(size_t) i];
    return std::sqrt(s / (i1 - i0));
}
static double peak(const std::vector<float>& x, double a, double b)
{
    const int i0 = (int) (a * kSr);
    const int i1 = std::min((int) x.size(), (int) (b * kSr));
    double m = 0.0;
    for (int i = i0; i < i1; ++i)
        m = std::max(m, (double) std::abs(x[(size_t) i]));
    return m;
}
static double diffRms(const std::vector<float>& x,
                      const std::vector<float>& y, double a, double b)
{
    const int i0 = (int) (a * kSr);
    const int i1 = std::min({(int) x.size(), (int) y.size(),
                             (int) (b * kSr)});
    if (i1 <= i0) return 0.0;
    double s = 0.0;
    for (int i = i0; i < i1; ++i)
    {
        double d = (double) x[(size_t) i] - y[(size_t) i];
        s += d * d;
    }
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
    return std::sqrt(std::max(0.0, s1 * s1 + s2 * s2 -
                                       coeff * s1 * s2)) /
           std::max(1, i1 - i0);
}
static std::vector<float> note(HammondB3Processor& p, int chan = 1,
                               int n = 60, double seconds = 1.0,
                               float vel = 0.9f)
{
    return render(p, seconds,
                  {{0, juce::MidiMessage::noteOn(chan, n, vel)}});
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    HammondB3Processor p;
    p.setPlayConfigDetails(0, 2, kSr, kBlock);
    p.prepareToPlay(kSr, kBlock);

    // Startup: defaults hammondB30.mem (preacher on), sounds
    // on upper, lower and pedal.
    {
        auto x = note(p, 1, 60, 1.5);
        auto y = note(p, 2, 60, 1.5);
        auto z = note(p, 2, 24, 1.5);
        std::snprintf(buf, sizeof(buf),
                      "vol=%.3f upper=%.0f/%.0f lower=%.0f bass=%.0f rmsU=%.5f rmsL=%.5f rmsP=%.5f peak=%.3f",
                      rawDev(p, 75), rawDev(p, 9), rawDev(p, 11),
                      rawDev(p, 0), rawDev(p, 26),
                      rms(x, 0.5, 1.5), rms(y, 0.5, 1.5),
                      rms(z, 0.5, 1.5), peak(x, 0, 1.5));
        audit("startup hammondB30.mem sounds all manuals",
              rms(x, 0.5, 1.5) > 0.001 && rms(y, 0.5, 1.5) > 0.001
                  && rms(z, 0.5, 1.5) > 0.0005
                  && peak(x, 0, 1.5) < 1.0, buf);
    }
    // Bitmap manifest symbols resolve (extraction guard).
    {
        int ok = 0, total = 0;
        for (const auto& b : kBjBitmaps)
        {
            ++total;
            int size = 0;
            if (BinaryData::getNamedResource(b.symbol, size)
                && size > 0)
                ++ok;
        }
        std::snprintf(buf, sizeof(buf), "%d/%d symbols", ok, total);
        audit("bitmap manifest symbols resolve", ok == total, buf);
    }
    // Factory memories via program change; empty = FRE.
    {
        render(p, 0.1, {{0, juce::MidiMessage::programChange(1, 1)}});
        std::snprintf(buf, sizeof(buf), "vol=%.3f upper16=%.0f",
                      rawDev(p, 75), rawDev(p, 9));
        audit("program 1 recalls hammondB31.mem",
              std::abs(rawDev(p, 75) - 1.0f) < 0.001f
                  && rawDev(p, 9) == 8.0f, buf);
        render(p, 0.1, {{0, juce::MidiMessage::programChange(1, 22)}});
        std::snprintf(buf, sizeof(buf), "bass16=%.0f vol=%.3f",
                      rawDev(p, 26), rawDev(p, 75));
        audit("program 22 recalls hammondB322.mem",
              rawDev(p, 26) == 5.0f
                  && std::abs(rawDev(p, 75) - 1.0f) < 0.001f, buf);
        render(p, 0.1, {{0, juce::MidiMessage::programChange(1, 12)}});
        std::snprintf(buf, sizeof(buf),
                      "damaged slot12 vol=%.3f vibra=%.0f",
                      rawDev(p, 75), rawDev(p, 20));
        audit("program 12 damaged short .mem seeded as-is",
              rawDev(p, 75) == 0.0f && rawDev(p, 20) == 3.0f, buf);
        float v = rawDev(p, 75);
        render(p, 0.1, {{0, juce::MidiMessage::programChange(1, 99)}});
        std::snprintf(buf, sizeof(buf), "vol %.3f -> %.3f", v,
                      rawDev(p, 75));
        audit("program 99 is FRE (no change)",
              rawDev(p, 75) == v, buf);
        render(p, 0.1, {{0, juce::MidiMessage::programChange(1, 0)}});
        auto x = note(p, 1, 60, 1.0);
        std::snprintf(buf, sizeof(buf), "vol=%.3f rms=%.5f",
                      rawDev(p, 75), rms(x, 0.4, 1.0));
        audit("program 0 recalls + sounds",
              std::abs(rawDev(p, 75) - 0.4886f) < 0.01f
                  && rms(x, 0.4, 1.0) > 0.001, buf);
    }
    // Drawbars upper/lower/bass, goertzel per bus.
    {
        const double freq[9] = {131, 392, 262, 523, 785,
                                1047, 1308, 1570, 2093};
        for (int manual = 0; manual < 2; ++manual)
        {
            int base = manual == 0 ? 9 : 0;
            int chan = manual == 0 ? 1 : 2;
            for (int bus = 0; bus < 9; ++bus)
            {
                setup(p);
                auto off = note(p, chan, 60, 1.2);
                setup(p); setDevRaw(p, base + bus, 8);
                auto onx = note(p, chan, 60, 1.2);
                double g0 = goertzel(off, freq[bus], 0.5, 1.2);
                double g1 = goertzel(onx, freq[bus], 0.5, 1.2);
                std::snprintf(buf, sizeof(buf),
                              "goertzel %.0fHz %.5f -> %.5f rms=%.5f",
                              freq[bus], g0, g1, rms(onx, 0.5, 1.2));
                char name[64];
                std::snprintf(name, sizeof(name), "%s drawbar %d DSP",
                              manual == 0 ? "upper" : "lower", bus);
                audit(name, g1 > g0 + 0.00005
                                && rms(onx, 0.5, 1.2) > 0.001, buf);
            }
        }
        for (int bus = 0; bus < 2; ++bus)
        {
            setup(p); setDevRaw(p, 26 + bus, 8);
            auto onx = note(p, 2, 24, 1.2);
            double g1 = goertzel(onx, freq[bus], 0.5, 1.2);
            std::snprintf(buf, sizeof(buf),
                          "goertzel %.0fHz %.5f rms=%.5f",
                          freq[bus], g1, rms(onx, 0.5, 1.2));
            char name[64];
            std::snprintf(name, sizeof(name), "bass drawbar %d DSP",
                          bus);
            audit(name, g1 > 0.00005 && rms(onx, 0.5, 1.2) > 0.001,
                  buf);
        }
    }
    // Volume / CC4 / pitch bend / modwheel.
    {
        setup(p); setDevRaw(p, 11, 8); setDevRaw(p, 75, 0.1f);
        auto lo = note(p, 1, 60, 1.0);
        setup(p); setDevRaw(p, 11, 8); setDevRaw(p, 75, 0.9f);
        auto hi = note(p, 1, 60, 1.0);
        std::snprintf(buf, sizeof(buf), "lo=%.5f hi=%.5f",
                      rms(lo, 0.4, 1.0), rms(hi, 0.4, 1.0));
        audit("volume DSP", rms(hi, 0.4, 1.0) > rms(lo, 0.4, 1.0) * 2,
              buf);
        setup(p); setDevRaw(p, 11, 8);
        auto cc = render(p, 1.0,
            {{0, juce::MidiMessage::controllerEvent(1, 4, 20)},
             {0, juce::MidiMessage::noteOn(1, 60, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "cc4lo=%.5f hi=%.5f",
                      rms(cc, 0.4, 1.0), rms(hi, 0.4, 1.0));
        audit("CC4 foot pedal gain",
              rms(cc, 0.4, 1.0) < rms(hi, 0.4, 1.0) * 0.5, buf);
        setup(p); setDevRaw(p, 11, 8);
        auto bend = render(p, 1.2,
            {{0, juce::MidiMessage::pitchWheel(1, 16383)},
             {0, juce::MidiMessage::noteOn(1, 60, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "262=%.5f 294=%.5f",
                      goertzel(bend, 262, 0.5, 1.2),
                      goertzel(bend, 294, 0.5, 1.2));
        audit("pitch bend +2st DSP",
              goertzel(bend, 294, 0.5, 1.2)
                  > goertzel(bend, 262, 0.5, 1.2), buf);
        setup(p); setDevRaw(p, 11, 8);
        auto mw0 = note(p, 1, 60, 2.0);
        setup(p); setDevRaw(p, 11, 8);
        auto mw1 = render(p, 2.0,
            {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
             {0, juce::MidiMessage::noteOn(1, 60, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "dMw=%.5f",
                      diffRms(mw0, mw1, 0.5, 2.0));
        audit("modwheel CC1 leslie speed DSP",
              diffRms(mw0, mw1, 0.5, 2.0) > 0.0005, buf);
    }
    // Generic device-diff helper via lambda-ish blocks:
    // rockers and opts knobs measured against baseline.
    auto baseNote = [&](int chan = 1, double secs = 2.0) {
        setup(p); setDevRaw(p, 9, 8); setDevRaw(p, 11, 8);
        setDevRaw(p, 2, 8); setDevRaw(p, 26, 8);
        return note(p, chan, 60, secs);
    };
    auto devDiff = [&](const char* name, int dev, float val,
                       double thresh = 0.0003, int chan = 1,
                       int preDev = -1, float preVal = 0.0f) {
        auto a = baseNote(chan);
        setup(p); setDevRaw(p, 9, 8); setDevRaw(p, 11, 8);
        setDevRaw(p, 2, 8); setDevRaw(p, 26, 8);
        if (preDev >= 0) setDevRaw(p, preDev, preVal);
        setDevRaw(p, dev, val);
        auto b = note(p, chan, 60, 2.0);
        double d = diffRms(a, b, 0.3, 2.0);
        std::snprintf(buf, sizeof(buf), "d%d=%.5f", dev, d);
        audit(name, d > thresh, buf);
    };
    devDiff("leslie rocker 18 DSP", 18, 0);
    devDiff("reverb rocker 19 DSP", 19, 1, 0.0003, 1, 65, 0.9f);
    devDiff("bright rocker 21 + form DSP", 21, 1, 0.0003, 1, 57, 7);
    {
        // Percussive bus decays (sustain 0): measure early.
        for (int bus = 0; bus < 2; ++bus)
        {
            setup(p); setDevRaw(p, 11, 8);
            setDevRaw(p, 12 + bus, 8);
            auto a = note(p, 1, 60, 1.0);
            setup(p); setDevRaw(p, 11, 8);
            setDevRaw(p, 12 + bus, 8);
            setDevRaw(p, 22 + bus, 1);
            setDevRaw(p, 51, 0.9f);
            auto b = note(p, 1, 60, 1.0);
            double d = diffRms(a, b, 0.0, 0.8);
            std::snprintf(buf, sizeof(buf), "dPerc%d=%.5f", bus, d);
            audit(bus == 0 ? "perc 4 rocker 22 DSP"
                           : "perc 2 2/3 rocker 23 DSP",
                  d > 0.0003, buf);
        }
    }
    devDiff("leslie fast/slow switch 76 DSP", 76, 1);
    devDiff("leslie type sync 36 DSP", 36, 1);
    devDiff("leslie type nobass 37 DSP", 37, 1);
    {
        // Brake acts while accelerating after a decel built
        // up inertia tinc (rotary.c): fast target first
        // (decel), then slow knob (accel) with/without brake.
        auto brakeRun = [&](int brake) {
            setup(p); setDevRaw(p, 11, 8);
            setDevRaw(p, 40, 1.0f); setDevRaw(p, 41, 0.98f);
            setDevRaw(p, 38, (float) brake);
            auto x = render(p, 3.0,
                {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)}});
            setDevRaw(p, 41, 0.1f);
            auto y = render(p, 2.0, {});
            return y;
        };
        auto a = brakeRun(0);
        auto b = brakeRun(1);
        std::snprintf(buf, sizeof(buf), "d38=%.5f",
                      diffRms(a, b, 0.0, 2.0));
        audit("leslie brake 38 DSP",
              diffRms(a, b, 0.0, 2.0) > 0.0003, buf);
    }
    devDiff("leslie crossover 39 DSP", 39, 0.9f);
    devDiff("leslie inertia 40 DSP", 40, 0.9f);
    devDiff("leslie highfreq 41 DSP", 41, 0.2f);
    devDiff("leslie highdepth 42 DSP", 42, 0.05f);
    devDiff("leslie highphase 43 DSP", 43, 0.9f);
    devDiff("leslie overdrive 44 DSP", 44, 0.95f);
    devDiff("leslie lowfreq 45 DSP", 45, 0.95f, 0.0003, 1, 76, 1);
    devDiff("leslie lowdepth 46 DSP", 46, 0.05f, 0.0003, 1, 76, 1);
    devDiff("leslie lowphase 47 DSP", 47, 0.05f, 0.0003, 1, 76, 1);
    devDiff("leslie tphase 59 DSP", 59, 0.95f);
    devDiff("reverb decay 62 DSP", 62, 0.05f, 0.0003, 1, 19, 1);
    devDiff("reverb drive 63 DSP", 63, 0.05f, 0.0003, 1, 19, 1);
    devDiff("reverb crossover 64 DSP", 64, 0.05f, 0.0003, 1, 19, 1);
    devDiff("reverb feedback/wet 65 DSP", 65, 0.95f, 0.0003, 1, 19, 1);
    devDiff("reverb wet gain 66 DSP", 66, 0.05f, 0.0003, 1, 19, 1);
    // VibraChorus selector positions + opts knobs.
    {
        auto off = baseNote();
        for (int sel : {0, 1, 2, 4, 5, 6})
        {
            setup(p); setDevRaw(p, 9, 8); setDevRaw(p, 11, 8);
            setDevRaw(p, 20, (float) sel);
            auto b = note(p, 1, 60, 2.0);
            double d = diffRms(off, b, 0.3, 2.0);
            std::snprintf(buf, sizeof(buf), "sel%d d=%.5f", sel, d);
            char name[64];
            std::snprintf(name, sizeof(name),
                          "vibrachorus selector %d DSP", sel);
            audit(name, d > 0.0003, buf);
        }
    }
    devDiff("vibrachorus phase 48 DSP", 48, 0.95f, 0.0003, 1, 20, 6);
    devDiff("vibrachorus LC 49 DSP", 49, 0.1f, 0.0003, 1, 20, 6);
    devDiff("vibrachorus depth/gain 50 DSP", 50, 0.95f, 0.0003, 1, 20, 6);
    devDiff("vibrachorus PD/rate 61 DSP", 61, 0.95f, 0.0003, 1, 20, 6);
    // Percussion decay/grooming selectors + knobs.
    {
        auto percNote = [&](int slow, int soft, float d51, float d52,
                            float d53, float d54) {
            setup(p); setDevRaw(p, 11, 8); setDevRaw(p, 12, 8);
            setDevRaw(p, 22, 1);
            setDevRaw(p, 24, (float) slow);
            setDevRaw(p, 25, (float) soft);
            setDevRaw(p, 51, d51); setDevRaw(p, 52, d52);
            setDevRaw(p, 53, d53); setDevRaw(p, 54, d54);
            return note(p, 1, 60, 2.0);
        };
        auto fast = percNote(0, 0, 0.02f, 0.9f, 0.016f, 0.016f);
        auto slow = percNote(1, 0, 0.02f, 0.9f, 0.016f, 0.016f);
        auto knob51 = percNote(0, 0, 0.9f, 0.9f, 0.016f, 0.016f);
        auto knob52 = percNote(1, 0, 0.02f, 0.02f, 0.016f, 0.016f);
        std::snprintf(buf, sizeof(buf),
                      "tailFast=%.5f tailSlow=%.5f d51=%.5f d52=%.5f",
                      rms(fast, 1.0, 2.0), rms(slow, 1.0, 2.0),
                      diffRms(fast, knob51, 0.3, 2.0),
                      diffRms(slow, knob52, 0.3, 2.0));
        audit("perc slow 24 + decay knobs 51/52 DSP",
              diffRms(fast, slow, 0.3, 2.0) > 0.0003
                  && diffRms(fast, knob51, 0.3, 2.0) > 0.0003
                  && diffRms(slow, knob52, 0.3, 2.0) > 0.0003, buf);
        auto groomFast = percNote(0, 1, 0.06f, 0.68f, 0.01f, 0.9f);
        auto groomSlow = percNote(0, 0, 0.06f, 0.68f, 0.01f, 0.9f);
        auto knob53 = percNote(0, 1, 0.06f, 0.68f, 0.9f, 0.9f);
        auto knob54 = percNote(0, 0, 0.06f, 0.68f, 0.01f, 0.01f);
        std::snprintf(buf, sizeof(buf),
                      "earlyFast=%.5f earlySlow=%.5f d53=%.5f d54=%.5f",
                      rms(groomFast, 0.0, 0.2),
                      rms(groomSlow, 0.0, 0.2),
                      diffRms(groomFast, knob53, 0.0, 1.0),
                      diffRms(groomSlow, knob54, 0.0, 1.0));
        audit("perc soft 25 + grooming knobs 53/54 DSP",
              rms(groomFast, 0.0, 0.2) > rms(groomSlow, 0.0, 0.2)
                  && diffRms(groomFast, knob53, 0.0, 1.0) > 0.0003
                  && diffRms(groomSlow, knob54, 0.0, 1.0) > 0.0003,
              buf);
    }
    // Preacher/compress/bright form/click/damping.
    devDiff("preacher 55 DSP", 55, 1, 0.0005);
    {
        setup(p); setDevRaw(p, 9, 8); setDevRaw(p, 11, 8);
        setDevRaw(p, 55, 1);
        auto a = note(p, 1, 60, 1.5);
        setup(p); setDevRaw(p, 9, 8); setDevRaw(p, 11, 8);
        setDevRaw(p, 55, 1); setDevRaw(p, 56, 1);
        auto b = note(p, 1, 60, 1.5);
        setup(p); setDevRaw(p, 9, 8); setDevRaw(p, 11, 8);
        setDevRaw(p, 55, 1); setDevRaw(p, 60, 0.0f);
        auto c = note(p, 1, 60, 1.5);
        std::snprintf(buf, sizeof(buf), "dComp=%.5f dDamp=%.5f",
                      diffRms(a, b, 0.3, 1.5),
                      diffRms(a, c, 0.3, 1.5));
        audit("compression 56 + damping 60 DSP (preacher)",
              diffRms(a, b, 0.3, 1.5) > 0.0003
                  && diffRms(a, c, 0.3, 1.5) > 0.0003, buf);
    }
    devDiff("bright form 57 DSP", 57, 7, 0.0003, 1, 21, 1);
    {
        setup(p); setDevRaw(p, 11, 8); setDevRaw(p, 58, 0.0f);
        auto a = note(p, 1, 60, 1.0);
        setup(p); setDevRaw(p, 11, 8); setDevRaw(p, 58, 1.0f);
        auto b = note(p, 1, 60, 1.0);
        std::snprintf(buf, sizeof(buf), "dClick=%.5f",
                      diffRms(a, b, 0.0, 0.5));
        audit("click 58 DSP", diffRms(a, b, 0.0, 0.5) > 0.0003, buf);
    }
    // Dummies: passthrough, no DSP effect.
    {
        auto a = baseNote();
        setup(p); setDevRaw(p, 9, 8); setDevRaw(p, 11, 8);
        setDevRaw(p, 2, 8); setDevRaw(p, 26, 8);
        setDevRaw(p, 28, 8); setDevRaw(p, 67, 1.0f);
        auto b = note(p, 1, 60, 2.0);
        std::snprintf(buf, sizeof(buf), "dDummy=%.6f",
                      diffRms(a, b, 0.3, 2.0));
        audit("withdrawn dummies 28/67 no DSP",
              diffRms(a, b, 0.3, 2.0) < 0.0001, buf);
    }
    // Polyphony both manuals, sustain, CC123/120, panic.
    {
        setup(p);
        for (int i = 9; i < 18; ++i) setDevRaw(p, i, 8);
        for (int i = 0; i < 9; ++i) setDevRaw(p, i, 8);
        setDevRaw(p, 75, 0.25f);
        auto chord = render(p, 1.5,
            {{0, juce::MidiMessage::noteOn(1, 48, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 67, 0.9f)},
             {0, juce::MidiMessage::noteOn(2, 48, 0.9f)},
             {0, juce::MidiMessage::noteOn(2, 55, 0.9f)},
             {0, juce::MidiMessage::noteOn(2, 24, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "rms=%.5f peak=%.4f",
                      rms(chord, 0.5, 1.5), peak(chord, 0, 1.5));
        audit("polyphony dual manual no clip",
              rms(chord, 0.5, 1.5) > 0.01 && peak(chord, 0, 1.5) < 1.0,
              buf);
        setup(p); setDevRaw(p, 11, 8);
        auto sus = render(p, 1.5,
            {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
             {0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.3 * kSr), juce::MidiMessage::noteOff(1, 60)},
             {(int) (1.0 * kSr),
              juce::MidiMessage::controllerEvent(1, 64, 0)}});
        std::snprintf(buf, sizeof(buf), "susRms=%.5f",
                      rms(sus, 0.6, 0.95));
        audit("sustain pedal holds note", rms(sus, 0.6, 0.95) > 0.003,
              buf);
        setup(p); setDevRaw(p, 11, 8);
        auto cc123 = render(p, 4.0,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.3 * kSr),
              juce::MidiMessage::controllerEvent(1, 123, 0)}});
        std::snprintf(buf, sizeof(buf), "tail=%.5f",
                      rms(cc123, 3.6, 4.0));
        audit("CC123 release + tail ends", rms(cc123, 3.6, 4.0) < 0.001,
              buf);
        setup(p); setDevRaw(p, 11, 8);
        auto cc120 = render(p, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.3 * kSr),
              juce::MidiMessage::controllerEvent(1, 120, 0)}});
        std::snprintf(buf, sizeof(buf), "rms=%.6f",
                      rms(cc120, 0.35, 1.0));
        audit("CC120 sound off silence", rms(cc120, 0.35, 1.0) < 0.0001,
              buf);
        setup(p); setDevRaw(p, 11, 8);
        render(p, 0.5, {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)}});
        p.requestPanic();
        auto pan = render(p, 0.5, {});
        std::snprintf(buf, sizeof(buf), "rms=%.6f",
                      rms(pan, 0.05, 0.5));
        audit("panic silence", rms(pan, 0.05, 0.5) < 0.0001, buf);
    }
    // State persistence of user memory slot.
    {
        setup(p); setDevRaw(p, 11, 5); setDevRaw(p, 75, 0.42f);
        std::vector<float> slots((size_t) BJ_MEMORY_SLOTS
                                 * BJ_MEMORY_ACTIVE);
        std::vector<unsigned char> occ((size_t) BJ_MEMORY_SLOTS);
        bjMemoryExport(slots.data(), occ.data());
        for (int i = 0; i < 77; ++i)
            slots[(size_t) 7 * BJ_MEMORY_ACTIVE + i] = rawDev(p, i);
        occ[7] = 1;
        bjMemoryImport(slots.data(), occ.data());
        juce::MemoryBlock state;
        p.getStateInformation(state);
        HammondB3Processor q;
        q.setPlayConfigDetails(0, 2, kSr, kBlock);
        q.prepareToPlay(kSr, kBlock);
        q.setStateInformation(state.getData(), (int) state.getSize());
        render(q, 0.1, {{0, juce::MidiMessage::programChange(1, 7)}});
        std::snprintf(buf, sizeof(buf), "vol=%.3f d11=%.0f",
                      rawDev(q, 75), rawDev(q, 11));
        audit("memory slot persists in host state",
              std::abs(rawDev(q, 75) - 0.42f) < 0.01f
                  && rawDev(q, 11) == 5.0f, buf);
    }
    // Brighton mouse probes (765x400 geometry from
    // brightonHammondB3.c panels/locations).
    {
        const char* root = argc > 1 ? argv[1] : ".";
        static HammondB3Processor* gproc = nullptr;
        gproc = &p;
        bjSetMidiCallback([](int c, int o, int v) {
            if (gproc) gproc->handleBrightonMsg(c, o, v);
        });
        bjInitSynth();
        void* win = bjCreate(root);
        audit("brighton panel creates", win != nullptr, root);
        if (win)
        {
            bjPump(win);
            int w = 0, h = 0;
            const uint32_t* fb = bjFramebuffer(&w, &h);
            std::FILE* f = std::fopen("hammond-b3-panel.ppm", "wb");
            if (f)
            {
                std::fprintf(f, "P6\n%d %d\n255\n", w, h);
                for (int i = 0; i < w * h; ++i)
                {
                    unsigned char rgb[3] = {
                        (unsigned char) ((fb[i] >> 16) & 0xff),
                        (unsigned char) ((fb[i] >> 8) & 0xff),
                        (unsigned char) (fb[i] & 0xff)};
                    std::fwrite(rgb, 1, 3, f);
                }
                std::fclose(f);
            }
            std::snprintf(buf, sizeof(buf), "%dx%d", w, h);
            audit("panel framebuffer 765x400", w == 765 && h == 400,
                  buf);
            auto setPanel = [&](int dev, float v) {
                int panel = dev < 35 ? 0 : dev < 75 ? 1
                            : dev == 75 ? 2 : 3;
                int idx = dev < 35 ? dev : dev < 75 ? dev - 35 : 0;
                p.syncingToGui = true;
                bjSetDevicePanel(win, panel, idx, v);
                p.syncingToGui = false;
                setDevRaw(p, dev, v);
            };
            auto click = [&](int x, int y) {
                bjMouse(win, 0, x, y, 1);
                bjMouse(win, 1, x, y, 1);
                bjPump(win);
            };
            auto dragV = [&](int x, int y, int dy) {
                bjMouse(win, 0, x, y, 1);
                for (int i = 1; i <= 10; ++i)
                    bjMouse(win, 2, x, y + dy * i / 10, 1);
                bjMouse(win, 1, x, y + dy, 1);
                bjPump(win);
            };
            // Lower drawbar 0 (237,85), upper drawbar 9 (430,85),
            // bass drawbar 26 (190,85): drag.
            setPanel(0, 8); dragV(237, 60, 50);
            std::snprintf(buf, sizeof(buf), "d0=%.2f", rawDev(p, 0));
            audit("mouse lower drawbar", rawDev(p, 0) < 8.0f, buf);
            setPanel(9, 8); dragV(430, 60, 50);
            std::snprintf(buf, sizeof(buf), "d9=%.2f", rawDev(p, 9));
            audit("mouse upper drawbar", rawDev(p, 9) < 8.0f, buf);
            setPanel(26, 8); dragV(190, 60, 50);
            std::snprintf(buf, sizeof(buf), "d26=%.2f", rawDev(p, 26));
            audit("mouse bass drawbar", rawDev(p, 26) < 8.0f, buf);
            // Rockers: leslie (39,108) reverb (72,108)
            // bright (165,108) perc4 (621,108).
            struct Rocker { int dev, x, y; const char* name; };
            const Rocker rockers[] = {
                {18, 39, 108, "mouse leslie rocker"},
                {19, 72, 108, "mouse reverb rocker"},
                {21, 165, 108, "mouse bright rocker"},
                {22, 621, 108, "mouse perc rocker"},
            };
            for (auto& r : rockers)
            {
                setPanel(r.dev, 0);
                click(r.x, r.y);
                std::snprintf(buf, sizeof(buf), "d%d=%.2f @(%d,%d)",
                              r.dev, rawDev(p, r.dev), r.x, r.y);
                audit(r.name, rawDev(p, r.dev) > 0.5f, buf);
            }
            // VibraChorus rotary (117,115): drag.
            setPanel(20, 3); dragV(117, 130, -60);
            if (rawDev(p, 20) == 3.0f)
            {
                bjMouse(win, 0, 117, 115, 1);
                for (int i = 1; i <= 10; ++i)
                    bjMouse(win, 2, 117 + 6 * i, 115 - 4 * i, 1);
                bjMouse(win, 1, 177, 75, 1);
                bjPump(win);
            }
            std::snprintf(buf, sizeof(buf), "d20=%.2f", rawDev(p, 20));
            audit("mouse vibrachorus rotary", rawDev(p, 20) != 3.0f,
                  buf);
            // Volume knob (37,189): drag.
            setPanel(75, 0.1f); dragV(37, 189, -30);
            std::snprintf(buf, sizeof(buf), "d75=%.3f", rawDev(p, 75));
            audit("mouse volume knob", rawDev(p, 75) > 0.15f, buf);
            // Leslie fast/slow switch (38,308).
            setPanel(76, 0); click(38, 308);
            std::snprintf(buf, sizeof(buf), "d76=%.2f", rawDev(p, 76));
            audit("mouse leslie fast/slow switch",
                  rawDev(p, 76) > 0.5f, buf);
            // Panel keyboard upper: key index 36 area.
            // Keyboard panel x54..725 y143..227, K6W=23/1000;
            // white key ~21 (index 36) centre x~54+21.5*23*
            // 671/1000=386, y~210 (below black keys).
            setup(p); setDevRaw(p, 11, 8);
            bjMouse(win, 0, 386, 210, 1); bjPump(win);
            auto keyOn = render(p, 0.8, {});
            bjMouse(win, 1, 386, 210, 1); bjPump(win);
            // Editor momentary handling: re-press toggles off.
            bjMouse(win, 0, 386, 210, 1); bjPump(win);
            bjMouse(win, 1, 386, 210, 1); bjPump(win);
            auto keyOff = render(p, 1.2, {});
            std::snprintf(buf, sizeof(buf), "on=%.5f offTail=%.5f",
                          rms(keyOn, 0.2, 0.8), rms(keyOff, 0.8, 1.2));
            audit("mouse upper keyboard momentary",
                  rms(keyOn, 0.2, 0.8) > 0.001
                      && rms(keyOff, 0.8, 1.2) < rms(keyOn, 0.2, 0.8),
                  buf);
            // Preset key: first upper key loads memory 0
            // (drawbars only, C_COUNT dispatch).
            setPanel(9, 0); setPanel(11, 0);
            click(62, 210);
            std::snprintf(buf, sizeof(buf), "d9=%.0f d11=%.0f",
                          rawDev(p, 9), rawDev(p, 11));
            audit("mouse preset key loads memory 0 drawbars",
                  rawDev(p, 9) == 8.0f && rawDev(p, 11) == 8.0f, buf);
            // View switch (38,290) reveals Opts+Memory.
            click(38, 290); bjPump(win);
            int w2 = 0, h2 = 0;
            const uint32_t* fb2 = bjFramebuffer(&w2, &h2);
            std::FILE* f2 = std::fopen("hammond-b3-options.ppm", "wb");
            if (f2)
            {
                std::fprintf(f2, "P6\n%d %d\n255\n", w2, h2);
                for (int i = 0; i < w2 * h2; ++i)
                {
                    unsigned char rgb[3] = {
                        (unsigned char) ((fb2[i] >> 16) & 0xff),
                        (unsigned char) ((fb2[i] >> 8) & 0xff),
                        (unsigned char) (fb2[i] & 0xff)};
                    std::fwrite(rgb, 1, 3, f2);
                }
                std::fclose(f2);
            }
            setPanel(36, 0); click(93, 171);
            std::snprintf(buf, sizeof(buf), "d36=%.2f", rawDev(p, 36));
            audit("mouse options leslie sync button",
                  rawDev(p, 36) > 0.5f, buf);
            setPanel(39, 0.5f); dragV(192, 175, -50);
            if (std::abs(rawDev(p, 39) - 0.5f) <= 0.01f)
            {
                bjMouse(win, 0, 180, 160, 1);
                for (int i = 1; i <= 10; ++i)
                    bjMouse(win, 2, 180 + 5 * i, 160 - 3 * i, 1);
                bjMouse(win, 1, 230, 130, 1);
                bjPump(win);
            }
            std::snprintf(buf, sizeof(buf), "d39=%.3f", rawDev(p, 39));
            audit("mouse options knob",
                  std::abs(rawDev(p, 39) - 0.5f) > 0.01f, buf);
            // Memory digit 2 then Load: Memory panel
            // x539..745 y143..319; digit2 mem idx2 rel
            // (213,550,100,150) centre x=539+263*206/1000=593,
            // y=143+625*176/1000=253; Load idx12 rel
            // (539,300) centre x=539+589*206/1000=660,
            // y=143+375*176/1000=209.
            setPanel(75, 0.1f);
            click(593, 253);
            click(660, 209);
            std::snprintf(buf, sizeof(buf), "vol=%.3f", rawDev(p, 75));
            audit("mouse memory digit+load slot 2",
                  std::abs(rawDev(p, 75) - 1.0f) < 0.01f, buf);
            click(38, 290); // back to keyboards
        }
    }
    std::printf("AUDIT RESULT %d/%d checks passed\n",
                checks - failures, checks);
    return failures ? 1 : 0;
}
