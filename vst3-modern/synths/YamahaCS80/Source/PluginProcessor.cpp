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

// Panel device names in brightonCS80.c memory order:
// CH-I 0..25, CH-II 26..51, globals 52..79, opts 80..111,
// global opts 112..132, mods 133..144, tune/volume 145/146.
// Ranges are the Brighton from/to values (sub wave and
// transposes stepped 0..5). Devices Bristol dispatched to
// the dummy 126/101 are completed - see cs80_voice.h.
struct DevDef
{
    const char* name;
    float hi;
    bool stepped;
};
const DevDef kDevs[147] = {{"CH-I PWM LFO Speed", 1, false},
                           {"CH-I PWM Depth", 1, false},
                           {"CH-I Pulse Width", 1, false},
                           {"CH-I Square On", 1, false},
                           {"CH-I Ramp On", 1, false},
                           {"CH-I Noise Level", 1, false},
                           {"CH-I HPF Cutoff", 1, false},
                           {"CH-I HPF Resonance", 1, false},
                           {"CH-I LPF Cutoff", 1, false},
                           {"CH-I LPF Resonance", 1, false},
                           {"CH-I Filter Env IL", 1, false},
                           {"CH-I Filter Env AL", 1, false},
                           {"CH-I Filter Env Attack", 1, false},
                           {"CH-I Filter Env Decay", 1, false},
                           {"CH-I Filter Env Release", 1, false},
                           {"CH-I Filter Level", 1, false},
                           {"CH-I Sine Level", 1, false},
                           {"CH-I Amp Attack", 1, false},
                           {"CH-I Amp Decay", 1, false},
                           {"CH-I Amp Sustain", 1, false},
                           {"CH-I Amp Release", 1, false},
                           {"CH-I Amp Gain", 1, false},
                           {"CH-I Brilliance Initial", 1, false},
                           {"CH-I Level Initial", 1, false},
                           {"CH-I Brilliance After", 1, false},
                           {"CH-I Level After", 1, false},
                           {"CH-II PWM LFO Speed", 1, false},
                           {"CH-II PWM Depth", 1, false},
                           {"CH-II Pulse Width", 1, false},
                           {"CH-II Square On", 1, false},
                           {"CH-II Ramp On", 1, false},
                           {"CH-II Noise Level", 1, false},
                           {"CH-II HPF Cutoff", 1, false},
                           {"CH-II HPF Resonance", 1, false},
                           {"CH-II LPF Cutoff", 1, false},
                           {"CH-II LPF Resonance", 1, false},
                           {"CH-II Filter Env IL", 1, false},
                           {"CH-II Filter Env AL", 1, false},
                           {"CH-II Filter Env Attack", 1, false},
                           {"CH-II Filter Env Decay", 1, false},
                           {"CH-II Filter Env Release", 1, false},
                           {"CH-II Filter Level", 1, false},
                           {"CH-II Sine Level", 1, false},
                           {"CH-II Amp Attack", 1, false},
                           {"CH-II Amp Decay", 1, false},
                           {"CH-II Amp Sustain", 1, false},
                           {"CH-II Amp Release", 1, false},
                           {"CH-II Amp Gain", 1, false},
                           {"CH-II Brilliance Initial", 1, false},
                           {"CH-II Level Initial", 1, false},
                           {"CH-II Brilliance After", 1, false},
                           {"CH-II Level After", 1, false},
                           {"CH-II Detune", 1, false},
                           {"Ring Attack", 1, false},
                           {"Ring Decay", 1, false},
                           {"Ring Depth", 1, false},
                           {"Ring Speed", 1, false},
                           {"Ring Mod", 1, false},
                           {"Sub Wave", 5, true},
                           {"Sub Speed", 1, false},
                           {"Sub to VCO", 1, false},
                           {"Sub to VCF", 1, false},
                           {"Sub to VCA", 1, false},
                           {"Transpose I", 5, true},
                           {"Transpose II", 5, true},
                           {"Glide Time", 1, false},
                           {"Bend Range", 1, false},
                           {"Mod Wheel Depth", 1, false},
                           {"Aftertouch Amount", 1, false},
                           {"Channel Mix", 1, false},
                           {"Overall Brilliance", 1, false},
                           {"Resonance Scale", 1, false},
                           {"Touch Pitch", 1, false},
                           {"Touch Speed", 1, false},
                           {"Touch VCO", 1, false},
                           {"Touch VCF", 1, false},
                           {"Key Brilliance Low", 1, false},
                           {"Key Brilliance High", 1, false},
                           {"Key Level Low", 1, false},
                           {"Key Level High", 1, false},
                           {"CH-I Square Level", 1, false},
                           {"CH-I Ramp Level", 1, false},
                           {"CH-I Brilliance'", 1, false},
                           {"CH-I Brilliance''", 1, false},
                           {"CH-I Filter Brilliance", 1, false},
                           {"CH-I Pan", 1, false},
                           {"CH-I Env Gain", 1, false},
                           {"CH-I Nudge", 1, false},
                           {"CH-I Env2 to LPF", 1, false},
                           {"CH-I Glide Rate", 1, false},
                           {"CH-I Velocity to Filter", 1, false},
                           {"CH-I Amp Env to VCO", 1, false},
                           {"CH-I Filter Key Track", 1, false},
                           {"CH-I PWM LFO Sync", 1, false},
                           {"CH-I Noise Pink", 1, false},
                           {"CH-I Osc Gain", 1, false},
                           {"CH-II Square Level", 1, false},
                           {"CH-II Ramp Level", 1, false},
                           {"CH-II Brilliance'", 1, false},
                           {"CH-II Brilliance''", 1, false},
                           {"CH-II Filter Brilliance", 1, false},
                           {"CH-II Pan", 1, false},
                           {"CH-II Env Gain", 1, false},
                           {"CH-II Nudge", 1, false},
                           {"CH-II Env2 to LPF", 1, false},
                           {"CH-II Glide Rate", 1, false},
                           {"CH-II Velocity to Filter", 1, false},
                           {"CH-II Amp Env to VCO", 1, false},
                           {"CH-II Filter Key Track", 1, false},
                           {"CH-II PWM LFO Sync", 1, false},
                           {"CH-II Noise Pink", 1, false},
                           {"CH-II Osc Gain", 1, false},
                           {"Global Detune", 1, false},
                           {"LFO Key Sync", 1, false},
                           {"Noise Multi", 1, false},
                           {"LFO Multi", 1, false},
                           {"Global Nudge", 1, false},
                           {"Nudge Depth", 1, false},
                           {"Layer I On", 1, false},
                           {"Layer II On", 1, false},
                           {"Ring On", 1, false},
                           {"Sub Osc On", 1, false},
                           {"Stereo Width", 1, false},
                           {"Master Trim", 1, false},
                           {"Bend Curve", 1, false},
                           {"Velocity Curve", 1, false},
                           {"Pressure Curve", 1, false},
                           {"Layer Balance Trim", 1, false},
                           {"HPF LPF Link", 1, false},
                           {"Env Retrigger", 1, false},
                           {"Legato", 1, false},
                           {"Mono Poly", 1, false},
                           {"Panel Tune Trim", 1, false},
                           {"Exp Wah Boost", 1, false},
                           {"Release Scale", 1, false},
                           {"Attack Scale", 1, false},
                           {"Trem Chorus Speed", 1, false},
                           {"Trem Chorus Depth", 1, false},
                           {"Sustain Switch", 1, false},
                           {"Layer Select", 1, false},
                           {"Glide Switch", 1, false},
                           {"Portamento Switch", 1, false},
                           {"Tremolo On", 1, false},
                           {"Chorus On", 1, false},
                           {"Trem Chorus Master", 1, false},
                           {"Tune", 1, false},
                           {"Volume", 1, false}};
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout Cs80Processor::createLayout()
{
    // Defaults = Cs80Voice::Params defaults =
    // completed sounding startup patch, devices 0..146.
    Cs80Voice::Params d;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    for (int i = 0; i < 147; ++i)
    {
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", i);
        p.emplace_back(
            floatParam(id, kDevs[i].name, 0.0f, kDevs[i].hi, kDevs[i].stepped ? 1.0f : 0.0f, d.d[(size_t) i]));
    }
    return {p.begin(), p.end()};
}

