// hammond_audit_test.cpp - Bristol - Hammond Organ audit.
// Every Brighton panel device: dispatch (real Brighton mouse
// probe) -> APVTS parameter -> measured DSP effect.
// Bristol originals (brightonHammond.c / bristolhammond.c /
// hammond.c / thesermon.c / hammondchorus.c / reverb.c /
// rotary.c / hammond1..2.mem) are ground truth. Run from the
// synth folder so bitmaps/ is found:
//   ./BristolHammondOrganTests [bitmapRoot]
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
static void renderBoth(HammondProcessor& p, double seconds,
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
static std::vector<float> render(HammondProcessor& p, double seconds,
                                 std::vector<Event> events)
{
    std::vector<float> l, r;
    renderBoth(p, seconds, events, l, r);
    return l;
}
static void setDevRaw(HammondProcessor& p, int i, float raw)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(param->convertTo0to1(raw));
}
static float rawDev(HammondProcessor& p, int i)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    return p.apvts.getRawParameterValue(id)->load();
}
static void clearAll(HammondProcessor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    render(p, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 64, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 123, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 1, 64)},
                    {0, juce::MidiMessage::controllerEvent(1, 4, 127)},
                    {0, juce::MidiMessage::pitchWheel(1, 8192)}});
    render(p, 0.1, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
}
// Controlled baseline: Leslie type1 on slow, vibrato off,
// percussion/grooming/reverb/click/bright/overdrive off,
// preacher/compress off, volume 0.5. Drawbar sliders use
// the zero-decode values [0,1,2,3,4,5,6,7,0]: with the
// verbatim cont*8+value / parm/9 decode, all-zero sliders
// decode to a full registration, and bus 7 always keeps
// level >= 1 from slider 8. Caller sets
// the device under test. Knob values that only matter when a
// selector engages them are set mid-range.
static void setup(HammondProcessor& p)
{
    clearAll(p);
    const float base[51] = {
        1,0,0,0, 0.17f,0.0f, 0.98f,0.61f,0.87f, 0.6f,
        0.56f,0.64f,0.92f, 0.73f,0.89f,0.97f,
        0.48f,0.10f, 0.01f,0.0f, 0,0, 0,0.5f,
        0.29f,0.53f,0.78f,
        0,1,2,3,4,5,6,7,0,
        1,0, 0,0,0, 0,0, 0,0, 0,0, 0,0,0,
        0.5f};
    for (int i = 0; i < 51; ++i)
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
static std::vector<float> note(HammondProcessor& p, int n = 60,
                               double seconds = 1.0,
                               float vel = 0.9f)
{
    return render(p, seconds,
                  {{0, juce::MidiMessage::noteOn(1, n, vel)}});
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    HammondProcessor p;
    p.setPlayConfigDetails(0, 2, kSr, kBlock);
    p.prepareToPlay(kSr, kBlock);

    // Startup: defaults are hammond1.mem, note sounds.
    {
        auto x = note(p, 60, 1.5);
        std::snprintf(buf, sizeof(buf),
                      "vol=%.4f drawbars=%.0f/%.0f/%.0f rms=%.5f peak=%.4f",
                      rawDev(p, 50), rawDev(p, 27), rawDev(p, 29),
                      rawDev(p, 35), rms(x, 0.5, 1.5),
                      peak(x, 0.0, 1.5));
        audit("startup hammond1.mem sounds",
              rms(x, 0.5, 1.5) > 0.001 && peak(x, 0, 1.5) < 1.0,
              buf);
    }

    // Bitmap manifest: every symbol resolves in BinaryData
    // (extraction == manifest guard in the editor).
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
    // Factory memories via program change; slot 0 = FRE.
    {
        render(p, 0.1, {{0, juce::MidiMessage::programChange(1, 2)}});
        std::snprintf(buf, sizeof(buf),
                      "vol=%.4f type1=%.0f sel=%.0f",
                      rawDev(p, 50), rawDev(p, 0), rawDev(p, 38));
        audit("program 2 recalls hammond2.mem",
              std::abs(rawDev(p, 50) - 0.36579781770706177f) < 0.001f
                  && rawDev(p, 0) == 1.0f && rawDev(p, 38) == 2.0f,
              buf);
        float v = rawDev(p, 50);
        render(p, 0.1, {{0, juce::MidiMessage::programChange(1, 0)}});
        audit("program 0 is FRE (no change)",
              rawDev(p, 50) == v, "slot0 empty as Bristol");
        render(p, 0.1, {{0, juce::MidiMessage::programChange(1, 1)}});
        audit("program 1 recalls hammond1.mem",
              std::abs(rawDev(p, 50) - 0.0791095495223999f) < 0.001f,
              buf);
        auto x = note(p, 64, 1.0);
        audit("slot1 note sounds after recall",
              rms(x, 0.4, 1.0) > 0.001, buf);
    }
    // Drawbars: each slider alone at 7 (slider 7 uses 4:
    // the verbatim cont*8+value / parm/9 decode maps 7,7 to
    // bus7 level 0, see hammond_voice.h). Measured at the
    // decoded bus frequency (note 60: bus ratios
    // 1/2,3/2,1,2,3,4,5,6,8 x 261.63 Hz).
    {
        const double ratio[9] = {0.5, 1.5, 1, 2, 3, 4, 5, 5, 6};
        setup(p);
        auto base = note(p, 60, 0.8);
        for (int i = 0; i < 9; ++i)
        {
            setup(p);
            setDevRaw(p, 27 + i, i == 7 ? 4.0f : 7.0f);
            auto x = note(p, 60, 0.8);
            double f = 261.63 * ratio[i];
            char name[64];
            std::snprintf(name, sizeof(name),
                          "drawbar slider %d DSP", i);
            std::snprintf(buf, sizeof(buf),
                          "goertzel %.0fHz %.5f -> %.5f rms=%.5f",
                          f, goertzel(base, f, 0.3, 0.8),
                          goertzel(x, f, 0.3, 0.8),
                          rms(x, 0.3, 0.8));
            audit(name,
                  goertzel(x, f, 0.3, 0.8)
                      > 1.8 * goertzel(base, f, 0.3, 0.8)
                  && rms(x, 0.3, 0.8) > 0.0015,
                  buf);
        }
    }
    // Volume + CC4 foot pedal + pitch bend.
    {
        setup(p); setDevRaw(p, 29, 7);
        setDevRaw(p, 50, 0.1f); auto lo = note(p, 60, 0.8);
        setup(p); setDevRaw(p, 29, 7);
        setDevRaw(p, 50, 0.9f); auto hi = note(p, 60, 0.8);
        std::snprintf(buf, sizeof(buf), "lo=%.5f hi=%.5f",
                      rms(lo, 0.3, 0.8), rms(hi, 0.3, 0.8));
        audit("volume DSP", rms(hi, 0.3, 0.8)
                                > 3.0 * rms(lo, 0.3, 0.8), buf);
        setup(p); setDevRaw(p, 29, 7);
        auto cc4 = render(p, 0.8,
            {{0, juce::MidiMessage::controllerEvent(1, 4, 16)},
             {0, juce::MidiMessage::noteOn(1, 60, 0.9f)}});
        audit("CC4 foot pedal gain",
              rms(cc4, 0.3, 0.8) < 0.4 * rms(hi, 0.3, 0.8), buf);
        setup(p); setDevRaw(p, 29, 7); setDevRaw(p, 36, 0);
        auto bend = render(p, 1.0,
            {{0, juce::MidiMessage::pitchWheel(1, 16383)},
             {0, juce::MidiMessage::noteOn(1, 60, 0.9f)}});
        double g261 = goertzel(bend, 261.63, 0.4, 1.0);
        double g293 = goertzel(bend, 293.66, 0.4, 1.0);
        std::snprintf(buf, sizeof(buf), "261=%.5f 293=%.5f",
                      g261, g293);
        audit("pitch bend +2st DSP", g293 > 2.0 * g261, buf);
    }
    // Bright form selector + rocker.
    {
        setup(p); setDevRaw(p, 29, 7);
        auto off = note(p, 60, 0.8);
        setup(p); setDevRaw(p, 29, 7);
        setDevRaw(p, 48, 1); setDevRaw(p, 22, 7);
        auto form7 = note(p, 60, 0.8);
        setup(p); setDevRaw(p, 29, 7);
        setDevRaw(p, 48, 1); setDevRaw(p, 22, 1);
        auto form1 = note(p, 60, 0.8);
        std::snprintf(buf, sizeof(buf), "dOff=%.5f dForm=%.5f",
                      diffRms(off, form7, 0.3, 0.8),
                      diffRms(form1, form7, 0.3, 0.8));
        audit("bright rocker + form DSP",
              diffRms(off, form7, 0.3, 0.8) > 0.002
                  && diffRms(form1, form7, 0.3, 0.8) > 0.001,
              buf);
    }
    // Click rocker + level (early transient).
    {
        setup(p); setDevRaw(p, 29, 7);
        auto off = note(p, 60, 0.5);
        setup(p); setDevRaw(p, 29, 7);
        setDevRaw(p, 47, 1); setDevRaw(p, 23, 1.0f);
        auto on = note(p, 60, 0.5);
        setup(p); setDevRaw(p, 29, 7);
        setDevRaw(p, 47, 1); setDevRaw(p, 23, 0.0f);
        auto zero = note(p, 60, 0.5);
        std::snprintf(buf, sizeof(buf), "dOn=%.5f dLvl=%.5f",
                      diffRms(off, on, 0.0, 0.05),
                      diffRms(zero, on, 0.0, 0.05));
        audit("click rocker + level DSP",
              diffRms(off, on, 0.0, 0.05) > 0.001
                  && diffRms(zero, on, 0.0, 0.05) > 0.001,
              buf);
    }
    // Percussion buses, decay values + selector.
    for (int bus = 0; bus < 2; ++bus)
    {
        int slider = bus == 0 ? 30 : 31;
        int toggle = bus == 0 ? 41 : 42;
        setup(p); setDevRaw(p, slider, 7); setDevRaw(p, 36, 0);
        auto off = note(p, 60, 1.2);
        setup(p); setDevRaw(p, slider, 7); setDevRaw(p, 36, 0);
        setDevRaw(p, toggle, 1);
        auto on = note(p, 60, 1.2);
        char name[64];
        std::snprintf(name, sizeof(name),
                      "percussion bus %d DSP", bus + 3);
        std::snprintf(buf, sizeof(buf),
                      "early=%.5f late=%.5f dOff=%.5f",
                      rms(on, 0.0, 0.2), rms(on, 0.8, 1.2),
                      diffRms(off, on, 0.0, 0.5));
        audit(name, diffRms(off, on, 0.0, 0.5) > 0.001
                        && rms(on, 0.0, 0.2)
                               > 1.5 * rms(on, 0.8, 1.2),
              buf);
    }
    {
        auto percDecay = [&](float d16, float d17, float sel) {
            setup(p); setDevRaw(p, 30, 7); setDevRaw(p, 41, 1);
            setDevRaw(p, 36, 0);
            setDevRaw(p, 16, d16); setDevRaw(p, 17, d17);
            setDevRaw(p, 44, sel);
            return note(p, 60, 1.5);
        };
        auto fast = percDecay(0.0f, 0.9f, 0);
        auto slow = percDecay(0.9f, 0.9f, 0);
        auto selB = percDecay(0.0f, 0.9f, 1);
        std::snprintf(buf, sizeof(buf),
                      "tailFast=%.5f tailSlow=%.5f tailSelB=%.5f",
                      rms(fast, 0.5, 1.5), rms(slow, 0.5, 1.5),
                      rms(selB, 0.5, 1.5));
        audit("percussion decay A/B + selector DSP",
              rms(slow, 0.2, 0.8) > 1.3 * rms(fast, 0.2, 0.8)
                  && rms(selB, 0.2, 0.8)
                         > 1.3 * rms(fast, 0.2, 0.8)
                  && diffRms(fast, slow, 0.2, 0.8) > 0.0005,
              buf);
    }
    // Grooming attack values + selector.
    {
        auto groom = [&](float d18, float d19, float sel) {
            setup(p); setDevRaw(p, 29, 7);
            setDevRaw(p, 18, d18); setDevRaw(p, 19, d19);
            setDevRaw(p, 43, sel);
            return note(p, 60, 1.0);
        };
        auto fastA = groom(0.0f, 0.9f, 1);
        auto slowA = groom(0.9f, 0.9f, 1);
        auto selB = groom(0.0f, 0.9f, 0);
        std::snprintf(buf, sizeof(buf),
                      "earlyFast=%.5f earlySlow=%.5f earlySelB=%.5f",
                      rms(fastA, 0.0, 0.15), rms(slowA, 0.0, 0.15),
                      rms(selB, 0.0, 0.15));
        audit("grooming attack A/B + selector DSP",
              rms(fastA, 0.0, 0.15) > 2.0 * rms(slowA, 0.0, 0.15)
                  && rms(fastA, 0.0, 0.15)
                         > 2.0 * rms(selB, 0.0, 0.15),
              buf);
    }
    // Vibrato/chorus: on, chorus engage, selector, depths.
    {
        auto vib = [&](float sel, float d13, float d14, float d15,
                       float on, float chorus) {
            setup(p); setDevRaw(p, 29, 7); setDevRaw(p, 36, 0);
            setDevRaw(p, 38, sel); setDevRaw(p, 13, d13);
            setDevRaw(p, 14, d14); setDevRaw(p, 15, d15);
            setDevRaw(p, 39, on); setDevRaw(p, 40, chorus);
            return note(p, 60, 1.5);
        };
        auto off = vib(0, 0.73f, 0.89f, 0.97f, 0, 1);
        auto on = vib(0, 0.73f, 0.89f, 0.97f, 1, 1);
        auto sel1 = vib(1, 0.73f, 0.89f, 0.97f, 1, 1);
        auto sel2 = vib(2, 0.73f, 0.89f, 0.97f, 1, 1);
        auto depA = vib(0, 0.0f, 0.89f, 0.97f, 1, 1);
        auto depB = vib(1, 0.73f, 0.0f, 0.97f, 1, 1);
        auto depC = vib(2, 0.73f, 0.89f, 0.0f, 1, 1);
        std::snprintf(buf, sizeof(buf),
                      "dOn=%.5f dSel1=%.5f dSel2=%.5f d13=%.5f d14=%.5f d15=%.5f",
                      diffRms(off, on, 0.5, 1.5),
                      diffRms(on, sel1, 0.5, 1.5),
                      diffRms(on, sel2, 0.5, 1.5),
                      diffRms(on, depA, 0.5, 1.5),
                      diffRms(sel1, depB, 0.5, 1.5),
                      diffRms(sel2, depC, 0.5, 1.5));
        audit("vibrato on/selector/depths DSP",
              diffRms(off, on, 0.5, 1.5) > 0.001
                  && diffRms(on, sel1, 0.5, 1.5) > 0.0005
                  && diffRms(on, sel2, 0.5, 1.5) > 0.0005
                  && diffRms(on, depA, 0.5, 1.5) > 0.0005
                  && diffRms(sel1, depB, 0.5, 1.5) > 0.0005
                  && diffRms(sel2, depC, 0.5, 1.5) > 0.0003,
              buf);
    }
    // Leslie: on/off, types, fast/slow, knobs, crossover.
    {
        auto les = [&](std::vector<std::pair<int, float>> sets,
                       double secs = 2.5) {
            setup(p); setDevRaw(p, 29, 7); setDevRaw(p, 30, 7);
            for (auto& kv : sets) setDevRaw(p, kv.first, kv.second);
            std::vector<float> l, r;
            renderBoth(p, secs,
                       {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)}},
                       l, r);
            return l;
        };
        auto off = les({{36, 0}});
        auto type1 = les({});
        auto type2 = les({{0, 0}, {1, 1}});
        auto type3 = les({{0, 0}, {2, 1}});
        auto fast = les({{37, 1}});
        std::snprintf(buf, sizeof(buf),
                      "dOff=%.5f dT2=%.5f dT3=%.5f dFast=%.5f",
                      diffRms(off, type1, 1.0, 2.5),
                      diffRms(type1, type2, 1.0, 2.5),
                      diffRms(type1, type3, 1.0, 2.5),
                      diffRms(type1, fast, 1.0, 2.5));
        audit("leslie on/types/fast DSP",
              diffRms(off, type1, 1.0, 2.5) > 0.001
                  && diffRms(type1, type2, 1.0, 2.5) > 0.0005
                  && diffRms(type1, type3, 1.0, 2.5) > 0.0005
                  && diffRms(type1, fast, 1.0, 2.5) > 0.001,
              buf);
        auto spdLo = les({{37, 1}, {6, 0.2f}});
        auto depLo = les({{37, 1}, {7, 0.0f}});
        auto phaLo = les({{37, 1}, {8, 0.0f}});
        auto sloSpd = les({{10, 0.1f}});
        auto sloDep = les({{11, 0.0f}});
        auto sloPha = les({{12, 0.0f}});
        auto xover = les({{4, 0.9f}});
        std::snprintf(buf, sizeof(buf),
                      "d6=%.5f d7=%.5f d8=%.5f d10=%.5f d11=%.5f d12=%.5f d4=%.5f",
                      diffRms(fast, spdLo, 1.0, 2.5),
                      diffRms(fast, depLo, 1.0, 2.5),
                      diffRms(fast, phaLo, 1.0, 2.5),
                      diffRms(type1, sloSpd, 1.0, 2.5),
                      diffRms(type1, sloDep, 1.0, 2.5),
                      diffRms(type1, sloPha, 1.0, 2.5),
                      diffRms(type1, xover, 1.0, 2.5));
        audit("leslie speed/depth/phase/crossover DSP",
              diffRms(fast, spdLo, 1.0, 2.5) > 0.0005
                  && diffRms(fast, depLo, 1.0, 2.5) > 0.0005
                  && diffRms(fast, phaLo, 1.0, 2.5) > 0.0005
                  && diffRms(type1, sloSpd, 1.0, 2.5) > 0.0005
                  && diffRms(type1, sloDep, 1.0, 2.5) > 0.0005
                  && diffRms(type1, sloPha, 1.0, 2.5) > 0.0005
                  && diffRms(type1, xover, 1.0, 2.5) > 0.0005,
              buf);
        // Inertia + brake: spin-up after switching to fast.
        auto spin = [&](float inertia, float brake) {
            setup(p); setDevRaw(p, 29, 7); setDevRaw(p, 30, 7);
            setDevRaw(p, 5, inertia); setDevRaw(p, 3, brake);
            auto a = render(p, 1.5,
                {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)}});
            setDevRaw(p, 37, 1);
            auto b = render(p, 3.0, {});
            a.insert(a.end(), b.begin(), b.end());
            return a;
        };
        auto spinLo = spin(0.0f, 0);
        auto spinHi = spin(1.0f, 0);
        // Brake acts on spin-down (nSpeed < Speed branch):
        // start fast, switch to slow with brake on/off.
        auto spinDown = [&](float brake) {
            setup(p); setDevRaw(p, 29, 7); setDevRaw(p, 30, 7);
            setDevRaw(p, 5, 1.0f); setDevRaw(p, 3, brake);
            setDevRaw(p, 37, 1);
            auto a = render(p, 1.5,
                {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)}});
            setDevRaw(p, 37, 0);
            auto b = render(p, 3.0, {});
            a.insert(a.end(), b.begin(), b.end());
            return a;
        };
        auto spinBrake = spinDown(1);
        auto spinNoBrake = spinDown(0);
        std::snprintf(buf, sizeof(buf),
                      "dInertia=%.5f dBrake=%.5f",
                      diffRms(spinLo, spinHi, 2.0, 4.5),
                      diffRms(spinNoBrake, spinBrake, 2.0, 4.5));
        audit("leslie inertia + rotor brake DSP",
              diffRms(spinLo, spinHi, 2.0, 4.5) > 0.0005
                  && diffRms(spinNoBrake, spinBrake, 2.0, 4.5) > 0.0005,
              buf);
        // Modwheel CC1 offsets Leslie speed.
        setup(p); setDevRaw(p, 29, 7); setDevRaw(p, 37, 1);
        auto mw = render(p, 2.5,
            {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
             {0, juce::MidiMessage::noteOn(1, 60, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "dMw=%.5f",
                      diffRms(fast, mw, 1.0, 2.5));
        audit("modwheel CC1 leslie speed DSP",
              diffRms(fast, mw, 1.0, 2.5) > 0.0005, buf);
    }
    // Overdrive rocker + level.
    {
        setup(p); setDevRaw(p, 29, 7); setDevRaw(p, 50, 0.9f);
        auto off = note(p, 60, 1.0);
        setup(p); setDevRaw(p, 29, 7); setDevRaw(p, 50, 0.9f);
        setDevRaw(p, 49, 1); setDevRaw(p, 9, 0.9f);
        auto on = note(p, 60, 1.0);
        setup(p); setDevRaw(p, 29, 7); setDevRaw(p, 50, 0.9f);
        setDevRaw(p, 49, 1); setDevRaw(p, 9, 0.2f);
        auto lo = note(p, 60, 1.0);
        std::snprintf(buf, sizeof(buf), "dOn=%.5f dLvl=%.5f",
                      diffRms(off, on, 0.4, 1.0),
                      diffRms(lo, on, 0.4, 1.0));
        audit("overdrive rocker + level DSP",
              diffRms(off, on, 0.4, 1.0) > 0.001
                  && diffRms(lo, on, 0.4, 1.0) > 0.001,
              buf);
    }
    // Reverb rockers/levels = Leslie feedback.
    {
        auto rev = [&](float r1, float r2, float k1, float k2,
                       float k3) {
            setup(p); setDevRaw(p, 29, 7); setDevRaw(p, 30, 7);
            setDevRaw(p, 45, r1); setDevRaw(p, 46, r2);
            setDevRaw(p, 24, k1); setDevRaw(p, 25, k2);
            setDevRaw(p, 26, k3);
            return note(p, 60, 2.5);
        };
        auto off = rev(0, 0, 0.9f, 0.9f, 0.9f);
        auto lvl1 = rev(1, 0, 0.9f, 0.9f, 0.9f);
        auto lvl1z = rev(1, 0, 0.0f, 0.9f, 0.9f);
        auto lvl2 = rev(0, 1, 0.9f, 0.9f, 0.9f);
        auto lvl2z = rev(0, 1, 0.9f, 0.0f, 0.9f);
        auto lvl3 = rev(1, 1, 0.9f, 0.9f, 0.9f);
        auto lvl3z = rev(1, 1, 0.9f, 0.9f, 0.0f);
        std::snprintf(buf, sizeof(buf),
                      "d1=%.5f dk1=%.5f d2=%.5f dk2=%.5f d3=%.5f dk3=%.5f",
                      diffRms(off, lvl1, 1.0, 2.5),
                      diffRms(lvl1z, lvl1, 1.0, 2.5),
                      diffRms(off, lvl2, 1.0, 2.5),
                      diffRms(lvl2z, lvl2, 1.0, 2.5),
                      diffRms(off, lvl3, 1.0, 2.5),
                      diffRms(lvl3z, lvl3, 1.0, 2.5));
        audit("reverb rockers + levels DSP (leslie feedback)",
              diffRms(off, lvl1, 1.0, 2.5) > 0.0005
                  && diffRms(lvl1z, lvl1, 1.0, 2.5) > 0.0005
                  && diffRms(off, lvl2, 1.0, 2.5) > 0.0005
                  && diffRms(lvl2z, lvl2, 1.0, 2.5) > 0.0005
                  && diffRms(off, lvl3, 1.0, 2.5) > 0.0005
                  && diffRms(lvl3z, lvl3, 1.0, 2.5) > 0.0005,
              buf);
    }
    // Preacher + compress.
    {
        setup(p);
        for (int i = 27; i < 36; ++i) setDevRaw(p, i, 7);
        auto wave = note(p, 60, 1.5);
        setup(p);
        for (int i = 27; i < 36; ++i) setDevRaw(p, i, 7);
        setDevRaw(p, 20, 1);
        auto preach = note(p, 60, 1.5);
        setup(p);
        for (int i = 27; i < 36; ++i) setDevRaw(p, i, 7);
        setDevRaw(p, 20, 1); setDevRaw(p, 21, 1);
        auto comp = note(p, 60, 1.5);
        std::snprintf(buf, sizeof(buf),
                      "preachRms=%.5f dPreach=%.5f dComp=%.5f peak=%.3f",
                      rms(preach, 0.5, 1.5),
                      diffRms(wave, preach, 0.5, 1.5),
                      diffRms(preach, comp, 0.5, 1.5),
                      peak(comp, 0.0, 1.5));
        audit("preacher + compress DSP",
              rms(preach, 0.5, 1.5) > 0.002
                  && diffRms(wave, preach, 0.5, 1.5) > 0.002
                  && diffRms(preach, comp, 0.5, 1.5) > 0.0005,
              buf);
    }
    // Polyphony, sustain, CC123/CC120, panic, full chord peak.
    {
        setup(p);
        for (int i = 27; i < 36; ++i) setDevRaw(p, i, 7);
        setDevRaw(p, 50, 1.0f);
        auto chord = render(p, 1.5,
            {{0, juce::MidiMessage::noteOn(1, 48, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 55, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 64, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 67, 0.9f)}});
        std::snprintf(buf, sizeof(buf), "rms=%.5f peak=%.4f",
                      rms(chord, 0.5, 1.5), peak(chord, 0, 1.5));
        audit("polyphony full drawbars no clip",
              rms(chord, 0.5, 1.5) > 0.01
                  && peak(chord, 0, 1.5) < 1.0,
              buf);
        setup(p); setDevRaw(p, 29, 7);
        auto sus = render(p, 1.5,
            {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
             {0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.3 * kSr),
              juce::MidiMessage::noteOff(1, 60)},
             {(int) (1.0 * kSr),
              juce::MidiMessage::controllerEvent(1, 64, 0)}});
        audit("sustain pedal holds note",
              rms(sus, 0.6, 0.95) > 0.003, buf);
        setup(p); setDevRaw(p, 29, 7);
        auto cc123 = render(p, 4.0,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.3 * kSr),
              juce::MidiMessage::controllerEvent(1, 123, 0)}});
        audit("CC123 release + tail ends",
              rms(cc123, 3.6, 4.0) < 0.001, buf);
        setup(p); setDevRaw(p, 29, 7);
        auto cc120 = render(p, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.3 * kSr),
              juce::MidiMessage::controllerEvent(1, 120, 0)}});
        audit("CC120 sound off silence",
              rms(cc120, 0.35, 1.0) < 0.0001, buf);
        setup(p); setDevRaw(p, 29, 7);
        render(p, 0.5, {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)}});
        p.requestPanic();
        auto pan = render(p, 0.5, {});
        audit("panic silence", rms(pan, 0.05, 0.5) < 0.0001, buf);
    }
    // State persistence of user memory slot.
    {
        setup(p); setDevRaw(p, 29, 5); setDevRaw(p, 50, 0.42f);
        // Save current params into slot 7 via shim export/import
        // path used by panel Save, then round-trip host state.
        std::vector<float> slots((size_t) BJ_MEMORY_SLOTS
                                 * BJ_MEMORY_ACTIVE);
        std::vector<unsigned char> occ((size_t) BJ_MEMORY_SLOTS);
        bjMemoryExport(slots.data(), occ.data());
        for (int i = 0; i < 51; ++i)
            slots[(size_t) 7 * BJ_MEMORY_ACTIVE + i] = rawDev(p, i);
        occ[7] = 1;
        bjMemoryImport(slots.data(), occ.data());
        juce::MemoryBlock state;
        p.getStateInformation(state);
        HammondProcessor q;
        q.setPlayConfigDetails(0, 2, kSr, kBlock);
        q.prepareToPlay(kSr, kBlock);
        q.setStateInformation(state.getData(), (int) state.getSize());
        render(q, 0.1, {{0, juce::MidiMessage::programChange(1, 7)}});
        std::snprintf(buf, sizeof(buf), "vol=%.3f d29=%.0f",
                      rawDev(q, 50), rawDev(q, 29));
        audit("memory slot persists in host state",
              std::abs(rawDev(q, 50) - 0.42f) < 0.01f
                  && rawDev(q, 29) == 5.0f,
              buf);
    }

    // Brighton mouse probes: real panel dispatch -> APVTS.
    // Centres from brightonHammond.c geometry (1000-scale):
    // Harmonics (20,50,460,900), Modulations (500,50,480,600),
    // Volume (900,700,70,250), Memories (500,700,375,250),
    // Options (20,50,460,900) withdrawn until panel switch.
    {
        const char* root = argc > 1 ? argv[1] : ".";
        static HammondProcessor* gproc = nullptr;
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
            std::FILE* f = std::fopen("hammond-panel.ppm", "wb");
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
            audit("panel framebuffer 808x259",
                  w == 808 && h == 259, buf);
            auto setPanel = [&](int dev, float v) {
                int panel = dev < 27 ? 0 : dev < 36 ? 1
                            : dev < 50 ? 2 : 3;
                int idx = dev < 27 ? dev : dev < 36 ? dev - 27
                          : dev < 50 ? dev - 36 : 0;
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
            // Drawbar slider 0 centre (57,119): drag up.
            setPanel(27, 7);
            dragV(57, 200, -120);
            std::snprintf(buf, sizeof(buf), "d27=%.2f", rawDev(p, 27));
            audit("mouse drawbar slider", rawDev(p, 27) < 7.0f, buf);
            // Modulations rockers: leslie (439,39), fast
            // (516,39), vibra (671,39), chorus (748,39),
            // reverb1 (439,86), click (748,86), perc3
            // (439,132), bright (671,132), overdrive (748,132).
            struct Rocker { int dev, x, y; const char* name; };
            const Rocker rockers[] = {
                {36, 439, 39, "mouse leslie rocker"},
                {37, 516, 39, "mouse leslie fast rocker"},
                {39, 671, 39, "mouse vibrato rocker"},
                {40, 748, 39, "mouse chorus rocker"},
                {45, 439, 86, "mouse reverb rocker"},
                {47, 748, 86, "mouse click rocker"},
                {41, 439, 132, "mouse percussion rocker"},
                {48, 671, 132, "mouse bright rocker"},
                {49, 748, 132, "mouse overdrive rocker"},
            };
            for (auto& r : rockers)
            {
                setPanel(r.dev, 0);
                click(r.x, r.y);
                std::snprintf(buf, sizeof(buf), "d%d=%.2f @(%d,%d)",
                              r.dev, rawDev(p, r.dev), r.x, r.y);
                audit(r.name, rawDev(p, r.dev) > 0.5f, buf);
            }
            // Vibrato selector knob (611,51): drag.
            setPanel(38, 0);
            dragV(611, 51, -60);
            std::snprintf(buf, sizeof(buf), "d38=%.2f", rawDev(p, 38));
            audit("mouse vibrato selector knob",
                  rawDev(p, 38) > 0.5f, buf);
            // Volume knob: panel (727,181,56,64), device
            // (0,0,1000,800) centre (755,207).
            setPanel(50, 0.1f);
            dragV(755, 207, -50);
            std::snprintf(buf, sizeof(buf), "d50=%.3f", rawDev(p, 50));
            audit("mouse volume knob", rawDev(p, 50) > 0.15f, buf);
            // Memories: digit 2 (MC7=680,MR1=150 -> centre
            // (404+ (680+17)*303/1000, 181+(150+100)*64/1000)
            // = (615,197)), Load (MC4=340,MR2=550 ->
            // (512,223)). Location was 7 from state test;
            // digit 2 makes 72 (FRE) then digit... use
            // mem-down search instead: (520,550)->(567,223)
            // loads previous occupied slot.
            float beforeVol = rawDev(p, 50);
            click(567, 223); // mem down
            std::snprintf(buf, sizeof(buf),
                          "vol %.3f -> %.3f d29=%.0f",
                          beforeVol, rawDev(p, 50), rawDev(p, 29));
            audit("mouse memory down loads slot",
                  rawDev(p, 50) != beforeVol, buf);
            // Panel switch (MC1-50=50,MR2=550 -> (424,223))
            // reveals Options; probe Leslie type button
            // (OC1=150,OR2=90 size25x60 centre fraction
            // (162,120) -> (76,40)) and a knob (OC4=670,
            // OR1=20 size100 centre (720,70) -> (283,28)).
            click(424, 223);
            bjPump(win);
            {
                int w2 = 0, h2 = 0;
                const uint32_t* fb2 = bjFramebuffer(&w2, &h2);
                std::FILE* f2 = std::fopen("hammond-options.ppm",
                                           "wb");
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
            }
            setPanel(1, 0);
            click(76, 40);
            std::snprintf(buf, sizeof(buf), "d1=%.2f", rawDev(p, 1));
            audit("mouse options leslie type button",
                  rawDev(p, 1) > 0.5f, buf);
            setPanel(6, 0.5f);
            dragV(264, 28, -40);
            if (std::abs(rawDev(p, 6) - 0.5f) <= 0.01f)
                dragV(264, 28, 40);
            std::snprintf(buf, sizeof(buf), "d6=%.3f", rawDev(p, 6));
            audit("mouse options knob",
                  std::abs(rawDev(p, 6) - 0.5f) > 0.01f, buf);
            click(424, 223); // back to Harmonics
        }
    }
    std::printf("AUDIT RESULT %d/%d checks passed\n",
                checks - failures, checks);
    return failures ? 1 : 0;
}
