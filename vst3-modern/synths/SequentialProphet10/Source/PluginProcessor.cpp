/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BjEditorHost.h" // P4.7 (S-V19): Classic | Simple views
#include "BjLog.h"
#include "BristolArpeggiator.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
// Layer parameter table: devices 0..47 of brightonProphet10.c
// locations, in memory order. Defaults are the startup manuals:
// upper = prophet11.mem, lower = prophet12.mem (pro10Configure).
struct LayerParam
{
    const char* id;
    const char* name;
    int kind; // 0 float, 1 bool, 2 int 0..5
    float defUpper;
    float defLower;
};
const LayerParam kLayerParams[] = {
    {"polyModFilt", "PolyMod Filter Env", 0, 0.993829f, 0.976249f},
    {"polyModOscB", "PolyMod Osc B", 0, 0.976249f, 0.0f},
    {"pmFreqA", "PolyMod Freq A", 1, 0.0f, 0.0f},
    {"pmPwA", "PolyMod PW A", 1, 1.0f, 1.0f},
    {"pmFilter", "PolyMod Filter", 1, 1.0f, 1.0f},
    {"lfoFreq", "LFO Frequency", 0, 0.178381f, 0.637347f},
    {"lfoRamp", "LFO Ramp", 1, 0.0f, 0.0f},
    {"lfoTri", "LFO Triangle", 1, 1.0f, 1.0f},
    {"lfoSquare", "LFO Square", 1, 0.0f, 0.0f},
    {"wheelMix", "Wheel Mix (Noise/LFO)", 0, 0.010928f, 0.0f},
    {"wmFreqA", "WheelMod Freq A", 1, 0.0f, 0.0f},
    {"wmFreqB", "WheelMod Freq B", 1, 0.0f, 0.0f},
    {"wmPwA", "WheelMod PW A", 1, 1.0f, 1.0f},
    {"wmPwB", "WheelMod PW B", 1, 0.0f, 0.0f},
    {"wmFilter", "WheelMod Filter", 1, 1.0f, 1.0f},
    {"oscATranspose", "Osc A Transpose", 2, 1.0f, 4.0f},
    {"oscARamp", "Osc A Sawtooth", 1, 0.0f, 1.0f},
    {"oscAPulse", "Osc A Pulse", 1, 1.0f, 1.0f},
    {"oscAPW", "Osc A Pulse Width", 0, 0.911301f, 0.973769f},
    {"oscASync", "Osc A Sync", 1, 0.0f, 0.0f},
    {"oscBTranspose", "Osc B Transpose", 2, 2.0f, 3.0f},
    {"oscBTune", "Osc B Tuning", 0, 0.485482f, 0.494197f},
    {"oscBRamp", "Osc B Sawtooth", 1, 1.0f, 1.0f},
    {"oscBTri", "Osc B Triangle", 1, 0.0f, 0.0f},
    {"oscBPulse", "Osc B Pulse", 1, 1.0f, 1.0f},
    {"oscBPW", "Osc B Pulse Width", 0, 0.123459f, 0.611802f},
    {"oscBLfo", "Osc B LFO", 1, 0.0f, 0.0f},
    {"oscBKbd", "Osc B Keyboard", 1, 1.0f, 1.0f},
    {"glide", "Glide", 0, 0.0f, 0.006104f},
    {"unison", "Unison", 1, 0.0f, 0.0f},
    {"mixA", "Mixer Osc A", 0, 0.730622f, 1.0f},
    {"mixB", "Mixer Osc B", 0, 0.957056f, 1.0f},
    {"mixNoise", "Mixer Noise", 0, 0.0f, 0.0f},
    {"cutoff", "VCF Cutoff", 0, 0.0f, 0.063525f},
    {"resonance", "VCF Resonance", 0, 0.850394f, 0.745940f},
    {"vcfEnv", "VCF Envelope Amt", 0, 0.272809f, 0.372266f},
    {"vcfKbd", "VCF Keyboard", 1, 1.0f, 1.0f},
    {"vcfAttack", "VCF Attack", 0, 0.071429f, 0.0f},
    {"vcfDecay", "VCF Decay", 0, 0.149768f, 0.796401f},
    {"vcfSustain", "VCF Sustain", 0, 0.0f, 0.161272f},
    {"vcfRelease", "VCF Release", 0, 0.101468f, 0.102187f},
    {"vcaAttack", "VCA Attack", 0, 0.0f, 0.0f},
    {"vcaDecay", "VCA Decay", 0, 0.708661f, 0.584333f},
    {"vcaSustain", "VCA Sustain", 0, 0.840009f, 0.292277f},
    {"vcaRelease", "VCA Release", 0, 0.093152f, 0.035524f},
    {"layerTuning", "Layer Tuning", 0, 0.5f, 0.5f},
    {"layerVolume", "Layer Volume", 0, 0.992248f, 0.891771f},
    {"layerPanning", "Layer Panning", 0, 0.5f, 0.538396f},
};
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout Prophet10Processor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    for (int layer = 0; layer < 2; ++layer)
    {
        const char* prefix = layer == 0 ? "u_" : "l_";
        const char* layerName = layer == 0 ? "Upper " : "Lower ";
        for (const auto& lp : kLayerParams)
        {
            const float def = layer == 0 ? lp.defUpper : lp.defLower;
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
            else
            {
                p.push_back(std::make_unique<juce::AudioParameterFloat>(
                    juce::ParameterID{id, 1}, name, juce::NormalisableRange<float>(0.0f, 1.0f), def));
            }
        }
    }
    // Globals (devices 49-56, not in memory): pro10Configure sets
    // MasterVolume 0.8, MasterPan 0.5, MasterTune 0.5, Dual mode,
    // Upper manual selected.
    p.push_back(
        std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"mode", 1}, "Mode (Dual/Layer/Poly)", 0, 2, 0));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"masterVolume", 1}, "Master Volume",
                                                            juce::NormalisableRange<float>(0.0f, 1.0f), 0.8f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"masterBalance", 1}, "Master Balance",
                                                            juce::NormalisableRange<float>(0.0f, 1.0f), 0.5f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"masterTune", 1}, "Master Tune",
                                                            juce::NormalisableRange<float>(0.0f, 1.0f), 0.5f));
    p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"a440", 1}, "A-440", false));
    p.push_back(
        std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"panelUpper", 1}, "Panel Upper Manual", true));
    return {p.begin(), p.end()};
}

