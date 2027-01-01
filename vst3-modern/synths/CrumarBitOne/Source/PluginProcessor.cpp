/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BjEditorHost.h" // P4.7 (S-V19): Classic | Simple views
#include "BitOneRange.h"
#include "BitOneNames.h"
#include "FactoryMemories.h"
#include "BristolArpeggiator.h"
#include "BjLog.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
// Velocity curve exponents for address 69 stepped 0..25
// (audiothread.c mapVelocityCurve V_COUNT+0..25).
const float kVelPower[26] = {0.05f, 0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f, 0.7f, 0.8f, 0.9f, 1.0f, 1.1f, 1.2f,
                             1.3f,  1.4f, 1.5f, 1.6f, 1.7f, 1.8f, 1.9f, 2.0f, 2.2f, 2.4f, 2.6f, 2.8f, 3.0f};
// NRP ids (bristolmidiapi.h)
constexpr int kNrpGain = 16382;
constexpr int kNrpDetune = 16381;
constexpr int kNrpVelocity = 16380;
constexpr int kNrpDebug = 16379;
constexpr int kNrpGlide = 16378;
constexpr int kNrpEnable = 16377;

float clamp01(float v)
{
    return juce::jlimit(0.0f, 1.0f, v);
}

// Decimal value the panel entry pot computes for a raw 0..1
// scratch value (bitoneEntryPot: min + v*(max-min+1)/range).
float decimalOf(int addr, float raw)
{
    const auto& r = kBitOneRange[addr];
    return r.minV + raw * (r.maxV - r.minV + 1.0f);
}
int steppedOf(int addr, float raw)
{
    const auto& r = kBitOneRange[addr];
    int v = (int) decimalOf(addr, raw);
    if (v > (int) r.maxV)
    {
        v = (int) r.maxV;
    }
    if (v < (int) r.minV)
    {
        v = (int) r.minV;
    }
    return v;
}
// G32: host/Simple-view text of an address = the panel's two-digit entry display
// (bitoneEntryPot decimal, B1_INACTIVE shows 0). The value stays 0..1 (states,
// automation unchanged); typed text maps to the middle of that decimal's step.
juce::String displayOf(int addr, float raw)
{
    if (kBitOneRange[addr].flags & 1)
    {
        return "0";
    }
    return juce::String(steppedOf(addr, clamp01(raw)));
}
float rawOfText(int addr, const juce::String& t)
{
    const auto& r = kBitOneRange[addr];
    const float d = juce::jlimit(r.minV, r.maxV, (float) t.trim().getIntValue());
    return clamp01((d - r.minV + 0.5f) / (r.maxV - r.minV + 1.0f));
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout BitOneProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto addFloat = [&layout](const juce::String& id, const juce::String& name, float lo, float hi, float def) {
        layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{id, 1}, name,
                                                               juce::NormalisableRange<float>(lo, hi), def));
    };
    // Panel globals (devices 200/201 mode, 202 stereo, 203 tune,
    // 206/207 volumes, 226 mod, 227 bend).
    // whole steps (Single, Split, Double): the processor and the panel take (int); same 0..1 mapping as before
    layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"keyMode", 1}, "Key Mode",
                                                           juce::NormalisableRange<float>(0.0f, 2.0f, 1.0f), 0.0f));
    addFloat("stereo", "Stereo", 0.0f, 1.0f, 0.0f);
    addFloat("masterTune", "Master Tune", 0.0f, 1.0f, 0.5f);
    addFloat("volumeL", "Volume L", 0.0f, 1.0f, 0.8f);
    addFloat("volumeR", "Volume R", 0.0f, 1.0f, 0.8f);
    addFloat("modSlider", "Mod Slider", 0.0f, 1.0f, 0.0f);
    addFloat("bendSlider", "Bend Slider", 0.0f, 1.0f, 0.5f);
    // Data-entry addresses per layer. Lower defaults = factory
    // slot 0 (panel configure loads it); upper defaults = 0
    // (upper scratchpad starts zeroed in Bristol).
    for (int layer = 0; layer < 2; ++layer)
    {
        for (int addr = 0; addr < 200; ++addr)
        {
            float def = layer == 0 ? kFactoryMem[0].param[addr] : 0.0f;
            def = clamp01(def);
            layout.add(std::make_unique<juce::AudioParameterFloat>(
                juce::ParameterID{addrId(layer, addr), 1},
                (layer == 0 ? "Lower " : "Upper ") + juce::String(kBitOneName[addr]),
                juce::NormalisableRange<float>(0.0f, 1.0f), def,
                juce::AudioParameterFloatAttributes()
                    .withStringFromValueFunction([addr](float v, int) { return displayOf(addr, v); })
                    .withValueFromStringFunction([addr](const juce::String& t) { return rawOfText(addr, t); })));
        }
    }
    return layout;
}

BitOneProcessor::BitOneProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjLog("processor ctor");
    for (int l = 0; l < 2; ++l)
    {
        for (int i = 0; i < 6; ++i)
        {
            layers_[(size_t) l].voices[(size_t) i].index = i;
        }
    }
    // Bristol startup: bitoneInit defaults are in Params; configure
    // loads slot 0 into the lower layer and shims addresses
    // 189..0 (skipping inactive / no-load), sets volumes 0.8,
    // tune 0.5, single mode. Replicate so the plugin sounds right
    // before the editor is ever opened.
    for (int addr = 189; addr >= 0; --addr)
    {
        const auto& r = kBitOneRange[addr];
        if (r.flags & 1)
        {
            continue; // B1_INACTIVE
        }
        if (r.flags & 64)
        {
            continue; // B1_NO_LOAD
        }
        applyAddress(0, addr, clamp01(kFactoryMem[0].param[addr]), false);
    }
    layers_[0].params.lGain = layers_[0].params.rGain = 0.8f;
    layers_[1].params.lGain = layers_[1].params.rGain = 0.8f;
    layers_[1].params.lPan = layers_[1].params.rPan = 0.0f;
    for (int l = 0; l < 2; ++l)
    {
        for (int addr = 0; addr < 200; ++addr)
        {
            engineSnapshot_[(size_t) l][(size_t) addr] = rawAddr(l, addr);
            panelMirror_[(size_t) l][(size_t) addr] = rawAddr(l, addr);
        }
    }
    globalSnapshot_ = {0.0f, 0.0f, 0.5f, 0.8f, 0.8f, 0.0f, 0.5f, 0.0f};
    // G45 Save as in Split/Double: the upper layer into a second memory, linked as Bristol's two Saves (mode 196,
    // peer 198 in both); Single needs none
    presets.setSaveCompanion(
        [this](float* lower, int lowerSlot, float* upper, int upperSlot) {
            const int mode = juce::jlimit(0, 2, (int) apvts.getRawParameterValue("keyMode")->load());
            if (mode == 0)
            {
                return false;
            }
            for (int a = 0; a < 100; ++a)
            {
                if (auto* p = apvts.getRawParameterValue("b_p" + juce::String(a)))
                {
                    upper[a] = p->load();
                }
            }
            lower[198] = (float) (upperSlot - bjMemoryBase());
            upper[196] = (float) mode;
            upper[198] = (float) (lowerSlot - bjMemoryBase());
            return true;
        },
        "upper");
    presets.setStrictSaveTest(true);
}

void BitOneProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    sampleRate_ = sampleRate;
    for (auto& L : layers_)
    {
        for (auto& v : L.voices)
        {
            v.voice.setSampleRate(sampleRate);
        }
        L.globals.setSampleRate(sampleRate);
    }
    const size_t n = (size_t) std::max(64, samplesPerBlock);
    gateBuf_.assign(n, 0.0f);
    pitchBuf_.assign(n, 0.5f);
    mixL_.assign(n, 0.0f);
    mixR_.assign(n, 0.0f);
}

int BitOneProcessor::voiceLimit(int layer) const
{
    // bitoneInit: lower 6, upper 3; 126/2 halves the lower in
    // split/layer (upper configured count is already 3).
    if (layer == 1)
    {
        return 3;
    }
    return keyMode_ == 0 ? 6 : 3;
}

int BitOneProcessor::activeVoiceCount(int layer) const
{
    int n = 0;
    for (auto& v : layers_[(size_t) layer].voices)
    {
        if (v.active && v.gate)
        {
            ++n;
        }
    }
    return n;
}

float BitOneProcessor::mapVelocity(int layer, float vel01) const
{
    const float p = layers_[(size_t) layer].velPower;
    if (p == 1.0f)
    {
        return clamp01(vel01);
    }
    return std::pow(clamp01(vel01), p);
}

void BitOneProcessor::setAddrParam(int layer, int addr, float raw)
{
    raw = clamp01(raw);
    if (auto* p = apvts.getParameter(addrId(layer, addr)))
    {
        p->setValueNotifyingHost(p->convertTo0to1(raw));
    }
    engineSnapshot_[(size_t) layer][(size_t) addr] = raw;
    panelMirror_[(size_t) layer][(size_t) addr] = raw;
}

