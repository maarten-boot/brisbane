/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BjEditorHost.h" // P4.7 (S-V19): Classic | Simple views
#include "BjLog.h"
#include <algorithm>
#include <cmath>

namespace {
juce::AudioParameterFloat* floatParam(const char* id, const char* name, float def)
{
    return new juce::AudioParameterFloat(juce::ParameterID{id, 1}, name, juce::NormalisableRange<float>(0.0f, 1.0f),
                                         def);
}
juce::AudioParameterBool* boolParam(const char* id, const char* name, bool def)
{
    return new juce::AudioParameterBool(juce::ParameterID{id, 1}, name, def);
}
juce::AudioParameterInt* intParam(const char* id, const char* name, int lo, int hi, int def)
{
    return new juce::AudioParameterInt(juce::ParameterID{id, 1}, name, lo, hi, def);
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout MiniProcessor::createLayout()
{
    // Defaults = MiniVoice::Params defaults = mini0.mem.
    MiniVoice::Params d;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    p.emplace_back(floatParam("tune", "Tune", d.tune));
    p.emplace_back(floatParam("glide", "Glide", d.glide));
    p.emplace_back(floatParam("modMix", "Mod", d.modMix));
    p.emplace_back(intParam("osc1Transpose", "Osc1 Transpose", 0, 5, d.osc1Transpose));
    p.emplace_back(intParam("osc2Transpose", "Osc2 Transpose", 0, 5, d.osc2Transpose));
    p.emplace_back(intParam("osc3Transpose", "Osc3 Transpose", 0, 5, d.osc3Transpose));
    p.emplace_back(floatParam("osc2Tune", "Osc2 Tuning", d.osc2Tune));
    p.emplace_back(floatParam("osc3Tune", "Osc3 Tuning", d.osc3Tune));
    p.emplace_back(intParam("osc1Wave", "Osc1 Waveform", 0, 5, d.osc1Wave));
    p.emplace_back(intParam("osc2Wave", "Osc2 Waveform", 0, 5, d.osc2Wave));
    p.emplace_back(intParam("osc3Wave", "Osc3 Waveform", 0, 5, d.osc3Wave));
    p.emplace_back(floatParam("osc1Mix", "Osc1 Mix", d.osc1Mix));
    p.emplace_back(floatParam("extMix", "Ext Mix", d.extMix));
    p.emplace_back(floatParam("osc2Mix", "Osc2 Mix", d.osc2Mix));
    p.emplace_back(floatParam("noiseMix", "Noise Mix", d.noiseMix));
    p.emplace_back(floatParam("osc3Mix", "Osc3 Mix", d.osc3Mix));
    p.emplace_back(floatParam("cutoff", "Filter Freq", d.cutoff));
    p.emplace_back(floatParam("emphasis", "Filter Emph", d.emphasis));
    p.emplace_back(floatParam("contour", "Filter Contour", d.contour));
    p.emplace_back(floatParam("filtAttack", "Filter Attack", d.filtAttack));
    p.emplace_back(floatParam("filtDecay", "Filter Decay", d.filtDecay));
    p.emplace_back(floatParam("filtSustain", "Filter Release (Sustain)", d.filtSustain));
    p.emplace_back(floatParam("attack", "Attack", d.attack));
    p.emplace_back(floatParam("decay", "Decay", d.decay));
    p.emplace_back(floatParam("sustain", "Release (Sustain)", d.sustain));
    p.emplace_back(floatParam("masterVolume", "Master Volume", d.masterVolume));
    p.emplace_back(boolParam("power", "On/Off", d.power));
    p.emplace_back(boolParam("a440", "A-440", d.a440));
    p.emplace_back(boolParam("mixOsc1", "Mix Osc1", d.mixOsc1));
    p.emplace_back(boolParam("mixExt", "Mix Ext", d.mixExt));
    p.emplace_back(boolParam("mixOsc2", "Mix Osc2", d.mixOsc2));
    p.emplace_back(boolParam("mixNoise", "Mix Noise", d.mixNoise));
    p.emplace_back(boolParam("mixOsc3", "Mix Osc3", d.mixOsc3));
    p.emplace_back(boolParam("noisePink", "White/Pink", d.noisePink));
    p.emplace_back(boolParam("oscMod1", "Osc Mod 1", d.oscMod1));
    p.emplace_back(boolParam("oscMod2", "Osc Mod 2", d.oscMod2));
    p.emplace_back(boolParam("osc3Lfo", "Osc 3 LFO", d.osc3Lfo));
    p.emplace_back(boolParam("releaseSwitch", "Release Switch", d.releaseSwitch));
    p.emplace_back(boolParam("multitrig", "Multitrig", d.multitrig));
    p.emplace_back(boolParam("filterMod", "Filter Mod", d.filterMod));
    p.emplace_back(boolParam("filterVelocity", "Filter Velocity (Key Track)", d.filterVelocity));
    p.emplace_back(boolParam("filterKbd", "Filter KBD (Vel Track)", d.filterKbd));
    return {p.begin(), p.end()};
}

MiniProcessor::MiniProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjLog("processor ctor: end");
}

void MiniProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    bjLog("prepareToPlay");
    allNotesOff(true);
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    voice_.setSampleRate(sampleRate_);
    const size_t n = (size_t) std::max(1, samplesPerBlock);
    gateBuf_.assign(n, 0.0f);
    trigBuf_.assign(n, 0.0f);
    pitchBuf_.assign(n, 0.5f);
    monoBuf_.assign(n, 0.0f);
}

