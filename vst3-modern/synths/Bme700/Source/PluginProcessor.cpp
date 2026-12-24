/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BjEditorHost.h" // P4.7 (S-V19): Classic | Simple views
#include "BjLog.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
juce::AudioParameterFloat* floatParam(const char* id, const char* name, float lo, float hi, float step, float def)
{
    juce::NormalisableRange<float> range(lo, hi);
    if (step > 0.0f)
    {
        range.interval = step;
    }
    return new juce::AudioParameterFloat(juce::ParameterID{id, 1}, name, range, def);
}

// Panel device names from brightonBME700.c locations
// tables in memory order: main 0..42 (names verbatim,
// incl. Bristol's "Filt Resonace"), opts 43..74 (no
// names in Bristol; labelled by their dispatch target),
// Tuning/Volume 75/76. Main buttons to=1.01, opts
// buttons to=1, knobs to=1; switches stepped.
struct DevDef
{
    const char* name;
    float hi;
    bool stepped;
};
const DevDef kDevs[77] = {
    {"Mod1 Tri/Square", 1.01f, true},
    {"Mod1 Rate", 1, false},
    {"Mod2 Rate", 1, false},
    {"Mod2 Tri/Square", 1.01f, true},
    {"Mod1/Env", 1.01f, true},
    {"ModMix", 1, false},
    {"Single/Double", 1.01f, true},
    {"Tri/Square", 1.01f, true},
    {"VCO Glide", 1, false},
    {"VCO PW", 1, false},
    {"VCO Vibrato", 1, false},
    {"VCO Shape", 1, false},
    {"Glide On/Off", 1.01f, true},
    {"PW Man/Auto", 1.01f, true},
    {"PW Env/Mod", 1.01f, true},
    {"VCO 8'", 1.01f, true},
    {"VCO 16'/4'", 1.01f, true},
    {"Mix Noise/VCO", 1, false},
    {"Res #/b", 1.01f, true},
    {"Res 1", 1.01f, true},
    {"Res 2", 1.01f, true},
    {"Res 4", 1.01f, true},
    {"Res 8", 1.01f, true},
    {"Res 16", 1.01f, true},
    {"Env1 ASR/AR", 1.01f, true},
    {"Env1 Attack", 1, false},
    {"Env1 Decay", 1, false},
    {"Env2 ASR/AR", 1.01f, true},
    {"Env2 Attack", 1, false},
    {"Env2 Decay", 1, false},
    {"VCF Env Mix", 1, false},
    {"VCA Env Mix", 1, false},
    {"Filt Resonace", 1, false},
    {"Filt Cutoff", 1, false},
    {"Filt Env", 1, false},
    {"Filt ModMix", 1, false},
    {"F-Mod Tri/Sqr", 1.01f, true},
    {"F-Mod1/Mod2", 1.01f, true},
    {"F-KBD/Mod", 1.01f, true},
    {"Mix VCF/Res", 1, false},
    {"VCA ModMix", 1, false},
    {"VCA Mod Mod1/Mod2", 1.01f, true},
    {"VCA Mod Tri/Sqr", 1.01f, true},
    {"Opts LFO1 Multi", 1, true},
    {"Opts LFO1 Sync", 1, true},
    {"Opts LFO2 Multi", 1, true},
    {"Opts LFO2 Sync", 1, true},
    {"Opts LFO1 Lower Limit", 1, false},
    {"Opts Footage Detune", 1, false},
    {"Opts Footage Multi", 1, true},
    {"Opts Noise Pink", 1, true},
    {"Opts Noise Filter", 1, false},
    {"Opts Res Resonance #", 1, false},
    {"Opts Res Mix #", 1, false},
    {"Opts Res Resonance b", 1, false},
    {"Opts Res Mix b", 1, false},
    {"Opts Env1 Velocity", 1, true},
    {"Opts Env1 Rezero", 1, true},
    {"Opts Env1 Gain", 1, false},
    {"Opts Env2 Velocity", 1, true},
    {"Opts Env2 Rezero", 1, true},
    {"Opts Env2 Gain", 1, false},
    {"Opts Filter Tracking Amount", 1, false},
    {"Opts Filter Remix", 1, false},
    {"Opts Noise Multi", 1, true},
    {"Opts Withdrawn 65", 1, false},
    {"Opts Withdrawn 66", 1, false},
    {"Opts Withdrawn 67", 1, false},
    {"Opts Withdrawn 68", 1, false},
    {"Opts Withdrawn 69", 1, false},
    {"Opts Withdrawn 70", 1, false},
    {"Opts Withdrawn 71", 1, false},
    {"Opts Withdrawn 72", 1, false},
    {"Opts Withdrawn 73", 1, false},
    {"Opts Withdrawn 74", 1, false},
    {"Tuning", 1, false},
    {"Volume", 1, false},
};
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout Bme700Processor::createLayout()
{
    // Defaults = Bme700Voice::Params defaults =
    // BME7001.mem devices 0..74 + Tuning/Volume.
    Bme700Voice::Params d;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    for (int i = 0; i < 77; ++i)
    {
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", i);
        p.emplace_back(
            floatParam(id, kDevs[i].name, 0.0f, kDevs[i].hi, kDevs[i].stepped ? kDevs[i].hi : 0.0f, d.d[(size_t) i]));
    }
    return {p.begin(), p.end()};
}