void BitOneProcessor::setGlobalParam(const char* id, float v)
{
    if (auto* p = apvts.getParameter(id))
    {
        p->setValueNotifyingHost(p->convertTo0to1(v));
    }
}

// ------------------------------------------------------------ translation
// Translate one data-entry address value into the engine message(s)
// the verbatim panel would send for it (entry pot + dispatch
// routine). Used for host automation, startup slot-0 shim and
// host program-change loads. Panel-originated edits arrive as
// engine messages directly (handleBrightonMsg).
void BitOneProcessor::applyAddress(int layer, int addr, float raw, bool /*fromPanel*/)
{
    auto& L = layers_[(size_t) layer];
    const auto& r = kBitOneRange[addr];
    const bool extended = addr >= 100;
    // Entry pot value: continuous raw*16383; stepped decimal for
    // addresses < 100, raw*16383 for extended (panel commented
    // out the stepped conversion in bitoneExtendedEntry).
    int v;
    if (r.type == 1 && !extended)
    {
        v = steppedOf(addr, raw);
    }
    else
    {
        v = (int) (clamp01(raw) * 16383.0f);
    }
    if (!extended && (r.flags & 1))
    {
        v = 0; // B1_INACTIVE forced zero in bitoneEntryPot
    }

    switch (addr)
    {
        case 0: // extended-entry toggle, dispatch is null
            return;
        case 1:
        case 2:
        case 3:
        case 53:
        case 54:
        case 55:
        case 81:
        case 87: // bitoneLFO: always sends to lower sid
        {
            if (v == 0)
            {
                return;
            }
            const int cont = addr == 1    ? 13
                             : addr == 2  ? 14
                             : addr == 3  ? 15
                             : addr == 53 ? 21
                             : addr == 54 ? 22
                             : addr == 55 ? 23
                             : addr == 81 ? 16
                                          : 24;
            applyEngineMsg(0, 126, cont, 16383);
            return;
        }
        case 24:
        case 25:
        case 26:
        case 27:
        case 35:
        case 36:
        case 37:
        case 38: // bitoneHarmonics
        {
            const int osc = addr >= 35 ? 5 : 4;
            const int parm = addr - (addr >= 35 ? 35 : 24);
            const int base = addr >= 35 ? 35 : 24;
            if (v == 0)
            {
                bool any = false;
                for (int i = 0; i < 4; ++i)
                {
                    any = any || rawAddr(layer, base + i) > 0.0f;
                }
                if (!any)
                {
                    return; // last harmonic stays (Bristol)
                }
                applyEngineMsg(layer, osc, parm, 0);
                return;
            }
            applyEngineMsg(layer, osc, parm, v);
            const int exclAddr = addr >= 35 ? 96 : 95;
            // G33: a memory load keeps the stored footages (Bristol: exclusivity reads the scratchpad, which a
            // load does not write)
            if (!memLoading_ && rawAddr(layer, exclAddr) > 0.0f)
            {
                for (int i = 0; i < 4; ++i)
                {
                    if (base + i != addr && rawAddr(layer, base + i) > 0.0f)
                    {
                        applyEngineMsg(layer, osc, i, 0);
                        setAddrParam(layer, base + i, 0.0f);
                    }
                }
            }
            return;
        }
        case 64: // b1SetSplit
        {
            if (keyMode_ == 0)
            {
                return;
            }
            auto dec = [this](int l) { return steppedOf(64, rawAddr(l, 64)); };
            if (keyMode_ == 1)
            {
                highKey_ = dec(0) + 36;
                lowKey_ = (rawAddr(0, 121) > 0.0f ? dec(1) : dec(0)) + 1 + 36;
            }
            else if (rawAddr(0, 121) > 0.0f)
            {
                highKey_ = dec(0) + 36;
                lowKey_ = dec(1) + 1 + 36;
            }
            else
            {
                highKey_ = 127;
                lowKey_ = 0;
            }
            return;
        }
        case 65: // bitoneTranspose
        {
            int lt = -1, ut = -1;
            if (keyMode_ == 0)
            {
                lt = v;
            }
            else if (rawAddr(0, 122) > 0.0f)
            {
                if (layer == 1)
                {
                    ut = v;
                }
                else
                {
                    lt = v;
                }
            }
            else
            {
                ut = steppedOf(65, rawAddr(0, 65));
            }
            if (lt != -1)
            {
                layers_[0].transpose = lt - 12;
            }
            else
            {
                layers_[1].transpose = ut - 12;
            }
            return;
        }
        case 66:
        case 67:
        case 110:
        case 111:
        case 112:
        case 113:
        case 114:
        case 115:
        case 116:
        case 117:
        case 118:
            // bitoneStereo: recompute layer pans from volumes,
            // channel gains, stereo button and Bit100 flag.
            {
                const bool stereo = rawParam("stereo") > 0.5f;
                const bool bit100 = rawAddr(0, 118) > 0.0f;
                const float lvol = rawAddr(0, 66);
                const float uvol = bit100 ? rawAddr(1, 66) : rawAddr(0, 67);
                auto& lo = layers_[0].params;
                auto& up = layers_[1].params;
                if (stereo)
                {
                    lo.lPan = lvol * rawAddr(0, 112);
                    lo.rPan = lvol * rawAddr(0, 113);
                    up.lPan = uvol * rawAddr(0, 116);
                    up.rPan = uvol * rawAddr(0, 117);
                }
                else
                {
                    lo.lPan = lvol * rawAddr(0, 110);
                    lo.rPan = lvol * rawAddr(0, 111);
                    up.lPan = uvol * rawAddr(0, 114);
                    up.rPan = uvol * rawAddr(0, 115);
                }
                if (keyMode_ == 0)
                {
                    up.lPan = up.rPan = 0.0f;
                }
                return;
            }
        case 69: // bitoneVelocity NRP
        {
            const int idx = juce::jlimit(0, 25, v);
            if (keyMode_ == 0)
            {
                layers_[0].velPower = kVelPower[idx];
                layers_[1].velPower = kVelPower[idx];
            }
            else
            {
                L.velPower = kVelPower[idx];
            }
            return;
        }
        case 72: // bitoneOmni: sends chord reseq 0 (Bristol bug)
            applyEngineMsg(rawAddr(layer, 120) == 0.0f ? 1 : 0, 64, 17, 0);
            return;
        case 73: // bitoneMidi channel
        {
            int newchan = juce::jlimit(0, 15, v - 1);
            if (layer == 1 && rawAddr(0, 120) == 0.0f)
            {
                newchan = juce::jlimit(0, 15, steppedOf(73, rawAddr(0, 73)) - 1);
            }
            if (rawAddr(layer, 72) > 0.0f)
            {
                L.channel = newchan; // omni: not sent to engine
                return;
            }
            if (rawAddr(0, 120) == 0.0f)
            {
                layers_[0].channel = newchan;
                layers_[1].channel = newchan;
            }
            else if (layer == 1)
            {
                layers_[0].channel = newchan; // layer->sid2 bug
            }
            else
            {
                layers_[0].channel = newchan;
            }
            return;
        }
        case 74:
        case 75:
        case 130:
        case 131:
        case 193:
        case 194:
        case 195:
            // Memory search / save-other: panel-only actions, no
            // engine message. Host automation of these is inert;
            // the panel path performs them verbatim.
            return;
        case 76: // bitoneRelease panic (lower sid only in panel)
            if (v != 0)
            {
                allNotesOff(-1, false);
            }
            return;
        case 80: // unison via range 126/7 (panel button does both)
            applyEngineMsg(layer, 126, 7, v);
            return;
        case 95:
        case 96: // harmonic exclusivity enable
        {
            if (v == 0 || memLoading_) // G33: not while loading a memory (see bitoneHarmonics above)
            {
                return;
            }
            const int osc = addr == 95 ? 4 : 5;
            const int base = addr == 95 ? 24 : 35;
            float value = 1.0f;
            for (int i = 0; i < 4; ++i)
            {
                if (rawAddr(layer, base + i) > 0.0f)
                {
                    applyEngineMsg(layer, osc, i, (int) (value * 16383.0f));
                    if (value == 0.0f)
                    {
                        setAddrParam(layer, base + i, 0.0f);
                    }
                    if ((value -= 1.0f) < 0.0f)
                    {
                        value = 0.0f;
                    }
                }
            }
            return;
        }
        case 97: // bitoneFilter: stepped 2 -> 4
            applyEngineMsg(layer, 6, 4, v == 2 ? 4 : v);
            return;
        case 119: // bitoneDetune NRP, value = v/50
            layers_[0].params.detuneOn = (v / 50) != 0;
            layers_[1].params.detuneOn = (v / 50) != 0;
            return;
        case 123: // NRP enable, both layers
            layers_[0].nrpEnable = v != 0;
            layers_[1].nrpEnable = v != 0;
            return;
        case 138: // bitoneGlide NRP: glidemax = raw * 30
            layers_[0].glideMax = clamp01(raw) * 30.0f;
            layers_[1].glideMax = clamp01(raw) * 30.0f;
            return;
        case 139: // emulation gain NRP (unused by BitOne postops)
            layers_[0].emuGain = clamp01(raw) * 4.0f;
            layers_[1].emuGain = clamp01(raw) * 4.0f;
            return;
        case 158: // chord relearn
            applyEngineMsg(layer, 64, 16, 0);
            applyEngineMsg(layer, 64, 17, v != 0 ? 1 : 0);
            return;
        case 165: // seq relearn
            applyEngineMsg(layer, 64, 32, 0);
            applyEngineMsg(layer, 64, 38, v != 0 ? 1 : 0);
            return;
        default:
            break;
    }
    applyEngineMsg(layer, r.op, r.cont, v);
}

