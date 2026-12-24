/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// voyager_voice.h — Bristol - Moog Voyager voice core.
//
// Ports the Bristol Explorer voice (bristol/bristolexplorer.c:
// operateExpPreops + operateOneExpVoice + explorerPostops +
// expGlobalController, panel dispatch in
// brighton/brightonExplorer.c) as a single monophonic voice
// (explorerApp emulate.voices = 1), stereo out (dual filters).
// Bristol originals are ground truth; defaults = factory memory
// explorer0.mem (memory/explorer/, loaded by explorerConfigure
// at startup, location 0), 56 device floats in locations-table
// order (ACTIVE_DEVS = 56).
//
// Operators (bristolExpInit sound[] order): 0/1/2 Explorer DCO
// (algo 15, expdco.c waveform morph), 3 filter ADSR (1),
// 4 filter (3), 5 amp ADSR (1), 6 amplifier (2), 7 noise (4),
// 8 LFO (16), 9 second filter (3).
//
// Chain (operateOneExpVoice order, verbatim):
//   noise (preops) -> LFO tri/dramp(io6)/S&H (preops, or per
//   voice if LFO-Multi) -> filter ADSR -> mod buses (unless
//   source is osc3) -> osc3 (tracking or CC1 rate) [mix] ->
//   mod buses with osc3 source -> noise [mix] -> osc1 [mix,
//   sync-out] -> osc2 [mix, sync-in if Sync-1/2] -> filter env
//   * fenvgain + filter-mod buses -> filter1 -> filter2
//   (parallel L/R, or serial HP->LP mono if VCF-Mode) -> amp
//   ADSR -> amplifier L/R -> postops * 0.2.
//
// Bristol quirks kept verbatim:
//   * Mod bus source (0..4): tri, down-ramp (io[6] "lforamp"),
//     S&H (noise sampled at LFO wrap, gain/64), osc3 (gain/12),
//     ext. Shape (0..3): off (bus zero), key/on (onbuf=12,
//     gain*0.1), filter-env (adsrbuf, gain*0.1), on. Bus 1 is
//     scaled by mod wheel CC1, bus 2 is not (explorerMods c1).
//   * Mod dest (0..5): 0 = osc1+osc2+osc3 pitch, 1 = osc2,
//     2 = osc3, 3 = filter, 4 = filter space (second filter
//     only), 5 = waveform morph (all oscs; bus2 wins over bus1
//     for the wave-mod buffer). Equal dests merge bus1 into
//     bus2 AND still apply bus1 separately (double-count quirk).
//   * Osc pitch mod: freqbuf step += mbuf * 12; FM-1/3:
//     freqbuf += osc3buf * 1. Wave mod: wform = wave + mbuf.
//   * Filter cutoff: filter2 = VCF-Cutoff, filter1 =
//     clamp(cutoff + space - 0.5) (explorerFilter). Res/key
//     track go to both. VCF-Mode 0 = dual parallel LP (type 4,
//     stereo), 1 = serial Chamberlain HP (type 0, mode 2) into
//     LP, mono (explorerFilterMode).
//   * VCF-EnvLevel: fenvgain = (value - 0.5) * 2 (bipolar).
//   * Release-On off: both envelope releases are knob/10
//     (explorerRelease). Glide-On off: glide = 0
//     (explorerGlide, processor applies value^2 * 5 s).
//   * Osc3 without KBD-3: step = 0.001 + CC1 / (Freq-3 ? 4 : 1)
//     in wavetable-step units (transpose/tune still apply).
//   * Mixer switches value 1 = mixed in (MIX_* flags), despite
//     the "-off" device names. On/Off 0 = MASTER_ONOFF silence.
//   * Touch devices 54/55 are stored in memory; their audible
//     effect is through the PAN-X/PAN-Y dispatch target, applied
//     by the processor (see BrightonShim.c), not in the voice.
//   * Init constants (explorerInit): noise gain 16000/16383,
//     filter-env velocity off, filter-env gain 1. Filter mod
//     amount = 1 (filter.c reset), amp gain = Volume, velocity
//     scaling only if VCA-Veloc on.
//
// Deviations (documented, same class as the other Bristol
// ports): levels normalized to port scale (+-1 audio, envelope
// /12, DCO /24); Bristol internal gains (filter input x96,
// postops x0.2 kept) are absorbed into that normalization,
// keeping every panel gain law as Bristol has it. Mod-bus
// buffers are kept at Bristol scale internally so the
// step-domain conversions above stay exact. No audio input bus
// in the VST3 (synth-only, like the other Bristol plugins), so
// Mix-EXT and the ext mod source are silent in the host; the
// voice core still takes an external input buffer and the
// audit drives it directly. Pressure = 0. Negative oscillator
// steps clamp to a near-zero frequency instead of running
// backwards. LFO-Multi: mono voice, one LFO instance either
// way (phase persists across notes, as the preops LFO does).

