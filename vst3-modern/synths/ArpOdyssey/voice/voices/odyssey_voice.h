/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// odyssey_voice.h — Bristol - ARP Odyssey voice core.
//
// Ports the Bristol Odyssey voice (bristol/bristolodyssey.c:
// odysseyPreops + operateOneOdyssey + odysseyController, panel
// dispatch in brighton/brightonOdyssey.c) as a single monophonic
// voice with duophonic VCO2 (A_VCO_DUAL). Bristol originals are
// ground truth; defaults = factory memory odyssey11.mem
// (memory/odyssey/, loaded by odysseyConfigure at startup,
// initmem = 11), decoded device-by-device. The .mem files hold 60
// device floats (header count 60) although DEVICE_COUNT/ACTIVE_DEVS
// are 61: device 60 (VCO2-Dual) is not in the files, so factory
// slots seed it as 1 (dual off, the Bristol engine default
// mixflags = 0). Device 54 is -6.0 in every factory file and
// device 59 is 1.0 in every factory file; seeded as-is (see
// BrightonShim.c) — 54 nonzero = multitrig off, 59 = PPC Sharp on,
// exactly as Bristol dispatches them on memory load.
//
// Operators (bristolOdysseyInit sound[] order):
//   0/1 ARP DCO (algo 19) x2, 2 LFO (16), 3 filter (3), 4 ADSR (1),
//   5 amplifier (2), 6 noise (4), 7 AR envelope (1), 8 ringmod (20),
//   9 HPF (10), 10 grooming envelope (1).
//
// Chain (operateOneOdyssey order):
//   preops: noise; LFO sine/square/S&H (S&H input = shmix, the
//           S/H mixer output built from the PREVIOUS block's osc
//           buffers, as Bristol's global buffers do)
//   AR + ADSR envelopes (auto-repeat retrigger on LFO square
//           rising edge, arAuto/adsrAuto)
//   VCO1 (freq = key pitch, FM mods 0/1, PWM mod 2) -> ramp/square
//   VCO2 (freq = key pitch, or the dual second pitch when
//           VCO2-Dual is on; FM mods 3/4, PWM mod 5, sync from
//           VCO1 ramp) -> ramp/square
//   ringmod (VCO1 square x VCO2 square)
//   mixer (mods 9/10/11: noise-or-ringmod, VCO1 ramp/square,
//           VCO2 ramp/square) -> VCF (mods 12/13/14) -> HPF
//   + shmix * S/H-Gain (mod 8, post-HPF, verbatim Bristol)
//   amplifier, control = groomingEnv * VCA-Gain
//                        + selectedEnv(ADSR/AR) * VCA-EnvLvl^2
//
// Mod table (odysseymods mod[0..16]): each entry is a continuous
// slider (gain = value^2, oContMod) plus a switch selecting one of
// two source buffers (oSwitchMod: value 1 -> first buffer, value 0
// -> second). PW mods (2/5) have o1gain = o2gain = 512 wavetable
// samples. FM mods add the source to the wavetable step buffer
// (freqbuf); sources are LFO sine/square (+-1 / +-2/3), S&H
// (shmix scale), ADSR (0..11 internal). Port scale: envelope
// buffers x12, osc/noise audio x24, LFO tables as-is — the same
// internal-units convention as the other Bristol voice ports.
//
// Bristol quirks kept:
//   * oSwitchMod sets gain = cgain (linear) while oContMod sets
//     gain = cgain^2; whichever dispatched last wins in Bristol.
//     Memory load dispatches in device order (sliders before their
//     switches), so the loaded state is linear; moving a slider
//     afterwards makes it squared. A stateless parameter set
//     cannot reproduce dispatch order; the squared oContMod law is
//     used uniformly (documented deviation, same class as the
//     level normalization below).
//   * Repeat switches are inverted in the engine: device 53/55
//     value 0 = REPEAT, 1 = KBD; device 54 value 0 = multitrig
//     (AUTO), nonzero = off; device 60 value 0 = dual ON.
//     Params below store the musical meaning; the processor and
//     editor invert at the panel seam.
//   * VCF Mod 1 slider is either filter key tracking (switch 43
//     = 0, odysseyFiltOpt sends it to filter param 3) or S/H-mix
//     filter mod (43 = 1).
//   * AR envelope: decay = release = AR-Release slider
//     (arAutoTrig sends both), sustain = ~0 in REPEAT
//     (7,2,100) or 1.0 in KBD (7,2,16383), gain 1.
//   * Grooming envelope constants from odysseyInit: attack
//     20/16384, decay 1000/16384, sustain 1, release 50/16384,
//     gain 1, velocity tracking off.
//   * Ringmod gains from odysseyInit: param0 = 2, param1 =
//     128/16384*2, param2 = 4, gain = 0.0833*p0*p1*p2; in port
//     scale (osc/24) that is product * 0.25.
//   * Filter type: panel switch toggles type 4 (Huovilainen, alt
//     panel, odysseyInit 3,4,4) / type 0 (Chamberlain, main
//     panel). Filter mod amount 1 (3,2,16383), key tracking from
//     VCF Mod 1 in KBD position.
//   * PPC Flat/Sharp: gtune = -1/+1 semitone (odysseyController
//     cases 57/59); Trill: LFO sine * 0.2 added to both freq
//     buffers (step units).
//   * S/H trigger KBD (switch 28 = 1): lfosh holds the S/H value
//     sampled at key-on instead of following the LFO S&H.
//
// Deviations (documented): levels normalized to port scale (+-1);
// Bristol's mixer gain (value^2 * 96 into internal +-12 audio) is
// absorbed, mix gains are value^2 in port scale. Noise level:
// Bristol noise reset gain gives internal RMS ~0.12 (see Pro-One
// port note); port noise gain 0.2 matches that ratio. One voice:
// Bristol voicecount > 1 would run the LFO per-voice
// (A_LFO_MULTI) and disable dual/multitrig; the Odyssey is
// monophonic/duophonic, voicecount = 1 behaviour is ported.