// ------------------------------------------------------------ engine msgs
// One Bristol engine message (controller/operator/value, value
// 0..16383 continuous or small stepped integer), as sent by the
// panel dispatch or translated from a host address above.
void BitOneProcessor::applyEngineMsg(int layer, int controller, int oper, int value)
{
    auto& L = layers_[(size_t) layer];
    auto& P = L.params;
    const float v = clamp01(value / 16383.0f);
    const bool on = value != 0;

    // Arpeggiator/sequencer/chord: controller 125 from the
    // data-entry table, 64 from fillSequencer/relearn/omni.
    if (controller == 125 || controller == 64)
    {
        auto stepped = [value](int addr) {
            // Extended stepped values arrive raw*16383; fill/
            // relearn values arrive as small integers.
            if (value > 16)
            {
                return steppedOf(addr, clamp01(value / 16383.0f));
            }
            return value;
        };
        switch (oper)
        {
            case 0: // ARP_ENABLE
                L.arpOn = on;
                if (!on && !L.seqOn)
                {
                    stopStep(layer);
                }
                break;
            case 1:
                L.arpDir = juce::jlimit(0, 3, stepped(151));
                break;
            case 2:
                L.arpRange = juce::jlimit(0, 3, stepped(152));
                break;
            case 3:
                L.arpRate = v;
                break;
            case 4:
                break; // ARP_CLOCK (external clock, unused)
            case 5:
                L.arpTrigger = on;
                break;
            case 6:
                break; // POLY_2 (Jupiter only)
            case 16:   // CHORD_ENABLE
                L.chordOn = on;
                break;
            case 17: // CHORD_RESEQ
                if (on)
                {
                    L.fillChordActive = true;
                    L.fillBuf.clear();
                    L.chordLearnArmed = true;
                    L.learnBuf.clear();
                }
                else
                {
                    if (!L.fillBuf.empty())
                    {
                        L.chordOffsets = L.fillBuf;
                    }
                    else if (!L.learnBuf.empty())
                    {
                        L.chordOffsets = L.learnBuf;
                    }
                    L.fillChordActive = false;
                    L.chordLearnArmed = false;
                    syncPatternToGui(layer);
                }
                break;
            case 18: // CHORD_KEY
                if (L.fillChordActive)
                {
                    L.fillBuf.push_back(value);
                }
                break;
            case 32: // SEQ_ENABLE
                L.seqOn = on;
                if (!on && !L.arpOn)
                {
                    stopStep(layer);
                }
                break;
            case 33:
                L.arpDir = juce::jlimit(0, 3, stepped(160));
                break;
            case 34:
                L.arpRange = juce::jlimit(0, 3, stepped(161));
                break;
            case 35:
                L.arpRate = v;
                break;
            case 36:
                break; // SEQ_CLOCK
            case 37:
                L.arpTrigger = on;
                break;
            case 38: // SEQ_RESEQ
                if (on)
                {
                    L.fillSeqActive = true;
                    L.fillBuf.clear();
                    L.seqLearnArmed = true;
                    L.learnBuf.clear();
                }
                else
                {
                    if (!L.fillBuf.empty())
                    {
                        L.seqOffsets = L.fillBuf;
                    }
                    else if (!L.learnBuf.empty())
                    {
                        L.seqOffsets = L.learnBuf;
                    }
                    L.fillSeqActive = false;
                    L.seqLearnArmed = false;
                    syncPatternToGui(layer);
                }
                break;
            case 39: // SEQ_KEY
                if (L.fillSeqActive)
                {
                    L.fillBuf.push_back(value);
                }
                break;
            default:
                break;
        }
        return;
    }

    if (controller == 126)
    {
        switch (oper)
        {
            case 0:
                L.glideValue = v;
                break;
            case 1:
                masterTune_ = v;
                break;
            case 2:
                break; // voicecount: mode from 127 high/low
            case 3:
                P.lGain = v;
                break;
            case 4:
                P.rGain = v;
                break;
            case 5:
                P.lPan = v;
                break;
            case 6:
                P.rPan = v;
                break;
            case 7:
                P.unison = on;
                break;
            case 8:
                P.noiseMix = v;
                break;
            case 12:
                P.wheelGain = v;
                break;
            case 13:
                if (on)
                {
                    P.lfo1Wave = 0;
                }
                break;
            case 14:
                if (on)
                {
                    P.lfo1Wave = 1;
                }
                break;
            case 15:
                if (on)
                {
                    P.lfo1Wave = 2;
                }
                break;
            case 16:
                if (on)
                {
                    P.lfo1Wave = 4;
                }
                break;
            case 17:
                P.lfo1Dco1 = v;
                break;
            case 18:
                P.lfo1Dco2 = v;
                break;
            case 19:
                P.lfo1Vcf = v;
                break;
            case 20:
                P.lfo1Vca = v;
                break;
            case 21:
                if (on)
                {
                    P.lfo2Wave = 0;
                }
                break;
            case 22:
                if (on)
                {
                    P.lfo2Wave = 1;
                }
                break;
            case 23:
                if (on)
                {
                    P.lfo2Wave = 2;
                }
                break;
            case 24:
                if (on)
                {
                    P.lfo2Wave = 4;
                }
                break;
            case 25:
                P.lfo2Dco1 = v;
                break;
            case 26:
                P.lfo2Dco2 = v;
                break;
            case 27:
                P.lfo2Vcf = v;
                break;
            case 28:
                P.lfo2Vca = v;
                break;
            case 29:
                P.lfo1Uni = on;
                break;
            case 30:
                P.lfo2Uni = on;
                break;
            case 31:
                P.noiseUni = on;
                break;
            case 32:
                P.envPwm1 = v;
                break;
            case 33:
                P.envPwm2 = v;
                break;
            case 34:
                P.lfo1Pwm1 = v;
                break;
            case 35:
                P.lfo1Pwm2 = v;
                break;
            case 36:
                P.lfo2Pwm1 = v;
                break;
            case 37:
                P.lfo2Pwm2 = v;
                break;
            case 38:
                P.sync = on;
                break;
            case 39:
                P.envInv = on;
                break;
            case 40:
                P.fm = v;
                break;
            case 41:
                P.dco1Mix = v;
                break;
            case 42: // velocity curve (also via NRP)
                L.velPower = kVelPower[juce::jlimit(0, 25, value)];
                break;
            case 43:
                P.mwd = v;
                break;
            default:
                break; // 101/126 dummy
        }
        return;
    }

    switch (controller)
    {
        case 0: // LFO1
            if (oper == 0)
            {
                P.lfo1Rate = v;
            }
            else if (oper == 1)
            {
                P.lfo1Sync = on;
            }
            else if (oper == 2)
            {
                P.lfo1VelSens = v;
            }
            else if (oper == 3)
            {
                P.lfo1WheelSens = v;
            }
            break;
        case 1: // LFO2
            if (oper == 0)
            {
                P.lfo2Rate = v;
            }
            else if (oper == 1)
            {
                P.lfo2Sync = on;
            }
            else if (oper == 2)
            {
                P.lfo2VelSens = v;
            }
            else if (oper == 3)
            {
                P.lfo2WheelSens = v;
            }
            break;
        case 2: // LFO1 env
            if (oper == 0)
            {
                P.lfo1EnvA = v;
            }
            else if (oper == 1)
            {
                P.lfoEnvD = v;
            }
            else if (oper == 2)
            {
                P.lfoEnvS = v;
            }
            else if (oper == 3)
            {
                P.lfoEnvR = v;
            }
            else if (oper == 4)
            {
                P.lfo1EnvGain = v;
            }
            else if (oper == 5)
            {
                P.lfo1EnvVel = v;
            }
            else if (oper == 6)
            {
                P.lfo1EnvRezero = on;
            }
            else if (oper == 7)
            {
                P.lfo1EnvCond = on;
            }
            break;
        case 3: // LFO2 env
            if (oper == 0)
            {
                P.lfo2EnvA = v;
            }
            else if (oper == 1)
            {
                P.lfoEnvD = v;
            }
            else if (oper == 2)
            {
                P.lfoEnvS = v;
            }
            else if (oper == 3)
            {
                P.lfoEnvR = v;
            }
            else if (oper == 4)
            {
                P.lfo2EnvGain = v;
            }
            else if (oper == 5)
            {
                P.lfo2EnvVel = v;
            }
            else if (oper == 6)
            {
                P.lfo2EnvRezero = on;
            }
            else if (oper == 7)
            {
                P.lfo2EnvCond = on;
            }
            break;
        case 4: // DCO1
            if (oper >= 0 && oper <= 3)
            {
                P.dco1Harm[oper] = v;
            }
            else if (oper == 4)
            {
                P.dco1Tri = v;
            }
            else if (oper == 5)
            {
                P.dco1Ramp = v;
            }
            else if (oper == 6)
            {
                P.dco1Pulse = v;
            }
            else if (oper == 7)
            {
                P.dco1Pw = v;
            }
            else if (oper == 8)
            {
                P.dco1Semi = value;
            }
            else if (oper == 10)
            {
                P.dco1VelPwm = v;
            }
            else if (oper == 11)
            {
                P.dco1Square = v;
            }
            else if (oper == 12)
            {
                P.dco1Sub = v;
            }
            break;
        case 5: // DCO2
            if (oper >= 0 && oper <= 3)
            {
                P.dco2Harm[oper] = v;
            }
            else if (oper == 4)
            {
                P.dco2Tri = v;
            }
            else if (oper == 5)
            {
                P.dco2Ramp = v;
            }
            else if (oper == 6)
            {
                P.dco2Pulse = v;
            }
            else if (oper == 7)
            {
                P.dco2Pw = v;
            }
            else if (oper == 8)
            {
                P.dco2Semi = value;
            }
            else if (oper == 9)
            {
                P.dco2Tune = v;
            }
            else if (oper == 10)
            {
                P.dco2VelPwm = v;
            }
            else if (oper == 11)
            {
                P.dco2Square = v;
            }
            else if (oper == 12)
            {
                P.dco2Sub = v;
            }
            break;
        case 6: // filter
            if (oper == 0)
            {
                P.cutoff = v;
            }
            else if (oper == 1)
            {
                P.resonance = v;
            }
            else if (oper == 2)
            {
                P.filterMod = v;
            }
            else if (oper == 3)
            {
                P.keyTrack = v;
            }
            else if (oper == 4)
            {
                P.filterType = value;
            }
            break;
        case 7: // filter env
            if (oper == 0)
            {
                P.fEnvA = v;
            }
            else if (oper == 1)
            {
                P.fEnvD = v;
            }
            else if (oper == 2)
            {
                P.fEnvS = v;
            }
            else if (oper == 3)
            {
                P.fEnvR = v;
            }
            else if (oper == 4)
            {
                P.fEnvGain = v;
            }
            else if (oper == 5)
            {
                P.fEnvVel = v;
            }
            else if (oper == 6)
            {
                P.fEnvRezero = on;
            }
            else if (oper == 7)
            {
                P.fEnvCond = on;
            }
            else if (oper == 8)
            {
                P.fEnvVelAdr = v;
            }
            break;
        case 9: // amp env
            if (oper == 0)
            {
                P.aEnvA = v;
            }
            else if (oper == 1)
            {
                P.aEnvD = v;
            }
            else if (oper == 2)
            {
                P.aEnvS = v;
            }
            else if (oper == 3)
            {
                P.aEnvR = v;
            }
            else if (oper == 4)
            {
                P.aEnvGain = v;
            }
            else if (oper == 5)
            {
                P.aEnvVel = v;
            }
            else if (oper == 6)
            {
                P.aEnvRezero = on;
            }
            else if (oper == 7)
            {
                P.aEnvCond = on;
            }
            else if (oper == 8)
            {
                P.aEnvVelAdr = v;
            }
            break;
        case 10: // noise
            if (oper == 0)
            {
                P.noiseGainOp = v;
            }
            else if (oper == 1)
            {
                P.noisePink = on;
            }
            else if (oper == 2)
            {
                P.noisePinkAmt = v;
            }
            break;
        default:
            break;
    }
}

