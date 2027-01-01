/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// PluginProcessor.cpp — Bristol - Roland Jupiter-8.
// Dispatch mapping is brightonJupiter.c jupiterInit() verbatim:
// controller/operator pairs per device, chan = layer sid.
// Defaults are the Bristol startup state: factory slot 11 lower,
// slot 12 upper (linked full load), Dual + Poly1, volume 0.9,
// balance/tuning 0.5 (jupiterConfigure).
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BjEditorHost.h" // P4.7 (S-V19): Classic | Simple views
#include "BristolArpeggiator.h"
#include "FactoryMemories.h"
#include <algorithm>
#include <cmath>

namespace {
// Layer device parameter ids, devices 0..52 (brightonJupiter.c
// locations table order).
const char* kDeviceIds[53] = {
    "lfoRate", "lfoDelay", "lfoWave", "modLfoLvl", "modEnvLvl", "modOscSel", "pwmLvl",    "pwmSrc",     "xmodLvl",
    "osc1_2",  "osc1_4",   "osc1_8",  "osc1_16",   "osc1Tri",   "osc1Ramp",  "osc1Pulse", "osc1Square", "sync",
    "osc2Sub", "osc2_2",   "osc2_4",  "osc2_8",    "osc2_16",   "osc2Tune",  "osc2Tri",   "osc2Ramp",   "osc2Pulse",
    "noise",   "mix",      "hpf",     "cutoff",    "resonance", "vcfMode",   "vcfEnvLvl", "vcfEnvSel",  "vcfLfo",
    "vcfKbd",  "vcaEnv",   "vcaLfo",  "adsr1A",    "adsr1D",    "adsr1S",    "adsr1R",    "adsr1Kbd",   "envInv",
    "adsr2A",  "adsr2D",   "adsr2S",  "adsr2R",    "adsr2Kbd",  "pw",        "xmodEnv",   "layerPan",
};
// Stepped device ranges (max value); 0 = continuous 0..1,
// -1 = bool.
const int kDeviceMax[53] = {
    0,  0, 3, 0, 0, 2, 0, 2,  0, -1, -1, -1, -1, -1, -1, -1, -1, 2,  -1, -1, -1, -1, -1, 0, -1, -1, -1,
    -1, 0, 0, 0, 0, 2, 0, -1, 0, 0,  0,  0,  0,  0,  0,  0,  0,  -1, 0,  0,  0,  0,  0,  0, -1, 0,
};
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout JupiterProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto addFloat = [&layout](const juce::String& id, float def) {
        layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{id, 1}, id,
                                                               juce::NormalisableRange<float>(0.0f, 1.0f), def));
    };
    auto addInt = [&layout](const juce::String& id, int lo, int hi, int def) {
        layout.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{id, 1}, id, lo, hi, def));
    };
    auto addBool = [&layout](const juce::String& id, bool def) {
        layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{id, 1}, id, def));
    };
    for (int layer = 0; layer < 2; ++layer)
    {
        const juce::String pre = layer == 0 ? "a_" : "b_";
        for (int d = 0; d < 53; ++d)
        {
            const float def = kFactoryMem[layer][d];
            if (kDeviceMax[d] > 0)
            {
                addInt(pre + kDeviceIds[d], 0, kDeviceMax[d], juce::jlimit(0, kDeviceMax[d], (int) def));
            }
            else if (kDeviceMax[d] < 0)
            {
                addBool(pre + kDeviceIds[d], def != 0.0f);
            }
            else
            {
                addFloat(pre + kDeviceIds[d], juce::jlimit(0.0f, 1.0f, def));
            }
        }
        // Arp range/mode + poly mode are cached per layer by
        // Brighton (devices 53..64); slot 11 range 3 oct, slot 12
        // range 4 oct, both Poly1, arp off.
        addInt(pre + "arpRange", 0, 3, layer == 0 ? 2 : 3);
        addInt(pre + "arpDir", -1, 3, -1);
        addInt(pre + "polyMode", 0, 3, 2);
    }
    // Mods panel (devices 65..79, slot 11)
    addFloat("bendVcoDepth", kFactoryMem[0][65]);
    addFloat("bendVcfDepth", kFactoryMem[0][66]);
    addFloat("lfo2VcoDepth", kFactoryMem[0][67]);
    addFloat("lfo2VcfDepth", kFactoryMem[0][68]);
    addBool("bendVco1En", kFactoryMem[0][69] != 0.0f);
    addBool("bendVco2En", kFactoryMem[0][70] != 0.0f);
    addBool("bendVcfEn", kFactoryMem[0][71] != 0.0f);
    addBool("lfo2VcoEn", kFactoryMem[0][72] != 0.0f);
    addBool("lfo2VcfEn", kFactoryMem[0][73] != 0.0f);
    addFloat("lfo2Delay", kFactoryMem[0][74]);
    addFloat("glide", kFactoryMem[0][75]);
    addInt("glideMode", 0, 2, (int) kFactoryMem[0][76]);
    addInt("transposeLower", 0, 2, (int) kFactoryMem[0][77]);
    addInt("transposeUpper", 0, 2, (int) kFactoryMem[0][78]);
    addFloat("bendSlider", 0.5f);
    // Globals
    addBool("holdLower", false);
    addBool("holdUpper", false);
    addBool("modEnLower", true);
    addBool("modEnUpper", false);
    addInt("keyMode", 0, 2, 0); // Dual (slot 11)
    addFloat("arpRate", kFactoryMem[0][99]);
    addBool("arpIntExt", false);
    addFloat("volume", 0.9f);
    addFloat("balance", 0.5f);
    addFloat("masterTune", 0.5f);
    addInt("panelLayer", 0, 1, 0);
    addInt("splitPoint", 0, 127, (int) kFactoryMem[0][89]);
    return layout;
}

