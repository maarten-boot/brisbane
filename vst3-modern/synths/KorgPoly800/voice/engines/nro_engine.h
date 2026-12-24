/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// nro_engine.h — Bristol NRO oscillator (algo 35), Poly-800 DCOs.
// Port of bristol-0.60.11/bristol/nro.c operate()/param() for the
// TEND_FORMAT_P8 emulation (poly800Init sends (0/1,15,0)): five
// square tendencies + five saw tendencies (16'/8'/4'/2'/32'
// harmonics), each a Bristol "tendency" generator with ramp 8,
// drain 0.98, limits +-12 (BRISTOL_VPO), plus the sync-out square
// tendency (index TENDENCY_MAX). Tendency math is verbatim; levels
// are normalised (ls/12, harmonic gain value*4 -> value) like the
// other Bristol ports. Frequency input is Hz (fillFreqBuf dfreq);
// convertF2S fb = sr/(freq*2), tr = harmonic divisor / transpose
// factor + dt[]*detune, exactly as nro.c.
#pragma once
#include <array>
#include <vector>

namespace nro {

class Nro
{
public:
    void setSampleRate(double sr) { sampleRate_ = sr > 0 ? sr : 44100.0; }
    void reset();
    // Params as Bristol param() receives them (0..1 panel values,
    // transpose in semitones as sent by p800octave).
    void setFineTune(float v);               // param 0 (init 8192/16383)
    void setCoarseTune(float v);             // param 1 (init 8192/16383, DCO2 detune)
    void setTransposeSemis(float semis);     // param 2
    void setDetune(float v) { detune_ = v; } // param 3 (global detune)
    void setHarmonics(float h16, float h8, float h4, float h2)
    {
        harm_[0] = h16;
        harm_[1] = h8;
        harm_[2] = h4;
        harm_[3] = h2;
        harm_[4] = 0.0f;
    } // H32 init 0
    void setWave(float square, float saw)
    {
        square_ = square;
        saw_ = saw;
    }
    void setPulseWidth(float v); // param 13, clamped 0.1..0.9
    // freqHz/pwmMod/syncIn per-sample; out accumulated (+=, Bristol);
    // syncOut written (=) when non-null. keyOn resets tendencies
    // (initNROlocal on KEYON/REON).
    void render(const float* freqHz, const float* pwmMod, const float* syncIn, float* out, float* syncOut, int frames,
                bool keyOn);

private:
    struct Tendency
    {
        float climit = 12.0f, cfc = 0.0f, ls = 0.0f, lsv = 12.0f;
        float tr = 1.0f, gn = 1.0f;
        int flags = 0;
    };
    void genSquare(Tendency& t, const float* fb, const float* mb, const float* sb, float* ob, int frames);
    void genSaw(Tendency& t, const float* fb, const float* mb, const float* sb, float* ob, int frames);
    double sampleRate_ = 44100.0;
    float fine_ = 1.0f, coarse_ = 1.0f, transpose_ = 1.0f;
    float detune_ = 0.0f, square_ = 1.0f, saw_ = 0.0f, pw_ = 0.5f;
    float harm_[5] = {0, 0, 0, 0, 0};
    std::array<Tendency, 21> tend_{}; // 0-4 sq, 5-9 saw, 20 sync
    float syncLsv_ = 12.0f;
    std::vector<float> fb_, fbm_, pwmb_, sb_;
};

} // namespace nro
