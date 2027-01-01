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

// Panel device names from brightonSID.c locations table in
// memory order (devices 76..79 are the LFO waveform buttons
// the panel labels ???1..4: noise/tri/ramp/square; 110..114
// shadow the mods panel). Ranges are the Brighton from/to
// values (stepped ADSR/res/volume 0..15, transpose 0..24;
// Brisbane G42: the panel's buttons step 0/1, so views show On/Off).
struct DevDef
{
    const char* name;
    float hi;
    bool stepped;
};
const DevDef kDevs[118] = {
    {"V1-Noise", 1, true},
    {"V1-Tri", 1, true},
    {"V1-Ramp", 1, true},
    {"V1-Square", 1, true},
    {"V1-PW", 1, false},
    {"V1-Tune", 1, false},
    {"V1-Transpose", 24, true},
    {"V1-Glide", 1, false},
    {"V1-RM", 1, true},
    {"V1-3-1-Sync", 1, true},
    {"V1-Mute", 1, true},
    {"V1-Filt", 1, true},
    {"V1-Attack", 15, true},
    {"V1-Decay", 15, true},
    {"V1-Sustain", 15, true},
    {"V1-Release", 15, true},
    {"Spare 16", 15, true},
    {"Spare 17", 15, true},
    {"Spare 18", 15, true},
    {"Spare 19", 15, true},
    {"V2-Noise", 1, true},
    {"V2-Tri", 1, true},
    {"V2-Ramp", 1, true},
    {"V2-Square", 1, true},
    {"V2-PW", 1, false},
    {"V2-Tune", 1, false},
    {"V2-Transpose", 24, true},
    {"V2-Glide", 1, false},
    {"V2-RM-1-2", 1, true},
    {"V2-Sync", 1, true},
    {"V2-Mute", 1, true},
    {"V2-Filt", 1, true},
    {"V2-Attack", 15, true},
    {"V2-Decay", 15, true},
    {"V2-Sustain", 15, true},
    {"V2-Release", 15, true},
    {"Spare 36", 15, true},
    {"Spare 37", 15, true},
    {"Spare 38", 15, true},
    {"Spare 39", 15, true},
    {"V3-Noise", 1, true},
    {"V3-Tri", 1, true},
    {"V3-Ramp", 1, true},
    {"V3-Square", 1, true},
    {"V3-PW", 1, false},
    {"V3-Tune", 1, false},
    {"V3-Transpose", 24, true},
    {"V3-Glide", 1, false},
    {"V3-RM-2-3", 1, true},
    {"V3-Sync", 1, true},
    {"V3-Mute", 1, true},
    {"V3-Filt", 1, true},
    {"V3-Attack", 15, true},
    {"V3-Decay", 15, true},
    {"V3-Sustain", 15, true},
    {"V3-Release", 15, true},
    {"Spare 56", 15, true},
    {"Spare 57", 15, true},
    {"Spare 58", 15, true},
    {"Spare 59", 15, true},
    {"VCF-HP", 1, true},
    {"VCF-BP", 1, true},
    {"VCF-LP", 1, true},
    {"VCF-Cutoff", 1, false},
    {"VCF-Resonance", 15, true},
    {"VCF-Mix", 1, false},
    {"VCF-LPF24", 1, true},
    {"VCF-Multi", 1, true},
    {"MasterVolume", 15, true},
    {"Mode Mono", 1, true},
    {"Mode Poly1", 1, true},
    {"Mode Poly2", 1, true},
    {"Mode Arpeg1", 1, true},
    {"Mode Arpeg2", 1, true},
    {"LFO-Rate", 1, false},
    {"LFO-Depth", 1, false},
    {"LFO-Wave-Noise", 1, true},
    {"LFO-Wave-Tri", 1, true},
    {"LFO-Wave-Ramp", 1, true},
    {"LFO-Wave-Square", 1, true},
    {"LFO-PW-V1", 1, true},
    {"LFO-PW-V2", 1, true},
    {"LFO-PW-V3", 1, true},
    {"LFO-FM-V1", 1, true},
    {"LFO-FM-V2", 1, true},
    {"LFO-FM-V3", 1, true},
    {"LFO-FM-Filt", 1, true},
    {"LFO-F-Touch", 1, true},
    {"LFO-G-Touch", 1, true},
    {"Spare 89", 15, true},
    {"Spare 90", 15, true},
    {"Spare 91", 15, true},
    {"Spare 92", 15, true},
    {"Spare 93", 15, true},
    {"Spare 94", 15, true},
    {"ModEnv-FM-V1", 1, true},
    {"ModEnv-FM-V2", 1, true},
    {"ModEnv-FM-V3", 1, true},
    {"ModEnv-FM-Filt", 1, true},
    {"ModEnv-PW-V1", 1, true},
    {"ModEnv-PW-V2", 1, true},
    {"ModEnv-PW-V3", 1, true},
    {"ModEnv-Attack", 15, true},
    {"ModEnv-Sustain", 15, true},
    {"ModEnv-Decay", 15, true},
    {"ModEnv-Release", 15, true},
    {"ModEnv-Gain", 1, false},
    {"ModEnv-Touch", 1, true},
    {"Spare 108", 15, true},
    {"Memory Version", 15, true},
    {"ModWheel Shadow", 1, false},
    {"Mods Pitch Select", 1, true},
    {"Mods LFO Select", 1, true},
    {"Mods ENV Select", 1, true},
    {"Mods Centre Spring", 1, true},
    {"Arpeg-Rate", 1, false},
    {"Arpeg-Trig", 1, true},
    {"Arpeg-Scan", 1, true},
};
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout SidProcessor::createLayout()
{
    // Defaults = SidVoice::Params defaults =
    // sidConfigure startup programme sidney11.mem (after the
    // loadMemoryShim mode fix), devices 0..117.
    SidVoice::Params d;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    for (int i = 0; i < 118; ++i)
    {
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", i);
        p.emplace_back(
            floatParam(id, kDevs[i].name, 0.0f, kDevs[i].hi, kDevs[i].stepped ? 1.0f : 0.0f, d.d[(size_t) i]));
    }
    return {p.begin(), p.end()};
}

