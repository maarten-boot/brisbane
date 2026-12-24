/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// chorus_engine.h — Dimension chorus engine (no SynthEdit dependency).
//
// Port of bristol-0.60.11/bristol/dimensionD.c (chorusinit, "Dimension",
// palette 12) + vibrachorus.h (TABSIZE 720 / HISTSIZE 4096). GPL v3.
//
// Bristol's Dimension chorus: a mono-in, stereo-out modulated delay line.
// A read pointer scans back through a 4096-sample history with linear
// interpolation; the scan position is a sine LFO (sinewave[1024], stepped
// by param 0 "speed", 0.1..20 Hz) times the depth, and a second slow ramp
// (param 2 "scan"/"crunch") pans the wet signal between the two outputs.
//
// NO-BUILT-IN-LFO RULE: the sine LFO inside dimensionD.c is REMOVED here.
// Its job is done by the Mod In audio pin instead: cable an LFO module
// (e.g. a sine LFO, -1..+1) into Mod In and the scan position follows it:
//   scanp = (mod + 1) / 2 * depthSamples.
// With Mod In uncabled the scan position sits at depth/2 (a static delay).
// Bristol param 0 "speed" (the internal LFO rate) therefore has NO pin:
// the rate now lives in the external LFO module.
//
// Mono: this module outputs Bristol's LEFT channel. With scan == 0 both
// Bristol channels are identical (dry*(1.5-gain) + value*gain); with
// scan != 0 the left channel is dry*(1.5-gain) + value*cg, where cg ramps
// 0..gain and back at the scan rate. (The right channel is the mirror
// image, value*(gain-cg); SynthEdit handles stereo downstream.)
//
// Ported, dimensionD.c operate():
//   history[histin] = source; value = lerp(history[histout]);
//   cg ramps by scan; out = dry*(1.5-gain) + value*(scan==0 ? gain : cg);
//   history[histin] += value*gain*0.5 (feedback into the history);
//   histin wraps at HISTSIZE; histout = histin - scanp (wrapped).
//   depth = param[1].float * 1024; gain = param[3].float * 1.5;
//   scan  = param[2].float * 0.0005 * gain.
// Dropped: the stereo right channel (mono by design); the sinewave[1024]
// table and scanr stepping (replaced by Mod In); buildSineTable (only
// used by the removed sine LFO path); the PCOUNT/init param list quirk
// (PCOUNT is 3 but init() defines 4 params — the 4th, "scan", is used by
// operate() and is kept here as the Scan pin).
//
// Levels: Bristol works at +-12 V; SynthEdit audio is +-1. No rescaling
// is applied here — with Gain 0.5 the dry factor is 0.75 and the wet
// factor up to 0.75, so a full-scale input peaks near 1.5 (same order as
// the Juno DCO module). Keep Gain modest or follow with a gain stage.
//
// License: Bristol is GPL v3 (Nick Copeland, 1996-2012). This port is a
// derivative of GPL code and stays GPL v3 — see README-Chorus.txt.
#pragma once
#include <cmath>
#include <cstddef>

namespace dimension {

inline constexpr int kHistSize = 4096; // HISTSIZE (vibrachorus.h)

class Chorus
{
public:
    Chorus();
    void setSampleRate(double sr) { sampleRate_ = sr; }
    // Depth 0..1 -> scan depth 0..1024 samples (dimensionD param 1).
    void setDepth(float v) { depth_ = clamp01(v) * 1024.0f; }
    // Gain 0..1 -> internal gain = value * 1.5 (dimensionD param 3).
    void setGain(float v) { gain_ = clamp01(v) * 1.5f; }
    // Scan 0..1 -> stereo pan ramp rate (dimensionD param 2).
    void setScan(float v) { scan_ = clamp01(v); }
    void reset();

    // Render one block. in/out: mono, frames samples.
    // mod: external LFO signal (-1..+1) per sample, or nullptr (static
    // scan position at depth/2). The mod signal replaces Bristol's
    // internal sine LFO (see header note).
    void render(const float* in, const float* mod, float* out, int frames);

private:
    static float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
    double sampleRate_ = 44100.0;
    float depth_ = 512.0f; // param 1 default 0.5 * 1024
    float gain_ = 0.75f;   // param 3 default 0.5 * 1.5
    float scan_ = 0.5f;    // param 2 default 0.5
    float history_[kHistSize] = {};
    int histin_ = 0;
    float histout_ = 0.0f;
    float cg_ = 0.0f;  // pan ramp 0..gain
    float dir_ = 0.0f; // 0 = rising, 1 = falling
};

} // namespace dimension
