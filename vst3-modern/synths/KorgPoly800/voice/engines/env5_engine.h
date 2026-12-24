/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// env5_engine.h — Bristol ENV5S (algo 34), Poly-800 DEG1/2/3.
// Port of bristol-0.60.11/bristol/env5stage.c operate()/param().
// Stages: 0 attack rate->level1, 1 decay rate->level2 (break),
// 2 slope rate->level3 (sustain), 3 sustain, 4 release rate->
// level4, 5 end. Rates: 1/(v^2*sr*10) capped 0.5 (param()).
// Output current*cgain (Bristol *BRISTOL_VPO normalised out;
// cgain slews toward gain by 0.067/sample, verbatim).
// Init (poly800Init): level0 0, level1 1, rezero 0 (DEG3: 1),
// retrigger 1 (DEG1/2; DEG3 from param 46), gain DEG1/2 = DCO
// level, DEG3 gain 1, velocity flags from param 57 bits.
#pragma once

namespace env5 {

class Env5
{
public:
    void setSampleRate(double sr) { sampleRate_ = sr > 0 ? sr : 44100.0; }
    void reset()
    {
        state_ = 5;
        current_ = 0;
        cgain_ = 0;
    }
    // Panel values 0..1: attack/decay/slope/release are rates,
    // break/sustain are levels.
    void setDeg(float attack, float decay, float breakLevel, float slope, float sustain, float release);
    void setGain(float g) { gain_ = g; }
    void setVelocityOn(bool on) { velocityOn_ = on; }
    void setRezero(bool on) { rezero_ = on; }
    void setRetrigger(bool on) { retrigger_ = on; }
    // gate/trigger per block flags (Bristol voice flags at block
    // start): keyOn = fresh note, reOn = retrigger same voice,
    // keyOff = gate released this block. velocity 0..1.
    void render(bool keyOn, bool reOn, bool keyOff, float velocity, float* out, int frames);
    bool done() const { return state_ >= 5; }
    int state() const { return state_; }
    float current() const { return current_; }

private:
    float rate(float v) const;
    double sampleRate_ = 44100.0;
    float level_[5] = {0.0f, 1.0f, 0.1f, 0.5f, 0.0f};
    float rate_[4] = {0.1f, 0.3f, 0.3f, 0.2f};
    float gain_ = 1.0f;
    bool velocityOn_ = false, rezero_ = false, retrigger_ = true;
    int state_ = 5;
    float current_ = 0.0f, cgain_ = 0.0f;
};

} // namespace env5
