/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BjEditorHost.h" // P4.7 (S-V19): Classic | Simple views
#include "BjLog.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
juce::AudioParameterFloat* floatParam(const char* id, const char* name,
                                      float lo, float hi, float step,
                                      float def)
{
    juce::NormalisableRange<float> range(lo, hi);
    if (step > 0.0f)
        range.interval = step;
    return new juce::AudioParameterFloat(juce::ParameterID{id, 1},
                                         name, range, def);
}

// Panel knob names from the brightonSAks.c dispatch table /
// bristolaks.c aksController() (devices 0..39).
const char* const kKnobNames[40] = {
    "Filter Cutoff", "Filter Resonance", "Filter Gain",
    "Ring Mod Gain",
    "Osc1 Coarse", "Osc1 Fine", "Osc1 Waveform",
    "Osc1 Sine Level", "Osc1 Tri Level",
    "Env Attack", "Env On", "Env Decay", "Env Off",
    "Trapezoid Level", "Signal Level",
    "Osc2 Coarse", "Osc2 Fine", "Osc2 Waveform",
    "Osc2 Pulse Level", "Osc2 Tri Level",
    "Reverb", "Reverb Level",
    "Osc3 Coarse", "Osc3 Fine", "Osc3 Waveform",
    "Osc3 Square Level", "Osc3 Tri Level",
    "Input 1 Gain", "Input 2 Gain",
    "Noise Filter", "Noise Level",
    "Output Filter 1", "Output Filter 2",
    "Joystick H Range", "Joystick V Range",
    "Channel 1 Level", "Channel 1 Pan",
    "Channel 2 Pan", "Channel 2 Level",
    "Filter Fine",
};
// Matrix output / input names (bristolaks.h AKS_O_* / AKS_I_*).
const char* const kOutNames[16] = {
    "Ch1", "Ch2", "Osc1", "Osc2", "Osc3 Sqr", "Osc3 Tri",
    "Noise", "Input1", "Input2", "Filter", "Trapezoid",
    "Envelope", "RingMod", "Reverb", "Joy H", "Joy V",
};
const char* const kInNames[16] = {
    "Ch1", "Meter", "Ch2", "Envelope", "RingMod1", "RingMod2",
    "Reverb", "Filter", "Osc1", "Osc2", "Osc3", "Decay",
    "ReverbMix", "Filter CV", "Ch1 Level", "Ch2 Level",
};
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout
AksProcessor::createLayout()
{
    // Defaults = AksVoice::Params defaults = aks1.mem for
    // devices 0..314 (aks0.mem has no pin to either output
    // channel and would start silent; slot 0 still loads from
    // the panel), joystick centred, monitor switches at 0.
    // Pins are stepped 0..4 (brightonButton fiveway), monitor
    // switches stepped 0..2 (threeway).
    AksVoice::Params d;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    for (int i = 0; i < AksVoice::kDevices; ++i)
    {
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", i);
        juce::String name;
        float hi = 1.0f, step = 0.0f;
        if (i < 40)
            name = kKnobNames[i];
        else if (i < 59)
        {
            // Withdrawn dummies: factory .mem stores values up to
            // 2.0 here (aks1 d53), so allow the pin range.
            name = "Dummy " + juce::String(i);
            hi = 4.0f;
        }
        else if (i < 315)
        {
            const int pin = i - 59;
            name = "Pin " + juce::String(kOutNames[pin / 16])
                 + " to " + juce::String(kInNames[pin % 16]);
            hi = 4.0f;
            step = 1.0f;
        }
        else if (i == 315)
            name = "Joystick H";
        else if (i == 316)
            name = "Joystick V";
        else
        {
            name = i == 317 ? "Monitor Switch 1" : "Monitor Switch 2";
            hi = 2.0f;
            step = 1.0f;
        }
        p.emplace_back(floatParam(id, name.toRawUTF8(), 0.0f, hi, step,
                                  d.d[(size_t) i]));
    }
    return {p.begin(), p.end()};
}

AksProcessor::AksProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(),
                                    false)
                         .withOutput("Output",
                                     juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjLog("processor ctor: end");
}