MiniVoice::Params MiniProcessor::readParams() const
{
    MiniVoice::Params p;
    auto get = [this](const char* id) { return rawParam(id); };
    auto getB = [&get](const char* id) { return get(id) > 0.5f; };
    p.tune = get("tune");
    p.glide = get("glide");
    p.modMix = get("modMix");
    p.osc1Transpose = (int) get("osc1Transpose");
    p.osc2Transpose = (int) get("osc2Transpose");
    p.osc3Transpose = (int) get("osc3Transpose");
    p.osc2Tune = get("osc2Tune");
    p.osc3Tune = get("osc3Tune");
    p.osc1Wave = (int) get("osc1Wave");
    p.osc2Wave = (int) get("osc2Wave");
    p.osc3Wave = (int) get("osc3Wave");
    p.osc1Mix = get("osc1Mix");
    p.extMix = get("extMix");
    p.osc2Mix = get("osc2Mix");
    p.noiseMix = get("noiseMix");
    p.osc3Mix = get("osc3Mix");
    p.cutoff = get("cutoff");
    p.emphasis = get("emphasis");
    p.contour = get("contour");
    p.filtAttack = get("filtAttack");
    p.filtDecay = get("filtDecay");
    p.filtSustain = get("filtSustain");
    p.attack = get("attack");
    p.decay = get("decay");
    p.sustain = get("sustain");
    p.masterVolume = get("masterVolume");
    p.power = getB("power");
    p.a440 = getB("a440");
    p.mixOsc1 = getB("mixOsc1");
    p.mixExt = getB("mixExt");
    p.mixOsc2 = getB("mixOsc2");
    p.mixNoise = getB("mixNoise");
    p.mixOsc3 = getB("mixOsc3");
    p.noisePink = getB("noisePink");
    p.oscMod1 = getB("oscMod1");
    p.oscMod2 = getB("oscMod2");
    p.osc3Lfo = getB("osc3Lfo");
    p.releaseSwitch = getB("releaseSwitch");
    p.multitrig = getB("multitrig");
    p.filterMod = getB("filterMod");
    p.filterVelocity = getB("filterVelocity");
    p.filterKbd = getB("filterKbd");
    p.modWheel = modWheel_.load();
    p.velocity = velocity_;
    return p;
}

// ------------------------------------------------------------- mono voice

