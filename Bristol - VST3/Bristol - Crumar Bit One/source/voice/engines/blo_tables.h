// blo_tables.h — band-limited wavetables, ported from Bristol blo.c.
// Header-only, no SynthEdit dependency. A copy lives in each module
// folder that needs it, so every module folder stays self-contained.
//
// Ported from bristol-0.60.11/bristol/blo.c (GPL v3, Nick Copeland):
//   * generateBLOwaveforms() startup tables (blo.c:57-186) with the
//     Bristol defaults used by bristol.c:173-177: harmonics 31,
//     gn = BRISTOL_VPO = 12, fraction 0.8 (blo.fraction = 0.8 * 1024).
//   * generateBLOwaveformF() runtime regeneration (blo.c:203-...).
//   * bristolBLOcheck() (blo.c:191-197): (step * harmonics) > fraction.
//
// Deliberate deviations: none in the math. The non-BLO analytic
// fallbacks in the operators' fillWave() are NOT in here — Bristol runs
// with BLO on by default and the modules always run BLO (see each
// engine's README). The BLO_TRI roll-off quirk is ported as written:
// the test is (step * j) > 1024 * blo.fraction, so it effectively
// never rolls off.

#pragma once

#include <cmath>
#include <cstring>

namespace bristolblo {

inline constexpr int kSize = 1024;        // BRISTOL_BLO_SIZE
inline constexpr int kHarmonics = 31;     // blo.harmonics default
inline constexpr float kGn = 12.0f;       // BRISTOL_VPO
inline constexpr float kFraction = 0.8f * 1024.0f; // blo.fraction

// Wave ids for generate() (bristolblo.h BLO_*).
enum Wave { kSine = 0, kSquare = 1, kPulse = 2, kSaw = 3, kRamp = 4, kTri = 5 };

class BloTables
{
public:
    BloTables() { build(); }

    // Startup tables (generateBLOwaveforms).
    const float* sine() const { return sine_; }
    const float* cosine() const { return cosine_; }
    const float* square() const { return square_; }
    const float* pulse() const { return pulse_; }
    const float* saw() const { return saw_; }
    const float* ramp() const { return ramp_; }
    const float* tri() const { return tri_; }

    // bristolBLOcheck: true when the note is high enough that the
    // waveform must be regenerated with fewer harmonics.
    static bool check(float step)
    {
        return (step * kHarmonics) > kFraction;
    }

