/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// cs80_engine.h — Yamaha CS-80 oscillator engine (no SynthEdit dependency).
//
// A C++ port of the Bristol CS-80 oscillator:
//   bristol-0.60.11/bristol/cs80osc.c (cs80oscinit, param, operate,
//       genWave, genPWM, fillWave, fillPDwave, buildCs80Sound)
//   bristol-0.60.11/bristol/blo.c (band-limited sine / ramp)
//   bristol-0.60.11/bristol/bristolcs80.c (keybrill, lines 420-446)
//
// What the CS-80 oscillator is, in Bristol terms (cs80osc.c):
//   * NINE wavetable voices, all stepping at ib * 0.25 * tune with
//     linear interpolation:
//       - 3 ramp voices (wave[1], BLO ramp): base (gain p1, tune
//         sweeps[0]*transp), brilliance 1 (gain keybrill*p1*p3, tune
//         sweeps[1]*transp + 0.011*detune), brilliance 2 (gain
//         keybrill*p1*p4, tune sweeps[3]*transp + 0.023*detune)
//       - 3 sine voices (wave[0], BLO sine): base (gain p2, tune
//         sweeps[0]*transp + 0.005*detune), brilliance 1 (gain
//         keybrill*p2*p3, sweeps[1]*transp + 0.013*detune), brilliance 2
//         (gain keybrill*p2*p4, sweeps[3]*transp + 0.027*detune)
//       - 3 PWM voices (genPWM, phased difference of two ramps):
//         base (gain p0, sweeps[0]*transp + 0.007*detune), brilliance 1
//         (gain keybrill*p0*p3, sweeps[1]*transp + 0.013*detune),
//         brilliance 2 (gain keybrill*p0*p4, sweeps[3]*transp +
//         0.017*detune). Width = param 5 (int, (1-value)*512, clamped
//         30..1000) plus the per-sample PWM mod buffer.
//     sweeps (cs80osc.c:67, active list) = {2,4,6,8,12,16,8,8,8,8,
//     4,4,4,4,4,8} (the {1,2,3,4,6,8,...} list above it is commented
//     out in the source). KEYON resets wtp0..wtp5 only — the three sine
//     phases (wtp6..wtp8) are NOT reset (ported as written).
//   * keybrill (bristolcs80.c:436-446) is a per-voice, per-channel
//     brilliance factor: brilliance * (key EQ + velocity * brill +
//     pressure * polybrill), typically ~0.5..1.5. It has no oscillator
//     equivalent, so it is a Brilliance pin here.
//   * buildCs80Sound() (cs80osc.c:749-807) builds param[0].mem from the
//     ramp/sine levels — but operate() NEVER reads param[0].mem (it
//     reads specs->wave[0]/[1] directly). It is dead code in Bristol
//     and is not ported.
//
// Bristol param() cases (cs80osc.c:154-228) mapped to the setters:
//   param 0 Square level (PWM gain)
//   param 1 Ramp level
//   param 2 Sine level
//   param 3 Brilliance 1 level
//   param 4 Brilliance 2 level
//   param 5 Pulse width: int_val = (1 - value) * 512
//   param 6 Tune +/-1/2 tone (+/-7 semitones in the code: one
//         note_diff step, i.e. +/-1 semitone — ported as written)
//   param 7 Transpose: float_val = sweeps[ival], ival = value * 16384
//
// Deliberate deviations from Bristol:
//   * Mono out: Bristol writes the ramp + PWM voices to OUT and the
//     sine voices to a separate SINEOUT buffer. This module sums all
//     nine voices into one mono output.
//   * Brilliance pin (default 1.0) replaces the per-voice keybrill.
//   * Transpose pin: Bristol indexes sweeps[] with ival = value*16384,
//     which only makes sense for the panel's tiny step values. Here
//     the pin is the index itself (int 0..15, default 0 -> factor 2).
//     With index 0 the base voices sound at concert pitch.
//   * voice->detune is a Detune pin (default 0).
//   * Output scale: waves are +-12 (VPO); divided by 24 (as in the
//     Juno template) times the Gain pin.
//   * The PWM Mod pin carries wavetable-step units per sample
//     (Bristol's pwb buffer); see the Bit One README note on scale.
//
// License: Bristol is GPL v3 (Nick Copeland, 1996-2012). This port is a
// derivative of GPL code and stays GPL v3 — see COPYING note in README.

#pragma once

#include <cmath>
#include <cstddef>
#include <cstring>

