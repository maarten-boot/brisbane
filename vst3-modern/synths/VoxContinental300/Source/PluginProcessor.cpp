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

// Panel devices in memory order (brightonVoxM2.c). d22 is
// the panel-switch rocker (GUI only, no parameter). Stepped
// = Brighton drawbar/button devices, raw integers.
struct DevDef
{
    const char* name;
    float hi;
    bool stepped;
};
const DevDef kDevs[37] = {
    {"Lower 8", 8, true},          {"Lower 4", 8, true},
    {"Lower 2", 8, true},          {"Lower IV", 8, true},
    {"Lower Flute", 8, true},      {"Lower Reed", 8, true},
    {"Upper 16", 8, true},         {"Upper 8", 8, true},
    {"Upper 4", 8, true},          {"Upper II", 8, true},
    {"Upper III", 8, true},        {"Upper Flute", 8, true},
    {"Upper Reed", 8, true},       {"Bass Flute", 8, true},
    {"Bass Reed", 8, true},        {"Perc I", 1, true},
    {"Perc II", 1, true},          {"Perc Long", 1, true},
    {"Perc Soft", 1, true},        {"Bass Harmonics", 1, true},
    {"Bass Sustain", 1, false},    {"Vibrato", 1, true},
    {"Panel Switch", 1, true},     {"Volume", 1, false},
    {"Vibrato Speed", 1, false},   {"Vibrato Depth", 1, false},
    {"Vibra Chorus", 1, true},     {"Perc Decay Short", 1, false},
    {"Perc Decay Long", 1, false}, {"Perc Gain Soft", 1, false},
    {"Perc Gain Loud", 1, false},  {"Reverb Dummy 31", 1, false},
    {"Reverb Dummy 32", 1, false}, {"Reverb Dummy 33", 1, false},
    {"Dummy 34", 1, true},         {"Dummy 35", 1, true},
    {"Dummy 36", 1, true},
};
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout VoxM2Processor::createLayout()
{
    VoxM2Voice::Params d;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    for (int i = 0; i < 37; ++i)
    {
        if (i == 22)
        {
            continue; // panel switch: GUI only
        }
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", i);
        p.emplace_back(
            floatParam(id, kDevs[i].name, 0.0f, kDevs[i].hi, kDevs[i].stepped ? 1.0f : 0.0f, d.d[(size_t) i]));
    }
    return {p.begin(), p.end()};
}

VoxM2Processor::VoxM2Processor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjMemorySeedFactory();
    // G44: preset names from the drawbars (memory 6..12 upper: 16' 8' 4', II III, flute reed; 0..5 lower:
    // 8' 4' 2' IV, flute reed)
    presets.setAutoName([](const float* v) {
        return bj::organName(bj::drawbarDigits(v, 6, 7, {3, 2, 2}), bj::drawbarDigits(v, 0, 6, {4, 2}));
    });
    bjLog("processor ctor: end");
}

void VoxM2Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    bjLog("prepareToPlay");
    allNotesOff(-1, true);
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    voice_.setSampleRate(sampleRate_);
    const size_t n = (size_t) std::max(1, samplesPerBlock);
    outLBuf_.assign(n, 0.0f);
    outRBuf_.assign(n, 0.0f);
}

VoxM2Voice::Params VoxM2Processor::readParams()
{
    VoxM2Voice::Params p;
    for (int i = 0; i < VoxM2Voice::kDevices; ++i)
    {
        if (i != 22)
        {
            p.d[(size_t) i] = dev(i);
        }
    }
    // Emulate brightonVoxM2.c dispatch order for the perc
    // env registers, in device order (memFix order on a
    // memory load): Perc-L toggle sends selected decay/4,
    // Perc-S toggle sends selected gain, Volume dispatch
    // overwrites env decay with the volume value. The Vars
    // perc knobs d27..d30 dispatch to the DCA (ignored), so
    // they only take effect at the next Perc-L/S toggle.
    if (p.d[17] != lastPercL_)
    {
        lastPercL_ = p.d[17];
        percDecay_ = (p.d[17] > 0.5f ? p.d[28] : p.d[27]) * 0.25f;
    }
    if (p.d[18] != lastPercS_)
    {
        lastPercS_ = p.d[18];
        percGain_ = p.d[18] > 0.5f ? p.d[29] : p.d[30];
    }
    if (std::abs(p.d[23] - lastVolume_) > 0.000001f)
    {
        lastVolume_ = p.d[23];
        percDecay_ = p.d[23];
    }
    p.percDecay = percDecay_;
    p.percGain = percGain_;
    p.bendSemis[0] = pitchWheel_[0].load() * 2.0f;
    p.bendSemis[1] = pitchWheel_[1].load() * 2.0f;
    return p;
}