void MiniProcessor::startNote(int note, float velocity, bool retrigger)
{
    currentNote_ = juce::jlimit(0, 127, note);
    velocity_ = velocity;
    gate_ = true;
    active_ = true;
    if (retrigger)
    {
        triggerPending_ = true;
        if (gate_)
        {
            gatePulse_ = 32; // restrike: brief gate low (KEYREON)
        }
    }
    // Bristol glide: time = value^2 * 5 s (bristolmm.c controller 9),
    // constant log-frequency rate from the previous pitch.
    glideStep_ = 0.0f;
    const float bend = pitchWheel_.load() * 2.0f; // midi_pitch default 2
    const float targetPitch = 0.5f + ((float) currentNote_ + bend - 69.0f) / 120.0f;
    if (hasLastKey_)
    {
        const float glide = rawParam("glide");
        const double glideSeconds = (double) glide * glide * 5.0;
        if (glideSeconds > 0.0)
        {
            glideStep_ = (float) (std::abs(targetPitch - currentPitch_) / (glideSeconds * sampleRate_));
        }
        else
        {
            currentPitch_ = targetPitch;
        }
    }
    else
    {
        currentPitch_ = targetPitch;
        hasLastKey_ = true;
    }
}

void MiniProcessor::inputNoteOn(int note, float velocity)
{
    note = juce::jlimit(0, 127, note);
    held_.erase(std::remove_if(held_.begin(), held_.end(), [note](const HeldNote& h) { return h.input == note; }),
                held_.end());
    const bool wasGated = gate_ && !held_.empty();
    held_.push_back({note, velocity, false});
    // Legato: retrigger only with Multitrig on (Bristol KEYREON is
    // cleared each block when BRISTOL_MULTITRIG is off, bristolmm.c).
    const bool retrigger = !wasGated || rawParam("multitrig") > 0.5f;
    startNote(note, velocity, retrigger);
}

void MiniProcessor::inputNoteOff(int note)
{
    bool found = false;
    for (auto& h : held_)
    {
        if (h.input == note)
        {
            found = true;
            if (sustainPedal_)
            {
                h.released = true;
                return;
            }
        }
    }
    if (!found)
    {
        return;
    }
    held_.erase(std::remove_if(held_.begin(), held_.end(), [note](const HeldNote& h) { return h.input == note; }),
                held_.end());
    if (!held_.empty())
    {
        // Fall back to the most recent still-held note (legato).
        auto& last = held_.back();
        const bool retrigger = rawParam("multitrig") > 0.5f;
        startNote(last.input, last.velocity, retrigger);
    }
    else
    {
        gate_ = false; // pitch kept through release
    }
}

void MiniProcessor::releaseHeldNotes()
{
    held_.erase(std::remove_if(held_.begin(), held_.end(), [](const HeldNote& h) { return h.released; }), held_.end());
    if (held_.empty())
    {
        gate_ = false;
    }
    else
    {
        auto& last = held_.back();
        startNote(last.input, last.velocity, false);
    }
}

void MiniProcessor::allNotesOff(bool soundOff)
{
    held_.clear();
    gate_ = false;
    if (soundOff)
    {
        active_ = false;
    }
}