// Reverse-map a panel engine message to its data-entry address
// host parameter (mirror only; engine state already applied).
void BitOneProcessor::reverseMap(int layer, int controller, int oper, int value)
{
    // Globals first.
    if (controller == 126 && oper == 1)
    {
        setGlobalParam("masterTune", clamp01(value / 16383.0f));
        globalSnapshot_[2] = clamp01(value / 16383.0f);
        return;
    }
    if (controller == 126 && (oper == 3 || oper == 4))
    {
        setGlobalParam(oper == 3 ? "volumeL" : "volumeR", clamp01(value / 16383.0f));
        globalSnapshot_[oper == 3 ? 3 : 4] = clamp01(value / 16383.0f);
        return;
    }
    if (controller == 126 && oper >= 13 && oper <= 16)
    {
        const int addrs[4] = {1, 2, 3, 81};
        for (int i = 0; i < 4; ++i)
        {
            setAddrParam(0, addrs[i], oper == 13 + i ? 1.0f : 0.0f);
        }
        return;
    }
    if (controller == 126 && oper >= 21 && oper <= 24)
    {
        const int addrs[4] = {53, 54, 55, 87};
        for (int i = 0; i < 4; ++i)
        {
            setAddrParam(0, addrs[i], oper == 21 + i ? 1.0f : 0.0f);
        }
        return;
    }
    if (controller == 125 || controller == 64)
    {
        for (int addr = 150; addr <= 165; ++addr)
        {
            if (kBitOneRange[addr].cont == oper)
            {
                setAddrParam(layer, addr, clamp01(value / 16383.0f));
                return;
            }
        }
        return;
    }
    for (int addr = 0; addr < 200; ++addr)
    {
        const auto& r = kBitOneRange[addr];
        if (r.op != controller || r.cont != oper)
        {
            continue;
        }
        if (controller == 126 && oper == 101)
        {
            return; // dummy, many addresses
        }
        if (addr == 199)
        {
            continue; // wheel duplicate of 12
        }
        float raw;
        if (r.type == 1 && addr < 100)
        {
            raw = (value - r.minV) / (r.maxV - r.minV + 1.0f);
        }
        else
        {
            raw = value / 16383.0f;
        }
        if (addr == 97 && value == 4)
        {
            raw = 2.0f / 3.0f; // stepped 2 sent as 4
        }
        setAddrParam(layer, addr, clamp01(raw));
        return;
    }
}

