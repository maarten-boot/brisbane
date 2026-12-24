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
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout Ms20Processor::createLayout()
{
    // Defaults = Ms20Voice::Params defaults = finished preset
    // slot 0 (ms20Configure loads slot 0; Bristol has no MS-20
    // factory memories). Devices 0..78 in brightonMS20.c
    // locations-table order; waveform/scale stepped 0..3,
    // patch outputs 40..55 stepped 0..17 (linked input op).
    Ms20Voice::Params d;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    auto F = [&](const char* id, const char* n, float lo, float hi, float v) {
        p.emplace_back(floatParam(id, n, lo, hi, 0.0f, v));
    };
    auto S = [&](const char* id, const char* n, float lo, float hi, float step, float v) {
        p.emplace_back(floatParam(id, n, lo, hi, step, v));
    };
    S("d0", "VCO1 Waveform", 0.0f, 3.0f, 1.0f, d.d[0]);
    F("d1", "VCO1 PW", 0.0f, 1.0f, d.d[1]);
    S("d2", "VCO1 Scale", 0.0f, 3.0f, 1.0f, d.d[2]);
    F("d3", "Portamento", 0.0f, 1.0f, d.d[3]);
    S("d4", "VCO2 Waveform", 0.0f, 3.0f, 1.0f, d.d[4]);
    F("d5", "VCO2 Pitch", 0.0f, 1.0f, d.d[5]);
    S("d6", "VCO2 Scale", 0.0f, 3.0f, 1.0f, d.d[6]);
    F("d7", "Master Tune", 0.0f, 1.0f, d.d[7]);
    F("d8", "Mixer VCO1", 0.0f, 1.0f, d.d[8]);
    F("d9", "Mixer VCO2", 0.0f, 1.0f, d.d[9]);
    F("d10", "FM MG/TEXT", 0.0f, 1.0f, d.d[10]);
    F("d11", "FM EG1/EXT", 0.0f, 1.0f, d.d[11]);
    F("d12", "HPF FC", 0.0f, 1.0f, d.d[12]);
    F("d13", "HPF Peak", 0.0f, 1.0f, d.d[13]);
    F("d14", "HPF FcM MG/TEXT", 0.0f, 1.0f, d.d[14]);
    F("d15", "HPF FcM EG2/EXT", 0.0f, 1.0f, d.d[15]);
    F("d16", "LPF FC", 0.0f, 1.0f, d.d[16]);
    F("d17", "LPF Peak", 0.0f, 1.0f, d.d[17]);
    F("d18", "LPF FcM MG/TEXT", 0.0f, 1.0f, d.d[18]);
    F("d19", "LPF FcM EG2/EXT", 0.0f, 1.0f, d.d[19]);
    F("d20", "MG Waveform", 0.0f, 1.0f, d.d[20]);
    F("d21", "MG Freq", 0.0f, 1.0f, d.d[21]);
    F("d22", "EG1 Delay", 0.0f, 1.0f, d.d[22]);
    F("d23", "EG1 Attack", 0.0f, 1.0f, d.d[23]);
    F("d24", "EG1 Decay", 0.0f, 1.0f, d.d[24]);
    F("d25", "EG2 Hold", 0.0f, 1.0f, d.d[25]);
    F("d26", "EG2 Attack", 0.0f, 1.0f, d.d[26]);
    F("d27", "EG2 Decay", 0.0f, 1.0f, d.d[27]);
    F("d28", "EG2 Sustain", 0.0f, 1.0f, d.d[28]);
    F("d29", "EG2 Release", 0.0f, 1.0f, d.d[29]);
    F("d30", "ESP Sig Level", 0.0f, 1.0f, d.d[30]);
    F("d31", "ESP Low Cut", 0.0f, 1.0f, d.d[31]);
    F("d32", "ESP High Cut", 0.0f, 1.0f, d.d[32]);
    F("d33", "ESP CV Adj", 0.0f, 1.0f, d.d[33]);
    F("d34", "ESP Threshold", 0.0f, 1.0f, d.d[34]);
    F("d35", "Volume", 0.0f, 1.0f, d.d[35]);
    F("d36", "Dummy 36", 0.0f, 1.0f, d.d[36]);
    F("d37", "Dummy 37", 0.0f, 1.0f, d.d[37]);
    F("d38", "Dummy 38", 0.0f, 1.0f, d.d[38]);
    F("d39", "Dummy 39", 0.0f, 1.0f, d.d[39]);
    S("d40", "Patch MG OUT", 0.0f, 17.0f, 1.0f, d.d[40]);
    S("d41", "Patch MG OUT Pulse", 0.0f, 17.0f, 1.0f, d.d[41]);
    S("d42", "Patch ENV1 OUT", 0.0f, 17.0f, 1.0f, d.d[42]);
    S("d43", "Patch ENV1 REV OUT", 0.0f, 17.0f, 1.0f, d.d[43]);
    S("d44", "Patch ENV2 REV OUT", 0.0f, 17.0f, 1.0f, d.d[44]);
    S("d45", "Patch KBD CV OUT", 0.0f, 17.0f, 1.0f, d.d[45]);
    S("d46", "Patch KBD TRIG OUT", 0.0f, 17.0f, 1.0f, d.d[46]);
    S("d47", "Patch S&H OUT", 0.0f, 17.0f, 1.0f, d.d[47]);
    S("d48", "Patch VCA OUT", 0.0f, 17.0f, 1.0f, d.d[48]);
    S("d49", "Patch Noise Pink", 0.0f, 17.0f, 1.0f, d.d[49]);
    S("d50", "Patch Noise White", 0.0f, 17.0f, 1.0f, d.d[50]);
    S("d51", "Patch ESP OUT", 0.0f, 17.0f, 1.0f, d.d[51]);
    S("d52", "Patch ESP Bandpass OUT", 0.0f, 17.0f, 1.0f, d.d[52]);
    S("d53", "Patch ESP CV OUT", 0.0f, 17.0f, 1.0f, d.d[53]);
    S("d54", "Patch ESP Env OUT", 0.0f, 17.0f, 1.0f, d.d[54]);
    S("d55", "Patch ESP Trig OUT", 0.0f, 17.0f, 1.0f, d.d[55]);
    F("d56", "Dummy 56", 0.0f, 1.0f, d.d[56]);
    F("d57", "Dummy 57", 0.0f, 1.0f, d.d[57]);
    F("d58", "Dummy 58", 0.0f, 1.0f, d.d[58]);
    F("d59", "Dummy 59", 0.0f, 1.0f, d.d[59]);
    F("d60", "Dummy 60", 0.0f, 1.0f, d.d[60]);
    F("d61", "Patch In TOTAL", 0.0f, 1.0f, d.d[61]);
    F("d62", "Patch In VCO2 FREQ", 0.0f, 1.0f, d.d[62]);
    F("d63", "Patch In EXT IN", 0.0f, 1.0f, d.d[63]);
    F("d64", "Patch In HPF Cutoff", 0.0f, 1.0f, d.d[64]);
    F("d65", "Patch In LPF Cutoff", 0.0f, 1.0f, d.d[65]);
    F("d66", "Patch In VCA Gain", 0.0f, 1.0f, d.d[66]);
    F("d67", "Patch In EG1 Ctrl In", 0.0f, 1.0f, d.d[67]);
    F("d68", "Patch In EG2 Trig In", 0.0f, 1.0f, d.d[68]);
    F("d69", "Patch In KBD CV In", 0.0f, 1.0f, d.d[69]);
    F("d70", "Patch In KBD Trig In", 0.0f, 1.0f, d.d[70]);
    F("d71", "Patch In VCO1+2 CV In", 0.0f, 1.0f, d.d[71]);
    F("d72", "Patch In S&H Clock", 0.0f, 1.0f, d.d[72]);
    F("d73", "Patch In S&H In", 0.0f, 1.0f, d.d[73]);
    F("d74", "Patch In VCA In", 0.0f, 1.0f, d.d[74]);
    F("d75", "Patch In Aux Trig In", 0.0f, 1.0f, d.d[75]);
    F("d76", "Patch In Aux CV In", 0.0f, 1.0f, d.d[76]);
    F("d77", "Patch In ESP Sig In", 0.0f, 1.0f, d.d[77]);
    F("d78", "Dummy 78", 0.0f, 1.0f, d.d[78]);
    return {p.begin(), p.end()};
}