Prophet10Processor::Prophet10Processor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjLog("processor ctor: end");
}

void Prophet10Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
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

ProphetVoice::Params Prophet10Processor::readParams(int layer) const
{
    ProphetVoice::Params p;
    auto get = [this, layer](const char* id) { return rawLayer(layer, id); };
    p.polyModFilt = get("polyModFilt");
    p.polyModOscB = get("polyModOscB");
    p.pmFreqA = get("pmFreqA") > 0.5f;
    p.pmPwA = get("pmPwA") > 0.5f;
    p.pmFilter = get("pmFilter") > 0.5f;
    p.lfoFreq = get("lfoFreq");
    p.lfoRamp = get("lfoRamp") > 0.5f;
    p.lfoTri = get("lfoTri") > 0.5f;
    p.lfoSquare = get("lfoSquare") > 0.5f;
    p.wheelMix = get("wheelMix");
    p.wmFreqA = get("wmFreqA") > 0.5f;
    p.wmFreqB = get("wmFreqB") > 0.5f;
    p.wmPwA = get("wmPwA") > 0.5f;
    p.wmPwB = get("wmPwB") > 0.5f;
    p.wmFilter = get("wmFilter") > 0.5f;
    p.oscATranspose = (int) get("oscATranspose");
    p.oscARamp = get("oscARamp") > 0.5f;
    p.oscAPulse = get("oscAPulse") > 0.5f;
    p.oscAPW = get("oscAPW");
    p.oscASync = get("oscASync") > 0.5f;
    p.oscBTranspose = (int) get("oscBTranspose");
    p.oscBTune = get("oscBTune");
    p.oscBRamp = get("oscBRamp") > 0.5f;
    p.oscBTri = get("oscBTri") > 0.5f;
    p.oscBPulse = get("oscBPulse") > 0.5f;
    p.oscBPW = get("oscBPW");
    p.oscBLfo = get("oscBLfo") > 0.5f;
    p.oscBKbd = get("oscBKbd") > 0.5f;
    p.glide = get("glide");
    p.unison = get("unison") > 0.5f;
    p.mixA = get("mixA");
    p.mixB = get("mixB");
    p.mixNoise = get("mixNoise");
    p.cutoff = get("cutoff");
    p.resonance = get("resonance");
    p.vcfEnv = get("vcfEnv");
    p.vcfKbd = get("vcfKbd") > 0.5f;
    p.vcfAttack = get("vcfAttack");
    p.vcfDecay = get("vcfDecay");
    p.vcfSustain = get("vcfSustain");
    p.vcfRelease = get("vcfRelease");
    p.vcaAttack = get("vcaAttack");
    p.vcaDecay = get("vcaDecay");
    p.vcaSustain = get("vcaSustain");
    p.vcaRelease = get("vcaRelease");
    p.layerTuning = get("layerTuning");
    p.masterVolume = get("layerVolume"); // amp ADSR gain (5,4)
    p.layerPanning = get("layerPanning");
    p.modWheel = layers_[(size_t) layer].modWheel;
    return p;
}

void Prophet10Processor::applyGuiMode(int m)
{
    upperChannel_ = baseChannel_;
    if (m == 0) // Dual: lower on base+1, whole keyboard
    {
        lowerChannel_ = baseChannel_ + 1;
        lowerLowkey_ = 0;
    }
    else if (m == 1) // Layer: same channel, whole keyboard
    {
        lowerChannel_ = baseChannel_;
        lowerLowkey_ = 0;
    }
    else // Poly: same channel, lower lowkey 127, upper 10 voices
    {
        lowerChannel_ = baseChannel_;
        lowerLowkey_ = 127;
    }
}

// ---------------------------------------------------------------- voices

