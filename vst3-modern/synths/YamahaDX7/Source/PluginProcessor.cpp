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

// Panel device names from brightonDX.c locations/algopanel
// tables in memory order: 6 operators x 20, 24 algorithm
// buttons, pitch range / glide / volume, tune button,
// algorithm picture. Ranges are the Brighton from/to values
// (buttons to 1.01, transpose 0..5 stepped); spares (type -1)
// carry junk floats up to 4.0 in factory memories, seeded
// verbatim, so their range covers the shipped values.
struct DevDef
{
    const char* name;
    float hi;
    bool stepped;
};
const DevDef kDevs[149] = {
    {"OP1 In Gain", 1, false},
    {"OP1 Tune", 1, false},
    {"OP1 Transpose", 5, true},
    {"OP1 Out Gain", 1, false},
    {"OP1 LFO", 1.01, false},
    {"OP1 Attack", 1, false},
    {"OP1 Decay", 1, false},
    {"OP1 Sustain", 1, false},
    {"OP1 Release", 1, false},
    {"OP1 Touch", 1, false},
    {"OP1 Pan", 1, false},
    {"OP1 IGC", 1.01, false},
    {"OP1 OGC", 1.01, false},
    {"OP1 L1", 1, false},
    {"OP1 Attack2", 1.01, false},
    {"OP1 L2", 1, false},
    {"OP1 Spare 1", 5, false},
    {"OP1 Spare 2", 5, false},
    {"OP1 Spare 3", 5, false},
    {"OP1 OP Picture", 1, false},
    {"OP2 In Gain", 1, false},
    {"OP2 Tune", 1, false},
    {"OP2 Transpose", 5, true},
    {"OP2 Out Gain", 1, false},
    {"OP2 LFO", 1.01, false},
    {"OP2 Attack", 1, false},
    {"OP2 Decay", 1, false},
    {"OP2 Sustain", 1, false},
    {"OP2 Release", 1, false},
    {"OP2 Touch", 1, false},
    {"OP2 Pan", 1, false},
    {"OP2 IGC", 1.01, false},
    {"OP2 OGC", 1.01, false},
    {"OP2 L1", 1, false},
    {"OP2 Attack2", 1.01, false},
    {"OP2 L2", 1, false},
    {"OP2 Spare 1", 5, false},
    {"OP2 Spare 2", 5, false},
    {"OP2 Spare 3", 5, false},
    {"OP2 OP Picture", 1, false},
    {"OP3 In Gain", 1, false},
    {"OP3 Tune", 1, false},
    {"OP3 Transpose", 5, true},
    {"OP3 Out Gain", 1, false},
    {"OP3 LFO", 1.01, false},
    {"OP3 Attack", 1, false},
    {"OP3 Decay", 1, false},
    {"OP3 Sustain", 1, false},
    {"OP3 Release", 1, false},
    {"OP3 Touch", 1, false},
    {"OP3 Pan", 1, false},
    {"OP3 IGC", 1.01, false},
    {"OP3 OGC", 1.01, false},
    {"OP3 L1", 1, false},
    {"OP3 Attack2", 1.01, false},
    {"OP3 L2", 1, false},
    {"OP3 Spare 1", 5, false},
    {"OP3 Spare 2", 5, false},
    {"OP3 Spare 3", 5, false},
    {"OP3 OP Picture", 1, false},
    {"OP4 In Gain", 1, false},
    {"OP4 Tune", 1, false},
    {"OP4 Transpose", 5, true},
    {"OP4 Out Gain", 1, false},
    {"OP4 LFO", 1.01, false},
    {"OP4 Attack", 1, false},
    {"OP4 Decay", 1, false},
    {"OP4 Sustain", 1, false},
    {"OP4 Release", 1, false},
    {"OP4 Touch", 1, false},
    {"OP4 Pan", 1, false},
    {"OP4 IGC", 1.01, false},
    {"OP4 OGC", 1.01, false},
    {"OP4 L1", 1, false},
    {"OP4 Attack2", 1.01, false},
    {"OP4 L2", 1, false},
    {"OP4 Spare 1", 5, false},
    {"OP4 Spare 2", 5, false},
    {"OP4 Spare 3", 5, false},
    {"OP4 OP Picture", 1, false},
    {"OP5 In Gain", 1, false},
    {"OP5 Tune", 1, false},
    {"OP5 Transpose", 5, true},
    {"OP5 Out Gain", 1, false},
    {"OP5 LFO", 1.01, false},
    {"OP5 Attack", 1, false},
    {"OP5 Decay", 1, false},
    {"OP5 Sustain", 1, false},
    {"OP5 Release", 1, false},
    {"OP5 Touch", 1, false},
    {"OP5 Pan", 1, false},
    {"OP5 IGC", 1.01, false},
    {"OP5 OGC", 1.01, false},
    {"OP5 L1", 1, false},
    {"OP5 Attack2", 1.01, false},
    {"OP5 L2", 1, false},
    {"OP5 Spare 1", 5, false},
    {"OP5 Spare 2", 5, false},
    {"OP5 Spare 3", 5, false},
    {"OP5 OP Picture", 1, false},
    {"OP6 In Gain", 1, false},
    {"OP6 Tune", 1, false},
    {"OP6 Transpose", 5, true},
    {"OP6 Out Gain", 1, false},
    {"OP6 LFO", 1.01, false},
    {"OP6 Attack", 1, false},
    {"OP6 Decay", 1, false},
    {"OP6 Sustain", 1, false},
    {"OP6 Release", 1, false},
    {"OP6 Touch", 1, false},
    {"OP6 Pan", 1, false},
    {"OP6 IGC", 1.01, false},
    {"OP6 OGC", 1.01, false},
    {"OP6 L1", 1, false},
    {"OP6 Attack2", 1.01, false},
    {"OP6 L2", 1, false},
    {"OP6 Spare 1", 5, false},
    {"OP6 Spare 2", 5, false},
    {"OP6 Spare 3", 5, false},
    {"OP6 OP Picture", 1, false},
    {"Algorithm 0", 1, true},
    {"Algorithm 1", 1, true},
    {"Algorithm 2", 1, true},
    {"Algorithm 3", 1, true},
    {"Algorithm 4", 1, true},
    {"Algorithm 5", 1, true},
    {"Algorithm 6", 1, true},
    {"Algorithm 7", 1, true},
    {"Algorithm 8", 1, true},
    {"Algorithm 9", 1, true},
    {"Algorithm 10", 1, true},
    {"Algorithm 11", 1, true},
    {"Algorithm 12", 1, true},
    {"Algorithm 13", 1, true},
    {"Algorithm 14", 1, true},
    {"Algorithm 15", 1, true},
    {"Algorithm 16", 1, true},
    {"Algorithm 17", 1, true},
    {"Algorithm 18", 1, true},
    {"Algorithm 19", 1, true},
    {"Algorithm 20", 1, true},
    {"Algorithm 21", 1, true},
    {"Algorithm 22", 1, true},
    {"Algorithm 23", 1, true},
    {"Pitch Range", 1, false},
    {"Glide", 1, false},
    {"Volume", 1, false},
    {"Tune Button", 1, false},
    {"Algorithm Picture", 1, false},
};
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout DxProcessor::createLayout()
{
    // Defaults = DxVoice::Params defaults =
    // dxConfigure startup programme dx0.mem, devices 0..148.
    DxVoice::Params d;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    for (int i = 0; i < 149; ++i)
    {
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", i);
        p.emplace_back(
            floatParam(id, kDevs[i].name, 0.0f, kDevs[i].hi, kDevs[i].stepped ? 1.0f : 0.0f, d.d[(size_t) i]));
    }
    return {p.begin(), p.end()};
}