Bme700Processor::Bme700Processor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjMemorySeedFactory();
    bjLog("processor ctor: end");
}

void Bme700Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    bjLog("prepareToPlay");
    allNotesOff(true);
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    voice_.setSampleRate(sampleRate_);
    const size_t n = (size_t) std::max(1, samplesPerBlock);
    outLBuf_.assign(n, 0.0f);
    outRBuf_.assign(n, 0.0f);
}

Bme700Voice::Params Bme700Processor::readParams() const
{
    Bme700Voice::Params p;
    for (int i = 0; i < Bme700Voice::kDevices; ++i)
    {
        p.d[(size_t) i] = dev(i);
    }
    p.bendSemis = pitchWheel_.load() * 2.0f;
    return p;
}

void Bme700Processor::setDevRaw(int device, float raw)
{
    if (device < 0 || device >= 77)
    {
        return;
    }
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", device);
    if (auto* par = apvts.getParameter(id))
    {
        par->setValueNotifyingHost(par->convertTo0to1(raw));
    }
}

// ------------------------------------------------------------------ notes

void Bme700Processor::inputNoteOn(int note, float velocity)
{
    note = juce::jlimit(0, 127, note);
    bool found = false;
    for (auto& h : held_)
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
        held_.push_back({note, velocity, false});
    }
    // Polyphonic: a voice per note (64).
    voice_.noteOn(note, velocity);
}