void Prophet10Processor::voiceNoteOn(int layer, int note, float velocity)
{
    note = juce::jlimit(0, 127, note);
    auto& L = layers_[(size_t) layer];
    const int limit = voiceLimit(layer);
    // Unison (BRISTOL_V_UNISON): the same note goes to every voice
    // of the layer (5, or 10 for upper in Poly mode). Otherwise
    // allocate one: same-note gated voice, then free, then oldest
    // releasing, then steal the oldest gated voice.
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

    const float bend = L.pitchWheel * 2.0f; // midi_pitch default 2
    const float targetPitch = 0.5f + ((float) note + bend - 69.0f) / 120.0f;
    const float glide = rawLayer(layer, "glide");
    const double glideSeconds = (double) glide * glide * 5.0; // glidemax 5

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

void Prophet10Processor::voiceNoteOff(int layer, int note)
{
    for (auto& v : layers_[(size_t) layer].voices)
    {
        if (v.active && v.gate && v.note == note)
        {
            v.gate = false; // pitch (v.note) is kept through release
        }
    }
}

int Prophet10Processor::rateSamples(int layer) const
{
    return bristolarp::rateSamples(layers_[(size_t) layer].arpRate, sampleRate_);
}

void Prophet10Processor::stopStep(int layer)
{
    auto& L = layers_[(size_t) layer];
    if (L.currentStepNote >= 0)
    {
        voiceNoteOff(layer, L.currentStepNote);
    }
    L.currentStepNote = -1;
}

void Prophet10Processor::stepArpSeq(int layer)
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
            std::vector<int> ping = offs;
            for (int i = (int) offs.size() - 2; i >= 1; --i)
            {
                ping.push_back(offs[(size_t) i]);
            }
            offs = ping;
        }
        const int span = std::max(1, std::min(3, L.arpRange + 1));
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
    const int note = seq[(size_t) L.stepIndex];
    L.stepIndex = (L.stepIndex + 1) % (int) seq.size();

    if (L.currentStepNote >= 0 && L.currentStepNote != note && !L.arpTrigger)
    {
        // Env trigger off: legato pitch change on the step voice,
        // envelopes keep running (BRISTOL_A_TRIGGER off).
        bool retuned = false;
        for (auto& v : L.voices)
        {
            if (v.active && v.gate && v.note == L.currentStepNote)
            {
                v.note = note;
                retuned = true;
            }
        }
        if (!retuned)
        {
            voiceNoteOn(layer, note, L.stepVelocity);
        }
    }
    else
    {
        if (L.currentStepNote >= 0 && L.currentStepNote != note)
        {
            voiceNoteOff(layer, L.currentStepNote);
        }
        voiceNoteOn(layer, note, L.stepVelocity);
    }
    L.currentStepNote = note;
    L.countdown = rateSamples(layer);
}

