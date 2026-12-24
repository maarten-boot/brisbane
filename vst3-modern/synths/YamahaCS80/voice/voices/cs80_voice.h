/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <array>
#include <cstdint>
#include <vector>
#include "../engines/cs80_engine.h"
#include "../engines/cs80_envelope_engine.h"
#include "../engines/adsr_envelope_engine.h"
#include "../engines/filter_engine.h"
#include "../engines/lfo_engine.h"
#include "../engines/noise_engine.h"
#include "../engines/amplifier_engine.h"
#include "../engines/BristolChorus.h"

// Bristol - Yamaha CS-80 voice: the Bristol CS-80 emulation
// (bristolcs80.c operateOneCs80 / operateOneCs80Channel,
// cs80Controller, brightonCS80.c dispatch) FINISHED where Nick
// left it partial. 8 voices x 2 layers (CH-I / CH-II), each layer:
// PWM LFO (sound[0/6], algo 16) -> CS-80 osc (sound[1/7], algo 31,
// sine voices to SINEOUT bypass) + noise (sound[16], algo 4) ->
// HPF (sound[2/8]) -> LPF (sound[3/9], algo 3) modulated by the
// CS-80 filter envelope (sound[4/10], algo 32) -> sine mix ->
// VCA (sound[17], algo 2) under the amp ADSR (sound[5/11], algo 1).
// Globals: sub-oscillator LFO (sound[15]) to VCO/VCF/VCA, ring
// modulator (sound[12] LFO + sound[13] ADSR + sound[14] ringmod,
// algo 20), tremolo LFO (sound[18]), vibra-chorus (dimensionD
// operator, algo 13 - the CS-80 chorus Nick listed but never
// allocated), channel mix / pan / brilliance / key scaling from
// cs80Controller + operateOneCs80Channel verbatim formulas.
//
// WHAT WAS UNFINISHED IN BRISTOL 0.60.11 AND IS COMPLETED HERE
// (full list in README.txt):
//  * cs80Controller returned 0 for every operator != 126, so all
//    per-layer panel sliders (osc/filter/env) never reached the
//    operators. Completed: operator forwarding exactly as the
//    finished synths do (dispatch controller = sound index).
//  * sound[12..14] ring modulator and sound[18] tremolo were
//    allocated but never operated; no chorus operator existed.
//    Completed and wired to the dummy levers 53..57 / 72..75.
//  * ~50 visible devices dispatched to the dummy 126/101
//    (opts rows, mods panel, global levers). Completed with the
//    functions Nick reserved in the brightonCS80.c header comment
//    (env gain, nudge, env2->LPF, glide, detune, LFO sync,
//    noise/LFO multi, nudge depth) and CS-80 panel functions
//    (ring/tremolo/chorus, mods-panel performance controls).
//  * Filters: Nick set filter param 6 (HP=2 / LP=0) but the
//    default Huovilainen type ignores it ("dummy filter"
//    comment); the HPF here is Chamberlain HP (type 0, mode 2),
//    the LPF Huovilainen LP (type 4), as in the Voyager port.
//  * All four factory .mem are silent as shipped; startup
//    defaults below are a completed sounding patch (documented
//    values, both layers), factory slots seeded verbatim.
//  * Glide (126/0 in cs80Controller) had no panel device;
//    completed on opts devices 89/105 + mods knob 136 scale.
//
// Device map (brightonCS80.c locations + dispatch, memory order):
//  Layer CH-I 0..25, CH-II 26..51 (same layout +26):
//   +0 PWM LFO speed (0,0)   +1 PWM depth (126,24/25)
//   +2 pulse width (1/7,5)   +3 square on (wavelevel)
//   +4 ramp on (wavelevel)   +5 noise level (126,26/27)
//   +6 HPF cutoff (2/8,0)    +7 HPF resonance (resonance shim)
//   +8 LPF cutoff (3/9,0)    +9 LPF resonance (resonance shim)
//   +10..14 filter env IL/AL/A/D/R (4/10,0..4, release shim)
//   +15 filter level (126,28/29)  +16 sine level (1/7,2)
//   +17..21 amp ADSR A/D/S/R/gain (5/11,0..4, release shim)
//   +22 brilliance initial (126,11/15) +23 level initial (126,12/16)
//   +24 brilliance after (126,13/17)   +25 level after (126,14/18)
//  Globals 52..79: 52 CH-II tune/detune, 53..57 ring
//   attack/decay/depth/speed/mod [completed, panel labels],
//   58 sub wave (126,20 stepped
//   0..5), 59 sub speed (15,0), 60/61/62 sub->VCO/VCF/VCA
//   (126,21/22/23), 63/64 transpose I/II (stepped 0..5),
//   65..68 withdrawn dummies [completed: 65 glide time,
//   66 pitch-bend range, 67 mod-wheel depth, 68 aftertouch
//   amount], 69 channel mix (126,5), 70 overall brilliance
//   (126,6), 71 resonance scale (resonance shim), 72..75
//   tremolo speed/depth, chorus speed/depth [completed],
//   76..79 key brilliance L/H, key level L/H (126,7/8/9/10).
//  Opts 80..91 CH-I, 96..107 CH-II: +0 square level, +1 ramp
//   level (wavelevel), +2 brilliance', +3 brilliance'',
//   +4 filter brilliance (126,30/31), +5 pan (126,3/4),
//   +6 env gain, +7 nudge, +8 env2->LPF, +9 glide rate,
//   +10 velocity->filter, +11 amp-env->VCO [completed +6..+11].
//   92..95 / 108..111 withdrawn [completed: filter key-track,
//   PWM LFO sync, noise pink, osc gain].
//  Global opts 112..123: 112 global detune (NRP detune),
//   113 LFO key sync, 114 noise multi, 115 LFO multi,
//   116 nudge, 117 nudge depth, 118 layer I on,
//   119 layer II on, 120 ring on, 121 sub-osc on,
//   122 stereo width,
//   123 master gain trim [completed, Nick's global list].
//   124..132 withdrawn [completed: bend curve, velocity curve,
//   pressure curve, layer balance trim, HPF/LPF link,
//   env retrigger, legato, mono/poly, panel tune trim].
//  Mods panel 133..144 (panel labels EXP/WAH, SPEED/DEPTH,
//  TREM/CHOR/ON): 133 dual-push [completed: boost],
//   134 release scale (release shim), 135 attack scale,
//   136 trem/chorus speed knob, 137 trem/chorus depth knob,
//   138..141 rockers [completed: sustain, layer I/II
//   select, glide on, portamento], 142 tremolo on,
//   143 chorus on, 144 trem/chorus master on.
//  145 tune (126,1), 146 volume (126,2). 147..179 memory
//  buttons + ribbon are panel-only (no host parameter).
class Cs80Voice
{
public:
    static constexpr int kDevices = 147; // d0..d146
    static constexpr int kVoices = 8;    // CS-80: 8 voices x 2 layers