void MiniProcessor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
{
    if (num <= 0)
    {
        return;
    }
    if ((int) monoBuf_.size() < num)
    {
        gateBuf_.assign((size_t) num, 0.0f);
        trigBuf_.assign((size_t) num, 0.0f);
        pitchBuf_.assign((size_t) num, 0.5f);
        monoBuf_.assign((size_t) num, 0.0f);
    }
    std::fill(monoBuf_.begin(), monoBuf_.begin() + num, 0.0f);

    if (powerOn() && active_ && currentNote_ >= 0)
    {
        auto params = readParams();
        voice_.update(params);
        // gtune: +-1 semitone (bristolmm.c controller 10 operator 0:
        // gtune = 1 + (note_diff - 1) * (value * 2 - 1)).
        const double noteDiff = std::pow(2.0, 1.0 / 12.0);
        const double gtune = 1.0 + (noteDiff - 1.0) * ((double) params.tune * 2.0 - 1.0);
        const float gtuneSemis = (float) (12.0 * std::log2(gtune));
        const float bendSemis = pitchWheel_.load() * 2.0f;
        const float targetPitch = 0.5f + ((float) currentNote_ + bendSemis + gtuneSemis - 69.0f) / 120.0f;
        for (int i = 0; i < num; ++i)
        {
            gateBuf_[(size_t) i] = (gate_ && gatePulse_ <= 0) ? 1.0f : 0.0f;
            if (gatePulse_ > 0)
            {
                --gatePulse_;
            }
            if (glideStep_ > 0.0f)
            {
                const float diff = targetPitch - currentPitch_;
                if (std::abs(diff) <= glideStep_)
                {
                    currentPitch_ = targetPitch;
                    glideStep_ = 0.0f;
                }
                else
                {
                    currentPitch_ += diff > 0.0f ? glideStep_ : -glideStep_;
                }
            }
            else
            {
                currentPitch_ = targetPitch;
            }
            pitchBuf_[(size_t) i] = currentPitch_;
        }
        std::fill(trigBuf_.begin(), trigBuf_.begin() + num, 0.0f);
        if (triggerPending_)
        {
            trigBuf_[0] = 1.0f;
            triggerPending_ = false;
        }
        voice_.render(gateBuf_.data(), trigBuf_.data(), pitchBuf_.data(), num, monoBuf_.data());
        if (!gate_ && voice_.envelopeDone())
        {
            active_ = false;
        }
    }

    // A-440 reference tone (audioEngine.c a440(): sine * 48 in
    // Bristol internal levels; normalized here to 0.25 peak).
    if (powerOn() && rawParam("a440") > 0.5f)
    {
        for (int i = 0; i < num; ++i)
        {
            monoBuf_[(size_t) i] += 0.25f * (float) std::sin(a440Phase_);
            a440Phase_ += 2.0 * juce::MathConstants<double>::pi * 440.0 / sampleRate_;
            if (a440Phase_ > 2.0 * juce::MathConstants<double>::pi)
            {
                a440Phase_ -= 2.0 * juce::MathConstants<double>::pi;
            }
        }
    }

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        float* out = buffer.getWritePointer(ch) + start;
        if (ch < 2)
        {
            std::copy(monoBuf_.begin(), monoBuf_.begin() + num, out);
        }
        else
        {
            std::fill(out, out + num, 0.0f);
        }
    }
}

void MiniProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const int numSamples = buffer.getNumSamples();
    uiKeys.merge(midi, numSamples); // P4.7: notes from the on-screen keyboard

    if (panic_.exchange(false))
    {
        allNotesOff(true);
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
                    releaseHeldNotes();
                }
                sustainPedal_ = pedal;
            }
            else if (msg.isAllNotesOff())
            {
                allNotesOff(false);
            }
            else if (msg.isAllSoundOff())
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

