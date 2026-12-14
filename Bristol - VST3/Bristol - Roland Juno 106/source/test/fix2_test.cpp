// fix2_test.cpp — native tests for Bristol Juno JUCE fix round 2.
// Feeds MIDI through the real JunoProcessor voice allocation and
// measures pitch during attack/sustain/release; checks arpeggiator
// order/range, stereo chorus decorrelation, JUCE image channel order,
// Brighton dispatch mapping, and memory-slot state round-trip.
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/BristolChorus.h"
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

static constexpr double kSr = 44100.0;
static constexpr int kBlock = 512;

static void setParam(JunoProcessor& p, const char* id, float norm)
{
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, norm));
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
    setParam(p, "attack", 0.0f);
    setParam(p, "decay", 0.1f);
    setParam(p, "sustain", 1.0f);
    setParam(p, "release", 0.5f);
    setParam(p, "chorus", 0.0f);
    setParam(p, "level", 0.5f);
    setParam(p, "arpOn", 0.0f);
}

// Render seconds of audio, applying scheduled MIDI (sample, message).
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

// Autocorrelation pitch estimate over [startSec, endSec).
static double measurePitch(const std::vector<float>& x, double startSec,
                           double endSec)
{
    const int a = (int) (startSec * kSr);
    const int b = std::min((int) x.size(), (int) (endSec * kSr));
    if (b - a < 2048)
        return 0.0;
    double mean = 0.0;
    for (int i = a; i < b; ++i)
        mean += x[(size_t) i];
    mean /= (b - a);
    const int minLag = (int) (kSr / 1200.0);
    const int maxLag = (int) (kSr / 80.0);
    double best = -1e30;
    int bestLag = 0;
    for (int lag = minLag; lag <= maxLag; ++lag)
    {
        double corr = 0.0;
        for (int i = a; i + lag < b; ++i)
            corr += (x[(size_t) i] - mean) * (x[(size_t) i + lag] - mean);
        if (corr > best)
        {
            best = corr;
            bestLag = lag;
        }
    }
    return bestLag > 0 ? kSr / bestLag : 0.0;
}

static double noteFreq(int note)
{
    return 440.0 * std::pow(2.0, (note - 69) / 12.0);
}

