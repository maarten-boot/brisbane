/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// arp_dco_engine.h — ARP DCO oscillator engine (no SynthEdit dependency).
//
// A C++ port of the Bristol ARP DCO operator (palette/algo 19):
//   bristol-0.60.11/bristol/arpdco.c (arpdcoinit / operate / param)
//   bristol-0.60.11/bristol/blo.c    (band-limited waveform tables)
//
// Unlike the Prophet DCO (prophetdco.c, waveforms mixed into one
// output), the ARP DCO produces SEPARATE ramp and square/pulse
// outputs (IO 2 and IO 4); the Odyssey routes them independently
// (mixer ramp/square switches, S/H mixer, ring modulator on the
// square outputs). Sine/triangle outputs (IO 5/6) are unconnected
// (NULL) in bristolodyssey.c and are not produced here.
//
// Bristol param() mapping reproduced:
//   param 0  pulse width: width = value * 512 wavetable samples,
//            clamped in operate() to 50..975 with the PWM mod added
//   param 1  transpose: int steps 0..5 -> 0.25..8, plus case 10 ->
//            0.125 (the Odyssey VCO1 KBD/LFO switch sends exactly
//            case 10 or case 2); exposed as a direct factor here
//   param 2  coarse tune: +-7 semitones (value 0.5 = in tune)
//   param 3  gain (reset 1.0, never driven by the Odyssey panel)
//   param 7  sync flag
//   param 10 fine tune: +-1 semitone scaled by (value - 0.5)
// Params 4/5/6/8 (waveform mix) are dead code in arpdco.c param()
// ("These were dropped, we always mix all waveforms") — dropped.
//
// operate() ported as written: BLO ramp table (bloramp), regenerated
// with generateBLOwaveformF(BLO_SAW) when bristolBLOcheck(step)
// trips; linear interpolation; square = phased difference of two
// ramps with sign ssg flipping on each sync point; sync points from
// genSyncPoints() on the sync input buffer (Odyssey: VCO1 ramp),
// phase reset to the interpolated crossing fraction and that sample
// not advanced (continue). No KEYON phase reset exists in arpdco.c
// — the phase free-runs, as in Bristol.
//
// Deviations: output divided by 24 (Bristol internal +-12 V, BLO
// ramp peaks near +-20, port scale ~+-1); phase wrap via fmod so an
// extreme step cannot leave the table; output buffers written (=),
// not accumulated (+=).
//
// License: Bristol is GPL v3 (Nick Copeland, 1996-2012). This port
// is a derivative of GPL code and stays GPL v3.

#pragma once

#include <cmath>
#include <cstddef>
#include <cstring>

#include "blo_tables.h"

namespace arpdco {

inline float clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

inline constexpr int kWaveSize = 1024;  // ARPDCO_WAVE_SZE
inline constexpr int kWaveMask = 1023;  // ARPDCO_WAVE_SZE_M
inline constexpr float kPwMin = 50.0f;  // ARPDCO_WAVE_PWMIN
inline constexpr float kPwMax = 975.0f; // ARPDCO_WAVE_PWMAX
inline constexpr float kOutScale = 1.0f / 24.0f;

class ArpDco
{
public:
    ArpDco();
    void setSampleRate(double sampleRate) { sampleRate_ = sampleRate; }

    void setPulseWidth(float value) { width_ = clamp01(value) * (kWaveSize / 2.0f); }
    // Transpose factor directly (param 1: 0.125 LFO mode / 1.0 KBD).
    void setTransposeFactor(float factor) { transpose_ = factor; }
    void setTune(float value);         // param 2, +-7 semitones
    void setFineSemitone(float value); // param 10
    void setSync(bool on) { sync_ = on; }
    void setGain(float value) { gain_ = clamp01(value); }
    void reset()
    {
        phase_ = 0.0f;
        ssg_ = 1.0f;
        lsv_ = 0.0f;
    }

    // pitch[]: normalized (0.5 = A440). pwmMod[]: wavetable samples
    // (may be nullptr). syncIn[]: sync source (may be nullptr).
    // rampOut/squareOut: separate outputs, either may be nullptr.
    void render(const float* pitch, const float* pwmMod, const float* syncIn, bool syncOn, float* rampOut,
                float* squareOut, int frames);
    // ARP 2600: arpdco.c IO 5 (sine, specs->wave[0]) and IO 6
    // (triangle, specs->wave[4] / BLO_TRI regeneration) are
    // connected patch outputs, so this copy also produces them
    // from the same phase, exactly as operate() does.
    void renderAll(const float* pitch, const float* pwmMod, const float* syncIn, bool syncOn, float* rampOut,
                   float* squareOut, float* sineOut, float* triOut, int frames);

    static double pitchToFreq(double pitch)
    {
        const double note = (pitch - 0.5) * 120.0 + 69.0;
        return 440.0 * std::pow(2.0, (note - 69.0) / 12.0);
    }

private:
    double sampleRate_ = 44100.0;
    float width_ = 256.0f;
    float transpose_ = 1.0f;
    float tune_ = 1.0f;
    float fineSemi_ = 1.0f;
    float gain_ = 1.0f;
    bool sync_ = false;

    float phase_ = 0.0f; // local->wtp
    float ssg_ = 1.0f;   // square sign
    float lsv_ = 0.0f;   // last sync value

    bristolblo::BloTables blo_;
    float rampBlo_[kWaveSize] = {}; // param[0].mem regeneration
    float triBlo_[kWaveSize] = {};  // param[1].mem regeneration
    float syncBuf_[8192] = {};
};

} // namespace arpdco
