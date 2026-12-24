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

juce::AudioProcessorValueTreeState::ParameterLayout AxxeProcessor::createLayout()
{
    // Defaults = AxxeVoice::Params defaults = axxe11.mem devices
    // 0..29. Order = panel device index (brightonAxxe.c locations
    // table). lfoAutoRepeat stores the musical meaning (device 26
    // value 0 = repeat on); the editor inverts at the panel seam.
    AxxeVoice::Params d;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    p.emplace_back(floatParam("glide", "Glide", d.glide));                                 // 0
    p.emplace_back(intParam("transpose", "Transpose", 0, 2, d.transpose));                 // 1
    p.emplace_back(floatParam("vcoSineMod", "VCO LFO Sine Mod", d.vcoSineMod));            // 2
    p.emplace_back(floatParam("vcoSquareMod", "VCO LFO Square Mod", d.vcoSquareMod));      // 3
    p.emplace_back(floatParam("vcoShMod", "VCO S/H Mod", d.vcoShMod));                     // 4
    p.emplace_back(floatParam("vcoAdsrMod", "VCO ADSR Mod", d.vcoAdsrMod));                // 5
    p.emplace_back(floatParam("vcoPw", "VCO PW", d.vcoPw));                                // 6
    p.emplace_back(floatParam("vcoPwmLfo", "VCO PWM LFO", d.vcoPwmLfo));                   // 7
    p.emplace_back(floatParam("vcoPwmAdsr", "VCO PWM ADSR", d.vcoPwmAdsr));                // 8
    p.emplace_back(floatParam("lfoFreq", "LFO Freq", d.lfoFreq));                          // 9
    p.emplace_back(floatParam("mixNoise", "Mix Noise", d.mixNoise));                       // 10
    p.emplace_back(floatParam("mixRamp", "Mix VCO Ramp", d.mixRamp));                      // 11
    p.emplace_back(floatParam("mixPulse", "Mix VCO Pulse", d.mixPulse));                   // 12
    p.emplace_back(floatParam("cutoff", "VCF Cutoff", d.cutoff));                          // 13
    p.emplace_back(floatParam("resonance", "VCF Resonance", d.resonance));                 // 14
    p.emplace_back(floatParam("kbdTrack", "VCF KBD", d.kbdTrack));                         // 15
    p.emplace_back(floatParam("vcfSine", "VCF LFO Sine", d.vcfSine));                      // 16
    p.emplace_back(floatParam("vcfAdsr", "VCF ADSR", d.vcfAdsr));                          // 17
    p.emplace_back(floatParam("vcaGain", "VCA Gain", d.vcaGain));                          // 18
    p.emplace_back(floatParam("vcaAdsr", "VCA ADSR", d.vcaAdsr));                          // 19
    p.emplace_back(floatParam("attack", "Attack", d.attack));                              // 20
    p.emplace_back(floatParam("decay", "Decay", d.decay));                                 // 21
    p.emplace_back(floatParam("sustain", "Sustain", d.sustain));                           // 22
    p.emplace_back(floatParam("release", "Release", d.release));                           // 23
    p.emplace_back(boolParam("noisePink", "Pink/White", d.noisePink));                     // 24
    p.emplace_back(boolParam("multitrig", "LFO S/M (Multitrig)", d.multitrig));            // 25
    p.emplace_back(boolParam("lfoAutoRepeat", "LFO Trig (Auto Repeat)", d.lfoAutoRepeat)); // 26
    p.emplace_back(boolParam("pitchFlat", "Pitch Flat", d.pitchFlat));                     // 27
    p.emplace_back(boolParam("pitchTrill", "Pitch Trill", d.pitchTrill));                  // 28
    p.emplace_back(boolParam("pitchSharp", "Pitch Sharp", d.pitchSharp));                  // 29
    return {p.begin(), p.end()};
}

AxxeProcessor::AxxeProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjLog("processor ctor: end");
}

void AxxeProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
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

