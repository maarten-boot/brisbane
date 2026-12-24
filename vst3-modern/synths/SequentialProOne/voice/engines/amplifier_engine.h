/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// amplifier_engine.h — Amplifier (DCA) engine (no SynthEdit dependency).
//
// A C++ port of the Bristol digital amplifier operator:
//   bristol-0.60.11/bristol/dca.c (dcainit / operate / param)
//
// The whole operator is one line (dca.c operate()):
//   out += in * mod
// per sample, unrolled 16 at a time. Audio in * control (mod) in,
// usually an envelope, gives the amplified audio out.
//
// Deliberate deviations:
//   * Gain: dca.c param() stores a gain (param 0, PCOUNT is 0 so it is
//     never even driven by a panel), but operate() reads it into a
//     local and NEVER multiplies by it — the gain is dead code in
//     Bristol. This module HAS a Gain pin and APPLIES it
//     (out = in * mod * gain), because a Gain pin that does nothing
//     would only confuse. At the default gain of 1.0 the math is
//     identical to Bristol's.
//   * Mod input uncabled = 1.0 (pass-through * gain). In Bristol the
//     mod input is always cabled in a voice chain (usually to an
//     envelope); in SynthEdit an uncabled pin must still do something
//     sane.
//   * Output buffer written (=), not accumulated (+=) as in Bristol,
//     because a SynthEdit output buffer starts empty.
//
// License: Bristol is GPL v3 (Nick Copeland, 1996-2012). This port is a
// derivative of GPL code and stays GPL v3 — see README.

#pragma once

#include <cstddef>

namespace amplifier {

// Clamp helper (field fix 2026-12-11): SynthEdit panel knobs default to
// 0..10, so every 0..1 pin is clamped here, in the setter, before use.
inline float clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

class Amplifier
{
public:
    void setGain(float value) { gain_ = clamp01(value); }
    void reset() {}

    // Render one block. in[]: audio in (nullptr = silence).
    // mod[]: control/modulation in, usually an envelope 0..1
    // (nullptr = 1.0, pass-through). out[]: mono audio out.
    void render(const float* in, const float* mod, float* out, int frames);

private:
    float gain_ = 1.0f;
};

} // namespace amplifier
