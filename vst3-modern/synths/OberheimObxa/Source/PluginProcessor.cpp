/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BjEditorHost.h" // P4.7 (S-V19): Classic | Simple views
#include "BjLog.h"
#include "BristolArpeggiator.h"
#include <algorithm>
#include <cmath>
#include <cstring>

extern "C" void bjSeqSetPattern(const int* seq, int seqCount, const int* chord, int chordCount);
extern "C" int bjSeqExport(float* out);
extern "C" void bjSeqImport(const float* in, int count);

namespace {
// Layer parameter table: devices 0..44 of brightonOBXa.c
// locations (+ PW storage), defaults = obxa11.mem layers A/B.
struct LayerParam
{
    const char* id;
    const char* name;
    int kind; // 0 float, 1 bool, 2 int 0..5, 3 int 0..47
    float defA;
    float defB;
};
const LayerParam kLayerParams[] = {
    {"glide", "Glide", 0, 0.4157f, 0.0f},
    {"unison", "Unison", 1, 0.0f, 0.0f},
    {"osc2Detune", "Osc2 Detune", 0, 0.5371f, 0.5191f},
    {"lfoFreq", "LFO Rate", 0, 0.3271f, 0.6342f},
    {"lfoSine", "LFO Sine", 1, 1.0f, 1.0f},
    {"lfoSquare", "LFO Square", 1, 0.0f, 0.0f},
    {"lfoSH", "LFO Sample/Hold", 1, 0.0f, 0.0f},
    {"fmDepth", "Mod FM Gain", 0, 0.1300f, 0.0376f},
    {"fmOsc1", "Mod FM Osc1", 1, 1.0f, 1.0f},
    {"fmOsc2", "Mod FM Osc2", 1, 0.0f, 1.0f},
    {"fmFilt", "Mod FM Filter", 1, 0.0f, 1.0f},
    {"pwmDepth", "Mod PWM Gain", 0, 0.3984f, 0.3856f},
    {"pwmOsc1", "Mod PWM Osc1", 1, 1.0f, 1.0f},
    {"pwmOsc2", "Mod PWM Osc2", 1, 1.0f, 1.0f},
    {"osc1Transpose", "Osc1 Transpose", 2, 1.0f, 0.0f},
    {"osc1PW", "Osc1 Pulse Width", 0, 1.0f, 0.9450f},
    {"osc2PW", "Osc2 Pulse Width", 0, 0.2369f, 1.0f},
    {"oscPWPanel", "Osc PW Knob", 0, 1.0f, 0.9450f},
    {"osc2Tune", "Osc2 Frequency (semitones)", 3, 8.0f, 1.0f},
    {"osc1Saw", "Osc1 Sawtooth", 1, 0.0f, 0.0f},
    {"osc1Pulse", "Osc1 Pulse", 1, 1.0f, 1.0f},
    {"osc1Tri", "Osc1 Triangle", 1, 0.0f, 0.0f},
    {"osc1Env", "Osc1 Env Mod", 1, 0.0f, 0.0f},
    {"sync", "Osc Sync", 1, 0.0f, 0.0f},
    {"osc2Saw", "Osc2 Sawtooth", 1, 1.0f, 1.0f},
    {"osc2Pulse", "Osc2 Pulse", 1, 1.0f, 1.0f},
    {"osc2Tri", "Osc2 Triangle", 1, 0.0f, 0.0f},
    {"filter12_24", "VCF 12/24", 1, 0.0f, 0.0f},
    {"cutoff", "VCF Cutoff", 0, 0.2853f, 0.3182f},
    {"resonance", "VCF Resonance", 0, 0.8840f, 0.8083f},
    {"modLevel", "VCF Mod Level", 0, 0.8995f, 0.9717f},
    {"mixOsc1", "Mix Osc1", 1, 1.0f, 1.0f},
    {"vcfKbd", "VCF Keyboard", 1, 0.0f, 0.0f},
    {"mixOsc2Half", "Mix Osc2 Half", 1, 1.0f, 1.0f},
    {"mixOsc2Full", "Mix Osc2 Full", 1, 1.0f, 1.0f},
    {"mixNoise", "Mix Noise", 1, 0.0f, 0.0f},
    {"vcfAttack", "VCF Attack", 0, 0.0f, 0.0f},
    {"vcfDecay", "VCF Decay", 0, 0.6746f, 0.2401f},
    {"vcfSustain", "VCF Sustain", 0, 0.0879f, 0.1160f},
    {"vcfRelease", "VCF Release", 0, 0.6144f, 0.5736f},
    {"vcaAttack", "VCA Attack", 0, 0.0f, 0.0f},
    {"vcaDecay", "VCA Decay", 0, 0.6429f, 0.1978f},
    {"vcaSustain", "VCA Sustain", 0, 0.4415f, 0.4239f},
    {"vcaRelease", "VCA Release", 0, 0.1586f, 0.2369f},
    {"masterVolume", "Master Volume", 0, 0.6429f, 0.7014f},
    {"reset", "Reset (min release)", 1, 0.0f, 0.0f},
    {"tremolo", "LFO Mod VCA", 1, 0.0f, 0.0f},
    {"balance", "Balance", 0, 0.6070f, 0.3830f},
    {"masterTuning", "Master Tune", 0, 0.5432f, 0.5f},
};
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout ObxaProcessor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    for (int layer = 0; layer < 2; ++layer)
    {
        const char* prefix = layer == 0 ? "a_" : "b_";
        const char* layerName = layer == 0 ? "Layer A " : "Layer B ";
        for (const auto& lp : kLayerParams)
        {
            const float def = layer == 0 ? lp.defA : lp.defB;
            const juce::String id = juce::String(prefix) + lp.id;
            const juce::String name = juce::String(layerName) + lp.name;
            if (lp.kind == 1)
            {
                p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{id, 1}, name, def > 0.5f));
            }
            else if (lp.kind == 2)
            {
                p.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{id, 1}, name, 0, 5, (int) def));
            }
            else if (lp.kind == 3)
            {
                p.push_back(
                    std::make_unique<juce::AudioParameterInt>(juce::ParameterID{id, 1}, name, 0, 47, (int) def));
            }
            else
            {
                p.push_back(std::make_unique<juce::AudioParameterFloat>(
                    juce::ParameterID{id, 1}, name, juce::NormalisableRange<float>(0.0f, 1.0f), def));
            }
        }
    }
    auto F = [&p](const char* id, const char* name, float def) {
        p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{id, 1}, name,
                                                                juce::NormalisableRange<float>(0.0f, 1.0f), def));
    };
    auto B = [&p](const char* id, const char* name, bool def) {
        p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{id, 1}, name, def));
    };
    // Globals: defaults = obxa11.mem mode/mods spare +
    // obxaConfigure (seq rate 0.4, arp range 2 octaves).
    p.push_back(
        std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"mode", 1}, "Mode (Poly/Split/Layer)", 0, 2, 2));
    p.push_back(
        std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"splitPoint", 1}, "Split Point", 0, 127, 0));
    B("panelLayer", "Panel Layer B", false);
    F("modLfoRate", "Mod LFO Rate", 0.7857f);
    F("modLfoDepth", "Mod LFO Depth", 0.0391f);
    B("modLower", "Mod Lower (Layer B)", true);
    B("modUpper", "Mod Upper (Layer A)", true);
    B("modOsc1Btn", "Mod Osc1", false);
    B("modOsc2Btn", "Mod Osc2", false);
    B("modPwmBtn", "Mod PWM", true);
    B("modNarrow", "Mod Amount Narrow", true);
    B("transposeDown", "Transpose Down", false);
    B("transposeUp", "Transpose Up", true);
    B("multiLfo", "Multi LFO", true);
    F("seqRate", "Arp/Seq Rate", 0.4f);
    p.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"arpDir", 1}, "Arp Direction", 0, 2, 0));
    p.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"arpRange", 1}, "Arp Range", 0, 2, 1));
    return {p.begin(), p.end()};
}