void BitOneProcessor::handleBrightonMsg(int controller, int oper, int value, int chan)
{
    if (syncingToGui)
    {
        return;
    }
    const int layer = (chan == BJ_SID_B) ? 1 : 0;

    // P4.7: a layer memory address changed in the panel (shim bjAddrPoll; oper = address, value = layer): mirror the
    // addresses a memory load dispatches (lower 189..0, upper 99..0), which the engine-message reverse map can miss.
    if (controller == 0x1004)
    {
        const int a = oper, l = value;
        if (a < 0 || a >= 200 || l < 0 || l > 1)
        {
            return;
        }
        const int f = kBitOneRange[a].flags;
        if ((f & (0x001 | 0x040)) != 0 || a >= (l == 0 ? 190 : 100) || (l == 1 && (f & 0x004) != 0))
        {
            return;
        }
        const float m = l == 0 ? bjMemParam(a) : bjSecondMemParam(a);
        if (m >= 0.0f)
        {
            setAddrParam(l, a, m);
        }
        return;
    }

    // Panel keyboard: note on/off, chan = MIDI channel.
    if (controller == 0xd00 || controller == 0xe00)
    {
        std::lock_guard<std::mutex> lock(guiMutex_);
        guiNotes_.push_back({value, controller == 0xd00, chan});
        return;
    }
    // Panel bend slider (227): Bristol double-scales the value
    // (sendvalue raw*16383, then bitoneMod multiplies by 16383
    // again); recover the slider position in the platform layer.
    if (controller == 0xf00)
    {
        const float raw = value > 0 ? clamp01((float) std::sqrt((double) value) / 16383.0f) : 0.0f;
        const float pw = raw * 2.0f - 1.0f;
        layers_[0].pitchWheel = pw;
        layers_[1].pitchWheel = pw;
        setGlobalParam("bendSlider", raw);
        globalSnapshot_[6] = raw;
        return;
    }
    // Panel mod slider (226) via bristolMidiControl CC1, same
    // double-scale: value = (raw*16383*16383) >> 7.
    if (controller == 0x1001)
    {
        const float raw = value > 0 ? clamp01((float) std::sqrt((double) value * 128.0) / 16383.0f) : 0.0f;
        layers_[0].modWheel = raw;
        layers_[1].modWheel = raw;
        setGlobalParam("modSlider", raw);
        globalSnapshot_[5] = raw;
        return;
    }
    // NRP messages (glide/detune/velocity/gain/enable/debug).
    if (controller == 0x2001)
    {
        auto& L = layers_[(size_t) layer];
        switch (oper)
        {
            case kNrpGlide:
                L.glideMax = clamp01(value / 16383.0f) * 30.0f;
                setAddrParam(layer, 138, clamp01(value / 16383.0f));
                break;
            case kNrpDetune:
                L.params.detuneOn = value != 0;
                break;
            case kNrpVelocity:
                L.velPower = kVelPower[juce::jlimit(0, 25, value - 500)];
                setAddrParam(layer, 69, (float) juce::jlimit(0, 25, value - 500) / 26.0f);
                break;
            case kNrpGain:
                L.emuGain = clamp01(value / 16383.0f) * 64.0f;
                break;
            case kNrpEnable:
                L.nrpEnable = value != 0;
                break;
            default:
                break; // debug etc.
        }
        return;
    }
    // System messages (controller 127, oper 0, encoded value).
    if (controller == 127 && oper == 0)
    {
        if ((value & 0xffffff00) == 0x800) // ALL_NOTES_OFF
        {
            allNotesOff(-1, false);
        }
        else if ((value & 0xffffff00) == 0x900) // LOWKEY
        {
            lowKey_ = value & 0xff;
            keyMode_ = (highKey_ >= 127 && lowKey_ >= 126) ? 0 : (highKey_ >= 127 && lowKey_ == 0) ? 2 : 1;
            setGlobalParam("keyMode", (float) keyMode_);
            globalSnapshot_[0] = (float) keyMode_;
        }
        else if ((value & 0xffffff00) == 0xa00) // HIGHKEY
        {
            highKey_ = value & 0xff;
            keyMode_ = (highKey_ >= 127 && lowKey_ >= 126) ? 0 : (highKey_ >= 127 && lowKey_ == 0) ? 2 : 1;
            setGlobalParam("keyMode", (float) keyMode_);
            globalSnapshot_[0] = (float) keyMode_;
        }
        else if (value >= 0xb00 && value < 0xc00) // TRANSPOSE
        {
            layers_[(size_t) layer].transpose = (value & 0xff) - 24;
        }
        else if ((value & 0xfffffff0) == 0x700) // MIDICHANNEL
        {
            layers_[(size_t) layer].channel = value & 0xf;
        }
        return;
    }
    applyEngineMsg(layer, controller, oper, value);
    reverseMap(layer, controller, oper, value);
}

// Host automation: apply changed address/global parameters to the
// engine. Panel-originated changes update the snapshots in
// setAddrParam/reverseMap, so they are not re-applied here.
void BitOneProcessor::pollHostParams()
{
    // G33: read "done" before "loading": a load that ends during this poll is finished by the next one
    const bool loadDone = presetLoadDone_.load();
    memLoading_ = presetLoading_.load();
    for (int l = 0; l < 2; ++l)
    {
        for (int addr = 0; addr < 200; ++addr)
        {
            const float raw = rawAddr(l, addr);
            if (raw != engineSnapshot_[(size_t) l][(size_t) addr])
            {
                engineSnapshot_[(size_t) l][(size_t) addr] = raw;
                applyAddress(l, addr, raw, false);
            }
        }
    }
    if (memLoading_ && loadDone)
    {
        presetLoading_.store(false);
        presetLoadDone_.store(false);
    }
    memLoading_ = false;
    const float km = rawParam("keyMode");
    if (km != globalSnapshot_[0])
    {
        globalSnapshot_[0] = km;
        keyMode_ = juce::jlimit(0, 2, (int) km);
        if (keyMode_ == 0)
        {
            highKey_ = 127;
            lowKey_ = 126;
        }
        else if (keyMode_ == 2 && rawAddr(0, 121) == 0.0f)
        {
            highKey_ = 127;
            lowKey_ = 0;
        }
        else
        {
            applyAddress(0, 64, rawAddr(0, 64), false);
        }
        applyAddress(0, 66, rawAddr(0, 66), false); // stereo pans
    }
    const float st = rawParam("stereo");
    if (st != globalSnapshot_[1])
    {
        globalSnapshot_[1] = st;
        applyAddress(0, 66, rawAddr(0, 66), false);
    }
    const float tune = rawParam("masterTune");
    if (tune != globalSnapshot_[2])
    {
        globalSnapshot_[2] = tune;
        masterTune_ = tune;
    }
    const float vl = rawParam("volumeL");
    if (vl != globalSnapshot_[3])
    {
        globalSnapshot_[3] = vl;
        layers_[0].params.lGain = layers_[1].params.lGain = vl;
    }
    const float vr = rawParam("volumeR");
    if (vr != globalSnapshot_[4])
    {
        globalSnapshot_[4] = vr;
        layers_[0].params.rGain = layers_[1].params.rGain = vr;
    }
    const float mod = rawParam("modSlider");
    if (mod != globalSnapshot_[5])
    {
        globalSnapshot_[5] = mod;
        layers_[0].modWheel = layers_[1].modWheel = mod;
    }
    const float bend = rawParam("bendSlider");
    if (bend != globalSnapshot_[6])
    {
        globalSnapshot_[6] = bend;
        layers_[0].pitchWheel = layers_[1].pitchWheel = bend * 2.0f - 1.0f;
    }
}

int BitOneProcessor::pendingPanelSync(int* layers, int* addrs, float* values) const
{
    int n = 0;
    for (int l = 0; l < 2; ++l)
    {
        for (int addr = 0; addr < 200; ++addr)
        {
            const float raw = rawAddr(l, addr);
            if (raw != panelMirror_[(size_t) l][(size_t) addr])
            {
                layers[n] = l;
                addrs[n] = addr;
                values[n] = raw;
                ++n;
            }
        }
    }
    return n;
}

void BitOneProcessor::panelSyncDone(int layer, int addr, float value)
{
    panelMirror_[(size_t) layer][(size_t) addr] = value;
}

// ------------------------------------------------------------ notes
void BitOneProcessor::voiceNoteOn(int layer, int note, float velocity)
{
    note = juce::jlimit(0, 127, note);
    auto& L = layers_[(size_t) layer];
    const int limit = voiceLimit(layer);
    std::vector<Voice*> targets;
    if (L.params.unison)
    {
        for (int i = 0; i < limit; ++i)
        {
            targets.push_back(&L.voices[(size_t) i]);
        }
    }
    else
    {
        Voice* target = nullptr;
        for (int i = 0; i < limit; ++i)
        {
            auto& v = L.voices[(size_t) i];
            if (v.active && v.gate && v.note == note)
            {
                target = &v;
            }
        }
        if (target == nullptr)
        {
            for (int i = 0; i < limit; ++i)
            {
                if (!L.voices[(size_t) i].active)
                {
                    target = &L.voices[(size_t) i];
                    break;
                }
            }
        }
        if (target == nullptr)
        {
            for (int i = 0; i < limit; ++i)
            {
                auto& v = L.voices[(size_t) i];
                if (!v.gate && (target == nullptr || v.age < target->age))
                {
                    target = &v;
                }
            }
        }
        if (target == nullptr)
        {
            target = &L.voices[0];
            for (int i = 0; i < limit; ++i)
            {
                if (L.voices[(size_t) i].age < target->age)
                {
                    target = &L.voices[(size_t) i];
                }
            }
        }
        targets.push_back(target);
    }
    const float targetPitch =
        0.5f +
        ((float) note + (float) L.transpose + L.pitchWheel * 2.0f + (masterTune_ - 0.5f) * 2.0f - 69.0f) / 120.0f;
    // Engine glide: glide = value^2 * glidemax (bristolbitone.c
    // 126/0, NRP glide sets glidemax, default 5).
    const double glideSeconds = (double) L.glideValue * L.glideValue * L.glideMax;
    for (auto* target : targets)
    {
        const bool hadLastKey = target->note >= 0;
        target->note = note;
        target->gate = true;
        target->active = true;
        target->velocity = velocity;
        target->age = ++ageCounter_;
        target->glideStep = 0.0f;
        if (hadLastKey && glideSeconds > 0.0)
        {
            target->glideStep = (float) (std::abs(targetPitch - target->currentPitch) / (glideSeconds * sampleRate_));
        }
        if (!hadLastKey || glideSeconds == 0.0)
        {
            target->currentPitch = targetPitch;
        }
    }
}

