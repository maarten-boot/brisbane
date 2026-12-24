/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// voice_common.h — shared helpers for the Bristol engine voices
// (one-module-per-engine SynthEdit modules, Option B). No SynthEdit
// dependency: the voice cores are plain C++ over the ported Bristol
// operator engines in ../engines/.
//
// Scales (Bristol works at +-12 V internally, BRISTOL_VPO = 12; the
// ported engines are normalised to +-1 audio, see each engine header):
//   * audio / envelopes in the ported engines: +-1 / 0..~0.92.
//   * a mod bus that Bristol feeds with internal-level signals
//     (envelope 0..11, DCO audio +-12) is rebuilt here as
//     port-scale value * 12 before it enters a Filter mod input or a
//     DCO PWM/step input, so the modulation depth matches Bristol.
//   * the Amplifier (DCA) mod input stays in port scale (0..~0.92),
//     because the ported DCA multiplies straight in/out in port scale.
//   * the Prophet/ProOne LFO mix is unit-scale in Bristol too
//     (lfo.c tables are +-1, summed 2*tri+sqr+ramp = +-4 max), so the
//     single-waveform LFO here is scaled *4 on the step/PWM buses.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace bristolvoice {

// Normalized pitch (0.5 = A440, note = (pitch - 0.5) * 120 + 69) -> Hz.
inline double pitchToFreq(double pitch)
{
    const double note = (pitch - 0.5) * 120.0 + 69.0;
    return 440.0 * std::pow(2.0, (note - 69.0) / 12.0);
}

// Frequency (Hz) -> normalized pitch. freq <= 0 clamps to a very low pitch.
inline float freqToPitch(double freqHz)
{
    if (!(freqHz > 0.0))
    {
        return -4.0f;
    }
    const double note = 69.0 + 12.0 * std::log2(freqHz / 440.0);
    return static_cast<float>(0.5 + (note - 69.0) / 120.0);
}

// Grow-only scratch buffer: reused across blocks, never shrinks.
struct Scratch
{
    std::vector<float> buf;
    float* get(int frames)
    {
        if (static_cast<int>(buf.size()) < frames)
        {
            buf.assign(static_cast<size_t>(frames), 0.0f);
        }
        return buf.data();
    }
};

inline void fillZero(float* dst, int frames)
{
    for (int i = 0; i < frames; ++i)
    {
        dst[i] = 0.0f;
    }
}

inline void fillConst(float* dst, float v, int frames)
{
    for (int i = 0; i < frames; ++i)
    {
        dst[i] = v;
    }
}

inline void addInto(float* dst, const float* src, int frames)
{
    for (int i = 0; i < frames; ++i)
    {
        dst[i] += src[i];
    }
}

inline void addScaledInto(float* dst, const float* src, float scale, int frames)
{
    for (int i = 0; i < frames; ++i)
    {
        dst[i] += src[i] * scale;
    }
}

inline void copyBuf(float* dst, const float* src, int frames)
{
    for (int i = 0; i < frames; ++i)
    {
        dst[i] = src[i];
    }
}

// out[i] = a[i] * b[i] (per-sample multiply, e.g. LFO * delay envelope).
inline void mulBuf(float* out, const float* a, const float* b, int frames)
{
    for (int i = 0; i < frames; ++i)
    {
        out[i] = a[i] * b[i];
    }
}

// Apply a step-domain modulation to a pitch buffer, as Bristol's
// bufmerge(modbuf -> freqbuf) does: the mod signal is added to the
// wavetable step (step = 1024 * freq / samplerate), i.e. the frequency
// shifts by mod * samplerate / 1024 Hz. stepMod is in wavetable-step
// units (Bristol scale, e.g. the LFO mix * 4 or an envelope * 12).
inline void modPitch(const float* pitch, const float* stepMod, float* out, int frames, double sampleRate)
{
    const double scale = sampleRate / 1024.0;
    for (int i = 0; i < frames; ++i)
    {
        double f = pitchToFreq(pitch[i]) + static_cast<double>(stepMod[i]) * scale;
        if (f < 1.0)
        {
            f = 1.0;
        }
        out[i] = freqToPitch(f);
    }
}

} // namespace bristolvoice
