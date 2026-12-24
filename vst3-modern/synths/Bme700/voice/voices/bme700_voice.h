/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <array>
#include <cstdint>

// Bristol - BME-700 voice core.
// Port of Bristol 0.60.11 bristol/bristolbme700.c
// (bme700Controller / bme700Preops / operateOneBme700 /
// bme700PostOps) plus the panel routines of
// brighton/brightonBME700.c (envelope, pwm, lfofreq,
// filterTracking, footage, resFilter) taken raw from the
// panel device values, and its Init constants.
// Operators (bristolBme700Init sound[] order):
//   [0,1] algo 16 LFO (lfo.c: tri +-1, square +-2/3,
//     freq = lower + (1-rate)^3 * upper because lfofreq
//     sends C_RANGE_MIN_1 - v; LFO1 lower = 0.01+0.5*d47,
//     upper = 5+195*0.5 from Init 0/5; LFO2 lower/upper
//     Init only 0.035 / 102.5 Hz; sync d44/d46; single
//     global LFO in preops unless Multi d43/d45)
//   [2] algo 35 NRO (nro.c TEND_FORMAT_BME, Init 2/15=1:
//     tendency0 genSquare2, tendencies1/2 genSquare from
//     zeroed locals, harmonics H16/H8/H4 = footage levels
//     *4, transpose 12/24/0 semis from footage, detune
//     d48^2 in multi-footage mode, drain = 1-d11 "Shape",
//     PW param from pwm(): man d13 -> pw=d9*0.5 else 0.5,
//     pwm mod amount d9*0.9, source env d14 / LFO tri-or-
//     square d7, double d6 adds LFO2; fine/coarse tune
//     Init 8192 centre)
//   [3] algo 14 FILTER2 resonator (filter2.c type 4
//     huovilainen24R, resFilter: cutoff 0.10..0.90 from
//     Res 1/2/4/8/16 switches, resonance/mix d52/d53 when
//     Res #/b d18 on else d54/d55, remix Init 12000/16383,
//     gain Init max, mod input zero)
//   [4] algo 14 FILTER2 main (type 3 huovilainen24ROB2
//     from Init 4/4=3, cutoff d33, resonance d32*0.30 in
//     the ROB2 code, mod amount d34, tracking d62 gated
//     by F-KBD/Mod d38, remix d63)
//   [5] algo 4 NOISE (noise.c: gain reset 1e-6, pink
//     switch d50, pink coefficient d51, single global
//     noise in preops unless Multi d64)
//   [6,7] algo 1 ENV x2 (envelope.c: attack d25/d28,
//     decay=release d26/d29, sustain max when ASR/AR
//     d24/d27 on else 0, gain d58/d61, velocity tracking
//     d56/d59, rezero d57/d60)
//   [8] algo 2 DCA (dca.c: out += in * mod)
// Chain (operateOneBme700, bufmerge gains verbatim):
//   freqbuf = note Hz (glide d8^2*5s when d12 on,
//     glidemax 5) + vibrato (env1/LFO mix d4/d5, tri/
//     square d0/d3, amount d10^2*96 Hz)
//   oscbuf = NRO; oscbuf = oscbuf*oscmix +
//     noise*(32-oscmix)*32, oscmix = d17*32
//   resbuf = resonator(oscbuf); filtbuf = main(oscbuf,
//     env/LFO scratch: env mix d30 * f_modmix d35*3 plus
//     LFO (3-f_modmix) unless F-KBD/Mod d38)
//   filtbuf = filtbuf*(32-resmix) + resbuf*resmix,
//     resmix = d39*32
//   out += filtbuf * (env mix d31 * a_modmix d40 +
//     LFO (1-a_modmix)*4, Mod1/2 d41, tri/square d42)
//   postops: out *= volume d76 * 0.025625
// Tuning d75: gtune = 1+(2^(1/12)-1)*(2*d75-1), applied
// once (+-1 semitone; Bristol also rebuilds its note
// table with gtune and the NRO multiplies it again).
// Internal levels are Bristol's (VPO 12, mixscaler 32);
// one documented output gain staging constant maps them
// to plugin level (Bristol's baudio->gain equivalent).
// Polyphony: 64 voices (Bristol voice pool, no BME-700
// cap in bristolbme700.c), oldest-releasing stealing.
class Bme700Voice
{
public:
    static constexpr int kDevices = 77; // 75 active + tuning/volume
    static constexpr int kVoices = 64;