void BitOneProcessor::voiceNoteOff(int layer, int note)
{
    for (auto& v : layers_[(size_t) layer].voices)
    {
        if (v.active && v.gate && v.note == note)
        {
            v.gate = false; // pitch kept through release
        }
    }
}

int BitOneProcessor::rateSamples(int layer) const
{
    return bristolarp::rateSamples(layers_[(size_t) layer].arpRate, sampleRate_);
}

void BitOneProcessor::stopStep(int layer)
{
    auto& L = layers_[(size_t) layer];
    if (L.currentStepNote >= 0)
    {
        voiceNoteOff(layer, L.currentStepNote);
    }
    L.currentStepNote = -1;
}

void BitOneProcessor::stepArpSeq(int layer)
{
    auto& L = layers_[(size_t) layer];
    std::vector<int> seq;
    if (L.seqOn)
    {
        if (L.held.empty() || L.seqOffsets.empty())
        {
            return;
        }
        const int base = L.held[0].input;
        std::vector<int> offs = L.seqOffsets;
        if (L.arpDir == 0)
        {
            std::reverse(offs.begin(), offs.end());
        }
        else if (L.arpDir == 1 && offs.size() > 2)
        {
            std::vector<int> ud = offs;
            for (int i = (int) offs.size() - 2; i >= 1; --i)
            {
                ud.push_back(offs[(size_t) i]);
            }
            offs = ud;
        }
        for (int o : offs)
        {
            seq.push_back(base + o);
        }
    }
    else
    {
        std::vector<int> notes;
        for (auto& h : L.held)
        {
            notes.push_back(h.input);
        }
        seq = bristolarp::buildSequence(notes, L.arpDir, L.arpRange);
    }
    if (seq.empty())
    {
        return;
    }
    if (L.stepIndex >= (int) seq.size())
    {
        L.stepIndex = 0;
    }
    const int note = juce::jlimit(0, 127, seq[(size_t) L.stepIndex]);
    L.stepIndex = (L.stepIndex + 1) % (int) seq.size();
    if (L.currentStepNote >= 0 && L.currentStepNote != note)
    {
        voiceNoteOff(layer, L.currentStepNote);
    }
    if (L.arpTrigger || L.currentStepNote != note)
    {
        voiceNoteOn(layer, note, L.stepVelocity);
    }
    L.currentStepNote = note;
}

void BitOneProcessor::syncPatternToGui(int layer)
{
    float pattern[BJ_SEQ_FLOATS] = {};
    auto& L = layers_[(size_t) layer];
    pattern[0] = (float) L.seqOffsets.size();
    pattern[1] = (float) L.chordOffsets.size();
    for (size_t i = 0; i < L.seqOffsets.size() && i < 257; ++i)
    {
        pattern[4 + i] = (float) L.seqOffsets[i];
    }
    for (size_t i = 0; i < L.chordOffsets.size() && i < 9; ++i)
    {
        pattern[261 + i] = (float) L.chordOffsets[i];
    }
    bjSeqSetPattern(layer, pattern);
}

void BitOneProcessor::layerNoteOn(int layer, int note, float velocity)
{
    note = juce::jlimit(0, 127, note);
    auto& L = layers_[(size_t) layer];
    velocity = mapVelocity(layer, velocity);
    if (L.chordLearnArmed || L.seqLearnArmed)
    {
        if (L.learnBuf.empty())
        {
            L.learnFirst = note;
        }
        const int cap = L.chordLearnArmed ? 8 : 256;
        if ((int) L.learnBuf.size() < cap)
        {
            L.learnBuf.push_back(note - L.learnFirst);
        }
        if (L.chordLearnArmed)
        {
            L.chordOffsets = L.learnBuf;
        }
        if (L.seqLearnArmed)
        {
            L.seqOffsets = L.learnBuf;
        }
    }
    bool found = false;
    for (auto& h : L.held)
    {
        if (h.input == note)
        {
            h.velocity = velocity;
            h.released = false;
            found = true;
        }
    }
    if (!found)
    {
        L.held.push_back({note, velocity, false});
    }

    if (L.arpOn || L.seqOn)
    {
        L.stepVelocity = velocity;
        if (L.currentStepNote == -1)
        {
            L.stepIndex = 0;
            L.countdown = 1024;
            L.currentStepNote = -2; // armed
        }
    }
    else if (L.chordOn && !L.chordOffsets.empty())
    {
        for (int o : L.chordOffsets)
        {
            voiceNoteOn(layer, note + o, velocity);
        }
    }
    else
    {
        voiceNoteOn(layer, note, velocity);
    }
}

void BitOneProcessor::layerNoteOff(int layer, int note)
{
    auto& L = layers_[(size_t) layer];
    bool known = false;
    for (auto& h : L.held)
    {
        if (h.input == note)
        {
            known = true;
            if (L.sustainPedal)
            {
                h.released = true;
                return;
            }
        }
    }
    if (!known)
    {
        return;
    }
    L.held.erase(std::remove_if(L.held.begin(), L.held.end(), [note](const HeldNote& h) { return h.input == note; }),
                 L.held.end());
    if (L.arpOn || L.seqOn)
    {
        if (L.held.empty())
        {
            stopStep(layer);
        }
    }
    else if (L.chordOn && !L.chordOffsets.empty())
    {
        for (int o : L.chordOffsets)
        {
            voiceNoteOff(layer, note + o);
        }
    }
    else
    {
        voiceNoteOff(layer, note);
    }
}

void BitOneProcessor::releaseHeldNotes(int layer)
{
    auto& L = layers_[(size_t) layer];
    std::vector<HeldNote> gone;
    L.held.erase(std::remove_if(L.held.begin(), L.held.end(),
                                [&gone](const HeldNote& h) {
                                    if (h.released)
                                    {
                                        gone.push_back(h);
                                    }
                                    return h.released;
                                }),
                 L.held.end());
    for (auto& h : gone)
    {
        if (L.arpOn || L.seqOn)
        {
            if (L.held.empty())
            {
                stopStep(layer);
            }
        }
        else if (L.chordOn && !L.chordOffsets.empty())
        {
            for (int o : L.chordOffsets)
            {
                voiceNoteOff(layer, h.input + o);
            }
        }
        else
        {
            voiceNoteOff(layer, h.input);
        }
    }
}

void BitOneProcessor::allNotesOff(int layer, bool soundOff)
{
    for (int l = 0; l < 2; ++l)
    {
        if (layer >= 0 && l != layer)
        {
            continue;
        }
        auto& L = layers_[(size_t) l];
        L.held.clear();
        L.currentStepNote = -1;
        for (auto& v : L.voices)
        {
            v.gate = false;
            if (soundOff)
            {
                v.active = false;
            }
        }
    }
}

void BitOneProcessor::inputNoteOn(int note, float velocity, int channel, bool gui)
{
    const bool omni = rawAddr(0, 72) > 0.0f;
    const bool separate = rawAddr(0, 120) > 0.0f;
    if (!gui && separate && channel == layers_[1].channel && channel != layers_[0].channel)
    {
        layerNoteOn(1, note, velocity);
        return;
    }
    if (!gui && !omni && channel != layers_[0].channel)
    {
        if (channel == layers_[1].channel)
        {
            layerNoteOn(1, note, velocity);
        }
        return;
    }
    // Mode routing by Bristol high/low keys.
    if (note <= highKey_)
    {
        layerNoteOn(0, note, velocity);
    }
    if (note >= lowKey_)
    {
        layerNoteOn(1, note, velocity);
    }
}

void BitOneProcessor::inputNoteOff(int note, int /*channel*/, bool /*gui*/)
{
    // Release from both layers regardless of current mode/split
    // so a mode change cannot stick a note.
    layerNoteOff(0, note);
    layerNoteOff(1, note);
}

