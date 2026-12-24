/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// voyager_voice.cpp — Bristol - Moog Voyager voice. See
// voyager_voice.h. Chain and scalings follow bristolexplorer.c
// operateExpPreops / operateOneExpVoice / explorerPostops and
// brightonExplorer.c explorerFilter / explorerFilterMode /
// explorerRelease verbatim; mod-bus buffers are Bristol-scale.

#include "voyager_voice.h"
#include <cmath>
#include <algorithm>

using namespace bristolvoice;

namespace {
// Mod-bus flags (bristolexplorer.h).
constexpr int kModTri = 0x001, kModDramp = 0x002, kModSH = 0x004;
constexpr int kModOsc3 = 0x008, kModExt = 0x010;
constexpr int kShapeOff = 0x100, kShapeKey = 0x200;
constexpr int kShapeFiltEnv = 0x400, kShapeOn = 0x800;
constexpr int kOsc1Mod = 0x00010000, kOsc2Mod = 0x00020000;
constexpr int kOsc3Mod = 0x00040000, kFilterMod = 0x00080000;
constexpr int kFSpaceMod = 0x00100000, kWaveMod = 0x00200000;

struct Bus
{
    int flags;
    float gain;
};

// expGlobalController controllers 15/16: source/shape/dest are
// stepped panel values; flag = base << ivalue, dest 0 = all osc.
Bus makeBus(float source, float shape, float dest, float gain)
{
    Bus b{0, gain};
    b.flags |= kModTri << std::clamp((int) std::lround(source), 0, 4);
    b.flags |= kShapeOff << std::clamp((int) std::lround(shape), 0, 3);
    const int d = std::clamp((int) std::lround(dest), 0, 5);
    if (d == 0)
    {
        b.flags |= kOsc1Mod | kOsc2Mod | kOsc3Mod;
    }
    else
    {
        b.flags |= kOsc1Mod << d;
    }
    return b;
}
} // namespace

void VoyagerVoice::setSampleRate(double sr)
{
    if (sr <= 0.0)
    {
        return;
    }
    sampleRate_ = sr;
    osc1_.setSampleRate(sr);
    osc2_.setSampleRate(sr);
    osc3_.setSampleRate(sr);
    lfo_.setSampleRate(sr);
    filtEnv_.setSampleRate(sr);
    ampEnv_.setSampleRate(sr);
    filt1_.setSampleRate(sr);
    filt2_.setSampleRate(sr);
}

void VoyagerVoice::update(const Params& p)
{
    params_ = p;
    const auto& d = p.d;

    // LFO (sound[8]): rate device 0, sync device 1 (any nonzero
    // value syncs; factory memory stores 3).
    lfo_.setRate(d[0]);
    lfo_.setSync(std::lround(d[1]) != 0);

    // Oscillators (sound[0..2]): waveform morph, transpose
    // steps, fine tune (osc1 tune never sent by the panel:
    // expdco reset 0.5), gain = mixer knob.
    osc1_.setWaveform(d[13]);
    osc1_.setTranspose((int) std::lround(d[12]));
    osc1_.setTune(0.5f);
    osc1_.setGain(d[25]);
    osc2_.setWaveform(d[16]);
    osc2_.setTranspose((int) std::lround(d[15]));
    osc2_.setTune(d[14]);
    osc2_.setGain(d[26]);
    osc3_.setWaveform(d[19]);
    osc3_.setTranspose((int) std::lround(d[18]));
    osc3_.setTune(d[17]);
    osc3_.setGain(d[27]);

    // Noise (sound[7]): explorerInit sends (7,0,16000).
    noise_.setGain(16000.0f / 16383.0f);
    noise_.setPink(false);

    // Filter ADSR (sound[3]): explorerInit sends (3,5,0)
    // velocity off, (3,4,16383) gain 1. Release knob/10 unless
    // Release-On (explorerRelease).
    const bool releaseOn = d[53] != 0.0f;
    filtEnv_.setAttack(d[39]);
    filtEnv_.setDecay(d[40]);
    filtEnv_.setSustain(d[41]);
    filtEnv_.setRelease(releaseOn ? d[42] : d[42] / 10.0f);
    filtEnv_.setGain(1.0f);

    // Filters (sound[4] + sound[9]): explorerFilter cutoff /
    // space / res / key-track; explorerFilterMode type/mode.
    // Mod amount 1 (filter.c reset param[2]).
    const bool serial = d[38] != 0.0f;
    filt1_.setCutoff(std::clamp(d[34] + d[35] - 0.5f, 0.0f, 1.0f));
    filt2_.setCutoff(d[34]);
    filt1_.setResonance(d[36]);
    filt2_.setResonance(d[36]);
    filt1_.setKeyTrack(d[37]);
    filt2_.setKeyTrack(d[37]);
    filt1_.setModAmount(1.0f);
    filt2_.setModAmount(1.0f);
    filt1_.setType(serial ? 0 : 4); // Chamberlain HP / Huovilainen LP
    filt1_.setMode(serial ? 2 : 0); // HP / LP
    filt2_.setType(4);
    filt2_.setMode(0);
    filt1_.setGain(1.0f);
    filt2_.setGain(1.0f);

    // Amp ADSR (sound[5]): gain = Volume (5,4), velocity
    // scaling only if VCA-Veloc (5,5) on.
    ampEnv_.setAttack(d[44]);
    ampEnv_.setDecay(d[45]);
    ampEnv_.setSustain(d[46]);
    ampEnv_.setRelease(releaseOn ? d[47] : d[47] / 10.0f);
    ampEnv_.setGain(d[49] * (d[48] != 0.0f ? p.velocity : 1.0f));
    amp_.setGain(1.0f);
}