ObxaProcessor::ObxaProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    // Mod enables from obxa11 mods: lower+upper on, PWM on.
    layers_[0].modPwm = true;
    layers_[1].modPwm = true;
    // G45: strict Save as selftest; the PW knob follows osc 1 PW on a load (obxaLoadMemory)
    presets.setStrictSaveTest(true);
    presets.setSaveDerived({"a_oscPWPanel", "b_oscPWPanel"});
    bjLog("processor ctor: end");
}

void ObxaProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    bjLog("prepareToPlay");
    allNotesOff(-1, true);
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    for (auto& layer : layers_)
    {
        for (auto& v : layer.voices)
        {
            v.voice.setSampleRate(sampleRate_);
        }
        layer.global.setSampleRate(sampleRate_);
    }
    const size_t n = (size_t) std::max(1, samplesPerBlock);
    gateBuf_.assign(n, 0.0f);
    trigBuf_.assign(n, 0.0f);
    pitchBuf_.assign(n, 0.5f);
    monoBuf_.assign(n, 0.0f);
    mixL_.assign(n, 0.0f);
    mixR_.assign(n, 0.0f);
}

ObxaVoice::Params ObxaProcessor::readParams(int layer) const
{
    ObxaVoice::Params p;
    auto get = [this, layer](const char* id) { return rawLayer(layer, id); };
    p.glide = get("glide");
    p.unison = get("unison") > 0.5f;
    p.osc2Detune = get("osc2Detune");
    p.lfoFreq = get("lfoFreq");
    p.lfoSine = get("lfoSine") > 0.5f;
    p.lfoSquare = get("lfoSquare") > 0.5f;
    p.lfoSH = get("lfoSH") > 0.5f;
    p.fmDepth = get("fmDepth");
    p.fmOsc1 = get("fmOsc1") > 0.5f;
    p.fmOsc2 = get("fmOsc2") > 0.5f;
    p.fmFilt = get("fmFilt") > 0.5f;
    p.pwmDepth = get("pwmDepth");
    p.pwmOsc1 = get("pwmOsc1") > 0.5f;
    p.pwmOsc2 = get("pwmOsc2") > 0.5f;
    p.osc1Transpose = (int) get("osc1Transpose");
    p.osc1PW = get("osc1PW");
    p.osc2PW = get("osc2PW");
    p.oscPWPanel = get("oscPWPanel");
    p.osc2Tune = (int) get("osc2Tune");
    p.osc1Saw = get("osc1Saw") > 0.5f;
    p.osc1Pulse = get("osc1Pulse") > 0.5f;
    p.osc1Tri = get("osc1Tri") > 0.5f;
    p.osc1Env = get("osc1Env") > 0.5f;
    p.sync = get("sync") > 0.5f;
    p.osc2Saw = get("osc2Saw") > 0.5f;
    p.osc2Pulse = get("osc2Pulse") > 0.5f;
    p.osc2Tri = get("osc2Tri") > 0.5f;
    p.filter12_24 = get("filter12_24") > 0.5f;
    p.cutoff = get("cutoff");
    p.resonance = get("resonance");
    p.modLevel = get("modLevel");
    p.mixOsc1 = get("mixOsc1") > 0.5f;
    p.vcfKbd = get("vcfKbd") > 0.5f;
    p.mixOsc2Half = get("mixOsc2Half") > 0.5f;
    p.mixOsc2Full = get("mixOsc2Full") > 0.5f;
    p.mixNoise = get("mixNoise") > 0.5f;
    p.vcfAttack = get("vcfAttack");
    p.vcfDecay = get("vcfDecay");
    p.vcfSustain = get("vcfSustain");
    p.vcfRelease = get("vcfRelease");
    p.vcaAttack = get("vcaAttack");
    p.vcaDecay = get("vcaDecay");
    p.vcaSustain = get("vcaSustain");
    p.vcaRelease = get("vcaRelease");
    p.masterVolume = get("masterVolume");
    p.reset = get("reset") > 0.5f;
    p.tremolo = get("tremolo") > 0.5f;
    p.balance = get("balance");
    p.masterTuning = get("masterTuning");
    p.modLfoRate = rawParam("modLfoRate");
    p.modLfoDepth = rawParam("modLfoDepth");
    p.multiLfo = rawParam("multiLfo") > 0.5f;
    const auto& L = layers_[(size_t) layer];
    p.modOsc1 = L.modOsc1;
    p.modOsc2 = L.modOsc2;
    p.modPwm = L.modPwm;
    p.modWheel = L.modWheel;
    return p;
}

