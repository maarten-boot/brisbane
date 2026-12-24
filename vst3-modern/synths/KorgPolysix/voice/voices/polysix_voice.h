/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// polysix_voice.h — Bristol - Korg Polysix voice core.
//
// Ports the Bristol Polysix engine (bristol/bristolpoly6.c:
// poly6Controller + poly6Preops + operateOnePoly6, brighton/
// brightonPoly6.c dispatch) as 6 polyphonic voices (poly6Init:
// synth->voices = 6) plus one global preops section, exactly as
// Bristol splits it: the MG (LFO + delay ADSR + amplifier), the
// noise source and the PWM LFO run once in poly6Preops; each voice
// runs OSC + SUBOSC + filter ADSR/filter + amp ADSR/amplifier in
// operateOnePoly6. The vibrachorus (effect[0], algo 12 dimensionD)
// is global/stereo in the processor (Source/BristolChorus.h).
// Bristol originals are ground truth; defaults = factory memory
// poly11.mem (memory/poly/poly11.mem, algo "poly", loaded by
// poly6Configure at startup), decoded device-by-device.
// ACTIVE_DEVS = 33 (devices 0..32).
//
// Operators (bristolPoly6Init soundCount = 11):
//   sound[0] Prophet DCO (algo 8) = main OSC
//   sound[1] Prophet DCO (algo 8) = SUBOSC (pulse, -2/-1 oct/off)
//   sound[2] LFO (algo 16) = MG, tri output (io[1])
//   sound[3] filter (algo 3, type 4 from poly6Init (3,4,4))
//   sound[4] filter ADSR (gain max, poly6Init (4,4,16383))
//   sound[5] amplifier, sound[6] amp ADSR (gain = MasterVolume *
//            Amp-Gain, poly6Gain), sound[7] noise,
//   sound[8] LFO delay ADSR (decay 12000/16383, sustain 1,
//            release = amp Release knob via poly6Gain (8,3,v),
//            gain = LFO-Level knob (8,4)),
//   sound[9] LFO amplifier (MG = LFO * delay env),
//   sound[10] PWM LFO (algo 16, tri). The panel "Osc-Tuning" knob
//            dispatches (10,0): in Bristol it sets the PWM LFO
//            rate, not oscillator tuning. Kept verbatim.
// Init constants (poly6Init): subosc pulse width max (1,0,16383),
// subosc pulse on (1,6,16383).
//
// Panel wiring (brightonPoly6.c):
//   Waveform 0 tri / 1 ramp / 2 pulse / 3 pulse+PWM (poly6Waveform
//   (0,4/5/6) + (126,5) P6_PWM flag). PWM knob = pulse width
//   (0,0) and PWM depth pwmlevel = value*300 (126,4); pmodbuf =
//   PWM LFO tri * pwmlevel (poly6Preops bufmerge).
//   Subwave 0 = -2 oct, 1 = -1 oct, 2 = off ((1,1,0/1), (1,6)).
//   Transpose (0,1) DCO steps 0..3 (0.25/0.5/1/2).
//   MG destination (126,6): 0 VCA, 1 VCF, 2 VCO. MG amount scales
//   with the mod wheel (contcontroller[1], Bristol default 0.5):
//   VCO step += mg*cc1, VCF adsrbuf += mg*cc1, VCA adsrbuf =
//   adsrbuf*0.5 + mg*cc1*0.2 (operateOnePoly6 bufmerges; port
//   scale conversions x12 where Bristol adds internal levels).
//   LFO delay env gate: starts on the first key-on, releases only
//   on the last key-off (poly6Preops HAVE_STARTED logic).
//   Amp Env/Gate switch: gate = amp ADSR A/R 512/16383, D/S 1
//   (poly6Gain case 100). Amp env knobs also drive the LFO env
//   release (8,3).
//   Noise merge: oscbuf = oscbuf*96 + noise*48 (bufmerge), i.e.
//   noise at 0.5 relative level in port scale.
//   Chorus-Mode knob (100,0) stepped 0..3 sets dimensionD
//   speed/depth/scan via poly6Controller; Chorus-Depth knob
//   (100,1) is the dimensionD gain. Names are Bristol's.
//   Glide (126,0): value^2 * glidemax (5 s). Master tuning
//   (126,1): gtune = 1 + (2^(1/12)-1)*(value*2-1) (+-1 st).
//   Bend depth knob scales the panel pitch wheel (poly6ModCallback);
//   host pitch wheel uses the same depth, +-2 st at depth 1
//   (Bristol midi_pitch default 2). Mode Mono = unison (126,7),
//   Mode Poly = poly (126,8), Hold = BRISTOL_HOLD key-hold
//   (note-offs ignored while on). No arpeggiator device exists on
//   the Bristol Polysix panel, so none is invented here.
//
// Deviations (documented): levels normalized to port scale (+-1)
// like the other Bristol voice ports; osc+sub summed at 0.5 each
// for headroom, Bristol internal x96/x48 merges absorbed into the
// relative noise level above. Mod-bus coefficients keep Bristol
// bufmerge values with internal-scale conversions (x12).
#pragma once