Ms20Processor::Ms20Processor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), false)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjLog("processor ctor: end");
}

bool Ms20Processor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
    {
        return false;
    }
    const auto in = layouts.getMainInputChannelSet();
    return in.isDisabled() || in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void Ms20Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    bjLog("prepareToPlay");
    allNotesOff(true);
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    voice_.setSampleRate(sampleRate_);
    const size_t n = (size_t) std::max(1, samplesPerBlock);
    gateBuf_.assign(n, 0.0f);
    trigBuf_.assign(n, 0.0f);
    pitchBuf_.assign(n, 0.5f);
    extBuf_.assign(n, 0.0f);
    outBuf_.assign(n, 0.0f);
}

Ms20Voice::Params Ms20Processor::readParams() const
{
    Ms20Voice::Params p;
    for (int i = 0; i < Ms20Voice::kDevices; ++i)
    {
        p.d[(size_t) i] = dev(i);
    }
    p.modWheel = modWheel_.load();
    return p;
}

// ------------------------------------------------------------------ mono

void Ms20Processor::inputNoteOn(int note, float velocity)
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

    // Monophonic, last-note priority (emulate.voices = 1).
    const bool hadLastKey = note_ >= 0;
    const float targetPitch = 0.5f + ((float) note - 69.0f) / 120.0f;
    const float glide = dev(3); // Portamento knob
    const double glideSeconds = (double) glide * glide * 2.0;
    note_ = note;
    gate_ = true;
    active_ = true;
    triggerPending_ = true;
    velocity_ = velocity;
    glideStep_ = 0.0f;
    if (hadLastKey && glideSeconds > 0.0)
    {
        glideStep_ = (float) (std::abs(targetPitch - currentPitch_) / (glideSeconds * sampleRate_));
    }
    if (!hadLastKey)
    {
        currentPitch_ = targetPitch;
    }
}

