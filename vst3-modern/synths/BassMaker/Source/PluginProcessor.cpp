/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BjEditorHost.h" // P4.7 (S-V19): Classic | Simple views
#include "BjLog.h"
#include "BassMakerFactory.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
juce::AudioParameterFloat* floatParam(const char* id, const juce::String& name,
                                      float lo, float hi, float step,
                                      float def)
{
    juce::NormalisableRange<float> range(lo, hi);
    if (step > 0.0f)
        range.interval = step;
    return new juce::AudioParameterFloat(
        juce::ParameterID{id, 1}, name, range,
        juce::jlimit(lo, hi, def));
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout
BassMakerProcessor::createLayout()
{
    // 532 params = ACTIVE_DEVS in .mem order: 4 pages x
    // 16 steps x (note, octave switch, velocity, cont,
    // led/mode, button/mode, pad, pad), then 20 controls
    // (speed, duty, direction x4, page active x4, page
    // select x4, transpose, ctype, cc, cop, pad, pad).
    // Defaults = bassmaker0.mem verbatim.
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    const char* pageName = "ABCD";
    const char* stepName[8] = {"Note", "Octave", "Velocity", "Cont",
                               "Mode LED", "Mode", "Pad1", "Pad2"};
    for (int page = 0; page < 4; ++page)
        for (int step = 0; step < 16; ++step)
            for (int k = 0; k < 8; ++k)
            {
                const int i = page * 128 + step * 8 + k;
                char id[8];
                std::snprintf(id, sizeof(id), "d%d", i);
                juce::String name = juce::String("Page ")
                    + juce::String::charToString(pageName[page])
                    + " Step " + juce::String(step + 1) + " "
                    + stepName[k];
                const float def = kBassMakerFactory[0][i];
                if (k == 0)
                    p.emplace_back(floatParam(id, name, 0, 12, 1, def));
                else if (k == 1)
                    p.emplace_back(floatParam(id, name, 0, 2, 1, def));
                else if (k == 4 || k == 5)
                    p.emplace_back(floatParam(id, name, 0, 3, 1, def));
                else
                    p.emplace_back(floatParam(id, name, 0, 1, 0, def));
            }
    struct Ctl { const char* name; float lo, hi, step; };
    const Ctl ctls[20] = {
        {"Speed", 0, 1, 0}, {"Duty", 0, 1, 0},
        {"Direction Up", 0, 1, 1}, {"Direction Down", 0, 1, 1},
        {"Direction UpDown", 0, 1, 1}, {"Direction Random", 0, 1, 1},
        {"Page A Active", 0, 1, 1}, {"Page B Active", 0, 1, 1},
        {"Page C Active", 0, 1, 1}, {"Page D Active", 0, 1, 1},
        {"Page A Select", 0, 1, 1}, {"Page B Select", 0, 1, 1},
        {"Page C Select", 0, 1, 1}, {"Page D Select", 0, 1, 1},
        {"Transpose", 0, 48, 1}, {"Cont Type", -5, 11, 1},
        {"Cont CC/Channel", 0, 15, 1}, {"Cont Operator", 0, 127, 1},
        {"Control Pad1", 0, 1, 0}, {"Control Pad2", 0, 1, 0},
    };
    for (int k = 0; k < 20; ++k)
    {
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", 512 + k);
        p.emplace_back(floatParam(id, ctls[k].name, ctls[k].lo,
                                  ctls[k].hi, ctls[k].step,
                                  kBassMakerFactory[0][512 + k]));
    }
    return {p.begin(), p.end()};
}

BassMakerProcessor::BassMakerProcessor()
    : AudioProcessor(BusesProperties().withOutput(
                         "Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjLog("processor ctor: end");
}

bool BassMakerProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono()
        || out == juce::AudioChannelSet::stereo();
}

void BassMakerProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    voice_.setSampleRate(sampleRate_);
    const size_t n = (size_t) std::max(1, samplesPerBlock);
    gateBuf_.assign(n, 0.0f);
    trigBuf_.assign(n, 0.0f);
    pitchBuf_.assign(n, 0.5f);
    outBuf_.assign(n, 0.0f);
    sequence_.clear();
    seqPos_ = 0;
    samplesToNextStep_ = 0.0; // first step immediately
    samplesToGateOff_ = -1.0;
    gate_ = false;
    soundingNote_ = -1;
}