JupiterProcessor::JupiterProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    layers_[0].modEnable = true; // slot 11 device 94
    layers_[0].arpRange = 2;
    layers_[1].arpRange = 3;
    layers_[0].transpose = 0;                   // transposeLower = 1
    layers_[1].transpose = 12;                  // transposeUpper = 2
    layers_[0].glideValue = kFactoryMem[0][75]; // glideMode 0 = lower
    layers_[0].layerGain = 0.9f * 0.5f;
    layers_[1].layerGain = 0.9f * 0.5f;
    // G45 Save as: brightonJupiter.c's Save stores the function masks in memory 88 (FUNCTION_SAVE = REAL_DEVS - 4);
    // the lower layer's buttons and the key mode as a load reads them
    presets.setSaveFixup([this](float* v) {
        v[88] = (float) bjJupiterFunctionSave();
        brisbanePresetLayerImage(v, "a_", apvts);
    });
    // the upper layer into a second memory, linked both ways (MEM_LINK 90, MY_MEM 91), as two Bristol Saves
    presets.setSaveCompanion(
        [this](float* main, int mainSlot, float* upper, int upperSlot) {
            brisbanePresetLayerImage(upper, "b_", apvts);
            main[90] = (float) upperSlot;
            main[91] = (float) mainSlot;
            upper[90] = (float) mainSlot;
            upper[91] = (float) upperSlot;
            return true;
        },
        "upper");
    presets.setStrictSaveTest(true);
}

void JupiterProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    sampleRate_ = sampleRate;
    for (auto& L : layers_)
    {
        L.global.setSampleRate(sampleRate);
        for (auto& v : L.voices)
        {
            v.voice.setSampleRate(sampleRate);
        }
    }
    const size_t n = (size_t) juce::jmax(1024, samplesPerBlock);
    gateBuf_.assign(n, 0.0f);
    trigBuf_.assign(n, 0.0f);
    pitchBuf_.assign(n, 0.5f);
    monoBuf_.assign(n, 0.0f);
    mixL_.assign(n, 0.0f);
    mixR_.assign(n, 0.0f);
}

int JupiterProcessor::voiceLimit(int layer) const
{
    const auto& L = layers_[(size_t) layer];
    if (L.voiceCountMode == 2)
    {
        return 1; // Solo
    }
    if (layer == 0 && keyMode() == 2)
    {
        return 8; // All: lower takes all 8
    }
    return 4;
}

