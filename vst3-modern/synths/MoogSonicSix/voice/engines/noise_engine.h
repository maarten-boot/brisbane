/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// noise_engine.h — Noise engine (no SynthEdit dependency).
//
// A C++ port of the Bristol noise generator operator:
//   bristol-0.60.11/bristol/noise.c (noiseinit / gennoise / param)
//
// White noise from a two-word xor/add generator (noise.c gennoise):
//   x1 ^= x2; out = x2 * level; x2 += x1;
// with x1 = 0x67452301, x2 = 0xefcdab89, level = gain * 0.0001, and
// gain (param 0) = value * 0.00025. The four-samples-at-a-time loop is
// the same sequence written per-sample here.
// "Pink" (param 1 = 1) runs the white noise through a one-pole
// lowpass after generation: lsv += (x - lsv) * lp, with lp = param 2.
//
// *** DELIBERATE FIXES — READ THIS ***
//   1. LEVELS: Bristol's raw output is x2 (a signed 32-bit int, up to
//      ~2.1e9) times level (gain*2.5e-8) — peaks around +-50 at gain 1,
//      RMS around 30. That is Bristol's internal level, meant to be
//      attenuated downstream. This port normalises by 2^31, so white
//      noise is uniform in -1..+1 times gain (RMS 0.577 * gain). Same
//      generator, same sequence, sane levels.
//   2. PINK STATE: noise.h declares the filter state as `int coff`,
//      but gennoise() uses it as a float (lsv = local->coff, then
//      local->coff = lsv at the end of the block). The float state is
//      truncated to an int every block — with outputs below 1.0 the
//      state resets to 0 every block, so the "pink" filter forgets
//      everything and the output is just white * lp. This port keeps
//      the state as a float, so the pink filter actually filters.
//      (If you want Bristol byte-for-byte, use an int state — but then
//      Pink is just quieter white.)
//   3. The generator state (x1/x2) is file-global in noise.c, shared
//      by every noise operator in the process. Here it is per-instance
//      state, so two Noise modules (or two voices) do not step on
//      each other's sequence.
//
// Other deliberate deviations:
//   * Signed-overflow: Bristol's ints overflow by design (x2 += x1).
//     This port uses uint32_t arithmetic and reinterprets the bits as
//     int32_t for the output — identical bit pattern, no UB.
//   * NOISESIZE (65536) is defined in noise.c but never used — dropped.
//   * reset() writes param[3], but PCOUNT is 3 (params 0..2) — dropped.
//   * Output buffer written (=), not accumulated (+=).
//
// License: Bristol is GPL v3 (Nick Copeland, 1996-2012). This port is a
// derivative of GPL code and stays GPL v3 — see README.

#pragma once

#include <cstdint>

namespace noise {

// Clamp helper (field fix 2026-12-11): SynthEdit panel knobs default to
// 0..10, so every 0..1 pin is clamped here, in the setter, before use.
inline float clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

class Noise
{
public:
    Noise();
    void setGain(float value) { gain_ = clamp01(value); } // param 0, 0..1
    void setPink(bool on) { pink_ = on; }                 // param 1
    void setPinkAmount(float value);                      // param 2, lowpass coeff 0..1
    void reset();

    // Render one block. out[]: mono white/pink noise, -gain..+gain.
    void render(float* out, int frames);

private:
    float gain_ = 0.5f;
    bool pink_ = false;
    float lpCoeff_ = 0.1f;

    uint32_t x1_ = 0x67452301u; // noise.c file globals
    uint32_t x2_ = 0xefcdab89u;
    float lpState_ = 0.0f; // Bristol local->coff (int there — see header)
};

} // namespace noise