void Bme700Processor::inputNoteOff(int note)
{
    bool known = false;
    for (auto& h : held_)
    {
        if (h.input == note)
        {
            known = true;
            if (sustainPedal_)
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
    held_.erase(std::remove_if(held_.begin(), held_.end(), [note](const HeldNote& h) { return h.input == note; }),
                held_.end());
    voice_.noteOff(note); // pitch kept through release
}

void Bme700Processor::allNotesOff(bool soundOff)
{
    held_.clear();
    voice_.allNotesOff(soundOff);
}

void Bme700Processor::programChange(int program)
{
    // Memory recall: set the location the panel save button
    // writes to, and load the slot if occupied. Empty = FRE:
    // nothing changes (Bristol loadMemory returns -1).
    bjSetMemoryLocation(program);
    std::vector<float> slots((size_t) BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE);
    std::vector<unsigned char> occupied((size_t) BJ_MEMORY_SLOTS);
    bjMemoryExport(slots.data(), occupied.data());
    if (program < 0 || program >= BJ_MEMORY_SLOTS || !occupied[(size_t) program])
    {
        return;
    }
    for (int i = 0; i < BJ_MEMORY_ACTIVE; ++i)
    {
        setDevRaw(i, slots[(size_t) program * BJ_MEMORY_ACTIVE + i]);
    }
}

void Bme700Processor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
{
    if (num <= 0)
    {
        return;
    }
    if ((int) outLBuf_.size() < num)
    {
        outLBuf_.assign((size_t) num, 0.0f);
        outRBuf_.assign((size_t) num, 0.0f);
    }
    std::fill(outLBuf_.begin(), outLBuf_.begin() + num, 0.0f);
    std::fill(outRBuf_.begin(), outRBuf_.begin() + num, 0.0f);

    // Idle voices are not rendered.
    if (voice_.isActive())
    {
        voice_.update(readParams());
        voice_.render(num, outLBuf_.data(), outRBuf_.data());
    }

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        float* out = buffer.getWritePointer(ch) + start;
        if (ch == 0)
        {
            std::copy(outLBuf_.begin(), outLBuf_.begin() + num, out);
        }
        else if (ch == 1)
        {
            std::copy(outRBuf_.begin(), outRBuf_.begin() + num, out);
        }
        else
        {
            std::fill(out, out + num, 0.0f);
        }
    }
}

void Bme700Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const int numSamples = buffer.getNumSamples();
    uiKeys.merge(midi, numSamples); // P4.7: notes from the on-screen keyboard

    if (panic_.exchange(false))
    {
        allNotesOff(true); // editor closed / panic: nothing stuck
    }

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
                inputNoteOn(n.note, 0.9f);
            }
            else
            {
                inputNoteOff(n.note);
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
            if (msg.isNoteOn())
            {
                inputNoteOn(msg.getNoteNumber(), msg.getFloatVelocity());
            }
            else if (msg.isNoteOff())
            {
                inputNoteOff(msg.getNoteNumber());
            }
            else if (msg.isPitchWheel())
            {
                pitchWheel_.store(((float) msg.getPitchWheelValue() - 8192.0f) / 8192.0f);
            }
            else if (msg.isProgramChange())
            {
                programChange(msg.getProgramChangeNumber());
            }
            else if (msg.isController() && msg.getControllerNumber() == 64)
            {
                const bool pedal = msg.getControllerValue() >= 64;
                if (sustainPedal_ && !pedal)
                {
                    sustainPedal_ = false;
                    std::vector<int> gone;
                    for (auto& h : held_)
                    {
                        if (h.released)
                        {
                            gone.push_back(h.input);
                        }
                    }
                    for (int n : gone)
                    {
                        inputNoteOff(n);
                    }
                }
                sustainPedal_ = pedal;
            }
            else if (msg.isAllNotesOff()) // CC123
            {
                allNotesOff(false);
            }
            else if (msg.isAllSoundOff()) // CC120
            {
                allNotesOff(true);
            }
        }
        if (!progressed && nextEvent == pos)
        {
            break;
        }
    }
    for (; midiIt != midi.end(); ++midiIt)
    {
        auto msg = (*midiIt).getMessage();
        if (msg.isNoteOn())
        {
            inputNoteOn(msg.getNoteNumber(), msg.getFloatVelocity());
        }
        else if (msg.isNoteOff())
        {
            inputNoteOff(msg.getNoteNumber());
        }
        else if (msg.isProgramChange())
        {
            programChange(msg.getProgramChangeNumber());
        }
    }
}

void Bme700Processor::handleBrightonMsg(int controller, int oper, int value)
{
    if (syncingToGui)
    {
        return;
    }

    if (controller == 0xd00) // BRISTOL_EVENT_KEYON (panel keyboard)
    {
        std::lock_guard<std::mutex> lock(guiMutex_);
        guiNotes_.push_back({value, true});
        return;
    }
    if (controller == 0xe00) // BRISTOL_EVENT_KEYOFF
    {
        std::lock_guard<std::mutex> lock(guiMutex_);
        guiNotes_.push_back({value, false});
        return;
    }
    if (controller == 0x1002) // shim mem.param diff forward:
    {                         // operator = device index,
                              // value = raw * 1000000
        setDevRaw(oper, (float) value / 1000000.0f);
        return;
    }
    if (controller == 126 && oper == 1) // Tuning (device 75,
    {                                   // outside memory)
        setDevRaw(75, (float) value / 16383.0f);
        return;
    }
    if (controller == 126 && oper == 2) // Volume (device 76)
    {
        setDevRaw(76, (float) value / 16383.0f);
        return;
    }
    // All other seam triples (dispatch table values, memory
    // save, init constants) are covered by the 0x1002 diff
    // forward or are Brighton-internal.
}

juce::AudioProcessorEditor* Bme700Processor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<Bme700Editor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void Bme700Processor::getStateInformation(juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    std::vector<float> slots((size_t) BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE);
    std::vector<unsigned char> occupied((size_t) BJ_MEMORY_SLOTS);
    bjMemoryExport(slots.data(), occupied.data());
    juce::MemoryBlock memBlock;
    memBlock.append(occupied.data(), occupied.size());
    memBlock.append(slots.data(), slots.size() * sizeof(float));
    state.setProperty("brightonMemory", memBlock.toBase64Encoding(), nullptr);
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, dest);
}

void Bme700Processor::setStateInformation(const void* data, int size)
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
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Bme700Processor();
}