    // Runtime regeneration (generateBLOwaveformF). dst is ADDED INTO for
    // most waves (callers memset it to 0 first); TRI assigns dst = sine
    // first, exactly like blo.c. `step` is the wavetable step
    // (1024 * freqHz / sampleRate, midinote.c:585).
    void generate(float step, float* dst, int wave) const
    {
        switch (wave) {
            case kPulse: {
                for (int j = 1; j <= kHarmonics; ++j) {
                    int k = 0;
                    const float gain = 1.0f / static_cast<float>(j);
                    if ((step * j) > kFraction) break;
                    if (j & 1) {
                        for (int i = 0; i < kSize; ++i) {
                            dst[i] += (sine_[k] - sine_[(k + 256) & 1023]) * gain;
                            if ((k += j) >= kSize) k -= kSize;
                        }
                    } else {
                        for (int i = 0; i < kSize; ++i) {
                            dst[i] -= (sine_[k] + sine_[(k + 256) & 1023]) * gain;
                            if ((k += j) >= kSize) k -= kSize;
                        }
                    }
                }
                return;
            }
            case kSquare: {
                for (int j = 1; j <= kHarmonics; ++j) {
                    if ((j & 1) == 0) continue;
                    if ((step * j) > kFraction) return;
                    int k = 0;
                    const float gain = 1.0f / static_cast<float>(j);
                    for (int i = 0; i < kSize; ++i) {
                        dst[i] += sine_[k] * gain;
                        if ((k += j) >= kSize) k -= kSize;
                    }
                }
                return;
            }
            case kRamp: {
                for (int j = 1; j <= kHarmonics; ++j) {
                    int k = 0;
                    const float gain = 1.0f / static_cast<float>(j);
                    if ((step * static_cast<float>(j)) > kFraction) break;
                    if (j & 1) {
                        for (int i = 0; i < kSize; ++i) {
                            dst[i] += sine_[k] * gain;
                            if ((k += j) >= kSize) k -= kSize;
                        }
                    } else {
                        for (int i = 0; i < kSize; ++i) {
                            dst[i] -= sine_[k] * gain;
                            if ((k += j) >= kSize) k -= kSize;
                        }
                    }
                }
                return;
            }
            case kSaw: {
                for (int j = 1; j <= kHarmonics; ++j) {
                    int k = 0;
                    const float gain = -1.0f / static_cast<float>(j);
                    if ((step * j) > kFraction) return;
                    if (j & 1) {
                        for (int i = 0; i < kSize; ++i) {
                            dst[i] += sine_[k] * gain;
                            if ((k += j) >= kSize) k -= kSize;
                        }
                    } else {
                        for (int i = 0; i < kSize; ++i) {
                            dst[i] -= sine_[k] * gain;
                            if ((k += j) >= kSize) k -= kSize;
                        }
                    }
                }
                return;
            }
            case kTri: {
                // NOTE — Bristol quirk, ported as written: the roll-off
                // test is (step * j) > 1024 * blo.fraction, so it
                // effectively never triggers.
                for (int i = 0; i < kSize; ++i)
                    dst[i] = sine_[i];
                for (int j = 3; j <= kHarmonics; j += 2) {
                    if ((step * j) > 1024.0f * kFraction) return;
                    int k = 0;
                    const float gain = 1.0f / static_cast<float>(j * j);
                    for (int i = 0; i < kSize; ++i) {
                        dst[i] += cosine_[k] * gain;
                        if ((k += j) >= kSize) k -= kSize;
                    }
                }
                return;
            }
            case kSine:
            default: {
                for (int i = 0; i < kSize; ++i)
                    dst[i] += sine_[i];
                return;
            }
        }
    }

private:
    void build()
    {
        for (int i = 0; i < kSize; ++i) {
            sine_[i] = std::sin(2.0f * static_cast<float>(M_PI) * i / kSize) * kGn;
            cosine_[i] = std::cos(2.0f * static_cast<float>(M_PI) * i / kSize) * kGn;
            square_[i] = ramp_[i] = tri_[i] = 0.0f;
            pulse_[i] = 0.0f;
            saw_[i] = 0.0f;
        }
        // Square (blo.c:101-110): odd sine harmonics, gain 1/j.
        for (int j = 1; j <= kHarmonics; j += 2) {
            int k = 0;
            const float gain = 1.0f / static_cast<float>(j);
            for (int i = 0; i < kSize; ++i) {
                square_[i] += sine_[k] * gain;
                if ((k += j) >= kSize) k -= kSize;
            }
        }
        // Pulse (blo.c:112-131): difference of two ramps.
        for (int j = 1; j <= kHarmonics; ++j) {
            int k = 0;
            const float gain = 1.0f / static_cast<float>(j);
            if (j & 1) {
                for (int i = 0; i < kSize; ++i) {
                    pulse_[i] += (sine_[k] - sine_[(k + 256) & 1023]) * gain;
                    if ((k += j) >= kSize) k -= kSize;
                }
            } else {
                for (int i = 0; i < kSize; ++i) {
                    pulse_[i] -= (sine_[k] + sine_[(k + 256) & 1023]) * gain;
                    if ((k += j) >= kSize) k -= kSize;
                }
            }
        }
        // Saw (blo.c:134-155): odd harmonics +1/j, even -1/j.
        for (int j = 1; j <= kHarmonics; ++j) {
            int k = 0;
            const float gain = 1.0f / static_cast<float>(j);
            for (int i = 0; i < kSize; ++i) {
                if (j & 1)
                    saw_[i] += sine_[k] * gain;
                else
                    saw_[i] -= sine_[k] * gain;
                if ((k += j) >= kSize) k -= kSize;
            }
        }
        // Ramp is the inverted saw (blo.c:158-159).
        for (int i = 0; i < kSize; ++i)
            ramp_[i] = -saw_[i];
        // Triangle (blo.c:162-185): sine + odd cosine harmonics, 1/j^2.
        for (int i = 0; i < kSize; ++i)
            tri_[i] = sine_[i];
        for (int j = 3; j <= kHarmonics; j += 2) {
            int k = 0;
            const float gain = 1.0f / static_cast<float>(j * j);
            for (int i = 0; i < kSize; ++i) {
                tri_[i] += cosine_[k] * gain;
                if ((k += j) >= kSize) k -= kSize;
            }
        }
    }

    float sine_[kSize] = {};
    float cosine_[kSize] = {};
    float square_[kSize] = {};
    float pulse_[kSize] = {};
    float saw_[kSize] = {};
    float ramp_[kSize] = {};
    float tri_[kSize] = {};
};

} // namespace bristolblo
