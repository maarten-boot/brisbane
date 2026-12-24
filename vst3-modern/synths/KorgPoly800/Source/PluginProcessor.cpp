/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BjEditorHost.h" // P4.7 (S-V19): Classic | Simple views
#include "BjLog.h"
#include <algorithm>
#include <cmath>

namespace {
juce::AudioParameterFloat* floatParam(const char* id, const char* name, float def, float hi = 1.0f)
{
    return new juce::AudioParameterFloat(juce::ParameterID{id, 1}, name, juce::NormalisableRange<float>(0.0f, hi), def);
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout Poly800Processor::createLayout()
{
    // Defaults = poly80011.mem (kDefaultParams), parameters
    // 11..88 in brightonPoly800.c index order, plus Mods devices.
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    for (const auto& d : poly800::kParamDefs)
    {
        p.emplace_back(floatParam(d.id, d.name, poly800::kDefaultParams[d.index]));
    }
    p.emplace_back(floatParam("masterVolume", "Master Volume", 0.822646f));
    p.emplace_back(floatParam("masterTuning", "Master Tuning", 0.5f));
    p.emplace_back(floatParam("bendDepth", "Bend Depth (slider)", 2.0f, 11.0f));
    return {p.begin(), p.end()};
}

Poly800Processor::Poly800Processor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjLog("processor ctor: end");
}

void Poly800Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    bjLog("prepareToPlay");
    allNotesOff(true);
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    engine_.setSampleRate(sampleRate_);
    chorus_.prepare(sampleRate_);
    const size_t n = (size_t) std::max(1, samplesPerBlock);
    monoBuf_.assign(n, 0.0f);
    outLBuf_.assign(n, 0.0f);
    outRBuf_.assign(n, 0.0f);
}

poly800::Params Poly800Processor::readParams() const
{
    poly800::Params par;
    for (const auto& d : poly800::kParamDefs)
    {
        par.p[d.index] = rawParam(d.id);
    }
    par.volume = rawParam("masterVolume");
    par.tune = rawParam("masterTuning");
    par.bendSteps = rawParam("bendDepth");
    return par;
}

void Poly800Processor::setParamByIndex(int index, float v01)
{
    for (const auto& d : poly800::kParamDefs)
    {
        if (d.index == index)
        {
            if (auto* par = apvts.getParameter(d.id))
            {
                par->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, v01));
            }
            return;
        }
    }
}

void Poly800Processor::loadMemorySlot(int slot)
{
    // MIDI program change (midiCallback, DE87 ProgEnable):
    // loadMemoryShim(slot); empty slot = FRE, nothing changes.
    if (slot < 0 || slot >= BJ_MEMORY_SLOTS)
    {
        return;
    }
    std::vector<float> slots((size_t) BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE);
    std::vector<unsigned char> occupied((size_t) BJ_MEMORY_SLOTS);
    bjMemoryExport(slots.data(), occupied.data());
    if (!occupied[(size_t) slot])
    {
        return;
    }
    const float* mem = &slots[(size_t) slot * BJ_MEMORY_ACTIVE];
    for (const auto& d : poly800::kParamDefs)
    {
        setParamByIndex(d.index, mem[d.index]);
    }
}

// ---------------------------------------------------------------- notes

