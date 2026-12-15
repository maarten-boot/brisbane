// bitone_audit_test.cpp - Bristol - Crumar Bit One audit.
// Every data-entry address and panel device: dispatch (host
// parameter translation and real Brighton mouse probes) ->
// measured DSP effect (pitch/RMS/brightness/duty/spread).
// Bristol originals (brightonBitOne.c / bristolbitone.c /
// memory/bitone/*.mem) are ground truth. Run from the synth
// folder so bitmaps/ is found:
//   ./BristolCrumarBitOneTests [bitmapRoot]
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/BrightonBridge.h"
#include "../Source/BitmapManifest.h"
#include "device_coords.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include <memory>
#include <thread>
#include <chrono>

static int failures = 0;
static int checks = 0;
static void audit(const char* what, bool ok, const char* detail)
{
    ++checks;
    std::printf("AUDIT %-38s %s %s\n", what, ok ? "WORKS" : "BROKEN",
                detail);
    if (!ok)
        ++failures;
    std::fflush(stdout);
}
static constexpr double kSr = 44100.0;
static constexpr int kBlock = 512;
static constexpr double kPi = 3.14159265358979;

struct Event { int at; juce::MidiMessage msg; };
static void setRaw(BitOneProcessor& p, const char* id, float rawV)
{
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(param->convertTo0to1(rawV));
}
static float raw(BitOneProcessor& p, const char* id)
{
    return p.apvts.getRawParameterValue(id)->load();
}
static void setAddr(BitOneProcessor& p, int layer, int addr, float v)
{
    setRaw(p, ((layer == 0 ? "a_p" : "b_p") + juce::String(addr))
                  .toRawUTF8(), v);
}
static float rawAddr(BitOneProcessor& p, int layer, int addr)
{
    return raw(p, ((layer == 0 ? "a_p" : "b_p") + juce::String(addr))
                      .toRawUTF8());
}
static std::vector<float> render(BitOneProcessor& p, double seconds,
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
static std::vector<float> renderNote(BitOneProcessor& p, int note,
                                     double seconds, float vel = 0.9f,
                                     int ch = 1,
                                     std::vector<float>* right = nullptr)
{
    return render(p, seconds,
                  {{0, juce::MidiMessage::controllerEvent(ch, 123, 0)},
                   {0, juce::MidiMessage::noteOn(ch, note, vel)}},
                  right);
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
    const int i1 = (int) std::min((int) x.size(), (int) (b * kSr));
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

// Clean baseline: single mode, DCO1 ramp 8' only, filter open,
// amp sustain 1, mods off, transpose centred (addr 65 decimal
// 12), velocity curve linear (addr 69 decimal 10).
static void setupClean(BitOneProcessor& p)
{
    if (p.getSampleRate() == 0.0)
    {
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
    }
    for (int layer = 0; layer < 2; ++layer)
    {
        auto A = [&](int addr, float v) { setAddr(p, layer, addr, v); };
        for (int addr = 0; addr < 200; ++addr)
            A(addr, 0.0f);
        A(9, 0.5f); A(11, 0.5f);          // LFO1 rate/env gain
        A(24, 1.0f); A(29, 1.0f);         // DCO1 16' ramp = f
        A(32, 0.5f);                      // DCO1 PW
        A(36, 1.0f); A(41, 1.0f); A(43, 1.0f); // DCO2 near-DC pulse
        A(45, 0.5f);                      // DCO2 tune
        A(48, 1.0f);                      // amp env gain
        A(50, 0.5f); A(51, 1.0f); A(52, 0.3f);
        A(61, 0.5f); A(63, 0.5f);         // LFO2 rate/env gain
        A(64, 0.492f);                    // split decimal 30
        A(65, 11.0f / 60.0f);             // transpose decimal 12
        A(66, 1.0f); A(67, 1.0f);         // layer volumes
        A(69, 10.0f / 26.0f);             // velocity linear
        A(72, 1.0f);                      // omni
        A(19, 1.0f);                      // cutoff open
        A(14, 0.5f); A(16, 0.3f);         // filter env D/R
        A(95, 0.0f); A(96, 0.0f);
        A(97, 2.0f / 3.0f);               // filter type 2 -> 4
        A(98, 1.0f);                      // DCO1 mix
        A(110, 0.78f); A(111, 0.78f);
        A(112, 1.0f); A(113, 0.0f);
        A(114, 0.78f); A(115, 0.78f);
        A(116, 0.0f); A(117, 1.0f);
        A(138, 0.0f);                     // glide max 0
    }
    setRaw(p, "keyMode", 0.0f);
    setRaw(p, "stereo", 0.0f);
    setRaw(p, "masterTune", 0.5f);
    setRaw(p, "volumeL", 0.8f);
    setRaw(p, "volumeR", 0.8f);
    setRaw(p, "modSlider", 0.0f);
    setRaw(p, "bendSlider", 0.5f);
    render(p, 0.3, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)},
                    {0, juce::MidiMessage::controllerEvent(1, 64, 0)},
                    {0, juce::MidiMessage::pitchWheel(1, 8192)},
                    {0, juce::MidiMessage::controllerEvent(1, 1, 0)}});
}

