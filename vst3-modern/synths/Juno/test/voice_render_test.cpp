/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// Native render test: JunoVoice notes A4 and A5 -> level and pitch.
// Brisbane G17: the porter wrote this against early invented voice
// defaults (saw, open filter). Fix round 3 set the defaults to Bristol's
// juno0.mem (pulse + sub, resonance 0.95, cutoff 0), where counting zero
// crossings measures filter ringing, not pitch. The test now sets a clean
// saw patch itself, checks two notes (pitch tracking, pitch = 0.5 + (note -
// 69) / 120 as in PluginProcessor.cpp) and prints a RESULT line for
// run-audit-tests.sh (T-V12).
#include "../voice/voices/juno_voice.h"
#include <cmath>
#include <cstdio>
#include <vector>

static int check(const char* name, float pitch, double expectHz)
{
    JunoVoice v;
    v.setSampleRate(44100.0);
    JunoVoice::Params p;
    p.saw = 1;
    p.pulse = 0;
    p.subLevel = 0.0f;
    p.noiseLevel = 0.0f;
    p.cutoff = 1.0f;
    p.resonance = 0.0f;
    p.envAmt = 0.0f;
    p.lfoAmt = 0.0f;
    p.dcoLfoMod = 0.0f;
    p.attack = 0.0f;
    p.sustain = 1.0f;
    p.level = 0.8f;
    v.update(p);
    const int N = 44100;
    std::vector<float> gate(N, 1.0f), trig(N, 0.0f), pv(N, pitch), out(N, 0.0f);
    trig[0] = 1.0f;
    v.render(gate.data(), trig.data(), pv.data(), N, out.data());
    double sumsq = 0;
    int crossings = 0;
    float peak = 0;
    for (int i = N / 2; i < N; ++i)
    {
        sumsq += (double) out[i] * out[i];
        if (std::abs(out[i]) > peak)
        {
            peak = std::abs(out[i]);
        }
        if (out[i - 1] <= 0 && out[i] > 0)
        {
            crossings++;
        }
    }
    const double rms = std::sqrt(sumsq / (N / 2));
    const double freq = crossings * 2.0; // crossings in 0.5 s
    const bool ok = rms > 0.01 && std::isfinite(rms) && std::abs(freq - expectHz) <= expectHz * 0.03;
    std::printf("%s %s: RMS=%.4f peak=%.4f approxFreq=%.0f Hz (expect %.0f)\n", ok ? "WORKS" : "BROKEN", name, rms,
                peak, freq, expectHz);
    return ok ? 0 : 1;
}

int main()
{
    int bad = 0;
    bad += check("A4 saw", 0.5f, 440.0);
    bad += check("A5 saw", 0.6f, 880.0);
    std::printf("AUDIT RESULT %d/2 checks passed\n", 2 - bad);
    return bad ? 1 : 0;
}