    struct Params
    {
        // Completed sounding startup patch (see header note).
        // Layer template applied to CH-I (0..25) and CH-II
        // (26..51, detune via device 52); opts rows likewise.
        std::array<float, kDevices> d = [] {
            std::array<float, kDevices> a{};
            const float layer[26] = {
                0.20f, 0.30f, 0.50f, 1.0f,  1.0f,  0.0f, // pwm spd/depth, pw, sqr, ramp, noise
                0.15f, 0.20f, 0.65f, 0.25f,              // hpf c/r, lpf c/r
                0.30f, 0.80f, 0.20f, 0.40f, 0.30f,       // filt env IL AL A D R
                0.80f, 0.50f,                            // filter level, sine
                0.05f, 0.30f, 0.80f, 0.30f, 1.0f,        // amp ADSR + gain
                0.50f, 0.50f, 0.50f, 0.50f               // brill/level init/after
            };
            const float opts[12] = {
                0.80f, 0.80f, 0.50f, 0.30f, 0.60f, 0.50f, // sqr, ramp, brill', brill'', filt brill, pan
                0.70f, 0.50f, 0.0f,  0.0f,  0.30f, 0.0f   // env gain, nudge, env2lpf, glide, vel->filt, env->vco
            };
            for (int i = 0; i < 26; ++i)
            {
                a[i] = layer[i];
                a[26 + i] = layer[i];
            }
            for (int i = 0; i < 12; ++i)
            {
                a[80 + i] = opts[i];
                a[96 + i] = opts[i];
            }
            a[85] = 0.35f;
            a[101] = 0.65f; // pans I/II
            // Globals 52..79
            a[52] = 0.55f; // CH-II detune
            a[53] = 0.20f;
            a[54] = 0.40f;
            a[55] = 0.0f;
            a[56] = 0.30f;
            a[57] = 0.0f; // ring att/dec/depth/speed/mod
            a[58] = 0.0f;
            a[59] = 0.30f; // sub wave tri, speed
            a[60] = 0.15f;
            a[61] = 0.0f;
            a[62] = 0.0f; // sub depths
            a[63] = 0.0f;
            a[64] = 0.0f; // transpose
            a[65] = 0.0f;
            a[66] = 0.50f;
            a[67] = 0.50f;
            a[68] = 0.50f;
            a[69] = 0.50f;
            a[70] = 0.70f;
            a[71] = 0.70f; // mix, brill, res scale
            a[72] = 0.0f;
            a[73] = 0.0f;
            a[74] = 0.0f;
            a[75] = 0.0f; // touch response
            a[76] = 0.50f;
            a[77] = 0.50f;
            a[78] = 0.50f;
            a[79] = 0.50f; // key scaling
            // Withdrawn opts extras 92..95 / 108..111
            for (int b : {92, 108})
            {
                a[b] = 0.30f;
                a[b + 1] = 1.0f;
                a[b + 2] = 0.0f;
                a[b + 3] = 0.80f;
            }
            // Global opts 112..123
            a[112] = 0.50f;
            a[113] = 0.0f;
            a[114] = 0.0f;
            a[115] = 0.0f;
            a[116] = 0.50f;
            a[117] = 0.0f;
            a[118] = 1.0f;
            a[119] = 1.0f;
            a[120] = 1.0f;
            a[121] = 1.0f;
            a[122] = 1.0f;
            a[123] = 0.80f;
            for (int i = 124; i <= 132; ++i)
            {
                a[i] = 0.50f;
            }
            a[129] = 0.0f;
            a[130] = 1.0f;
            a[131] = 0.0f;
            a[132] = 0.0f;
            // Mods 133..144
            a[133] = 0.0f;
            a[134] = 1.0f;
            a[135] = 1.0f;
            a[136] = 0.40f;
            a[137] = 0.0f; // trem/chorus speed/depth
            a[138] = 0.0f;
            a[139] = 0.0f;
            a[140] = 1.0f;
            a[141] = 0.0f;
            a[142] = 1.0f;
            a[143] = 1.0f;
            a[144] = 1.0f;
            a[145] = 0.50f;
            a[146] = 0.90f; // tune, volume (cs80Configure)
            return a;
        }();
        float bendSemis = 0.0f; // pitch wheel / ribbon, scaled by d66 in processor
        float modWheel = 0.0f;  // CC1, depth d67
        float pressure = 0.0f;  // channel aftertouch, amount d68
    };

