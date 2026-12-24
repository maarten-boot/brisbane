/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// hpf_engine.h — Bristol HPF (hpf.c) engine, no SynthEdit dependency.
//
// A C++ port of the Bristol high-pass filter operator:
//   bristol-0.60.11/bristol/hpf.c (hpfinit / operate / param / reset)
//
// The HPF is a one-pole lowpass subtracted from the input:
//   Bout += (in - Bout) * BLim;  out = in - Bout;   with BLim = cutoff / 2
// (hpf.c param() case 0: param[0].float_val = value / 2; operate() lines
// 174-205). Bristol's own comment calls it "a single lowpass hpf".
//
// Bristol param() also has cases 1, 2 and 3, but PCOUNT is 1 and only
// param 0 is declared or used by operate(): case 1 (a gainTable value)
// and case 2 are never read, case 3 (key tracking toggle) is only in
// commented-out code. They are dropped here, not ported.
//
// Deliberate deviations from Bristol:
//   * The operate() loop is unrolled by 8 in Bristol (count -= 8) and
//     assumes the block size is a multiple of 8. This port uses a plain
//     per-sample loop — same math, any block size.
//   * Output buffer is written (=), not accumulated (+=) as in Bristol,
//     because a SynthEdit output buffer starts empty. (hpf.c actually
//     writes with =, not += — no deviation here; noted for clarity.)
//   * oSource (bristolHPFlocal) is written back but never read in
//     Bristol; it is dropped.
//   * KEYON resets Bout (hpf.c operate(), KEYON branch). Trigger pin.
//
// License: Bristol is GPL v3 (Nick Copeland, 1996-2012). This port is a
// derivative of GPL code and stays GPL v3 — see COPYING note in README.

#pragma once

#include <cmath>
#include <cstddef>

namespace bristolhpf {

// Clamp helper (field fix 2026-12-11): SynthEdit panel knobs default to
// 0..10, so every 0..1 pin is clamped here, in the setter, before use.
inline float clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

class HighPassFilter
{
public:
    HighPassFilter() = default;

    // --- Parameters ---
    // Cutoff 0..1, default 0.5. Internal BLim = value / 2 (hpf.c param()).
    void setCutoff(float value) { cutoff_ = clamp01(value); }

    // KEYON: reset the lowpass state (hpf.c operate() KEYON branch).
    void noteOn() { bout_ = 0.0f; }
    void reset()
    {
        bout_ = 0.0f;
        lastTrigger_ = 0.0f;
    }

    // Render one block. trigger may be nullptr = no reset.
    void render(const float* in, const float* trigger, float* out, int frames)
    {
        if (frames <= 0 || !in || !out)
        {
            return;
        }
        const float blim = cutoff_ * 0.5f; // hpf.c param() case 0
        for (int i = 0; i < frames; ++i)
        {
            if (trigger)
            {
                const float t = trigger[i];
                if (t > 0.5f && lastTrigger_ <= 0.5f)
                {
                    noteOn();
                }
                lastTrigger_ = t;
            }
            bout_ += (in[i] - bout_) * blim;
            out[i] = in[i] - bout_;
        }
    }

private:
    float cutoff_ = 0.5f;
    float bout_ = 0.0f; // bristolHPFlocal.Bout
    float lastTrigger_ = 0.0f;
};

} // namespace bristolhpf
