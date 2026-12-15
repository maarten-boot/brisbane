// bassmaker_audit_test.cpp — Bristol - BassMaker audit.
// Panel dispatch (real Brighton mouse probes) -> APVTS
// parameter -> measured DSP/MIDI effect. Bristol originals
// (brightonBassMaker.c / bristolbassmaker.c stub /
// bassmaker{0,1}.mem) are ground truth; finished parts
// (audio-thread sequencer, internal bass voice, MIDI out)
// measured against their documented laws.
// Run from the synth folder: ./BristolBassMakerTests [root]
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/BrightonBridge.h"
#include "../Source/BitmapManifest.h"
#include "../Source/BassMakerFactory.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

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

struct Rendered {
    std::vector<float> audio;
    std::vector<juce::MidiMessage> midiOut;
    std::vector<int> midiAt;
};
static Rendered render(BassMakerProcessor& p, double seconds,
                       std::vector<std::pair<int, juce::MidiMessage>> ev = {})
{
    Rendered r;
    const int total = (int) (seconds * kSr);
    int pos = 0;
    while (pos < total)
    {
        const int n = std::min(kBlock, total - pos);
        juce::AudioBuffer<float> buf(2, n);
        buf.clear();
        juce::MidiBuffer midi;
        for (auto& e : ev)
            if (e.first >= pos && e.first < pos + n)
                midi.addEvent(e.second, e.first - pos);
        p.processBlock(buf, midi);
        r.audio.insert(r.audio.end(), buf.getReadPointer(0),
                       buf.getReadPointer(0) + n);
        for (auto meta : midi)
        {
            r.midiOut.push_back(meta.getMessage());
            r.midiAt.push_back(pos + meta.samplePosition);
        }
        pos += n;
    }
    return r;
}
static void setDev(BassMakerProcessor& p, int dev, float raw)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", dev);
    if (auto* par = p.apvts.getParameter(id))
        par->setValueNotifyingHost(par->convertTo0to1(raw));
}
static float rawDev(BassMakerProcessor& p, int dev)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", dev);
    return p.apvts.getRawParameterValue(id)->load();
}
static void prepare(BassMakerProcessor& p)
{
    p.setPlayConfigDetails(0, 2, kSr, kBlock);
    p.prepareToPlay(kSr, kBlock);
}
static void stopSeq(BassMakerProcessor& p)
{
    render(p, 0.05, {{0, juce::MidiMessage::controllerEvent(1, 120, 0)}});
}
static void startSeq(BassMakerProcessor& p)
{
    if (!p.sequencerRunning())
        p.handleBrightonMsg(0x1002, 556, 16383); // Start button
}
// Single-step pattern: page A step 0 only, fast tick.
static void singleStep(BassMakerProcessor& p, int note = 0, int octave = 1,
                       float vel = 0.9f, float cont = 0.5f, int mode = 0)
{
    for (int i = 0; i < 512; ++i)
        if (i % 8 == 2)
            setDev(p, i, 0.0f);
    setDev(p, 0, (float) note);
    setDev(p, 1, (float) octave);
    setDev(p, 2, vel);
    setDev(p, 3, cont);
    setDev(p, 4, (float) mode);
    setDev(p, 5, (float) mode);
    setDev(p, 512, 0.25f); // speed: tick 71.9 ms
    setDev(p, 513, 0.9f);  // duty
    setDev(p, 514, 1); setDev(p, 515, 0);
    setDev(p, 516, 0); setDev(p, 517, 0);
    setDev(p, 518, 1); setDev(p, 519, 0);
    setDev(p, 520, 0); setDev(p, 521, 0);
    setDev(p, 526, 24); // transpose -> effective 12
    setDev(p, 527, -2); // ctype tune
    setDev(p, 528, 4);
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
static std::vector<int> noteOns(const Rendered& r)
{
    std::vector<int> notes;
    for (auto& m : r.midiOut)
        if (m.isNoteOn())
            notes.push_back(m.getNoteNumber());
    return notes;
}

static BassMakerProcessor* g_proc = nullptr;
static void* g_win = nullptr;
static void brightonCb(int c, int o, int v)
{
    if (g_proc) g_proc->handleBrightonMsg(c, o, v);
}
static void click(int x, int y)
{
    bjMouse(g_win, 0, x, y, 1);
    bjMouse(g_win, 1, x, y, 1);
}
static void dragKnob(int cx, int cy, bool up)
{
    bjMouse(g_win, 0, cx, cy, 1);
    for (int i = 1; i <= 6; ++i)
        bjMouse(g_win, 2, cx, cy + (up ? -8 * i : 8 * i), 1);
    bjMouse(g_win, 1, cx, cy + (up ? -48 : 48), 1);
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRoot = argc > 1 ? argv[1] : ".";
    char detail[256];

    // ---- bitmap manifest vs BinaryData -------------------
    {
        int ok = 0, total = 0;
        for (auto& b : kBjBitmaps)
        {
            ++total;
            int size = 0;
            const char* data = BinaryData::getNamedResource(b.symbol, size);
            if (data != nullptr && size > 0)
                ++ok;
            else
                std::printf("  missing bitmap symbol %s (%s)\n",
                            b.symbol, b.relPath);
        }
        std::snprintf(detail, sizeof(detail), "%d/%d symbols resolve",
                      ok, total);
        audit("bitmap manifest symbols", ok == total, detail);
    }

    // ---- defaults = bassmaker0.mem, startup sounding -----
    {
        BassMakerProcessor p;
        bool ok = true;
        for (int i = 0; i < 532; ++i)
            if (std::abs(rawDev(p, i) - kBassMakerFactory[0][i]) > 0.01f)
                ok = false;
        std::snprintf(detail, sizeof(detail),
                      "speed %.3f duty %.3f transpose %.0f ctype %.0f",
                      rawDev(p, 512), rawDev(p, 513), rawDev(p, 526),
                      rawDev(p, 527));
        audit("defaults bassmaker0.mem (532)", ok, detail);
        prepare(p);
        auto r = render(p, 1.0);
        auto notes = noteOns(r);
        std::snprintf(detail, sizeof(detail),
                      "rms %.3f midi note-ons %d first %d",
                      rms(r.audio, 0.05, 0.95), (int) notes.size(),
                      notes.empty() ? -1 : notes[0]);
        audit("startup sounding + MIDI out",
              rms(r.audio, 0.05, 0.95) > 0.01 && notes.size() >= 4,
              detail);
    }

    BassMakerProcessor p;
    prepare(p);

    // ---- note / octave / transpose pitch -----------------
    {
        stopSeq(p); singleStep(p, 0, 1); startSeq(p);
        auto r = render(p, 0.25);
        // note 0 + (24-12) + 1*12 = 24 -> 32.7 Hz; check
        // 2nd harmonic dominance vs note 36 (65.4 Hz).
        double g24 = goertzel(r.audio, 65.41, 0.01, 0.06);
        auto notes = noteOns(r);
        std::snprintf(detail, sizeof(detail),
                      "midi note %d goertzel65Hz %.4f rms %.3f",
                      notes.empty() ? -1 : notes[0], g24,
                      rms(r.audio, 0.01, 0.06));
        audit("step note pitch (MIDI 24)",
              !notes.empty() && notes[0] == 24 && g24 > 0.005, detail);

        stopSeq(p); singleStep(p, 0, 2); startSeq(p);
        notes = noteOns(render(p, 0.25));
        std::snprintf(detail, sizeof(detail), "octave switch note %d",
                      notes.empty() ? -1 : notes[0]);
        audit("octave switch +12", !notes.empty() && notes[0] == 36,
              detail);

        stopSeq(p); singleStep(p, 5, 1); setDev(p, 526, 36); startSeq(p);
        notes = noteOns(render(p, 0.25));
        std::snprintf(detail, sizeof(detail), "note5 transp36 -> %d",
                      notes.empty() ? -1 : notes[0]);
        audit("transpose menu value", !notes.empty() && notes[0] == 41,
              detail);
    }

    // ---- velocity / duty / speed --------------------------
    {
        stopSeq(p); singleStep(p, 0, 1, 0.25f); startSeq(p);
        double quiet = rms(render(p, 0.25).audio, 0.01, 0.06);
        stopSeq(p); singleStep(p, 0, 1, 1.0f); startSeq(p);
        double loud = rms(render(p, 0.25).audio, 0.01, 0.06);
        std::snprintf(detail, sizeof(detail), "vel .25 rms %.3f vel 1 %.3f",
                      quiet, loud);
        audit("step velocity", loud > quiet * 1.4, detail);

        stopSeq(p); singleStep(p); setDev(p, 513, 0.15f); startSeq(p);
        auto shortDuty = render(p, 0.3);
        stopSeq(p); singleStep(p); setDev(p, 513, 0.95f); startSeq(p);
        auto longDuty = render(p, 0.3);
        double sTail = rms(shortDuty.audio, 0.04, 0.065);
        double lTail = rms(longDuty.audio, 0.04, 0.065);
        int offs = 0;
        for (auto& m : shortDuty.midiOut) if (m.isNoteOff()) ++offs;
        std::snprintf(detail, sizeof(detail),
                      "duty .15 tail %.4f duty .95 tail %.4f offs %d",
                      sTail, lTail, offs);
        audit("duty cycle gate", lTail > sTail * 2.0, detail);

        // Speed law: tick = 10 + speed^2*990 ms. Count
        // note-ons of a full 16-step page in 1 s.
        auto countAt = [&](float speed) {
            stopSeq(p); singleStep(p);
            for (int s = 0; s < 16; ++s) setDev(p, s * 8 + 2, 0.9f);
            setDev(p, 512, speed);
            startSeq(p);
            return (int) noteOns(render(p, 1.0)).size();
        };
        int slow = countAt(0.5f);  // tick 257 ms -> ~4
        int fast = countAt(0.1f);  // tick 19.9 ms -> ~50
        std::snprintf(detail, sizeof(detail),
                      "speed .5 notes %d speed .1 notes %d", slow, fast);
        audit("speed tick law", slow >= 3 && slow <= 6 && fast > 35,
              detail);
    }

    // ---- direction / active pages / trigger modes ---------
    {
        auto patternNotes = [&](int dirDev, bool pageB) {
            stopSeq(p); singleStep(p);
            for (int s = 0; s < 16; ++s)
            {
                setDev(p, s * 8 + 0, (float) (s % 12));
                setDev(p, s * 8 + 1, 1);
                setDev(p, s * 8 + 2, 0.9f);
                setDev(p, s * 8 + 5, 0);
            }
            setDev(p, 514, 0); setDev(p, 515, 0);
            setDev(p, 516, 0); setDev(p, 517, 0);
            setDev(p, dirDev, 1);
            if (pageB)
            {
                setDev(p, 518, 0); setDev(p, 519, 1);
                for (int s = 0; s < 16; ++s)
                {
                    setDev(p, 128 + s * 8 + 0, 7);
                    setDev(p, 128 + s * 8 + 1, 1);
                    setDev(p, 128 + s * 8 + 2, 0.9f);
                }
            }
            startSeq(p);
            return noteOns(render(p, 0.5));
        };
        auto up = patternNotes(514, false);
        auto down = patternNotes(515, false);
        auto updown = patternNotes(516, false);
        auto rand = patternNotes(517, false);
        auto pageB = patternNotes(514, true);
        std::snprintf(detail, sizeof(detail),
                      "up %d,%d down %d,%d updown %d rand %d pageB %d",
                      up.size() > 0 ? up[0] : -1, up.size() > 1 ? up[1] : -1,
                      down.size() > 0 ? down[0] : -1,
                      down.size() > 1 ? down[1] : -1,
                      (int) updown.size(), (int) rand.size(),
                      pageB.empty() ? -1 : pageB[0]);
        audit("direction up/down/updown/rand",
              up.size() > 2 && up[0] == 24 && up[1] == 25
                  && down.size() > 2 && down[0] == 27 && down[1] == 26
                  && updown.size() > 4 && rand.size() > 4,
              detail);
        audit("page active select", !pageB.empty() && pageB[0] == 31,
              detail);

        // Trigger modes: 2 = off-only (silent), 1 = tie
        // (no gate-off between steps), 3 = sustain.
        stopSeq(p); singleStep(p, 0, 1, 0.9f, 0.5f, 2); startSeq(p);
        auto offOnly = render(p, 0.3);
        stopSeq(p); singleStep(p, 0, 1, 0.9f, 0.5f, 1);
        setDev(p, 513, 0.2f); startSeq(p);
        auto tie = render(p, 0.3);
        std::snprintf(detail, sizeof(detail),
                      "mode2 rms %.4f notes %d; mode1 tail %.4f",
                      rms(offOnly.audio, 0.01, 0.2),
                      (int) noteOns(offOnly).size(),
                      rms(tie.audio, 0.05, 0.07));
        audit("trigger modes 1/2",
              rms(offOnly.audio, 0.01, 0.2) < 0.002
                  && noteOns(offOnly).empty()
                  && rms(tie.audio, 0.05, 0.07) > 0.01,
              detail);
    }

    // ---- CONT knob ctype modes ----------------------------
    {
        // tune (-2): cont 0 vs 1 -> -1 vs +1 semitone.
        auto tuneNote = [&](float cont) {
            stopSeq(p); singleStep(p, 12, 2, 0.9f, cont);
            setDev(p, 512, 0.6f); startSeq(p);
            auto r = render(p, 0.4);
            return std::pair<double, double>(
                goertzel(r.audio, 130.81 * 0.9439, 0.02, 0.20),
                goertzel(r.audio, 130.81 * 1.0595, 0.02, 0.20));
        };
        auto lo = tuneNote(0.0f);
        auto hi = tuneNote(1.0f);
        std::snprintf(detail, sizeof(detail),
                      "cont0 -1st %.4f/+1st %.4f cont1 -1st %.4f/+1st %.4f",
                      lo.first, lo.second, hi.first, hi.second);
        audit("cont tune ctype -2",
              lo.first > lo.second && hi.second > hi.first, detail);

        // CC (11): MIDI CC out + brighter (cutoff).
        stopSeq(p); singleStep(p, 0, 2, 0.9f, 1.0f);
        setDev(p, 527, 11); setDev(p, 528, 7); startSeq(p);
        auto ccRender = render(p, 0.25);
        bool sawCc = false;
        for (auto& m : ccRender.midiOut)
            if (m.isController() && m.getControllerNumber() == 7
                && m.getControllerValue() > 100)
                sawCc = true;
        std::snprintf(detail, sizeof(detail), "CC7 out %d rms %.3f",
                      sawCc ? 1 : 0, rms(ccRender.audio, 0.01, 0.06));
        audit("cont CC ctype 11", sawCc, detail);

        // second note (-1) on channel cc.
        stopSeq(p); singleStep(p, 0, 1, 0.9f, 1.0f);
        setDev(p, 527, -1); setDev(p, 528, 4); startSeq(p);
        auto second = render(p, 0.25);
        bool sawSecond = false;
        for (auto& m : second.midiOut)
            if (m.isNoteOn() && m.getChannel() == 5
                && m.getNoteNumber() == 36)
                sawSecond = true;
        std::snprintf(detail, sizeof(detail), "second note ch5/36 %d",
                      sawSecond ? 1 : 0);
        audit("cont note ctype -1", sawSecond, detail);

        // mod (-4) and glide (-3) and operator (-5) run
        // without silence.
        for (int ct : {-4, -3, -5})
        {
            stopSeq(p); singleStep(p, 0, 1, 0.9f, 0.8f);
            setDev(p, 527, (float) ct); startSeq(p);
            auto r = render(p, 0.25);
            std::snprintf(detail, sizeof(detail), "ctype %d rms %.3f",
                          ct, rms(r.audio, 0.01, 0.06));
            audit(ct == -4 ? "cont mod ctype -4"
                  : ct == -3 ? "cont glide ctype -3"
                             : "cont operator ctype -5",
                  rms(r.audio, 0.01, 0.06) > 0.005, detail);
        }
    }

    // ---- MIDI in root / audition / pedal / panic ----------
    {
        stopSeq(p); singleStep(p); startSeq(p);
        auto rooted = render(
            p, 0.3, {{0, juce::MidiMessage::noteOn(1, 48, 0.9f)}});
        auto notes = noteOns(rooted);
        std::snprintf(detail, sizeof(detail),
                      "root note 48 -> pattern note %d",
                      notes.empty() ? -1 : notes[0]);
        audit("MIDI root transpose",
              !notes.empty() && notes[0] == 36, detail);

        stopSeq(p);
        auto audition = render(
            p, 0.6, {{0, juce::MidiMessage::noteOn(1, 45, 0.9f)},
                     {(int) (0.3 * kSr),
                      juce::MidiMessage::noteOff(1, 45)}});
        std::snprintf(detail, sizeof(detail),
                      "audition rms %.3f tail %.4f",
                      rms(audition.audio, 0.05, 0.25),
                      rms(audition.audio, 0.45, 0.58));
        audit("MIDI audition while stopped",
              rms(audition.audio, 0.05, 0.25) > 0.01
                  && rms(audition.audio, 0.45, 0.58) < 0.01,
              detail);

        auto pedal = render(
            p, 0.8, {{0, juce::MidiMessage::controllerEvent(1, 64, 127)},
                     {100, juce::MidiMessage::noteOn(1, 45, 0.9f)},
                     {(int) (0.2 * kSr),
                      juce::MidiMessage::noteOff(1, 45)}});
        std::snprintf(detail, sizeof(detail), "pedal hold rms %.3f",
                      rms(pedal.audio, 0.4, 0.7));
        audit("sustain pedal", rms(pedal.audio, 0.4, 0.7) > 0.005,
              detail);

        startSeq(p);
        auto panic = render(
            p, 0.8,
            {{(int) (0.2 * kSr),
              juce::MidiMessage::controllerEvent(1, 120, 0)}});
        std::snprintf(detail, sizeof(detail),
                      "CC120 tail %.4f running %d",
                      rms(panic.audio, 0.4, 0.75),
                      p.sequencerRunning() ? 1 : 0);
        audit("CC120 panic stops",
              rms(panic.audio, 0.4, 0.75) < 0.002
                  && !p.sequencerRunning(),
              detail);
    }

    // ---- state persistence --------------------------------
    {
        BassMakerProcessor a;
        prepare(a);
        setDev(a, 0, 9);
        setDev(a, 512, 0.33f);
        juce::MemoryBlock state;
        a.getStateInformation(state);
        BassMakerProcessor b;
        prepare(b);
        b.setStateInformation(state.getData(), (int) state.getSize());
        std::snprintf(detail, sizeof(detail),
                      "note %.0f speed %.2f state %d bytes",
                      rawDev(b, 0), rawDev(b, 512), (int) state.getSize());
        audit("state persistence",
              rawDev(b, 0) == 9.0f
                  && std::abs(rawDev(b, 512) - 0.33f) < 0.01f,
              detail);
    }

    // ---- Brighton panel mouse probes + memory -------------
    {
        BassMakerProcessor bp;
        prepare(bp);
        stopSeq(bp);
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
                          "framebuffer %dx%d nonblack %ld", w, h,
                          nonBlack);
            audit("brighton panel paint",
                  w == BJ_WIDTH && h == BJ_HEIGHT && nonBlack > 50000,
                  detail);

            // Geometry (1000-scale panels): Mods (12,0,977,240)
            // -> px x0=10 w=801 y0=0 h=98; step page
            // (11,243,976,690) -> x0=9 w=800 y0=100 h=283.
            auto modsPx = [](float rx, float ry, int& x, int& y) {
                x = (int) (10 + rx / 1000.0f * 801);
                y = (int) (ry / 1000.0f * 98);
            };
            auto stepPx = [](float rx, float ry, int& x, int& y) {
                x = (int) (9 + rx / 1000.0f * 800);
                y = (int) (100 + ry / 1000.0f * 283);
            };
            int x, y;
            // Speed knob centre (45,505) in Mods rel coords.
            float speedBefore = rawDev(bp, 512);
            modsPx(45, 505, x, y);
            dragKnob(x, y, true);
            std::snprintf(detail, sizeof(detail),
                          "speed %.3f -> %.3f at %d,%d", speedBefore,
                          rawDev(bp, 512), x, y);
            audit("mouse speed knob",
                  rawDev(bp, 512) != speedBefore, detail);

            // Step 1 note knob centre (47,110) page A.
            float noteBefore = rawDev(bp, 0);
            stepPx(47, 110, x, y);
            dragKnob(x, y, false);
            std::snprintf(detail, sizeof(detail),
                          "note %.0f -> %.0f at %d,%d", noteBefore,
                          rawDev(bp, 0), x, y);
            audit("mouse step note knob",
                  rawDev(bp, 0) != noteBefore, detail);

            // Trigger-mode button step 1 (37+? centre
            // C1+O2=41, R6=891) cycles mode 0->1.
            float modeBefore = rawDev(bp, 5);
            stepPx(41, 891, x, y);
            click(x, y);
            std::snprintf(detail, sizeof(detail),
                          "mode %.0f -> %.0f led %.0f at %d,%d",
                          modeBefore, rawDev(bp, 5), rawDev(bp, 4), x, y);
            audit("mouse trigger mode button",
                  rawDev(bp, 5) != modeBefore, detail);

            // Page B select (385,600 Mods) then note knob:
            // device 128 must move (panel offset fix).
            modsPx(385, 600, x, y);
            click(x, y);
            float noteBBefore = rawDev(bp, 128);
            stepPx(47, 110, x, y);
            dragKnob(x, y, false);
            std::snprintf(detail, sizeof(detail),
                          "pageB note %.0f -> %.0f", noteBBefore,
                          rawDev(bp, 128));
            audit("mouse page B note (offset fix)",
                  rawDev(bp, 128) != noteBBefore, detail);
            // Back to page A select (355,600).
            modsPx(355, 600, x, y);
            click(x, y);

            // Direction down button (245,600 Mods).
            modsPx(245, 600, x, y);
            click(x, y);
            std::snprintf(detail, sizeof(detail),
                          "down %.0f up %.0f", rawDev(bp, 515),
                          rawDev(bp, 514));
            audit("mouse direction button",
                  rawDev(bp, 515) > 0.5f && rawDev(bp, 514) < 0.5f,
                  detail);

            // Memory: load slot 0 (digit 0 at 545,400 then
            // LOAD at 695,400) restores factory speed.
            setDev(bp, 512, 0.99f);
            modsPx(545, 400, x, y);
            click(x, y);
            modsPx(695, 400, x, y);
            click(x, y);
            std::snprintf(detail, sizeof(detail),
                          "after LOAD 0 speed %.3f (factory %.3f)",
                          rawDev(bp, 512), kBassMakerFactory[0][512]);
            audit("memory load slot 0",
                  std::abs(rawDev(bp, 512) - kBassMakerFactory[0][512])
                      < 0.02f,
                  detail);

            // Save to slot 5 (digit 5 at 545,600, SAVE
            // double-click at 695,600), change, reload.
            setDev(bp, 512, 0.77f);
            // Push param into panel memory via device set.
            bp.syncingToGui = true;
            bjSetDevicePanel(g_win, 4, 0, 0.77f);
            bp.syncingToGui = false;
            modsPx(545, 600, x, y);
            click(x, y);
            modsPx(695, 600, x, y);
            click(x, y);
            click(x, y);
            setDev(bp, 512, 0.11f);
            bp.syncingToGui = true;
            bjSetDevicePanel(g_win, 4, 0, 0.11f);
            bp.syncingToGui = false;
            modsPx(545, 600, x, y);
            click(x, y);
            modsPx(695, 400, x, y);
            click(x, y);
            std::snprintf(detail, sizeof(detail),
                          "save/load slot 5 speed %.3f", rawDev(bp, 512));
            audit("memory save/load slot 5",
                  std::abs(rawDev(bp, 512) - 0.77f) < 0.02f, detail);

            // Empty slot 9 load = FRE, params unchanged.
            float speedNow = rawDev(bp, 512);
            modsPx(665, 600, x, y); // digit 9
            click(x, y);
            modsPx(695, 400, x, y);
            click(x, y);
            std::snprintf(detail, sizeof(detail),
                          "FRE load speed %.3f unchanged %.3f",
                          rawDev(bp, 512), speedNow);
            audit("memory empty slot FRE",
                  std::abs(rawDev(bp, 512) - speedNow) < 0.02f, detail);

            // Start/Stop buttons (190,400 / 190,600 Mods).
            modsPx(190, 600, x, y);
            click(x, y);
            render(bp, 0.1);
            bool stopped = !bp.sequencerRunning();
            modsPx(190, 400, x, y);
            click(x, y);
            auto started = render(bp, 0.4);
            std::snprintf(detail, sizeof(detail),
                          "stopped %d restarted notes %d rms %.3f",
                          stopped ? 1 : 0, (int) noteOns(started).size(),
                          rms(started.audio, 0.0, 0.4));
            audit("mouse start/stop buttons",
                  stopped && bp.sequencerRunning()
                      && !noteOns(started).empty(),
                  detail);
        }
    }

    std::printf("AUDIT SUMMARY failures=%d\n", failures);
    return failures == 0 ? 0 : 1;
}