bool AksProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono()
        && out != juce::AudioChannelSet::stereo())
        return false;
    const auto in = layouts.getMainInputChannelSet();
    return in.isDisabled() || in == juce::AudioChannelSet::mono()
        || in == juce::AudioChannelSet::stereo();
}

void AksProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    bjLog("prepareToPlay");
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    voice_.setSampleRate(sampleRate_);
    const size_t n = (size_t) std::max(1, samplesPerBlock);
    outLBuf_.assign(n, 0.0f);
    outRBuf_.assign(n, 0.0f);
}

AksVoice::Params AksProcessor::readParams() const
{
    AksVoice::Params p;
    for (int i = 0; i < AksVoice::kDevices; ++i)
        p.d[(size_t) i] = dev(i);
    return p;
}

// ------------------------------------------------------------------ mono

void AksProcessor::inputNoteOn(int note, float /*velocity*/)
{
    if (note < 0)
    {
        // Panel trigger button: KEYON only, pitch unchanged
        // (aksManualStart sends note 0; the AKS keyboard base
        // frequency is not the trigger's business).
        triggerPending_ = true;
        return;
    }
    note = juce::jlimit(0, 127, note);
    bool found = false;
    for (auto& h : held_)
        if (h.input == note)
        {
            h.released = false;
            found = true;
        }
    if (!found)
        held_.push_back({note, false});
    // Monophonic, last-note priority (emulate.voices = 1).
    // Bristol KEYON restrikes the trapezoid envelope.
    note_ = note;
    triggerPending_ = true;
}

void AksProcessor::inputNoteOff(int note)
{
    bool known = false;
    for (auto& h : held_)
        if (h.input == note)
        {
            known = true;
            if (sustainPedal_)
            {
                h.released = true;
                return;
            }
        }
    if (!known)
        return;
    held_.erase(std::remove_if(held_.begin(), held_.end(),
                                [note](const HeldNote& h) {
                                    return h.input == note;
                                }),
                held_.end());
    if (!held_.empty())
        note_ = held_.back().input; // pitch fallback, no retrigger
    // Note-off does not stop the trapezoid (aksenv.c has no
    // key-off branch; it cycles attack/on/decay/off).
}

void AksProcessor::allNotesOff(bool soundOff)
{
    held_.clear();
    if (soundOff)
        voice_.resetEnvelopes(); // panic/CC120: silence now,
                                 // trapezoid auto-resumes
}

void AksProcessor::renderSegment(juce::AudioBuffer<float>& buffer,
                                 int start, int num)
{
    if (num <= 0)
        return;
    if ((int) outLBuf_.size() < num)
    {
        outLBuf_.assign((size_t) num, 0.0f);
        outRBuf_.assign((size_t) num, 0.0f);
    }
    // The AKS drones: oscillators + trapezoid run continuously
    // (Bristol operateOneAks has no voice idle state), so the
    // voice always renders.
    auto params = readParams();
    voice_.update(params);
    if (triggerPending_)
    {
        voice_.triggerEnvelope();
        triggerPending_ = false;
    }
    const float bendSemis = pitchWheel_.load() * 2.0f;
    const float pitchHz = 440.0f * std::pow(
        2.0f, ((float) note_ + bendSemis - 69.0f) / 12.0f);
    const float* inL = nullptr;
    const float* inR = nullptr;
    if (getTotalNumInputChannels() > 0)
    {
        inL = buffer.getReadPointer(0) + start;
        inR = getTotalNumInputChannels() > 1
                  ? buffer.getReadPointer(1) + start
                  : inL;
    }
    voice_.render(pitchHz, inL, inR, outLBuf_.data(), outRBuf_.data(), num);
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        float* out = buffer.getWritePointer(ch) + start;
        if (ch == 0)
            std::copy(outLBuf_.begin(), outLBuf_.begin() + num, out);
        else if (ch == 1)
            std::copy(outRBuf_.begin(), outRBuf_.begin() + num, out);
        else
            std::fill(out, out + num, 0.0f);
    }
}

void AksProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    uiKeys.merge(midi, numSamples); // P4.7: notes from the on-screen keyboard
    // NB: buffer is not cleared first: it may carry the host
    // audio input for the INPUT_1/2 matrix outputs, and
    // renderSegment overwrites every output channel.

    if (panic_.exchange(false))
        allNotesOff(true); // editor closed / panic: nothing stuck

    {
        std::vector<GuiNote> notes;
        {
            std::lock_guard<std::mutex> lock(guiMutex_);
            notes.swap(guiNotes_);
        }
        for (auto& n : notes)
            if (n.on)
                inputNoteOn(n.note, 0.9f);
            else if (n.note >= 0)
                inputNoteOff(n.note);
    }

    int pos = 0;
    auto midiIt = midi.begin();
    while (pos < numSamples)
    {
        int nextEvent = numSamples;
        if (midiIt != midi.end())
            nextEvent = juce::jlimit(pos, numSamples,
                                     (*midiIt).samplePosition);
        if (nextEvent > pos)
        {
            renderSegment(buffer, pos, nextEvent - pos);
            pos = nextEvent;
        }
        bool progressed = false;
        while (midiIt != midi.end()
               && juce::jlimit(0, numSamples, (*midiIt).samplePosition) <= pos)
        {
            auto msg = (*midiIt).getMessage();
            ++midiIt;
            progressed = true;
            if (msg.isNoteOn())
                inputNoteOn(msg.getNoteNumber(), msg.getFloatVelocity());
            else if (msg.isNoteOff())
                inputNoteOff(msg.getNoteNumber());
            else if (msg.isPitchWheel())
                pitchWheel_.store(((float) msg.getPitchWheelValue() - 8192.0f)
                                  / 8192.0f);
            else if (msg.isController() && msg.getControllerNumber() == 64)
            {
                const bool pedal = msg.getControllerValue() >= 64;
                if (sustainPedal_ && !pedal)
                {
                    sustainPedal_ = false;
                    held_.erase(std::remove_if(
                                    held_.begin(), held_.end(),
                                    [](const HeldNote& h) {
                                        return h.released;
                                    }),
                                held_.end());
                    if (!held_.empty())
                        note_ = held_.back().input;
                }
                sustainPedal_ = pedal;
            }
            else if (msg.isAllNotesOff()) // CC123
                allNotesOff(false);
            else if (msg.isAllSoundOff()) // CC120
                allNotesOff(true);
        }
        if (!progressed && nextEvent == pos)
            break;
    }
    for (; midiIt != midi.end(); ++midiIt)
    {
        auto msg = (*midiIt).getMessage();
        if (msg.isNoteOn())
            inputNoteOn(msg.getNoteNumber(), msg.getFloatVelocity());
        else if (msg.isNoteOff())
            inputNoteOff(msg.getNoteNumber());
    }
}

void AksProcessor::handleBrightonMsg(int controller, int oper, int value)
{
    if (syncingToGui)
        return;
    if (controller == 0xd00) // BRISTOL_EVENT_KEYON (trigger button)
    {
        std::lock_guard<std::mutex> lock(guiMutex_);
        guiNotes_.push_back({-1, true});
        return;
    }
    if (controller == 0xe00) // BRISTOL_EVENT_KEYOFF: env ignores it
        return;
    if (controller == 0x1002) // shim mem.param diff forward:
    {                         // operator = device index,
                              // value = raw * 16383 / 4
        if (oper < 0 || oper >= AksVoice::kDevices)
            return;
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", oper);
        if (auto* par = apvts.getParameter(id))
            par->setValueNotifyingHost(
                par->convertTo0to1((float) value * 4.0f / 16383.0f));
        return;
    }
    // All other seam triples (dispatch table values incl. pin
    // patch messages controller 100..115, reverb compound,
    // MIDI channel 127, init constants) are covered by the
    // 0x1002 diff forward or are Brighton-internal.
}

juce::AudioProcessorEditor* AksProcessor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(*this, apvts, [this] { return std::make_unique<AksEditor>(*this); }, true, &uiKeys, &presets, brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void AksProcessor::getStateInformation(juce::MemoryBlock& dest)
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

void AksProcessor::setStateInformation(const void* data, int size)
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
                const size_t slotBytes =
                    (size_t) BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE * sizeof(float);
                if (memBlock.getSize() >= occSize + slotBytes)
                {
                    bjMemoryImport(
                        (const float*) ((const char*) memBlock.getData()
                                        + occSize),
                        (const unsigned char*) memBlock.getData());
                }
            }
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AksProcessor();
}