AxxeVoice::Params AxxeProcessor::readParams() const
{
    AxxeVoice::Params p;
    auto get = [this](const char* id) { return rawParam(id); };
    auto getB = [&get](const char* id) { return get(id) > 0.5f; };
    p.glide = get("glide");
    p.transpose = (int) get("transpose");
    p.vcoSineMod = get("vcoSineMod");
    p.vcoSquareMod = get("vcoSquareMod");
    p.vcoShMod = get("vcoShMod");
    p.vcoAdsrMod = get("vcoAdsrMod");
    p.vcoPw = get("vcoPw");
    p.vcoPwmLfo = get("vcoPwmLfo");
    p.vcoPwmAdsr = get("vcoPwmAdsr");
    p.lfoFreq = get("lfoFreq");
    p.mixNoise = get("mixNoise");
    p.mixRamp = get("mixRamp");
    p.mixPulse = get("mixPulse");
    p.cutoff = get("cutoff");
    p.resonance = get("resonance");
    p.kbdTrack = get("kbdTrack");
    p.vcfSine = get("vcfSine");
    p.vcfAdsr = get("vcfAdsr");
    p.vcaGain = get("vcaGain");
    p.vcaAdsr = get("vcaAdsr");
    p.attack = get("attack");
    p.decay = get("decay");
    p.sustain = get("sustain");
    p.release = get("release");
    p.noisePink = getB("noisePink");
    p.multitrig = getB("multitrig");
    p.lfoAutoRepeat = getB("lfoAutoRepeat");
    p.pitchFlat = getB("pitchFlat");
    p.pitchTrill = getB("pitchTrill");
    p.pitchSharp = getB("pitchSharp");
    p.velocity = velocity_;
    return p;
}

// ------------------------------------------------------------- mono voice

void AxxeProcessor::startNote(int note, float velocity, bool retrigger)
{
    const bool wasGated = gate_;
    currentNote_ = juce::jlimit(0, 127, note);
    velocity_ = velocity;
    gate_ = true;
    active_ = true;
    if (retrigger)
    {
        triggerPending_ = true;
        if (wasGated)
        {
            gatePulse_ = 32; // restrike: brief gate low (KEYREON)
        }
    }
    // Bristol glide: time = value^2 * glidemax (5 s default,
    // axxeController case 0), constant log-frequency rate. No
    // glide-auto switch on the Axxe: glide from the last pitch.
    glideStep_ = 0.0f;
    const float bend = pitchWheel_.load() * 2.0f;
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

void AxxeProcessor::inputNoteOn(int note, float velocity)
{
    note = juce::jlimit(0, 127, note);
    held_.erase(std::remove_if(held_.begin(), held_.end(), [note](const HeldNote& h) { return h.input == note; }),
                held_.end());
    const bool wasGated = gate_ && !held_.empty();
    held_.push_back({note, velocity, false});
    // Legato: retrigger only with multitrig (device 25) on.
    const bool retrigger = !wasGated || rawParam("multitrig") > 0.5f;
    startNote(note, velocity, retrigger);
}

void AxxeProcessor::inputNoteOff(int note)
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
        auto& last = held_.back();
        const bool retrigger = rawParam("multitrig") > 0.5f;
        startNote(last.input, last.velocity, retrigger);
    }
    else
    {
        gate_ = false; // pitch kept through release
    }
}

void AxxeProcessor::releaseHeldNotes()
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

void AxxeProcessor::allNotesOff(bool soundOff)
{
    held_.clear();
    gate_ = false;
    if (soundOff)
    {
        active_ = false;
    }
}