void BitOneProcessor::applySlotToLayer(int layer, int slot, int fromAddr)
{
    std::vector<float> slots((size_t) BJ_MEM_SLOTS * BJ_MEM_ACTIVE);
    std::vector<unsigned char> occupied(BJ_MEM_SLOTS);
    bjMemExport(slots.data(), occupied.data());
    if (slot < 0 || slot >= BJ_MEM_SLOTS || !occupied[(size_t) slot])
    {
        return; // FRE: previous contents keep sounding, as Bristol
    }
    const float* mem = &slots[(size_t) slot * BJ_MEM_ACTIVE];
    memLoading_ = true; // G33: a memory load, as Bristol's (no footage exclusivity)
    for (int addr = fromAddr - 1; addr >= 0; --addr)
    {
        const auto& r = kBitOneRange[addr];
        if (r.flags & 1)
        {
            continue;
        }
        if (r.flags & 64)
        {
            continue;
        }
        const float raw = clamp01(mem[addr]);
        if (auto* p = apvts.getParameter(addrId(layer, addr)))
        {
            p->setValueNotifyingHost(p->convertTo0to1(raw));
        }
        engineSnapshot_[(size_t) layer][(size_t) addr] = raw;
        // panelMirror left stale: editor injects into the panel.
        applyAddress(layer, addr, raw, false);
    }
    memLoading_ = false;
    // Sequencer/chord pattern for the slot.
    std::vector<float> seqs((size_t) BJ_MEM_SLOTS * BJ_SEQ_FLOATS);
    std::vector<unsigned char> seqOcc(BJ_MEM_SLOTS);
    bjSeqExport(seqs.data(), seqOcc.data());
    if (seqOcc[(size_t) slot])
    {
        const float* pat = &seqs[(size_t) slot * BJ_SEQ_FLOATS];
        auto& L = layers_[(size_t) layer];
        const int sMax = juce::jlimit(0, 256, (int) pat[0]);
        const int cCount = juce::jlimit(0, 8, (int) pat[1]);
        if (sMax > 0)
        {
            L.seqOffsets.clear();
            for (int i = 0; i < sMax; ++i)
            {
                L.seqOffsets.push_back((int) pat[4 + i]);
            }
        }
        if (cCount > 0)
        {
            L.chordOffsets.clear();
            for (int i = 0; i < cCount; ++i)
            {
                L.chordOffsets.push_back((int) pat[261 + i]);
            }
        }
    }
}

// ------------------------------------------------------------ render
void BitOneProcessor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
{
    if (num <= 0)
    {
        return;
    }
    if ((int) mixL_.size() < num)
    {
        mixL_.assign((size_t) num, 0.0f);
        mixR_.assign((size_t) num, 0.0f);
        gateBuf_.assign((size_t) num, 0.0f);
        pitchBuf_.assign((size_t) num, 0.5f);
    }
    std::fill(mixL_.begin(), mixL_.begin() + num, 0.0f);
    std::fill(mixR_.begin(), mixR_.begin() + num, 0.0f);
    for (int layer = 0; layer < 2; ++layer)
    {
        auto& L = layers_[(size_t) layer];
        bool anyActive = false, anyGate = false;
        float maxVel = 0.0f;
        for (auto& v : L.voices)
        {
            anyActive = anyActive || v.active;
            anyGate = anyGate || (v.active && v.gate);
            if (v.active && v.gate)
            {
                maxVel = std::max(maxVel, v.velocity);
            }
        }
        if (!anyActive)
        {
            continue; // idle layer not rendered
        }
        for (int i = 0; i < num; ++i)
        {
            gateBuf_[(size_t) i] = anyGate ? 1.0f : 0.0f;
        }
        L.globals.velocity = maxVel > 0.0f ? maxVel : 1.0f;
        L.globals.render(L.params, gateBuf_.data(), L.modWheel, num, sampleRate_);
        const float* gLfo1 = L.params.lfo1Uni ? L.globals.lfo1Buf.buf.data() : nullptr;
        const float* gLfo2 = L.params.lfo2Uni ? L.globals.lfo2Buf.buf.data() : nullptr;
        const float* gNoise = L.params.noiseUni ? L.globals.noiseBuf.buf.data() : nullptr;
        for (auto& v : L.voices)
        {
            if (!v.active)
            {
                continue; // idle voices not rendered
            }
            for (int i = 0; i < num; ++i)
            {
                gateBuf_[(size_t) i] = v.gate ? 1.0f : 0.0f;
                const float target = 0.5f + ((float) v.note + (float) L.transpose + L.pitchWheel * 2.0f +
                                             (masterTune_ - 0.5f) * 2.0f - 69.0f) /
                                                120.0f;
                if (v.glideStep > 0.0f)
                {
                    if (v.currentPitch < target)
                    {
                        v.currentPitch = juce::jmin(target, v.currentPitch + v.glideStep);
                    }
                    else
                    {
                        v.currentPitch = juce::jmax(target, v.currentPitch - v.glideStep);
                    }
                    if (v.currentPitch == target)
                    {
                        v.glideStep = 0.0f;
                    }
                }
                else
                {
                    v.currentPitch = target;
                }
                pitchBuf_[(size_t) i] = v.currentPitch;
            }
            float lg = L.params.lPan * L.params.lGain;
            float rg = L.params.rPan * L.params.rGain;
            // Single-mode stereo voice-index pan swap
            // (operateOneBitone panning).
            if (keyMode_ == 0 && layer == 0 && (v.index & 1) == 0)
            {
                std::swap(lg, rg);
            }
            v.voice.render(L.params, pitchBuf_.data(), gateBuf_.data(), v.velocity, L.modWheel, gLfo1, gLfo2, gNoise,
                           lg * 0.45f, rg * 0.45f, mixL_.data(), mixR_.data(), num);
            if (!v.gate && v.voice.envelopeDone())
            {
                v.active = false;
            }
        }
    }
    float* outL = buffer.getWritePointer(0, start);
    float* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1, start) : nullptr;
    for (int i = 0; i < num; ++i)
    {
        outL[i] += mixL_[(size_t) i];
        if (outR != nullptr)
        {
            outR[i] += mixR_[(size_t) i];
        }
    }
}

void BitOneProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    if (panic_.exchange(false))
    {
        allNotesOff(-1, true);
    }
    pollHostParams();
    // Panel keyboard notes queued from the editor thread.
    {
        std::vector<GuiNote> notes;
        {
            std::lock_guard<std::mutex> lock(guiMutex_);
            notes.swap(guiNotes_);
        }
        for (auto& n : notes)
        {
            if (n.on)
            {
                inputNoteOn(n.note, 0.9f, n.chan, true);
            }
            else
            {
                inputNoteOff(n.note, n.chan, true);
            }
        }
    }
    const int numSamples = buffer.getNumSamples();
    uiKeys.merge(midi, numSamples); // P4.7: notes from the on-screen keyboard
    int pos = 0;
    auto renderTo = [this, &buffer, &pos](int target) {
        if (target > pos)
        {
            renderSegment(buffer, pos, target - pos);
            pos = target;
        }
    };
    for (const auto metadata : midi)
    {
        renderTo(metadata.samplePosition);
        const auto msg = metadata.getMessage();
        const int channel = msg.getChannel() - 1;
        if (msg.isNoteOn())
        {
            inputNoteOn(msg.getNoteNumber(), msg.getFloatVelocity(), channel, false);
        }
        else if (msg.isNoteOff())
        {
            inputNoteOff(msg.getNoteNumber(), channel, false);
        }
        else if (msg.isPitchWheel())
        {
            const float pw = (msg.getPitchWheelValue() - 8192) / 8192.0f;
            layers_[0].pitchWheel = pw;
            layers_[1].pitchWheel = pw;
            setGlobalParam("bendSlider", pw * 0.5f + 0.5f);
            globalSnapshot_[6] = pw * 0.5f + 0.5f;
        }
        else if (msg.isProgramChange())
        {
            // Panel midiCallback: accepted only if address 71
            // (accept program change) is 0; loads lower layer,
            // shims addresses 0..99 only.
            if (rawAddr(0, 71) == 0.0f)
            {
                applySlotToLayer(0, bank_ * 100 + msg.getProgramChangeNumber(), 100);
            }
        }
        else if (msg.isController())
        {
            const int cc = msg.getControllerNumber();
            const int val = msg.getControllerValue();
            if (cc == 0) // bank select (panel loads, no shim)
            {
                if (rawAddr(0, 71) == 0.0f)
                {
                    bank_ = juce::jlimit(0, 9, val);
                }
            }
            else if (cc == 1) // mod wheel
            {
                layers_[0].modWheel = layers_[1].modWheel = val / 127.0f;
                setGlobalParam("modSlider", val / 127.0f);
                globalSnapshot_[5] = val / 127.0f;
            }
            else if (cc == 64) // sustain pedal
            {
                for (int l = 0; l < 2; ++l)
                {
                    auto& L = layers_[(size_t) l];
                    const bool down = val >= 64;
                    if (L.sustainPedal && !down)
                    {
                        L.sustainPedal = false;
                        releaseHeldNotes(l);
                    }
                    else
                    {
                        L.sustainPedal = down;
                    }
                }
            }
            else if (cc == 120) // all sound off
            {
                allNotesOff(-1, true);
            }
            else if (cc == 123) // all notes off
            {
                allNotesOff(-1, false);
            }
        }
    }
    // Arpeggiator/sequencer stepping per layer.
    for (int layer = 0; layer < 2; ++layer)
    {
        auto& L = layers_[(size_t) layer];
        if ((L.arpOn || L.seqOn) && !L.held.empty() && L.currentStepNote != -1)
        {
            L.countdown -= numSamples;
            if (L.countdown <= 0)
            {
                stepArpSeq(layer);
                L.countdown = rateSamples(layer);
            }
        }
    }
    renderTo(numSamples);
}

juce::AudioProcessorEditor* BitOneProcessor::createEditor()
{
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<BitOneEditor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
}