void VoyagerVoice::resetEnvelopes()
{
    filtEnv_.reset();
    ampEnv_.reset();
}

bool VoyagerVoice::envelopeDone() const
{
    return ampEnv_.isDone();
}

void VoyagerVoice::render(const float* gate, const float* trigger, const float* pitch, const float* extIn, int frames,
                          float* outL, float* outR)
{
    if (frames <= 0 || !outL || !outR || !pitch)
    {
        return;
    }
    const Params& p = params_;
    const auto& d = p.d;
    fillZero(outL, frames);
    fillZero(outR, frames);
    if (d[50] == 0.0f) // MASTER_ONOFF
    {
        return;
    }

    float* noiseBuf = noiseBuf_.get(frames);
    float* triBuf = triBuf_.get(frames);
    float* drampBuf = drampBuf_.get(frames);
    float* shBuf = shBuf_.get(frames);
    float* fenvBuf = fenvBuf_.get(frames);
    float* mbuf1 = mbuf1_.get(frames);
    float* mbuf2 = mbuf2_.get(frames);
    float* mixBuf = mixBuf_.get(frames);
    float* oscBuf = oscBuf_.get(frames);
    float* osc3Buf = osc3Buf_.get(frames);
    float* syncBuf = syncBuf_.get(frames);
    float* pitchBuf = pitchBuf_.get(frames);
    float* filtBuf = filtBuf_.get(frames);
    float* filt2Buf = filt2Buf_.get(frames);
    float* aenvBuf = aenvBuf_.get(frames);
    float* extBuf = extBuf_.get(frames);

    // External input into the mix (startbuf): extgain = Mix-EXT
    // knob (controller 14), only if MIX_EXT switch on.
    if (extIn && d[29] != 0.0f)
    {
        for (int i = 0; i < frames; ++i)
        {
            extBuf[i] = extIn[i] * d[24];
        }
    }
    else
    {
        fillZero(extBuf, frames);
    }
    copyBuf(mixBuf, extBuf, frames);

    // Preops: noise, then LFO tri/dramp/S&H (S&H samples noise).
    noise_.render(noiseBuf, frames);
    lfo_.renderTriDrampSH(noiseBuf, trigger, triBuf, drampBuf, shBuf, frames);

    // Filter ADSR first (mod-bus shaping may read it). Bristol
    // adsrbuf scale: our envelope peaks 11/12, Bristol ~11.
    filtEnv_.render(gate, fenvBuf, frames);
    for (int i = 0; i < frames; ++i)
    {
        fenvBuf[i] *= 12.0f;
    }

    const Bus bus[2] = {makeBus(d[4], d[5], d[6], d[7]), makeBus(d[8], d[9], d[10], d[11])};

    // explorerMods: dest = source * shape * gain * c1, Bristol
    // scale. Shape off zeroes the bus. ext source reads the
    // current mix buffer (startbuf), as Bristol does.
    auto explorerMods = [&](const Bus& b, float* dest, float c1) {
        float gain = b.gain * c1;
        const float* mod = nullptr;
        switch (b.flags & 0xff00)
        {
            case kShapeOff:
                fillZero(dest, frames);
                return;
            case kShapeKey:
            case kShapeOn:
                mod = nullptr; // onbuf = BRISTOL_VPO constant
                gain *= 0.1f;
                break;
            case kShapeFiltEnv:
                mod = fenvBuf;
                gain *= 0.1f;
                break;
            default:
                fillZero(dest, frames);
                return;
        }
        const float* source = triBuf;
        switch (b.flags & 0xff)
        {
            case kModTri:
                source = triBuf;
                break;
            case kModDramp:
                source = drampBuf;
                break;
            case kModSH:
                source = shBuf;
                gain /= 64.0f;
                break;
            case kModOsc3:
                source = osc3Buf;
                gain /= 12.0f;
                break;
            case kModExt:
                source = mixBuf;
                break;
            default:
                source = triBuf;
                break;
        }
        // osc3/ext sources are port-scale audio; Bristol buffers
        // are 24x that (DCO /24 normalization), hence the extra
        // factor so mbuf stays Bristol-scale. S&H sampled the
        // port-scale noise buffer the same way.
        const float srcScale = (b.flags & (kModOsc3 | kModExt | kModSH)) ? 24.0f : 1.0f;
        for (int i = 0; i < frames; ++i)
        {
            dest[i] = source[i] * srcScale * (mod ? mod[i] : 12.0f) * gain;
        }
    };

    fillZero(mbuf1, frames); // bristolbzero(mbuf1/mbuf2)
    fillZero(mbuf2, frames);
    // Mod buses that do not need osc3 first (Bristol order).
    if (!(bus[0].flags & kModOsc3))
    {
        explorerMods(bus[0], mbuf1, p.modWheel);
    }
    if (!(bus[1].flags & kModOsc3))
    {
        explorerMods(bus[1], mbuf2, 1.0f);
    }

    // Wave-mod buffer: bus2 wins over bus1 (io[2] selection).
    auto waveModFor = [&]() -> const float* {
        if (bus[1].flags & kWaveMod)
        {
            return mbuf2;
        }
        if (bus[0].flags & kWaveMod)
        {
            return mbuf1;
        }
        return nullptr;
    };

    // Pitch with a step-domain addition (Bristol freqbuf):
    // step = 1024*freq/sr, freq += stepAdd*sr/1024.
    auto pitchWithStep = [&](float basePitch, float stepAdd) {
        double f = pitchToFreq(basePitch) + (double) stepAdd * sampleRate_ / 1024.0;
        if (f < 0.1)
        {
            f = 0.1;
        }
        return freqToPitch(f);
    };
    // Osc pitch-mod step addition from both buses (dest flag).
    auto oscStepAdd = [&](int destFlag, int i) {
        float add = 0.0f;
        if (bus[1].flags & destFlag)
        {
            add += mbuf2[i] * 12.0f;
        }
        if (bus[0].flags & destFlag)
        {
            add += mbuf1[i] * 12.0f;
        }
        return add;
    };

    // --- Osc3 first (may modulate / FM the others) -----------
    // Wave-mod for osc3 reads mbuf as computed so far; if a bus
    // source is osc3 its buffer is still zero here, exactly as
    // Bristol's zeroed mbuf before the osc3-source recompute.
    if (d[22] == 0.0f)
    {
        // No keyboard tracking: step = 0.001 + CC1/div.
        const float div = d[23] != 0.0f ? 4.0f : 1.0f;
        const float step = 0.001f + p.modWheel / div;
        const float basePitch = freqToPitch((double) step * sampleRate_ / 1024.0);
        for (int i = 0; i < frames; ++i)
        {
            pitchBuf[i] = pitchWithStep(basePitch, oscStepAdd(kOsc3Mod, i));
        }
    }
    else
    {
        for (int i = 0; i < frames; ++i)
        {
            pitchBuf[i] = pitchWithStep(pitch[i], oscStepAdd(kOsc3Mod, i));
        }
    }
    osc3_.render(pitchBuf, nullptr, waveModFor(), nullptr, osc3Buf, frames);
    if (d[32] != 0.0f) // MIX_OSC3
    {
        addInto(mixBuf, osc3Buf, frames);
    }

    // Mod buses with osc3 source, now that osc3 exists.
    if (bus[0].flags & kModOsc3)
    {
        explorerMods(bus[0], mbuf1, p.modWheel);
    }
    if (bus[1].flags & kModOsc3)
    {
        explorerMods(bus[1], mbuf2, 1.0f);
    }
    // Equal dests: bus1 merges into bus2 (and is still applied
    // separately below — Bristol quirk, kept).
    if ((bus[0].flags & 0xfff0000) == (bus[1].flags & 0xfff0000))
    {
        addInto(mbuf2, mbuf1, frames);
    }

    if (d[33] != 0.0f) // MIX_NOISE, gain = Mix-NSE knob
    {
        addScaledInto(mixBuf, noiseBuf, d[28], frames);
    }

    // --- Osc1 (sync-out for osc2) ----------------------------
    for (int i = 0; i < frames; ++i)
    {
        float add = oscStepAdd(kOsc1Mod, i);
        if (d[21] != 0.0f) // FM-1/3: freqbuf += osc3buf
        {
            add += osc3Buf[i] * 24.0f;
        }
        pitchBuf[i] = pitchWithStep(pitch[i], add);
    }
    osc1_.render(pitchBuf, nullptr, waveModFor(), nullptr, oscBuf, frames, syncBuf);
    if (d[30] != 0.0f) // MIX_OSC1
    {
        addInto(mixBuf, oscBuf, frames);
    }

    // --- Osc2 (only operated if mixed, as Bristol) -----------
    if (d[31] != 0.0f)
    { // MIX_OSC2
        for (int i = 0; i < frames; ++i)
        {
            pitchBuf[i] = pitchWithStep(pitch[i], oscStepAdd(kOsc2Mod, i));
        }
        // Osc2 output accumulates into the mix in Bristol
        // (io[1] = startbuf); render to oscBuf and add.
        osc2_.render(pitchBuf, nullptr, waveModFor(), d[20] != 0.0f ? syncBuf : nullptr, oscBuf, frames);
        addInto(mixBuf, oscBuf, frames);
    }

    // --- Filters ---------------------------------------------
    // adsrbuf *= fenvgain, then filter-mod buses merge in.
    const float fenvgain = (d[43] - 0.5f) * 2.0f;
    for (int i = 0; i < frames; ++i)
    {
        float m = fenvBuf[i] * fenvgain;
        if (bus[1].flags & kFilterMod)
        {
            m += mbuf2[i] * 4.0f;
        }
        if (bus[0].flags & kFilterMod)
        {
            m += mbuf1[i] * 4.0f;
        }
        fenvBuf[i] = m;
    }
    filt1_.render(mixBuf, fenvBuf, pitch, trigger, filtBuf, frames);

    // Filter-space buses merge after filter1: filter2 only.
    for (int i = 0; i < frames; ++i)
    {
        if (bus[1].flags & kFSpaceMod)
        {
            fenvBuf[i] += mbuf2[i] * 4.0f;
        }
        if (bus[0].flags & kFSpaceMod)
        {
            fenvBuf[i] += mbuf1[i] * 4.0f;
        }
    }
    const bool serial = d[38] != 0.0f;
    filt2_.render(serial ? filtBuf : mixBuf, fenvBuf, pitch, trigger, filt2Buf, frames);

    // --- Amp envelope -> amplifier L/R, postops * 0.2 --------
    ampEnv_.render(gate, aenvBuf, frames);
    // Parallel: L = filter1, R = filter2. Serial: filter2 ran
    // in-place on filtbuf, so both channels take its output.
    amp_.render(serial ? filt2Buf : filtBuf, aenvBuf, outL, frames);
    amp_.render(filt2Buf, aenvBuf, outR, frames);
    for (int i = 0; i < frames; ++i)
    {
        outL[i] *= 0.2f;
        outR[i] *= 0.2f;
    }
}
