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

// Panel device names from brightonHammondB3.c locations/opts
// tables in memory order: HammondB3 0..34, Opts 35..74,
// volume 75, leslie fast/slow 76. Stepped = Brighton
// stepped/button devices, raw integers (drawbars 0..8).
// Devices 28..34 and 67..74 are Bristol's withdrawn dummies
// (passthrough dispatch, NaN in factory .mem files).
struct DevDef
{
    const char* name;
    float hi;
    bool stepped;
};
const DevDef kDevs[77] = {{"Lower Drawbar 16", 8, true},
                          {"Lower Drawbar 5 1/3", 8, true},
                          {"Lower Drawbar 8", 8, true},
                          {"Lower Drawbar 4", 8, true},
                          {"Lower Drawbar 2 2/3", 8, true},
                          {"Lower Drawbar 2", 8, true},
                          {"Lower Drawbar 1 3/5", 8, true},
                          {"Lower Drawbar 1 1/3", 8, true},
                          {"Lower Drawbar 1", 8, true},
                          {"Upper Drawbar 16", 8, true},
                          {"Upper Drawbar 5 1/3", 8, true},
                          {"Upper Drawbar 8", 8, true},
                          {"Upper Drawbar 4", 8, true},
                          {"Upper Drawbar 2 2/3", 8, true},
                          {"Upper Drawbar 2", 8, true},
                          {"Upper Drawbar 1 3/5", 8, true},
                          {"Upper Drawbar 1 1/3", 8, true},
                          {"Upper Drawbar 1", 8, true},
                          {"Leslie", 1, true},
                          {"Reverb", 1, true},
                          {"VibraChorus", 6, true},
                          {"Bright", 1, true},
                          {"Perc 4", 1, true},
                          {"Perc 2 2/3", 1, true},
                          {"Perc Slow", 1, true},
                          {"Perc Soft", 1, true},
                          {"Bass Drawbar 16", 8, true},
                          {"Bass Drawbar 8", 8, true},
                          {"Dummy 28", 8, true},
                          {"Dummy 29", 8, true},
                          {"Dummy 30", 8, true},
                          {"Dummy 31", 8, true},
                          {"Dummy 32", 8, true},
                          {"Dummy 33", 8, true},
                          {"Dummy 34", 8, true},
                          {"Leslie Separate", 1, true},
                          {"Leslie Sync", 1, true},
                          {"Leslie NoBass", 1, true},
                          {"Leslie Break", 1, true},
                          {"Leslie X-Over", 1, false},
                          {"Leslie Inertia", 1, false},
                          {"Leslie HighFreq", 1, false},
                          {"Leslie HighDepth", 1, false},
                          {"Leslie HighPhase", 1, false},
                          {"Leslie Overdrive", 1, false},
                          {"Leslie LowFreq", 1, false},
                          {"Leslie LowDepth", 1, false},
                          {"Leslie LowPhase", 1, false},
                          {"VibraChorus Phase", 1, false},
                          {"VibraChorus LC", 1, false},
                          {"VibraChorus Depth", 1, false},
                          {"Perc Fast Decay", 1, false},
                          {"Perc Slow Decay", 1, false},
                          {"Perc Fast Attack", 1, false},
                          {"Perc Slow Attack", 1, false},
                          {"Preacher", 1, true},
                          {"Compression", 1, true},
                          {"Bright Form", 7, true},
                          {"Click", 1, false},
                          {"Leslie T Phase", 1, false},
                          {"Damping", 1, false},
                          {"VibraChorus PD", 1, false},
                          {"Reverb Decay", 1, false},
                          {"Reverb Drive", 1, false},
                          {"Reverb Crossover", 1, false},
                          {"Reverb Feedback", 1, false},
                          {"Reverb Wet", 1, false},
                          {"Dummy 67", 1, false},
                          {"Dummy 68", 1, false},
                          {"Dummy 69", 1, false},
                          {"Dummy 70", 1, false},
                          {"Dummy 71", 1, false},
                          {"Dummy 72", 1, false},
                          {"Dummy 73", 1, false},
                          {"Dummy 74", 1, false},
                          {"MasterVolume", 1, false},
                          {"Leslie Fast/Slow", 1, true}};
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout HammondB3Processor::createLayout()
{
    // Defaults = HammondB3Voice::Params defaults =
    // hammondB30.mem, devices 0..76 in memory order.
    HammondB3Voice::Params d;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    for (int i = 0; i < 77; ++i)
    {
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", i);
        p.emplace_back(
            floatParam(id, kDevs[i].name, 0.0f, kDevs[i].hi, kDevs[i].stepped ? 1.0f : 0.0f, d.d[(size_t) i]));
    }
    return {p.begin(), p.end()};
}

HammondB3Processor::HammondB3Processor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjMemorySeedFactory();
    // G44: preset names from the drawbars (memory 9..17 upper, 0..8 lower, 0..8)
    presets.setAutoName([](const float* v) {
        return bj::organName(bj::drawbarDigits(v, 9, 9, {2, 4, 3}), bj::drawbarDigits(v, 0, 9, {2, 4, 3}));
    });
    bjLog("processor ctor: end");
}