void Prophet10Processor::layerNoteOn(int layer, int note, float velocity)
{
    note = juce::jlimit(0, 127, note);
    auto& L = layers_[(size_t) layer];
    // Learn modes record offsets from the first note
    // (arpeggiator.c bristolArpeggiatorNoteEvent).
    if (L.chordLearn || L.seqLearn)
    {
        if (L.learnBuf.empty())
        {
            L.learnFirst = note;
        }
        const int cap = L.chordLearn ? 8 : 256; // CHORD/SEQ_MAX
        if ((int) L.learnBuf.size() < cap)
        {
            L.learnBuf.push_back(note - L.learnFirst);
        }
        if (L.chordLearn)
        {
            L.chordOffsets = L.learnBuf;
        }
        if (L.seqLearn)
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
    L.stepVelocity = velocity;

    if (L.arpOn || L.seqOn)
    {
        // First held note arms the clock (arpeggiator.c resets
        // current/count on the first note; the first step sounds
        // when the count expires). A short 1024-sample arm lets a
        // chord land before the first step picks its direction
        // end, instead of stepping the first note alone.
        if (L.currentStepNote == -1)
        {
            L.stepIndex = 0;
            L.countdown = 1024;
            L.currentStepNote = -2; // armed, not yet sounding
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

void Prophet10Processor::layerNoteOff(int layer, int note)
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
                h.released = true; // kept until the pedal lets go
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

void Prophet10Processor::releaseHeldNotes(int layer)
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

void Prophet10Processor::allNotesOff(int layer, bool soundOff)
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

std::vector<int> Prophet10Processor::layersForChannel(int channel) const
{
    std::vector<int> out;
    if (channel == upperChannel_)
    {
        out.push_back(0);
    }
    if (channel == lowerChannel_)
    {
        out.push_back(1);
    }
    return out;
}

void Prophet10Processor::inputNoteOn(int note, float velocity, int channel)
{
    for (int layer : layersForChannel(channel))
    {
        if (layer == 1 && note < lowerLowkey_)
        {
            continue; // Poly mode: lower lowkey 127 (pro10DLP)
        }
        layerNoteOn(layer, note, velocity);
    }
}

void Prophet10Processor::inputNoteOff(int note, int channel)
{
    for (int layer : layersForChannel(channel))
    {
        if (layer == 1 && note < lowerLowkey_)
        {
            continue;
        }
        layerNoteOff(layer, note);
    }
}

void Prophet10Processor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
{
    if (num <= 0)
    {
        return;
    }
    if ((int) mixL_.size() < num)
    {
        gateBuf_.assign((size_t) num, 0.0f);
        trigBuf_.assign((size_t) num, 0.0f);
        pitchBuf_.assign((size_t) num, 0.5f);
        monoBuf_.assign((size_t) num, 0.0f);
        mixL_.assign((size_t) num, 0.0f);
        mixR_.assign((size_t) num, 0.0f);
    }
    std::fill(mixL_.begin(), mixL_.begin() + num, 0.0f);
    std::fill(mixR_.begin(), mixR_.begin() + num, 0.0f);

    // Arpeggiator/sequencer clocks (arpeggiator.c rate countdown).
    for (int layer = 0; layer < 2; ++layer)
    {
        auto& L = layers_[(size_t) layer];
        if ((L.arpOn || L.seqOn) && !L.held.empty() && L.currentStepNote != -1)
        {
            L.countdown -= num;
            int guard = 0;
            while (L.countdown <= 0 && guard++ < 64)
            {
                const int carry = L.countdown;
                stepArpSeq(layer);
                L.countdown += carry;
                if (L.currentStepNote == -1)
                {
                    break;
                }
            }
        }
    }

    const float masterVol = rawParam("masterVolume");
    const float balance = rawParam("masterBalance");
    const float masterTune = rawParam("masterTune");

    for (int layer = 0; layer < 2; ++layer)
    {
        auto& L = layers_[(size_t) layer];
        auto params = readParams(layer);
        // Global preops run every block (LFO free-runs, as in Bristol).
        L.global.update(params);
        L.global.render(num);

        // pro10Tune: engine tuning value = clamp(layerTuning
        // + masterTune - 0.5); gtune = 1 + (note_diff - 1)
        // * (value*2 - 1), note_diff = 2^(1/12) (prophetController
        // case 2).
        const double tuneValue = juce::jlimit(0.0, 1.0, (double) params.layerTuning + masterTune - 0.5);
        const double gtune = 1.0 + (std::pow(2.0, 1.0 / 12.0) - 1.0) * (tuneValue * 2.0 - 1.0);
        const float gtuneSemis = (float) (12.0 * std::log2(gtune));
        const float bendSemis = L.pitchWheel * 2.0f;

        // operateProphetPostops + pro10Balance: upper gain =
        // vol*balance, lower gain = vol*(1-balance); left =
        // (1-pan)*gain, right = pan*gain. Overall x2 is the port
        // level normalization (see voice header).
        const float gain = 2.0f * masterVol * (layer == 0 ? balance : 1.0f - balance);
        const float gainL = (1.0f - params.layerPanning) * gain;
        const float gainR = params.layerPanning * gain;

        for (auto& v : L.voices)
        {
            if (!v.active)
            {
                continue; // never render idle voices
            }
            auto p = params;
            p.velocity = v.velocity;
            v.voice.update(p);

            std::fill(gateBuf_.begin(), gateBuf_.begin() + num, v.gate ? 1.0f : 0.0f);
            std::fill(trigBuf_.begin(), trigBuf_.begin() + num, 0.0f);
            if (v.triggerPending)
            {
                trigBuf_[0] = 1.0f;
                v.triggerPending = false;
            }
            const float targetPitch = 0.5f + ((float) v.note + bendSemis + gtuneSemis - 69.0f) / 120.0f;
            const float glideTarget = 0.5f + ((float) v.note + bendSemis - 69.0f) / 120.0f;
            for (int i = 0; i < num; ++i)
            {
                if (v.glideStep > 0.0f)
                {
                    const float diff = glideTarget - v.currentPitch;
                    if (std::abs(diff) <= v.glideStep)
                    {
                        v.currentPitch = glideTarget;
                        v.glideStep = 0.0f;
                    }
                    else
                    {
                        v.currentPitch += diff > 0.0f ? v.glideStep : -v.glideStep;
                    }
                    pitchBuf_[(size_t) i] = v.currentPitch + gtuneSemis / 120.0f;
                }
                else
                {
                    v.currentPitch = glideTarget;
                    pitchBuf_[(size_t) i] = targetPitch;
                }
            }

            std::fill(monoBuf_.begin(), monoBuf_.begin() + num, 0.0f);
            v.voice.render(gateBuf_.data(), trigBuf_.data(), pitchBuf_.data(), L.global.wmod(), L.global.noise(), num,
                           monoBuf_.data());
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

    // A-440 reference sine (audioEngine a440(), amplitude
    // normalized to port scale).
    if (rawParam("a440") > 0.5f)
    {
        const double step = 2.0 * juce::MathConstants<double>::pi * 440.0 / sampleRate_;
        for (int i = 0; i < num; ++i)
        {
            const float s = 0.25f * (float) std::sin(a440Phase_);
            mixL_[(size_t) i] += s;
            mixR_[(size_t) i] += s;
            a440Phase_ += step;
            if (a440Phase_ > 2.0 * juce::MathConstants<double>::pi)
            {
                a440Phase_ -= 2.0 * juce::MathConstants<double>::pi;
            }
        }
    }

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        float* out = buffer.getWritePointer(ch) + start;
        if (ch == 0)
        {
            std::copy(mixL_.begin(), mixL_.begin() + num, out);
        }
        else if (ch == 1)
        {
            std::copy(mixR_.begin(), mixR_.begin() + num, out);
        }
        else
        {
            std::fill(out, out + num, 0.0f);
        }
    }
}

void Prophet10Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const int numSamples = buffer.getNumSamples();
    uiKeys.merge(midi, numSamples); // P4.7: notes from the on-screen keyboard

    if (panic_.exchange(false))
    {
        allNotesOff(-1, true); // editor closed / panic: nothing stuck
    }

    // P4.7: the mode parameter changed without the Classic panel (Simple view, preset, automation): the routing
    // follows, as the panel's mode buttons do.
    if (const int m = mode(); m != appliedMode_)
    {
        if (appliedMode_ >= 0)
        {
            allNotesOff(-1, false);
        }
        applyGuiMode(m);
        appliedMode_ = m;
    }

    // Panel keyboard notes queued from the message thread. The
    // editor makes Brighton keys momentary (re-press on release),
    // so these arrive as matched on/off pairs. chan is the
    // manual's MIDI channel (lmCallback), routed like host MIDI.
    {
        std::vector<GuiNote> notes;
        {
            std::lock_guard<std::mutex> lock(guiMutex_);
            notes.swap(guiNotes_);
        }
        for (auto& n : notes)
        {
            if (n.note < 0)
            {
                allNotesOff(-1, false); // panel Release button
            }
            else if (n.on)
            {
                inputNoteOn(n.note, 0.9f, n.chan);
            }
            else
            {
                inputNoteOff(n.note, n.chan);
            }
        }
    }

    int pos = 0;
    auto midiIt = midi.begin();
    while (pos < numSamples)
    {
        int nextEvent = numSamples;
        if (midiIt != midi.end())
        {
            nextEvent = juce::jlimit(pos, numSamples, (*midiIt).samplePosition);
        }
        if (nextEvent > pos)
        {
            renderSegment(buffer, pos, nextEvent - pos);
            pos = nextEvent;
        }
        bool progressed = false;
        while (midiIt != midi.end() && juce::jlimit(0, numSamples, (*midiIt).samplePosition) <= pos)
        {
            auto msg = (*midiIt).getMessage();
            ++midiIt;
            progressed = true;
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
                for (int layer : layersForChannel(channel))
                {
                    layers_[(size_t) layer].pitchWheel = ((float) msg.getPitchWheelValue() - 8192.0f) / 8192.0f;
                }
            }
            else if (msg.isController() && msg.getControllerNumber() == 1)
            {
                for (int layer : layersForChannel(channel))
                {
                    layers_[(size_t) layer].modWheel = (float) msg.getControllerValue() / 127.0f;
                }
            }
            else if (msg.isController() && msg.getControllerNumber() == 64)
            {
                const bool pedal = msg.getControllerValue() >= 64;
                for (int layer : layersForChannel(channel))
                {
                    auto& L = layers_[(size_t) layer];
                    if (L.sustainPedal && !pedal)
                    {
                        L.sustainPedal = false;
                        releaseHeldNotes(layer);
                    }
                    L.sustainPedal = pedal;
                }
            }
            else if (msg.isAllNotesOff()) // CC123
            {
                for (int layer : layersForChannel(channel))
                {
                    allNotesOff(layer, false);
                }
            }
            else if (msg.isAllSoundOff()) // CC120
            {
                for (int layer : layersForChannel(channel))
                {
                    allNotesOff(layer, true);
                }
            }
        }
        if (!progressed && nextEvent == pos)
        {
            break; // safety: never spin
        }
    }
    for (; midiIt != midi.end(); ++midiIt)
    {
        auto msg = (*midiIt).getMessage();
        const int channel = msg.getChannel() - 1;
        if (msg.isNoteOn())
        {
            inputNoteOn(msg.getNoteNumber(), msg.getFloatVelocity(), channel);
        }
        else if (msg.isNoteOff())
        {
            inputNoteOff(msg.getNoteNumber(), channel);
        }
    }
}

void Prophet10Processor::handleBrightonMsg(int controller, int oper, int value, int chan)
{
    if (syncingToGui)
    {
        return;
    }
    auto setFloat = [this](const juce::String& id, float v01) {
        if (auto* p = apvts.getParameter(id))
        {
            p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, v01));
        }
    };
    auto setBool = [this](const juce::String& id, bool on) {
        if (auto* p = apvts.getParameter(id))
        {
            p->setValueNotifyingHost(on ? 1.0f : 0.0f);
        }
    };
    auto setInt = [this](const juce::String& id, int v, int hi) {
        if (auto* p = apvts.getParameter(id))
        {
            p->setValueNotifyingHost((float) juce::jlimit(0, hi, v) / (float) hi);
        }
    };
    const float v = (float) value / 16383.0f;
    const int layer = chan == BJ_SID_UPPER ? 0 : chan == BJ_SID_LOWER ? 1 : -1;
    const juce::String pre = layer == 0 ? "u_" : "l_";

    // Keyboard / pitch / mod wheel (lmCallback / ummodCallback):
    // chan is the manual's MIDI channel.
    if (controller == 0xd00) // BRISTOL_EVENT_KEYON
    {
        std::lock_guard<std::mutex> lock(guiMutex_);
        guiNotes_.push_back({value, true, chan});
        return;
    }
    if (controller == 0xe00) // BRISTOL_EVENT_KEYOFF
    {
        std::lock_guard<std::mutex> lock(guiMutex_);
        guiNotes_.push_back({value, false, chan});
        return;
    }
    if (controller == 0xf00) // BRISTOL_EVENT_PITCH
    {
        for (int l : layersForChannel(chan))
        {
            layers_[(size_t) l].pitchWheel = ((float) value - 8192.0f) / 8192.0f;
        }
        return;
    }
    if (controller == 0x1001) // mod wheel CC1 via bristolMidiControl
    {
        for (int l : layersForChannel(chan))
        {
            layers_[(size_t) l].modWheel = juce::jlimit(0.0f, 1.0f, (float) value / 127.0f);
        }
        return;
    }
    if (controller == 127)
    {
        // Release button (midiRelease): BRISTOL_ALL_NOTES_OFF.
        // Bristol comment: all notes, all synths.
        if (value == 0x800)
        {
            std::lock_guard<std::mutex> lock(guiMutex_);
            guiNotes_.push_back({-1, false, 0});
        }
        else if ((value & 0xff00) == 0x700) // BRISTOL_MIDICHANNEL|chan
        {
            const int ch = value & 0xff;
            if (layer == 0)
            {
                baseChannel_ = ch;
                upperChannel_ = ch;
            }
            else if (layer == 1)
            {
                lowerChannel_ = ch;
            }
        }
        else if ((value & 0xff00) == 0x900) // BRISTOL_LOWKEY|key
        {
            if (layer == 1)
            {
                lowerLowkey_ = value & 0xff;
            }
        }
        return;
    }
    if (layer < 0)
    {
        return;
    }
    auto& L = layers_[(size_t) layer];

    // Arpeggiator / sequencer / chord (controller 64 =
    // BRISTOL_ARPEGGIATOR, lmmodCallback + pro10Chord).
    if (controller == 64)
    {
        switch (oper)
        {
            case 0: // ARPEG_ENABLE
                L.arpOn = value != 0;
                if (L.arpOn)
                {
                    L.seqOn = false;
                }
                else
                {
                    stopStep(layer);
                }
                break;
            case 1: // ARPEG_DIR (0 down / 1 up-down / 2 up)
                L.arpDir = juce::jlimit(0, 2, value);
                break;
            case 2: // ARPEG_RANGE (span = value + 1)
                L.arpRange = juce::jlimit(0, 2, value);
                break;
            case 3: // ARPEG_RATE
                L.arpRate = v;
                break;
            case 5: // ARPEG_TRIGGER
                L.arpTrigger = value != 0;
                break;
            case 16: // CHORD_ENABLE
                L.chordOn = value != 0;
                break;
            case 17: // CHORD_RESEQ (learn)
                L.chordLearn = value != 0;
                if (L.chordLearn)
                {
                    L.chordOn = false;
                    L.learnBuf.clear();
                }
                break;
            case 32: // SEQ_ENABLE
                L.seqOn = value != 0;
                if (L.seqOn)
                {
                    L.arpOn = false;
                    L.seqLearn = false;
                }
                else
                {
                    stopStep(layer);
                }
                break;
            case 33: // SEQ_DIR
                L.arpDir = juce::jlimit(0, 2, value);
                break;
            case 34: // SEQ_RANGE
                L.arpRange = juce::jlimit(0, 2, value);
                break;
            case 35: // SEQ_RATE
                L.arpRate = v;
                break;
            case 38: // SEQ_RESEQ (learn)
                L.seqLearn = value != 0;
                if (L.seqLearn)
                {
                    L.seqOn = false;
                    L.learnBuf.clear();
                }
                break;
            default:
                break;
        }
        return;
    }

    // Panel dispatch table from brightonProphet10.c pro10Init().
    // pro10Init also sends at startup: (0,2,8192) Osc A tune,
    // (3,4,16383) filter env gain, (4,4,4) filter type — constants
    // in the voice, ignored here. Retune (multiTune) sends (0,2,
    // 8191) plus paramChanges on devices 45/21 per layer, arriving
    // as (126,2) and (1,2) below.
    switch (controller)
    {
        case 0: // Osc A
            if (oper == 0)
            {
                setFloat(pre + "oscAPW", v);
            }
            else if (oper == 1)
            {
                setInt(pre + "oscATranspose", value, 5);
            }
            else if (oper == 4)
            {
                setBool(pre + "oscARamp", value > 0);
            }
            else if (oper == 6)
            {
                setBool(pre + "oscAPulse", value > 0);
            }
            else if (oper == 7)
            {
                setBool(pre + "oscASync", value > 0);
            }
            break;
        case 1: // Osc B
            if (oper == 0)
            {
                setFloat(pre + "oscBPW", v);
            }
            else if (oper == 1)
            {
                setInt(pre + "oscBTranspose", value, 5);
            }
            else if (oper == 2)
            {
                setFloat(pre + "oscBTune", v);
            }
            else if (oper == 4)
            {
                setBool(pre + "oscBRamp", value > 0);
            }
            else if (oper == 5)
            {
                setBool(pre + "oscBTri", value > 0);
            }
            else if (oper == 6)
            {
                setBool(pre + "oscBPulse", value > 0);
            }
            break;
        case 2: // LFO
            if (oper == 0)
            {
                setFloat(pre + "lfoFreq", v);
            }
            break;
        case 3: // Filter ADSR
            if (oper == 0)
            {
                setFloat(pre + "vcfAttack", v);
            }
            else if (oper == 1)
            {
                setFloat(pre + "vcfDecay", v);
            }
            else if (oper == 2)
            {
                setFloat(pre + "vcfSustain", v);
            }
            else if (oper == 3)
            {
                setFloat(pre + "vcfRelease", v);
            }
            break;
        case 4: // Filter
            if (oper == 0)
            {
                setFloat(pre + "cutoff", v);
            }
            else if (oper == 1)
            {
                setFloat(pre + "resonance", v);
            }
            else if (oper == 3)
            {
                setBool(pre + "vcfKbd", value > 0);
            }
            break;
        case 5: // Amp ADSR + layer volume
            if (oper == 0)
            {
                setFloat(pre + "vcaAttack", v);
            }
            else if (oper == 1)
            {
                setFloat(pre + "vcaDecay", v);
            }
            else if (oper == 2)
            {
                setFloat(pre + "vcaSustain", v);
            }
            else if (oper == 3)
            {
                setFloat(pre + "vcaRelease", v);
            }
            else if (oper == 4)
            {
                setFloat(pre + "layerVolume", v);
            }
            break;
        case 126: // prophetController panel parameters
            switch (oper)
            {
                case 0:
                    setFloat(pre + "glide", v);
                    break;
                case 1:
                    setBool(pre + "unison", value > 0);
                    break;
                case 2:
                {
                    // pro10Tune sends the combined layer+master
                    // tuning to both engines; recover the exact
                    // knob values from Brighton mem.
                    const float tU = bjMemParam(0, 45);
                    const float tL = bjMemParam(1, 45);
                    const float tg = bjMemParam(0, 56);
                    if (tU >= 0.0f && tL >= 0.0f && tg >= 0.0f)
                    {
                        setFloat("u_layerTuning", tU);
                        setFloat("l_layerTuning", tL);
                        setFloat("masterTune", tg);
                    }
                    else
                    {
                        setFloat(pre + "layerTuning", v);
                    }
                    break;
                }
                case 3:
                    setBool("a440", value > 0);
                    break;
                case 6:
                    setFloat(pre + "polyModFilt", v);
                    break;
                case 7:
                    setFloat(pre + "polyModOscB", v);
                    break;
                case 8:
                    setBool(pre + "pmFreqA", value > 0);
                    break;
                case 9:
                    setBool(pre + "pmPwA", value > 0);
                    break;
                case 10:
                    setBool(pre + "pmFilter", value > 0);
                    break;
                case 11:
                    setFloat(pre + "wheelMix", v);
                    break;
                case 12:
                    setBool(pre + "wmFreqA", value > 0);
                    break;
                case 13:
                    setBool(pre + "wmFreqB", value > 0);
                    break;
                case 14:
                    setBool(pre + "wmPwA", value > 0);
                    break;
                case 15:
                    setBool(pre + "wmPwB", value > 0);
                    break;
                case 16:
                    setBool(pre + "wmFilter", value > 0);
                    break;
                case 18:
                    setBool(pre + "oscBLfo", value > 0);
                    break;
                case 19:
                    setBool(pre + "oscBKbd", value > 0);
                    break;
                case 20:
                    setFloat(pre + "mixA", v);
                    break;
                case 21:
                    setFloat(pre + "mixB", v);
                    break;
                case 22:
                    setFloat(pre + "mixNoise", v);
                    break;
                case 23:
                    setFloat(pre + "vcfEnv", v);
                    break;
                case 24:
                    setBool(pre + "lfoRamp", value > 0);
                    break;
                case 25:
                    setBool(pre + "lfoTri", value > 0);
                    break;
                case 26:
                    setBool(pre + "lfoSquare", value > 0);
                    break;
                case 34:
                    setFloat(pre + "layerPanning", v);
                    break;
                case 35:
                {
                    // pro10DLP voicecount halve/full, after the
                    // MIDICHANNEL message set lowerChannel_:
                    // full = Poly, halved + lower on base+1 =
                    // Dual, halved + same channel = Layer.
                    const int m = value == 0 ? 2 : (lowerChannel_ == upperChannel_ + 1 ? 0 : 1);
                    if (m != mode())
                    {
                        allNotesOff(-1, false);
                        setInt("mode", m, 2);
                    }
                    break;
                }
                case 36:
                {
                    // pro10Balance sends vol*balance (upper) and
                    // vol*(1-balance) (lower); recover the exact
                    // knob values from Brighton mem when present.
                    lastGain_[layer] = v;
                    const float vol = bjMemParam(0, 54);
                    const float bal = bjMemParam(0, 55);
                    if (vol >= 0.0f && bal >= 0.0f)
                    {
                        setFloat("masterVolume", vol);
                        setFloat("masterBalance", bal);
                    }
                    else if (lastGain_[0] >= 0.0f && lastGain_[1] >= 0.0f)
                    {
                        const float sum = lastGain_[0] + lastGain_[1];
                        setFloat("masterVolume", sum);
                        if (sum > 0.001f)
                        {
                            setFloat("masterBalance", lastGain_[0] / sum);
                        }
                    }
                    break;
                }
                default:
                    break;
            }
            break;
        default:
            break;
    }
    // Memory buttons are handled inside Brighton (loadMemory /
    // saveMemory in BrightonShim.c); the load dispatches every
    // device of the selected manual through the table above.
}

juce::AudioProcessorEditor* Prophet10Processor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<Prophet10Editor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void Prophet10Processor::getStateInformation(juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    // Brighton memory slots ride along in host state.
    std::vector<float> slots((size_t) BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE);
    std::vector<unsigned char> occupied((size_t) BJ_MEMORY_SLOTS);
    bjMemoryExport(slots.data(), occupied.data());
    juce::MemoryBlock memBlock;
    memBlock.append(occupied.data(), occupied.size());
    memBlock.append(slots.data(), slots.size() * sizeof(float));
    state.setProperty("brightonMemory", memBlock.toBase64Encoding(), nullptr);
    // Arp/seq/chord settings + learned offsets + base channel.
    juce::String arp;
    arp << baseChannel_;
    for (int layer = 0; layer < 2; ++layer)
    {
        const auto& L = layers_[(size_t) layer];
        arp << ";" << (L.arpOn ? 1 : 0) << "," << (L.seqOn ? 1 : 0) << "," << (L.chordOn ? 1 : 0) << ","
            << (L.arpTrigger ? 1 : 0) << "," << L.arpDir << "," << L.arpRange << "," << L.arpRate << ":";
        for (size_t i = 0; i < L.seqOffsets.size(); ++i)
        {
            arp << (i ? "," : "") << L.seqOffsets[i];
        }
        arp << ":";
        for (size_t i = 0; i < L.chordOffsets.size(); ++i)
        {
            arp << (i ? "," : "") << L.chordOffsets[i];
        }
    }
    state.setProperty("arpSeqState", arp, nullptr);
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, dest);
}