DxProcessor::DxProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjMemorySeedFactory();
    bjLog("processor ctor: end");
}

void DxProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    bjLog("prepareToPlay");
    allNotesOff(true);
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    voice_.setSampleRate(sampleRate_);
    const size_t n = (size_t) std::max(1, samplesPerBlock);
    outLBuf_.assign(n, 0.0f);
    outRBuf_.assign(n, 0.0f);
}

DxVoice::Params DxProcessor::readParams() const
{
    DxVoice::Params p;
    for (int i = 0; i < DxVoice::kDevices; ++i)
    {
        p.d[(size_t) i] = dev(i);
    }
    // 126/99: midi_pitch = d144 * 24 semitones of wheel range.
    p.bendSemis = pitchWheel_.load() * dev(144) * 24.0f;
    p.cc1 = modWheel_.load();
    return p;
}

void DxProcessor::setDevRaw(int device, float raw)
{
    if (device < 0 || device >= 149)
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

void DxProcessor::inputNoteOn(int note, float velocity)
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
    // 32 polyphonic voices. Params first for programme apply.
    voice_.update(readParams());
    voice_.noteOn(note, velocity);
}

void DxProcessor::inputNoteOff(int note)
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

void DxProcessor::allNotesOff(bool soundOff)
{
    held_.clear();
    voice_.allNotesOff(soundOff);
}

void DxProcessor::programChange(int program)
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

void DxProcessor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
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

void DxProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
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
            else if (msg.isController() && msg.getControllerNumber() == 1)
            {
                modWheel_.store(msg.getControllerValue() / 127.0f);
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

void DxProcessor::handleBrightonMsg(int controller, int oper, int value)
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
    if (controller == 0xf00) // BRISTOL_EVENT_PITCH (joystick X)
    {
        pitchWheel_.store(((float) value - 8192.0f) / 8192.0f);
        return;
    }
    if (controller == 0x1003) // modwheel seam (CC1, 0..127)
    {
        if (oper == 1)
        {
            modWheel_.store((float) value / 127.0f);
        }
        return;
    }
    if (controller == 0x1001) // bristolMidiControl seam (CC1)
    {
        if (oper == 1)
        {
            modWheel_.store((float) value / 127.0f);
        }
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

juce::AudioProcessorEditor* DxProcessor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<DxEditor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void DxProcessor::getStateInformation(juce::MemoryBlock& dest)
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

void DxProcessor::setStateInformation(const void* data, int size)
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
    return new DxProcessor();
}