#include "bristol_blo.h"

namespace cs80 {

inline constexpr int kWaveSize = 1024; // CS80_WAVE_SZE
inline constexpr int kWaveMask = 1023;
inline constexpr float kWaveGain = 12.0f; // CS80_WAVE_GAIN
inline constexpr float kOutScale = 1.0f / 24.0f;

// sweeps (cs80osc.c:67, active list).
inline constexpr float kSweeps[16] = {2.0f, 4.0f, 6.0f, 8.0f, 12.0f, 16.0f, 8.0f, 8.0f,
                                      8.0f, 8.0f, 4.0f, 4.0f, 4.0f,  4.0f,  4.0f, 8.0f};

inline float clamp01f(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}
class Cs80Osc
{
public:
    Cs80Osc();
    void setSampleRate(double sampleRate) { sampleRate_ = sampleRate; }

    // --- Parameters (cs80osc.c param()) ---
    void setSquareLevel(float value) { square_ = clamp01f(value); } // param 0 -- CLAMPED [0,1].
    void setRampLevel(float value) { ramp_ = clamp01f(value); }     // param 1 -- CLAMPED [0,1].
    void setSineLevel(float value) { sine_ = clamp01f(value); }     // param 2 -- CLAMPED [0,1].
    void setBrill1(float value) { brill1_ = clamp01f(value); }      // param 3 -- CLAMPED [0,1].
    void setBrill2(float value) { brill2_ = clamp01f(value); }      // param 4 -- CLAMPED [0,1].
    void setPulseWidth(float value)                                 // param 5: (1-value)*512
    {
        pulseWidth_ = static_cast<int>((1.0f - clamp01f(value)) * 512.0f);
    } // CLAMPED [0,1].
    void setTune(float value);         // param 6: +/-1 semitone.
    void setTransposeIndex(int index); // param 7: sweeps[index].
    void setBrilliance(float value)
    {
        brilliance_ = value < 0.0f ? 0.0f : (value > 3.0f ? 3.0f : value);
    } // keybrill (bristolcs80.c:436) can exceed 1; clamped [0,3] in this copy.
    void setDetune(float value) { detune_ = clamp01f(value); } // voice->detune -- CLAMPED [0,1].
    void setGain(float value) { gain_ = clamp01f(value); }     // CLAMPED [0,1].

    void noteOn(); // KEYON: resets wtp0..wtp5 only (as in Bristol).
    void reset() { noteOn(); }

    // Render one block.
    //   pitch[]   : normalized 1 V/oct per sample (0.5 = A440)
    //   trigger[] : rising edge past 0.5 = KEYON. May be nullptr.
    //   pwmMod[]  : PWM mod, wavetable-step units. May be nullptr (= 0).
    //   out[]     : mono output, frames samples.
    void render(const float* pitch, const float* trigger, const float* pwmMod, float* out, int frames,
                float* sineOut = nullptr);

    static double pitchToFreq(double pitch)
    {
        const double note = (pitch - 0.5) * 120.0 + 69.0;
        return 440.0 * std::pow(2.0, (note - 69.0) / 12.0);
    }

private:
    // genWave (cs80osc.c:302-357) and genPWM (cs80osc.c:230-300).
    float genWave(float* out, const float* stepBase, const float* wt, float gain, float tune, float wtp, int frames);
    float genPWM(float* out, const float* stepBase, const float* pwmMod, const float* ramp, float gain, float tune,
                 float wtp, int frames, int width);

    double sampleRate_ = 44100.0;
    float square_ = 1.0f;     // param 0
    float ramp_ = 0.2f;       // param 1
    float sine_ = 0.2f;       // param 2
    float brill1_ = 1.0f;     // param 3
    float brill2_ = 1.0f;     // param 4
    int pulseWidth_ = 256;    // param 5: (1-0.5)*512
    float tune_ = 1.0f;       // param 6 factor
    float transpose_ = 2.0f;  // param 7: sweeps[0]
    float brilliance_ = 1.0f; // keybrill replacement
    float detune_ = 0.0f;     // voice->detune
    float gain_ = 1.0f;

    // 9 phases (bristolCS80local wtp0..wtp8).
    float phase_[9] = {};

    bristol_blo::BloTables blo_;
    float waveSine_[kWaveSize] = {}; // wave[0]: BLO sine
    float waveRamp_[kWaveSize] = {}; // wave[1]: BLO ramp
};

} // namespace cs80