#pragma once

#include "voice_common.h"
#include "../engines/arp_dco_engine.h"
#include "../engines/lfo_engine.h"
#include "../engines/adsr_envelope_engine.h"
#include "../engines/filter_engine.h"
#include "../engines/hpf_engine.h"
#include "../engines/amplifier_engine.h"
#include "../engines/noise_engine.h"

class OdysseyVoice
{
public:
    struct Params
    {
        // Defaults = odyssey11.mem devices 0..59 + device 60 = 1
        // (dual off). Device index in comments. Switch params
        // store the panel value (1 = first-named source in
        // oSwitchMod) except the inverted repeat/dual switches,
        // which store the musical meaning (see header).
        float glide = 0.0714286f;      // 0  value^2 * glidemax (proc)
        int transpose = 0;             // 1  0/1/2 -> panel kbd 36/48/60
        float vco1Fm1 = 0.0714286f;    // 2
        float vco1Fm2 = 0.0f;          // 3
        float vco1Pw = 1.0f;           // 4
        float vco1Pwm = 0.8214285f;    // 5
        float vco1Coarse = 0.4928572f; // 6  tune +-7 st
        float vco1Fine = 0.4928572f;   // 7  fine +-0.5 st approx
        bool vco1Mod1Sin = true;       // 8  1 sine / 0 square
        bool vco1Mod2Sh = true;        // 9  1 S&H / 0 ADSR
        bool vco1PwmSine = true;       // 10 1 sine / 0 ADSR
        bool vco1Kbd = true;           // 11 1 KBD (x1) / 0 LFO (x0.125)
        float vco2Fm1 = 0.0f;          // 12
        float vco2Fm2 = 0.0f;          // 13
        float vco2Pw = 0.75f;          // 14
        float vco2Pwm = 0.3571429f;    // 15
        float vco2Coarse = 0.5f;       // 16
        float vco2Fine = 0.5607142f;   // 17
        bool vco2Mod1Sin = true;       // 18 1 sine / 0 S/H mix
        bool vco2Mod2Sh = true;        // 19 1 S&H / 0 ADSR
        bool vco2PwmSine = false;      // 20 1 sine / 0 ADSR
        bool vco2Sync = false;         // 21
        float shMix1 = 0.6785715f;     // 22
        float shMix2 = 0.0f;           // 23
        float shGain = 0.0f;           // 24 S/H output gain (mod 8)
        float lfoFreq = 0.6428571f;    // 25
        bool shMix1Ramp = true;        // 26 1 VCO1 ramp / 0 square
        bool shMix2Noise = false;      // 27 1 noise / 0 VCO2 square
        bool shTrigKbd = false;        // 28 1 KBD / 0 LFO
        float mix1 = 0.0f;             // 29 noise/ringmod level
        float mix2 = 0.75f;            // 30 VCO1 level
        float mix3 = 0.8571429f;       // 31 VCO2 level
        float vcfMod1 = 0.0f;          // 32 key-track or S/H amount
        float vcfMod2 = 0.0f;          // 33
        float vcfMod3 = 0.2142857f;    // 34
        float vcaEnvLvl = 1.0f;        // 35
        float cutoff = 0.0714286f;     // 36
        float resonance = 0.6964285f;  // 37
        float hpfCutoff = 0.0f;        // 38
        float vcaGain = 0.0f;          // 39
        bool mixNoise = false;         // 40 1 noise / 0 ringmod
        bool mixVco1Ramp = false;      // 41 1 ramp / 0 square
        bool mixVco2Ramp = false;      // 42 1 ramp / 0 square
        bool vcfMod1Sh = false;        // 43 panel 1 = KBD, 0 = S/H (filtOpt)
        bool vcfMod2Sh = true;         // 44 1 S&H / 0 LFO sine
        bool vcfMod3Adsr = false;      // 45 1 ADSR / 0 AR
        bool vcaAr = false;            // 46 1 AR / 0 ADSR
        float attack = 0.0357143f;     // 47
        float decay = 0.6535433f;      // 48
        float sustain = 0.25f;         // 49
        float release = 0.1259843f;    // 50
        float arAttack = 0.0714286f;   // 51
        float arRelease = 0.0892857f;  // 52 decay = release
        bool adsrRepeat = false;       // 53 device 0 = repeat
        bool multitrig = false;        // 54 device 0 = multitrig
        bool arRepeat = false;         // 55 device 0 = repeat
        bool noisePink = true;         // 56 1 pink / 0 white
        bool pitchFlat = false;        // 57 PPC flat -1 st
        bool pitchTrill = false;       // 58 PPC trill
        bool pitchSharp = true;        // 59 PPC sharp +1 st (factory 1)
        bool vco2Dual = false;         // 60 device 0 = dual on
        // Runtime (not panel):
        int filterType = 4; // panel switch: 4 alt / 0 main
        float velocity = 1.0f;
    };