void Poly800Processor::inputNoteOn(int note, float velocity)
{
    note = juce::jlimit(0, 127, note);
    const bool dbl = readParams().doubleMode();
    std::vector<int> expanded;
    if (chordLearn_.load())
    {
        std::lock_guard<std::mutex> lock(chordMutex_);
        if (chordBase_ < 0)
        {
            chordBase_ = note;
            chordIntervals_.clear();
        }
        if ((int) chordIntervals_.size() < 8)
        {
            chordIntervals_.push_back(note - chordBase_);
        }
        if ((int) chordIntervals_.size() >= 8)
        {
            chordLearn_.store(false); // BRISTOL_CHORD_MAX reached
        }
        expanded = {note};
    }
    else if (chordEnable_.load())
    {
        std::lock_guard<std::mutex> lock(chordMutex_);
        if (!chordIntervals_.empty())
        {
            for (int iv : chordIntervals_)
            {
                expanded.push_back(juce::jlimit(0, 127, note + iv));
            }
        }
        else
        {
            expanded = {note};
        }
    }
    else
    {
        expanded = {note};
    }

    bool found = false;
    for (auto& h : held_)
    {
        if (h.input == note)
        {
            h.expanded = expanded;
            h.released = false;
            found = true;
        }
    }
    if (!found)
    {
        held_.push_back({note, expanded, false});
    }
    for (int n : expanded)
    {
        engine_.noteOn(n, velocity, dbl);
    }
}

void Poly800Processor::inputNoteOff(int note)
{
    if (holdMode_.load())
    {
        return; // BRISTOL_HOLD: note-offs ignored while Hold on
    }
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
    std::vector<int> expanded;
    held_.erase(std::remove_if(held_.begin(), held_.end(),
                               [&](const HeldNote& h) {
                                   if (h.input == note)
                                   {
                                       expanded = h.expanded;
                                   }
                                   return h.input == note;
                               }),
                held_.end());
    for (int n : expanded)
    {
        engine_.noteOff(n);
    }
}

void Poly800Processor::releaseHeldNotes()
{
    std::vector<HeldNote> gone;
    held_.erase(std::remove_if(held_.begin(), held_.end(),
                               [&gone](const HeldNote& h) {
                                   if (h.released)
                                   {
                                       gone.push_back(h);
                                   }
                                   return h.released;
                               }),
                held_.end());
    for (auto& h : gone)
    {
        for (int n : h.expanded)
        {
            engine_.noteOff(n);
        }
    }
}

void Poly800Processor::allNotesOff(bool soundOff)
{
    held_.clear();
    engine_.allNotesOff(soundOff);
}

void Poly800Processor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
{
    if (num <= 0)
    {
        return;
    }
    if ((int) monoBuf_.size() < num)
    {
        monoBuf_.assign((size_t) num, 0.0f);
        outLBuf_.assign((size_t) num, 0.0f);
        outRBuf_.assign((size_t) num, 0.0f);
    }
    auto params = readParams();
    const float bendSemis = pitchWheel_.load() * (params.bendSteps + 1.0f);
    engine_.render(params, bendSemis, modWheel_.load(), monoBuf_.data(), num);
    // Dimension chorus (effect[0]): gain = param 47 when Chorus
    // On/Off (48) is on, else 0 (p800chorus).
    const float chorusGain = params.stepped(48, 0, 1) != 0 ? params.p[47] : 0.0f;
    chorus_.setPoly800(params.p[58], params.p[68], params.p[78], chorusGain);
    chorus_.process(monoBuf_.data(), outLBuf_.data(), outRBuf_.data(), num);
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

void Poly800Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const int numSamples = buffer.getNumSamples();
    uiKeys.merge(midi, numSamples); // P4.7: notes from the on-screen keyboard

    if (panic_.exchange(false))
    {
        allNotesOff(true);
    }

    const bool hold = holdMode_.load();
    if (prevHold_ && !hold)
    {
        auto heldCopy = held_;
        held_.clear();
        for (auto& h : heldCopy)
        {
            for (int n : h.expanded)
            {
                engine_.noteOff(n);
            }
        }
    }
    prevHold_ = hold;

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

    // DE86 MIDI channel / DE88 omni (p800midichannel): default
    // memory is channel 1, omni off, exactly as Bristol.
    auto params = readParams();
    const int midiChannel = params.stepped(86, 1, 16) + 1;
    const bool omni = params.p[88] != 0.0f;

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
            if (!omni && msg.getChannel() != midiChannel && !msg.isAllNotesOff() && !msg.isAllSoundOff())
            {
                continue;
            }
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
            else if (msg.isController() && msg.getControllerNumber() == 1)
            {
                modWheel_.store((float) msg.getControllerValue() / 127.0f);
            }
            else if (msg.isController() && msg.getControllerNumber() == 64)
            {
                const bool pedal = msg.getControllerValue() >= 64;
                if (sustainPedal_ && !pedal)
                {
                    sustainPedal_ = false;
                    releaseHeldNotes();
                }
                sustainPedal_ = pedal;
            }
            else if (msg.isProgramChange())
            {
                if (rawParam("progEnable") != 0.0f)
                {
                    loadMemorySlot(msg.getProgramChangeNumber());
                }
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
        if (!omni && msg.getChannel() != midiChannel)
        {
            continue;
        }
        if (msg.isNoteOn())
        {
            inputNoteOn(msg.getNoteNumber(), msg.getFloatVelocity());
        }
        else if (msg.isNoteOff())
        {
            inputNoteOff(msg.getNoteNumber());
        }
    }
}