#pragma once

#include <array>
#include "voice_common.h"
#include "../engines/explorer_dco_engine.h"
#include "../engines/lfo_engine.h"
#include "../engines/adsr_envelope_engine.h"
#include "../engines/filter_engine.h"
#include "../engines/amplifier_engine.h"
#include "../engines/noise_engine.h"

class VoyagerVoice
{
public:
    static constexpr int kDevices = 56; // ACTIVE_DEVS

    struct Params
    {
        // Panel devices 0..55 in locations-table order.
        // Defaults = explorer0.mem (see header).
        std::array<float, kDevices> d = {0.19779546558856964f,
                                         3.0f,
                                         0.4904356002807617f,
                                         0.8442379236221313f,
                                         0.0f,
                                         0.0f,
                                         1.0f,
                                         0.03131103515625f,
                                         0.0f,
                                         0.0f,
                                         3.0f,
                                         0.0f,
                                         3.0f,
                                         0.6361234784126282f,
                                         0.5f,
                                         3.0f,
                                         0.2063823789358139f,
                                         0.4923190176486969f,
                                         2.0f,
                                         0.3610123097896576f,
                                         0.0f,
                                         0.0f,
                                         1.0f,
                                         0.0f,
                                         0.8381090760231018f,
                                         0.9828658103942871f,
                                         0.9206680655479431f,
                                         0.7479724884033203f,
                                         1.0f,
                                         0.0f,
                                         1.0f,
                                         1.0f,
                                         1.0f,
                                         0.0f,
                                         0.035524025559425354f,
                                         0.3983955979347229f,
                                         0.8022045493125916f,
                                         0.051300980150699615f,
                                         0.0f,
                                         0.046875f,
                                         0.024357914924621582f,
                                         0.07580909132957458f,
                                         0.08353674411773682f,
                                         0.9698241949081421f,
                                         0.0f,
                                         0.24432483315467834f,
                                         0.5692108273506165f,
                                         0.08099297434091568f,
                                         1.0f,
                                         0.7561589479446411f,
                                         1.0f,
                                         0.0f,
                                         1.0f,
                                         1.0f,
                                         0.04615384340286255f,
                                         0.0f};
        float velocity = 1.0f;
        float modWheel = 0.5f; // contcontroller[1] default
        float dev(int i) const { return d[(size_t) i]; }
    };

    void setSampleRate(double sr);
    void update(const Params& p);
    void resetEnvelopes();
    bool envelopeDone() const;

    // gate/trigger/pitch per sample; pitch normalized
    // (0.5 = A440), already includes gtune, bend and glide
    // (processor). extIn: external input (may be nullptr =
    // silence). Stereo outputs outL/outR, frames long.
    void render(const float* gate, const float* trigger, const float* pitch, const float* extIn, int frames,
                float* outL, float* outR);

private:
    double sampleRate_ = 44100.0;
    Params params_;

    expdco::ExplorerDco osc1_, osc2_, osc3_;
    bristolfilter::Filter filt1_, filt2_;
    adsr::AdsrEnvelope filtEnv_, ampEnv_;
    noise::Noise noise_;
    lfo::Lfo lfo_;
    amplifier::Amplifier amp_;

    bristolvoice::Scratch noiseBuf_, triBuf_, drampBuf_, shBuf_;
    bristolvoice::Scratch fenvBuf_, mbuf1_, mbuf2_, mixBuf_;
    bristolvoice::Scratch oscBuf_, osc3Buf_, syncBuf_, pitchBuf_;
    bristolvoice::Scratch filtBuf_, filt2Buf_, aenvBuf_, extBuf_;
};
