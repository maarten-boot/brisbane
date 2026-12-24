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

// Panel device names / ranges from brightonSonic6.c locations
// table (to = range max; stepped devices have to > 1).
struct DevDef
{
    const char* name;
    float hi;
    bool stepped;
};
const DevDef kDevs[60] = {
    {"LFO-MasterF", 1, false},  {"LFO-X-Wave", 3, true},      {"LFO-X-Rate", 1, false},    {"LFO-X-Dest", 2, true},
    {"LFO-Y-Rate", 1, false},   {"LFO-Y-Wave", 3, true},      {"LFO-Y-Dest", 2, true},     {"LFO-MIX", 1, false},
    {"OscA-Tuning", 1, false},  {"OscA-PW", 1, false},        {"OscA-Transpose", 2, true}, {"OscA-Waveform", 2, true},
    {"dummy12", 1, false},      {"dummy13", 1, false},        {"OscA-FM-XY", 1, false},    {"OscA-FM-ADSR", 1, false},
    {"OscA-Mode", 2, true},     {"OscB-Tuning", 1, false},    {"OscB-PW", 1, false},       {"OscB-Transpose", 2, true},
    {"OscB-Waveform", 2, true}, {"dummy21", 1, false},        {"dummy22", 1, false},       {"OscB-FM-XY", 1, false},
    {"OscB-FM-OscA", 1, false}, {"OscB-PWM", 1, false},       {"Osc-A/B-Mix", 1, false},   {"RM-Src1", 1, false},
    {"RM-Src2", 1, false},      {"WhitePink", 1, false},      {"Mix-OscA/B", 1, false},    {"Mix-RM", 1, false},
    {"Mix-Ext", 1, false},      {"Mix-Noise", 1, false},      {"Bypass", 1, false},        {"Attack", 1, false},
    {"Decay", 1, false},        {"Sustain", 1, false},        {"Release", 1, false},       {"EnvType", 3, true},
    {"Velocity", 1, false},     {"VCF-Cutoff", 1, false},     {"VCF-Res", 1, false},       {"Direct-OscA", 1, false},
    {"Direct-OscB", 1, false},  {"Direct-Ringmod", 1, false}, {"TriggerKBD", 1, false},    {"TriggerLFO-X", 1, false},
    {"TriggerLFO-Y", 1, false}, {"Filter-FM-ADSR", 1, false}, {"Filter-FM-KBD", 1, false}, {"Filter-FM-X/Y", 1, false},
    {"LFO-X-Multi", 1, false},  {"LFO-Y-Multi", 1, false},    {"dummy54", 1, false},       {"FX-1", 1, false},
    {"FX-2", 1, false},         {"FX-3", 1, false},           {"FX-4", 1, false},          {"dummy59", 1, false},
};

} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout Sonic6Processor::createLayout()
{
    // Defaults = Sonic6Voice::Params defaults = sonic616.mem
    // clamped (startup slot 16; Bristol's slot 11 is silent,
    // see sonic6_voice.h deviation note),
    // devices 0..59 in brightonSonic6.c locations order.
    Sonic6Voice::Params d;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    for (int i = 0; i < 60; ++i)
    {
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", i);
        p.emplace_back(
            floatParam(id, kDevs[i].name, 0.0f, kDevs[i].hi, kDevs[i].stepped ? 1.0f : 0.0f, d.d[(size_t) i]));
    }
    p.emplace_back(floatParam("glide", "Glide", 0.0f, 1.0f, 0.0f, d.glide));
    p.emplace_back(floatParam("volume", "Volume", 0.0f, 1.0f, 0.0f, d.volume));
    p.emplace_back(floatParam("global", "Global Tune", 0.0f, 1.0f, 0.0f, 0.5f));
    return {p.begin(), p.end()};
}

Sonic6Processor::Sonic6Processor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjLog("processor ctor: end");
}

void Sonic6Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    bjLog("prepareToPlay");
    allNotesOff(true);
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    voice_.setSampleRate(sampleRate_);
    const size_t n = (size_t) std::max(1, samplesPerBlock);
    gateBuf_.assign(n, 0.0f);
    trigBuf_.assign(n, 0.0f);
    pitchBuf_.assign(n, 0.5f);
    glideBuf_.assign(n, 0.5f);
    reverb_.prepare(sampleRate_);
    outLBuf_.assign(n, 0.0f);
    outRBuf_.assign(n, 0.0f);
}

Sonic6Voice::Params Sonic6Processor::readParams() const
{
    Sonic6Voice::Params p;
    for (int i = 0; i < Sonic6Voice::kDevices; ++i)
    {
        p.d[(size_t) i] = dev(i);
    }
    p.glide = rawParam("glide");
    p.volume = rawParam("volume");
    p.modWheel = modWheel_.load();
    return p;
}

