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

// Panel device names from brightonGranular.c locations table
// in memory order (129 active devices). Knobs to=1 (Transpose
// to=9, Threads to=8, stepped); routing/waveform buttons carry
// their encoded "to" values (1.01/4/7/2/5/8/3/6/9) as raw
// on-values, exactly as mem.param stores them. Devices
// 82..128 are Bristol's withdrawn dummies, kept inert.
struct DevDef
{
    const char* name;
    float hi;
    bool stepped;
};
const DevDef kDevs[129] = {{"Env1 Attack", 1, false},
                           {"Env1 Decay", 1, false},
                           {"Env1 Sustain", 1, false},
                           {"Env1 Release", 1, false},
                           {"Env1 Gain", 1, false},
                           {"Env2 Attack", 1, false},
                           {"Env2 Decay", 1, false},
                           {"Env2 Sustain", 1, false},
                           {"Env2 Release", 1, false},
                           {"Env2 Gain", 1, false},
                           {"Env3 Attack", 1, false},
                           {"Env3 Decay", 1, false},
                           {"Env3 Sustain", 1, false},
                           {"Env3 Release", 1, false},
                           {"Env3 Gain", 1, false},
                           {"Grain Gain", 1, false},
                           {"Grain Tune", 1, false},
                           {"Grain Delay", 1, false},
                           {"Grain Duration", 1, false},
                           {"Gain Scatter", 1, false},
                           {"Frequency Scatter", 1, false},
                           {"Delay Scatter", 1, false},
                           {"Duration Scatter", 1, false},
                           {"Transpose", 9, true},
                           {"Grain Threads", 8, true},
                           {"Glide", 1, false},
                           {"Env1 to Gain", 1.01, false},
                           {"Env1 to Gain Scatter", 4, false},
                           {"Env1 to Frequency", 7, false},
                           {"Env1 to Frequency Scatter", 2, false},
                           {"Env1 to Delay", 5, false},
                           {"Env1 to Delay Scatter", 8, false},
                           {"Env1 to Duration", 3, false},
                           {"Env1 to Duration Scatter", 6, false},
                           {"Env1 to Output Gain", 9, false},
                           {"Env2 to Gain", 1.01, false},
                           {"Env2 to Gain Scatter", 4, false},
                           {"Env2 to Frequency", 7, false},
                           {"Env2 to Frequency Scatter", 2, false},
                           {"Env2 to Delay", 5, false},
                           {"Env2 to Delay Scatter", 8, false},
                           {"Env2 to Duration", 3, false},
                           {"Env2 to Duration Scatter", 6, false},
                           {"Env2 to Output Gain", 9, false},
                           {"Env3 to Gain", 1.01, false},
                           {"Env3 to Gain Scatter", 4, false},
                           {"Env3 to Frequency", 7, false},
                           {"Env3 to Frequency Scatter", 2, false},
                           {"Env3 to Delay", 5, false},
                           {"Env3 to Delay Scatter", 8, false},
                           {"Env3 to Duration", 3, false},
                           {"Env3 to Duration Scatter", 6, false},
                           {"Env3 to Output Gain", 9, false},
                           {"Wave 1", 1.01, false},
                           {"Wave 2", 4, false},
                           {"Wave 3", 7, false},
                           {"Wave 4", 2, false},
                           {"Wave 5", 5, false},
                           {"Wave 6", 8, false},
                           {"Wave 7", 3, false},
                           {"Wave 8", 6, false},
                           {"Wave Random", 9, false},
                           {"LFO Rate", 1, false},
                           {"LFO to Gain", 1.01, false},
                           {"LFO to Gain Scatter", 4, false},
                           {"LFO to Frequency", 7, false},
                           {"LFO to Frequency Scatter", 2, false},
                           {"LFO to Delay", 5, false},
                           {"LFO to Delay Scatter", 8, false},
                           {"LFO to Duration", 3, false},
                           {"LFO to Duration Scatter", 6, false},
                           {"LFO to Output Gain", 9, false},
                           {"Noise Gain", 1, false},
                           {"Noise to Gain", 1.01, false},
                           {"Noise to Gain Scatter", 4, false},
                           {"Noise to Frequency", 7, false},
                           {"Noise to Frequency Scatter", 2, false},
                           {"Noise to Delay", 5, false},
                           {"Noise to Delay Scatter", 8, false},
                           {"Noise to Duration", 3, false},
                           {"Noise to Duration Scatter", 6, false},
                           {"Noise to Output Gain", 9, false},
                           {"Withdrawn 82", 1, false},
                           {"Withdrawn 83", 1, false},
                           {"Withdrawn 84", 1, false},
                           {"Withdrawn 85", 1, false},
                           {"Withdrawn 86", 1, false},
                           {"Withdrawn 87", 1, false},
                           {"Withdrawn 88", 1, false},
                           {"Withdrawn 89", 1, false},
                           {"Withdrawn 90", 1, false},
                           {"Withdrawn 91", 1, false},
                           {"Withdrawn 92", 1, false},
                           {"Withdrawn 93", 1, false},
                           {"Withdrawn 94", 1, false},
                           {"Withdrawn 95", 1, false},
                           {"Withdrawn 96", 1, false},
                           {"Withdrawn 97", 1, false},
                           {"Withdrawn 98", 1, false},
                           {"Withdrawn 99", 1, false},
                           {"Withdrawn 100", 1, false},
                           {"Withdrawn 101", 1, false},
                           {"Withdrawn 102", 1, false},
                           {"Withdrawn 103", 1, false},
                           {"Withdrawn 104", 1, false},
                           {"Withdrawn 105", 1, false},
                           {"Withdrawn 106", 1, false},
                           {"Withdrawn 107", 1, false},
                           {"Withdrawn 108", 1, false},
                           {"Withdrawn 109", 1, false},
                           {"Withdrawn 110", 1, false},
                           {"Withdrawn 111", 1, false},
                           {"Withdrawn 112", 1, false},
                           {"Withdrawn 113", 1, false},
                           {"Withdrawn 114", 1, false},
                           {"Withdrawn 115", 1, false},
                           {"Withdrawn 116", 1, false},
                           {"Withdrawn 117", 1, false},
                           {"Withdrawn 118", 1, false},
                           {"Withdrawn 119", 1, false},
                           {"Withdrawn 120", 1, false},
                           {"Withdrawn 121", 1, false},
                           {"Withdrawn 122", 1, false},
                           {"Withdrawn 123", 1, false},
                           {"Withdrawn 124", 1, false},
                           {"Withdrawn 125", 1, false},
                           {"Withdrawn 126", 1, false},
                           {"Withdrawn 127", 1, false},
                           {"Withdrawn 128", 1, false}};
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout GranularProcessor::createLayout()
{
    // Defaults = GranularVoice::Params defaults = completed
    // factory slot 0, devices 0..128 in panel order.
    GranularVoice::Params d;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    for (int i = 0; i < 129; ++i)
    {
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", i);
        p.emplace_back(
            floatParam(id, kDevs[i].name, 0.0f, kDevs[i].hi, kDevs[i].stepped ? 1.0f : 0.0f, d.d[(size_t) i]));
    }
    return {p.begin(), p.end()};
}