#include "voice_common.h"
#include "../engines/prophet_dco_engine.h"
#include "../engines/lfo_engine.h"
#include "../engines/adsr_envelope_engine.h"
#include "../engines/filter_engine.h"
#include "../engines/amplifier_engine.h"
#include "../engines/noise_engine.h"

class PolysixVoice
{
public:
    struct Params
    {
        // Defaults = poly11.mem devices 0..32.
        float masterVolume = 0.9922f; // 0
        float masterTuning = 0.5f;    // 1
        float bendDepth = 0.5039f;    // 2
        int transpose = 2;            // 3 DCO steps 0..3
        int wave = 2;                 // 4 0 tri 1 ramp 2 pulse 3 pulse+PWM
        float pwm = 0.9571f;          // 5 pulse width + PWM depth
        float oscTuning = 0.3476f;    // 6 -> PWM LFO rate (10,0)
        int subwave = 0;              // 7 0 -2oct 1 -1oct 2 off
        float noise = 0.0f;           // 8
        float lfoFreq = 0.7498f;      // 9 MG rate
        float lfoDelay = 0.0607f;     // 10 MG env attack
        float lfoLevel = 0.1842f;     // 11 MG env gain
        int lfoDest = 1;              // 12 0 VCA 1 VCF 2 VCO
        float cutoff = 0.4759f;       // 13
        float resonance = 0.4332f;    // 14
        float vcfEnv = 0.6264f;       // 15
        float vcfKbd = 0.1451f;       // 16
        bool hold = false;            // 17
        bool modeMono = false;        // 18 unison
        bool modePoly = true;         // 19
        float vcfAttack = 0.0f;       // 20
        float vcfDecay = 0.0607f;     // 21
        float vcfSustain = 0.13f;     // 22
        float vcfRelease = 0.1969f;   // 23
        float vcaAttack = 0.0f;       // 24
        float vcaDecay = 0.5906f;     // 25
        float vcaSustain = 0.3345f;   // 26
        float vcaRelease = 0.1969f;   // 27 (also LFO env release)
        bool ampGate = false;         // 28 env/gate
        float ampGain = 0.8184f;      // 29
        int chorusMode = 1;           // 30 stepped 0..3 (speed)
        float chorusDepth = 0.0648f;  // 31 dimensionD gain
        float glide = 0.0f;           // 32
        // Runtime (not panel):
        float velocity = 1.0f;
        float lfoEnvRelease = 0.1969f; // (8,3): amp env knobs
                                       // send their value here
                                       // (poly6Gain case 99)
        float modWheel = 0.5f;         // contcontroller[1] default
    };

    void setSampleRate(double sr);
    void update(const Params& p);
    // gate/trigger/pitch per-sample; mg/noise/pmod from
    // PolysixGlobal preops. out overwritten, mono.
    void render(const float* gate, const float* trigger, const float* pitch, const float* mg, const float* noise,
                const float* pmod, int frames, float* out);
    bool envelopeDone() const;

private:
    double sampleRate_ = 44100.0;
    Params params_;
    prophetdco::ProphetDco osc_, sub_;
    adsr::AdsrEnvelope filtEnv_, ampEnv_;
    bristolfilter::Filter filter_;
    amplifier::Amplifier amp_;
    bristolvoice::Scratch oscBuf_, subBuf_, mixBuf_, fenvBuf_;
    bristolvoice::Scratch filtModBuf_, filtBuf_, aenvBuf_, ampModBuf_;
    bristolvoice::Scratch pitchModBuf_;
};

// Global preops (poly6Preops): MG LFO + delay env + amplifier,
// noise, PWM LFO. Runs every block (LFOs free-run, as in Bristol).
class PolysixGlobal
{
public:
    void setSampleRate(double sr);
    void update(const PolysixVoice::Params& p);
    // anyGate: at least one voice gated (HAVE_STARTED logic).
    void render(bool anyGate, int frames);
    const float* mg() const { return mgBuf_.buf.data(); }
    const float* noise() const { return noiseBuf_.buf.data(); }
    const float* pmod() const { return pmodBuf_.buf.data(); }

private:
    double sampleRate_ = 44100.0;
    PolysixVoice::Params params_;
    lfo::Lfo mgLfo_, pwmLfo_;
    adsr::AdsrEnvelope lfoEnv_;
    amplifier::Amplifier mgAmp_;
    noise::Noise noise_;
    bristolvoice::Scratch lfoBuf_, envBuf_, mgBuf_, noiseBuf_, pmodBuf_;
    bristolvoice::Scratch gateBuf_;
};
