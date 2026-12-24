/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <array>
#include <cstdint>
#include <vector>

// Bristol - Crumar Roadrunner voice core.
// Port of Bristol 0.60.11 bristol/bristolroadrunner.c
// operateOneRoadrunnerVoice + operateRoadrunnerPreops:
//   sound[0..2] algo 19 ARP DCO (arpdco.c: PD-sine "ramp" table,
//     square = ramp(phase) - ramp(phase+width), width+PWM clamp
//     50..975, io[5] sine taken as the "tri" output, exactly as
//     Bristol wires tribuf to io[5] with io[6] NULL)
//   sound[3] algo 1 ADSR (envelope.c), sound[4] algo 2 DCA,
//   sound[5] algo 16 LFO triangle (lfo.c, 0.1 + v^3*20 Hz,
//     sync-to-note-on set in roadrunnerConfigure: 5/1 = 8092)
//   effect[0] algo 22 reverb (reverb.c), effect[1] algo 12
//     Dimension chorus (dimensionD.c), chained reverb ->
//     Dimension as in audioEngine.c.
// Oscillator wiring from brightonRoadRunner.c Init/Configure:
//   osc0 (Mid)  transpose x1,   gain 1 (0/3=16383), mix gain 1
//   osc1 (Treble) transpose x2 (1/1=3), gain = Treble knob
//     (dispatch 1/3), mix gain 12
//   osc2 (Bass) transpose x0.5 (2/1=1), gain = Bass knob
//     (dispatch 2/3), mix gain 12
//   No split: Configure sends 126/5=127 (lowsplit 127) and
//   126/6=0 (highsplit 0), so all three oscillators always play.
//   Detune routine: osc0 tune centre, osc1/osc2 opposite
//   (arpdco tune case 2, +/-7 semitone law). PulseWidth routine:
//   PW sends v/2, 3v/4, v to osc0/1/2.
// Waveform pairs (roadrunnerMidiWF): Bass pair -> osc2 flags,
//   Mid pair -> osc0, Treble pair -> osc1. Both switches off =
//   sine ("tri") for Bass/Treble, but silence for Mid (the Mid
//   branch has no tri case in Bristol); first on/second off =
//   ramp; first off/second on = square; both on = ramp+square.
// Envelope: attack fixed 2/16383 and sustain 0 in Configure
//   (electric-piano decay), decay = Decay knob (3/1), release =
//   Release knob (3/3), gain = Volume (3/4), TouchSense (3/5)
//   switches velocity tracking of the gain.
// LFO: modbuf = lfobuf * pwm (pwm = PWM knob * 128, 126/3) feeds
//   DCO width; vibrato adds lfobuf * (Vibrato*0.25) to the step
//   buffer; tremelo adds lfobuf * Tremelo to the envelope buffer.
//   LFO Multi off = one global LFO (preops), on = per-voice LFO.
// Effects (raw param writes in roadrunnerGlobalController, so
//   panel labels are shifted vs the operators, kept faithful):
//   Chorus Wet d17 -> Dimension SPEED (raw step/sample),
//   ChorusD1 d18 -> DEPTH, ChorusD2 d19 -> SCAN,
//   ChorusSpeed d20 -> GAIN. Reberb Wet d21 -> reverb DELAY,
//   Reverb Cross d22 -> routine is roadrunnerMidiNull in Bristol
//   (dispatch assignment bug: OPTS 18 omitted, 19 duplicated), so
//   reverb FEEDBACK stays at its reset value 0.6 and d22 is
//   inert; Reverb Feed d23 -> CROSSOVER, Reverg Length d24 ->
//   WET. LEFT/RIGHT reverb gains stay at reset 1.
// Polyphony: 64 voices (electric piano; Bristol allocates from
//   its voice pool, no Roadrunner-specific cap in
//   bristolroadrunner.c), oldest-releasing then oldest stealing.
class RoadrunnerVoice
{
public:
    static constexpr int kDevices = 28; // ACTIVE_DEVS
    static constexpr int kVoices = 64;

    struct Params
    {
        // Defaults = memory/roadrunner/roadrunner0.mem 0..27:
        // Mods 0..3, Opts 4..25, Bass/Treble 26..27.
        float d[kDevices] = {0.5f,
                             0.0833333358168602f,
                             0.0833333358168602f,
                             0.7916666865348816f,
                             0.5025634765625f,
                             1.0f,
                             0.7639911770820618f,
                             1.0f,
                             0.0f,
                             0.0f,
                             1.0f,
                             1.0f,
                             1.0f,
                             0.6180467009544373f,
                             0.042673371732234955f,
                             0.0f,
                             0.0210612453520298f,
                             0.9285714030265808f,
                             0.0963597223162651f,
                             0.8115241527557373f,
                             0.30785995721817017f,
                             0.5f,
                             0.8442379236221313f,
                             0.7766273021697998f,
                             0.5201275944709778f,
                             1.0f,
                             0.9968299269676208f,
                             1.0f};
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
    struct Voice
    {
        bool active = false;
        bool gate = false;
        int note = -1;
        float velocity = 0.9f;
        uint64_t age = 0;
        float phase[3] = {0, 0, 0};
        float lfoPhase = 0.0f; // per-voice (MULTI_LFO)
        int envState = 0;      // 0 done 1 attack 2 decay 3 sustain 4 release
        float cgain = 1.0f;
        float egain = 0.0f;
    };

    float rampAt(float pos) const;
    void renderFx(int frames, float* mono, float* outL, float* outR);

    Params params_;
    double sampleRate_ = 44100.0;
    std::array<Voice, kVoices> voices_{};
    uint64_t ageCounter_ = 0;
    std::array<float, 1024> rampTable_{};
    bool tableBuilt_ = false;
    float lfoPhase_ = 0.0f; // global (preops) LFO
    std::vector<float> monoBuf_;
    static constexpr int kDMax = 32768;
    std::vector<float> revHist_;
    int revStart_[6] = {0, 0, 0, 0, 0, 0};
    int revEnd_[6] = {0, 0, 0, 0, 0, 0};
    int revPtr_[6] = {0, 0, 0, 0, 0, 0};
    float revDelaySeen_ = -1.0f;
    bool revInit_ = false;
    static constexpr int kHistSize = 4096;
    std::array<float, kHistSize> dimHist_{};
    int dimIn_ = 0;
    float dimOut_ = 0.0f, dimScanR_ = 0.0f, dimScanP_ = 0.0f;
    float dimCg_ = 0.0f;
    int dimDir_ = 0;
};