void VoxM2Processor::setDevRaw(int device, float raw)
{
    if (device < 0 || device >= 37 || device == 22)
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

void VoxM2Processor::inputNoteOn(int manual, int note, float velocity)
{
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

void VoxM2Processor::inputNoteOff(int manual, int note)
{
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
                               [&](const HeldNote& h) { return h.manual == manual && h.input == note; }),
                held_.end());
    voice_.noteOff(manual, note);
}

void VoxM2Processor::allNotesOff(int manual, bool soundOff)
{
    if (manual < 0)
    {
        held_.clear();
    }
    else
    {
        held_.erase(std::remove_if(held_.begin(), held_.end(), [&](const HeldNote& h) { return h.manual == manual; }),
                    held_.end());
    }
    voice_.allNotesOff(manual, soundOff);
}

void VoxM2Processor::programChange(int program)
{
    bjSetMemoryLocation(program);
    std::vector<float> slots((size_t) BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE);
    std::vector<unsigned char> occupied((size_t) BJ_MEMORY_SLOTS);
    bjMemoryExport(slots.data(), occupied.data());
    if (program < 0 || program >= BJ_MEMORY_SLOTS || !occupied[(size_t) program])
    {
        return; // FRE: nothing changes
    }
    for (int i = 0; i < BJ_MEMORY_ACTIVE; ++i)
    {
        setDevRaw(i, slots[(size_t) program * BJ_MEMORY_ACTIVE + i]);
    }
}

void VoxM2Processor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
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

void VoxM2Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const int numSamples = buffer.getNumSamples();
    uiKeys.merge(midi, numSamples); // P4.7: notes from the on-screen keyboard
    // Perc env register dispatch must be observed even when
    // idle (toggle on+off between notes still loads decay).
    (void) readParams();
    if (panic_.exchange(false))
    {
        allNotesOff(-1, true);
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
                inputNoteOn(n.manual, n.note, 100.0f / 127.0f);
            }
            else
            {
                inputNoteOff(n.manual, n.note);
            }
        }
    }
    auto handle = [this](const juce::MidiMessage& msg) {
        const int ch = msg.getChannel(); // 1 lower, 2 upper
        const int manual = ch == 2 ? 1 : 0;
        if (msg.isNoteOn())
        {
            if (ch == 1 || ch == 2)
            {
                inputNoteOn(manual, msg.getNoteNumber(), msg.getFloatVelocity());
            }
        }
        else if (msg.isNoteOff())
        {
            if (ch == 1 || ch == 2)
            {
                inputNoteOff(manual, msg.getNoteNumber());
            }
        }
        else if (msg.isPitchWheel() && (ch == 1 || ch == 2))
        {
            pitchWheel_[manual].store(((float) msg.getPitchWheelValue() - 8192.0f) / 8192.0f);
        }
        else if (msg.isProgramChange())
        {
            programChange(msg.getProgramChangeNumber());
        }
        else if (msg.isController() && msg.getControllerNumber() == 64 && (ch == 1 || ch == 2))
        {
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
        else if (msg.isAllNotesOff() && (ch == 1 || ch == 2))
        {
            allNotesOff(manual, false);
        }
        else if (msg.isAllSoundOff() && (ch == 1 || ch == 2))
        {
            allNotesOff(manual, true);
        }
    };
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
            handle((*midiIt).getMessage());
            ++midiIt;
            progressed = true;
        }
        if (!progressed && nextEvent == pos)
        {
            break;
        }
    }
    for (; midiIt != midi.end(); ++midiIt)
    {
        handle((*midiIt).getMessage());
    }
}

void VoxM2Processor::handleBrightonMsg(int controller, int oper, int value)
{
    if (syncingToGui)
    {
        return;
    }
    // Shim encodes the Bristol channel (sid 0 = lower,
    // sid2 1 = upper) in the high half for engine/keyboard
    // messages forwarded through bristolMidiSendMsg.
    const int chan = controller >> 16;
    const int ctrl = controller & 0xffff;
    if (ctrl == 0xd00) // BRISTOL_EVENT_KEYON (panel keyboard/pedal)
    {
        std::lock_guard<std::mutex> lock(guiMutex_);
        guiNotes_.push_back({chan == 1 ? 1 : 0, value, true});
        return;
    }
    if (ctrl == 0xe00) // BRISTOL_EVENT_KEYOFF
    {
        std::lock_guard<std::mutex> lock(guiMutex_);
        guiNotes_.push_back({chan == 1 ? 1 : 0, value, false});
        return;
    }
    if (controller == 0x1002) // mem.param diff: oper=device
    {
        setDevRaw(oper, (float) value / 1000000.0f);
        return;
    }
    // Dispatch triples are covered by the 0x1002 diff.
}

juce::AudioProcessorEditor* VoxM2Processor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<VoxM2Editor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void VoxM2Processor::getStateInformation(juce::MemoryBlock& dest)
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

void VoxM2Processor::setStateInformation(const void* data, int size)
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
    return new VoxM2Processor();
}