JupiterVoice::Params JupiterProcessor::readParams(int layer) const
{
    JupiterVoice::Params p;
    auto f = [this, layer](const char* id) { return rawLayer(layer, id); };
    auto b = [&f](const char* id) { return f(id) > 0.5f; };
    p.lfoRate = f("lfoRate");
    p.lfoDelay = f("lfoDelay");
    p.lfoWave = (int) f("lfoWave");
    p.modLfoLvl = f("modLfoLvl");
    p.modEnvLvl = f("modEnvLvl");
    p.modOscSel = (int) f("modOscSel");
    p.pwmLvl = f("pwmLvl");
    p.pwmSrc = (int) f("pwmSrc");
    p.xmodLvl = f("xmodLvl");
    p.osc1_2 = b("osc1_2");
    p.osc1_4 = b("osc1_4");
    p.osc1_8 = b("osc1_8");
    p.osc1_16 = b("osc1_16");
    p.osc1Tri = b("osc1Tri");
    p.osc1Ramp = b("osc1Ramp");
    p.osc1Pulse = b("osc1Pulse");
    p.osc1Square = b("osc1Square");
    p.sync = (int) f("sync");
    p.osc2Sub = b("osc2Sub");
    p.osc2_2 = b("osc2_2");
    p.osc2_4 = b("osc2_4");
    p.osc2_8 = b("osc2_8");
    p.osc2_16 = b("osc2_16");
    p.osc2Tune = f("osc2Tune");
    p.osc2Tri = b("osc2Tri");
    p.osc2Ramp = b("osc2Ramp");
    p.osc2Pulse = b("osc2Pulse");
    p.noiseOn = b("noise");
    p.mix = f("mix");
    p.hpf = f("hpf");
    p.cutoff = f("cutoff");
    p.resonance = f("resonance");
    p.vcfMode = (int) f("vcfMode");
    p.vcfEnvLvl = f("vcfEnvLvl");
    p.vcfEnvSel = b("vcfEnvSel");
    p.vcfLfo = f("vcfLfo");
    p.vcfKbd = f("vcfKbd");
    p.vcaEnv = f("vcaEnv");
    p.vcaLfo = f("vcaLfo");
    p.adsr1A = f("adsr1A");
    p.adsr1D = f("adsr1D");
    p.adsr1S = f("adsr1S");
    p.adsr1R = f("adsr1R");
    p.adsr1Kbd = f("adsr1Kbd");
    p.envInv = b("envInv");
    p.adsr2A = f("adsr2A");
    p.adsr2D = f("adsr2D");
    p.adsr2S = f("adsr2S");
    p.adsr2R = f("adsr2R");
    p.adsr2Kbd = f("adsr2Kbd");
    p.pw = f("pw");
    p.xmodEnv = b("xmodEnv");
    p.layerPan = f("layerPan");
    // Mods depths are switch-gated by DSM dispatch; enables are
    // folded into the depth values, switches kept for the panel.
    p.bendVcoDepth = bendVco1Depth_;
    p.bendVco1En = bendVco1Depth_ != 0.0f;
    p.bendVco2En = bendVco2Depth_ != 0.0f;
    if (p.bendVco2En && !p.bendVco1En)
    {
        p.bendVcoDepth = bendVco2Depth_;
    }
    p.bendVcfDepth = bendVcfDepth_;
    p.bendVcfEn = bendVcfDepth_ != 0.0f;
    p.lfo2VcoDepth = lfo2VcoDepth_;
    p.lfo2VcoEn = lfo2VcoDepth_ != 0.0f;
    p.lfo2VcfDepth = lfo2VcfDepth_;
    p.lfo2VcfEn = lfo2VcfDepth_ != 0.0f;
    p.lfo2Delay = rawParam("lfo2Delay");
    p.modEnable = layers_[(size_t) layer].modEnable;
    p.bendWheel = rawParam("bendSlider");
    p.lfoUni = lfoUni_;
    p.noiseUni = noiseUni_;
    p.pinkNoise = pinkNoise_;
    p.env1Rezero = env1Rezero_;
    p.env1Cond = env1Cond_;
    p.env2Rezero = env2Rezero_;
    p.env2Cond = env2Cond_;
    return p;
}

void JupiterProcessor::setParam(const char* id, float v)
{
    if (auto* p = apvts.getParameter(id))
    {
        p->setValueNotifyingHost(p->convertTo0to1(v));
    }
}
void JupiterProcessor::setLayerParam(int layer, const char* base, float v)
{
    setParam(((layer == 0 ? "a_" : "b_") + juce::String(base)).toRawUTF8(), v);
}

void JupiterProcessor::applyGuiMode(int km, int split)
{
    setParam("keyMode", (float) km);
    setParam("splitPoint", (float) split);
}