    struct Params
    {
        // Defaults = memory/BME700/BME7001.mem devices
        // 0..74 (header algo "BME700", count 76, active
        // 75) + Tuning 0.5 / Volume 0.7 set by
        // BME700Configure (devices 75/76, not in memory).
        float d[kDevices] = {1.0099999904632568f,
                             0.8575233817100525f,
                             0.7655866742134094f,
                             1.0099999904632568f,
                             1.0099999904632568f,
                             0.0f,
                             0.0f,
                             1.0099999904632568f,
                             0.0947117954492569f,
                             0.5718091130256653f,
                             0.0526789166033268f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             1.0099999904632568f,
                             1.0f,
                             0.0f,
                             1.0099999904632568f,
                             1.0099999904632568f,
                             1.0099999904632568f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.4017023742198944f,
                             1.0099999904632568f,
                             0.11598807573318481f,
                             0.20032157003879547f,
                             0.2142857164144516f,
                             0.10982462763786316f,
                             0.23077596724033356f,
                             0.12995222210884094f,
                             0.5445594787597656f,
                             0.4281909167766571f,
                             1.0099999904632568f,
                             1.0099999904632568f,
                             0.0f,
                             0.27280935645103455f,
                             0.956337034702301f,
                             1.0099999904632568f,
                             1.0099999904632568f,
                             0.0f,
                             1.0f,
                             0.0f,
                             1.0f,
                             0.0f,
                             0.10414236783981323f,
                             1.0f,
                             0.0f,
                             0.0f,
                             1.0f,
                             0.0f,
                             0.924859881401062f,
                             0.8413510322570801f,
                             1.0f,
                             0.0f,
                             1.0f,
                             1.0f,
                             0.0f,
                             1.0f,
                             0.4798724055290222f,
                             0.6965952515602112f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.0f,
                             0.5f,
                             0.7f};
        float bendSemis = 0.0f;
    };

    void setSampleRate(double sr);
    void update(const Params& p) { params_ = p; }
    void noteOn(int note, float velocity);
    void noteOff(int note);
    void allNotesOff(bool soundOff);
    bool isActive() const;
    void render(int frames, float* outL, float* outR);

private:
    struct Tendency
    {
        float climit = 12.0f, cfc = 0.0f, ls = 0.0f;
        int flags = 0;
    };
    struct Env
    {
        int state = 0; // 0 done 1 attack 2 decay 3 sustain 4 release
        float cgain = 1.0f, egain = 0.0f;
        bool gateOn = false;
    };
    struct Filter
    {
        float az1 = 0, az2 = 0, az3 = 0, az4 = 0, az5 = 0;
        float ay1 = 0, ay2 = 0, ay3 = 0, ay4 = 0, amf = 0;
    };
    struct Voice
    {
        bool active = false, gate = false;
        int note = -1;
        float velocity = 0.9f;
        uint64_t age = 0;
        float cfreq = 0.0f; // glide current Hz (0 = fresh)
        Tendency tend[3];
        Env env[2];
        Filter filt[2];
        float lfoPhase[2] = {0.0f, 0.0f}; // multi LFOs
        float noiseCoff = 0.0f;           // pink local
    };

    float genSquare(Tendency& t, float fb, float mb, bool sqr2, float drain) const;
    float runFilter(Filter& f, bool rob2, float in, float mod, float cutoff, float resonance, float modAmt,
                    float tracking, float remix, float cfreq) const;
    float runEnv(Env& e, bool gate, float velocity, float attack, float decay, bool sustainMax, float gain,
                 float velTrack, bool rezero) const;

    Params params_;
    double sampleRate_ = 44100.0;
    std::array<Voice, kVoices> voices_{};
    uint64_t ageCounter_ = 0;
    float lfoPhase_[2] = {0.0f, 0.0f}; // global (preops) LFOs
    float noiseCoff_ = 0.0f;           // global pink local
    float lastFreq_ = 0.0f;            // glide source (last note)
    int32_t nx1_ = 0x67452301, nx2_ = (int32_t) 0xefcdab89;
    mutable int32_t dngx1_ = 0x67452301, dngx2_ = (int32_t) 0xefcdab89;
};