void Ms20Processor::inputNoteOff(int note)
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
    if (!held_.empty())
    {
        // Fall back to the most recent still-held note.
        const auto& h = held_.back();
        note_ = h.input;
        velocity_ = h.velocity;
        gate_ = true;
        active_ = true;
        triggerPending_ = true;
    }
    else if (note_ == note)
    {
        gate_ = false; // pitch kept through release
    }
}

void Ms20Processor::allNotesOff(bool soundOff)
{
    held_.clear();
    gate_ = false;
    if (soundOff)
    {
        active_ = false;
        note_ = -1;              // next note starts clean (no stale glide)
        voice_.resetEnvelopes(); // panic: no stale env state
    }
}

void Ms20Processor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
{
    if (num <= 0)
    {
        return;
    }
    if ((int) gateBuf_.size() < num)
    {
        gateBuf_.assign((size_t) num, 0.0f);
        trigBuf_.assign((size_t) num, 0.0f);
        pitchBuf_.assign((size_t) num, 0.5f);
        extBuf_.assign((size_t) num, 0.0f);
        outBuf_.assign((size_t) num, 0.0f);
    }
    std::fill(outBuf_.begin(), outBuf_.begin() + num, 0.0f);

    // Host audio input (ESP SIG IN normalled source), mono sum,
    // captured before the output overwrites the buffer.
    const int inCh = getTotalNumInputChannels();
    for (int i = 0; i < num; ++i)
    {
        float s = 0.0f;
        for (int ch = 0; ch < inCh && ch < buffer.getNumChannels(); ++ch)
        {
            s += buffer.getReadPointer(ch)[start + i];
        }
        extBuf_[(size_t) i] = inCh > 0 ? s / (float) inCh : 0.0f;
    }

    auto params = readParams();
    params.velocity = velocity_;

    // Render while gated/releasing; also while a patch could
    // drone (VCA GAIN linked, or ESP trig patched to a gate):
    // simplest safe rule is to render whenever any patch link
    // exists, since MG/S&H/ESP run continuously on an MS-20.
    bool patched = false;
    for (int o = 0; o < Ms20Voice::kOutputs; ++o)
    {
        if (params.d[(size_t) (40 + o)] > 0.5f)
        {
            patched = true;
        }
    }
    if (active_ || patched)
    {
        if (note_ < 0)
        {
            note_ = 69;
            currentPitch_ = 0.5f;
        }
        voice_.update(params);
        std::fill(gateBuf_.begin(), gateBuf_.begin() + num, gate_ ? 1.0f : 0.0f);
        std::fill(trigBuf_.begin(), trigBuf_.begin() + num, 0.0f);
        if (triggerPending_)
        {
            // Gate pulse: restrike envelopes even legato.
            for (int i = 0; i < std::min(num, 32); ++i)
            {
                gateBuf_[(size_t) i] = 0.0f;
            }
            trigBuf_[0] = 1.0f;
            triggerPending_ = false;
        }
        const float bendSemis = pitchWheel_.load() * 2.0f;
        const float targetPitch = 0.5f + ((float) note_ + bendSemis - 69.0f) / 120.0f;
        const float glideTarget = 0.5f + ((float) note_ - 69.0f) / 120.0f;
        for (int i = 0; i < num; ++i)
        {
            if (glideStep_ > 0.0f)
            {
                const float diff = glideTarget - currentPitch_;
                if (std::abs(diff) <= glideStep_)
                {
                    currentPitch_ = glideTarget;
                    glideStep_ = 0.0f;
                }
                else
                {
                    currentPitch_ += diff > 0.0f ? glideStep_ : -glideStep_;
                }
                pitchBuf_[(size_t) i] = currentPitch_ + bendSemis / 120.0f;
            }
            else
            {
                currentPitch_ = glideTarget;
                pitchBuf_[(size_t) i] = targetPitch;
            }
        }
        voice_.render(gateBuf_.data(), trigBuf_.data(), pitchBuf_.data(), extBuf_.data(), num, outBuf_.data());
        if (!gate_ && voice_.envelopeDone() && !patched)
        {
            active_ = false;
        }
    }

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        float* out = buffer.getWritePointer(ch) + start;
        std::copy(outBuf_.begin(), outBuf_.begin() + num, out);
    }
}