void JupiterProcessor::voiceNoteOn(int layer, int note, float velocity)
{
    note = juce::jlimit(0, 127, note);
    auto& L = layers_[(size_t) layer];
    const int limit = voiceLimit(layer);
    std::vector<Voice*> targets;
    if (L.unison)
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
    const float bend = L.pitchWheel * 2.0f;
    const float tune = (rawParam("masterTune") - 0.5f) * 2.0f;
    const float targetPitch = 0.5f + ((float) note + bend + tune + (float) L.transpose - 69.0f) / 120.0f;
    // Engine glide: glide = value^2 * glidemax (bristoljupiter.c
    // 126/0); glidemax default 5 s in the Bristol ports.
    const double glideSeconds = (double) L.glideValue * L.glideValue * 5.0;
    for (auto* target : targets)
    {
        const bool hadLastKey = target->note >= 0;
        target->note = note;
        target->gate = true;
        target->active = true;
        target->triggerPending = true;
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

void JupiterProcessor::voiceNoteOff(int layer, int note)
{
    for (auto& v : layers_[(size_t) layer].voices)
    {
        if (v.active && v.gate && v.note == note)
        {
            v.gate = false; // pitch kept through release
        }
    }
}

int JupiterProcessor::rateSamples(int layer) const
{
    return bristolarp::rateSamples(layers_[(size_t) layer].arpRate, sampleRate_);
}

void JupiterProcessor::stopStep(int layer)
{
    auto& L = layers_[(size_t) layer];
    if (L.currentStepNote >= 0)
    {
        voiceNoteOff(layer, L.currentStepNote);
    }
    L.currentStepNote = -1;
}

void JupiterProcessor::stepArpSeq(int layer)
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

void JupiterProcessor::syncPatternToGui(int layer)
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

void JupiterProcessor::layerNoteOn(int layer, int note, float velocity)
{
    note = juce::jlimit(0, 127, note);
    auto& L = layers_[(size_t) layer];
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

void JupiterProcessor::layerNoteOff(int layer, int note)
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

void JupiterProcessor::releaseHeldNotes(int layer)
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

void JupiterProcessor::allNotesOff(int layer, bool soundOff)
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

void JupiterProcessor::inputNoteOn(int note, float velocity, int channel)
{
    if (channel == baseChannel_ + 1)
    {
        layerNoteOn(1, note, velocity); // upper engine channel
        return;
    }
    if (channel != baseChannel_)
    {
        return;
    }
    const int km = keyMode();
    if (km == 2) // All: lower 8 voices, upper lowkey 127
    {
        layerNoteOn(0, note, velocity);
        if (note >= 127)
        {
            layerNoteOn(1, note, velocity);
        }
    }
    else if (km == 1) // Split
    {
        if (note <= (int) rawParam("splitPoint"))
        {
            layerNoteOn(0, note, velocity);
        }
        else
        {
            layerNoteOn(1, note, velocity);
        }
    }
    else // Dual
    {
        layerNoteOn(0, note, velocity);
        layerNoteOn(1, note, velocity);
    }
}

void JupiterProcessor::inputNoteOff(int note, int channel)
{
    if (channel != baseChannel_ && channel != baseChannel_ + 1)
    {
        return;
    }
    // Release from both layers regardless of current mode/split
    // so a mode change cannot stick a note.
    layerNoteOff(0, note);
    layerNoteOff(1, note);
}

// ---------------------------------------------------------------- dispatch
void JupiterProcessor::handleBrightonMsg(int controller, int oper, int value, int chan)
{
    if (syncingToGui)
    {
        return;
    }
    const float v = juce::jlimit(0.0f, 1.0f, value / 16383.0f);
    const int layer = (chan == BJ_SID_B) ? 1 : 0;
    auto& L = layers_[(size_t) layer];

    // Panel keyboard (brightonKeys): note on/off, chan = MIDI chan.
    if (controller == 0xd00 || controller == 0xe00)
    {
        std::lock_guard<std::mutex> lock(guiMutex_);
        guiNotes_.push_back({value, controller == 0xd00, chan});
        return;
    }
    // P4.7: the Mods panel changed (shim bjModsPoll): host parameters follow memory 65..79.
    if (controller == 0x1003)
    {
        static const char* kMods[15] = {
            "bendVcoDepth", "bendVcfDepth", "lfo2VcoDepth",   "lfo2VcfDepth",   "bendVco1En",
            "bendVco2En",   "bendVcfEn",    "lfo2VcoEn",      "lfo2VcfEn",      "lfo2Delay",
            "glide",        "glideMode",    "transposeLower", "transposeUpper", "bendSlider",
        };
        for (int i = 0; i < 15; ++i)
        {
            const float m = bjMemParam(65 + i);
            if (m >= 0.0f)
            {
                setParam(kMods[i], m);
            }
        }
        return;
    }
    // Bend slider: bristolMidiControl CC1 (jupiterBend).
    if (controller == 0x1001)
    {
        if (oper == 1)
        {
            setParam("bendSlider", juce::jlimit(0.0f, 1.0f, value / 127.0f));
        }
        return;
    }
    // System messages (controller 127, oper 0, encoded value).
    if (controller == 127 && oper == 0)
    {
        if ((value & 0xffffff00) == 0x800) // BRISTOL_ALL_NOTES_OFF
        {
            // G34: both layers, as Bristol's engine (bristolsystem.c: allNotesOff(audiomain, -1), "ALL notes, ALL
            // synths"); the panel's MIDI Release sends it on the lower layer's id only.
            allNotesOff(-1, false);
        }
        else if ((value & 0xffffff00) == 0x900) // LOWKEY
        {
            const int low = value & 0xff;
            if (low >= 127)
            {
                setParam("keyMode", 2.0f); // All
            }
            else if (low > 0)
            {
                setParam("keyMode", 1.0f); // Split
                setParam("splitPoint", (float) (low - 1 - 12));
            }
            else
            {
                setParam("keyMode", 0.0f); // Dual
            }
        }
        else if ((value & 0xffffff00) == 0xa00) // HIGHKEY
        {
            const int high = value & 0xff;
            if (high < 127)
            {
                setParam("keyMode", 1.0f);
                setParam("splitPoint", (float) (high - 12));
            }
        }
        else if (value >= 0xb00 && value < 0xc00) // TRANSPOSE
        {
            L.transpose = value - 0xb18;
        }
        else if ((value & 0xfffffff0) == 0x700) // MIDICHANNEL
        {
            if (layer == 0)
            {
                baseChannel_ = juce::jlimit(0, 14, value & 0xf);
            }
        }
        return;
    }
    // Arpeggiator/sequencer/chord (controller 64).
    if (controller == 64)
    {
        switch (oper)
        {
            case 0: // ARP_ENABLE
                L.arpOn = value != 0;
                setLayerParam(layer, "arpDir", L.arpOn ? (float) L.arpDir : -1.0f);
                if (!L.arpOn && !L.seqOn)
                {
                    stopStep(layer);
                }
                break;
            case 1: // ARP_DIR
                if (value >= 0 && value <= 3)
                {
                    L.arpDir = value;
                    if (L.arpOn)
                    {
                        setLayerParam(layer, "arpDir", (float) value);
                    }
                }
                break;
            case 2: // ARP_RANGE
                L.arpRange = juce::jlimit(0, 3, value);
                setLayerParam(layer, "arpRange", (float) L.arpRange);
                break;
            case 3: // ARP_RATE
                L.arpRate = v;
                setParam("arpRate", v);
                break;
            case 5:
                L.arpTrigger = value != 0;
                break;
            case 6: // POLY_2
                L.poly2 = value != 0;
                if (L.poly2)
                {
                    setLayerParam(layer, "polyMode", 3.0f);
                }
                break;
            case 16: // CHORD_ENABLE (Hold; per layer since fd05ade fixed Bristol's Hold Upper -> lower bug)
                L.chordOn = value != 0;
                setParam(layer == 0 ? "holdLower" : "holdUpper", L.chordOn ? 1.0f : 0.0f);
                break;
            case 17: // CHORD_RESEQ
                if (value != 0)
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
                L.seqOn = value != 0;
                if (!L.seqOn && !L.arpOn)
                {
                    stopStep(layer);
                }
                break;
            case 33: // SEQ_DIR (101 from jupiterSeqMode bug: ignore)
                if (value >= 0 && value <= 3)
                {
                    L.arpDir = value;
                }
                break;
            case 34: // SEQ_RANGE
                L.arpRange = juce::jlimit(0, 3, value);
                break;
            case 35:
                L.arpRate = v;
                break; // SEQ_RATE
            case 38:   // SEQ_RESEQ
                if (value != 0)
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
    // Engine controllers.
    switch (controller)
    {
        case 0: // LFO1
            if (oper == 0)
            {
                setLayerParam(layer, "lfoRate", v);
            }
            else if (oper == 1)
            {
                lfoUni_ = value != 0;
            }
            break;
        case 1: // LFO2 (function touch sense)
            if (oper == 1 || oper == 2)
            {
                lfo2Kbd_ = value != 0;
            }
            break;
        case 2: // LFO1 delay ADSR
            if (oper == 0)
            {
                setLayerParam(layer, "lfoDelay", v);
            }
            else if (oper == 5)
            {
                lfoVelTrack_ = value != 0;
            }
            break;
        case 3: // LFO2 delay ADSR
            if (oper == 0)
            {
                setParam("lfo2Delay", v);
            }
            break;
        case 4: // DCO1
            switch (oper)
            {
                case 0:
                    setLayerParam(layer, "osc1_16", value != 0);
                    break;
                case 1:
                    setLayerParam(layer, "osc1_8", value != 0);
                    break;
                case 2:
                    setLayerParam(layer, "osc1_4", value != 0);
                    break;
                case 3:
                    setLayerParam(layer, "osc1_2", value != 0);
                    break;
                case 4:
                    setLayerParam(layer, "osc1Tri", value != 0);
                    break;
                case 5:
                    setLayerParam(layer, "osc1Ramp", value != 0);
                    break;
                case 6:
                    setLayerParam(layer, "osc1Pulse", value != 0);
                    break;
                case 7:
                    setLayerParam(layer, "pw", v);
                    break;
                case 11:
                    setLayerParam(layer, "osc1Square", value != 0);
                    break;
                default:
                    break;
            }
            break;
        case 5: // DCO2
            switch (oper)
            {
                case 0:
                    setLayerParam(layer, "osc2_16", value != 0);
                    break;
                case 1:
                    setLayerParam(layer, "osc2_8", value != 0);
                    break;
                case 2:
                    setLayerParam(layer, "osc2_4", value != 0);
                    break;
                case 3:
                    setLayerParam(layer, "osc2_2", value != 0);
                    break;
                case 4:
                    setLayerParam(layer, "osc2Tri", value != 0);
                    break;
                case 5:
                    setLayerParam(layer, "osc2Ramp", value != 0);
                    break;
                case 6:
                    setLayerParam(layer, "osc2Pulse", value != 0);
                    break;
                case 7:
                    setLayerParam(layer, "pw", v);
                    break;
                case 9:
                    setLayerParam(layer, "osc2Tune", v);
                    break;
                case 12:
                    setLayerParam(layer, "osc2Sub", value != 0);
                    break;
                default:
                    break;
            }
            break;
        case 6: // VCF
            switch (oper)
            {
                case 0:
                    setLayerParam(layer, "cutoff", v);
                    break;
                case 1:
                    setLayerParam(layer, "resonance", v);
                    break;
                case 3:
                    setLayerParam(layer, "vcfKbd", v);
                    break;
                case 4:
                    if (value == 4)
                    {
                        setLayerParam(layer, "vcfMode", 0.0f);
                    }
                    break;
                case 6:
                    if (value == 1)
                    {
                        setLayerParam(layer, "vcfMode", 1.0f);
                    }
                    else if (value == 2)
                    {
                        setLayerParam(layer, "vcfMode", 2.0f);
                    }
                    break;
                default:
                    break;
            }
            break;
        case 7: // ADSR1
            switch (oper)
            {
                case 0:
                    setLayerParam(layer, "adsr1A", v);
                    break;
                case 1:
                    setLayerParam(layer, "adsr1D", v);
                    break;
                case 2:
                    setLayerParam(layer, "adsr1S", v);
                    break;
                case 3:
                    setLayerParam(layer, "adsr1R", v);
                    break;
                case 5:
                    setLayerParam(layer, "adsr1Kbd", v);
                    break;
                case 6:
                    env1Rezero_ = value != 0;
                    break;
                case 7:
                    env1Cond_ = value != 0;
                    break;
                case 8:
                    env1AtkTrack_ = value != 0;
                    break;
                default:
                    break;
            }
            break;
        case 9: // ADSR2
            switch (oper)
            {
                case 0:
                    setLayerParam(layer, "adsr2A", v);
                    break;
                case 1:
                    setLayerParam(layer, "adsr2D", v);
                    break;
                case 2:
                    setLayerParam(layer, "adsr2S", v);
                    break;
                case 3:
                    setLayerParam(layer, "adsr2R", v);
                    break;
                case 5:
                    setLayerParam(layer, "adsr2Kbd", v);
                    break;
                case 6:
                    env2Rezero_ = value != 0;
                    break;
                case 7:
                    env2Cond_ = value != 0;
                    break;
                case 8:
                    env2AtkTrack_ = value != 0;
                    break;
                default:
                    break;
            }
            break;
        case 10: // noise
            if (oper == 1)
            {
                pinkNoise_ = value != 0;
            }
            break;
        case 11: // HPF
            if (oper == 0)
            {
                setLayerParam(layer, "hpf", v);
            }
            break;
        case 126: // global
            switch (oper)
            {
                case 0:
                    L.glideValue = v;
                    break;
                case 1:
                    setParam("masterTune", v);
                    break;
                case 2: // voice count mode
                    L.voiceCountMode = juce::jlimit(0, 2, value);
                    if (value == 2)
                    {
                        setLayerParam(layer, "polyMode", 0.0f);
                    }
                    else if (!L.unison && !L.poly2)
                    {
                        setLayerParam(layer, "polyMode", 2.0f);
                    }
                    break;
                case 3:
                    L.layerGain = v;
                    break;
                case 4:
                    setLayerParam(layer, "layerPan", v);
                    break;
                case 5:
                    setLayerParam(layer, "noise", value != 0);
                    break;
                case 6:
                    setLayerParam(layer, "mix", v);
                    break;
                case 7:
                    L.unison = value != 0;
                    if (L.unison)
                    {
                        setLayerParam(layer, "polyMode", 1.0f);
                    }
                    else if (L.voiceCountMode != 2 && !L.poly2)
                    {
                        setLayerParam(layer, "polyMode", 2.0f);
                    }
                    break;
                case 8:
                    setLayerParam(layer, "xmodLvl", v);
                    break;
                case 9:
                    setLayerParam(layer, "modLfoLvl", v);
                    break;
                case 10:
                    setLayerParam(layer, "modEnvLvl", v);
                    break;
                case 11:
                    setLayerParam(layer, "modOscSel", (float) juce::jlimit(0, 2, value));
                    break;
                case 12:
                case 13:
                case 14:
                case 15:
                    setLayerParam(layer, "lfoWave", (float) (oper - 12));
                    break;
                case 16:
                    setLayerParam(layer, "pwmLvl", v);
                    break;
                case 17:
                    setLayerParam(layer, "pwmSrc", (float) juce::jlimit(0, 2, value));
                    break;
                case 18:
                    setLayerParam(layer, "vcfEnvLvl", v);
                    break;
                case 19:
                    setLayerParam(layer, "vcfEnvSel", value != 0);
                    break;
                case 20:
                    setLayerParam(layer, "vcfLfo", v);
                    break;
                case 21:
                    setLayerParam(layer, "vcaEnv", v);
                    break;
                case 22:
                    setLayerParam(layer, "vcaLfo", v);
                    break;
                case 23:
                    bendVco1Depth_ = v;
                    break;
                case 24:
                    bendVco2Depth_ = v;
                    break;
                case 25:
                    bendVcfDepth_ = v;
                    break;
                case 26:
                    lfo2VcoDepth_ = v;
                    break;
                case 27:
                    lfo2VcfDepth_ = v;
                    break;
                case 29:
                    lfoUni_ = value != 0;
                    break;
                case 30:
                    setLayerParam(layer, "xmodEnv", value != 0);
                    break;
                case 31:
                    noiseUni_ = value != 0;
                    break;
                case 38:
                    setLayerParam(layer, "sync", (float) juce::jlimit(0, 2, value));
                    break;
                case 39:
                    setLayerParam(layer, "envInv", value != 0);
                    break;
                case 40:
                    L.modEnable = value != 0;
                    setParam(layer == 0 ? "modEnLower" : "modEnUpper", L.modEnable ? 1.0f : 0.0f);
                    break;
                default:
                    break; // 101 dummy
            }
            break;
        default:
            break;
    }
}

// ---------------------------------------------------------------- render
void JupiterProcessor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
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
        trigBuf_.assign((size_t) num, 0.0f);
        pitchBuf_.assign((size_t) num, 0.5f);
        monoBuf_.assign((size_t) num, 0.0f);
    }
    std::fill(mixL_.begin(), mixL_.begin() + num, 0.0f);
    std::fill(mixR_.begin(), mixR_.begin() + num, 0.0f);
    for (int layer = 0; layer < 2; ++layer)
    {
        auto& L = layers_[(size_t) layer];
        bool anyActive = false, anyGate = false;
        for (auto& v : L.voices)
        {
            anyActive = anyActive || v.active;
            anyGate = anyGate || (v.active && v.gate);
        }
        if (!anyActive)
        {
            continue; // idle layer not rendered
        }
        auto params = readParams(layer);
        L.global.update(params);
        L.global.render(num, anyGate);
        const float pan = params.layerPan;
        const float gainL = L.layerGain * (1.0f - pan) * 0.9f;
        const float gainR = L.layerGain * pan * 0.9f;
        for (auto& v : L.voices)
        {
            if (!v.active)
            {
                continue; // idle voices not rendered
            }
            auto vp = params;
            vp.velocity = v.velocity;
            v.voice.update(vp);
            for (int i = 0; i < num; ++i)
            {
                gateBuf_[(size_t) i] = v.gate ? 1.0f : 0.0f;
                trigBuf_[(size_t) i] = (v.triggerPending && i == 0) ? 1.0f : 0.0f;
                if (v.glideStep > 0.0f)
                {
                    const float target = 0.5f + ((float) v.note + L.pitchWheel * 2.0f +
                                                 (rawParam("masterTune") - 0.5f) * 2.0f + (float) L.transpose - 69.0f) /
                                                    120.0f;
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
                pitchBuf_[(size_t) i] = v.currentPitch;
            }
            v.triggerPending = false;
            v.voice.render(gateBuf_.data(), trigBuf_.data(), pitchBuf_.data(), L.global.lfo1(), L.global.noise(),
                           L.global.lfo2(), num, monoBuf_.data());
            for (int i = 0; i < num; ++i)
            {
                mixL_[(size_t) i] += monoBuf_[(size_t) i] * gainL;
                mixR_[(size_t) i] += monoBuf_[(size_t) i] * gainR;
            }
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

void JupiterProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    if (panic_.exchange(false))
    {
        allNotesOff(-1, true);
    }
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
                inputNoteOn(n.note, 0.9f, n.chan);
            }
            else
            {
                inputNoteOff(n.note, n.chan);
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
            inputNoteOn(msg.getNoteNumber(), msg.getFloatVelocity(), channel);
        }
        else if (msg.isNoteOff())
        {
            inputNoteOff(msg.getNoteNumber(), channel);
        }
        else if (msg.isPitchWheel())
        {
            const float pw = (msg.getPitchWheelValue() - 8192) / 8192.0f;
            if (channel == baseChannel_ || channel == baseChannel_ + 1)
            {
                layers_[0].pitchWheel = pw;
                layers_[1].pitchWheel = pw;
                for (auto& L : layers_)
                {
                    for (auto& v : L.voices)
                    {
                        if (v.active && v.gate)
                        {
                            v.currentPitch =
                                0.5f + ((float) v.note + pw * 2.0f + (rawParam("masterTune") - 0.5f) * 2.0f +
                                        (float) L.transpose - 69.0f) /
                                           120.0f;
                        }
                    }
                }
            }
        }
        else if (msg.isController())
        {
            const int cc = msg.getControllerNumber();
            const int val = msg.getControllerValue();
            if (cc == 1) // mod wheel = bend control (contcontroller[1])
            {
                setParam("bendSlider", val / 127.0f);
            }
            else if (cc == 64) // sustain pedal
            {
                for (int l = 0; l < 2; ++l)
                {
                    if (channel != baseChannel_ + l && channel != baseChannel_)
                    {
                        continue;
                    }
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

juce::AudioProcessorEditor* JupiterProcessor::createEditor()
{
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<JupiterEditor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
}

// ---------------------------------------------------------------- state
void JupiterProcessor::getStateInformation(juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty("baseChannel", baseChannel_, nullptr);
    state.setProperty("bendVco1Depth", bendVco1Depth_, nullptr);
    state.setProperty("bendVco2Depth", bendVco2Depth_, nullptr);
    state.setProperty("bendVcfDepth", bendVcfDepth_, nullptr);
    state.setProperty("lfo2VcoDepth", lfo2VcoDepth_, nullptr);
    state.setProperty("lfo2VcfDepth", lfo2VcfDepth_, nullptr);
    for (int l = 0; l < 2; ++l)
    {
        const juce::String pre = l == 0 ? "lower" : "upper";
        state.setProperty(pre + "Glide", layers_[(size_t) l].glideValue, nullptr);
        state.setProperty(pre + "Gain", layers_[(size_t) l].layerGain, nullptr);
        state.setProperty(pre + "Transpose", layers_[(size_t) l].transpose, nullptr);
        state.setProperty(pre + "VoiceCount", layers_[(size_t) l].voiceCountMode, nullptr);
        state.setProperty(pre + "Unison", layers_[(size_t) l].unison, nullptr);
        state.setProperty(pre + "Poly2", layers_[(size_t) l].poly2, nullptr);
        juce::String seq, chord;
        for (int o : layers_[(size_t) l].seqOffsets)
        {
            seq += juce::String(o) + ",";
        }
        for (int o : layers_[(size_t) l].chordOffsets)
        {
            chord += juce::String(o) + ",";
        }
        state.setProperty(pre + "Seq", seq, nullptr);
        state.setProperty(pre + "Chord", chord, nullptr);
    }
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

void JupiterProcessor::setStateInformation(const void* data, int size)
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
    baseChannel_ = (int) state.getProperty("baseChannel", 0);
    bendVco1Depth_ = (float) state.getProperty("bendVco1Depth", 0.35);
    bendVco2Depth_ = (float) state.getProperty("bendVco2Depth", 0.0);
    bendVcfDepth_ = (float) state.getProperty("bendVcfDepth", 0.45);
    lfo2VcoDepth_ = (float) state.getProperty("lfo2VcoDepth", 0.05);
    lfo2VcfDepth_ = (float) state.getProperty("lfo2VcfDepth", 0.5);
    for (int l = 0; l < 2; ++l)
    {
        const juce::String pre = l == 0 ? "lower" : "upper";
        auto& L = layers_[(size_t) l];
        L.glideValue = (float) state.getProperty(pre + "Glide", 0.0);
        L.layerGain = (float) state.getProperty(pre + "Gain", 0.45);
        L.transpose = (int) state.getProperty(pre + "Transpose", l == 0 ? 0 : 12);
        L.voiceCountMode = (int) state.getProperty(pre + "VoiceCount", 0);
        L.unison = (bool) state.getProperty(pre + "Unison", false);
        L.poly2 = (bool) state.getProperty(pre + "Poly2", false);
        L.modEnable = rawParam(l == 0 ? "modEnLower" : "modEnUpper") > 0.5f;
        L.arpRange = (int) rawLayer(l, "arpRange");
        const int dir = (int) rawLayer(l, "arpDir");
        L.arpOn = dir >= 0;
        if (dir >= 0)
        {
            L.arpDir = dir;
        }
        L.arpRate = rawParam("arpRate");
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
    auto decode = [&state](const char* name, void* out, size_t bytes) {
        juce::MemoryBlock block;
        if (block.fromBase64Encoding(state.getProperty(name, "").toString()) && block.getSize() >= bytes)
        {
            std::memcpy(out, block.getData(), bytes);
        }
    };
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
    return new JupiterProcessor();
}