void Sonic6Processor::setDevRaw(int device, float raw)
{
    if (device < 0 || device >= 60)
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

void Sonic6Processor::setNamedRaw(const char* id, float raw)
{
    if (auto* par = apvts.getParameter(id))
    {
        par->setValueNotifyingHost(par->convertTo0to1(raw));
    }
}

// ------------------------------------------------------------------ mono

void Sonic6Processor::inputNoteOn(int note, float velocity)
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
    // Glide (Mods panel, 126/0): engine glide =
    // value^2 * glidemax (5 s); only OscB glides.
    const bool hadLastKey = note_ >= 0;
    const float targetPitch = 0.5f + ((float) note - 69.0f) / 120.0f;
    const float glide = rawParam("glide");
    const double glideSeconds = (double) glide * glide * 5.0;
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

void Sonic6Processor::inputNoteOff(int note)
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

void Sonic6Processor::allNotesOff(bool soundOff)
{
    held_.clear();
    gate_ = false;
    if (soundOff)
    {
        active_ = false;
        voice_.resetEnvelopes(); // panic: no stale env state
        reverb_.reset();
    }
}

void Sonic6Processor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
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
        glideBuf_.assign((size_t) num, 0.5f);
        outLBuf_.assign((size_t) num, 0.0f);
        outRBuf_.assign((size_t) num, 0.0f);
    }
    std::fill(outLBuf_.begin(), outLBuf_.begin() + num, 0.0f);
    std::fill(outRBuf_.begin(), outRBuf_.begin() + num, 0.0f);

    // Idle voices are not rendered.
    if (active_)
    {
        if (note_ < 0)
        {
            note_ = 69;
            currentPitch_ = 0.5f;
        }
        auto params = readParams();
        params.velocity = velocity_;
        voice_.update(params);
        std::fill(gateBuf_.begin(), gateBuf_.begin() + num, gate_ ? 1.0f : 0.0f);
        std::fill(trigBuf_.begin(), trigBuf_.begin() + num, 0.0f);
        if (triggerPending_)
        {
            // Gate pulse: Bristol KEYON/REON restrikes the
            // envelopes even legato.
            for (int i = 0; i < std::min(num, 32); ++i)
            {
                gateBuf_[(size_t) i] = 0.0f;
            }
            trigBuf_[0] = 1.0f;
            triggerPending_ = false;
        }
        // gtune (sonic6GlobalController 126,2): factor
        // 1 + (note_diff - 1) * (value*2 - 1), +-1 semitone.
        const double noteDiff = std::pow(2.0, 1.0 / 12.0);
        const double gtuneFactor = 1.0 + (noteDiff - 1.0) * ((double) rawParam("global") * 2.0 - 1.0);
        const float gtuneSemis = (float) (12.0 * std::log2(gtuneFactor));
        const float bendSemis = pitchWheel_.load() * 2.0f;
        const float targetPitch = 0.5f + ((float) note_ + bendSemis + gtuneSemis - 69.0f) / 120.0f;
        const float glideTarget = 0.5f + ((float) note_ - 69.0f) / 120.0f;
        for (int i = 0; i < num; ++i)
        {
            // OscA pitch: target (no glide). OscB pitch:
            // gliding currentPitch_ toward the note.
            pitchBuf_[(size_t) i] = targetPitch;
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
            }
            else
            {
                currentPitch_ = glideTarget;
            }
            glideBuf_[(size_t) i] = currentPitch_ + (bendSemis + gtuneSemis) / 120.0f;
        }
        voice_.render(gateBuf_.data(), trigBuf_.data(), pitchBuf_.data(), glideBuf_.data(), nullptr, num,
                      outLBuf_.data(), outRBuf_.data());
        if (!gate_ && voice_.envelopeDone())
        {
            active_ = false;
        }
    }

    // Reverb effect[0] (controller 101, FX-1..4): always
    // runs so tails decay after the voice stops; Bristol
    // reverb operate() halves the dry signal (dest*0.5).
    {
        auto params = readParams();
        reverb_.setParams(params.d[55], params.d[56], params.d[57], params.d[58], 1.0f, 1.0f);
        reverb_.process(outLBuf_.data(), outRBuf_.data(), num);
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

void Sonic6Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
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

void Sonic6Processor::handleBrightonMsg(int controller, int oper, int value)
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
    if (controller == 0xf00) // BRISTOL_EVENT_PITCH (mods bend wheel)
    {
        const float v = (float) value / 16383.0f;
        pitchWheel_.store(juce::jlimit(-1.0f, 1.0f, (v - 0.5f) * 2.0f));
        return;
    }
    if (controller == 0x1001) // mods mod wheel via bristolMidiControl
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
        const float raw = (float) value / 1000000.0f;
        if (oper == 60)
        {
            setNamedRaw("global", raw);
        }
        else
        {
            setDevRaw(oper, raw);
        }
        return;
    }
    if (controller == 126 && oper == 0) // Mods Glide
    {
        setNamedRaw("glide", (float) value / 16383.0f);
        return;
    }
    if (controller == 126 && oper == 1) // Mods Volume
    {
        setNamedRaw("volume", (float) value / 16383.0f);
        return;
    }
    // All other seam triples (dispatch table values, memory /
    // MIDI-channel internals, init constants) are covered by
    // the 0x1002 diff forward or are Brighton-internal.
}

juce::AudioProcessorEditor* Sonic6Processor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<Sonic6Editor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void Sonic6Processor::getStateInformation(juce::MemoryBlock& dest)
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

void Sonic6Processor::setStateInformation(const void* data, int size)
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
    return new Sonic6Processor();
}