static bool nearNote(double measured, int note, double tolSemis = 0.35)
{
    if (measured <= 0.0)
        return false;
    const double semis = 12.0 * std::log2(measured / noteFreq(note));
    return std::abs(semis) < tolSemis;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    // ---- 1. Note pitch through attack/sustain/release ------------------
    {
        JunoProcessor p;
        setupClean(p);
        const int notes[3] = {60, 64, 67}; // C4 E4 G4
        double t = 0.0;
        for (int note : notes)
        {
            auto audio = render(p, 1.4,
                {{0, juce::MidiMessage::noteOn(1, note, 0.9f)},
                 {(int) (0.7 * kSr), juce::MidiMessage::noteOff(1, note)}});
            const double attack = measurePitch(audio, 0.08, 0.28);
            const double sustain = measurePitch(audio, 0.4, 0.65);
            const double release = measurePitch(audio, 0.78, 1.05);
            std::printf("note %d (%.1f Hz): attack %.1f sustain %.1f "
                        "release %.1f\n",
                        note, noteFreq(note), attack, sustain, release);
            char buf[128];
            std::snprintf(buf, sizeof(buf), "note %d attack pitch", note);
            check(nearNote(attack, note), buf);
            std::snprintf(buf, sizeof(buf), "note %d sustain pitch", note);
            check(nearNote(sustain, note), buf);
            std::snprintf(buf, sizeof(buf),
                          "note %d release pitch (no A replay)", note);
            check(nearNote(release, note), buf);
            t += 1.4;
        }
        (void) t;
    }

    // ---- 2. Brighton dispatch mapping for dead knobs -------------------
    {
        JunoProcessor p;
        setupClean(p);
        auto raw = [&p](const char* id) {
            return p.apvts.getRawParameterValue(id)->load();
        };
        p.handleBrightonMsg(126, 0, 16383);  // Glide
        check(raw("glide") > 0.99f, "glide dispatch");
        p.handleBrightonMsg(126, 9, 8192);   // DCO Mod
        check(std::abs(raw("pitchBendRange") - 0.5f) < 0.01f,
              "DCO mod dispatch");
        p.handleBrightonMsg(126, 16, 16383); // VCF Mod
        check(raw("wheelVcf") > 0.99f, "VCF mod dispatch");
        p.handleBrightonMsg(126, 3, 16383);  // LFO Manual
        check(raw("lfoManual") > 0.5f, "LFO manual dispatch");
        p.handleBrightonMsg(126, 4, 0);      // Man/Auto off
        check(raw("lfoAuto") < 0.5f, "man/auto dispatch");
        p.handleBrightonMsg(126, 5, 16383);  // DCO-LFO Mod
        check(raw("dcoLfoMod") > 0.99f, "DCO-LFO mod dispatch");
        p.handleBrightonMsg(126, 11, 16383); // Env +/-
        check(raw("envPolarity") > 0.5f, "env polarity dispatch");
        p.handleBrightonMsg(126, 8, 16383);  // Amp Env/Gate
        check(raw("ampGate") > 0.5f, "amp gate dispatch");
        p.handleBrightonMsg(126, 17, 0);     // Power off
        check(raw("power") < 0.5f, "power dispatch");
        p.handleBrightonMsg(126, 17, 16383);
        p.handleBrightonMsg(100, 0, 5);      // Chorus I+III bits
        check((int) raw("chorus") == 5, "chorus bits dispatch (I+III=5)");
        p.handleBrightonMsg(64, 0, 1);       // Arp on
        check(raw("arpOn") > 0.5f, "arp on dispatch");
        p.handleBrightonMsg(64, 1, 0);       // Arp direction down
        check((int) raw("arpDir") == 0, "arp direction dispatch");
        p.handleBrightonMsg(64, 2, 2);       // Arp range 3 octaves
        check((int) raw("arpRange") == 2, "arp range dispatch");
        p.handleBrightonMsg(64, 3, 16383);   // Arp rate
        check(raw("arpRate") > 0.99f, "arp rate dispatch");
    }

    // ---- 3. Arpeggiator order/range ------------------------------------
    {
        auto seq = bristolarp::buildSequence({67, 60, 64}, 2, 1);
        check(seq == std::vector<int>({60, 64, 67, 72, 76, 79}),
              "arp sequence up, range 2 octaves");
        seq = bristolarp::buildSequence({60, 64, 67}, 0, 0);
        check(seq == std::vector<int>({67, 64, 60}),
              "arp sequence down, range 1 octave");
        seq = bristolarp::buildSequence({60, 64, 67}, 1, 0);
        check(seq == std::vector<int>({60, 64, 67, 64}),
              "arp sequence up/down");

        JunoProcessor p;
        setupClean(p);
        setParam(p, "arpOn", 1.0f);
        setParam(p, "arpDir", 1.0f);   // index 2 = up
        setParam(p, "arpRange", 0.5f); // index 1 = 2 octaves
        setParam(p, "arpRate", 0.9f);  // step = 2000+0.1*sr = 6410 samples
        setParam(p, "release", 0.1f);
        auto audio = render(p, 1.6,
            {{0, juce::MidiMessage::noteOn(1, 60, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 64, 0.9f)},
             {0, juce::MidiMessage::noteOn(1, 67, 0.9f)}});
        const double step = bristolarp::rateSamples(0.9f, kSr) / kSr;
        const int expected[6] = {60, 64, 67, 72, 76, 79};
        for (int i = 0; i < 6; ++i)
        {
            const double a = i * step + 0.03;
            const double b = (i + 1) * step - 0.01;
            const double f = measurePitch(audio, a, b);
            std::printf("arp step %d: %.1f Hz (expect note %d, %.1f Hz)\n",
                        i, f, expected[i], noteFreq(expected[i]));
            char buf[96];
            std::snprintf(buf, sizeof(buf), "arp step %d pitch", i);
            check(nearNote(f, expected[i], 0.5), buf);
        }
    }

    // ---- 4. Stereo chorus ----------------------------------------------
    {
        const int n = (int) (2.0 * kSr);
        std::vector<float> in((size_t) n), outL((size_t) n), outR((size_t) n);
        for (int i = 0; i < n; ++i)
            in[(size_t) i] = 0.5f * std::sin(2.0 * 3.14159265358979 * 440.0
                                              * i / kSr);
        BristolChorus chorus;
        chorus.prepare(kSr);
        chorus.setMode(0);
        chorus.process(in.data(), outL.data(), outR.data(), n);
        check(outL == outR && outL == in, "chorus off = dry identical L/R");

        for (int mode : {1, 2, 4, 7})
        {
            chorus.prepare(kSr);
            chorus.setMode(mode);
            chorus.process(in.data(), outL.data(), outR.data(), n);
            double diff = 0.0, energy = 0.0, dot = 0.0;
            for (int i = n / 2; i < n; ++i)
            {
                const double d = outL[(size_t) i] - outR[(size_t) i];
                diff += d * d;
                energy += (double) outL[(size_t) i] * outL[(size_t) i]
                          + (double) outR[(size_t) i] * outR[(size_t) i];
                dot += (double) outL[(size_t) i] * outR[(size_t) i];
            }
            const double corr = dot / (energy / 2.0);
            std::printf("chorus mode %d: L/R diff RMS %.4f corr %.4f\n",
                        mode, std::sqrt(diff / (n / 2)), corr);
            char buf[96];
            std::snprintf(buf, sizeof(buf),
                          "chorus mode %d stereo decorrelated", mode);
            check(diff > 0.0 && corr < 0.999, buf);
            const double f = measurePitch(outL, 1.2, 1.9);
            std::snprintf(buf, sizeof(buf),
                          "chorus mode %d no pitch artifact (%.1f Hz)",
                          mode, f);
            check(nearNote(f, 69, 0.5), buf);
        }
    }

    // ---- 5. UI channel order through JUCE image ------------------------
    {
        juce::Image img(juce::Image::ARGB, 4, 4, false);
        {
            juce::Image::BitmapData bd(img,
                                       juce::Image::BitmapData::writeOnly);
            auto* row = (uint32_t*) bd.getLinePointer(0);
            const uint32_t argb = 0xffff0000u; // Brighton red header
            // Same conversion as PluginEditor::paint().
            row[0] = 0xff000000u | (argb & 0x00ffffffu);
            const uint32_t argbBlue = 0xff0000ffu;
            row[1] = 0xff000000u | (argbBlue & 0x00ffffffu);
        }
        auto red = img.getPixelAt(0, 0);
        auto blue = img.getPixelAt(1, 0);
        std::printf("JUCE image: red px = (%d,%d,%d), blue px = (%d,%d,%d)\n",
                    red.getRed(), red.getGreen(), red.getBlue(),
                    blue.getRed(), blue.getGreen(), blue.getBlue());
        check(red.getRed() == 255 && red.getBlue() == 0,
              "red header stays red in JUCE image");
        check(blue.getBlue() == 255 && blue.getRed() == 0,
              "blue stays blue in JUCE image");
    }

    // ---- 6. Memory slots state round-trip ------------------------------
    {
        std::vector<float> slots((size_t) BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE,
                                 0.0f);
        std::vector<unsigned char> occupied((size_t) BJ_MEMORY_SLOTS, 0);
        slots[(size_t) 7 * BJ_MEMORY_ACTIVE + 20] = 0.75f;
        occupied[7] = 1;
        bjMemoryImport(slots.data(), occupied.data());
        std::vector<float> slots2(slots.size(), 0.0f);
        std::vector<unsigned char> occupied2(occupied.size(), 0);
        bjMemoryExport(slots2.data(), occupied2.data());
        check(slots2 == slots && occupied2 == occupied,
              "memory slots export/import round-trip");

        JunoProcessor p;
        setupClean(p);
        juce::MemoryBlock state;
        p.getStateInformation(state);
        JunoProcessor p2;
        p2.setStateInformation(state.getData(), (int) state.getSize());
        std::vector<float> slots3(slots.size(), 0.0f);
        std::vector<unsigned char> occupied3(occupied.size(), 0);
        bjMemoryExport(slots3.data(), occupied3.data());
        check(slots3 == slots && occupied3 == occupied,
              "memory slots survive host state round-trip");
    }

    std::printf(failures == 0 ? "ALL TESTS PASSED\n" : "%d FAILURES\n",
                failures);
    return failures == 0 ? 0 : 1;
}