void Poly800Processor::handleBrightonMsg(int controller, int oper, int value)
{
    if (syncingToGui)
    {
        return;
    }
    const float v = (float) value / 16383.0f;
    auto setIdx = [this](int index, float v01) { setParamByIndex(index, v01); };
    auto setNamed = [this](const char* id, float norm) {
        if (auto* par = apvts.getParameter(id))
        {
            par->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, norm));
        }
    };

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
    if (controller == 0xf00) // joystick X pitch bend
    {
        pitchWheel_.store(juce::jlimit(-1.0f, 1.0f, v * 2.0f - 1.0f));
        return;
    }
    if (controller == 0x1001) // joystick Y mod wheel (CC1)
    {
        if (oper == 1)
        {
            modWheel_.store((float) value / 127.0f);
        }
        return;
    }
    if (controller == 0x1002) // shim mem.param forward, oper = index
    {
        setIdx(oper, v);
        return;
    }
    if (controller == 127) // BRISTOL_HOLD / BRISTOL_MIDICHANNEL
    {
        if ((value & 0x0c00) == 0x0c00)
        {
            holdMode_.store((value & 1) != 0);
        }
        return;
    }
    if (controller == 64) // BRISTOL_ARPEGGIATOR chord commands
    {
        if (oper == 16) // BRISTOL_CHORD_ENABLE
        {
            chordEnable_.store(value != 0);
            if (value != 0)
            {
                chordLearn_.store(false);
            }
        }
        else if (oper == 17 && value != 0) // BRISTOL_CHORD_RESEQ
        {
            {
                std::lock_guard<std::mutex> lock(chordMutex_);
                chordBase_ = -1;
                chordIntervals_.clear();
            }
            chordLearn_.store(true);
        }
        return;
    }

    switch (controller)
    {
        case 0: // DCO1 NRO
            if (oper == 2)
            {
                setIdx(11, (float) value / 24.0f);
            }
            else if (oper == 3)
            {
                setIdx(38, v);
            }
            else if (oper >= 4 && oper <= 7)
            {
                setIdx(13 + oper - 4, v);
            }
            else if (oper == 10)
            {
                setIdx(12, v);
            }
            else if (oper == 13)
            {
                setIdx(34, v);
            }
            break;
        case 1: // DCO2 NRO ((1,2) octave/interval via 0x1002)
            if (oper == 0)
            {
                setIdx(32, (float) (value - 8192) * 2.0f / 16383.0f);
            }
            else if (oper == 3)
            {
                setIdx(38, v);
            }
            else if (oper >= 4 && oper <= 7)
            {
                setIdx(23 + oper - 4, v);
            }
            else if (oper == 10)
            {
                setIdx(22, v);
            }
            else if (oper == 13)
            {
                setIdx(36, v);
            }
            break;
        case 2: // Filter
            if (oper == 0)
            {
                setIdx(41, v);
            }
            else if (oper == 1)
            {
                setIdx(42, v);
            }
            else if (oper == 3)
            {
                setIdx(43, v);
            }
            break;
        case 3: // Noise
            if (oper == 0)
            {
                setIdx(33, v);
            }
            break;
        case 4: // DEG1 ((4,10) velocity via 0x1002)
            if (oper == 1)
            {
                setIdx(51, v);
            }
            else if (oper == 3)
            {
                setIdx(52, v);
            }
            else if (oper == 4)
            {
                setIdx(53, v);
            }
            else if (oper == 5)
            {
                setIdx(54, v);
            }
            else if (oper == 6)
            {
                setIdx(55, v);
            }
            else if (oper == 7)
            {
                setIdx(56, v);
            }
            else if (oper == 9)
            {
                setIdx(17, v);
            }
            break;
        case 5: // DEG2
            if (oper == 1)
            {
                setIdx(61, v);
            }
            else if (oper == 3)
            {
                setIdx(62, v);
            }
            else if (oper == 4)
            {
                setIdx(63, v);
            }
            else if (oper == 5)
            {
                setIdx(64, v);
            }
            else if (oper == 6)
            {
                setIdx(65, v);
            }
            else if (oper == 7)
            {
                setIdx(66, v);
            }
            else if (oper == 9)
            {
                setIdx(27, v);
            }
            break;
        case 6: // DEG3
            if (oper == 1)
            {
                setIdx(71, v);
            }
            else if (oper == 3)
            {
                setIdx(72, v);
            }
            else if (oper == 4)
            {
                setIdx(73, v);
            }
            else if (oper == 5)
            {
                setIdx(74, v);
            }
            else if (oper == 6)
            {
                setIdx(75, v);
            }
            else if (oper == 7)
            {
                setIdx(76, v);
            }
            else if (oper == 10)
            {
                setIdx(77, value != 0 ? 1.0f : 0.0f);
            }
            break;
        case 8: // LFO
            if (oper == 0)
            {
                setIdx(81, v);
            }
            else if (oper == 1)
            {
                setIdx(85, value != 0 ? 1.0f : 0.0f);
            }
            break;
        case 100: // Chorus ((100,3) amount/on-off via 0x1002)
            if (oper == 0)
            {
                setIdx(58, v);
            }
            else if (oper == 1)
            {
                setIdx(68, v);
            }
            else if (oper == 2)
            {
                setIdx(78, v);
            }
            break;
        case 126: // poly800Controller panel parameters
            switch (oper)
            {
                case 0:
                    setIdx(67, v);
                    break; // glide
                case 1:
                    setNamed("masterTuning", v);
                    break;
                case 2:
                    setNamed("masterVolume", v);
                    break;
                case 4:
                    setIdx(35, v);
                    break; // DCO1 PWM
                case 5:
                    setIdx(37, v);
                    break; // DCO2 PWM
                case 6:
                    setNamed("bendDepth", v * 12.0f / 11.0f);
                    break;
                case 10:
                    setIdx(18, value != 0 ? 1.0f : 0.0f);
                    break;
                case 11:
                    setIdx(85, value != 0 ? 1.0f : 0.0f);
                    break;
                case 12:
                    setIdx(46, value != 0 ? 1.0f : 0.0f);
                    break;
                case 13:
                    setIdx(28, value != 0 ? 1.0f : 0.0f);
                    break;
                case 20:
                    setIdx(44, value != 0 ? 1.0f : 0.0f);
                    break;
                case 21:
                    setIdx(45, v);
                    break;
                case 22:
                    setIdx(83, v);
                    break;
                case 23:
                    setIdx(84, v);
                    break;
                case 24:
                    setIdx(82, v);
                    break;
                default:
                    break;
            }
            break;
        default:
            break;
    }
}

juce::AudioProcessorEditor* Poly800Processor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<Poly800Editor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void Poly800Processor::getStateInformation(juce::MemoryBlock& dest)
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

void Poly800Processor::setStateInformation(const void* data, int size)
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
    return new Poly800Processor();
}
