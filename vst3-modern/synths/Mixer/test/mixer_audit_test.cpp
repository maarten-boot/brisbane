// mixer_audit_test.cpp — Bristol - Mixer audit.
// Every strip/bus/control: parameter -> measured DSP effect,
// plus Brighton mouse probes (dispatch -> APVTS) and named
// memory load/save. Bristol originals (brightonMixer.c panel,
// brightonMixerMemory.h names, memory/mixer/*.mem) are ground
// truth; the engine is the finished one (bristolmixer.c stub).
// Run from the synth folder: ./BristolMixerTests [bitmapRoot]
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
static char buf[256];
static void audit(const char* what, bool ok, const char* detail)
{
    ++checks;
    std::printf("AUDIT %-44s %s %s\n", what, ok ? "WORKS" : "BROKEN",
                detail);
    if (!ok)
        ++failures;
}
static constexpr double kSr = 44100.0;
static constexpr int kBlock = 512;
static constexpr double kPi = 3.14159265358979;
using MV = MixerVoice;

static void setDev(MixerProcessor& p, int i, float raw)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    if (auto* param = p.apvts.getParameter(id))
        param->setValueNotifyingHost(param->convertTo0to1(raw));
}
static float rawDev(MixerProcessor& p, int i)
{
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    return p.apvts.getRawParameterValue(id)->load();
}
static void defaults(MixerProcessor& p)
{
    for (int i = 0; i < MV::kDevices; ++i)
        setDev(p, i, MV::defaultDevice(i));
    p.requestPanic();
}
// Render stereo input (sine L/R or burst) -> stereo output.
struct Stereo { std::vector<float> l, r; };
static Stereo render(MixerProcessor& p, double seconds,
                     double hzL = 440.0, double hzR = 440.0,
                     float ampL = 0.5f, float ampR = 0.5f,
                     int burst = 0)
{
    const int total = (int) (seconds * kSr);
    Stereo out;
    out.l.reserve((size_t) total);
    out.r.reserve((size_t) total);
    int pos = 0;
    uint32_t rng = 22222;
    while (pos < total)
    {
        const int n = std::min(kBlock, total - pos);
        juce::AudioBuffer<float> buffer(2, n);
        for (int i = 0; i < n; ++i)
        {
            double t = (pos + i) / kSr;
            float env = 1.0f;
            if (burst == 1) // loud 0.15s, quiet after
                env = t < 0.15 ? 1.0f : 0.08f;
            else if (burst == 2) // quiet, loud, quiet
                env = (t > 0.2 && t < 0.45) ? 1.0f : 0.08f;
            float noise = 0.0f;
            if (hzL < 0)
            {
                rng = rng * 1664525u + 1013904223u;
                noise = ((float) (rng >> 9) / 8388608.0f - 1.0f);
            }
            buffer.setSample(0, i, hzL < 0 ? noise * ampL * env
                : ampL * env * (float) std::sin(2 * kPi * hzL * t));
            buffer.setSample(1, i, hzR < 0 ? noise * ampR * env
                : ampR * env * (float) std::sin(2 * kPi * hzR * t));
        }
        juce::MidiBuffer midi;
        p.processBlock(buffer, midi);
        out.l.insert(out.l.end(), buffer.getReadPointer(0),
                     buffer.getReadPointer(0) + n);
        out.r.insert(out.r.end(), buffer.getReadPointer(1),
                     buffer.getReadPointer(1) + n);
        pos += n;
    }
    return out;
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
static double diffRms(const std::vector<float>& a,
                      const std::vector<float>& b, double t0, double t1)
{
    const int i0 = (int) (t0 * kSr);
    const int i1 = std::min({(int) a.size(), (int) b.size(),
                             (int) (t1 * kSr)});
    if (i1 <= i0) return 0.0;
    double s = 0.0;
    for (int i = i0; i < i1; ++i)
    {
        double d = a[(size_t) i] - b[(size_t) i];
        s += d * d;
    }
    return std::sqrt(s / (i1 - i0));
}
// One strip audible, everything else parked.
static void soloStrip(MixerProcessor& p, int chan, int input = 0)
{
    defaults(p);
    for (int c = 0; c < 16; ++c)
    {
        setDev(p, MV::chanIndex(c, MV::kVol), 0.0f);
        for (int k = 0; k < 16; ++k)
            setDev(p, MV::chanIndex(c, k), k == input ? 1.01f : 0.0f);
    }
    setDev(p, MV::chanIndex(chan, MV::kVol), 1.0f);
    setDev(p, MV::chanIndex(chan, MV::kPan), 0.5f);
    p.requestPanic();
}

static void* g_win = nullptr;
static MixerProcessor* g_proc = nullptr;
static void brightonCb(int c, int o, int v)
{
    if (g_proc) g_proc->handleBrightonMsg(c, o, v);
}
static void clickXY(int x, int y)
{
    bjMouse(g_win, 0, x, y, 1);
    bjMouse(g_win, 1, x, y, 1);
}
static void arcDrag(int cx, int cy, int r)
{
    // Brighton rotary knobs are angular: sweep around centre.
    bjMouse(g_win, 0, cx, cy - r, 1);
    for (int i = 1; i <= 12; ++i)
    {
        double a = -kPi / 2 + i * (kPi / 12.0);
        bjMouse(g_win, 2, cx + (int) (r * std::cos(a)),
                cy + (int) (r * std::sin(a)), 1);
    }
    bjMouse(g_win, 1, cx, cy + r, 1);
}
static void dragXY(int x, int y, int dx, int dy)
{
    bjMouse(g_win, 0, x, y, 1);
    for (int i = 1; i <= 8; ++i)
        bjMouse(g_win, 2, x + dx * i / 8, y + dy * i / 8, 1);
    bjMouse(g_win, 1, x + dx, y + dy, 1);
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const char* bitmapRoot = argc > 1 ? argv[1] : ".";
    MixerProcessor proc;
    g_proc = &proc;
    proc.setPlayConfigDetails(2, 2, kSr, kBlock);
    proc.prepareToPlay(kSr, kBlock);

    // --- Bitmap manifest vs BinaryData (grey-screen guard) ----
    {
        int ok = 0;
        const int total = (int) (sizeof(kBjBitmaps) / sizeof(kBjBitmaps[0]));
        for (const auto& b : kBjBitmaps)
        {
            int size = 0;
            const char* data = BinaryData::getNamedResource(b.symbol, size);
            if (data != nullptr && size > 0)
                ++ok;
            else
                std::printf("  missing bitmap symbol %s (%s)\n",
                            b.symbol, b.relPath);
        }
        std::snprintf(buf, sizeof(buf), "%d/%d symbols in BinaryData",
                      ok, total);
        audit("bitmap manifest == BinaryData", ok == total, buf);
    }
    // --- Defaults: stereo pass-through, master gain -------------
    {
        defaults(proc);
        auto x = render(proc, 0.5, 440, 880, 0.5f, 0.25f);
        double rl = rms(x.l, 0.1, 0.45), rr = rms(x.r, 0.1, 0.45);
        std::snprintf(buf, sizeof(buf),
                      "rmsL=%.4f (0.354 exp) rmsR=%.4f (0.177 exp)", rl, rr);
        audit("defaults stereo pass-through",
              std::abs(rl - 0.3536) < 0.01 && std::abs(rr - 0.1768) < 0.01,
              buf);
        setDev(proc, 0, 0.25f);
        x = render(proc, 0.5);
        double half = rms(x.l, 0.1, 0.45);
        setDev(proc, 0, 0.0f);
        x = render(proc, 0.5);
        double zero = rms(x.l, 0.1, 0.45);
        std::snprintf(buf, sizeof(buf), "master .25 rms=%.4f 0 rms=%.5f",
                      half, zero);
        audit("master gain knob", half > 0.12 && half < 0.24
              && zero < 0.001, buf);
    }
    // --- Every strip audible; input/output routing --------------
    for (int c = 0; c < 16; ++c)
    {
        soloStrip(proc, c, 0);
        auto x = render(proc, 0.4, 440, 440, 0.5f, 0.0f);
        char name[64];
        std::snprintf(name, sizeof(name), "strip %d audible (in L)", c + 1);
        std::snprintf(buf, sizeof(buf), "rmsL=%.4f rmsR=%.4f",
                      rms(x.l, 0.1, 0.35), rms(x.r, 0.1, 0.35));
        audit(name, rms(x.l, 0.1, 0.35) > 0.15, buf);
    }
    {
        soloStrip(proc, 2, 1); // input R
        auto x = render(proc, 0.4, 440, 440, 0.0f, 0.5f);
        std::snprintf(buf, sizeof(buf), "rms=%.4f", rms(x.l, 0.1, 0.35));
        audit("input select R", rms(x.l, 0.1, 0.35) > 0.15, buf);
        soloStrip(proc, 2, 5); // reserved input: silent in stereo
        x = render(proc, 0.4);
        std::snprintf(buf, sizeof(buf), "rms=%.5f", rms(x.l, 0.1, 0.35));
        audit("input select 6 reserved silent",
              rms(x.l, 0.1, 0.35) < 0.001, buf);
        soloStrip(proc, 0, 0);
        setDev(proc, MV::chanIndex(0, MV::kOutSelect), 0.0f);
        x = render(proc, 0.4);
        std::snprintf(buf, sizeof(buf), "rmsL=%.5f rmsR=%.4f",
                      rms(x.l, 0.1, 0.35), rms(x.r, 0.1, 0.35));
        audit("output select L off", rms(x.l, 0.1, 0.35) < 0.001
              && rms(x.r, 0.1, 0.35) > 0.15, buf);
        setDev(proc, MV::chanIndex(0, MV::kOutSelect + 1), 0.0f);
        x = render(proc, 0.4);
        audit("output select both off silent",
              rms(x.r, 0.1, 0.35) < 0.001, buf);
    }
    // --- Strip controls (strip 1, then spot-check all strips) ---
    {
        auto base = [&]() {
            soloStrip(proc, 0, 0);
            return render(proc, 0.4);
        };
        auto xb = base();
        double rb = rms(xb.l, 0.1, 0.35);
        struct { const char* name; int dev; float v; int dir; } tests[] = {
            {"gain knob up", MV::kGain, 1.0f, 1},
            {"gain knob down", MV::kGain, 0.0f, -1},
            {"vol fader down", MV::kVol, 0.25f, -1},
            {"pan left", MV::kPan, 0.0f, 1},
            {"mute", MV::kMute, 1.0f, -1},
            {"boost", MV::kBoost, 1.0f, 1},
        };
        for (auto& t : tests)
        {
            soloStrip(proc, 0, 0);
            setDev(proc, MV::chanIndex(0, t.dev), t.v);
            auto x = render(proc, 0.4);
            double r = rms(x.l, 0.1, 0.35);
            std::snprintf(buf, sizeof(buf), "rms %.4f -> %.4f", rb, r);
            audit(t.name, t.dir > 0 ? r > rb * 1.2 : r < rb * 0.6, buf);
        }
        // Solo: strip2 solo mutes strip1.
        defaults(proc);
        setDev(proc, MV::chanIndex(1, MV::kSolo), 1.0f);
        auto x = render(proc, 0.4, 440, 440, 0.5f, 0.0f);
        std::snprintf(buf, sizeof(buf), "rmsL=%.5f", rms(x.l, 0.1, 0.35));
        audit("solo mutes other strips", rms(x.l, 0.1, 0.35) < 0.001, buf);
        // Every strip: gain + pan + mute measured.
        int okCount = 0;
        for (int c = 0; c < 16; ++c)
        {
            soloStrip(proc, c, 0);
            double r0 = rms(render(proc, 0.3).l, 0.08, 0.25);
            setDev(proc, MV::chanIndex(c, MV::kGain), 1.0f);
            double r1 = rms(render(proc, 0.3).l, 0.08, 0.25);
            setDev(proc, MV::chanIndex(c, MV::kMute), 1.0f);
            double r2 = rms(render(proc, 0.3).l, 0.08, 0.25);
            if (r1 > r0 * 1.5 && r2 < 0.001)
                ++okCount;
        }
        std::snprintf(buf, sizeof(buf), "%d/16 strips gain+mute", okCount);
        audit("all strips gain/mute", okCount == 16, buf);
    }
    // --- EQ + filter select --------------------------------------
    {
        struct { const char* name; double hz; int dev; float v; int dir; }
        eq[] = {
            {"bass boost 60Hz", 60, MV::kBass, 1.0f, 1},
            {"bass cut 60Hz", 60, MV::kBass, 0.0f, -1},
            {"mid boost 1kHz", 1000, MV::kMid, 1.0f, 1},
            {"mid cut 1kHz", 1000, MV::kMid, 0.0f, -1},
            {"treble boost 8kHz", 8000, MV::kTreble, 1.0f, 1},
            {"treble cut 8kHz", 8000, MV::kTreble, 0.0f, -1},
        };
        for (auto& t : eq)
        {
            soloStrip(proc, 0, 0);
            double r0 = rms(render(proc, 0.5, t.hz, t.hz).l, 0.15, 0.45);
            setDev(proc, MV::chanIndex(0, t.dev), t.v);
            double r1 = rms(render(proc, 0.5, t.hz, t.hz).l, 0.15, 0.45);
            std::snprintf(buf, sizeof(buf), "rms %.4f -> %.4f", r0, r1);
            audit(t.name, t.dir > 0 ? r1 > r0 * 1.3 : r1 < r0 * 0.75, buf);
        }
        // Freq knobs move the shelf corner.
        soloStrip(proc, 0, 0);
        setDev(proc, MV::chanIndex(0, MV::kBass), 1.0f);
        setDev(proc, MV::chanIndex(0, MV::kBFreq), 0.0f);
        double lo = rms(render(proc, 0.5, 400, 400).l, 0.15, 0.45);
        setDev(proc, MV::chanIndex(0, MV::kBFreq), 1.0f);
        double hi = rms(render(proc, 0.5, 400, 400).l, 0.15, 0.45);
        std::snprintf(buf, sizeof(buf), "400Hz rms bFreq0=%.4f bFreq1=%.4f",
                      lo, hi);
        audit("bass freq knob", hi > lo * 1.15, buf);
        soloStrip(proc, 0, 0);
        setDev(proc, MV::chanIndex(0, MV::kTreble), 1.0f);
        setDev(proc, MV::chanIndex(0, MV::kTFreq), 1.0f);
        lo = rms(render(proc, 0.5, 2000, 2000).l, 0.15, 0.45);
        setDev(proc, MV::chanIndex(0, MV::kTFreq), 0.0f);
        hi = rms(render(proc, 0.5, 2000, 2000).l, 0.15, 0.45);
        std::snprintf(buf, sizeof(buf), "2kHz rms tFreq1=%.4f tFreq0=%.4f",
                      lo, hi);
        audit("treble freq knob", hi > lo * 1.15, buf);
        // Filter select LP/HP/BP.
        const char* fn[3] = {"filter lowpass", "filter highpass",
                             "filter bandpass"};
        double fh[3] = {8000, 60, 60};
        for (int f = 1; f <= 3; ++f)
        {
            soloStrip(proc, 0, 0);
            setDev(proc, MV::chanIndex(0, MV::kTFreq), 0.0f);
            setDev(proc, MV::chanIndex(0, MV::kBFreq), 1.0f);
            double r0 = rms(render(proc, 0.5, fh[f - 1], fh[f - 1]).l,
                            0.15, 0.45);
            for (int k = 0; k < 4; ++k)
                setDev(proc, MV::chanIndex(0, MV::kFiltSelect + k),
                       k == f ? 1.01f : 0.0f);
            double r1 = rms(render(proc, 0.5, fh[f - 1], fh[f - 1]).l,
                            0.15, 0.45);
            std::snprintf(buf, sizeof(buf), "rms %.4f -> %.4f", r0, r1);
            audit(fn[f - 1], r1 < r0 * 0.6, buf);
        }
    }
    // --- Dynamics -------------------------------------------------
    {
        const char* dn[3] = {"dynamics compressor", "dynamics gate",
                             "dynamics limiter"};
        for (int d = 0; d < 3; ++d)
        {
            soloStrip(proc, 0, 0);
            auto x0 = render(proc, 0.8, 440, 440, 0.9f, 0.9f, 2);
            for (int k = 0; k < 3; ++k)
                setDev(proc, MV::chanIndex(0, MV::kDynSelect + k),
                       k == d ? 1.01f : 0.0f);
            setDev(proc, MV::chanIndex(0, MV::kDynSens), 0.85f);
            setDev(proc, MV::chanIndex(0, MV::kDynSus), 0.9f);
            auto x1 = render(proc, 0.8, 440, 440, 0.9f, 0.9f, 2);
            double diff = diffRms(x0.l, x1.l, 0.05, 0.75);
            std::snprintf(buf, sizeof(buf), "diffRms=%.4f loud %.3f->%.3f",
                          diff, rms(x0.l, 0.3, 0.42), rms(x1.l, 0.3, 0.42));
            audit(dn[d], diff > 0.02, buf);
        }
        // Each dynamics knob changes the result (compressor+gate).
        struct { const char* name; int dyn; int dev; float a, b; } dk[] = {
            {"dyn sens knob", 0, MV::kDynSens, 0.1f, 0.95f},
            {"dyn attack knob", 0, MV::kDynAtt, 0.0f, 1.0f},
            {"dyn decay knob", 1, MV::kDynDec, 0.0f, 1.0f},
            {"dyn sustain knob", 0, MV::kDynSus, 0.0f, 1.0f},
            {"dyn release knob", 0, MV::kDynRel, 0.0f, 1.0f},
        };
        for (auto& t : dk)
        {
            auto run = [&](float v) {
                soloStrip(proc, 0, 0);
                for (int k = 0; k < 3; ++k)
                    setDev(proc, MV::chanIndex(0, MV::kDynSelect + k),
                           k == t.dyn ? 1.01f : 0.0f);
                setDev(proc, MV::chanIndex(0, MV::kDynSens), 0.85f);
                setDev(proc, MV::chanIndex(0, MV::kDynSus), 0.9f);
                setDev(proc, MV::chanIndex(0, t.dev), v);
                return render(proc, 0.9, 440, 440, 0.9f, 0.9f, 2);
            };
            auto xa = run(t.a);
            auto xb = run(t.b);
            double diff = diffRms(xa.l, xb.l, 0.05, 0.85);
            std::snprintf(buf, sizeof(buf), "diffRms=%.4f", diff);
            audit(t.name, diff > 0.005, buf);
        }
    }
    // --- FX insert: every algorithm + AMT/SPD/DPT ------------------
    {
        const char* fx[7] = {"reverb", "echo", "chorus", "flanger",
                             "tremolo", "vibrato", "delay"};
        for (int a = 0; a < 7; ++a)
        {
            auto run = [&](float amt, float spd, float dpt) {
                soloStrip(proc, 0, 0);
                for (int k = 0; k < 7; ++k)
                    setDev(proc, MV::chanIndex(0, MV::kFxSelect + k),
                           k == a ? 1.01f : 0.0f);
                setDev(proc, MV::chanIndex(0, MV::kFxVol), amt);
                setDev(proc, MV::chanIndex(0, MV::kFxSpd), spd);
                setDev(proc, MV::chanIndex(0, MV::kFxDpt), dpt);
                // Burst then silence: tails/modulation audible.
                return render(proc, 1.2, 440, 440, 0.6f, 0.6f, 1);
            };
            auto dry = run(0.0f, 0.5f, 0.6f);
            auto wet = run(0.9f, 0.5f, 0.6f);
            auto spd = run(0.9f, 0.95f, 0.6f);
            auto dpt = run(0.9f, 0.5f, 0.05f);
            char name[64];
            std::snprintf(name, sizeof(name), "fx insert %s", fx[a]);
            double dWet = diffRms(dry.l, wet.l, 0.05, 1.1);
            double dSpd = diffRms(wet.l, spd.l, 0.05, 1.1);
            double dDpt = diffRms(wet.l, dpt.l, 0.05, 1.1);
            std::snprintf(buf, sizeof(buf),
                          "amtDiff=%.4f spdDiff=%.4f dptDiff=%.4f",
                          dWet, dSpd, dDpt);
            audit(name, dWet > 0.01 && dSpd > 0.003 && dDpt > 0.003,
                  buf);
        }
    }
    // --- Sends + FX busses -----------------------------------------
    for (int b = 0; b < 8; ++b)
    {
        soloStrip(proc, 0, 0);
        setDev(proc, MV::chanIndex(0, MV::kVol), 0.0f); // send only
        if (b < 4)
        {
            setDev(proc, MV::chanIndex(0, MV::kPreSend), 1.0f);
            for (int k = 0; k < 4; ++k)
                setDev(proc, MV::chanIndex(0, MV::kPreSelect + k),
                       k == b ? 1.0f : 0.0f);
        }
        else
        {
            setDev(proc, MV::chanIndex(0, MV::kPostSend), 1.0f);
            for (int k = 0; k < 4; ++k)
                setDev(proc, MV::chanIndex(0, MV::kPostSelect + k),
                       k == b - 4 ? 1.0f : 0.0f);
        }
        auto x = render(proc, 0.4);
        char name[64];
        std::snprintf(name, sizeof(name), "%s bus %d send audible",
                      b < 4 ? "pre" : "post", (b % 4) + 1);
        std::snprintf(buf, sizeof(buf), "rmsL=%.4f", rms(x.l, 0.1, 0.35));
        audit(name, rms(x.l, 0.1, 0.35) > 0.05, buf);
    }
    {
        // Pre tap ignores EQ cut, post tap follows it.
        auto run = [&](bool pre) {
            soloStrip(proc, 0, 0);
            setDev(proc, MV::chanIndex(0, MV::kVol), 0.0f);
            setDev(proc, MV::chanIndex(0, MV::kBass), 0.0f);
            if (pre)
            {
                setDev(proc, MV::chanIndex(0, MV::kPreSend), 1.0f);
                for (int k = 0; k < 4; ++k)
                    setDev(proc, MV::chanIndex(0, MV::kPreSelect + k),
                           k == 0 ? 1.0f : 0.0f);
            }
            else
            {
                setDev(proc, MV::chanIndex(0, MV::kPostSend), 1.0f);
                for (int k = 0; k < 4; ++k)
                    setDev(proc, MV::chanIndex(0, MV::kPostSelect + k),
                           k == 0 ? 1.0f : 0.0f);
            }
            return rms(render(proc, 0.5, 60, 60).l, 0.15, 0.45);
        };
        double rPre = run(true), rPost = run(false);
        std::snprintf(buf, sizeof(buf), "60Hz pre=%.4f post=%.4f",
                      rPre, rPost);
        audit("pre/post send tap point", rPre > rPost * 1.5, buf);
        // Bus knobs + algorithm + output select (bus PRE1).
        auto busRun = [&]() {
            soloStrip(proc, 0, 0);
            setDev(proc, MV::chanIndex(0, MV::kVol), 0.0f);
            setDev(proc, MV::chanIndex(0, MV::kPreSend), 1.0f);
            for (int k = 0; k < 4; ++k)
                setDev(proc, MV::chanIndex(0, MV::kPreSelect + k),
                       k == 0 ? 1.0f : 0.0f);
        };
        busRun();
        double rb = rms(render(proc, 0.4).l, 0.1, 0.35);
        struct { const char* name; int dev; float v; int dir; } bk[] = {
            {"bus input gain", MV::kBusIGain, 1.0f, 1},
            {"bus gain", MV::kBusGain, 0.0f, -1},
            {"bus pan left", MV::kBusPan, 0.0f, 1},
        };
        for (auto& t : bk)
        {
            busRun();
            setDev(proc, MV::busIndex(0, t.dev), t.v);
            double r = rms(render(proc, 0.4).l, 0.1, 0.35);
            std::snprintf(buf, sizeof(buf), "rms %.4f -> %.4f", rb, r);
            audit(t.name, t.dir > 0 ? r > rb * 1.2 : r < rb * 0.5, buf);
        }
        busRun();
        setDev(proc, MV::busIndex(0, MV::kBusOut), 0.0f);
        auto x = render(proc, 0.4);
        audit("bus output L off", rms(x.l, 0.1, 0.35) < 0.001
              && rms(x.r, 0.1, 0.35) > 0.05, buf);
        // Bus FX algorithms 1..7 + SPD/DPT/M.
        const char* fx[7] = {"reverb", "echo", "chorus", "flanger",
                             "tremolo", "vibrato", "delay"};
        for (int a = 1; a <= 7; ++a)
        {
            auto run = [&](float m, float spd, float dpt) {
                busRun();
                for (int k = 0; k < 8; ++k)
                    setDev(proc, MV::busIndex(0, MV::kBusAlgo + k),
                           k == a ? 1.01f : 0.0f);
                setDev(proc, MV::busIndex(0, MV::kBusM), m);
                setDev(proc, MV::busIndex(0, MV::kBusSpd), spd);
                setDev(proc, MV::busIndex(0, MV::kBusDpt), dpt);
                return render(proc, 1.2, 440, 440, 0.6f, 0.6f, 1);
            };
            auto dry = run(0.0f, 0.5f, 0.6f);
            auto wet = run(0.9f, 0.5f, 0.6f);
            auto spd = run(0.9f, 0.95f, 0.6f);
            auto dpt = run(0.9f, 0.5f, 0.05f);
            char name[64];
            std::snprintf(name, sizeof(name), "bus fx %s", fx[a - 1]);
            double dWet = diffRms(dry.l, wet.l, 0.05, 1.1);
            double dSpd = diffRms(wet.l, spd.l, 0.05, 1.1);
            double dDpt = diffRms(wet.l, dpt.l, 0.05, 1.1);
            std::snprintf(buf, sizeof(buf),
                          "mDiff=%.4f spdDiff=%.4f dptDiff=%.4f",
                          dWet, dSpd, dDpt);
            audit(name, dWet > 0.01 && dSpd > 0.003 && dDpt > 0.003,
                  buf);
        }
    }
    // --- Stereo busses ----------------------------------------------
    for (int v = 0; v < 4; ++v)
    {
        soloStrip(proc, 0, 0);
        setDev(proc, MV::chanIndex(0, MV::kOutSelect), 0.0f);
        setDev(proc, MV::chanIndex(0, MV::kOutSelect + 1), 0.0f);
        for (int k = 0; k < 4; ++k)
            setDev(proc, MV::chanIndex(0, MV::kStereoBus + k),
                   k == v ? 1.01f : 0.0f);
        setDev(proc, MV::vbusIndex(v, 1), 1.0f);
        setDev(proc, MV::vbusIndex(v, 2), 1.0f);
        auto x = render(proc, 0.4);
        char name[64];
        std::snprintf(name, sizeof(name), "stereo bus %d audible", v + 1);
        std::snprintf(buf, sizeof(buf), "rmsL=%.4f rmsR=%.4f",
                      rms(x.l, 0.1, 0.35), rms(x.r, 0.1, 0.35));
        audit(name, rms(x.l, 0.1, 0.35) > 0.1
              && rms(x.r, 0.1, 0.35) > 0.1, buf);
    }
    {
        soloStrip(proc, 0, 0);
        setDev(proc, MV::chanIndex(0, MV::kOutSelect), 0.0f);
        setDev(proc, MV::chanIndex(0, MV::kOutSelect + 1), 0.0f);
        setDev(proc, MV::vbusIndex(0, 1), 1.0f);
        setDev(proc, MV::vbusIndex(0, 2), 0.0f);
        auto x = render(proc, 0.4);
        std::snprintf(buf, sizeof(buf), "rmsL=%.4f rmsR=%.5f",
                      rms(x.l, 0.1, 0.35), rms(x.r, 0.1, 0.35));
        audit("stereo bus L/R faders", rms(x.l, 0.1, 0.35) > 0.1
              && rms(x.r, 0.1, 0.35) < 0.001, buf);
        setDev(proc, MV::vbusIndex(0, 2), 1.0f);
        setDev(proc, MV::vbusIndex(0, 0), 0.0f); // pan/balance left
        x = render(proc, 0.4);
        std::snprintf(buf, sizeof(buf), "rmsL=%.4f rmsR=%.5f",
                      rms(x.l, 0.1, 0.35), rms(x.r, 0.1, 0.35));
        audit("stereo bus pan knob", rms(x.l, 0.1, 0.35) > 0.1
              && rms(x.r, 0.1, 0.35) < 0.001, buf);
    }
    // --- Brighton panel creation ------------------------------------
    defaults(proc);
    bjSetMidiCallback(&brightonCb);
    bjInitSynth();
    proc.syncingToGui = true;
    g_win = bjCreate(bitmapRoot);
    proc.syncingToGui = false;
    audit("brighton panel create", g_win != nullptr,
          g_win ? "965x720 mixApp" : "bjCreate failed");
    if (g_win == nullptr)
    {
        std::printf("AUDIT SUMMARY %d/%d passed\n", checks - failures,
                    checks);
        return 1;
    }
    {
        int w = 0, h = 0;
        const uint32_t* fb = bjFramebuffer(&w, &h);
        long nonzero = 0;
        for (int i = 0; i < w * h; ++i)
            if (fb[i] & 0x00ffffffu)
                ++nonzero;
        std::snprintf(buf, sizeof(buf), "%dx%d nonzero=%ld", w, h, nonzero);
        audit("panel framebuffer painted",
              w == 965 && h == 720 && nonzero > 200000, buf);
        // Dump framebuffer for visual check.
        if (FILE* f = std::fopen("panel.ppm", "wb"))
        {
            std::fprintf(f, "P6\n%d %d\n255\n", w, h);
            for (int i = 0; i < w * h; ++i)
            {
                unsigned char rgb[3] = {
                    (unsigned char) (fb[i] >> 16),
                    (unsigned char) (fb[i] >> 8),
                    (unsigned char) fb[i]};
                std::fwrite(rgb, 1, 3, f);
            }
            std::fclose(f);
        }
    }
    // --- Mouse probes ------------------------------------------------
    // Geometry: channel panel c x=(24+44c)*0.965 px, w=38.6;
    // function panel x=702.5 w=239.3 y=2.9 h=169.9; bus panel
    // x=702.5 w=239.3 y=175.7 h=541.4. Device centres are
    // panel origin + rel/1000 * panel size.
    {
        // Master gain knob: function dev0 centre rel (875,200).
        proc.syncingToGui = true;
        bjSetDevicePanel(g_win, 2, 0, 0.5f);
        proc.syncingToGui = false;
        setDev(proc, 0, 0.5f);
        dragXY(912, 37, 0, -30);
        std::snprintf(buf, sizeof(buf), "master 0.5 -> %.3f",
                      rawDev(proc, 0));
        audit("mouse master gain knob",
              std::abs(rawDev(proc, 0) - 0.5f) > 0.02f, buf);
        // Channel 1 gain knob: dev38 centre rel (500,66) in
        // panel 4 (x 23.2..61.8, y 2.9..716.9).
        defaults(proc);
        proc.syncingToGui = true;
        bjSetDevicePanel(g_win, 4, MV::kGain, 0.5f);
        proc.syncingToGui = false;
        arcDrag(42, 42, 7);
        std::snprintf(buf, sizeof(buf), "ch1 gain 0.5 -> %.3f",
                      rawDev(proc, MV::chanIndex(0, MV::kGain)));
        audit("mouse ch1 gain knob",
              std::abs(rawDev(proc, MV::chanIndex(0, MV::kGain))
                       - 0.5f) > 0.02f, buf);
        // Channel 1 volume fader: dev78 centre rel (505,854).
        proc.syncingToGui = true;
        bjSetDevicePanel(g_win, 4, MV::kVol, 0.5f);
        proc.syncingToGui = false;
        setDev(proc, MV::chanIndex(0, MV::kVol), 0.5f);
        dragXY(43, 612, 0, -60);
        std::snprintf(buf, sizeof(buf), "ch1 vol 0.5 -> %.3f",
                      rawDev(proc, MV::chanIndex(0, MV::kVol)));
        audit("mouse ch1 volume fader",
              std::abs(rawDev(proc, MV::chanIndex(0, MV::kVol))
                       - 0.5f) > 0.02f, buf);
        // Channel 1 mute button: dev55 rel (75,675) size 225x11
        // centre (187,680) -> x=30, y=489.
        defaults(proc);
        clickXY(30, 489);
        std::snprintf(buf, sizeof(buf), "ch1 mute=%.2f",
                      rawDev(proc, MV::chanIndex(0, MV::kMute)));
        audit("mouse ch1 mute button",
              rawDev(proc, MV::chanIndex(0, MV::kMute)) > 0.5f, buf);
        clickXY(30, 489);
        // Channel 2 input select button 1 (dev0): panel 5 x=65.6,
        // dev0 centre rel (142,7) -> x=71, y=8.
        clickXY(71, 8);
        std::snprintf(buf, sizeof(buf), "ch2 in1=%.2f in2=%.2f",
                      rawDev(proc, MV::chanIndex(1, 0)),
                      rawDev(proc, MV::chanIndex(1, 1)));
        audit("mouse ch2 input select",
              rawDev(proc, MV::chanIndex(1, 0)) > 0.5f, buf);
        // Bus PRE1 input gain knob: bus dev0 centre rel (150,46)
        // in bus panel -> x=738, y=201.
        proc.syncingToGui = true;
        bjSetDevicePanel(g_win, 3, 0, 0.5f);
        proc.syncingToGui = false;
        setDev(proc, MV::busIndex(0, 0), 0.5f);
        arcDrag(738, 193, 8);
        std::snprintf(buf, sizeof(buf), "pre1 igain 0.5 -> %.3f",
                      rawDev(proc, MV::busIndex(0, 0)));
        audit("mouse pre1 bus igain knob",
              std::abs(rawDev(proc, MV::busIndex(0, 0)) - 0.5f) > 0.02f,
              buf);
        // Menu page button (function dev1 centre rel (33,470)
        // -> x=710, y=83): no crash, framebuffer changes.
        int w = 0, h = 0;
        const uint32_t* fb = bjFramebuffer(&w, &h);
        std::vector<uint32_t> before(fb, fb + w * h);
        clickXY(710, 83);
        long changed = 0;
        for (int i = 0; i < w * h; ++i)
            if (fb[i] != before[(size_t) i])
                ++changed;
        std::snprintf(buf, sizeof(buf), "changed px=%ld", changed);
        audit("mouse menu button", changed > 100, buf);
    }
    // --- Named memories ----------------------------------------------
    {
        defaults(proc);
        // Next-memory button (function dev25 centre rel (973,943)
        // -> x=935, y=163) loads factory default/default.mem:
        // every channel knob is 0 in the original file.
        clickXY(935, 163);
        float g = rawDev(proc, MV::chanIndex(0, MV::kGain));
        float vb = rawDev(proc, MV::vbusIndex(0, 0));
        std::snprintf(buf, sizeof(buf),
                      "ch1 gain=%.3f (0 exp) vbus1 pan=%.3f (0.49 exp)",
                      g, vb);
        audit("memory next loads factory default",
              g < 0.01f && std::abs(vb - 0.4895f) < 0.02f, buf);
        // Prev-memory button (dev24, x=920) loads chorus.mem:
        // vbus1 left fader = 1.
        clickXY(920, 163);
        float vl = rawDev(proc, MV::vbusIndex(0, 1));
        std::snprintf(buf, sizeof(buf), "vbus1 left=%.3f (1 exp)", vl);
        audit("memory prev loads factory chorus", vl > 0.9f, buf);
        // Save/recall via the shim memory API (menu Save path):
        // set ch1 gain on the panel, save as "audit", change,
        // load, value returns.
        defaults(proc);
        bjSetDevicePanel(g_win, 4, MV::kGain, 0.123f);
        char auditName[] = "audit";
        int saveRc = bjMixerSaveMemory(auditName);
        std::snprintf(buf, sizeof(buf), "saveRc=%d gain=%.3f", saveRc,
                      rawDev(proc, MV::chanIndex(0, MV::kGain)));
        audit("memory save api", saveRc == 0, buf);
        bjSetDevicePanel(g_win, 4, MV::kGain, 0.9f);
        int loadRc = bjMixerLoadMemory(auditName);
        std::snprintf(buf, sizeof(buf), "loadRc=%d gain=%.3f (0.123 exp)",
                      loadRc, rawDev(proc, MV::chanIndex(0, MV::kGain)));
        audit("memory recall audit",
              loadRc == 0
                  && std::abs(rawDev(proc, MV::chanIndex(0, MV::kGain))
                              - 0.123f) < 0.02f,
              buf);
        // Unknown memory: load fails, params unchanged.
        float before = rawDev(proc, MV::chanIndex(0, MV::kGain));
        char noName[] = "nosuchmem";
        int rc = bjMixerLoadMemory(noName);
        std::snprintf(buf, sizeof(buf), "rc=%d gain %.3f -> %.3f", rc,
                      before, rawDev(proc, MV::chanIndex(0, MV::kGain)));
        audit("memory unknown name rejected",
              rc != 0
                  && std::abs(rawDev(proc, MV::chanIndex(0, MV::kGain))
                              - before) < 0.001f,
              buf);
        // Persistence through host state.
        juce::MemoryBlock state;
        proc.getStateInformation(state);
        MixerProcessor proc2;
        proc2.setPlayConfigDetails(2, 2, kSr, kBlock);
        proc2.prepareToPlay(kSr, kBlock);
        proc2.setStateInformation(state.getData(), (int) state.getSize());
        std::snprintf(buf, sizeof(buf), "ch1 gain=%.3f exportSize=%d",
                      rawDev(proc2, MV::chanIndex(0, MV::kGain)),
                      bjMixerMemExportSize());
        audit("state persistence",
              std::abs(rawDev(proc2, MV::chanIndex(0, MV::kGain))
                       - 0.123f) < 0.02f
                  && bjMixerMemExportSize() > 1000,
              buf);
        defaults(proc);
    }
    std::printf("AUDIT SUMMARY %d/%d passed\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