void AxxeProcessor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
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

    if (active_ && currentNote_ >= 0)
    {
        auto params = readParams();
        voice_.update(params);
        // PPC gtune: flat -2 st / sharp +2 st (axxeController
        // cases 16/18, gtune = 1 + (note_diff - 1) * (-2/+2)).
        // Flat wins if both are on (Bristol: last dispatch wins;
        // params cannot express order).
        const float ppcSemis = params.pitchFlat ? -2.0f : params.pitchSharp ? 2.0f : 0.0f;
        const float bendSemis = pitchWheel_.load() * 2.0f;
        const float targetPitch = 0.5f + ((float) currentNote_ + bendSemis + ppcSemis - 69.0f) / 120.0f;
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
            active_ = false; // idle voice not rendered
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

void AxxeProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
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

void AxxeProcessor::handleBrightonMsg(int controller, int oper, int value)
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
    if (controller == 127) // MIDI channel buttons: host covers this
    {
        return;
    }

    // Panel dispatch table from brightonAxxe.c axxeInit().
    // axxeInit also sends operator constants at startup (grooming
    // envelope 7,*, ADSR gain 4,4, filter mod/type 3,2 / 3,4,
    // DCO ramp/PWM flags 0,4 / 1,6, LFO sync 2,1) — constants in
    // the voice, ignored here. Transpose (device 1) never reaches
    // here: axxeTranspose only offsets the panel keyboard inside
    // Brighton. LFO Freq / LFO Trig dispatch via axxeAutoTrig,
    // which sends (126, 19, rate-or-0) and (2, 0, lfoFreq).
    switch (controller)
    {
        case 1: // DCO1 (pulse) PW; oper 6 = axxeInit PWM flag
            if (oper == 0)
            {
                setFloat("vcoPw", v);
            }
            break;
        case 2: // LFO; oper 1 = axxeInit sync constant
            if (oper == 0)
            {
                setFloat("lfoFreq", v);
            }
            break;
        case 3: // Filter; oper 2/4 = axxeInit mod amount / type
            if (oper == 0)
            {
                setFloat("cutoff", v);
            }
            else if (oper == 1)
            {
                setFloat("resonance", v);
            }
            else if (oper == 3)
            {
                setFloat("kbdTrack", v);
            }
            break;
        case 4: // ADSR; oper 4 = axxeInit gain constant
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
            else if (oper == 3)
            {
                setFloat("release", v);
            }
            break;
        case 6: // Noise
            if (oper == 1)
            {
                setBool("noisePink", value > 0);
            }
            break;
        case 126: // axxeController panel parameters
            switch (oper)
            {
                case 0:
                    setFloat("glide", v);
                    break;
                case 2:
                    setFloat("vcoSineMod", v);
                    break;
                case 3:
                    setFloat("vcoSquareMod", v);
                    break;
                case 4:
                    setFloat("vcoShMod", v);
                    break;
                case 5:
                    setFloat("vcoAdsrMod", v);
                    break;
                case 6:
                    setFloat("vcoPwmLfo", v);
                    break;
                case 7:
                    setFloat("vcoPwmAdsr", v);
                    break;
                case 8:
                    setFloat("mixNoise", v);
                    break;
                case 9:
                    setFloat("mixRamp", v);
                    break;
                case 10:
                    setFloat("mixPulse", v);
                    break;
                case 11:
                    setFloat("vcfSine", v);
                    break;
                case 12:
                    setFloat("vcfAdsr", v);
                    break;
                case 13:
                    setFloat("vcaGain", v);
                    break;
                case 14:
                    setFloat("vcaAdsr", v);
                    break;
                case 15:
                    setBool("multitrig", value > 0);
                    break;
                case 16:
                    setBool("pitchFlat", value > 0);
                    break;
                case 17:
                    setBool("pitchTrill", value > 0);
                    break;
                case 18:
                    setBool("pitchSharp", value > 0);
                    break;
                case 19:
                    setBool("lfoAutoRepeat", value > 0);
                    break;
                default:
                    break;
            }
            break;
        default:
            break;
    }
}

juce::AudioProcessorEditor* AxxeProcessor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<AxxeEditor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void AxxeProcessor::getStateInformation(juce::MemoryBlock& dest)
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

void AxxeProcessor::setStateInformation(const void* data, int size)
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
    return new AxxeProcessor();
}