void Ms20Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    // No buffer.clear(): the input bus carries ESP audio;
    // renderSegment overwrites every output sample.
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
                    std::vector<int> gone;
                    held_.erase(std::remove_if(held_.begin(), held_.end(),
                                               [&gone](const HeldNote& h) {
                                                   if (h.released)
                                                   {
                                                       gone.push_back(h.input);
                                                   }
                                                   return h.released;
                                               }),
                                held_.end());
                    for (int n : gone)
                    {
                        if (held_.empty() && note_ == n)
                        {
                            gate_ = false;
                        }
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
    }
}

void Ms20Processor::handleBrightonMsg(int controller, int oper, int value)
{
    if (syncingToGui)
    {
        return;
    }
    auto setDevRaw = [this](int device, float raw) {
        if (device < 0 || device >= Ms20Voice::kDevices)
        {
            return;
        }
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", device);
        if (auto* par = apvts.getParameter(id))
        {
            par->setValueNotifyingHost(par->convertTo0to1(raw));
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
    if (controller == 0xf00) // BRISTOL_EVENT_PITCH (panel pitch wheel)
    {
        pitchWheel_.store(((float) value / 16383.0f) * 2.0f - 1.0f);
        return;
    }
    if (controller == 0x1001) // panel mod wheel (bristolMidiControl)
    {
        modWheel_.store(juce::jlimit(0.0f, 1.0f, (float) value / 127.0f));
        return;
    }
    if (controller == 0x1002) // shim mem.param diff forward:
    {                         // operator = device index,
                              // value = raw * 16383 / 4
        setDevRaw(oper, (float) value * 4.0f / 16383.0f);
        return;
    }
    // Patching seam (ms20IOSelect): 100 link (oper = output
    // 0..15, value = input operator 1..17), 101 unlink.
    // Stored param value = input operator, 0 = unpatched.
    if (controller == 100)
    {
        if (oper >= 0 && oper < Ms20Voice::kOutputs && value >= 1 && value <= Ms20Voice::kInputs)
        {
            setDevRaw(40 + oper, (float) value);
        }
        return;
    }
    if (controller == 101)
    {
        if (oper >= 0 && oper < Ms20Voice::kOutputs && (int) std::lround(dev(40 + oper)) == value)
        {
            setDevRaw(40 + oper, 0.0f);
        }
        return;
    }
    // MIDI channel (127) and any other seam triples are
    // Brighton-internal; knob values arrive via 0x1002.
}

juce::AudioProcessorEditor* Ms20Processor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<Ms20Editor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void Ms20Processor::getStateInformation(juce::MemoryBlock& dest)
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

void Ms20Processor::setStateInformation(const void* data, int size)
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
    return new Ms20Processor();
}