std::vector<BassMakerProcessor::Step>
BassMakerProcessor::buildSequence() const
{
    std::vector<int> pages;
    for (int pg = 0; pg < 4; ++pg)
        if (dev(518 + pg) > 0.5f)
            pages.push_back(pg);
    std::vector<Step> seq;
    if (pages.empty())
        return seq;
    int dir = 0; // up default (also when memory has none)
    if (dev(515) > 0.5f) dir = 1;
    else if (dev(516) > 0.5f) dir = 2;
    else if (dev(517) > 0.5f) dir = 3;
    else if (dev(514) > 0.5f) dir = 0;
    auto addPage = [&](int pg, bool up) {
        for (int i = 0; i < 16; ++i)
            seq.push_back({pg, up ? i : 15 - i});
    };
    if (dir == 0)
        for (int pg : pages) addPage(pg, true);
    else if (dir == 1)
        for (int pg : pages) addPage(pg, false);
    else if (dir == 2)
    {
        for (int pg : pages) addPage(pg, true);
        for (auto it = pages.rbegin(); it != pages.rend(); ++it)
            addPage(*it, false);
    }
    else
    {
        // Original: 4 random pages x 15 random steps.
        uint32_t r = rng_;
        for (int i = 0; i < 60; ++i)
        {
            r = r * 1664525u + 1013904223u;
            int pg = pages[(r >> 16) % pages.size()];
            r = r * 1664525u + 1013904223u;
            seq.push_back({pg, (int) ((r >> 16) & 15)});
        }
    }
    return seq;
}

void BassMakerProcessor::gateOff(juce::MidiBuffer& midiOut, int at,
                                 bool soundOff)
{
   
    const int chan = bjGetMidiChannel() + 1;
    if (soundingNote_ >= 0)
        midiOut.addEvent(juce::MidiMessage::noteOff(chan, soundingNote_),
                         at);
    if (secondNote_ >= 0)
        midiOut.addEvent(juce::MidiMessage::noteOff(
                             (int) std::lround(dev(528)) % 16 + 1,
                             secondNote_),
                         at);
    soundingNote_ = -1;
    secondNote_ = -1;
    gate_ = false;
    samplesToGateOff_ = -1.0;
    if (soundOff)
        voice_.resetEnvelopes();
}