Cs80Processor::Cs80Processor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjMemorySeedFactory();
    bjLog("processor ctor: end");
}

void Cs80Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    bjLog("prepareToPlay");
    allNotesOff(true);
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    voice_.setSampleRate(sampleRate_);
    const size_t n = (size_t) std::max(1, samplesPerBlock);
    outLBuf_.assign(n, 0.0f);
    outRBuf_.assign(n, 0.0f);
}

Cs80Voice::Params Cs80Processor::readParams() const
{
    Cs80Voice::Params p;
    for (int i = 0; i < Cs80Voice::kDevices; ++i)
    {
        p.d[(size_t) i] = dev(i);
    }
    // Bend range device 66 (completed): 1..12 semitones.
    // Ribbon (panel device 179) arrives as pitch wheel too.
    p.bendSemis = pitchWheel_.load() * (1.0f + dev(66) * 11.0f);
    p.modWheel = modWheel_.load();
    p.pressure = pressure_.load();
    return p;
}

void Cs80Processor::setDevRaw(int device, float raw)
{
    if (device < 0 || device >= 147)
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

void Cs80Processor::inputNoteOn(int note, float velocity)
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
    // 8 voices x 2 layers. Params first for programme apply.
    voice_.update(readParams());
    voice_.noteOn(note, velocity);
}

void Cs80Processor::inputNoteOff(int note)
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

void Cs80Processor::allNotesOff(bool soundOff)
{
    held_.clear();
    voice_.allNotesOff(soundOff);
}

void Cs80Processor::programChange(int program)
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

void Cs80Processor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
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

void Cs80Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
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
            else if (msg.isChannelPressure())
            {
                pressure_.store(msg.getChannelPressureValue() / 127.0f);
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

void Cs80Processor::handleBrightonMsg(int controller, int oper, int value)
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

juce::AudioProcessorEditor* Cs80Processor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<Cs80Editor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void Cs80Processor::getStateInformation(juce::MemoryBlock& dest)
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

void Cs80Processor::setStateInformation(const void* data, int size)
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
    return new Cs80Processor();
}