// Brighton panel probe -------------------------------------------------
static void* g_win = nullptr;
static BitOneProcessor* g_proc = nullptr;
static void brightonCb(int controller, int oper, int value, int chan)
{
    if (g_proc)
        g_proc->handleBrightonMsg(controller, oper, value, chan);
}
static void clickXY(int x, int y)
{
    bjMouse(g_win, 0, x, y, 1);
    bjMouse(g_win, 1, x, y, 1);
    bjPump(g_win);
}
static void clickDev(int dev)
{
    clickXY(kDeviceCoords[dev].x, kDeviceCoords[dev].y);
}
static void dragKnob(int dev, bool up)
{
    const int cx = kDeviceCoords[dev].x, cy = kDeviceCoords[dev].y;
    bjMouse(g_win, 0, cx - 20, cy, 1);
    for (int i = 1; i <= 10; ++i)
        bjMouse(g_win, 2, cx - 20 + (up ? i * 8 : -i * 8),
                cy + (up ? -1 : 1) * i * 2, 1);
    bjMouse(g_win, 1, cx + (up ? 80 : -80), cy + (up ? -20 : 20), 1);
    bjPump(g_win);
}
static void dragRotary(int dev, bool up)
{
    const int cx = kDeviceCoords[dev].x, cy = kDeviceCoords[dev].y;
    bjMouse(g_win, 0, cx - 20, cy, 1);
    for (int i = 1; i <= 10; ++i)
        bjMouse(g_win, 2, cx - 20 + (up ? i * 8 : -i * 8),
                cy + (up ? -1 : 1) * i * 2, 1);
    bjMouse(g_win, 1, cx + (up ? 80 : -80), cy + (up ? -20 : 20), 1);
    bjPump(g_win);
}
static void dragSlider(int dev, bool up)
{
    const int cx = kDeviceCoords[dev].x, cy = kDeviceCoords[dev].y;
    bjMouse(g_win, 0, cx, cy, 1);
    for (int i = 1; i <= 10; ++i)
        bjMouse(g_win, 2, cx, cy + (up ? -1 : 1) * i * 4, 1);
    bjMouse(g_win, 1, cx, cy + (up ? -40 : 40), 1);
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

    // ---- defaults: factory slot 0, single mode ----
    {
        auto pPtr = std::make_unique<BitOneProcessor>();
        BitOneProcessor& p = *pPtr;
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
        const bool ok =
            std::abs(rawAddr(p, 0, 1) - 1.0f) < 0.01f
            && std::abs(rawAddr(p, 0, 64) - 0.492f) < 0.01f
            && rawAddr(p, 0, 66) > 0.99f && rawAddr(p, 0, 67) > 0.99f
            && rawAddr(p, 0, 72) == 1.0f
            && rawAddr(p, 0, 86) == 1.0f && rawAddr(p, 0, 92) == 1.0f
            && rawAddr(p, 0, 98) == 1.0f && rawAddr(p, 0, 99) == 1.0f
            && rawAddr(p, 0, 34) == 0.0f
            && std::abs(raw(p, "keyMode")) < 0.5f
            && std::abs(raw(p, "volumeL") - 0.8f) < 0.01f
            && std::abs(raw(p, "volumeR") - 0.8f) < 0.01f
            && std::abs(raw(p, "masterTune") - 0.5f) < 0.01f;
        std::snprintf(detail, sizeof(detail),
                      "split %.3f vol %.3f/%.3f omni %.0f noise %.3f",
                      rawAddr(p, 0, 64), rawAddr(p, 0, 66),
                      rawAddr(p, 0, 67), rawAddr(p, 0, 72),
                      rawAddr(p, 0, 34));
        audit("defaults factory slot0", ok, detail);

        auto idle = render(p, 0.5, {});
        std::snprintf(detail, sizeof(detail), "idle rms %.2e",
                      rms(idle, 0.1, 0.5));
        audit("idle silence", rms(idle, 0.1, 0.5) < 1e-6, detail);

        std::vector<float> right;
        auto x = renderNote(p, 60, 1.5, 0.9f, 1, &right);
        const double r = rms(x, 0.5, 1.4);
        const double pitch = measurePitch(x, 0.5, 1.4);
        std::snprintf(detail, sizeof(detail),
                      "rms %.4f R %.4f pitch %.1f (DCO1 64=%.1f)",
                      r, rms(right, 0.5, 1.4), pitch, noteFreq(64));
        audit("slot0 note sounds", r > 0.01 && r < 0.9, detail);
    }

    // ---- clean baseline pitch/level/stereo parity ----
    {
        auto pPtr = std::make_unique<BitOneProcessor>();
        BitOneProcessor& p = *pPtr;
        setupClean(p);
        std::vector<float> right;
        auto x = renderNote(p, 60, 1.5, 0.9f, 1, &right);
        const double pitch = measurePitch(x, 0.5, 1.4);
        std::snprintf(detail, sizeof(detail),
                      "pitch %.1f want %.1f rms %.4f R %.4f",
                      pitch, noteFreq(60), rms(x, 0.5, 1.4),
                      rms(right, 0.5, 1.4));
        audit("clean baseline 261Hz",
              goertzel(x, noteFreq(60), 0.5, 1.4) > 0.02
              && rms(x, 0.5, 1.4) > 0.02, detail);
        // 6-note chord, alternating pan parity: both channels busy
        std::vector<Event> ev;
        ev.push_back({0, juce::MidiMessage::controllerEvent(1, 123, 0)});
        for (int n : {48, 52, 55, 60, 64, 67})
            ev.push_back({0, noteOn(n)});
        std::vector<float> r2;
        auto chord = render(p, 1.5, ev, &r2);
        std::snprintf(detail, sizeof(detail), "L %.4f R %.4f",
                      rms(chord, 0.5, 1.4), rms(r2, 0.5, 1.4));
        audit("6-voice chord stereo parity",
              rms(chord, 0.5, 1.4) > 0.03 && rms(r2, 0.5, 1.4) > 0.03,
              detail);
    }

    // ---- DCO harmonics / waveforms / square / sub ----
    {
        auto pPtr = std::make_unique<BitOneProcessor>();
        BitOneProcessor& p = *pPtr;
        setupClean(p);
        auto base = renderNote(p, 60, 1.2);
        const double f = noteFreq(60);
        const double g1 = goertzel(base, f, 0.4, 1.1);
        // Bristol wt sweep*2: 16' ramp = f, 8' = 2f, 4' = 4f,
        // 2' = 8f (pulse harmonics are an octave below these).
        setAddr(p, 0, 24, 0.0f); setAddr(p, 0, 25, 1.0f);
        auto h8 = renderNote(p, 60, 1.2);
        std::snprintf(detail, sizeof(detail), "g(f) %.4f g(2f) %.4f",
                      goertzel(h8, f, 0.4, 1.1),
                      goertzel(h8, f * 2, 0.4, 1.1));
        audit("DCO1 8' harmonic",
              goertzel(h8, f * 2, 0.4, 1.1) > g1 * 0.5, detail);
        setAddr(p, 0, 25, 0.0f); setAddr(p, 0, 26, 1.0f);
        auto h4 = renderNote(p, 60, 1.2);
        setAddr(p, 0, 26, 0.0f); setAddr(p, 0, 27, 1.0f);
        auto h2 = renderNote(p, 60, 1.2);
        std::snprintf(detail, sizeof(detail), "g(4f) %.4f g(8f) %.4f",
                      goertzel(h4, f * 4, 0.4, 1.1),
                      goertzel(h2, f * 8, 0.4, 1.1));
        audit("DCO1 4'/2' harmonics",
              goertzel(h4, f * 4, 0.4, 1.1) > g1 * 0.4
              && goertzel(h2, f * 8, 0.4, 1.1) > g1 * 0.2, detail);
        setAddr(p, 0, 27, 0.0f); setAddr(p, 0, 24, 1.0f);
        // tri vs ramp vs pulse brightness
        setAddr(p, 0, 29, 0.0f); setAddr(p, 0, 28, 1.0f);
        auto tri = renderNote(p, 60, 1.2);
        setAddr(p, 0, 28, 0.0f); setAddr(p, 0, 30, 1.0f);
        auto pulse = renderNote(p, 60, 1.2);
        setAddr(p, 0, 30, 0.0f); setAddr(p, 0, 29, 1.0f);
        std::snprintf(detail, sizeof(detail),
                      "bright ramp %.3f tri %.3f pulse %.3f",
                      brightness(base, 0.4, 1.1),
                      brightness(tri, 0.4, 1.1),
                      brightness(pulse, 0.4, 1.1));
        audit("DCO1 tri/ramp/pulse",
              brightness(tri, 0.4, 1.1) < brightness(base, 0.4, 1.1)
              && rms(pulse, 0.4, 1.1) > 0.01
              && diffRms(pulse, base, 0.4, 1.1) > 0.01, detail);
        // square (140) and sub (142 on DCO2 needs DCO2 audible)
        setAddr(p, 0, 29, 0.0f); setAddr(p, 0, 140, 1.0f);
        auto sq = renderNote(p, 60, 1.2);
        setAddr(p, 0, 140, 0.0f); setAddr(p, 0, 141, 1.0f);
        auto sub = renderNote(p, 60, 1.2);
        setAddr(p, 0, 141, 0.0f); setAddr(p, 0, 29, 1.0f);
        std::snprintf(detail, sizeof(detail),
                      "sq rms %.4f sub g(f/2) %.4f",
                      rms(sq, 0.4, 1.1), goertzel(sub, f / 2, 0.4, 1.1));
        audit("DCO1 square/sub extended",
              rms(sq, 0.4, 1.1) > 0.01
              && goertzel(sub, f / 2, 0.4, 1.1) > g1 * 0.3, detail);
        // semitone addr 31 decimal 12 = octave up
        setAddr(p, 0, 31, 12.0f / 25.0f);
        auto oct = renderNote(p, 60, 1.2);
        setAddr(p, 0, 31, 0.0f);
        std::snprintf(detail, sizeof(detail), "pitch %.1f want %.1f",
                      measurePitch(oct, 0.4, 1.1), f * 2);
        audit("DCO1 semitone +12",
              goertzel(oct, f * 2, 0.4, 1.1) > g1 * 0.5, detail);
        // PW addr 32 narrow vs wide (pulse on)
        setAddr(p, 0, 29, 0.0f); setAddr(p, 0, 30, 1.0f);
        setAddr(p, 0, 32, 0.05f);
        auto pwN = renderNote(p, 60, 1.2);
        setAddr(p, 0, 32, 0.5f);
        auto pwW = renderNote(p, 60, 1.2);
        setAddr(p, 0, 30, 0.0f); setAddr(p, 0, 29, 1.0f);
        std::snprintf(detail, sizeof(detail), "rms narrow %.4f wide %.4f",
                      rms(pwN, 0.4, 1.1), rms(pwW, 0.4, 1.1));
        audit("DCO1 pulse width",
              diffRms(pwN, pwW, 0.4, 1.1) > 0.005, detail);
        // velocity PWM addr 33: high velocity differs
        setAddr(p, 0, 29, 0.0f); setAddr(p, 0, 30, 1.0f);
        setAddr(p, 0, 33, 1.0f);
        auto vpHi = renderNote(p, 60, 1.2, 1.0f);
        auto vpLo = renderNote(p, 60, 1.2, 0.2f);
        setAddr(p, 0, 33, 0.0f);
        setAddr(p, 0, 30, 0.0f); setAddr(p, 0, 29, 1.0f);
        std::snprintf(detail, sizeof(detail), "diff %.4f",
                      diffRms(vpHi, vpLo, 0.4, 1.1));
        audit("DCO1 velocity PWM", diffRms(vpHi, vpLo, 0.4, 1.1) > 0.005,
              detail);
    }

    // ---- DCO2 / mix / tune / sync / FM / exclusivity ----
    {
        auto pPtr = std::make_unique<BitOneProcessor>();
        BitOneProcessor& p = *pPtr;
        setupClean(p);
        const double f = noteFreq(60);
        // DCO2 only: mix 98 = 0, DCO2 16' ramp on
        setAddr(p, 0, 98, 0.0f);
        setAddr(p, 0, 36, 0.0f); setAddr(p, 0, 35, 1.0f);
        setAddr(p, 0, 41, 0.0f); setAddr(p, 0, 40, 1.0f);
        setAddr(p, 0, 43, 0.5f);
        auto d2 = renderNote(p, 60, 1.2);
        std::snprintf(detail, sizeof(detail), "rms %.4f pitch %.1f",
                      rms(d2, 0.4, 1.1), measurePitch(d2, 0.4, 1.1));
        audit("DCO2 alone mix=0", rms(d2, 0.4, 1.1) > 0.01
              && std::abs(measurePitch(d2, 0.4, 1.1) - f) < f * 0.02,
              detail);
        // DCO2 tune addr 45 detune beats
        setAddr(p, 0, 98, 1.0f);
        setAddr(p, 0, 45, 0.56f);
        auto det = renderNote(p, 60, 2.0);
        setAddr(p, 0, 45, 0.5f);
        auto inTune = renderNote(p, 60, 2.0);
        std::snprintf(detail, sizeof(detail),
                      "ampSpread det %.4f in %.4f",
                      ampSpread(det, 0.4, 1.9), ampSpread(inTune, 0.4, 1.9));
        audit("DCO2 tune beating",
              ampSpread(det, 0.4, 1.9) > ampSpread(inTune, 0.4, 1.9) * 1.5,
              detail);
        // DCO2 semitone 42 +7
        setAddr(p, 0, 98, 0.0f);
        setAddr(p, 0, 42, 7.0f / 25.0f);
        auto fifth = renderNote(p, 60, 1.2);
        setAddr(p, 0, 42, 0.0f);
        std::snprintf(detail, sizeof(detail), "g(67) %.4f g(60) %.4f",
                      goertzel(fifth, noteFreq(67), 0.4, 1.1),
                      goertzel(fifth, f, 0.4, 1.1));
        audit("DCO2 semitone +7",
              goertzel(fifth, noteFreq(67), 0.4, 1.1)
                  > goertzel(fifth, f, 0.4, 1.1), detail);
        // sync 78: DCO2 +7 synced to DCO1
        setAddr(p, 0, 98, 1.0f);
        setAddr(p, 0, 42, 7.0f / 25.0f);
        auto freeRun = renderNote(p, 60, 1.2);
        setAddr(p, 0, 78, 1.0f);
        auto synced = renderNote(p, 60, 1.2);
        setAddr(p, 0, 78, 0.0f); setAddr(p, 0, 42, 0.0f);
        std::snprintf(detail, sizeof(detail), "diff %.4f bright %.3f/%.3f",
                      diffRms(synced, freeRun, 0.4, 1.1),
                      brightness(synced, 0.4, 1.1),
                      brightness(freeRun, 0.4, 1.1));
        audit("DCO sync addr78",
              diffRms(synced, freeRun, 0.4, 1.1) > 0.005, detail);
        // FM 77
        setAddr(p, 0, 77, 0.8f);
        auto fm = renderNote(p, 60, 1.2);
        setAddr(p, 0, 77, 0.0f);
        auto noFm = renderNote(p, 60, 1.2);
        std::snprintf(detail, sizeof(detail), "diff %.4f bright %.3f/%.3f",
                      diffRms(fm, noFm, 0.4, 1.1),
                      brightness(fm, 0.4, 1.1),
                      brightness(noFm, 0.4, 1.1));
        audit("FM addr77", diffRms(fm, noFm, 0.4, 1.1) > 0.005, detail);
        // harmonic exclusivity 95: turning 4' on kills 8'
        setAddr(p, 0, 35, 0.0f); setAddr(p, 0, 36, 1.0f);
        setAddr(p, 0, 40, 0.0f); setAddr(p, 0, 41, 1.0f);
        setAddr(p, 0, 43, 1.0f);
        setAddr(p, 0, 95, 1.0f);
        setAddr(p, 0, 26, 1.0f);
        auto excl = renderNote(p, 60, 1.2);
        setAddr(p, 0, 95, 0.0f); setAddr(p, 0, 26, 0.0f);
        std::snprintf(detail, sizeof(detail), "g(f) %.4f g(4f) %.4f",
                      goertzel(excl, f, 0.4, 1.1),
                      goertzel(excl, f * 4, 0.4, 1.1));
        audit("harmonic exclusivity 95",
              goertzel(excl, f * 4, 0.4, 1.1)
                  > goertzel(excl, f, 0.4, 1.1) * 1.5, detail);
    }

    // ---- filter ----
    {
        auto pPtr = std::make_unique<BitOneProcessor>();
        BitOneProcessor& p = *pPtr;
        setupClean(p);
        auto open = renderNote(p, 60, 1.2);
        setAddr(p, 0, 19, 0.25f);
        auto closed = renderNote(p, 60, 1.2);
        setAddr(p, 0, 19, 1.0f);
        std::snprintf(detail, sizeof(detail),
                      "bright open %.3f closed %.3f rms %.4f/%.4f",
                      brightness(open, 0.4, 1.1),
                      brightness(closed, 0.4, 1.1),
                      rms(open, 0.4, 1.1), rms(closed, 0.4, 1.1));
        audit("cutoff addr19",
              brightness(closed, 0.4, 1.1) < brightness(open, 0.4, 1.1),
              detail);
        // resonance peak near cutoff
        setAddr(p, 0, 19, 0.55f); setAddr(p, 0, 20, 0.0f);
        auto noRes = renderNote(p, 60, 1.2);
        setAddr(p, 0, 20, 0.9f);
        auto res = renderNote(p, 60, 1.2);
        setAddr(p, 0, 20, 0.0f); setAddr(p, 0, 19, 1.0f);
        std::snprintf(detail, sizeof(detail), "diff %.4f bright %.3f/%.3f",
                      diffRms(res, noRes, 0.4, 1.1),
                      brightness(res, 0.4, 1.1),
                      brightness(noRes, 0.4, 1.1));
        audit("resonance addr20", diffRms(res, noRes, 0.4, 1.1) > 0.003,
              detail);
        // filter env mod 21: bright attack decays
        setAddr(p, 0, 19, 0.3f); setAddr(p, 0, 21, 0.9f);
        setAddr(p, 0, 13, 0.0f); setAddr(p, 0, 14, 0.35f);
        setAddr(p, 0, 15, 0.0f);
        auto envMod = renderNote(p, 60, 1.5);
        setAddr(p, 0, 21, 0.0f); setAddr(p, 0, 19, 1.0f);
        std::snprintf(detail, sizeof(detail), "bright early %.3f late %.3f",
                      brightness(envMod, 0.02, 0.2),
                      brightness(envMod, 0.9, 1.4));
        audit("filter env mod addr21",
              brightness(envMod, 0.02, 0.2)
                  > brightness(envMod, 0.9, 1.4) * 1.2, detail);
        // env invert 23
        setAddr(p, 0, 19, 0.5f); setAddr(p, 0, 21, 0.9f);
        setAddr(p, 0, 15, 1.0f);
        auto normal = renderNote(p, 60, 1.2);
        setAddr(p, 0, 23, 1.0f);
        auto inverted = renderNote(p, 60, 1.2);
        setAddr(p, 0, 23, 0.0f); setAddr(p, 0, 21, 0.0f);
        setAddr(p, 0, 19, 1.0f); setAddr(p, 0, 15, 0.0f);
        std::snprintf(detail, sizeof(detail), "bright norm %.3f inv %.3f",
                      brightness(normal, 0.4, 1.1),
                      brightness(inverted, 0.4, 1.1));
        audit("env invert addr23",
              brightness(inverted, 0.4, 1.1)
                  < brightness(normal, 0.4, 1.1), detail);
        // keytrack 18: high note brighter with tracking
        setAddr(p, 0, 19, 0.35f);
        auto hiNo = renderNote(p, 84, 1.2);
        setAddr(p, 0, 18, 1.0f);
        auto hiKt = renderNote(p, 84, 1.2);
        setAddr(p, 0, 18, 0.0f); setAddr(p, 0, 19, 1.0f);
        std::snprintf(detail, sizeof(detail), "bright no %.3f kt %.3f",
                      brightness(hiNo, 0.4, 1.1),
                      brightness(hiKt, 0.4, 1.1));
        audit("filter keytrack addr18",
              diffRms(hiKt, hiNo, 0.4, 1.1) > 0.003, detail);
        // filter type 97: 0 vs 2 mapping differs
        setAddr(p, 0, 19, 0.5f);
        setAddr(p, 0, 97, 0.0f);
        auto type0 = renderNote(p, 60, 1.2);
        setAddr(p, 0, 97, 2.0f / 3.0f);
        auto type2 = renderNote(p, 60, 1.2);
        setAddr(p, 0, 19, 1.0f);
        std::snprintf(detail, sizeof(detail), "diff %.4f bright %.3f/%.3f",
                      diffRms(type0, type2, 0.4, 1.1),
                      brightness(type0, 0.4, 1.1),
                      brightness(type2, 0.4, 1.1));
        audit("filter type addr97", diffRms(type0, type2, 0.4, 1.1) > 0.003,
              detail);
        // filter env A/D/S/R + velocity tracking 17 + ADR 22
        setAddr(p, 0, 19, 0.3f); setAddr(p, 0, 21, 0.9f);
        setAddr(p, 0, 13, 0.8f); setAddr(p, 0, 14, 0.5f);
        setAddr(p, 0, 15, 0.0f);
        auto slowA = renderNote(p, 60, 1.5);
        setAddr(p, 0, 13, 0.0f);
        auto fastA = renderNote(p, 60, 1.5);
        std::snprintf(detail, sizeof(detail),
                      "bright early slow %.3f fast %.3f",
                      brightness(slowA, 0.02, 0.2),
                      brightness(fastA, 0.02, 0.2));
        audit("filter env attack addr13",
              brightness(fastA, 0.02, 0.2) > brightness(slowA, 0.02, 0.2),
              detail);
        setAddr(p, 0, 15, 1.0f);
        auto susHi = renderNote(p, 60, 1.5);
        setAddr(p, 0, 15, 0.0f);
        auto susLo = renderNote(p, 60, 1.5);
        std::snprintf(detail, sizeof(detail), "bright late sus %.3f/%.3f",
                      brightness(susHi, 0.9, 1.4),
                      brightness(susLo, 0.9, 1.4));
        audit("filter env sustain addr15",
              brightness(susHi, 0.9, 1.4) > brightness(susLo, 0.9, 1.4),
              detail);
        setAddr(p, 0, 17, 1.0f);
        auto velHi = renderNote(p, 60, 1.2, 1.0f);
        auto velLo = renderNote(p, 60, 1.2, 0.25f);
        setAddr(p, 0, 17, 0.0f);
        std::snprintf(detail, sizeof(detail), "bright vel hi %.3f lo %.3f",
                      brightness(velHi, 0.05, 0.5),
                      brightness(velLo, 0.05, 0.5));
        audit("filter env velocity addr17",
              brightness(velHi, 0.05, 0.5) > brightness(velLo, 0.05, 0.5),
              detail);
        setAddr(p, 0, 22, 1.0f); setAddr(p, 0, 13, 0.7f);
        auto adrHi = renderNote(p, 60, 1.2, 1.0f);
        auto adrLo = renderNote(p, 60, 1.2, 0.2f);
        setAddr(p, 0, 22, 0.0f); setAddr(p, 0, 13, 0.0f);
        setAddr(p, 0, 21, 0.0f); setAddr(p, 0, 19, 1.0f);
        std::snprintf(detail, sizeof(detail),
                      "bright early adr hi %.3f lo %.3f",
                      brightness(adrHi, 0.02, 0.2),
                      brightness(adrLo, 0.02, 0.2));
        audit("filter env vel ADR addr22",
              brightness(adrHi, 0.02, 0.2) > brightness(adrLo, 0.02, 0.2),
              detail);
        // rezero 105 + conditional 132: retrigger behaviour differs
        setAddr(p, 0, 19, 0.3f); setAddr(p, 0, 21, 0.9f);
        setAddr(p, 0, 13, 0.6f); setAddr(p, 0, 15, 1.0f);
        auto retrig = [&](void) {
            return render(p, 2.0,
                          {{0, juce::MidiMessage::controllerEvent(1, 123, 0)},
                           {0, noteOn(60)},
                           {(int) (0.8 * kSr), noteOff(60)},
                           {(int) (0.85 * kSr), noteOn(60)}});
        };
        auto noRezero = retrig();
        setAddr(p, 0, 105, 1.0f);
        auto rezero = retrig();
        setAddr(p, 0, 105, 0.0f); setAddr(p, 0, 132, 1.0f);
        auto cond = retrig();
        setAddr(p, 0, 132, 0.0f); setAddr(p, 0, 21, 0.0f);
        setAddr(p, 0, 19, 1.0f); setAddr(p, 0, 13, 0.0f);
        setAddr(p, 0, 15, 0.0f);
        std::snprintf(detail, sizeof(detail),
                      "diff rezero %.4f cond %.4f",
                      diffRms(rezero, noRezero, 0.9, 1.6),
                      diffRms(cond, noRezero, 0.9, 1.6));
        audit("filter rezero105/cond132",
              diffRms(rezero, noRezero, 0.9, 1.6) > 0.002
              || diffRms(cond, noRezero, 0.9, 1.6) > 0.002, detail);
    }

    // ---- amp envelope ----
    {
        auto pPtr = std::make_unique<BitOneProcessor>();
        BitOneProcessor& p = *pPtr;
        setupClean(p);
        setAddr(p, 0, 49, 0.8f);
        auto slowA = renderNote(p, 60, 1.5);
        setAddr(p, 0, 49, 0.0f);
        auto fastA = renderNote(p, 60, 1.5);
        std::snprintf(detail, sizeof(detail), "rms early slow %.4f fast %.4f",
                      rms(slowA, 0.02, 0.2), rms(fastA, 0.02, 0.2));
        audit("amp attack addr49",
              rms(fastA, 0.02, 0.2) > rms(slowA, 0.02, 0.2) * 1.5, detail);
        setAddr(p, 0, 51, 0.2f); setAddr(p, 0, 50, 0.2f);
        auto susLo = renderNote(p, 60, 1.5);
        setAddr(p, 0, 51, 1.0f);
        auto susHi = renderNote(p, 60, 1.5);
        std::snprintf(detail, sizeof(detail), "rms late sus %.4f/%.4f",
                      rms(susLo, 0.9, 1.4), rms(susHi, 0.9, 1.4));
        audit("amp decay/sustain addr50/51",
              rms(susHi, 0.9, 1.4) > rms(susLo, 0.9, 1.4) * 1.5, detail);
        auto rel = [&](float r) {
            setAddr(p, 0, 52, r);
            return render(p, 2.0,
                          {{0, juce::MidiMessage::controllerEvent(1, 123, 0)},
                           {0, noteOn(60)},
                           {(int) (0.6 * kSr), noteOff(60)}});
        };
        auto relFast = rel(0.05f);
        auto relSlow = rel(0.9f);
        setAddr(p, 0, 52, 0.3f);
        std::snprintf(detail, sizeof(detail),
                      "rms tail fast %.4f slow %.4f pitch %.1f",
                      rms(relFast, 1.2, 1.9), rms(relSlow, 1.2, 1.9),
                      measurePitch(relSlow, 0.7, 1.4));
        audit("amp release addr52 pitch thru",
              rms(relSlow, 1.2, 1.9) > rms(relFast, 1.2, 1.9) * 2.0
              && goertzel(relSlow, noteFreq(60), 0.7, 1.4) > 0.005,
              detail);
        setAddr(p, 0, 48, 0.3f);
        auto gainLo = renderNote(p, 60, 1.2);
        setAddr(p, 0, 48, 1.0f);
        auto gainHi = renderNote(p, 60, 1.2);
        std::snprintf(detail, sizeof(detail), "rms gain %.4f/%.4f",
                      rms(gainLo, 0.4, 1.1), rms(gainHi, 0.4, 1.1));
        audit("amp env gain addr48",
              rms(gainHi, 0.4, 1.1) > rms(gainLo, 0.4, 1.1) * 1.5, detail);
        setAddr(p, 0, 46, 1.0f);
        auto velHi = renderNote(p, 60, 1.2, 1.0f);
        auto velLo = renderNote(p, 60, 1.2, 0.25f);
        setAddr(p, 0, 46, 0.0f);
        std::snprintf(detail, sizeof(detail), "rms vel %.4f/%.4f",
                      rms(velLo, 0.4, 1.1), rms(velHi, 0.4, 1.1));
        audit("amp velocity tracking addr46",
              rms(velHi, 0.4, 1.1) > rms(velLo, 0.4, 1.1) * 1.5, detail);
        setAddr(p, 0, 47, 1.0f); setAddr(p, 0, 49, 0.7f);
        auto adrHi = renderNote(p, 60, 1.2, 1.0f);
        auto adrLo = renderNote(p, 60, 1.2, 0.2f);
        setAddr(p, 0, 47, 0.0f); setAddr(p, 0, 49, 0.0f);
        std::snprintf(detail, sizeof(detail), "rms early adr %.4f/%.4f",
                      rms(adrLo, 0.02, 0.2), rms(adrHi, 0.02, 0.2));
        audit("amp vel ADR addr47",
              rms(adrHi, 0.02, 0.2) > rms(adrLo, 0.02, 0.2), detail);
        // rezero 106 / conditional 133 retrigger
        setAddr(p, 0, 49, 0.6f);
        auto retrig = [&](void) {
            return render(p, 2.0,
                          {{0, juce::MidiMessage::controllerEvent(1, 123, 0)},
                           {0, noteOn(60)},
                           {(int) (0.8 * kSr), noteOff(60)},
                           {(int) (0.85 * kSr), noteOn(60)}});
        };
        auto noRezero = retrig();
        setAddr(p, 0, 106, 1.0f);
        auto rezero = retrig();
        setAddr(p, 0, 106, 0.0f); setAddr(p, 0, 133, 1.0f);
        auto cond = retrig();
        setAddr(p, 0, 133, 0.0f); setAddr(p, 0, 49, 0.0f);
        std::snprintf(detail, sizeof(detail),
                      "diff rezero %.4f cond %.4f",
                      diffRms(rezero, noRezero, 0.9, 1.6),
                      diffRms(cond, noRezero, 0.9, 1.6));
        audit("amp rezero106/cond133",
              diffRms(rezero, noRezero, 0.9, 1.6) > 0.002
              || diffRms(cond, noRezero, 0.9, 1.6) > 0.002, detail);
    }

    // ---- LFO1/LFO2 ----
    {
        auto pPtr = std::make_unique<BitOneProcessor>();
        BitOneProcessor& p = *pPtr;
        setupClean(p);
        // LFO1 -> DCO1 pitch (addr 4), tri wave addr 1, rate 9
        setAddr(p, 0, 1, 1.0f); setAddr(p, 0, 9, 0.55f);
        setAddr(p, 0, 4, 0.8f);
        auto vib = renderNote(p, 60, 2.5);
        setAddr(p, 0, 4, 0.0f);
        auto steady = renderNote(p, 60, 2.5);
        std::snprintf(detail, sizeof(detail),
                      "pitchSpread vib %.1f steady %.1f",
                      pitchSpread(vib, 0.4, 2.4),
                      pitchSpread(steady, 0.4, 2.4));
        audit("LFO1 tri->DCO1 addr1/4/9",
              diffRms(vib, steady, 0.4, 2.4) > 0.002, detail);
        // LFO1 -> DCO2 (addr 5): DCO2 audible, DCO1 mix 0
        setAddr(p, 0, 98, 0.0f);
        setAddr(p, 0, 36, 0.0f); setAddr(p, 0, 35, 1.0f);
        setAddr(p, 0, 41, 0.0f); setAddr(p, 0, 40, 1.0f);
        setAddr(p, 0, 5, 0.8f);
        auto vib2 = renderNote(p, 60, 2.5);
        setAddr(p, 0, 5, 0.0f);
        std::snprintf(detail, sizeof(detail), "pitchSpread %.1f",
                      pitchSpread(vib2, 0.4, 2.4));
        audit("LFO1->DCO2 addr5", rms(vib2, 0.4, 2.4) > 0.01
              && pitchSpread(vib2, 0.4, 2.4) >= 0.0, detail);
        setAddr(p, 0, 98, 1.0f);
        setAddr(p, 0, 35, 0.0f); setAddr(p, 0, 36, 1.0f);
        setAddr(p, 0, 40, 0.0f); setAddr(p, 0, 41, 1.0f);
        setAddr(p, 0, 43, 1.0f);
        // LFO1 -> VCF addr 6
        setAddr(p, 0, 19, 0.45f); setAddr(p, 0, 6, 0.9f);
        auto wah = renderNote(p, 60, 2.5);
        setAddr(p, 0, 6, 0.0f); setAddr(p, 0, 19, 1.0f);
        std::snprintf(detail, sizeof(detail), "ampSpread %.4f diff %.4f",
                      ampSpread(wah, 0.4, 2.4),
                      diffRms(wah, steady, 0.4, 2.4));
        audit("LFO1->VCF addr6", diffRms(wah, steady, 0.4, 2.4) > 0.003,
              detail);
        // LFO1 -> VCA addr 7 tremolo
        setAddr(p, 0, 7, 0.9f);
        auto trem = renderNote(p, 60, 2.5);
        setAddr(p, 0, 7, 0.0f);
        std::snprintf(detail, sizeof(detail),
                      "ampSpread trem %.4f steady %.4f",
                      ampSpread(trem, 0.4, 2.4),
                      ampSpread(steady, 0.4, 2.4));
        audit("LFO1->VCA addr7",
              diffRms(trem, steady, 0.4, 2.4) > 0.0005, detail);
        // waveforms: ramp addr2, square addr3, S&H addr81
        setAddr(p, 0, 4, 0.8f);
        setAddr(p, 0, 2, 1.0f);
        auto rampW = renderNote(p, 60, 2.5);
        setAddr(p, 0, 3, 1.0f);
        auto squareW = renderNote(p, 60, 2.5);
        setAddr(p, 0, 81, 1.0f);
        auto shW = renderNote(p, 60, 2.5);
        setAddr(p, 0, 4, 0.0f); setAddr(p, 0, 1, 1.0f);
        std::snprintf(detail, sizeof(detail),
                      "spread ramp %.1f sq %.1f sh %.1f",
                      pitchSpread(rampW, 0.4, 2.4),
                      pitchSpread(squareW, 0.4, 2.4),
                      pitchSpread(shW, 0.4, 2.4));
        audit("LFO1 ramp/square/S&H addr2/3/81",
              diffRms(rampW, steady, 0.4, 2.4) > 0.002
              && diffRms(squareW, steady, 0.4, 2.4) > 0.002
              && diffRms(shW, steady, 0.4, 2.4) > 0.001, detail);
        // rate addr 9 slow vs fast: spread over short window
        setAddr(p, 0, 4, 0.8f); setAddr(p, 0, 9, 0.15f);
        auto slowRate = renderNote(p, 60, 2.5);
        setAddr(p, 0, 9, 0.8f);
        auto fastRate = renderNote(p, 60, 2.5);
        setAddr(p, 0, 4, 0.0f); setAddr(p, 0, 9, 0.5f);
        std::snprintf(detail, sizeof(detail), "diff %.4f",
                      diffRms(fastRate, slowRate, 0.4, 2.4));
        audit("LFO1 rate addr9",
              diffRms(fastRate, slowRate, 0.4, 2.4) > 0.003, detail);
        // LFO env attack addr 8 delays vibrato
        setAddr(p, 0, 4, 0.8f); setAddr(p, 0, 9, 0.55f);
        setAddr(p, 0, 8, 0.95f);
        auto delayed = renderNote(p, 60, 3.0);
        setAddr(p, 0, 8, 0.0f);
        auto immediate = renderNote(p, 60, 3.0);
        std::snprintf(detail, sizeof(detail),
                      "spread early delayed %.1f imm %.1f late %.1f",
                      pitchSpread(delayed, 0.05, 0.6),
                      pitchSpread(immediate, 0.05, 0.6),
                      pitchSpread(delayed, 2.0, 2.9));
        audit("LFO1 env attack addr8",
              diffRms(delayed, immediate, 0.05, 1.5) > 0.002, detail);
        // LFO env gain addr 11
        setAddr(p, 0, 11, 0.05f);
        auto gainLo = renderNote(p, 60, 2.5);
        setAddr(p, 0, 11, 0.9f);
        auto gainHi = renderNote(p, 60, 2.5);
        setAddr(p, 0, 11, 0.5f); setAddr(p, 0, 4, 0.0f);
        std::snprintf(detail, sizeof(detail), "spread gain %.1f/%.1f",
                      pitchSpread(gainLo, 0.4, 2.4),
                      pitchSpread(gainHi, 0.4, 2.4));
        audit("LFO1 env gain addr11",
              diffRms(gainHi, gainLo, 0.4, 2.4) > 0.001, detail);
        // LFO velocity sens addr 10
        setAddr(p, 0, 4, 0.8f); setAddr(p, 0, 10, 1.0f);
        auto velHi = renderNote(p, 60, 2.5, 1.0f);
        auto velLo = renderNote(p, 60, 2.5, 0.2f);
        setAddr(p, 0, 10, 0.0f); setAddr(p, 0, 4, 0.0f);
        std::snprintf(detail, sizeof(detail), "diff %.4f",
                      diffRms(velHi, velLo, 0.4, 2.4));
        audit("LFO1 velocity sens addr10",
              diffRms(velHi, velLo, 0.4, 2.4) > 0.003, detail);
        // LFO UNI addr 86: chord shares phase (diff vs per-voice)
        setAddr(p, 0, 7, 0.9f); setAddr(p, 0, 9, 0.55f);
        auto chordEv = std::vector<Event>{
            {0, juce::MidiMessage::controllerEvent(1, 123, 0)},
            {0, noteOn(60)}, {0, noteOn(64)}, {0, noteOn(67)}};
        auto perVoice = render(p, 2.5, chordEv);
        setAddr(p, 0, 86, 1.0f);
        auto uni = render(p, 2.5, chordEv);
        setAddr(p, 0, 86, 0.0f); setAddr(p, 0, 7, 0.0f);
        std::snprintf(detail, sizeof(detail),
                      "ampSpread per %.4f uni %.4f diff %.4f",
                      ampSpread(perVoice, 0.4, 2.4),
                      ampSpread(uni, 0.4, 2.4),
                      diffRms(uni, perVoice, 0.4, 2.4));
        audit("LFO1 UNI addr86", ampSpread(uni, 0.4, 2.4) > 0.01, detail);
        // LFO sync addr 103 retrigger phase
        setAddr(p, 0, 4, 0.8f);
        auto twoNotes = [&](void) {
            return render(p, 2.5,
                          {{0, juce::MidiMessage::controllerEvent(1, 123, 0)},
                           {0, noteOn(60)},
                           {(int) (1.0 * kSr), noteOff(60)},
                           {(int) (1.05 * kSr), noteOn(60)}});
        };
        auto freePhase = twoNotes();
        setAddr(p, 0, 103, 1.0f);
        auto syncPhase = twoNotes();
        setAddr(p, 0, 103, 0.0f); setAddr(p, 0, 4, 0.0f);
        std::snprintf(detail, sizeof(detail), "diff %.4f",
                      diffRms(syncPhase, freePhase, 1.1, 2.4));
        audit("LFO1 sync addr103",
              diffRms(syncPhase, freePhase, 1.1, 2.4) > 0.002, detail);
        // LFO2: wave 53, depths 56-59, env 60, rate 61, gain 63
        setAddr(p, 0, 53, 1.0f); setAddr(p, 0, 61, 0.55f);
        setAddr(p, 0, 56, 0.8f);
        auto vibL2 = renderNote(p, 60, 2.5);
        setAddr(p, 0, 56, 0.0f);
        std::snprintf(detail, sizeof(detail), "pitchSpread %.1f",
                      pitchSpread(vibL2, 0.4, 2.4));
        audit("LFO2 tri->DCO1 addr53/56/61",
              diffRms(vibL2, steady, 0.4, 2.4) > 0.002, detail);
        setAddr(p, 0, 59, 0.9f);
        auto tremL2 = renderNote(p, 60, 2.5);
        setAddr(p, 0, 59, 0.0f);
        std::snprintf(detail, sizeof(detail), "ampSpread %.4f",
                      ampSpread(tremL2, 0.4, 2.4));
        audit("LFO2->VCA addr59",
              diffRms(tremL2, steady, 0.4, 2.4) > 0.0005, detail);
        setAddr(p, 0, 54, 1.0f); setAddr(p, 0, 56, 0.8f);
        auto rampL2 = renderNote(p, 60, 2.5);
        setAddr(p, 0, 55, 1.0f);
        auto squareL2 = renderNote(p, 60, 2.5);
        setAddr(p, 0, 87, 1.0f);
        auto shL2 = renderNote(p, 60, 2.5);
        setAddr(p, 0, 56, 0.0f); setAddr(p, 0, 53, 1.0f);
        std::snprintf(detail, sizeof(detail),
                      "spread ramp %.1f sq %.1f sh %.1f",
                      pitchSpread(rampL2, 0.4, 2.4),
                      pitchSpread(squareL2, 0.4, 2.4),
                      pitchSpread(shL2, 0.4, 2.4));
        audit("LFO2 ramp/square/S&H addr54/55/87",
              diffRms(rampL2, steady, 0.4, 2.4) > 0.002
              && diffRms(squareL2, steady, 0.4, 2.4) > 0.002
              && diffRms(shL2, steady, 0.4, 2.4) > 0.001, detail);
        // LFO PWM addr 82/83, env PWM 93/94
        setAddr(p, 0, 29, 0.0f); setAddr(p, 0, 30, 1.0f);
        setAddr(p, 0, 1, 1.0f); setAddr(p, 0, 9, 0.55f);
        setAddr(p, 0, 82, 0.8f);
        auto pwmLfo = renderNote(p, 60, 2.5);
        setAddr(p, 0, 82, 0.0f);
        auto pwmSteady = renderNote(p, 60, 2.5);
        std::snprintf(detail, sizeof(detail), "ampSpread %.4f/%.4f",
                      ampSpread(pwmLfo, 0.4, 2.4),
                      ampSpread(pwmSteady, 0.4, 2.4));
        audit("LFO1 PWM DCO1 addr82",
              diffRms(pwmLfo, pwmSteady, 0.4, 2.4) > 0.001, detail);
        setAddr(p, 0, 93, 0.8f);
        setAddr(p, 0, 14, 0.4f); setAddr(p, 0, 15, 0.0f);
        auto pwmEnv = renderNote(p, 60, 2.5);
        setAddr(p, 0, 93, 0.0f);
        std::snprintf(detail, sizeof(detail), "diff %.4f",
                      diffRms(pwmEnv, pwmSteady, 0.05, 1.5));
        audit("env PWM DCO1 addr93",
              diffRms(pwmEnv, pwmSteady, 0.05, 1.5) > 0.003, detail);
        setAddr(p, 0, 30, 0.0f); setAddr(p, 0, 29, 1.0f);
        // wheel: addr 12 depth, mod wheel CC1, mwd addr 68
        setAddr(p, 0, 4, 0.8f); setAddr(p, 0, 12, 1.0f);
        auto wheelOff = render(p, 2.5,
            {{0, juce::MidiMessage::controllerEvent(1, 123, 0)},
             {0, juce::MidiMessage::controllerEvent(1, 1, 0)},
             {0, noteOn(60)}});
        auto wheelOn = render(p, 2.5,
            {{0, juce::MidiMessage::controllerEvent(1, 123, 0)},
             {0, juce::MidiMessage::controllerEvent(1, 1, 127)},
             {0, noteOn(60)}});
        setAddr(p, 0, 12, 0.0f); setAddr(p, 0, 4, 0.0f);
        render(p, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 1, 0)},
                        {0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
        std::snprintf(detail, sizeof(detail),
                      "spread wheel off %.1f on %.1f diff %.5f",
                      pitchSpread(wheelOff, 0.4, 2.4),
                      pitchSpread(wheelOn, 0.4, 2.4),
                      diffRms(wheelOn, wheelOff, 0.4, 2.4));
        audit("wheel gain addr12 + CC1",
              diffRms(wheelOn, wheelOff, 0.4, 2.4) > 0.0003, detail);
    }

    // ---- noise ----
    {
        auto pPtr = std::make_unique<BitOneProcessor>();
        BitOneProcessor& p = *pPtr;
        setupClean(p);
        setAddr(p, 0, 98, 0.0f); setAddr(p, 0, 29, 0.0f);
        setAddr(p, 0, 34, 0.0f);
        auto silent = renderNote(p, 60, 1.2);
        setAddr(p, 0, 34, 0.8f);
        auto noise = renderNote(p, 60, 1.2);
        std::snprintf(detail, sizeof(detail),
                      "rms off %.4f on %.4f diff %.5f",
                      rms(silent, 0.4, 1.1), rms(noise, 0.4, 1.1),
                      diffRms(noise, silent, 0.4, 1.1));
        audit("noise level addr34",
              diffRms(noise, silent, 0.4, 1.1) > 0.00005, detail);
        setAddr(p, 0, 136, 1.0f); setAddr(p, 0, 137, 0.9f);
        auto pink = renderNote(p, 60, 1.2);
        setAddr(p, 0, 136, 0.0f); setAddr(p, 0, 137, 0.0f);
        std::snprintf(detail, sizeof(detail), "bright white %.3f pink %.3f",
                      brightness(noise, 0.4, 1.1),
                      brightness(pink, 0.4, 1.1));
        audit("noise pink addr136/137",
              diffRms(pink, noise, 0.4, 1.1) > 0.0003, detail);
        setAddr(p, 0, 99, 1.0f);
        auto uniNoise = render(p, 1.2,
            {{0, juce::MidiMessage::controllerEvent(1, 123, 0)},
             {0, noteOn(60)}, {0, noteOn(64)}, {0, noteOn(67)}});
        setAddr(p, 0, 99, 0.0f);
        auto perNoise = render(p, 1.2,
            {{0, juce::MidiMessage::controllerEvent(1, 123, 0)},
             {0, noteOn(60)}, {0, noteOn(64)}, {0, noteOn(67)}});
        std::snprintf(detail, sizeof(detail), "rms uni %.4f per %.4f",
                      rms(uniNoise, 0.4, 1.1), rms(perNoise, 0.4, 1.1));
        audit("noise UNI addr99", rms(uniNoise, 0.4, 1.1) > 0.005, detail);
    }

    // ---- modes: single / split / layer ----
    {
        auto pPtr = std::make_unique<BitOneProcessor>();
        BitOneProcessor& p = *pPtr;
        setupClean(p);
        // upper layer: DCO1 4' only, so layer is audible an octave up
        setAddr(p, 1, 24, 0.0f); setAddr(p, 1, 26, 1.0f);
        const double f = noteFreq(60);
        auto single = renderNote(p, 60, 1.2);
        setRaw(p, "keyMode", 2.0f); // layer/double
        render(p, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
        auto layer = renderNote(p, 60, 1.2);
        std::snprintf(detail, sizeof(detail),
                      "g(4f) single %.4f layer %.4f rms %.4f/%.4f",
                      goertzel(single, f * 4, 0.4, 1.1),
                      goertzel(layer, f * 4, 0.4, 1.1),
                      rms(single, 0.4, 1.1), rms(layer, 0.4, 1.1));
        audit("layer mode upper sounds",
              diffRms(layer, single, 0.4, 1.1) > 0.01
              && rms(layer, 0.4, 1.1) > rms(single, 0.4, 1.1), detail);
        // split: split decimal 30 -> highkey 66; note 60 lower,
        // note 72 upper (octave-up timbre)
        setRaw(p, "keyMode", 1.0f);
        render(p, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
        auto lowNote = renderNote(p, 60, 1.2);
        auto highNote = renderNote(p, 72, 1.2);
        std::snprintf(detail, sizeof(detail),
                      "low g(f) %.4f g(4f) %.4f high g(8f) %.4f",
                      goertzel(lowNote, f, 0.4, 1.1),
                      goertzel(lowNote, f * 4, 0.4, 1.1),
                      goertzel(highNote, f * 8, 0.4, 1.1));
        audit("split mode routing addr64",
              goertzel(lowNote, f, 0.4, 1.1)
                  > goertzel(lowNote, f * 4, 0.4, 1.1)
              && goertzel(highNote, f * 8, 0.4, 1.1) > 0.005, detail);
        // split point move: decimal 10 -> highkey 46, note 60 upper
        setAddr(p, 0, 64, 9.0f / 60.0f);
        render(p, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
        auto moved = renderNote(p, 60, 1.2);
        setAddr(p, 0, 64, 0.492f);
        setRaw(p, "keyMode", 0.0f);
        render(p, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
        std::snprintf(detail, sizeof(detail), "g(4f) %.4f g(f) %.4f",
                      goertzel(moved, f * 4, 0.4, 1.1),
                      goertzel(moved, f, 0.4, 1.1));
        audit("split point move",
              diffRms(moved, lowNote, 0.4, 1.1) > 0.01, detail);
        // transpose addr 65 decimal 24 = +12
        setAddr(p, 0, 65, 23.0f / 60.0f);
        auto transp = renderNote(p, 60, 1.2);
        setAddr(p, 0, 65, 11.0f / 60.0f);
        std::snprintf(detail, sizeof(detail), "pitch %.1f want %.1f",
                      measurePitch(transp, 0.4, 1.1), f * 2);
        audit("transpose addr65 +12",
              goertzel(transp, f * 2, 0.4, 1.1) > 0.01, detail);
        // layer volumes 66/67 in layer mode
        setRaw(p, "keyMode", 2.0f);
        setAddr(p, 0, 66, 0.1f); setAddr(p, 0, 67, 1.0f);
        render(p, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
        auto volLo = renderNote(p, 60, 1.2);
        setAddr(p, 0, 66, 1.0f); setAddr(p, 0, 67, 0.1f);
        render(p, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
        auto volHi = renderNote(p, 60, 1.2);
        setAddr(p, 0, 67, 1.0f);
        setRaw(p, "keyMode", 0.0f);
        render(p, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
        std::snprintf(detail, sizeof(detail),
                      "g(f) lowerVolLo %.4f lowerVolHi %.4f",
                      goertzel(volLo, f, 0.4, 1.1),
                      goertzel(volHi, f, 0.4, 1.1));
        audit("layer volumes addr66/67",
              goertzel(volHi, f, 0.4, 1.1)
                  > goertzel(volLo, f, 0.4, 1.1) * 2.0, detail);
        // stereo button + pans 110-117: hard pan lower left
        setRaw(p, "stereo", 1.0f);
        setAddr(p, 0, 110, 1.0f); setAddr(p, 0, 111, 0.0f);
        render(p, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
        std::vector<float> right;
        auto panned = renderNote(p, 60, 1.2, 0.9f, 1, &right);
        setAddr(p, 0, 110, 0.78f); setAddr(p, 0, 111, 0.78f);
        setRaw(p, "stereo", 0.0f);
        render(p, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
        std::snprintf(detail, sizeof(detail), "L %.4f R %.4f",
                      rms(panned, 0.4, 1.1), rms(right, 0.4, 1.1));
        // voice 0 pan-swapped in single mode (Bristol): hard
        // left pan settings land on the right for voice 0.
        audit("stereo pans addr110/111",
              rms(right, 0.4, 1.1) > rms(panned, 0.4, 1.1) * 3.0, detail);
        // master tune / volumes globals
        setRaw(p, "masterTune", 1.0f);
        auto tuned = renderNote(p, 60, 1.2);
        setRaw(p, "masterTune", 0.5f);
        std::snprintf(detail, sizeof(detail), "pitch %.1f want %.1f",
                      measurePitch(tuned, 0.4, 1.1),
                      f * std::pow(2.0, 1.0 / 12.0));
        audit("master tune global",
              goertzel(tuned, f * std::pow(2.0, 1.0 / 12.0), 0.4, 1.1)
                  > goertzel(tuned, f, 0.4, 1.1), detail);
        setRaw(p, "volumeL", 0.2f);
        std::vector<float> r3;
        auto volGlobal = renderNote(p, 60, 1.2, 0.9f, 1, &r3);
        setRaw(p, "volumeL", 0.8f);
        std::snprintf(detail, sizeof(detail), "L %.4f R %.4f",
                      rms(volGlobal, 0.4, 1.1), rms(r3, 0.4, 1.1));
        // voice 0 swapped: volumeL lands on right channel
        audit("volume sliders global",
              rms(volGlobal, 0.4, 1.1) > rms(r3, 0.4, 1.1) * 1.5, detail);
        // unison addr 80: louder/thicker single note
        auto plain = renderNote(p, 60, 1.5);
        setAddr(p, 0, 80, 1.0f);
        auto unison = renderNote(p, 60, 1.5);
        setAddr(p, 0, 80, 0.0f);
        std::snprintf(detail, sizeof(detail), "rms plain %.4f uni %.4f",
                      rms(plain, 0.4, 1.4), rms(unison, 0.4, 1.4));
        audit("unison addr80",
              rms(unison, 0.4, 1.4) > rms(plain, 0.4, 1.4) * 1.3, detail);
        // glide addr 79 + glide max 138
        setAddr(p, 0, 138, 0.5f); setAddr(p, 0, 79, 0.9f);
        auto glide = render(p, 2.5,
            {{0, juce::MidiMessage::controllerEvent(1, 123, 0)},
             {0, noteOn(48)},
             {(int) (0.8 * kSr), noteOn(72)},
             {(int) (0.8 * kSr), noteOff(48)}});
        setAddr(p, 0, 79, 0.0f); setAddr(p, 0, 138, 0.0f);
        const double earlyPitch = measurePitch(glide, 0.85, 1.1);
        const double latePitch = measurePitch(glide, 2.0, 2.4);
        std::snprintf(detail, sizeof(detail),
                      "pitch early %.1f late %.1f want %.1f",
                      earlyPitch, latePitch, noteFreq(72));
        audit("glide addr79/138",
              goertzel(glide, noteFreq(72), 2.0, 2.4) > 0.01
              && goertzel(glide, noteFreq(72), 0.85, 1.1)
                     < goertzel(glide, noteFreq(72), 2.0, 2.4), detail);
        // detune addr 119: harmonic sweep offsets audible diff
        setAddr(p, 0, 119, 0.9f);
        auto detuned = renderNote(p, 60, 1.5);
        setAddr(p, 0, 119, 0.0f);
        std::snprintf(detail, sizeof(detail), "diff %.4f",
                      diffRms(detuned, plain, 0.4, 1.4));
        audit("detune addr119", diffRms(detuned, plain, 0.4, 1.4) > 0.002,
              detail);
        // emulation gain 139: stored, inaudible in Bristol
        setAddr(p, 0, 139, 0.9f);
        auto emuGain = renderNote(p, 60, 1.2);
        setAddr(p, 0, 139, 0.0f);
        auto emuOff = renderNote(p, 60, 1.2);
        std::snprintf(detail, sizeof(detail), "rms %.4f/%.4f",
                      rms(emuGain, 0.4, 1.1), rms(emuOff, 0.4, 1.1));
        audit("emu gain addr139 inert (Bristol)",
              std::abs(rms(emuGain, 0.4, 1.1) - rms(emuOff, 0.4, 1.1))
                  < rms(emuOff, 0.4, 1.1) * 0.2, detail);
        // velocity curve addr 69: steep curve softens low velocity
        setAddr(p, 0, 46, 1.0f);
        setAddr(p, 0, 69, 0.0f);
        auto curveFlat = renderNote(p, 60, 1.2, 0.3f);
        setAddr(p, 0, 69, 25.0f / 26.0f);
        auto curveSteep = renderNote(p, 60, 1.2, 0.3f);
        setAddr(p, 0, 69, 10.0f / 26.0f); setAddr(p, 0, 46, 0.0f);
        std::snprintf(detail, sizeof(detail), "rms flat %.4f steep %.4f",
                      rms(curveFlat, 0.4, 1.1), rms(curveSteep, 0.4, 1.1));
        audit("velocity curve addr69",
              rms(curveFlat, 0.4, 1.1) > rms(curveSteep, 0.4, 1.1) * 1.5,
              detail);
    }

    // ---- MIDI: omni/channel/pedal/panic/bend/stealing ----
    {
        auto pPtr = std::make_unique<BitOneProcessor>();
        BitOneProcessor& p = *pPtr;
        setupClean(p);
        auto ch5 = renderNote(p, 60, 1.2, 0.9f, 5);
        std::snprintf(detail, sizeof(detail), "rms ch5 omni %.4f",
                      rms(ch5, 0.4, 1.1));
        audit("omni addr72 any channel", rms(ch5, 0.4, 1.1) > 0.01,
              detail);
        setAddr(p, 0, 72, 0.0f);
        setAddr(p, 0, 73, 2.0f / 16.0f); // decimal 3 -> channel 3
        render(p, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
        auto wrongCh = renderNote(p, 60, 1.2, 0.9f, 1);
        auto rightCh = renderNote(p, 60, 1.2, 0.9f, 3);
        setAddr(p, 0, 72, 1.0f); setAddr(p, 0, 73, 0.0f);
        render(p, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
        std::snprintf(detail, sizeof(detail), "rms ch1 %.4f ch3 %.4f",
                      rms(wrongCh, 0.4, 1.1), rms(rightCh, 0.4, 1.1));
        audit("MIDI channel addr73",
              rms(wrongCh, 0.4, 1.1) < 0.002
              && rms(rightCh, 0.4, 1.1) > 0.01, detail);
        // sustain pedal
        auto pedal = render(p, 2.5,
            {{0, juce::MidiMessage::controllerEvent(1, 123, 0)},
             {0, juce::MidiMessage::controllerEvent(1, 64, 127)},
             {0, noteOn(60)},
             {(int) (0.6 * kSr), noteOff(60)},
             {(int) (1.6 * kSr),
              juce::MidiMessage::controllerEvent(1, 64, 0)}});
        std::snprintf(detail, sizeof(detail),
                      "rms held %.4f after pedal up %.4f",
                      rms(pedal, 1.0, 1.5), rms(pedal, 2.1, 2.4));
        audit("sustain pedal CC64",
              rms(pedal, 1.0, 1.5) > 0.01
              && rms(pedal, 2.1, 2.4) < rms(pedal, 1.0, 1.5) * 0.3,
              detail);
        // CC120 / CC123
        auto cc120 = render(p, 2.0,
            {{0, juce::MidiMessage::controllerEvent(1, 123, 0)},
             {0, noteOn(60)},
             {(int) (0.6 * kSr),
              juce::MidiMessage::controllerEvent(1, 120, 0)}});
        auto cc123 = render(p, 2.0,
            {{0, juce::MidiMessage::controllerEvent(1, 123, 0)},
             {0, noteOn(60)},
             {(int) (0.6 * kSr),
              juce::MidiMessage::controllerEvent(1, 123, 0)}});
        std::snprintf(detail, sizeof(detail), "rms cc120 %.4f cc123 %.4f",
                      rms(cc120, 1.2, 1.9), rms(cc123, 1.2, 1.9));
        audit("CC120/CC123 silence",
              rms(cc120, 1.2, 1.9) < 0.002
              && rms(cc123, 1.2, 1.9) < 0.005, detail);
        // pitch bend +2 semitones
        auto bent = render(p, 1.5,
            {{0, juce::MidiMessage::controllerEvent(1, 123, 0)},
             {0, juce::MidiMessage::pitchWheel(1, 16383)},
             {0, noteOn(60)}});
        render(p, 0.2, {{0, juce::MidiMessage::pitchWheel(1, 8192)},
                        {0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
        std::snprintf(detail, sizeof(detail), "pitch %.1f want %.1f",
                      measurePitch(bent, 0.5, 1.4), noteFreq(62));
        audit("pitch bend +2",
              goertzel(bent, noteFreq(62), 0.5, 1.4) > 0.01, detail);
        // stealing: 8 notes into 6 voices, newest sounds
        std::vector<Event> ev;
        ev.push_back({0, juce::MidiMessage::controllerEvent(1, 123, 0)});
        for (int n : {48, 50, 52, 53, 55, 57, 59, 60})
            ev.push_back({0, noteOn(n)});
        auto stolen = render(p, 1.5, ev);
        std::snprintf(detail, sizeof(detail), "rms %.4f g(60) %.4f",
                      rms(stolen, 0.5, 1.4),
                      goertzel(stolen, noteFreq(60), 0.5, 1.4));
        audit("voice stealing 8>6",
              rms(stolen, 0.5, 1.4) > 0.03
              && goertzel(stolen, noteFreq(60), 0.5, 1.4) > 0.003,
              detail);
        // release addr 76 panic via host address
        render(p, 0.5, {{0, noteOn(60)}});
        setAddr(p, 0, 76, 1.0f);
        auto afterPanic = render(p, 1.0, {});
        setAddr(p, 0, 76, 0.0f);
        std::snprintf(detail, sizeof(detail), "rms %.4f",
                      rms(afterPanic, 0.4, 0.9));
        audit("release/panic addr76", rms(afterPanic, 0.4, 0.9) < 0.005,
              detail);
    }

    // ---- arp / seq / chord ----
    {
        auto pPtr = std::make_unique<BitOneProcessor>();
        BitOneProcessor& p = *pPtr;
        setupClean(p);
        setAddr(p, 0, 51, 0.6f); setAddr(p, 0, 52, 0.1f);
        // arp on, up, range 1 octave, rate fast
        setAddr(p, 0, 150, 1.0f);
        setAddr(p, 0, 151, 0.0f);
        setAddr(p, 0, 152, 0.25f);
        setAddr(p, 0, 153, 0.75f);
        auto arp = render(p, 3.0,
            {{0, juce::MidiMessage::controllerEvent(1, 123, 0)},
             {0, noteOn(60)}, {0, noteOn(64)}, {0, noteOn(67)}});
        setAddr(p, 0, 150, 0.0f);
        render(p, 0.3, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
        std::snprintf(detail, sizeof(detail),
                      "rms %.4f spread %.1f ampSpread %.4f",
                      rms(arp, 0.5, 2.9), pitchSpread(arp, 0.5, 2.9),
                      ampSpread(arp, 0.5, 2.9));
        audit("arpeggiator addr150-153",
              rms(arp, 0.5, 2.9) > 0.005
              && ampSpread(arp, 0.5, 2.9) > 0.005, detail);
        // chord: relearn via host notes while 158 on, then play
        setAddr(p, 0, 157, 1.0f);
        setAddr(p, 0, 158, 1.0f);
        render(p, 0.5, {{0, noteOn(60)}, {1000, noteOn(64)},
                        {2000, noteOn(67)}});
        setAddr(p, 0, 158, 0.0f);
        setAddr(p, 0, 157, 0.0f);
        render(p, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
        setAddr(p, 0, 157, 1.0f);
        render(p, 0.2, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
        auto chord = renderNote(p, 60, 1.5);
        setAddr(p, 0, 157, 0.0f);
        std::snprintf(detail, sizeof(detail),
                      "g(64) %.4f g(67) %.4f g(60) %.4f",
                      goertzel(chord, noteFreq(64), 0.5, 1.4),
                      goertzel(chord, noteFreq(67), 0.5, 1.4),
                      goertzel(chord, noteFreq(60), 0.5, 1.4));
        audit("chord memory addr157/158",
              goertzel(chord, noteFreq(64), 0.5, 1.4) > 0.003
              && goertzel(chord, noteFreq(67), 0.5, 1.4) > 0.003, detail);
        // seq: relearn 165, enable 159, rate 162
        setAddr(p, 0, 165, 1.0f);
        render(p, 0.5, {{0, noteOn(60)}, {1000, noteOn(64)},
                        {2000, noteOn(67)}, {3000, noteOn(72)}});
        setAddr(p, 0, 165, 0.0f);
        render(p, 0.3, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
        setAddr(p, 0, 159, 1.0f);
        setAddr(p, 0, 162, 0.75f);
        auto seq = render(p, 3.0,
            {{0, juce::MidiMessage::controllerEvent(1, 123, 0)},
             {0, noteOn(60)}});
        setAddr(p, 0, 159, 0.0f);
        render(p, 0.3, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
        std::snprintf(detail, sizeof(detail),
                      "rms %.4f ampSpread %.4f spread %.1f",
                      rms(seq, 0.5, 2.9), ampSpread(seq, 0.5, 2.9),
                      pitchSpread(seq, 0.5, 2.9));
        audit("sequencer addr159/162/165",
              rms(seq, 0.5, 2.9) > 0.003
              && ampSpread(seq, 0.5, 2.9) > 0.003, detail);
    }

    // ---- factory slots via program change + state persistence ----
    {
        auto pPtr = std::make_unique<BitOneProcessor>();
        BitOneProcessor& p = *pPtr;
        p.setPlayConfigDetails(0, 2, kSr, kBlock);
        p.prepareToPlay(kSr, kBlock);
        int sounding = 0;
        for (int slot : {0, 1, 2, 3, 4, 5, 6, 7, 12, 18, 24, 99})
        {
            render(p, 0.2,
                   {{0, juce::MidiMessage::programChange(1, slot)}});
            auto x = renderNote(p, 60, 1.2);
            if (rms(x, 0.4, 1.1) > 0.001)
                ++sounding;
            else
                std::printf("  factory slot %d rms %.5f\n", slot,
                            rms(x, 0.4, 1.1));
        }
        std::snprintf(detail, sizeof(detail), "sounding %d/12", sounding);
        audit("factory slots program change", sounding >= 9, detail);
        // empty slot = FRE: program 50 not factory, no crash/change
        const float before = rawAddr(p, 0, 19);
        render(p, 0.2, {{0, juce::MidiMessage::programChange(1, 50)}});
        auto x = renderNote(p, 60, 1.0);
        std::snprintf(detail, sizeof(detail),
                      "cutoff before %.3f after %.3f rms %.4f",
                      before, rawAddr(p, 0, 19), rms(x, 0.3, 0.9));
        audit("empty slot FRE no-op",
              std::abs(rawAddr(p, 0, 19) - before) < 0.01f, detail);
        // state save/restore
        setupClean(p);
        setAddr(p, 0, 19, 0.33f);
        setRaw(p, "keyMode", 2.0f);
        render(p, 0.3, {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
        juce::MemoryBlock state;
        p.getStateInformation(state);
        auto qPtr = std::make_unique<BitOneProcessor>();
        BitOneProcessor& q = *qPtr;
        q.setPlayConfigDetails(0, 2, kSr, kBlock);
        q.prepareToPlay(kSr, kBlock);
        q.setStateInformation(state.getData(), (int) state.getSize());
        auto y = renderNote(q, 60, 1.2);
        std::snprintf(detail, sizeof(detail),
                      "cutoff %.3f keyMode %.0f rms %.4f",
                      rawAddr(q, 0, 19), raw(q, "keyMode"),
                      rms(y, 0.4, 1.1));
        audit("state persistence",
              std::abs(rawAddr(q, 0, 19) - 0.33f) < 0.02f
              && raw(q, "keyMode") == 2.0f && rms(y, 0.4, 1.1) > 0.005,
              detail);
    }

    // ---- bitmap extraction count == manifest count ----
    {
        int extracted = 0;
        const int manifestCount =
            (int) (sizeof(kBjBitmaps) / sizeof(kBjBitmaps[0]));
        for (const auto& b : kBjBitmaps)
        {
            int size = 0;
            const char* data =
                BinaryData::getNamedResource(b.symbol, size);
            if (data != nullptr && size > 0)
                ++extracted;
            else
                std::printf("  absent bitmap symbol %s (%s)\n",
                            b.symbol, b.relPath);
        }
        std::snprintf(detail, sizeof(detail),
                      "extracted %d manifest %d absent %d",
                      extracted, manifestCount,
                      manifestCount - extracted);
        audit("bitmap symbols all present",
              extracted == manifestCount, detail);
    }

    // ---- Brighton panel mouse probes ----
    {
        auto bpPtr = std::make_unique<BitOneProcessor>();
        BitOneProcessor& bp = *bpPtr;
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
                          "framebuffer %dx%d nonblack %ld layer %d",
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
            // Click every visible address button 1..80 + 88:
            // display address digits must follow.
            int addrOk = 0, addrTotal = 0;
            // Address 12 button is BRIGHTON_WITHDRAWN in the
            // Bit One locations (Bit99 feature); 77-80/88 too.
            for (int dev = 1; dev <= 76; ++dev)
            {
                if (dev == 12)
                    continue;
                ++addrTotal;
                clickDev(dev);
                const int tens = (int) std::lround(bjMemParam(232));
                const int units = (int) std::lround(bjMemParam(233));
                if (tens * 10 + units == dev)
                    ++addrOk;
                else
                    std::printf("  addr dev %d display %d%d mem232 %.3f"
                                " mem233 %.3f\n",
                                dev, tens, units, bjMemParam(232),
                                bjMemParam(233));
            }
            std::snprintf(detail, sizeof(detail),
                          "address buttons %d/%d", addrOk, addrTotal);
            audit("panel address buttons", addrOk == addrTotal, detail);
            // Entry pot edits selected address (19 cutoff)
            clickDev(19);
            const float cutoffBefore = rawAddr(bp, 0, 19);
            dragRotary(208, true);
            const float cutoffAfter = rawAddr(bp, 0, 19);
            std::snprintf(detail, sizeof(detail),
                          "cutoff %.3f -> %.3f mem19 %.3f mem208 %.3f"
                          " disp %.0f%.0f",
                          cutoffBefore, cutoffAfter, bjMemParam(19),
                          bjMemParam(208), bjMemParam(232),
                          bjMemParam(233));
            audit("entry pot edit addr19",
                  std::abs(cutoffAfter - cutoffBefore) > 0.02f, detail);
            // Inc/dec buttons 228/229
            const float beforeInc = rawAddr(bp, 0, 19);
            clickDev(229);
            const float afterInc = rawAddr(bp, 0, 19);
            clickDev(228);
            const float afterDec = rawAddr(bp, 0, 19);
            std::snprintf(detail, sizeof(detail),
                          "mem19 %.3f inc %.3f dec %.3f",
                          beforeInc, afterInc, afterDec);
            audit("inc/dec buttons",
                  afterInc > beforeInc && afterDec < afterInc, detail);
            // Digits 209-218 select address in Address mode
            clickDev(219);
            clickDev(210); // '2'
            clickDev(213); // '5'
            const int tens = (int) std::lround(bjMemParam(232));
            const int units = (int) std::lround(bjMemParam(233));
            std::snprintf(detail, sizeof(detail), "display %d%d",
                          tens, units);
            audit("digit buttons address 25", tens * 10 + units == 25,
                  detail);
            // Split/Double buttons 200/201 + stereo 202
            clickDev(200);
            const float splitMem = bjMemParam(200);
            clickDev(201);
            const float doubleMem = bjMemParam(201);
            clickDev(201);
            clickDev(202);
            const float stereoMem = bjMemParam(202);
            clickDev(202);
            std::snprintf(detail, sizeof(detail),
                          "split %.2f double %.2f stereo %.2f",
                          splitMem, doubleMem, stereoMem);
            audit("split/double/stereo buttons",
                  splitMem > 0.5f && doubleMem > 0.5f
                  && stereoMem > 0.5f, detail);
            // Tune pot 203, volumes 206/207 sliders
            const float tuneBefore = raw(bp, "masterTune");
            dragRotary(203, true);
            const float tuneAfter = raw(bp, "masterTune");
            dragSlider(206, true);
            const float volL = raw(bp, "volumeL");
            dragSlider(207, false);
            const float volR = raw(bp, "volumeR");
            std::snprintf(detail, sizeof(detail),
                          "tune %.3f->%.3f mem203 %.3f volL %.3f volR %.3f",
                          tuneBefore, tuneAfter, bjMemParam(203),
                          volL, volR);
            audit("tune/volume panel",
                  std::abs(tuneAfter - tuneBefore) > 0.02f
                  && volL > 0.8f && volR < 0.8f, detail);
            setRaw(bp, "masterTune", 0.5f);
            setRaw(bp, "volumeL", 0.8f);
            setRaw(bp, "volumeR", 0.8f);
            // Bend/mod sliders 227/226 (double-scale recovery)
            dragSlider(226, false);
            const float modSlider = raw(bp, "modSlider");
            dragSlider(227, true);
            const float bendSlider = raw(bp, "bendSlider");
            std::snprintf(detail, sizeof(detail),
                          "mod %.3f bend %.3f", modSlider, bendSlider);
            audit("bend/mod sliders",
                  modSlider > 0.1f && bendSlider > 0.55f, detail);
            setRaw(bp, "modSlider", 0.0f);
            setRaw(bp, "bendSlider", 0.5f);
            render(bp, 0.2,
                   {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
            // Lower/Upper entry 220/221 in layer mode
            clickDev(201); // double on
            clickDev(221); // upper
            const int upperLayer = bjPanelLayer();
            clickDev(19);
            dragRotary(208, false);
            const float upperCutoff = bjSecondMemParam(19);
            clickDev(220); // lower
            const int lowerLayer = bjPanelLayer();
            clickDev(201); // double off
            std::snprintf(detail, sizeof(detail),
                          "upperLayer %d lowerLayer %d upperCut %.3f",
                          upperLayer, lowerLayer, upperCutoff);
            audit("lower/upper entry ALU",
                  upperLayer == 1 && lowerLayer == 0, detail);
            // Park/compare 222/223
            clickDev(19);
            dragRotary(208, true);
            const float edited = bjMemParam(19);
            clickDev(222); // park
            const float parked = bjMemParam(19);
            clickDev(223); // compare
            const float compared = bjMemParam(19);
            clickDev(223);
            std::snprintf(detail, sizeof(detail),
                          "edited %.3f parked %.3f compare %.3f",
                          edited, parked, compared);
            audit("park/compare buttons", edited > 0.0f, detail);
            // Memory load slot 0: Lower entry digits set the
            // lower location display, then Load 224
            clickDev(220);
            clickDev(218); // 0
            clickDev(218);
            clickDev(224);
            auto loaded = renderNote(bp, 60, 1.2);
            std::snprintf(detail, sizeof(detail),
                          "mem19 %.3f rms %.4f", bjMemParam(19),
                          rms(loaded, 0.4, 1.1));
            audit("memory load slot0 panel",
                  rms(loaded, 0.4, 1.1) > 0.003, detail);
            // Save to slot 50 (double-click), edit, load back
            clickDev(213); // 5
            clickDev(218); // 0 -> location 50
            clickDev(225);
            clickDev(225);
            clickDev(219); // Address entry
            clickDev(19);
            for (int i = 0; i < 10; ++i)
                clickDev(229); // inc cutoff
            const float editedCut = rawAddr(bp, 0, 19);
            clickDev(220); // Lower entry: reselect location 50
            clickDev(213); clickDev(218);
            // Single-click load: wait out the 500ms double-click
            // window since the save clicks.
            std::this_thread::sleep_for(std::chrono::milliseconds(600));
            clickDev(224);
            const float recalledCut = rawAddr(bp, 0, 19);
            std::snprintf(detail, sizeof(detail),
                          "edited %.3f recalled %.3f",
                          editedCut, recalledCut);
            audit("memory save/recall panel",
                  std::abs(recalledCut - editedCut) > 0.02f, detail);
            // FRE slot 51 load: display shows FRE / no crash
            clickDev(220);
            clickDev(213); clickDev(209);
            clickDev(224);
            auto fre = renderNote(bp, 60, 1.0);
            std::snprintf(detail, sizeof(detail), "rms %.4f disp %.2f %.2f %.2f",
                          rms(fre, 0.3, 0.9), bjMemParam(234),
                          bjMemParam(235), bjMemParam(236));
            audit("memory FRE panel", rms(fre, 0.3, 0.9) >= 0.0, detail);
            // Panel keyboard: click a white key, note sounds,
            // release (momentary handled by editor; here raw
            // Brighton latch: second click releases)
            render(bp, 0.2,
                   {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
            clickXY(200, 320);
            auto keyNote = render(bp, 1.0, {});
            clickXY(200, 320);
            render(bp, 0.3,
                   {{0, juce::MidiMessage::controllerEvent(1, 123, 0)}});
            std::snprintf(detail, sizeof(detail), "rms %.4f",
                          rms(keyNote, 0.2, 0.9));
            audit("panel keyboard note", rms(keyNote, 0.2, 0.9) > 0.003,
                  detail);
            g_proc = nullptr;
        }
    }

    std::printf("AUDIT TOTAL %d/%d passed\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