void BassMakerProcessor::triggerStep(const Step& s,
                                     juce::MidiBuffer& midiOut, int at)
{
    curPage_.store(s.page);
    curStep_.store(s.step);
    const int base = s.page * 128 + s.step * 8;
    const int noteKnob = (int) std::lround(dev(base + 0));
    const int octave = (int) std::lround(dev(base + 1));
    velocity_ = juce::jlimit(0.0f, 1.0f, dev(base + 2));
    cont_ = juce::jlimit(0.0f, 1.0f, dev(base + 3));
    const int mode = juce::jlimit(0, 3, (int) std::lround(dev(base + 5)));
    // bmMemShim: synth->transpose = control.transpose - 12.
    const int transpose = (int) std::lround(dev(526)) - 12 + rootOffset_;
    const int note = juce::jlimit(0, 127,
                                  noteKnob + transpose + octave * 12);
    const int ctype = (int) std::lround(dev(527));
    const int cc = (int) std::lround(dev(528));
    const int chan = bjGetMidiChannel() + 1;

    // CONT knob by ctype (bmSendControl, finished: menu
    // CC value 11 and glide -3 both honoured).
    tuneSemis_ = 0.0f;
    glideSeconds_ = 0.0f;
    contCutoff_ = 0.5f;
    switch (ctype)
    {
        case 0:
        case 11: // CC: controller = cc, internal cutoff too
            midiOut.addEvent(juce::MidiMessage::controllerEvent(
                                 chan, juce::jlimit(0, 127, cc),
                                 (int) std::lround(cont_ * 127.0f)),
                             at);
            contCutoff_ = 1.0f;
            break;
        case -1: // second note on channel cc
        {
            const int n2 = juce::jlimit(
                0, 127, (int) (cont_ * 12.0f) + transpose + octave * 12);
            if (secondNote_ >= 0 && secondNote_ != n2)
                midiOut.addEvent(juce::MidiMessage::noteOff(
                                     cc % 16 + 1, secondNote_),
                                 at);
            if (mode != 2 && velocity_ > 0.01f)
            {
                midiOut.addEvent(juce::MidiMessage::noteOn(
                                     cc % 16 + 1, n2,
                                     juce::jlimit(0.01f, 1.0f, velocity_)),
                                 at);
                secondNote_ = n2;
            }
            break;
        }
        case -2: // tune: Bristol gtune +/-1 semitone
            tuneSemis_ = (cont_ - 0.5f) * 2.0f;
            contCutoff_ = 0.0f;
            break;
        case -3: // glide amount
            glideSeconds_ = cont_ * cont_ * 0.5f;
            break;
        case -4: // mod wheel
            midiOut.addEvent(juce::MidiMessage::controllerEvent(
                                 chan, 1,
                                 (int) std::lround(cont_ * 127.0f)),
                             at);
            modWheel_.store(cont_);
            contCutoff_ = 0.0f;
            break;
        case -5: // operator parameter -> filter cutoff
            contCutoff_ = 1.0f;
            break;
        default:
            break;
    }

    if (mode == 2 || velocity_ <= 0.01f)
    {
        gateOff(midiOut, at, false); // off-only / rest
        return;
    }
    if (mode == 3 && gate_)
    {
        // Sustain through: keep sounding, update pitch.
        if (soundingNote_ >= 0 && soundingNote_ != note)
        {
            midiOut.addEvent(juce::MidiMessage::noteOff(chan, soundingNote_),
                             at);
            midiOut.addEvent(juce::MidiMessage::noteOn(
                                 chan, note,
                                 juce::jlimit(0.01f, 1.0f, velocity_)),
                             at);
        }
        soundingNote_ = note;
        glideSeconds_ = std::max(glideSeconds_, 0.06f);
        return;
    }
    const bool tie = mode == 1 && gate_;
    if (soundingNote_ >= 0 && soundingNote_ != note)
        midiOut.addEvent(juce::MidiMessage::noteOff(chan, soundingNote_),
                         at);
    midiOut.addEvent(juce::MidiMessage::noteOn(
                         chan, note,
                         juce::jlimit(0.01f, 1.0f, velocity_)),
                     at);
    soundingNote_ = note;
    gate_ = true;
    if (tie)
        glideSeconds_ = std::max(glideSeconds_, 0.08f);
    else
        triggerPending_ = true;

    const float speed = juce::jlimit(0.0f, 1.0f, dev(512));
    const double tickMs = 10.0 + (double) speed * speed * 990.0;
    const float duty = juce::jlimit(0.05f, 1.0f, dev(513));
    if (mode == 1 || duty >= 0.99f)
        samplesToGateOff_ = -1.0; // tie / full duty
    else
        samplesToGateOff_ = tickMs * 0.001 * duty * sampleRate_;
}

void BassMakerProcessor::renderSegment(juce::AudioBuffer<float>& buffer,
                                       int start, int num)
{
    if (num <= 0)
        return;
    if ((int) gateBuf_.size() < num)
    {
        gateBuf_.assign((size_t) num, 0.0f);
        trigBuf_.assign((size_t) num, 0.0f);
        pitchBuf_.assign((size_t) num, 0.5f);
        outBuf_.assign((size_t) num, 0.0f);
    }
    std::fill(outBuf_.begin(), outBuf_.begin() + num, 0.0f);
    const int note = soundingNote_ >= 0 ? soundingNote_ : auditionNote_;
    if (gate_ || !voice_.envelopeDone())
    {
        BassMakerVoice::Params vp;
        vp.velocity = velocity_;
        vp.cont = cont_;
        vp.contCutoff = contCutoff_;
        vp.modWheel = modWheel_.load();
        voice_.update(vp);
        std::fill(gateBuf_.begin(), gateBuf_.begin() + num,
                  gate_ ? 1.0f : 0.0f);
        std::fill(trigBuf_.begin(), trigBuf_.begin() + num, 0.0f);
        if (triggerPending_)
        {
            for (int i = 0; i < std::min(num, 32); ++i)
                gateBuf_[(size_t) i] = 0.0f;
            trigBuf_[0] = 1.0f;
            triggerPending_ = false;
        }
        const float bend = pitchWheel_.load() * 2.0f;
        const float target = 0.5f
            + ((float) (note >= 0 ? note : 36) + tuneSemis_ + bend - 69.0f)
                  / 120.0f;
        const float glideTarget = 0.5f
            + ((float) (note >= 0 ? note : 36) + tuneSemis_ - 69.0f)
                  / 120.0f;
        if (glideSeconds_ <= 0.0f || !gate_)
            currentPitch_ = glideTarget;
        const double coeff = glideSeconds_ > 0.0f
            ? 1.0 - std::exp(-1.0 / (glideSeconds_ * sampleRate_))
            : 1.0;
        for (int i = 0; i < num; ++i)
        {
            currentPitch_ += (float) ((glideTarget - currentPitch_) * coeff);
            pitchBuf_[(size_t) i] = currentPitch_ + bend / 120.0f;
        }
        (void) target;
        voice_.render(gateBuf_.data(), trigBuf_.data(), pitchBuf_.data(),
                      num, outBuf_.data());
    }
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        float* out = buffer.getWritePointer(ch) + start;
        std::copy(outBuf_.begin(), outBuf_.begin() + num, out);
    }
}

void BassMakerProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                      juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    uiKeys.merge(midi, numSamples); // P4.7: notes from the on-screen keyboard
    juce::MidiBuffer midiOut;

    // Panel start/stop/all-notes-off actions (GUI thread).
    const int actions = guiAction_.exchange(0);
    if (actions & 4)
        gateOff(midiOut, 0, false);
    if (actions & 2)
    {
        running_.store(false);
        seqPos_ = 0;
        samplesToNextStep_ = 0.0;
        curPage_.store(-1);
        curStep_.store(-1);
        gateOff(midiOut, 0, false);
    }
    if (actions & 1)
    {
        const bool now = !running_.load();
        running_.store(now);
        if (now)
        {
            // bmStartStop: first press clocks the first
            // element of the list.
            sequence_.clear();
            seqPos_ = 0;
            samplesToNextStep_ = 0.0;
        }
        else
            gateOff(midiOut, 0, false);
    }

    // Panel preview notes (audition while stopped).
    {
        std::vector<GuiNote> notes;
        {
            std::lock_guard<std::mutex> lock(guiMutex_);
            notes.swap(guiNotes_);
        }
        if (!running_.load())
            for (auto& n : notes)
            {
                if (n.on)
                {
                    auditionNote_ = n.note;
                    soundingNote_ = n.note;
                    velocity_ = juce::jlimit(0.05f, 1.0f,
                                             n.velocity / 127.0f);
                    gate_ = true;
                    triggerPending_ = true;
                }
                else if (auditionNote_ == n.note)
                {
                    auditionNote_ = -1;
                    gate_ = false;
                    soundingNote_ = -1;
                }
            }
    }

    // Collect MIDI-in events with positions.
    struct Ev { int at; juce::MidiMessage msg; };
    std::vector<Ev> events;
    for (auto meta : midi)
        events.push_back({juce::jlimit(0, numSamples, meta.samplePosition),
                          meta.getMessage()});

    int pos = 0;
    size_t evIdx = 0;
    while (pos < numSamples)
    {
        int next = numSamples;
        if (evIdx < events.size())
            next = std::min(next, events[evIdx].at);
        if (running_.load())
            next = std::min(next,
                            pos + (int) std::ceil(samplesToNextStep_));
        if (samplesToGateOff_ >= 0.0 && !sustainPedal_)
            next = std::min(next,
                            pos + (int) std::ceil(samplesToGateOff_));
        next = juce::jlimit(pos, numSamples, next);
        if (next > pos)
        {
            renderSegment(buffer, pos, next - pos);
            const int advanced = next - pos;
            if (running_.load())
                samplesToNextStep_ -= advanced;
            if (samplesToGateOff_ >= 0.0)
            {
                samplesToGateOff_ -= advanced;
                if (samplesToGateOff_ < 0.0)
                    samplesToGateOff_ = 0.0; // ceil overshoot
            }
            pos = next;
        }
        bool progressed = false;
        while (evIdx < events.size() && events[evIdx].at <= pos)
        {
            auto msg = events[evIdx++].msg;
            progressed = true;
            if (msg.isNoteOn())
            {
                // Root transpose: note 36 = pattern as written.
                rootOffset_ = juce::jlimit(-24, 24,
                                           msg.getNoteNumber() - 36);
                if (!running_.load())
                {
                    auditionNote_ = msg.getNoteNumber();
                    soundingNote_ = auditionNote_;
                    velocity_ = msg.getFloatVelocity();
                    cont_ = 0.5f;
                    contCutoff_ = 0.5f;
                    tuneSemis_ = 0.0f;
                    gate_ = true;
                    triggerPending_ = true;
                }
            }
            else if (msg.isNoteOff())
            {
                if (!running_.load()
                    && auditionNote_ == msg.getNoteNumber()
                    && !sustainPedal_)
                {
                    auditionNote_ = -1;
                    soundingNote_ = -1;
                    gate_ = false;
                }
            }
            else if (msg.isPitchWheel())
                pitchWheel_.store(((float) msg.getPitchWheelValue() - 8192.0f)
                                  / 8192.0f);
            else if (msg.isController() && msg.getControllerNumber() == 1)
                modWheel_.store((float) msg.getControllerValue() / 127.0f);
            else if (msg.isController() && msg.getControllerNumber() == 64)
                sustainPedal_ = msg.getControllerValue() >= 64;
            else if (msg.isAllNotesOff())
                gateOff(midiOut, pos, false);
            else if (msg.isAllSoundOff())
            {
                gateOff(midiOut, pos, true);
                running_.store(false);
            }
        }
        if (running_.load() && samplesToNextStep_ <= 0.0)
        {
            progressed = true;
            if (seqPos_ >= sequence_.size())
            {
                rng_ = rng_ * 1664525u + 1013904223u;
                sequence_ = buildSequence();
                seqPos_ = 0;
            }
            const float speed = juce::jlimit(0.0f, 1.0f, dev(512));
            const double tickMs = 10.0 + (double) speed * speed * 990.0;
            samplesToNextStep_ += tickMs * 0.001 * sampleRate_;
            if (!sequence_.empty())
                triggerStep(sequence_[seqPos_++], midiOut, pos);
            else
            {
                curPage_.store(-1);
                curStep_.store(-1);
            }
        }
        if (samplesToGateOff_ >= 0.0 && samplesToGateOff_ <= 0.0
            && !sustainPedal_)
        {
            progressed = true;
            gateOff(midiOut, pos, false);
        }
        if (!progressed && next == pos)
            break;
    }
    midi.swapWith(midiOut);
}