SidProcessor::SidProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjMemorySeedFactory();
    // G45 Save as: brightonSID.c's Save sets memory 109 = 1 (new key mode layout; 0 = old files, shifted on load)
    presets.setSaveFixup([](float* v) { v[109] = 1.0f; });
    // G45 strict Save as selftest: in Poly-1 the load copies voice 1 (0..15) onto voices 2 and 3 (sidVoiceShim gangs
    // them on the panel too); d110 is a withdrawn stepped scale (the load rounds it)
    presets.setStrictSaveTest(true);
    {
        juce::StringArray derived{"d110"};
        for (int i = 0; i < 16; ++i)
        {
            derived.add("d" + juce::String(20 + i));
            derived.add("d" + juce::String(40 + i));
        }
        presets.setSaveDerived(derived);
    }
    bjLog("processor ctor: end");
}

void SidProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    bjLog("prepareToPlay");
    allNotesOff(true);
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    voice_.setSampleRate(sampleRate_);
    const size_t n = (size_t) std::max(1, samplesPerBlock);
    outLBuf_.assign(n, 0.0f);
    outRBuf_.assign(n, 0.0f);
}

SidVoice::Params SidProcessor::readParams() const
{
    SidVoice::Params p;
    for (int i = 0; i < SidVoice::kDevices; ++i)
    {
        p.d[(size_t) i] = dev(i);
    }
    p.pitchWheel = pitchWheel_.load();
    p.cc1 = modWheel_.load();
    return p;
}

void SidProcessor::setDevRaw(int device, float raw)
{
    if (device < 0 || device >= 118)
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

void SidProcessor::inputNoteOn(int note, float velocity)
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
    // Params first for programme apply.
    voice_.update(readParams());
    voice_.noteOn(note, velocity);
}

void SidProcessor::inputNoteOff(int note)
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

void SidProcessor::allNotesOff(bool soundOff)
{
    held_.clear();
    voice_.allNotesOff(soundOff);
}

void SidProcessor::programChange(int program)
{
    // Memory recall: set the bank/location the panel save
    // button writes to, and load the slot if occupied.
    // Empty = FRE: nothing changes (Bristol loadMemory -1).
    // The brightonSID.c loadMemoryShim() transform is applied
    // exactly as the panel load path applies it: old-format
    // memories (device 109 == 0) have their key-mode buttons
    // shifted, and Poly1 (device 70 lit) gangs voice 1
    // parameters onto voices 2 and 3.
    bjSetMemoryLocation(program);
    std::vector<float> slots((size_t) BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE);
    std::vector<unsigned char> occupied((size_t) BJ_MEMORY_SLOTS);
    bjMemoryExport(slots.data(), occupied.data());
    if (program < 0 || program >= BJ_MEMORY_SLOTS || !occupied[(size_t) program])
    {
        return;
    }
    float v[BJ_MEMORY_ACTIVE];
    for (int i = 0; i < BJ_MEMORY_ACTIVE; ++i)
    {
        v[i] = slots[(size_t) program * BJ_MEMORY_ACTIVE + i];
    }
    if (v[109] == 0.0f)
    {
        const int mode = v[70] != 0 ? 0 : v[71] != 0 ? 1 : v[72] != 0 ? 2 : v[73] != 0 ? 3 : 0;
        for (int i = 69; i <= 73; ++i)
        {
            v[i] = (i == 69 + mode) ? 1.0f : 0.0f;
        }
    }
    if (v[70] != 0.0f)
    {
        for (int i = 0; i < 20; ++i)
        {
            v[i + 20] = v[i + 40] = v[i];
        }
    }
    for (int i = 0; i < BJ_MEMORY_ACTIVE; ++i)
    {
        // Bristol loadMemory skips out-of-range values (old
        // memories carry e.g. glide 16 on a 0..1 device);
        // the panel/engine keep their previous value.
        if (v[i] < 0.0f || v[i] > kDevs[i].hi)
        {
            continue;
        }
        setDevRaw(i, v[i]);
    }
}

void SidProcessor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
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

void SidProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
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

void SidProcessor::handleBrightonMsg(int controller, int oper, int value)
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

juce::AudioProcessorEditor* SidProcessor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<SidEditor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void SidProcessor::getStateInformation(juce::MemoryBlock& dest)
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

void SidProcessor::setStateInformation(const void* data, int size)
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
    return new SidProcessor();
}