GranularProcessor::GranularProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjMemorySeedFactory();
    bjLog("processor ctor: end");
}

void GranularProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    bjLog("prepareToPlay");
    allNotesOff(true);
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    voice_.setSampleRate(sampleRate_);
    const size_t n = (size_t) std::max(1, samplesPerBlock);
    outLBuf_.assign(n, 0.0f);
    outRBuf_.assign(n, 0.0f);
}

GranularVoice::Params GranularProcessor::readParams() const
{
    GranularVoice::Params p;
    for (int i = 0; i < GranularVoice::kDevices; ++i)
    {
        p.d[(size_t) i] = dev(i);
    }
    p.bendSemis = pitchWheel_.load() * 2.0f;
    p.modWheel = modWheel_.load();
    return p;
}

void GranularProcessor::setDevRaw(int device, float raw)
{
    if (device < 0 || device >= 129)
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

void GranularProcessor::inputNoteOn(int note, float velocity)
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
    // Polyphonic granular: a voice per note (16).
    voice_.noteOn(note, velocity);
}

void GranularProcessor::inputNoteOff(int note)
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

void GranularProcessor::allNotesOff(bool soundOff)
{
    held_.clear();
    voice_.allNotesOff(soundOff);
}

void GranularProcessor::programChange(int program)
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

void GranularProcessor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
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

void GranularProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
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
            else if (msg.isController() && msg.getControllerNumber() == 1)
            {
                modWheel_.store(msg.getControllerValue() / 127.0f);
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

void GranularProcessor::handleBrightonMsg(int controller, int oper, int value)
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
    // All other seam triples (dispatch table values, memory
    // save, init constants) are covered by the 0x1002 diff
    // forward or are Brighton-internal.
}

juce::AudioProcessorEditor* GranularProcessor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<GranularEditor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void GranularProcessor::getStateInformation(juce::MemoryBlock& dest)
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

void GranularProcessor::setStateInformation(const void* data, int size)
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
    return new GranularProcessor();
}