void BassMakerProcessor::handleBrightonMsg(int controller, int oper,
                                           int value)
{
    if (syncingToGui)
        return;
    if (controller == 0xd00 || controller == 0xe00)
    {
        std::lock_guard<std::mutex> lock(guiMutex_);
        guiNotes_.push_back({value & 127, (value >> 7) & 127,
                             controller == 0xd00, oper});
        return;
    }
    if (controller == 127 && oper == 0)
    {
        guiAction_.fetch_or(4); // all notes off seam
        return;
    }
    if (controller == 0x1002)
    {
        const float raw = (float) value * 48.0f / 16383.0f - 8.0f;
        if (oper >= 0 && oper < 532)
        {
            char id[8];
            std::snprintf(id, sizeof(id), "d%d", oper);
            if (auto* par = apvts.getParameter(id))
                par->setValueNotifyingHost(par->convertTo0to1(raw));
        }
        else if (oper == 556 && raw > 0.5f) // Start button
            guiAction_.fetch_or(1);
        else if (oper == 557 && raw > 0.5f) // Stop button
            guiAction_.fetch_or(2);
        return;
    }
    // 126 glide/tune and 0/1 CC/mod seams are sequencer
    // outputs already handled in triggerStep; preview
    // sends need no extra action.
}

juce::AudioProcessorEditor* BassMakerProcessor::createEditor()
{
#if BJ_NO_GUI
    return nullptr;
#else
    return new bj::EditorHost(*this, apvts, [this] { return std::make_unique<BassMakerEditor>(*this); }, true, &uiKeys, &presets, brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void BassMakerProcessor::getStateInformation(juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    std::vector<float> slots((size_t) BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE);
    std::vector<unsigned char> occupied((size_t) BJ_MEMORY_SLOTS);
    bjMemoryExport(slots.data(), occupied.data());
    juce::MemoryBlock memBlock;
    memBlock.append(occupied.data(), occupied.size());
    memBlock.append(slots.data(), slots.size() * sizeof(float));
    state.setProperty("brightonMemory", memBlock.toBase64Encoding(), nullptr);
    state.setProperty("sequencerRunning", running_.load(), nullptr);
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, dest);
}

void BassMakerProcessor::setStateInformation(const void* data, int size)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, size));
    if (xml != nullptr && xml->hasTagName(apvts.state.getType()))
    {
        auto state = juce::ValueTree::fromXml(*xml);
        apvts.replaceState(state);
        if (state.hasProperty("sequencerRunning"))
            running_.store((bool) state.getProperty("sequencerRunning"));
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
                    bjMemoryImport(
                        (const float*) ((const char*) memBlock.getData()
                                        + occSize),
                        (const unsigned char*) memBlock.getData());
            }
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new BassMakerProcessor();
}