// ------------------------------------------------------------ state
namespace {
struct EngineBlob
{
    bitonevoice::Params params[2];
    int transpose[2];
    int channel[2];
    float glideValue[2];
    float glideMax[2];
    float velPower[2];
    int keyMode;
    int highKey;
    int lowKey;
    int bank;
    float masterTune;
    int arpOn[2];
    int seqOn[2];
    int chordOn[2];
    int arpDir[2];
    int arpRange[2];
    float arpRate[2];
};
} // namespace

void BitOneProcessor::getStateInformation(juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    EngineBlob blob{};
    for (int l = 0; l < 2; ++l)
    {
        const auto& L = layers_[(size_t) l];
        blob.params[l] = L.params;
        blob.transpose[l] = L.transpose;
        blob.channel[l] = L.channel;
        blob.glideValue[l] = L.glideValue;
        blob.glideMax[l] = L.glideMax;
        blob.velPower[l] = L.velPower;
        blob.arpOn[l] = L.arpOn ? 1 : 0;
        blob.seqOn[l] = L.seqOn ? 1 : 0;
        blob.chordOn[l] = L.chordOn ? 1 : 0;
        blob.arpDir[l] = L.arpDir;
        blob.arpRange[l] = L.arpRange;
        blob.arpRate[l] = L.arpRate;
        const juce::String pre = l == 0 ? "lower" : "upper";
        juce::String seq, chord;
        for (int o : L.seqOffsets)
        {
            seq += juce::String(o) + ",";
        }
        for (int o : L.chordOffsets)
        {
            chord += juce::String(o) + ",";
        }
        state.setProperty(pre + "Seq", seq, nullptr);
        state.setProperty(pre + "Chord", chord, nullptr);
    }
    blob.keyMode = keyMode_;
    blob.highKey = highKey_;
    blob.lowKey = lowKey_;
    blob.bank = bank_;
    blob.masterTune = masterTune_;
    state.setProperty("engineBlob", juce::MemoryBlock(&blob, sizeof(blob)).toBase64Encoding(), nullptr);
    // Brisbane P4.4 (G19): the parameter values the engine last applied.
    // A host can change parameters while no block runs (offline render
    // setup, stopped transport): the APVTS values saved above are then
    // newer than the engine (engineBlob). Restoring these snapshots lets
    // the first pollHostParams() after a load apply exactly those changes.
    state.setProperty("engineSnap",
                      juce::MemoryBlock(engineSnapshot_.data(), sizeof(engineSnapshot_)).toBase64Encoding(), nullptr);
    state.setProperty("globalSnap",
                      juce::MemoryBlock(globalSnapshot_.data(), sizeof(globalSnapshot_)).toBase64Encoding(), nullptr);
    std::vector<float> slots((size_t) BJ_MEM_SLOTS * BJ_MEM_ACTIVE);
    std::vector<unsigned char> occupied(BJ_MEM_SLOTS);
    bjMemExport(slots.data(), occupied.data());
    state.setProperty("memSlots", juce::MemoryBlock(slots.data(), slots.size() * sizeof(float)).toBase64Encoding(),
                      nullptr);
    state.setProperty("memOccupied", juce::MemoryBlock(occupied.data(), occupied.size()).toBase64Encoding(), nullptr);
    std::vector<float> seqs((size_t) BJ_MEM_SLOTS * BJ_SEQ_FLOATS);
    std::vector<unsigned char> seqOcc(BJ_MEM_SLOTS);
    bjSeqExport(seqs.data(), seqOcc.data());
    state.setProperty("seqSlots", juce::MemoryBlock(seqs.data(), seqs.size() * sizeof(float)).toBase64Encoding(),
                      nullptr);
    state.setProperty("seqOccupied", juce::MemoryBlock(seqOcc.data(), seqOcc.size()).toBase64Encoding(), nullptr);
    if (auto xml = state.createXml())
    {
        copyXmlToBinary(*xml, dest);
    }
}

void BitOneProcessor::setStateInformation(const void* data, int size)
{
    auto xml = getXmlFromBinary(data, size);
    if (xml == nullptr)
    {
        return;
    }
    auto state = juce::ValueTree::fromXml(*xml);
    if (!state.isValid())
    {
        return;
    }
    apvts.replaceState(state);
    auto decode = [&state](const char* name, void* out, size_t bytes) {
        juce::MemoryBlock block;
        if (block.fromBase64Encoding(state.getProperty(name, "").toString()) && block.getSize() >= bytes)
        {
            std::memcpy(out, block.getData(), bytes);
        }
    };
    if (state.hasProperty("engineBlob"))
    {
        EngineBlob blob{};
        decode("engineBlob", &blob, sizeof(blob));
        for (int l = 0; l < 2; ++l)
        {
            auto& L = layers_[(size_t) l];
            L.params = blob.params[l];
            L.transpose = blob.transpose[l];
            L.channel = blob.channel[l];
            L.glideValue = blob.glideValue[l];
            L.glideMax = blob.glideMax[l];
            L.velPower = blob.velPower[l];
            L.arpOn = blob.arpOn[l] != 0;
            L.seqOn = blob.seqOn[l] != 0;
            L.chordOn = blob.chordOn[l] != 0;
            L.arpDir = blob.arpDir[l];
            L.arpRange = blob.arpRange[l];
            L.arpRate = blob.arpRate[l];
            const juce::String pre = l == 0 ? "lower" : "upper";
            auto parse = [](const juce::String& s) {
                std::vector<int> out;
                for (auto tok : juce::StringArray::fromTokens(s, ",", ""))
                {
                    if (tok.isNotEmpty())
                    {
                        out.push_back(tok.getIntValue());
                    }
                }
                return out;
            };
            auto seq = parse(state.getProperty(pre + "Seq", "").toString());
            if (!seq.empty())
            {
                L.seqOffsets = seq;
            }
            auto chord = parse(state.getProperty(pre + "Chord", "").toString());
            if (!chord.empty())
            {
                L.chordOffsets = chord;
            }
        }
        keyMode_ = blob.keyMode;
        highKey_ = blob.highKey;
        lowKey_ = blob.lowKey;
        bank_ = blob.bank;
        masterTune_ = blob.masterTune;
    }
    // Snapshots follow restored host values; panel mirror is
    // invalidated so the editor injects differences into the
    // panel scratchpads on open.
    for (int l = 0; l < 2; ++l)
    {
        for (int addr = 0; addr < 200; ++addr)
        {
            engineSnapshot_[(size_t) l][(size_t) addr] = rawAddr(l, addr);
            panelMirror_[(size_t) l][(size_t) addr] = -1.0f;
        }
    }
    globalSnapshot_ = {(float) keyMode_,    rawParam("stereo"),    rawParam("masterTune"), rawParam("volumeL"),
                       rawParam("volumeR"), rawParam("modSlider"), rawParam("bendSlider"), 0.0f};
    // Brisbane P4.4 (G19): states saved since then carry the snapshots the
    // engine had applied; host changes not yet applied then reach the
    // engine on the next block. Older states: as above.
    if (state.hasProperty("engineSnap") && state.hasProperty("globalSnap"))
    {
        decode("engineSnap", engineSnapshot_.data(), sizeof(engineSnapshot_));
        decode("globalSnap", globalSnapshot_.data(), sizeof(globalSnapshot_));
    }
    std::vector<float> slots((size_t) BJ_MEM_SLOTS * BJ_MEM_ACTIVE, 0.0f);
    std::vector<unsigned char> occupied(BJ_MEM_SLOTS, 0);
    decode("memSlots", slots.data(), slots.size() * sizeof(float));
    decode("memOccupied", occupied.data(), occupied.size());
    if (state.hasProperty("memSlots"))
    {
        bjMemImport(slots.data(), occupied.data());
    }
    std::vector<float> seqs((size_t) BJ_MEM_SLOTS * BJ_SEQ_FLOATS, 0.0f);
    std::vector<unsigned char> seqOcc(BJ_MEM_SLOTS, 0);
    decode("seqSlots", seqs.data(), seqs.size() * sizeof(float));
    decode("seqOccupied", seqOcc.data(), seqOcc.size());
    if (state.hasProperty("seqSlots"))
    {
        bjSeqImport(seqs.data(), seqOcc.data());
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new BitOneProcessor();
}

juce::StringArray BitOneProcessor::switchParams() const
{
    juce::StringArray ids;
    for (int a = 0; a < 200; ++a)
    {
        const BjRange& r = kBitOneRange[a];
        if (r.type == 1 && r.minV == 0.0f && r.maxV == 1.0f && (r.flags & 0x001) == 0)
        {
            ids.add("a_p" + juce::String(a));
            if (a < 100) // the upper layer has addresses 0..99
            {
                ids.add("b_p" + juce::String(a));
            }
        }
    }
    return ids;
}