    void setSampleRate(double sr);
    void update(const Params& p);
    // gate/trigger/pitch per sample; pitch normalized (0.5 = A440),
    // already includes bend, PPC gtune and glide (processor).
    // pitch2 is the duophonic VCO2 pitch (same as pitch when dual
    // is off or one note is held).
    void render(const float* gate, const float* trigger, const float* pitch, const float* pitch2, int frames,
                float* out);
    bool envelopeDone() const;

private:
    double sampleRate_ = 44100.0;
    Params params_;
    float arAutoTransit_ = 0.0f; // mods->arAutoTransit
    float shKbd_ = 0.0f;         // mods->shkbd

    noise::Noise noise_;
    lfo::Lfo lfo_;
    adsr::AdsrEnvelope arEnv_, adsrEnv_, groomEnv_;
    arpdco::ArpDco vco1_, vco2_;
    bristolfilter::Filter filter_;
    bristolhpf::HighPassFilter hpf_;
    amplifier::Amplifier amp_;

    bristolvoice::Scratch noiseBuf_, shmixBuf_, sineBuf_, squareBuf_;
    bristolvoice::Scratch shBuf_, arBuf_, adsrBuf_, groomBuf_;
    bristolvoice::Scratch osc1Ramp_, osc1Puls_, osc2Ramp_, osc2Puls_;
    bristolvoice::Scratch ringBuf_, mixBuf_, filtModBuf_, filtBuf_;
    bristolvoice::Scratch hpfBuf_, ampCtlBuf_, pitchModBuf_, pwmBuf_;
    bristolvoice::Scratch gateArBuf_, gateAdsrBuf_;
    // Previous block osc buffers for the S/H mixer (Bristol globals).
    bristolvoice::Scratch prevOsc1Ramp_, prevOsc1Puls_, prevOsc2Puls_;
    int prevFrames_ = 0;
};
