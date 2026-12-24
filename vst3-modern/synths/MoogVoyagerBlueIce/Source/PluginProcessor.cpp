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

// Panel device names / ranges from brightonVoyager.c locations
// (identical table in brightonExplorer.c)
// table (to = range max; stepped devices have to > 1).
struct DevDef
{
    const char* name;
    float hi;
    bool stepped;
};
const DevDef kDevs[56] = {
    {"LFO-Freq", 1, false},      {"LFO-Sync", 3, true},       {"GLOBAL TUNE", 1, false},   {"Glide", 1, false},
    {"Mod1-Source", 4, true},    {"Mod1-Shape", 3, true},     {"Mod1-Dest", 5, true},      {"Mod1-Gain", 1, false},
    {"Mod2-Source", 4, true},    {"Mod2-Shape", 3, true},     {"Mod2-Dest", 5, true},      {"Mod2-Gain", 1, false},
    {"Osc1-Transpose", 5, true}, {"Osc1-Waveform", 1, false}, {"Osc2-Tuning", 1, false},   {"Osc2-Transpose", 5, true},
    {"Osc2-Waveform", 1, false}, {"Osc3-Tuning", 1, false},   {"Osc3-Transpose", 5, true}, {"Osc3-Waveform", 1, false},
    {"Sync-1/2", 1, false},      {"FM-1/3", 1, false},        {"KBD-3", 1, false},         {"Freq-3", 1, false},
    {"Mix-EXT", 1, false},       {"Mix-O1", 1, false},        {"Mix-O2", 1, false},        {"Mix-O3", 1, false},
    {"Mix-NSE", 1, false},       {"Mix-Ext-off", 1, false},   {"Mix-O1-off", 1, false},    {"Mix-O2-off", 1, false},
    {"Mix-O3-off", 1, false},    {"Mix-Nse-off", 1, false},   {"VCF-Cutoff", 1, false},    {"VCF-Space", 1, false},
    {"VCF-Res", 1, false},       {"VCF-KBD", 1, false},       {"VCF-Mode", 1, false},      {"VCF-Attack", 1, false},
    {"VCF-Decay", 1, false},     {"VCF-Sustain", 1, false},   {"VCF-Release", 1, false},   {"VCF-EnvLevel", 1, false},
    {"VCA-Attack", 1, false},    {"VCA-Decay", 1, false},     {"VCA-Sustain", 1, false},   {"VCA-Release", 1, false},
    {"VCA-Veloc", 1, false},     {"Volume", 1, false},        {"On/Off", 1, false},        {"LFO-Multi", 1, false},
    {"Glide-On", 1, false},      {"Release-On", 1, false},    {"Touch-Y", 1, false},       {"Touch-X", 1, false},
};

// Dispatch table (controller, operator) -> device, from
// explorerInit. Used to resolve touch-surface targets; first
// match wins for shared triples ((12,12) space before mode,
// (4,0) cutoff). Glide/release switches have no plain triple.
int deviceForDispatch(int controller, int oper)
{
    static const int table[56][2] = {
        {8, 0},  {8, 1}, {10, 0},  {-1, -1}, {15, 0},  {15, 1}, {15, 2}, {15, 3},  {16, 0}, {16, 1},  {16, 2}, {16, 3},
        {0, 1},  {0, 0}, {1, 2},   {1, 1},   {1, 0},   {2, 2},  {2, 1},  {2, 0},   {12, 9}, {12, 10}, {12, 0}, {12, 8},
        {14, 0}, {0, 3}, {1, 3},   {2, 3},   {12, 13}, {12, 5}, {12, 2}, {12, 3},  {12, 4}, {12, 6},  {4, 0},  {12, 12},
        {4, 1},  {4, 3}, {12, 12}, {3, 0},   {3, 1},   {3, 2},  {3, 3},  {12, 11}, {5, 0},  {5, 1},   {5, 2},  {5, 3},
        {5, 5},  {5, 4}, {12, 1},  {12, 7},  {-1, -1}, {6, 0},  {8, 0},  {4, 0},
    };
    for (int i = 0; i < 54; ++i)
    {
        if (table[i][0] == controller && table[i][1] == oper)
        {
            return i;
        }
    }
    return -1;
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout VoyagerBlueIceProcessor::createLayout()
{
    // Defaults = VoyagerVoice::Params defaults = explorer0.mem
    // (voyagerConfigure loads slot 0), devices 0..55 in
    // brightonVoyager.c locations-table order.
    VoyagerVoice::Params d;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    for (int i = 0; i < 56; ++i)
    {
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", i);
        p.emplace_back(
            floatParam(id, kDevs[i].name, 0.0f, kDevs[i].hi, kDevs[i].stepped ? 1.0f : 0.0f, d.d[(size_t) i]));
    }
    return {p.begin(), p.end()};
}

VoyagerBlueIceProcessor::VoyagerBlueIceProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjLog("processor ctor: end");
}

void VoyagerBlueIceProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    bjLog("prepareToPlay");
    allNotesOff(true);
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    voice_.setSampleRate(sampleRate_);
    const size_t n = (size_t) std::max(1, samplesPerBlock);
    gateBuf_.assign(n, 0.0f);
    trigBuf_.assign(n, 0.0f);
    pitchBuf_.assign(n, 0.5f);
    outLBuf_.assign(n, 0.0f);
    outRBuf_.assign(n, 0.0f);
}

VoyagerVoice::Params VoyagerBlueIceProcessor::readParams() const
{
    VoyagerVoice::Params p;
    for (int i = 0; i < VoyagerVoice::kDevices; ++i)
    {
        p.d[(size_t) i] = dev(i);
    }
    p.modWheel = modWheel_.load();
    return p;
}

void VoyagerBlueIceProcessor::setDevRaw(int device, float raw)
{
    if (device < 0 || device >= 56)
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

// ------------------------------------------------------------------ mono

void VoyagerBlueIceProcessor::inputNoteOn(int note, float velocity)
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
    // Glide: explorerGlide sends the Glide knob only if
    // Glide-On; engine glide = value^2 * glidemax (5 s).
    const bool hadLastKey = note_ >= 0;
    const float targetPitch = 0.5f + ((float) note - 69.0f) / 120.0f;
    const float glide = dev(52) != 0.0f ? dev(3) : 0.0f;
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

void VoyagerBlueIceProcessor::inputNoteOff(int note)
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

void VoyagerBlueIceProcessor::allNotesOff(bool soundOff)
{
    held_.clear();
    gate_ = false;
    if (soundOff)
    {
        active_ = false;
        voice_.resetEnvelopes(); // panic: no stale env state
    }
}

void VoyagerBlueIceProcessor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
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
        // gtune (expGlobalController 10,0): factor
        // 1 + (note_diff - 1) * (value*2 - 1), +-1 semitone.
        const double noteDiff = std::pow(2.0, 1.0 / 12.0);
        const double gtuneFactor = 1.0 + (noteDiff - 1.0) * ((double) dev(2) * 2.0 - 1.0);
        const float gtuneSemis = (float) (12.0 * std::log2(gtuneFactor));
        const float bendSemis = pitchWheel_.load() * 2.0f;
        const float targetPitch = 0.5f + ((float) note_ + bendSemis + gtuneSemis - 69.0f) / 120.0f;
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
                pitchBuf_[(size_t) i] = currentPitch_ + (bendSemis + gtuneSemis) / 120.0f;
            }
            else
            {
                currentPitch_ = glideTarget;
                pitchBuf_[(size_t) i] = targetPitch;
            }
        }
        voice_.render(gateBuf_.data(), trigBuf_.data(), pitchBuf_.data(), nullptr, num, outLBuf_.data(),
                      outRBuf_.data());
        if (!gate_ && voice_.envelopeDone())
        {
            active_ = false;
        }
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

void VoyagerBlueIceProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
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

void VoyagerBlueIceProcessor::handleBrightonMsg(int controller, int oper, int value)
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
    if (controller == 0x1003 || controller == 0x1004)
    {
        // Touch-target reassignment (PAN-X/PAN-Y selector):
        // value = dispatch controller*256 + operator.
        touchTarget_[controller - 0x1003] = deviceForDispatch(value / 256, value % 256);
        return;
    }
    if (controller == 0x1002) // shim mem.param diff forward:
    {                         // operator = device index,
                              // value = raw * 1000000
        const float raw = (float) value / 1000000.0f;
        setDevRaw(oper, raw);
        if (oper == 54 || oper == 55)
        {
            // Touch surface drives its dispatch target, as the
            // seam message would: continuous target takes the
            // touch value; stepped target takes (int)value,
            // exactly explorerCallback's sendvalue rule.
            const int target = touchTarget_[oper - 54];
            if (target >= 0 && target < 54)
            {
                setDevRaw(target, kDevs[target].stepped ? (float) (int) raw : juce::jlimit(0.0f, 1.0f, raw));
            }
        }
        return;
    }
    // All other seam triples (dispatch table values, memory /
    // MIDI-channel / panel-select internals, init constants)
    // are covered by the 0x1002 diff forward or are
    // Brighton-internal.
}

juce::AudioProcessorEditor* VoyagerBlueIceProcessor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<VoyagerBlueIceEditor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void VoyagerBlueIceProcessor::getStateInformation(juce::MemoryBlock& dest)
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

void VoyagerBlueIceProcessor::setStateInformation(const void* data, int size)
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
    return new VoyagerBlueIceProcessor();
}