void Prophet10Processor::setStateInformation(const void* data, int size)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, size));
    if (xml != nullptr && xml->hasTagName(apvts.state.getType()))
    {
        auto state = juce::ValueTree::fromXml(*xml);
        apvts.replaceState(state);
        auto encoded = state.getProperty("brightonMemory").toString();
        if (encoded.isNotEmpty())
        {
            juce::MemoryBlock memBlock;
            if (memBlock.fromBase64Encoding(encoded))
            {
                const size_t occSize = (size_t) BJ_MEMORY_SLOTS;
                const size_t slotBytes = (size_t) BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE * sizeof(float);
                if (memBlock.getSize() >= occSize + slotBytes)
                {
                    bjMemoryImport((const float*) ((const char*) memBlock.getData() + occSize),
                                   (const unsigned char*) memBlock.getData());
                }
            }
        }
        auto arp = state.getProperty("arpSeqState").toString();
        if (arp.isNotEmpty())
        {
            auto parts = juce::StringArray::fromTokens(arp, ";", "");
            if (parts.size() >= 3)
            {
                baseChannel_ = juce::jlimit(0, 14, parts[0].getIntValue());
                for (int layer = 0; layer < 2; ++layer)
                {
                    auto& L = layers_[(size_t) layer];
                    auto secs = juce::StringArray::fromTokens(parts[layer + 1], ":", "");
                    if (secs.size() >= 1)
                    {
                        auto f = juce::StringArray::fromTokens(secs[0], ",", "");
                        if (f.size() >= 7)
                        {
                            L.arpOn = f[0].getIntValue() != 0;
                            L.seqOn = f[1].getIntValue() != 0;
                            L.chordOn = f[2].getIntValue() != 0;
                            L.arpTrigger = f[3].getIntValue() != 0;
                            L.arpDir = juce::jlimit(0, 2, f[4].getIntValue());
                            L.arpRange = juce::jlimit(0, 2, f[5].getIntValue());
                            L.arpRate = juce::jlimit(0.0f, 1.0f, f[6].getFloatValue());
                        }
                    }
                    auto parseOffsets = [](const juce::String& s) {
                        std::vector<int> out;
                        if (s.isNotEmpty())
                        {
                            for (auto& tok : juce::StringArray::fromTokens(s, ",", ""))
                            {
                                out.push_back(tok.getIntValue());
                            }
                        }
                        return out;
                    };
                    if (secs.size() >= 2 && secs[1].isNotEmpty())
                    {
                        L.seqOffsets = parseOffsets(secs[1]);
                    }
                    if (secs.size() >= 3 && secs[2].isNotEmpty())
                    {
                        L.chordOffsets = parseOffsets(secs[2]);
                    }
                }
            }
        }
        applyGuiMode(mode());
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Prophet10Processor();
}