void HammondB3Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    bjLog("prepareToPlay");
    allNotesOff(true);
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    voice_.setSampleRate(sampleRate_);
    const size_t n = (size_t) std::max(1, samplesPerBlock);
    outLBuf_.assign(n, 0.0f);
    outRBuf_.assign(n, 0.0f);
}

HammondB3Voice::Params HammondB3Processor::readParams() const
{
    HammondB3Voice::Params p;
    for (int i = 0; i < HammondB3Voice::kDevices; ++i)
    {
        p.d[(size_t) i] = dev(i);
    }
    p.bendSemis = pitchWheel_.load() * 2.0f;
    p.modwheel = modWheel_.load();
    p.footPedal = footPedal_.load();
    return p;
}

void HammondB3Processor::setDevRaw(int device, float raw)
{
    if (device < 0 || device >= 77)
    {
        return;
    }
    if (!std::isfinite(raw))
    {
        return; // withdrawn dummies are NaN in factory files
    }
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", device);
    if (auto* par = apvts.getParameter(id))
    {
        par->setValueNotifyingHost(par->convertTo0to1(raw));
    }
}

// ------------------------------------------------------------------ notes

void HammondB3Processor::inputNoteOn(int manual, int note, float velocity)
{
    manual = manual ? 1 : 0;
    note = juce::jlimit(0, 127, note);
    bool found = false;
    for (auto& h : held_)
    {
        if (h.manual == manual && h.input == note)
        {
            h.velocity = velocity;
            h.released = false;
            found = true;
        }
    }
    if (!found)
    {
        held_.push_back({manual, note, velocity, false});
    }
    voice_.update(readParams());
    voice_.noteOn(manual, note, velocity);
}

void HammondB3Processor::inputNoteOff(int manual, int note)
{
    manual = manual ? 1 : 0;
    bool known = false;
    for (auto& h : held_)
    {
        if (h.manual == manual && h.input == note)
        {
            known = true;
            if (sustainPedal_[manual])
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
    held_.erase(std::remove_if(held_.begin(), held_.end(),
                               [manual, note](const HeldNote& h) { return h.manual == manual && h.input == note; }),
                held_.end());
    voice_.noteOff(manual, note); // pitch kept through release
}

void HammondB3Processor::allNotesOff(bool soundOff)
{
    held_.clear();
    voice_.allNotesOff(soundOff);
}

void HammondB3Processor::programChange(int program)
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

void HammondB3Processor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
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

void HammondB3Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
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
                inputNoteOn(n.manual, n.note, 0.9f);
            }
            else
            {
                inputNoteOff(n.manual, n.note);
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
                inputNoteOn(msg.getChannel() == 2 ? 1 : 0, msg.getNoteNumber(), msg.getFloatVelocity());
            }
            else if (msg.isNoteOff())
            {
                inputNoteOff(msg.getChannel() == 2 ? 1 : 0, msg.getNoteNumber());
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
            else if (msg.isController() && msg.getControllerNumber() == 4)
            {
                footPedal_.store(msg.getControllerValue() / 127.0f);
            }
            else if (msg.isController() && msg.getControllerNumber() == 64)
            {
                const int manual = msg.getChannel() == 2 ? 1 : 0;
                const bool pedal = msg.getControllerValue() >= 64;
                if (sustainPedal_[manual] && !pedal)
                {
                    sustainPedal_[manual] = false;
                    std::vector<int> gone;
                    for (auto& h : held_)
                    {
                        if (h.manual == manual && h.released)
                        {
                            gone.push_back(h.input);
                        }
                    }
                    for (int n : gone)
                    {
                        inputNoteOff(manual, n);
                    }
                }
                sustainPedal_[manual] = pedal;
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
            inputNoteOn(msg.getChannel() == 2 ? 1 : 0, msg.getNoteNumber(), msg.getFloatVelocity());
        }
        else if (msg.isNoteOff())
        {
            inputNoteOff(msg.getChannel() == 2 ? 1 : 0, msg.getNoteNumber());
        }
        else if (msg.isProgramChange())
        {
            programChange(msg.getProgramChangeNumber());
        }
    }
}

void HammondB3Processor::handleBrightonMsg(int controller, int oper, int value)
{
    if (syncingToGui)
    {
        return;
    }

    if (controller == 0xd00) // BRISTOL_EVENT_KEYON (panel keyboard)
    {
        std::lock_guard<std::mutex> lock(guiMutex_);
        guiNotes_.push_back({oper ? 1 : 0, value, true});
        return;
    }
    if (controller == 0xe00) // BRISTOL_EVENT_KEYOFF
    {
        std::lock_guard<std::mutex> lock(guiMutex_);
        guiNotes_.push_back({oper ? 1 : 0, value, false});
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

juce::AudioProcessorEditor* HammondB3Processor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<HammondB3Editor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void HammondB3Processor::getStateInformation(juce::MemoryBlock& dest)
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

void HammondB3Processor::setStateInformation(const void* data, int size)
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
    return new HammondB3Processor();
}
