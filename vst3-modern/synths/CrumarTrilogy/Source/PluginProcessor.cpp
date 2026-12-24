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

// Panel device names from brightonTrilogy.c locations tables
// in memory order: main 0..34, withdrawn dummies 35..46,
// Options 47..65 (names from brightonStratus.c dispatch
// comments), envelope shadows 66..69 (Mods sliders).
struct DevDef
{
    const char* name;
    float hi;
    bool stepped;
};
const DevDef kDevs[70] = {
    {"Organ-2'", 1, false},
    {"Organ-4'", 1, false},
    {"Organ-8'", 1, false},
    {"Organ-15'", 1, false},
    {"Filter-Env", 1, false},
    {"Filter-Cutoff", 1, false},
    {"Filter-Res", 1, false},
    {"Filter-Pedal", 1.01f, true},
    {"Glide-Amout", 1, false},
    {"Glide-Speed", 1, false},
    {"Glide-Multi", 1.01f, true},
    {"Glide-Dir", 3, true},
    {"Osc1-Tuning", 1, false},
    {"Osc1-Sync", 1, true},
    {"Osc1-Octave", 12, true},
    {"Osc2-Trill", 1, true},
    {"Osc2-Octave", 12, true},
    {"Osc2-Tuning", 1, false},
    {"LFO-Routing", 1, false},
    {"LFO-Muli", 1.01f, true},
    {"LFO-Waveform", 3, true},
    {"Mix-Synth", 1, false},
    {"Mix-Organ", 1, false},
    {"Mix-String", 1, false},
    {"String-footage", 1, false},
    {"String-Timbre", 1, false},
    {"String-Attack", 1, false},
    {"String-Decay", 1, false},
    {"Osc-Waveform", 1, false},
    {"Osc-WaveAlt", 1.01f, true},
    {"Osc-WaveLegato", 1.01f, true},
    {"LFO-Rate", 1, false},
    {"LFO-Attack", 1, false},
    {"LFO-Delay", 1, false},
    {"LFO-Depth", 1, false},
    {"Dummy 35", 1, false},
    {"Dummy 36", 1, false},
    {"Dummy 37", 1, false},
    {"Dummy 38", 1, false},
    {"Dummy 39", 1, false},
    {"Dummy 40", 1, false},
    {"Dummy 41", 1, false},
    {"Dummy 42", 1, false},
    {"Dummy 43", 1, false},
    {"Dummy 44", 1, false},
    {"Dummy 45", 1, false},
    {"Dummy 46", 1, false},
    {"Master Volume", 1, false},
    {"Organ Pan", 1, false},
    {"Organ Waveform", 1, false},
    {"Organ Space", 1, false},
    {"Organ Mod", 1, false},
    {"Synth Harmonics", 1, false},
    {"Organ Env Click", 1, true},
    {"Organ Tuning", 1, false},
    {"Synth Pan", 1, false},
    {"Synth Tuning", 1, false},
    {"Osc2 Harmonics", 1, false},
    {"Env Touch", 1, true},
    {"Filter Type", 4, true},
    {"Filter Tracking", 1, false},
    {"String Pan", 1, false},
    {"String Harmonics", 1, false},
    {"String Space", 1, false},
    {"String Mod", 1, false},
    {"String Waveform", 1, false},
    {"Attack", 1, false},
    {"Decay", 1, false},
    {"Sustain", 1, false},
    {"Release", 1, false},
};
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout TrilogyProcessor::createLayout()
{
    // Defaults = trilogyvoice::Params defaults =
    // trilogy11.mem, devices 0..69 in memory order.
    trilogyvoice::Params d;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    for (int i = 0; i < 70; ++i)
    {
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", i);
        p.emplace_back(
            floatParam(id, kDevs[i].name, 0.0f, kDevs[i].hi, kDevs[i].stepped ? 1.0f : 0.0f, d.d[(size_t) i]));
    }
    return {p.begin(), p.end()};
}

TrilogyProcessor::TrilogyProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjMemorySeedFactory();
    bjLog("processor ctor: end");
}

void TrilogyProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    bjLog("prepareToPlay");
    allNotesOff(true);
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    voice_->setSampleRate(sampleRate_);
    const size_t n = (size_t) std::max(1, samplesPerBlock);
    outLBuf_.assign(n, 0.0f);
    outRBuf_.assign(n, 0.0f);
}

trilogyvoice::Params TrilogyProcessor::readParams() const
{
    trilogyvoice::Params p;
    for (int i = 0; i < trilogyvoice::Params::kDevices; ++i)
    {
        p.d[(size_t) i] = dev(i);
    }
    p.bendSemis = pitchWheel_.load() * 2.0f;
    p.modWheel = modWheel_.load();
    p.expression = expression_.load();
    return p;
}

void TrilogyProcessor::setDevRaw(int device, float raw)
{
    if (device < 0 || device >= 70)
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

void TrilogyProcessor::inputNoteOn(int note, float velocity)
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
    // Synth section 6 voices + organ/string divider section.
    voice_->noteOn(note, velocity);
}

void TrilogyProcessor::inputNoteOff(int note)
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
    voice_->noteOff(note); // pitch kept through release
}

void TrilogyProcessor::allNotesOff(bool soundOff)
{
    held_.clear();
    voice_->allNotesOff(soundOff);
}

void TrilogyProcessor::programChange(int program)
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

void TrilogyProcessor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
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
    if (voice_->isActive())
    {
        voice_->update(readParams());
        voice_->render(num, outLBuf_.data(), outRBuf_.data());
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

void TrilogyProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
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
            else if (msg.isController() && msg.getControllerNumber() == 11)
            {
                expression_.store(msg.getControllerValue() / 127.0f);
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

void TrilogyProcessor::handleBrightonMsg(int controller, int oper, int value)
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
        pitchWheel_.store(((float) value / 16383.0f) * 2.0f - 1.0f);
        return;
    }
    if (controller == 0x1003) // joystick Y = CC1 mod wheel
    {
        modWheel_.store((float) value / 127.0f);
        return;
    }
    if (controller == 0x1002) // shim mem.param diff forward:
    {                         // operator = device index,
                              // value = raw * 1000000
        setDevRaw(oper, (float) value / 1000000.0f);
        return;
    }
    // All other seam triples (dispatch table values, memory
    // save, init constants, MIDI channel buttons) are covered
    // by the 0x1002 diff forward or are Brighton-internal.
}

juce::AudioProcessorEditor* TrilogyProcessor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<TrilogyEditor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void TrilogyProcessor::getStateInformation(juce::MemoryBlock& dest)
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

void TrilogyProcessor::setStateInformation(const void* data, int size)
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
    return new TrilogyProcessor();
}
