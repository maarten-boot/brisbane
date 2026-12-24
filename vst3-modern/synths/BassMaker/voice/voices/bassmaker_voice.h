/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// bassmaker_voice.h — Bristol - BassMaker internal bass voice.
//
// Bristol 0.60.11 BassMaker is a GUI step sequencer with an
// empty engine stub (bristol/bristolbassmaker.c: operate()
// only sets BRISTOL_KEYDONE, global controller returns 0,
// one operator algo 17 never driven). The panel
// (brighton/brightonBassMaker.c, 820x410, 4 pages x 16 steps
// x 8 devices + 60 controls, ACTIVE_DEVS 532) and its two
// factory memories are real; the sound engine is finished
// here from Bristol's own operators, in the style of the
// finished Bristol monosynths (Pro-One / Axxe class bass):
//   * DCO: Bristol dco.c waveform family as polyBLEP saw +
//     square + square sub-oscillator one octave down.
//   * Filter: Bristol filter.c Chamberlain state-variable
//     lowpass (type 0), resonance with tanh drive, cutoff
//     opened by the filter envelope, velocity accent and
//     the per-step CONT knob (ctype dependent, processor).
//   * Envelopes: Bristol envelope.c exponential time laws
//     (attack ~10*a^2 s, decay/release ~10*d^3 s) with the
//     fixed bass patch below -- the BassMaker panel has no
//     synth knobs, so the patch is fixed and documented,
//     exactly as a hardware bass module paired with the
//     sequencer would be. Every panel device still has a
//     measured effect through the sequencer (note, octave
//     switch, velocity, cont, trigger mode, speed, duty,
//     direction, page active/select, memory, menu).
//   * Glide: pitch smoothing for tied steps (trigger mode
//     1) and CONT glide mode, Bristol glide law in the
//     processor (pitch buffer already smoothed).
#pragma once

#include "voice_common.h"

class BassMakerVoice
{
public:
    struct Params
    {
        float velocity = 0.9f;   // step velocity 0..1 (accent)
        float cont = 0.5f;       // step CONT knob 0..1
        float contCutoff = 0.0f; // CONT -> cutoff amount 0..1
        float modWheel = 0.0f;
    };

    void setSampleRate(double sr) { sampleRate_ = sr > 0 ? sr : 44100.0; }
    void update(const Params& p) { params_ = p; }
    void resetEnvelopes()
    {
        ampStage_ = filtStage_ = 0;
        ampLevel_ = filtLevel_ = 0.0f;
        gate_ = false;
    }
    bool envelopeDone() const { return ampStage_ == 0 && ampLevel_ <= 0.001f; }

    // gate/trigger/pitch per sample; pitch normalized
    // (0.5 = A440, bend+glide already applied by processor).
    void render(const float* gate, const float* trigger, const float* pitch, int frames, float* out);

private:
    double sampleRate_ = 44100.0;
    Params params_;
    double phase_ = 0.0, subPhase_ = 0.0;
    float svfLow_ = 0.0f, svfBand_ = 0.0f;
    // Bristol envelope.c style exponential segments.
    int ampStage_ = 0, filtStage_ = 0; // 0 idle 1 attack 2 decay 3 sustain 4 release
    float ampLevel_ = 0.0f, filtLevel_ = 0.0f;
    bool gate_ = false;
};
