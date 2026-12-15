// Native render test: JunoVoice note A4 (pitchNorm 0.5) -> RMS + freq.
#include "../voice/voices/juno_voice.h"
#include <cstdio>
#include <cmath>
#include <vector>
int main()
{
    JunoVoice v;
    v.setSampleRate(44100.0);
    JunoVoice::Params p; // defaults: saw on, cutoff 0.5
    p.level = 0.8f;
    v.update(p);
    const int N = 44100;
    std::vector<float> gate(N, 1.0f), trig(N, 0.0f), pitch(N, 0.5f),
        out(N, 0.0f);
    trig[0] = 1.0f;
    v.render(gate.data(), trig.data(), pitch.data(), N, out.data());
    double sumsq = 0; int crossings = 0; float peak = 0;
    for (int i = N / 2; i < N; ++i)
    {
        sumsq += (double) out[i] * out[i];
        if (std::abs(out[i]) > peak) peak = std::abs(out[i]);
        if (out[i - 1] <= 0 && out[i] > 0) crossings++;
    }
    double rms = std::sqrt(sumsq / (N / 2));
    double freq = crossings * 2.0; // crossings in 0.5 s
    std::printf("RMS=%.4f peak=%.4f approxFreq=%.0f Hz\n", rms, peak, freq);
    return (rms > 0.01 && freq > 400 && freq < 480) ? 0 : 1;
}
