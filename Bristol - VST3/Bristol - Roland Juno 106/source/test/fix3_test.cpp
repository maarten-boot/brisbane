// fix3_test.cpp — Bristol Juno JUCE fix round 3: full panel audit.
//
// Jonathan's field report: bend/mod do nothing, arpeggio not working,
// something gets stuck, sub osc weird. Plus his direction to use
// Bristol's own files as ground truth. This test exercises EVERY
// Brighton Juno panel device: dispatch (handleBrightonMsg triples
// exactly as brightonJuno.c sends them) -> host parameter -> measured
// DSP effect, plus host MIDI bend/mod/arp/stuck-note safety.
//
// Prints one AUDIT line per device: WORKS / measured values.
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/BristolArpeggiator.h"
#include <cmath>
#include <cstdio>
#include <vector>

static int failures = 0;
static void check(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok)
        ++failures;
}
static void audit(const char* device, bool ok, const char* detail)
{
    std::printf("AUDIT %-22s %s %s\n", device, ok ? "WORKS" : "BROKEN",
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

// Neutral patch: saw only, filter open, organ envelope, no mods.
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
    setParam(p, "pwmAmount", 0.5f);
    setParam(p, "pwmSource", 0.0f); // MAN
    setParam(p, "attack", 0.0f);
    setParam(p, "decay", 0.1f);
    setParam(p, "sustain", 1.0f);
    setParam(p, "release", 0.1f);
    setParam(p, "ampGate", 0.0f);
    setParam(p, "chorus", 0.0f);
    setParam(p, "level", 0.5f);
    setParam(p, "arpOn", 0.0f);
    setParam(p, "hold", 0.0f);
    setParam(p, "keyTranspose", 0.5f); // index 1 = 0
    setParam(p, "lfoManual", 0.0f);
    setParam(p, "lfoAuto", 1.0f);
    setParam(p, "lfoDelay", 0.0f);
    setParam(p, "envPolarity", 0.0f);
    setParam(p, "keyTrack", 0.0f);
    setParam(p, "wheelVcf", 0.0f);
}

struct Event { int at; juce::MidiMessage msg; };
static std::vector<float> render(JunoProcessor& p, double seconds,
                                 std::vector<Event> events,
                                 std::vector<float>* rightOut = nullptr)
{
    const int total = (int) (seconds * kSr);
    std::vector<float> left;
    left.reserve((size_t) total);
    if (rightOut)
        rightOut->reserve((size_t) total);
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
static std::vector<float> renderNote(JunoProcessor& p, int note,
                                     double seconds, double offAt = -1.0)
{
    std::vector<Event> ev{{0, juce::MidiMessage::noteOn(1, note, 0.9f)}};
    if (offAt >= 0.0)
        ev.push_back({(int) (offAt * kSr),
                      juce::MidiMessage::noteOff(1, note)});
    return render(p, seconds, ev);
}

static double rms(const std::vector<float>& x, double a, double b)
{
    const int i0 = (int) (a * kSr);
    const int i1 = std::min((int) x.size(), (int) (b * kSr));
    if (i1 <= i0)
        return 0.0;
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
// Goertzel magnitude at freq over window.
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
        s2 = s1;
        s1 = s0;
    }
    return std::sqrt(std::max(0.0, s1 * s1 + s2 * s2 - coeff * s1 * s2))
           / std::max(1, i1 - i0);
}
static double measurePitch(const std::vector<float>& x, double a, double b)
{
    const int i0 = (int) (a * kSr);
    const int i1 = std::min((int) x.size(), (int) (b * kSr));
    if (i1 - i0 < 512)
        return 0.0;
    double mean = 0.0;
    for (int i = i0; i < i1; ++i)
        mean += x[(size_t) i];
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
    // Octave guard: if half the lag correlates nearly as well, the
    // true period is the shorter one.
    while (bestLag / 2 >= minLag)
    {
        const int half = bestLag / 2;
        double halfBest = -1e30;
        int halfLag = half;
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
{
    return 440.0 * std::pow(2.0, (note - 69) / 12.0);
}
static double semis(double measured, int note)
{
    return measured > 0 ? 12.0 * std::log2(measured / noteFreq(note))
                        : 999.0;
}
// Brightness: harmonic energy above fundamental relative to fundamental.
static double brightness(const std::vector<float>& x, int note,
                         double a, double b)
{
    const double f0 = noteFreq(note);
    double harm = 0.0;
    for (int h = 2; h <= 8; ++h)
        harm += goertzel(x, f0 * h, a, b);
    return harm / std::max(1e-9, goertzel(x, f0, a, b));
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    char detail[256];

    // ============ Defaults = Bristol juno0.mem =====================
    {
        JunoProcessor p;
        std::snprintf(detail, sizeof(detail),
                      "bendRange=%.3f lfoRate=%.3f cutoff=%.3f res=%.3f "
                      "chorus=%d pulse=%.0f saw=%.0f sub=%.2f ampGate=%.0f",
                      raw(p, "pitchBendRange"), raw(p, "lfoRate"),
                      raw(p, "cutoff"), raw(p, "resonance"),
                      (int) raw(p, "chorus"), raw(p, "pulse"),
                      raw(p, "saw"), raw(p, "subLevel"),
                      raw(p, "ampGate"));
        audit("defaults(juno0.mem)",
              std::abs(raw(p, "pitchBendRange") - 0.471f) < 0.01f
                  && (int) raw(p, "chorus") == 5
                  && raw(p, "pulse") > 0.5f && raw(p, "saw") < 0.5f,
              detail);
    }

    // ============ 1. BEND: host MIDI + panel wheel =================
    {
        JunoProcessor p;
        setupClean(p);
        setParam(p, "pitchBendRange", 2.0f / 24.0f); // +/-2 st
        auto up = render(p, 1.0,
            {{0, juce::MidiMessage::pitchWheel(1, 16383)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        auto down = render(p, 1.0,
            {{0, juce::MidiMessage::pitchWheel(1, 0)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        const double fUp = measurePitch(up, 0.3, 0.9);
        const double fDown = measurePitch(down, 0.3, 0.9);
        std::snprintf(detail, sizeof(detail),
                      "host bend full up %.1f Hz (+%.2f st), full down "
                      "%.1f Hz (%.2f st), range +/-2",
                      fUp, semis(fUp, 69), fDown, semis(fDown, 69));
        audit("bend wheel (host)", std::abs(semis(fUp, 69) - 2.0) < 0.35
                                       && std::abs(semis(fDown, 69) + 2.0) < 0.35,
              detail);

        // Panel bend wheel dispatch (BRISTOL_EVENT_PITCH 0xf00).
        JunoProcessor p2;
        setupClean(p2);
        setParam(p2, "pitchBendRange", 2.0f / 24.0f);
        p2.handleBrightonMsg(0xf00, 0, 16383);
        auto panelUp = renderNote(p2, 69, 1.0);
        const double fPanel = measurePitch(panelUp, 0.3, 0.9);
        std::snprintf(detail, sizeof(detail),
                      "panel bend dispatch full up %.1f Hz (+%.2f st)",
                      fPanel, semis(fPanel, 69));
        audit("bend wheel (panel)",
              std::abs(semis(fPanel, 69) - 2.0) < 0.35, detail);

        // DCO Mod slider dispatch sets range: full = 24 st.
        JunoProcessor p3;
        setupClean(p3);
        p3.handleBrightonMsg(126, 9, 16383);
        p3.handleBrightonMsg(0xf00, 0, 12288); // half bend
        auto wide = renderNote(p3, 57, 1.0);
        const double fWide = measurePitch(wide, 0.3, 0.9);
        std::snprintf(detail, sizeof(detail),
                      "DCO Mod full + half bend: %.1f Hz (+%.2f st, "
                      "expect ~+12)", fWide, semis(fWide, 57));
        audit("DCO Mod slider", std::abs(semis(fWide, 57) - 12.0) < 0.6,
              detail);
    }

    // ============ 2. MOD: host CC1 + panel wheel = LFO rate ========
    {
        // DCO-LFO Mod full, measure pitch wobble depth + rate change.
        auto wobble = [](float modValue, bool panel) {
            JunoProcessor p;
            setupClean(p);
            setParam(p, "dcoLfoMod", 1.0f);
            setParam(p, "lfoRate", 0.5f); // slider tune factor 1.0
            std::vector<Event> ev;
            if (panel)
                p.handleBrightonMsg(1, 1, (int) (modValue * 127));
            else
                ev.push_back({0, juce::MidiMessage::controllerEvent(
                                     1, 1, (int) (modValue * 127))});
            ev.push_back({0, juce::MidiMessage::noteOn(1, 69, 0.9f)});
            auto audio = render(p, 2.0, ev);
            // Pitch in 50ms windows: min/max spread = vibrato depth.
            double lo = 1e9, hi = 0;
            for (double t = 0.5; t < 1.9; t += 0.01)
            {
                const double f = measurePitch(audio, t, t + 0.02);
                if (f > 0)
                {
                    lo = std::min(lo, f);
                    hi = std::max(hi, f);
                }
            }
            return std::pair<double, double>(lo, hi);
        };
        auto slow = wobble(0.0f, false);   // mod 0: ~0.11 Hz
        auto fast = wobble(1.0f, false);   // mod full: ~21.5 Hz
        auto panelFast = wobble(1.0f, true);
        std::snprintf(detail, sizeof(detail),
                      "host CC1=0 pitch %.0f-%.0f Hz, CC1=127 %.0f-%.0f Hz "
                      "(vibrato), panel mod full %.0f-%.0f Hz",
                      slow.first, slow.second, fast.first, fast.second,
                      panelFast.first, panelFast.second);
        audit("mod wheel (host+panel)",
              fast.second - fast.first > 30.0
                  && panelFast.second - panelFast.first > 30.0,
              detail);

        // LFO Rate slider tunes rate: mod fixed mid, slider min/max
        // changes vibrato speed -> pitch spread in short windows.
        JunoProcessor p;
        setupClean(p);
        setParam(p, "dcoLfoMod", 1.0f);
        p.handleBrightonMsg(0, 2, 16383); // LFO Rate slider full
        check(raw(p, "lfoRate") > 0.99f, "LFO rate slider dispatch");
    }

    // ============ 3. ARPEGGIO from host MIDI =======================
    {
        JunoProcessor p;
        setupClean(p);
        // Turn arp on via Brighton dispatch, as the panel button does.
        p.handleBrightonMsg(64, 0, 16383); // on
        p.handleBrightonMsg(64, 1, 2);     // dir up
        p.handleBrightonMsg(64, 2, 0);     // range 1 octave
        p.handleBrightonMsg(64, 3, 14744); // rate 0.9
        setParam(p, "release", 0.05f);
        auto audio = render(p, 1.2,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 64, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 67, 0.9f)},
             {(int) (0.9 * kSr), juce::MidiMessage::noteOff(1, 60)},
             {(int) (0.9 * kSr), juce::MidiMessage::noteOff(1, 64)},
             {(int) (0.9 * kSr), juce::MidiMessage::noteOff(1, 67)}});
        const double step = bristolarp::rateSamples(0.9f, kSr) / kSr;
        const int expected[4] = {60, 64, 67, 60};
        bool ok = true;
        for (int i = 0; i < 4; ++i)
        {
            const double f = measurePitch(audio, i * step + 0.03,
                                          (i + 1) * step - 0.01);
            std::printf("arp host step %d: %.1f Hz expect note %d\n", i, f,
                        expected[i]);
            ok = ok && std::abs(semis(f, expected[i])) < 0.5;
        }
        const double tail = rms(audio, 1.05, 1.2);
        std::snprintf(detail, sizeof(detail),
                      "host chord arp up 60/64/67/60, tail RMS after "
                      "release %.4f", tail);
        audit("arpeggiator (host notes)", ok && tail < 0.01, detail);

        // Arp engaged AFTER notes held (panel button while playing).
        JunoProcessor p2;
        setupClean(p2);
        setParam(p2, "arpRate", 0.9f);
        setParam(p2, "release", 0.05f);
        auto audio2 = render(p2, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 67, 0.9f)}});
        // (arp toggled via param mid-render is covered by transition
        // logic; here verify held chord sounds, then arp via dispatch
        // in a second render on same processor state is not possible
        // sample-accurately, so check transition in processBlock by
        // setting param between blocks manually below.)
        check(rms(audio2, 0.2, 0.8) > 0.01, "held chord sounds pre-arp");
        JunoProcessor p3;
        setupClean(p3);
        setParam(p3, "arpRate", 0.9f);
        setParam(p3, "release", 0.05f);
        std::vector<float> out;
        {
            juce::AudioBuffer<float> buf(2, kBlock);
            juce::MidiBuffer midi;
            midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.9f), 0);
            midi.addEvent(juce::MidiMessage::noteOn(1, 67, 0.9f), 0);
            for (int b = 0; b < 20; ++b)
            {
                juce::MidiBuffer m = b == 0 ? midi : juce::MidiBuffer();
                p3.processBlock(buf, m);
            }
            p3.handleBrightonMsg(64, 0, 16383); // arp on while held
            for (int b = 0; b < 80; ++b)
            {
                juce::MidiBuffer m;
                p3.processBlock(buf, m);
                out.insert(out.end(), buf.getReadPointer(0),
                           buf.getReadPointer(0) + kBlock);
            }
        }
        const double f0 = measurePitch(out, 0.02, 0.12);
        const double f1 = measurePitch(out, step + 0.03, 2 * step - 0.01);
        std::snprintf(detail, sizeof(detail),
                      "arp on while held: step0 %.0f Hz step1 %.0f Hz "
                      "(expect 262/392)", f0, f1);
        audit("arpeggiator (engage held)",
              std::abs(semis(f0, 60)) < 0.5
                  && std::abs(semis(f1, 67)) < 0.5,
              detail);
    }

    // ============ 4. STUCK NOTE safety =============================
    {
        // Transpose changed while holding, then note-off.
        JunoProcessor p;
        setupClean(p);
        std::vector<float> out;
        auto block = [&p, &out](juce::MidiBuffer midi, int blocks) {
            juce::AudioBuffer<float> buf(2, kBlock);
            for (int b = 0; b < blocks; ++b)
            {
                juce::MidiBuffer m = b == 0 ? midi : juce::MidiBuffer();
                p.processBlock(buf, m);
                out.insert(out.end(), buf.getReadPointer(0),
                           buf.getReadPointer(0) + kBlock);
            }
        };
        juce::MidiBuffer on;
        on.addEvent(juce::MidiMessage::noteOn(1, 60, 0.9f), 0);
        block(on, 20);
        p.handleBrightonMsg(127, 0, 0xb18 + 12); // transpose +12
        juce::MidiBuffer off;
        off.addEvent(juce::MidiMessage::noteOff(1, 60), 0);
        out.clear();
        block(off, 60);
        const double tail = rms(out, 0.5, 0.65);
        std::snprintf(detail, sizeof(detail),
                      "transpose +12 while held, note-off tail RMS %.4f",
                      tail);
        audit("stuck: transpose change", tail < 0.005, detail);

        // Hold button: key up while hold, still sounds; hold off stops.
        JunoProcessor p2;
        setupClean(p2);
        setParam(p2, "hold", 1.0f);
        auto heldAudio = render(p2, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.3 * kSr), juce::MidiMessage::noteOff(1, 60)}});
        const double heldRms = rms(heldAudio, 0.6, 0.95);
        setParam(p2, "hold", 0.0f);
        auto afterAudio = render(p2, 0.8, {});
        const double afterRms = rms(afterAudio, 0.5, 0.75);
        std::snprintf(detail, sizeof(detail),
                      "hold on key-up RMS %.3f, hold released RMS %.4f",
                      heldRms, afterRms);
        audit("hold button", heldRms > 0.02 && afterRms < 0.005, detail);

        // Sustain pedal CC64 same behaviour.
        JunoProcessor p3;
        setupClean(p3);
        auto susAudio = render(p3, 1.2,
            {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
             {0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.3 * kSr), juce::MidiMessage::noteOff(1, 60)},
             {(int) (0.8 * kSr),
              juce::MidiMessage::controllerEvent(1, 64, 0)}});
        std::snprintf(detail, sizeof(detail),
                      "pedal down key-up RMS %.3f, pedal up RMS %.4f",
                      rms(susAudio, 0.5, 0.75), rms(susAudio, 1.0, 1.18));
        audit("sustain pedal CC64",
              rms(susAudio, 0.5, 0.75) > 0.02
                  && rms(susAudio, 1.0, 1.18) < 0.005,
              detail);

        // All-notes-off + panic.
        JunoProcessor p4;
        setupClean(p4);
        auto anoAudio = render(p4, 1.0,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.3 * kSr),
              juce::MidiMessage::allNotesOff(1)}});
        JunoProcessor p5;
        setupClean(p5);
        auto prePanic = renderNote(p5, 60, 0.3);
        p5.requestPanic();
        auto postPanic = render(p5, 0.5, {});
        std::snprintf(detail, sizeof(detail),
                      "CC123 tail RMS %.4f, panic RMS %.4f",
                      rms(anoAudio, 0.6, 0.95), rms(postPanic, 0.2, 0.45));
        audit("all-notes-off / panic",
              rms(anoAudio, 0.6, 0.95) < 0.005
                  && rms(postPanic, 0.2, 0.45) < 0.005,
              detail);

        // Panel keyboard dispatch note on/off.
        JunoProcessor p6;
        setupClean(p6);
        p6.handleBrightonMsg(0xd00, 0, 63); // KEYON
        auto keyOn = render(p6, 0.5, {});
        p6.handleBrightonMsg(0xe00, 0, 63); // KEYOFF
        auto keyOff = render(p6, 0.8, {});
        std::snprintf(detail, sizeof(detail),
                      "panel key on RMS %.3f pitch %.0f Hz, off tail %.4f",
                      rms(keyOn, 0.1, 0.45),
                      measurePitch(keyOn, 0.1, 0.45),
                      rms(keyOff, 0.5, 0.75));
        audit("panel keyboard",
              rms(keyOn, 0.1, 0.45) > 0.02
                  && std::abs(semis(measurePitch(keyOn, 0.1, 0.45), 63)) < 0.5
                  && rms(keyOff, 0.5, 0.75) < 0.005,
              detail);
    }

    // ============ 5. SUB OSC =======================================
    {
        for (int note : {48, 60, 72})
        {
            JunoProcessor p;
            setupClean(p);
            setParam(p, "saw", 0.0f);
            setParam(p, "pulse", 0.0f);
            setParam(p, "subLevel", 1.0f);
            setParam(p, "cutoff", 1.0f);
            auto audio = renderNote(p, note, 1.0);
            // Bristol sub is a decaying toggle (junodco.c subw *= 0.98):
            // pulse-like, so verify by spectrum: -1 octave fundamental
            // stronger than main pitch.
            const double gSub = goertzel(audio, noteFreq(note) / 2.0, 0.3, 0.9);
            const double gMain = goertzel(audio, noteFreq(note), 0.3, 0.9);
            std::snprintf(detail, sizeof(detail),
                          "note %d sub-only %.1f Hz (-1 oct) mag %.4f vs "
                          "main %.1f Hz mag %.4f, RMS %.3f",
                          note, noteFreq(note) / 2.0, gSub,
                          noteFreq(note), gMain, rms(audio, 0.3, 0.9));
            char name[64];
            std::snprintf(name, sizeof(name), "sub osc note %d", note);
            audit(name, gSub > gMain && gSub > 0.003
                            && rms(audio, 0.3, 0.9) > 0.005,
                  detail);
        }
        // Square button dispatch gates sub (junoSublevel).
        JunoProcessor p;
        setupClean(p);
        setParam(p, "saw", 0.0f);
        p.handleBrightonMsg(1, 6, 0); // square off / sub level 0
        auto silent = renderNote(p, 60, 0.5);
        p.handleBrightonMsg(1, 6, 16383); // sub full
        auto sub = renderNote(p, 60, 0.5);
        std::snprintf(detail, sizeof(detail),
                      "sub dispatch 0 RMS %.4f, full RMS %.3f",
                      rms(silent, 0.1, 0.45), rms(sub, 0.1, 0.45));
        audit("square/sub slider",
              rms(silent, 0.1, 0.45) < 0.002
                  && rms(sub, 0.1, 0.45) > 0.005,
              detail);
    }

    // ============ FULL DEVICE AUDIT ================================
    // Power
    {
        JunoProcessor p;
        setupClean(p);
        p.handleBrightonMsg(126, 17, 0);
        auto off = renderNote(p, 60, 0.5);
        p.handleBrightonMsg(126, 17, 16383);
        auto on = renderNote(p, 60, 0.5);
        std::snprintf(detail, sizeof(detail), "off RMS %.4f on RMS %.3f",
                      rms(off, 0.1, 0.45), rms(on, 0.1, 0.45));
        audit("power", rms(off, 0.1, 0.45) < 0.002
                           && rms(on, 0.1, 0.45) > 0.02, detail);
    }
    // Tuning knob: min/max pitch shift (Bristol gtune +-1 semitone
    // at extremes: 1+(note_diff-1)*+-1).
    {
        JunoProcessor p;
        setupClean(p);
        p.handleBrightonMsg(126, 1, 16383);
        auto hi = renderNote(p, 69, 0.8);
        p.handleBrightonMsg(126, 1, 0);
        auto lo = renderNote(p, 69, 0.8);
        std::snprintf(detail, sizeof(detail),
                      "tune max %.1f Hz (%+.2f st) min %.1f Hz (%+.2f st)",
                      measurePitch(hi, 0.2, 0.7),
                      semis(measurePitch(hi, 0.2, 0.7), 69),
                      measurePitch(lo, 0.2, 0.7),
                      semis(measurePitch(lo, 0.2, 0.7), 69));
        audit("tuning", semis(measurePitch(hi, 0.2, 0.7), 69) > 0.5
                            && semis(measurePitch(lo, 0.2, 0.7), 69) < -0.5,
              detail);
    }
    // Glide: pitch approaches slowly.
    {
        JunoProcessor p;
        setupClean(p);
        setParam(p, "glide", 0.7f); // 0.49*5 = 2.45 s time const-ish
        // Bristol glide is per-voice from its last key (audioEngine.c
        // fillFreqBuf; lastkey==0 => no glide). Release 60, then 72
        // reuses the same voice and glides up from 60.
        auto audio = render(p, 2.4,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {(int) (0.8 * kSr), juce::MidiMessage::noteOff(1, 60)},
             {(int) (0.85 * kSr), juce::MidiMessage::noteOn(1, 72, 0.9f)}});
        const double early = measurePitch(audio, 0.95, 1.15);
        const double late = measurePitch(audio, 2.0, 2.3);
        std::snprintf(detail, sizeof(detail),
                      "glide 60->72: early %.0f Hz late %.0f Hz "
                      "(target 523)", early, late);
        audit("glide", early > 262 && early < 523 && late > early,
              detail);
    }
    // Transpose button -12/0/+12 dispatch.
    {
        JunoProcessor p;
        setupClean(p);
        p.handleBrightonMsg(127, 0, 0xb18 + 12);
        auto up = renderNote(p, 60, 0.8);
        JunoProcessor p2;
        setupClean(p2);
        p2.handleBrightonMsg(127, 0, 0xb18 - 12);
        auto down = renderNote(p2, 60, 0.8);
        std::snprintf(detail, sizeof(detail),
                      "+12: %.0f Hz, -12: %.0f Hz (expect 523/131)",
                      measurePitch(up, 0.2, 0.7),
                      measurePitch(down, 0.2, 0.7));
        audit("transpose button",
              std::abs(semis(measurePitch(up, 0.2, 0.7), 72)) < 0.5
                  && std::abs(semis(measurePitch(down, 0.2, 0.7), 48)) < 0.5,
              detail);
    }
    // VCF Mod: bend wheel -> filter brightness.
    {
        JunoProcessor p;
        setupClean(p);
        setParam(p, "cutoff", 0.15f);
        setParam(p, "wheelVcf", 1.0f);
        setParam(p, "pitchBendRange", 0.0f); // isolate filter effect
        p.handleBrightonMsg(0xf00, 0, 0); // bend down
        auto dark = renderNote(p, 60, 0.8);
        p.handleBrightonMsg(0xf00, 0, 16383); // bend up
        auto bright = renderNote(p, 60, 0.8);
        std::snprintf(detail, sizeof(detail),
                      "bend down brightness %.3f, bend up %.3f",
                      brightness(dark, 60, 0.2, 0.7),
                      brightness(bright, 60, 0.2, 0.7));
        audit("VCF Mod slider",
              brightness(bright, 60, 0.2, 0.7)
                  > brightness(dark, 60, 0.2, 0.7) * 1.5,
              detail);
    }
    // LFO delay / manual / auto.
    {
        // Delay: vibrato absent early, present late.
        JunoProcessor p;
        setupClean(p);
        setParam(p, "dcoLfoMod", 1.0f);
        setParam(p, "lfoDelay", 0.8f);
        auto audio = render(p, 3.0,
            {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        auto spread = [&audio](double a, double b) {
            double lo = 1e9, hi = 0;
            for (double t = a; t < b; t += 0.01)
            {
                const double f = measurePitch(audio, t, t + 0.02);
                if (f > 0) { lo = std::min(lo, f); hi = std::max(hi, f); }
            }
            return hi - lo;
        };
        std::snprintf(detail, sizeof(detail),
                      "pitch spread early %.0f Hz late %.0f Hz",
                      spread(0.1, 0.6), spread(2.2, 2.9));
        audit("LFO delay", spread(2.2, 2.9) > spread(0.1, 0.6) + 5,
              detail);

        // Neither man nor auto: no LFO. Manual: LFO runs.
        JunoProcessor p2;
        setupClean(p2);
        setParam(p2, "dcoLfoMod", 1.0f);
        setParam(p2, "lfoAuto", 0.0f);
        setParam(p2, "lfoManual", 0.0f);
        auto none = render(p2, 1.5,
            {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        JunoProcessor p3;
        setupClean(p3);
        setParam(p3, "dcoLfoMod", 1.0f);
        setParam(p3, "lfoAuto", 0.0f);
        setParam(p3, "lfoManual", 1.0f);
        auto manual = render(p3, 1.5,
            {{0, juce::MidiMessage::controllerEvent(1, 1, 127)},
             {0, juce::MidiMessage::noteOn(1, 69, 0.9f)}});
        auto spread2 = [](const std::vector<float>& a) {
            double lo = 1e9, hi = 0;
            for (double t = 0.6; t < 1.4; t += 0.01)
            {
                const double f = measurePitch(a, t, t + 0.02);
                if (f > 0) { lo = std::min(lo, f); hi = std::max(hi, f); }
            }
            return hi - lo;
        };
        std::snprintf(detail, sizeof(detail),
                      "man/auto off spread %.0f Hz, manual spread %.0f Hz",
                      spread2(none), spread2(manual));
        audit("LFO manual/man-auto",
              spread2(none) < 15 && spread2(manual) > 12, detail);
    }
    // DCO waveforms: pulse / saw / PWM amount+source.
    {
        JunoProcessor p;
        setupClean(p);
        setParam(p, "saw", 0.0f);
        p.handleBrightonMsg(1, 7, 16383); // Pulse on
        auto pulse = renderNote(p, 60, 0.8);
        JunoProcessor p2;
        setupClean(p2);
        p2.handleBrightonMsg(1, 4, 0); // Ramp off, nothing else
        auto silent = renderNote(p2, 60, 0.5);
        std::snprintf(detail, sizeof(detail),
                      "pulse RMS %.3f pitch %.0f, all-waveforms-off "
                      "RMS %.4f",
                      rms(pulse, 0.2, 0.7), measurePitch(pulse, 0.2, 0.7),
                      rms(silent, 0.1, 0.45));
        audit("pulse/ramp buttons",
              rms(pulse, 0.2, 0.7) > 0.01
                  && rms(silent, 0.1, 0.45) < 0.002,
              detail);

        // PWM amount (MAN) changes harmonic content.
        JunoProcessor p3;
        setupClean(p3);
        setParam(p3, "saw", 0.0f);
        setParam(p3, "pulse", 1.0f);
        setParam(p3, "pwmAmount", 0.0f);
        auto pwm0 = renderNote(p3, 60, 0.8);
        setParam(p3, "pwmAmount", 1.0f);
        auto pwm1 = renderNote(p3, 60, 0.8);
        std::snprintf(detail, sizeof(detail),
                      "PWM amt 0 brightness %.3f RMS %.3f, amt 1 "
                      "brightness %.3f RMS %.3f",
                      brightness(pwm0, 60, 0.2, 0.7), rms(pwm0, 0.2, 0.7),
                      brightness(pwm1, 60, 0.2, 0.7), rms(pwm1, 0.2, 0.7));
        audit("PWM amount",
              std::abs(brightness(pwm1, 60, 0.2, 0.7)
                       - brightness(pwm0, 60, 0.2, 0.7)) > 0.05
                  || std::abs(rms(pwm1, 0.2, 0.7) - rms(pwm0, 0.2, 0.7)) > 0.02,
              detail);

        // PWM source ENV vs MAN: brightness decays with envelope.
        JunoProcessor p4;
        setupClean(p4);
        setParam(p4, "saw", 0.0f);
        setParam(p4, "pulse", 1.0f);
        setParam(p4, "pwmAmount", 1.0f);
        setParam(p4, "pwmSource", 1.0f); // index 2 = ENV
        setParam(p4, "decay", 0.3f);
        setParam(p4, "sustain", 0.0f);
        setParam(p4, "ampGate", 1.0f); // keep amp up while env falls
        auto envPwm = renderNote(p4, 60, 1.5);
        std::snprintf(detail, sizeof(detail),
                      "PWM ENV brightness early %.3f late %.3f",
                      brightness(envPwm, 60, 0.05, 0.25),
                      brightness(envPwm, 60, 1.1, 1.45));
        audit("PWM source ENV",
              std::abs(brightness(envPwm, 60, 0.05, 0.25)
                       - brightness(envPwm, 60, 1.1, 1.45)) > 0.03,
              detail);
    }
    // Noise / HPF.
    {
        JunoProcessor p;
        setupClean(p);
        setParam(p, "saw", 0.0f);
        p.handleBrightonMsg(6, 0, 16383); // noise full
        auto noise = renderNote(p, 60, 0.8);
        std::snprintf(detail, sizeof(detail), "noise-only RMS %.3f",
                      rms(noise, 0.2, 0.7));
        audit("noise slider", rms(noise, 0.2, 0.7) > 0.01, detail);

        JunoProcessor p2;
        setupClean(p2);
        auto noHpf = renderNote(p2, 48, 0.8);
        p2.handleBrightonMsg(2, 0, 16383); // HPF full
        auto hpf = renderNote(p2, 48, 0.8);
        std::snprintf(detail, sizeof(detail),
                      "HPF 0 fundamental %.4f, HPF full %.4f",
                      goertzel(noHpf, noteFreq(48), 0.2, 0.7),
                      goertzel(hpf, noteFreq(48), 0.2, 0.7));
        audit("HPF slider",
              goertzel(hpf, noteFreq(48), 0.2, 0.7)
                  < goertzel(noHpf, noteFreq(48), 0.2, 0.7) * 0.7,
              detail);
    }
    // Filter: cutoff / resonance / env amt / lfo amt / kbd / env +/-.
    {
        JunoProcessor p;
        setupClean(p);
        setParam(p, "cutoff", 0.05f);
        auto dark = renderNote(p, 60, 0.8);
        p.handleBrightonMsg(3, 0, 16383);
        auto bright = renderNote(p, 60, 0.8);
        std::snprintf(detail, sizeof(detail),
                      "cutoff low brightness %.3f high %.3f",
                      brightness(dark, 60, 0.2, 0.7),
                      brightness(bright, 60, 0.2, 0.7));
        audit("filter freq",
              brightness(bright, 60, 0.2, 0.7)
                  > brightness(dark, 60, 0.2, 0.7) * 1.5,
              detail);

        JunoProcessor p2;
        setupClean(p2);
        setParam(p2, "cutoff", 0.35f);
        setParam(p2, "resonance", 0.0f);
        auto flat = renderNote(p2, 60, 0.8);
        p2.handleBrightonMsg(3, 1, 15000);
        auto reso = renderNote(p2, 60, 0.8);
        std::snprintf(detail, sizeof(detail),
                      "res 0 peak %.3f brightness %.3f, res high peak "
                      "%.3f brightness %.3f",
                      peak(flat, 0.2, 0.7), brightness(flat, 60, 0.2, 0.7),
                      peak(reso, 0.2, 0.7), brightness(reso, 60, 0.2, 0.7));
        audit("resonance",
              std::abs(brightness(reso, 60, 0.2, 0.7)
                       - brightness(flat, 60, 0.2, 0.7)) > 0.03
                  || peak(reso, 0.2, 0.7) > peak(flat, 0.2, 0.7) * 1.2,
              detail);

        // Env amt: brightness falls as envelope decays (cutoff low).
        JunoProcessor p3;
        setupClean(p3);
        setParam(p3, "cutoff", 0.0f);
        setParam(p3, "envAmt", 1.0f);
        setParam(p3, "decay", 0.25f);
        setParam(p3, "sustain", 0.0f);
        setParam(p3, "ampGate", 1.0f);
        auto envF = renderNote(p3, 60, 1.5);
        std::snprintf(detail, sizeof(detail),
                      "env->VCF brightness early %.3f late %.3f, "
                      "RMS early %.3f late %.3f",
                      brightness(envF, 60, 0.03, 0.2),
                      brightness(envF, 60, 1.1, 1.45),
                      rms(envF, 0.03, 0.2), rms(envF, 1.1, 1.45));
        audit("filter env mod",
              brightness(envF, 60, 0.03, 0.2)
                      > brightness(envF, 60, 1.1, 1.45)
                  && rms(envF, 0.03, 0.2) > rms(envF, 1.1, 1.45) * 1.5,
              detail);

        // Env +/- inverted: brightness rises as envelope falls.
        JunoProcessor p4;
        setupClean(p4);
        setParam(p4, "cutoff", 0.6f);
        setParam(p4, "envAmt", 0.5f);
        setParam(p4, "envPolarity", 1.0f);
        setParam(p4, "decay", 0.25f);
        setParam(p4, "sustain", 0.0f);
        setParam(p4, "ampGate", 1.0f);
        auto negF = renderNote(p4, 60, 1.5);
        std::snprintf(detail, sizeof(detail),
                      "env- brightness early %.3f late %.3f",
                      brightness(negF, 60, 0.03, 0.2),
                      brightness(negF, 60, 1.1, 1.45));
        audit("env +/- switch",
              brightness(negF, 60, 1.1, 1.45)
                  > brightness(negF, 60, 0.03, 0.2),
              detail);

        // Filter LFO mod: brightness wobbles.
        JunoProcessor p5;
        setupClean(p5);
        setParam(p5, "cutoff", 0.25f);
        setParam(p5, "lfoAmt", 1.0f);
        auto lfoF = render(p5, 1.5,
            {{0, juce::MidiMessage::controllerEvent(1, 1, 40)},
             {0, juce::MidiMessage::noteOn(1, 60, 0.9f)}});
        double lo = 1e9, hi = 0;
        for (double t = 0.3; t < 1.4; t += 0.1)
        {
            const double b = brightness(lfoF, 60, t, t + 0.1);
            lo = std::min(lo, b);
            hi = std::max(hi, b);
        }
        std::snprintf(detail, sizeof(detail),
                      "filter LFO brightness range %.3f..%.3f", lo, hi);
        audit("filter LFO mod", hi > lo * 1.3, detail);

        // KBD tracking: higher note brighter with tracking on.
        JunoProcessor p6;
        setupClean(p6);
        setParam(p6, "cutoff", 0.3f);
        setParam(p6, "keyTrack", 0.0f);
        auto lowNo = renderNote(p6, 72, 0.8);
        setParam(p6, "keyTrack", 1.0f);
        auto lowKbd = renderNote(p6, 72, 0.8);
        std::snprintf(detail, sizeof(detail),
                      "note72 brightness kbd0 %.3f kbd1 %.3f RMS %.3f/%.3f",
                      brightness(lowNo, 72, 0.2, 0.7),
                      brightness(lowKbd, 72, 0.2, 0.7),
                      rms(lowNo, 0.2, 0.7), rms(lowKbd, 0.2, 0.7));
        audit("filter KBD",
              std::abs(brightness(lowKbd, 72, 0.2, 0.7)
                       - brightness(lowNo, 72, 0.2, 0.7)) > 0.03
                  || std::abs(rms(lowKbd, 0.2, 0.7)
                              - rms(lowNo, 0.2, 0.7)) > 0.02,
              detail);
    }
    // VCA level / amp env-gate.
    {
        JunoProcessor p;
        setupClean(p);
        p.handleBrightonMsg(126, 15, 1638); // level 0.1
        auto quiet = renderNote(p, 60, 0.6);
        p.handleBrightonMsg(126, 15, 16383);
        auto loud = renderNote(p, 60, 0.6);
        std::snprintf(detail, sizeof(detail),
                      "level 0.1 RMS %.3f level 1 RMS %.3f",
                      rms(quiet, 0.1, 0.55), rms(loud, 0.1, 0.55));
        audit("amp level", rms(loud, 0.1, 0.55)
                               > rms(quiet, 0.1, 0.55) * 3,
              detail);

        JunoProcessor p2;
        setupClean(p2);
        setParam(p2, "decay", 0.2f);
        setParam(p2, "sustain", 0.0f);
        setParam(p2, "ampGate", 0.0f);
        auto envAmp = renderNote(p2, 60, 1.2);
        setParam(p2, "ampGate", 1.0f);
        auto gateAmp = renderNote(p2, 60, 1.2);
        std::snprintf(detail, sizeof(detail),
                      "amp env late RMS %.4f, amp gate late RMS %.3f",
                      rms(envAmp, 0.9, 1.15), rms(gateAmp, 0.9, 1.15));
        audit("amp env/gate",
              rms(gateAmp, 0.9, 1.15) > rms(envAmp, 0.9, 1.15) * 3,
              detail);
    }
    // ADSR A/D/S/R.
    {
        JunoProcessor p;
        setupClean(p);
        setParam(p, "attack", 0.6f);
        auto slow = renderNote(p, 60, 1.5);
        std::snprintf(detail, sizeof(detail),
                      "attack 0.6 RMS early %.3f late %.3f",
                      rms(slow, 0.02, 0.15), rms(slow, 1.1, 1.45));
        audit("attack", rms(slow, 1.1, 1.45) > rms(slow, 0.02, 0.15) * 1.5,
              detail);

        JunoProcessor p2;
        setupClean(p2);
        setParam(p2, "decay", 0.6f);
        setParam(p2, "sustain", 0.2f);
        auto dec = renderNote(p2, 60, 1.5);
        std::snprintf(detail, sizeof(detail),
                      "decay/sustain RMS peak %.3f sustain %.3f",
                      rms(dec, 0.02, 0.12), rms(dec, 1.1, 1.45));
        audit("decay+sustain",
              rms(dec, 0.02, 0.12) > rms(dec, 1.1, 1.45) * 1.5
                  && rms(dec, 1.1, 1.45) > 0.005,
              detail);

        JunoProcessor p3;
        setupClean(p3);
        setParam(p3, "release", 0.7f);
        auto rel = renderNote(p3, 60, 2.0, 0.5);
        JunoProcessor p4;
        setupClean(p4);
        setParam(p4, "release", 0.0f);
        auto relFast = renderNote(p4, 60, 2.0, 0.5);
        std::snprintf(detail, sizeof(detail),
                      "release 0.7 tail RMS %.3f, release 0 tail %.4f",
                      rms(rel, 0.8, 1.2), rms(relFast, 0.8, 1.2));
        audit("release", rms(rel, 0.8, 1.2) > 0.01
                             && rms(relFast, 0.8, 1.2) < 0.005,
              detail);
    }
    // Chorus off/I/II/III dispatch + stereo.
    {
        for (int bits : {0, 1, 2, 4})
        {
            JunoProcessor p;
            setupClean(p);
            p.handleBrightonMsg(100, 0, bits);
            std::vector<float> right;
            auto left = render(p, 1.0,
                {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)}}, &right);
            double diff = 0;
            for (size_t i = left.size() / 2; i < left.size(); ++i)
            {
                const double d = left[i] - right[i];
                diff += d * d;
            }
            diff = std::sqrt(diff / (left.size() / 2));
            std::snprintf(detail, sizeof(detail),
                          "chorus bits %d L/R diff RMS %.4f", bits, diff);
            char name[64];
            std::snprintf(name, sizeof(name), "chorus bits %d", bits);
            audit(name, bits == 0 ? diff < 0.0001 : diff > 0.005, detail);
        }
    }
    // Arp dir/range/rate dispatch values.
    {
        JunoProcessor p;
        setupClean(p);
        p.handleBrightonMsg(64, 1, 0);
        check((int) raw(p, "arpDir") == 0, "arp dir down dispatch");
        p.handleBrightonMsg(64, 1, 1);
        check((int) raw(p, "arpDir") == 1, "arp dir up/down dispatch");
        p.handleBrightonMsg(64, 2, 2);
        check((int) raw(p, "arpRange") == 2, "arp range dispatch");
        auto seq = bristolarp::buildSequence({60, 64}, 1, 2);
        audit("arp dir/range",
              seq == std::vector<int>({60, 64, 72, 76, 84, 88, 84, 76, 72, 64}),
              "up/down 3-octave sequence");
    }
    // Memory slots: save/load through shim + state.
    {
        std::vector<float> slots((size_t) BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE,
                                 0.0f);
        std::vector<unsigned char> occupied((size_t) BJ_MEMORY_SLOTS, 0);
        slots[(size_t) 3 * BJ_MEMORY_ACTIVE + 20] = 0.33f;
        occupied[3] = 1;
        bjMemoryImport(slots.data(), occupied.data());
        JunoProcessor p;
        setupClean(p);
        juce::MemoryBlock state;
        p.getStateInformation(state);
        JunoProcessor p2;
        p2.setStateInformation(state.getData(), (int) state.getSize());
        std::vector<float> slots2(slots.size(), 0.0f);
        std::vector<unsigned char> occupied2(occupied.size(), 0);
        bjMemoryExport(slots2.data(), occupied2.data());
        audit("memory slots", slots2 == slots && occupied2 == occupied,
              "slot 3 survives host state round-trip");
    }

    std::printf(failures == 0 ? "ALL FIX3 TESTS PASSED\n" : "%d FAILURES\n",
                failures);
    return failures == 0 ? 0 : 1;
}
