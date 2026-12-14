// lfo_engine.h — LFO engine (no SynthEdit dependency).
//
// A C++ port of the Bristol LFO operator:
//   bristol-0.60.11/bristol/lfo.c (lfoinit / operate / param / fillWave)
//
// A 16384-sample wavetable oscillator (LFO_WAVE_SZE, lfo.h) stepped at
// a low rate. Bristol builds 8 tables (fillWave) and outputs 6 of them
// on separate IOs; this module has ONE audio output and a Waveform
// selector pin instead (see below).
//
// Frequency (lfo.c param() case 0):
//   step = (minHz + rate^3 * maxHz) * 16384 / samplerate, per sample.
//   minHz (param 4): 0.01 + 0.5*value, reset default 0.1 Hz.
//   maxHz (param 5): 5 + 195*value, reset default 20 Hz.
//   So Rate 0 -> minHz, Rate 1 -> minHz + maxHz (default 0.1..20.1 Hz).
// Tables (fillWave, BRISTOL_LFO = 1, all +-1 except the square +-2/3):
//   0 sine:   sin(2*pi*i/16384)
//   1 square: +2/3 first half, -2/3 second half
//   2 pulse:  +2/3 first third, -2/3 rest (built, never output)
//   3 ramp:   -1..+1 rising
//   4 tri:    -1..+1..-1
//   5 jagged: (built, never output)
//   6 tan:    (built, never output)
//   7 dramp:  +1..-1 falling
// Sample & Hold: at every wavetable wrap, the S&H value is re-sampled
// from the S&H input buffer (lfo.c operate(): if (ib) sandh = ib[obp]).
// Sync (param 1): on KEYON/REON the phase resets to 0 (here: a rising
// edge on the Trigger pin, when Sync is on).
//
// Deliberate deviations:
//   * ONE output + Waveform pin instead of Bristol's 6 separate
//     outputs (tri, square, S&H, sine, ramp, dramp). Same tables,
//     same math — one output at a time, selected by pin. The task
//     for this module specifies a waveform pin and a single LFO
//     audio out.
//   * Pulse / jagged / tan tables (fillWave cases 2, 5, 6) are NOT
//     built: Bristol builds them but never outputs them.
//   * No velocity / mod-wheel frequency sensitivity (params 2, 3):
//     they need MIDI velocity and CC1, and modules have no MIDI pins.
//   * NO DELAY: there is no delay parameter in lfo.c (params are
//     Tune, sync, velocity, wheel, lower limit, upper limit). The
//     task's "delay" pin has no source to port from — no Delay pin.
//   * No Jack trigger offset (voice->offset); Trigger is per-sample.
//   * Output buffer written (=), not accumulated (+=).
//
// NOTE from the task: some Bristol synths (e.g. the Juno) use the plain
// DCO operator run at low frequency as their LFO instead of lfo.c.
// That does not change this module; lfo.c is ported as written.
//
// License: Bristol is GPL v3 (Nick Copeland, 1996-2012). This port is a
// derivative of GPL code and stays GPL v3 — see README.

#pragma once

#include <cmath>
#include <cstddef>

namespace lfo {

inline constexpr int kWaveSize = 16384; // LFO_WAVE_SZE (lfo.h)

// Waveform selector values (fillWave type numbers in lfo.c).
enum Waveform {
    kTri = 0,     // fillWave 4 (Bristol tri output)
    kSquare = 1,  // fillWave 1
    kSandH = 2,   // sample & hold output
    kSine = 3,    // fillWave 0
    kRamp = 4,    // fillWave 3
    kDownRamp = 5 // fillWave 7
};

class Lfo
{
public:
    Lfo();
    void setSampleRate(double sampleRate);

    void setRate(float value);      // param 0, 0..1
    void setWaveform(int wave);     // 0 Tri, 1 Square, 2 S&H, 3 Sine, 4 Ramp, 5 DownRamp
    void setSync(bool on) { sync_ = on; } // param 1
    void setMinHz(float hz);        // param 4, lower limit (Hz)
    void setMaxHz(float hz);        // param 5, upper limit (Hz)

    void reset();

    // Render one block.
    //   shIn[]: sample & hold input (nullptr = hold the last value).
    //   trigger[]: per-sample trigger CV; rising edge resets the phase
    //     to 0 when Sync is on. nullptr = no trigger.
    //   out[]: mono LFO output, +-1 (square +-2/3).
    void render(const float* shIn, const float* trigger, float* out, int frames);

    // Bristol lfo.c outputs tri/square/sine/ramp simultaneously on
    // separate IOs from one phase (the Pro-One merges them). Same
    // phase advance/sync as render(); any output may be nullptr.
    void renderMulti(const float* trigger, float* tri, float* square,
                     float* sine, float* ramp, int frames);

    // OB-X preops: sine/square/S&H from one phase; S&H samples
    // shIn at the wavetable wrap (lfo.c io[3]).
    void renderMultiSH(const float* shIn, float* sine, float* square,
                       float* sh, int frames);

    // Explorer/Voyager: lfo.c io[1] tri, io[6] down-ramp (the
    // "lforamp" buffer in bristolexplorer.c is io[6] = dramp,
    // LFO_DRAMP_IND) and io[3] S&H (sampled from io[0] noise at
    // wrap) from one phase; sync param 1 resets on trigger edge.
    void renderTriDrampSH(const float* shIn, const float* trigger,
                          float* tri, float* dramp, float* sh,
                          int frames);

    // Realistic MG-1: lfo.c io[1] tri, io[2] square and io[3]
    // S&H (sampled from io[0] noise at wrap) from one phase;
    // sync param 1 resets on trigger edge.
    void renderTriSquareSH(const float* shIn, const float* trigger,
                           float* tri, float* square, float* sh,
                           int frames);

    // ARP 2600: lfo.c io[1] triangle is the CLOCK output and
    // io[3] is S&H (sampled from io[0] at wrap); sync param 1
    // resets phase on KEYON (trigger rising edge).
    void renderClockSH(const float* shIn, const float* trigger,
                       float* clock, float* sh, int frames);

    double frequencyHz() const { return step_ * sampleRate_ / kWaveSize; }

private:
    void recomputeStep();
    void buildTables();

    double sampleRate_ = 44100.0;
    float rate_ = 0.1f;
    float minHz_ = 0.1f;
    float maxHz_ = 20.0f;
    int waveform_ = kTri;
    bool sync_ = false;
    float step_ = 0.0f; // wavetable step / sample

    float phase_ = 0.0f; // Bristol local->wtp
    float sandh_ = 0.0f; // Bristol local->sandh
    bool prevTrigger_ = false;

    float sine_[kWaveSize] = {};
    float square_[kWaveSize] = {};
    float tri_[kWaveSize] = {};
    float ramp_[kWaveSize] = {};
    float dramp_[kWaveSize] = {};
};

} // namespace lfo