void ObxaProcessor::applyGuiMode(int m, int split)
{
    splitPoint_ = juce::jlimit(0, 127, split);
    (void) m;
}

// ---------------------------------------------------------------- voices

void ObxaProcessor::voiceNoteOn(int layer, int note, float velocity)
{
    note = juce::jlimit(0, 127, note);
    auto& L = layers_[(size_t) layer];
    L.modTriggerPending = true;
    const int limit = voiceLimit(layer);
    std::vector<Voice*> targets;
    if (rawLayer(layer, "unison") > 0.5f)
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
    const float transpose = rawParam("transposeUp") > 0.5f ? 12.0f : rawParam("transposeDown") > 0.5f ? -12.0f : 0.0f;
    const float targetPitch = 0.5f + ((float) note + bend + transpose - 69.0f) / 120.0f;
    const float glide = rawLayer(layer, "glide");
    const double glideSeconds = (double) glide * glide * 5.0;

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
        if (!hadLastKey)
        {
            target->currentPitch = targetPitch;
        }
    }
}

void ObxaProcessor::voiceNoteOff(int layer, int note)
{
    for (auto& v : layers_[(size_t) layer].voices)
    {
        if (v.active && v.gate && v.note == note)
        {
            v.gate = false; // pitch kept through release
        }
    }
}

int ObxaProcessor::rateSamples() const
{
    return bristolarp::rateSamples(arpRate_, sampleRate_);
}

void ObxaProcessor::stopStep()
{
    if (currentStepNote_ >= 0)
    {
        voiceNoteOff(0, currentStepNote_);
    }
    currentStepNote_ = -1;
}

void ObxaProcessor::stepArpSeq()
{
    auto& L = layers_[0];
    std::vector<int> seq;
    if (seqOn_)
    {
        if (L.held.empty() || seqOffsets_.empty())
        {
            return;
        }
        const int base = L.held[0].input;
        std::vector<int> offs = seqOffsets_;
        if (arpDir_ == 0)
        {
            std::reverse(offs.begin(), offs.end());
        }
        else if (arpDir_ == 1 && offs.size() > 2)
        {
            std::vector<int> ping = offs;
            for (int i = (int) offs.size() - 2; i >= 1; --i)
            {
                ping.push_back(offs[(size_t) i]);
            }
            offs = ping;
        }
        const int span = std::max(1, std::min(3, arpRange_ + 1));
        for (int oct = 0; oct < span; ++oct)
        {
            for (int o : offs)
            {
                const int n = base + o + oct * 12;
                if (n >= 0 && n <= 127)
                {
                    seq.push_back(n);
                }
            }
        }
    }
    else
    {
        std::vector<int> notes;
        for (auto& h : L.held)
        {
            if (!h.released)
            {
                notes.push_back(h.input);
            }
        }
        seq = bristolarp::buildSequence(notes, arpDir_, arpRange_);
    }
    if (seq.empty())
    {
        return;
    }
    if (stepIndex_ >= (int) seq.size())
    {
        stepIndex_ = 0;
    }
    const int note = seq[(size_t) stepIndex_];
    stepIndex_ = (stepIndex_ + 1) % (int) seq.size();

    if (currentStepNote_ >= 0 && currentStepNote_ != note && !arpTrigger_)
    {
        bool retuned = false;
        for (auto& v : L.voices)
        {
            if (v.active && v.gate && v.note == currentStepNote_)
            {
                v.note = note;
                retuned = true;
            }
        }
        if (!retuned)
        {
            voiceNoteOn(0, note, stepVelocity_);
        }
    }
    else
    {
        if (currentStepNote_ >= 0 && currentStepNote_ != note)
        {
            voiceNoteOff(0, currentStepNote_);
        }
        voiceNoteOn(0, note, stepVelocity_);
    }
    currentStepNote_ = note;
    countdown_ = rateSamples();
}