void MiniProcessor::handleBrightonMsg(int controller, int oper, int value)
{
    if (syncingToGui)
    {
        return;
    }
    auto setFloat = [this](const char* id, float v01) {
        if (auto* p = apvts.getParameter(id))
        {
            p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, v01));
        }
    };
    auto setBool = [this](const char* id, bool on) {
        if (auto* p = apvts.getParameter(id))
        {
            p->setValueNotifyingHost(on ? 1.0f : 0.0f);
        }
    };
    auto setInt5 = [this](const char* id, int v) {
        if (auto* p = apvts.getParameter(id))
        {
            p->setValueNotifyingHost((float) juce::jlimit(0, 5, v) / 5.0f);
        }
    };
    const float v = (float) value / 16383.0f;

    if (controller == 0xd00) // BRISTOL_EVENT_KEYON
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
    if (controller == 0xf00) // BRISTOL_EVENT_PITCH
    {
        pitchWheel_.store(((float) value - 8192.0f) / 8192.0f);
        return;
    }
    if (controller == 0x1001) // mod wheel CC1 via bristolMidiControl
    {
        modWheel_.store(juce::jlimit(0.0f, 1.0f, (float) value / 127.0f));
        return;
    }

    // Panel dispatch table from brightonMini.c miniInit().
    // miniInit also sends at startup: (0,2,8192) osc1 tune centre,
    // (3,4,16383) filter env gain, (4,4,4) filter type,
    // (7,2,4096) pink amount -- constants in the voice, ignored here.
    switch (controller)
    {
        case 10:
            if (oper == 0)
            {
                setFloat("tune", v);
            }
            break;
        case 9:
            if (oper == 0)
            {
                setFloat("glide", v);
            }
            break;
        case 11:
            if (oper == 1)
            {
                setFloat("modMix", v);
            }
            break;
        case 0:
            if (oper == 1)
            {
                setInt5("osc1Transpose", value);
            }
            else if (oper == 0)
            {
                setInt5("osc1Wave", value);
            }
            else if (oper == 3)
            {
                setFloat("osc1Mix", v);
            }
            break;
        case 1:
            if (oper == 1)
            {
                setInt5("osc2Transpose", value);
            }
            else if (oper == 2)
            {
                setFloat("osc2Tune", v);
            }
            else if (oper == 0)
            {
                setInt5("osc2Wave", value);
            }
            else if (oper == 3)
            {
                setFloat("osc2Mix", v);
            }
            break;
        case 2:
            if (oper == 1)
            {
                setInt5("osc3Transpose", value);
            }
            else if (oper == 2)
            {
                setFloat("osc3Tune", v);
            }
            else if (oper == 0)
            {
                setInt5("osc3Wave", value);
            }
            else if (oper == 3)
            {
                setFloat("osc3Mix", v);
            }
            break;
        case 8:
            if (oper == 0)
            {
                setFloat("extMix", v);
            }
            break;
        case 7:
            if (oper == 0)
            {
                setFloat("noiseMix", v);
            }
            else if (oper == 1)
            {
                setBool("noisePink", value > 0);
            }
            break;
        case 4:
            if (oper == 0)
            {
                setFloat("cutoff", v);
            }
            else if (oper == 1)
            {
                setFloat("emphasis", v);
            }
            else if (oper == 2)
            {
                setFloat("contour", v);
            }
            else if (oper == 3)
            {
                setBool("filterVelocity", value > 0);
            }
            break;
        case 3:
            if (oper == 0)
            {
                setFloat("filtAttack", v);
            }
            else if (oper == 1)
            {
                setFloat("filtDecay", v);
            }
            else if (oper == 2)
            {
                setFloat("filtSustain", v);
            }
            // oper 3 = dual-decay release write, derived in voice
            break;
        case 5:
            if (oper == 0)
            {
                setFloat("attack", v);
            }
            else if (oper == 1)
            {
                setFloat("decay", v);
            }
            else if (oper == 2)
            {
                setFloat("sustain", v);
            }
            else if (oper == 4)
            {
                setFloat("masterVolume", v);
            }
            else if (oper == 5)
            {
                setBool("filterKbd", value > 0);
            }
            // oper 3 = dual-decay release write, derived in voice
            break;
        case 12:
            switch (oper)
            {
                case 0:
                    setBool("osc3Lfo", value == 0);
                    break; // tracking flag inverted
                case 1:
                    setBool("oscMod1", value > 0);
                    break;
                case 2:
                    setBool("filterMod", value > 0);
                    break;
                case 4:
                    setBool("oscMod2", value > 0);
                    break;
                case 6:
                    setBool("a440", value > 0);
                    break;
                case 7:
                    setBool("power", value > 0);
                    break;
                case 10:
                    setBool("mixOsc1", value > 0);
                    break;
                case 11:
                    setBool("mixOsc2", value > 0);
                    break;
                case 12:
                    setBool("mixOsc3", value > 0);
                    break;
                case 13:
                    setBool("mixExt", value > 0);
                    break;
                case 14:
                    setBool("mixNoise", value > 0);
                    break;
                case 15:
                    setBool("multitrig", value > 0);
                    break;
                default:
                    break;
            }
            break;
        default:
            break;
    }
    // Release switch (device 37) dispatches through miniDualDecay,
    // which writes (5,1,decay) and (5,3,release) -- it never sends
    // its own value. The editor syncs it from APVTS; panel clicks on
    // it are detected via the (5,3) release write: 1024 = switch
    // off, decay value = switch on. Handled by editor-side state:
    // see PluginEditor (release switch readback is not possible from
    // dispatch alone, so the processor infers it here).
    if (controller == 5 && oper == 3)
    {
        setBool("releaseSwitch", value != 1024);
    }
}

juce::AudioProcessorEditor* MiniProcessor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<MiniEditor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void MiniProcessor::getStateInformation(juce::MemoryBlock& dest)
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

void MiniProcessor::setStateInformation(const void* data, int size)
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
    return new MiniProcessor();
}