    void setSampleRate(double sr);
    void update(const Params& p) { params_ = p; }
    void noteOn(int note, float velocity);
    void noteOff(int note);
    void allNotesOff(bool soundOff);
    bool isActive() const;
    void render(int frames, float* outL, float* outR);

private:
    struct Layer
    {
        cs80::Cs80Osc osc;
        lfo::Lfo pwmLfo;
        bristolfilter::Filter hpf, lpf;
        cs80::Cs80Envelope filtEnv;
        adsr::AdsrEnvelope ampEnv;
    };
    struct Voice
    {
        Layer layer[2];
        adsr::AdsrEnvelope ringEnv;
        bool active = false, gate = false, trigPending = false;
        int note = -1;
        float velocity = 0.0f, pressure = 0.0f;
        float glideFrom = 69.0f, glideTo = 69.0f, glidePos = 1.0f;
        uint64_t age = 0;
    };

    float dev(int i) const { return params_.d[(size_t) i]; }
    void renderLayer(Voice& v, int ch, int frames, const float* pitch, const float* gate, const float* trig, float* out,
                     float keybrill, float keylevel, const float* subLfo, const float* noiseBuf);
    void ensure(int frames);

    Params params_;
    double sampleRate_ = 44100.0;
    std::array<Voice, kVoices> voices_;
    uint64_t ageCounter_ = 0;
    float lastNote_ = 69.0f;
    // Global operators (preops/postops in Bristol): noise, sub
    // LFO, ring LFO, tremolo LFO, chorus.
    noise::Noise noise_;
    lfo::Lfo subLfo_, ringLfo_, tremLfo_;
    BristolChorus chorus_;
    bool chorusPrepared_ = false;
    bool subTrigPending_ = false;
    std::vector<float> bufNoise_, bufSub_, bufRing_, bufTrem_, bufPitch_, bufGate_, bufTrig_, bufOsc_, bufSine_,
        bufFilt_, bufEnv_, bufAmp_, bufMod_, bufPwm_, bufLayer_, bufMix_, bufChorusIn_, bufChorusL_, bufChorusR_,
        bufSubV_, bufNoiseV_, bufPitchL_;
};