void ObxaProcessor::layerNoteOn(int layer, int note, float velocity)
{
    note = juce::jlimit(0, 127, note);
    auto& L = layers_[(size_t) layer];
    if (layer == 0 && (chordLearn_ || seqLearn_))
    {
        if (learnBuf_.empty())
        {
            learnFirst_ = note;
        }
        const int cap = chordLearn_ ? 8 : 256;
        if ((int) learnBuf_.size() < cap)
        {
            learnBuf_.push_back(note - learnFirst_);
        }
        if (chordLearn_)
        {
            chordOffsets_ = learnBuf_;
        }
        if (seqLearn_)
        {
            seqOffsets_ = learnBuf_;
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

    if (layer == 0 && (arpOn_ || seqOn_))
    {
        stepVelocity_ = velocity;
        if (currentStepNote_ == -1)
        {
            stepIndex_ = 0;
            countdown_ = 1024;
            currentStepNote_ = -2; // armed
        }
    }
    else if (layer == 0 && chordOn_ && !chordOffsets_.empty())
    {
        for (int o : chordOffsets_)
        {
            voiceNoteOn(layer, note + o, velocity);
        }
    }
    else
    {
        voiceNoteOn(layer, note, velocity);
    }
}

void ObxaProcessor::layerNoteOff(int layer, int note)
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
    if (layer == 0 && (arpOn_ || seqOn_))
    {
        if (L.held.empty())
        {
            stopStep();
        }
    }
    else if (layer == 0 && chordOn_ && !chordOffsets_.empty())
    {
        for (int o : chordOffsets_)
        {
            voiceNoteOff(layer, note + o);
        }
    }
    else
    {
        voiceNoteOff(layer, note);
    }
}

void ObxaProcessor::releaseHeldNotes(int layer)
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
        if (layer == 0 && (arpOn_ || seqOn_))
        {
            if (L.held.empty())
            {
                stopStep();
            }
        }
        else if (layer == 0 && chordOn_ && !chordOffsets_.empty())
        {
            for (int o : chordOffsets_)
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

void ObxaProcessor::allNotesOff(int layer, bool soundOff)
{
    for (int l = 0; l < 2; ++l)
    {
        if (layer >= 0 && l != layer)
        {
            continue;
        }
        auto& L = layers_[(size_t) l];
        L.held.clear();
        if (l == 0)
        {
            currentStepNote_ = -1;
        }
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

void ObxaProcessor::inputNoteOn(int note, float velocity, int channel)
{
    if (channel != baseChannel_)
    {
        return;
    }
    const int m = mode();
    if (m == 0) // Poly: A 10 voices, B lowkey 127
    {
        layerNoteOn(0, note, velocity);
        if (note >= 127)
        {
            layerNoteOn(1, note, velocity);
        }
    }
    else if (m == 1) // Split
    {
        if (note <= splitPoint_)
        {
            layerNoteOn(0, note, velocity);
        }
        else
        {
            layerNoteOn(1, note, velocity);
        }
    }
    else // Layer
    {
        layerNoteOn(0, note, velocity);
        layerNoteOn(1, note, velocity);
    }
}

void ObxaProcessor::inputNoteOff(int note, int channel)
{
    if (channel != baseChannel_)
    {
        return;
    }
    // Release from both layers regardless of current mode/split
    // so a mode change cannot stick a note.
    layerNoteOff(0, note);
    layerNoteOff(1, note);
}

// ---------------------------------------------------------------- dispatch

namespace {
void setFloat(juce::AudioProcessorValueTreeState& apvts, const char* id, float v)
{
    if (auto* p = apvts.getParameter(id))
    {
        p->setValueNotifyingHost(p->convertTo0to1(juce::jlimit(0.0f, 1.0f, v)));
    }
}
void setBool(juce::AudioProcessorValueTreeState& apvts, const char* id, bool v)
{
    if (auto* p = apvts.getParameter(id))
    {
        p->setValueNotifyingHost(v ? 1.0f : 0.0f);
    }
}
void setInt(juce::AudioProcessorValueTreeState& apvts, const char* id, int v)
{
    if (auto* p = apvts.getParameter(id))
    {
        p->setValueNotifyingHost(p->convertTo0to1((float) v));
    }
}
} // namespace

// Mods-panel and mode state lives in the GUI param array; the
// dispatch messages only carry derived enables, so read the
// buttons back from Brighton memory whenever one fires.
void ObxaProcessor::pollModsAndMode()
{
    const float lower = bjMemParam(126);
    if (lower < 0.0f)
    {
        return; // GUI not created yet
    }
    setFloat(apvts, "modLfoRate", bjMemParam(125));
    setBool(apvts, "modLower", lower != 0.0f);
    setBool(apvts, "modUpper", bjMemParam(127) != 0.0f);
    setFloat(apvts, "modLfoDepth", bjMemParam(128));
    setBool(apvts, "modOsc1Btn", bjMemParam(131) != 0.0f);
    setBool(apvts, "modOsc2Btn", bjMemParam(132) != 0.0f);
    setBool(apvts, "modPwmBtn", bjMemParam(133) != 0.0f);
    setBool(apvts, "modNarrow", bjMemParam(134) != 0.0f);
    setBool(apvts, "multiLfo", bjMemParam(137) != 0.0f);
    const int m = bjMemParam(45) != 0.0f ? 0 : bjMemParam(46) != 0.0f ? 1 : bjMemParam(47) != 0.0f ? 2 : mode();
    if (m != mode())
    {
        setInt(apvts, "mode", m);
        allNotesOff(-1, false);
    }
}

void ObxaProcessor::handleBrightonMsg(int controller, int oper, int value, int chan)
{
    if (syncingToGui)
    {
        return;
    }
    const float v = juce::jlimit(0.0f, 1.0f, (float) value / 16383.0f);
    const int layer = chan == BJ_SID_B ? 1 : 0;
    const juce::String prefix = layer == 0 ? "a_" : "b_";
    auto setL = [this, &prefix](const char* base, float x) { setFloat(apvts, (prefix + base).toRawUTF8(), x); };
    auto setLB = [this, &prefix](const char* base, bool x) { setBool(apvts, (prefix + base).toRawUTF8(), x); };
    auto setLI = [this, &prefix](const char* base, int x) { setInt(apvts, (prefix + base).toRawUTF8(), x); };

    // 127: Bristol system messages (oper carries the command).
    if (controller == 127)
    {
        // Bristol system format: (127, 0, COMMAND|arg).
        const int cmd = value & 0xff00;
        const int arg = value & 0x7f;
        if (cmd == 0x700) // MIDICHANNEL (both layers)
        {
            baseChannel_ = arg;
        }
        else if (cmd == 0xa00 && layer == 0) // HIGHKEY (split point)
        {
            if (arg < 127)
            {
                splitPoint_ = arg;
                setInt(apvts, "splitPoint", arg);
            }
            pollModsAndMode();
        }
        else if (cmd == 0x900) // LOWKEY
        {
            pollModsAndMode();
        }
        else if (cmd == 0xb00) // TRANSPOSE (+24 based)
        {
            setBool(apvts, "transposeDown", arg == 12);
            setBool(apvts, "transposeUp", arg == 36);
        }
        return;
    }
    if (controller == 0xd00 || controller == 0xe00)
    {
        // Panel keyboard: (KEYON/KEYOFF, 0, note) on midichannel.
        std::lock_guard<std::mutex> lock(guiMutex_);
        guiNotes_.push_back({value, controller == 0xd00, baseChannel_});
        return;
    }
    if (controller == 0xf00)
    {
        // Panel bend slider: (EVENT_PITCH, 0, sendvalue);
        // chan = base is Lower (layer B), base+1 Upper (A).
        const float wheel = ((float) value - 8192.0f) / 8192.0f;
        if (chan == baseChannel_ + 1)
        {
            layers_[0].pitchWheel = wheel;
        }
        else
        {
            layers_[1].pitchWheel = wheel;
        }
        return;
    }
    if (controller == 0x1001) // mod slider CC1 (both channels sent)
    {
        // bristolMidiControl(fd, chan, 0, 1, value): oper is
        // the CC number, value is 0..127.
        const float w = juce::jlimit(0.0f, 1.0f, (float) value / 127.0f);
        layers_[0].modWheel = w;
        layers_[1].modWheel = w;
        return;
    }
    if (controller == 64) // arpeggiator/sequencer/chord (layer A)
    {
        switch (oper)
        {
            case 0: // ARPEG_ENABLE
                arpOn_ = value != 0;
                if (!arpOn_ && !seqOn_)
                {
                    stopStep();
                }
                break;
            case 1: // ARPEG_DIR
                arpDir_ = juce::jlimit(0, 2, value);
                setInt(apvts, "arpDir", arpDir_);
                break;
            case 2: // ARPEG_RANGE
                arpRange_ = juce::jlimit(0, 2, value);
                setInt(apvts, "arpRange", arpRange_);
                break;
            case 3: // ARPEG_RATE (seq rate knob)
                arpRate_ = v;
                setFloat(apvts, "seqRate", v);
                break;
            case 5:
                arpTrigger_ = value != 0;
                break;
            case 16:
                chordOn_ = value != 0;
                break; // CHORD_ENABLE
            case 17:   // CHORD_RESEQ
                if (value != 0)
                {
                    chordLearn_ = true;
                    learnBuf_.clear();
                    chordOffsets_.clear();
                    fillChordActive_ = true;
                }
                else
                {
                    chordLearn_ = false;
                    if (fillChordActive_)
                    {
                        fillChordActive_ = false;
                        bjSeqSetPattern(seqOffsets_.data(), (int) seqOffsets_.size(), chordOffsets_.data(),
                                        (int) chordOffsets_.size());
                    }
                }
                break;
            case 18: // CHORD_KEY (fillSequencer GUI offsets)
                if (fillChordActive_)
                {
                    chordOffsets_.push_back(value);
                }
                break;
            case 32: // SEQ_ENABLE
                seqOn_ = value != 0;
                if (!seqOn_ && !arpOn_)
                {
                    stopStep();
                }
                break;
            case 33: // SEQ_DIR
                arpDir_ = juce::jlimit(0, 2, value);
                setInt(apvts, "arpDir", arpDir_);
                break;
            case 34: // SEQ_RANGE
                arpRange_ = juce::jlimit(0, 2, value);
                setInt(apvts, "arpRange", arpRange_);
                break;
            case 35: // SEQ_RATE
                arpRate_ = v;
                setFloat(apvts, "seqRate", v);
                break;
            case 37:
                arpTrigger_ = value != 0;
                break;
            case 38: // SEQ_RESEQ
                if (value != 0)
                {
                    seqLearn_ = true;
                    learnBuf_.clear();
                    seqOffsets_.clear();
                    fillSeqActive_ = true;
                    fillSeqFirst_ = 0;
                }
                else
                {
                    seqLearn_ = false;
                    if (fillSeqActive_)
                    {
                        fillSeqActive_ = false;
                        bjSeqSetPattern(seqOffsets_.data(), (int) seqOffsets_.size(), chordOffsets_.data(),
                                        (int) chordOffsets_.size());
                    }
                }
                break;
            case 39: // SEQ_KEY (fillSequencer GUI sequence values)
                if (fillSeqActive_)
                {
                    if (seqOffsets_.empty())
                    {
                        fillSeqFirst_ = value;
                    }
                    seqOffsets_.push_back(value - fillSeqFirst_);
                }
                break;
            default:
                break;
        }
        return;
    }
    if (controller == 8) // mod LFO (both layers)
    {
        if (oper == 0)
        {
            setFloat(apvts, "modLfoRate", v);
            pollModsAndMode();
        }
        else if (oper == 1)
        {
            setBool(apvts, "multiLfo", value != 0);
        }
        return;
    }
    if (controller == 126)
    {
        switch (oper)
        {
            case 0:
                setL("glide", v);
                break;
            case 1:
                setLB("unison", value != 0);
                break;
            case 2:
                setL("masterTuning", v);
                break;
            case 4:
                setL("fmDepth", v);
                break;
            case 5:
                setLB("fmOsc1", value != 0);
                break;
            case 6:
                setLB("fmOsc2", value != 0);
                break;
            case 7:
                setLB("fmFilt", value != 0);
                break;
            case 8:
                setL("pwmDepth", v);
                break;
            case 9:
                setLB("pwmOsc1", value != 0);
                break;
            case 10:
                setLB("pwmOsc2", value != 0);
                break;
            case 12:
                setLB("mixOsc1", value != 0);
                break;
            case 14:
                setLB("mixOsc2Half", value != 0);
                break;
            case 15:
                setLB("mixOsc2Full", value != 0);
                break;
            case 17:
                setLB("mixNoise", value != 0);
                break;
            case 18:
                setLB("tremolo", value != 0);
                break;
            case 19:
                setLB("lfoSine", value != 0);
                break;
            case 20:
                setLB("lfoSquare", value != 0);
                break;
            case 21:
                setLB("lfoSH", value != 0);
                break;
            case 22:
                setBool(apvts, "multiLfo", value != 0);
                pollModsAndMode();
                break;
            case 23:
                setLB("osc1Env", value != 0);
                break;
            case 25:
                layers_[(size_t) layer].modOsc1 = value != 0;
                pollModsAndMode();
                break;
            case 26:
                setFloat(apvts, "modLfoDepth", v);
                pollModsAndMode();
                break;
            case 27:
                layers_[(size_t) layer].modOsc2 = value != 0;
                pollModsAndMode();
                break;
            case 28:
                setL("balance", v);
                break;
            case 29:
                layers_[(size_t) layer].modPwm = value != 0;
                pollModsAndMode();
                break;
            case 30:
                pollModsAndMode();
                break; // voicecount
            default:
                break;
        }
        return;
    }
    if (controller == 41) // reset button
    {
        setLB("reset", value != 0);
        return;
    }
    if (controller == 0) // DCO1
    {
        switch (oper)
        {
            case 0:
                setL("osc1PW", v);
                setL("oscPWPanel", v);
                break;
            case 1:
                setLI("osc1Transpose", juce::jlimit(0, 5, value));
                break;
            case 4:
                setLB("osc1Saw", value != 0);
                break;
            case 5:
                setLB("osc1Tri", value != 0);
                break;
            case 6:
                setLB("osc1Pulse", value != 0);
                break;
            default:
                break;
        }
        return;
    }
    if (controller == 1) // DCO2
    {
        switch (oper)
        {
            case 0:
                setL("osc2PW", v);
                break;
            case 4:
                setLB("osc2Saw", value != 0);
                break;
            case 5:
                setLB("osc2Tri", value != 0);
                break;
            case 6:
                setLB("osc2Pulse", value != 0);
                break;
            case 7:
                setLB("sync", value != 0);
                break;
            case 9:
                setLI("osc2Tune", juce::jlimit(0, 47, value));
                break;
            case 10:
                setL("osc2Detune", v);
                break;
            default:
                break;
        }
        return;
    }
    if (controller == 2 && oper == 0) // main LFO rate
    {
        setL("lfoFreq", v);
        return;
    }
    if (controller == 3 || controller == 5) // env / amp env
    {
        const bool vcf = controller == 3;
        const char* names[4] = {vcf ? "vcfAttack" : "vcaAttack", vcf ? "vcfDecay" : "vcaDecay",
                                vcf ? "vcfSustain" : "vcaSustain", vcf ? "vcfRelease" : "vcaRelease"};
        if (oper >= 0 && oper <= 3)
        {
            // obxaDecay never sends the Reset button itself:
            // Reset on sends both releases raw 20, Reset off
            // restores the knob values. Infer the button.
            if (oper == 3 && value == 20)
            {
                setLB("reset", true);
                // Brisbane P4.7: with Reset on obxaDecay sends no release knob at all (its dreset is shared by
                // both layers), so the host kept an older value; take the knob from the layer's memory.
                const float r = bjMemParam((layer == 0 ? 0 : 80) + (vcf ? 35 : 39));
                if (r >= 0.0f)
                {
                    setL(names[3], r);
                }
                return;
            }
            if (oper == 3)
            {
                setLB("reset", false);
            }
            setL(names[oper], v);
        }
        else if (!vcf && oper == 4)
        {
            setL("masterVolume", v);
        }
        return;
    }
    if (controller == 4) // filter
    {
        switch (oper)
        {
            case 0:
                setL("cutoff", v);
                break;
            case 1:
                setL("resonance", v);
                break;
            case 2:
                setL("modLevel", v);
                break;
            case 3:
                setLB("vcfKbd", value != 0);
                break;
            case 7:
                setLB("filter12_24", value > 0);
                break;
            default:
                break;
        }
        return;
    }
}

// ---------------------------------------------------------------- render

void ObxaProcessor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
{
    if (num <= 0)
    {
        return;
    }
    const float transpose = rawParam("transposeUp") > 0.5f ? 12.0f : rawParam("transposeDown") > 0.5f ? -12.0f : 0.0f;
    for (int layer = 0; layer < 2; ++layer)
    {
        auto& L = layers_[(size_t) layer];
        const auto params = readParams(layer);
        const float bend = L.pitchWheel * 2.0f;
        const int limit = voiceLimit(layer);
        bool anyActive = false;
        for (int i = 0; i < limit; ++i)
        {
            if (L.voices[(size_t) i].active)
            {
                anyActive = true;
            }
        }
        if (!anyActive && !L.modTriggerPending)
        {
            continue;
        }
        L.global.update(params);
        L.global.render(num, L.modTriggerPending);
        L.modTriggerPending = false;
        for (int i = 0; i < limit; ++i)
        {
            auto& v = L.voices[(size_t) i];
            if (!v.active)
            {
                continue;
            }
            // Master tuning gtune (obxController oper 2):
            // 1 + (2^(1/12) - 1) * (value*2 - 1), +-1 semitone.
            const double gtune = 1.0 + (std::pow(2.0, 1.0 / 12.0) - 1.0) * ((double) params.masterTuning * 2.0 - 1.0);
            const float gtuneSemis = (float) (12.0 * std::log2(gtune));
            const float targetPitch = 0.5f + ((float) v.note + bend + transpose + gtuneSemis - 69.0f) / 120.0f;
            for (int s = 0; s < num; ++s)
            {
                if (v.glideStep > 0.0f && std::abs(targetPitch - v.currentPitch) > v.glideStep)
                {
                    v.currentPitch += (targetPitch > v.currentPitch ? v.glideStep : -v.glideStep);
                }
                else
                {
                    v.currentPitch = targetPitch;
                }
                pitchBuf_[(size_t) s] = v.currentPitch;
                gateBuf_[(size_t) s] = v.gate ? 1.0f : 0.0f;
                trigBuf_[(size_t) s] = (s == 0 && v.triggerPending) ? 1.0f : 0.0f;
            }
            v.triggerPending = false;
            auto voiceParams = params;
            voiceParams.velocity = v.velocity;
            v.voice.update(voiceParams);
            v.voice.render(gateBuf_.data(), trigBuf_.data(), pitchBuf_.data(), L.global.lfo(), L.global.noise(),
                           L.global.modSine(), num, monoBuf_.data());
            const bool stillActive = !v.voice.envelopeDone();
            const float pan = juce::jlimit(0.0f, 1.0f, params.balance);
            const float gainL = (1.0f - pan) * 2.0f;
            const float gainR = pan * 2.0f;
            for (int s = 0; s < num; ++s)
            {
                mixL_[(size_t) s] += monoBuf_[(size_t) s] * gainL;
                mixR_[(size_t) s] += monoBuf_[(size_t) s] * gainR;
            }
            if (!stillActive && !v.gate)
            {
                v.active = false;
                v.note = -1;
            }
        }
    }
    float* outL = buffer.getWritePointer(0) + start;
    float* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) + start : nullptr;
    for (int s = 0; s < num; ++s)
    {
        outL[s] += mixL_[(size_t) s];
        if (outR != nullptr)
        {
            outR[s] += mixR_[(size_t) s];
        }
        mixL_[(size_t) s] = 0.0f;
        mixR_[(size_t) s] = 0.0f;
    }
}

void ObxaProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const int numSamples = buffer.getNumSamples();
    uiKeys.merge(midi, numSamples); // P4.7: notes from the on-screen keyboard
    if (numSamples > (int) gateBuf_.size())
    {
        prepareToPlay(sampleRate_, numSamples);
    }

    // Host state -> runtime mirrors (automation-safe).
    arpDir_ = (int) rawParam("arpDir");
    arpRange_ = (int) rawParam("arpRange");
    arpRate_ = rawParam("seqRate");
    splitPoint_ = (int) rawParam("splitPoint");

    if (panic_.exchange(false))
    {
        allNotesOff(-1, true);
    }

    std::vector<GuiNote> gui;
    {
        std::lock_guard<std::mutex> lock(guiMutex_);
        gui.swap(guiNotes_);
    }
    for (auto& g : gui)
    {
        if (g.on)
        {
            inputNoteOn(g.note, 0.9f, g.chan);
        }
        else
        {
            inputNoteOff(g.note, g.chan);
        }
    }

    int rendered = 0;
    for (const auto metadata : midi)
    {
        const int pos = juce::jlimit(0, numSamples, metadata.samplePosition);
        if (pos > rendered)
        {
            renderSegment(buffer, rendered, pos - rendered);
            rendered = pos;
        }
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
        else if (msg.isPitchWheel() && channel == baseChannel_)
        {
            const float w = (float) (msg.getPitchWheelValue() - 8192) / 8192.0f;
            layers_[0].pitchWheel = w;
            layers_[1].pitchWheel = w;
        }
        else if (msg.isController() && channel == baseChannel_)
        {
            const int cc = msg.getControllerNumber();
            const int val = msg.getControllerValue();
            if (cc == 1)
            {
                layers_[0].modWheel = (float) val / 127.0f;
                layers_[1].modWheel = (float) val / 127.0f;
            }
            else if (cc == 64)
            {
                for (int l = 0; l < 2; ++l)
                {
                    const bool was = layers_[(size_t) l].sustainPedal;
                    layers_[(size_t) l].sustainPedal = val >= 64;
                    if (was && val < 64)
                    {
                        releaseHeldNotes(l);
                    }
                }
            }
            else if (cc == 120)
            {
                allNotesOff(-1, true);
            }
            else if (cc == 123)
            {
                allNotesOff(-1, false);
            }
        }
    }
    if (rendered < numSamples)
    {
        renderSegment(buffer, rendered, numSamples - rendered);
    }

    if ((arpOn_ || seqOn_) && !layers_[0].held.empty())
    {
        countdown_ -= numSamples;
        if (countdown_ <= 0)
        {
            stepArpSeq();
        }
    }
}

juce::AudioProcessorEditor* ObxaProcessor::createEditor()
{
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<ObxaEditor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
}

// ---------------------------------------------------------------- state

void ObxaProcessor::getStateInformation(juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    std::vector<float> slots((size_t) BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE);
    std::vector<unsigned char> occupied(BJ_MEMORY_SLOTS);
    bjMemoryExport(slots.data(), occupied.data());
    juce::MemoryBlock slotBlock(slots.data(), slots.size() * sizeof(float));
    juce::MemoryBlock occBlock(occupied.data(), occupied.size());
    state.setProperty("bjMemorySlots", slotBlock.toBase64Encoding(), nullptr);
    state.setProperty("bjMemoryOccupied", occBlock.toBase64Encoding(), nullptr);
    std::vector<float> seqBuf(64 * 271);
    const int seqCount = bjSeqExport(seqBuf.data());
    juce::MemoryBlock seqBlock(seqBuf.data(), (size_t) seqCount * 271 * sizeof(float));
    state.setProperty("bjSeqStore", seqBlock.toBase64Encoding(), nullptr);
    state.setProperty("bjSeqCount", seqCount, nullptr);
    juce::String arp;
    arp << baseChannel_ << "," << (arpOn_ ? 1 : 0) << "," << (seqOn_ ? 1 : 0) << "," << (chordOn_ ? 1 : 0) << ","
        << (arpTrigger_ ? 1 : 0) << ";";
    for (size_t i = 0; i < seqOffsets_.size(); ++i)
    {
        arp << seqOffsets_[i] << (i + 1 < seqOffsets_.size() ? "," : ";");
    }
    if (seqOffsets_.empty())
    {
        arp << ";";
    }
    for (size_t i = 0; i < chordOffsets_.size(); ++i)
    {
        arp << chordOffsets_[i] << (i + 1 < chordOffsets_.size() ? "," : "");
    }
    state.setProperty("bjArpState", arp, nullptr);
    if (auto xml = state.createXml())
    {
        copyXmlToBinary(*xml, dest);
    }
}

void ObxaProcessor::setStateInformation(const void* data, int size)
{
    if (auto xml = getXmlFromBinary(data, size))
    {
        auto tree = juce::ValueTree::fromXml(*xml);
        if (tree.hasType(apvts.state.getType()))
        {
            const auto slotStr = tree.getProperty("bjMemorySlots").toString();
            const auto occStr = tree.getProperty("bjMemoryOccupied").toString();
            if (slotStr.isNotEmpty() && occStr.isNotEmpty())
            {
                juce::MemoryBlock slotBlock, occBlock;
                slotBlock.fromBase64Encoding(slotStr);
                occBlock.fromBase64Encoding(occStr);
                if (slotBlock.getSize() == (size_t) BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE * sizeof(float) &&
                    occBlock.getSize() == (size_t) BJ_MEMORY_SLOTS)
                {
                    bjMemoryImport((const float*) slotBlock.getData(), (const unsigned char*) occBlock.getData());
                }
            }
            const auto seqStr = tree.getProperty("bjSeqStore").toString();
            const int seqCount = (int) tree.getProperty("bjSeqCount", 0);
            if (seqStr.isNotEmpty() && seqCount > 0)
            {
                juce::MemoryBlock seqBlock;
                seqBlock.fromBase64Encoding(seqStr);
                if (seqBlock.getSize() == (size_t) seqCount * 271 * sizeof(float))
                {
                    bjSeqImport((const float*) seqBlock.getData(), seqCount);
                }
            }
            const auto arpStr = tree.getProperty("bjArpState").toString();
            if (arpStr.isNotEmpty())
            {
                auto parts = juce::StringArray::fromTokens(arpStr, ";", "");
                if (parts.size() >= 3)
                {
                    auto head = juce::StringArray::fromTokens(parts[0], ",", "");
                    if (head.size() >= 5)
                    {
                        baseChannel_ = head[0].getIntValue();
                        arpOn_ = head[1].getIntValue() != 0;
                        seqOn_ = head[2].getIntValue() != 0;
                        chordOn_ = head[3].getIntValue() != 0;
                        arpTrigger_ = head[4].getIntValue() != 0;
                    }
                    auto parse = [](const juce::String& s) {
                        std::vector<int> out;
                        if (s.isNotEmpty())
                        {
                            for (auto& t : juce::StringArray::fromTokens(s, ",", ""))
                            {
                                out.push_back(t.getIntValue());
                            }
                        }
                        return out;
                    };
                    seqOffsets_ = parse(parts[1]);
                    chordOffsets_ = parse(parts[2]);
                }
            }
            apvts.replaceState(tree);
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ObxaProcessor();
}
