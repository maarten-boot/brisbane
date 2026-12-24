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
// Arpeggiator/sequencer step length (arpeggiator.c BRISTOL_ARPEG_RATE
// / BRISTOL_SEQ_RATE): rate = 2000 + (1 - value) * samplerate.
int rateSamples(float rate01, double sampleRate)
{
    const float v = std::max(0.0f, std::min(1.0f, rate01));
    return std::max(64, (int) (2000.0 + (1.0 - (double) v) * sampleRate));
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout ProOneProcessor::createLayout()
{
    // Defaults = ProOneVoice::Params defaults = pro111.mem devices
    // 0..51 + pro1Configure tune 0.5 / volume 0.9. Order = panel
    // device index (brightonProOne.c locations table).
    ProOneVoice::Params d;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    p.emplace_back(floatParam("modFiltEnv", "Mod Filt Env", d.modFiltEnv));         // 0
    p.emplace_back(boolParam("filtEnvWheel", "Filt Env Wheel", d.filtEnvWheel));    // 1
    p.emplace_back(floatParam("modOscB", "Mod Osc B", d.modOscB));                  // 2
    p.emplace_back(boolParam("oscBWheel", "Osc B Wheel", d.oscBWheel));             // 3
    p.emplace_back(floatParam("modLfo", "Mod LFO", d.modLfo));                      // 4
    p.emplace_back(boolParam("lfoWheel", "LFO Wheel", d.lfoWheel));                 // 5
    p.emplace_back(intParam("modOscAFreq", "Mod Osc A Freq", 0, 2, d.modOscAFreq)); // 6
    p.emplace_back(intParam("modOscAPW", "Mod Osc A PW", 0, 2, d.modOscAPW));       // 7
    p.emplace_back(intParam("modOscBFreq", "Mod Osc B Freq", 0, 2, d.modOscBFreq)); // 8
    p.emplace_back(intParam("modOscBPW", "Mod Osc B PW", 0, 2, d.modOscBPW));       // 9
    p.emplace_back(intParam("modFilter", "Mod Filter", 0, 2, d.modFilter));         // 10
    p.emplace_back(floatParam("oscAFine", "Osc A Fine", d.oscAFine));               // 11
    p.emplace_back(intParam("oscAOct", "Osc A Octave", 0, 3, d.oscAOct));           // 12
    p.emplace_back(boolParam("oscASaw", "Osc A Saw", d.oscASaw));                   // 13
    p.emplace_back(boolParam("oscAPulse", "Osc A Pulse", d.oscAPulse));             // 14
    p.emplace_back(floatParam("oscAPW", "Osc A PW", d.oscAPW));                     // 15
    p.emplace_back(boolParam("oscASync", "Osc A Sync", d.oscASync));                // 16
    p.emplace_back(floatParam("oscBFine", "Osc B Fine", d.oscBFine));               // 17
    p.emplace_back(intParam("oscBOct", "Osc B Octave", 0, 3, d.oscBOct));           // 18
    p.emplace_back(boolParam("oscBSaw", "Osc B Saw", d.oscBSaw));                   // 19
    p.emplace_back(boolParam("oscBTri", "Osc B Tri", d.oscBTri));                   // 20
    p.emplace_back(boolParam("oscBPulse", "Osc B Pulse", d.oscBPulse));             // 21
    p.emplace_back(floatParam("oscBPW", "Osc B PW", d.oscBPW));                     // 22
    p.emplace_back(boolParam("oscBLfo", "Osc B LFO", d.oscBLfo));                   // 23
    p.emplace_back(boolParam("oscBKey", "Osc B Keyboard", d.oscBKey));              // 24
    p.emplace_back(floatParam("lfoRate", "LFO Rate", d.lfoRate));                   // 25
    p.emplace_back(boolParam("lfoSaw", "LFO Saw", d.lfoSaw));                       // 26
    p.emplace_back(boolParam("lfoTri", "LFO Tri", d.lfoTri));                       // 27
    p.emplace_back(boolParam("lfoPulse", "LFO Pulse", d.lfoPulse));                 // 28
    p.emplace_back(boolParam("seqOn", "SEQ 1/2", false));                           // 29
    p.emplace_back(boolParam("recPlay", "Rec/Play", false));                        // 30
    p.emplace_back(intParam("upDown", "Arp Up/Down", 0, 2, 1));                     // 31
    p.emplace_back(boolParam("metro", "Metro (Multitrig)", d.metro));               // 32
    p.emplace_back(boolParam("repeat", "Repeat", d.repeat));                        // 33
    p.emplace_back(boolParam("drone", "Drone", d.drone));                           // 34
    p.emplace_back(floatParam("mixA", "Osc A Mix", d.mixA));                        // 35
    p.emplace_back(floatParam("mixB", "Osc B Mix", d.mixB));                        // 36
    p.emplace_back(floatParam("mixNoise", "Noise Mix", d.mixNoise));                // 37
    p.emplace_back(floatParam("glide", "Glide", d.glide));                          // 38
    p.emplace_back(boolParam("glideAuto", "Glide Auto", d.glideAuto));              // 39
    p.emplace_back(floatParam("cutoff", "Cutoff", d.cutoff));                       // 40
    p.emplace_back(floatParam("emphasis", "Emphasis", d.emphasis));                 // 41
    p.emplace_back(floatParam("envAmt", "Env Amt", d.envAmt));                      // 42
    p.emplace_back(floatParam("keyAmt", "Key Amt", d.keyAmt));                      // 43
    p.emplace_back(floatParam("filtAttack", "Filter Attack", d.filtAttack));        // 44
    p.emplace_back(floatParam("filtDecay", "Filter Decay", d.filtDecay));           // 45
    p.emplace_back(floatParam("filtSustain", "Filter Sustain", d.filtSustain));     // 46
    p.emplace_back(floatParam("filtRelease", "Filter Release", d.filtRelease));     // 47
    p.emplace_back(floatParam("attack", "Attack", d.attack));                       // 48
    p.emplace_back(floatParam("decay", "Decay", d.decay));                          // 49
    p.emplace_back(floatParam("sustain", "Sustain", d.sustain));                    // 50
    p.emplace_back(floatParam("release", "Release", d.release));                    // 51
    p.emplace_back(floatParam("tune", "Tune", d.tune));                             // 52
    p.emplace_back(floatParam("masterVolume", "Master Volume", d.masterVolume));    // 53
    return {p.begin(), p.end()};
}

ProOneProcessor::ProOneProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjLog("processor ctor: end");
}

void ProOneProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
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

ProOneVoice::Params ProOneProcessor::readParams() const
{
    ProOneVoice::Params p;
    auto get = [this](const char* id) { return rawParam(id); };
    auto getB = [&get](const char* id) { return get(id) > 0.5f; };
    p.modFiltEnv = get("modFiltEnv");
    p.filtEnvWheel = getB("filtEnvWheel");
    p.modOscB = get("modOscB");
    p.oscBWheel = getB("oscBWheel");
    p.modLfo = get("modLfo");
    p.lfoWheel = getB("lfoWheel");
    p.modOscAFreq = (int) get("modOscAFreq");
    p.modOscAPW = (int) get("modOscAPW");
    p.modOscBFreq = (int) get("modOscBFreq");
    p.modOscBPW = (int) get("modOscBPW");
    p.modFilter = (int) get("modFilter");
    p.oscAFine = get("oscAFine");
    p.oscAOct = (int) get("oscAOct");
    p.oscASaw = getB("oscASaw");
    p.oscAPulse = getB("oscAPulse");
    p.oscAPW = get("oscAPW");
    p.oscASync = getB("oscASync");
    p.oscBFine = get("oscBFine");
    p.oscBOct = (int) get("oscBOct");
    p.oscBSaw = getB("oscBSaw");
    p.oscBTri = getB("oscBTri");
    p.oscBPulse = getB("oscBPulse");
    p.oscBPW = get("oscBPW");
    p.oscBLfo = getB("oscBLfo");
    p.oscBKey = getB("oscBKey");
    p.lfoRate = get("lfoRate");
    p.lfoSaw = getB("lfoSaw");
    p.lfoTri = getB("lfoTri");
    p.lfoPulse = getB("lfoPulse");
    p.metro = getB("metro");
    p.repeat = getB("repeat");
    p.drone = droneOn();
    p.mixA = get("mixA");
    p.mixB = get("mixB");
    p.mixNoise = get("mixNoise");
    p.glide = get("glide");
    p.glideAuto = getB("glideAuto");
    p.cutoff = get("cutoff");
    p.emphasis = get("emphasis");
    p.envAmt = get("envAmt");
    p.keyAmt = get("keyAmt");
    p.filtAttack = get("filtAttack");
    p.filtDecay = get("filtDecay");
    p.filtSustain = get("filtSustain");
    p.filtRelease = get("filtRelease");
    p.attack = get("attack");
    p.decay = get("decay");
    p.sustain = get("sustain");
    p.release = get("release");
    p.tune = get("tune");
    p.masterVolume = get("masterVolume");
    p.modWheel = modWheel_.load();
    p.velocity = velocity_;
    return p;
}

// ------------------------------------------------------------- mono voice

void ProOneProcessor::startNote(int note, float velocity, bool retrigger)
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
    // pro1Controller case 0), constant log-frequency rate. Auto
    // (BRISTOL_GLIDE_AUTO): no glide on the first note (midinote.c
    // lvoices == 0), i.e. when the gate was not already open.
    glideStep_ = 0.0f;
    const float bend = pitchWheel_.load() * 2.0f; // midi_pitch default 2
    const float targetPitch = 0.5f + ((float) currentNote_ + bend - 69.0f) / 120.0f;
    const bool autoSnap = rawParam("glideAuto") > 0.5f && !wasGated;
    if (hasLastKey_ && !autoSnap)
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

void ProOneProcessor::inputNoteOn(int note, float velocity)
{
    note = juce::jlimit(0, 127, note);
    // Sequencer learn (Rec/Play on): panel and host key-ons are
    // recorded, as the Bristol engine records them in learn mode.
    if (seqLearn_ && sequence_.size() < 256)
    {
        sequence_.push_back(note);
    }
    held_.erase(std::remove_if(held_.begin(), held_.end(), [note](const HeldNote& h) { return h.input == note; }),
                held_.end());
    const bool wasGated = gate_ && !held_.empty();
    held_.push_back({note, velocity, false});
    if (seqDriving() || (int) rawParam("upDown") != 1)
    {
        return; // arp/seq step engine drives the voice
    }
    // Legato: retrigger only with Metro (multitrig) on.
    const bool retrigger = !wasGated || rawParam("metro") > 0.5f;
    startNote(note, velocity, retrigger);
}

void ProOneProcessor::inputNoteOff(int note)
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
    if (seqDriving() || (int) rawParam("upDown") != 1)
    {
        if (held_.empty() && !seqDriving() && !droneOn())
        {
            gate_ = false;
        }
        return;
    }
    if (!held_.empty())
    {
        auto& last = held_.back();
        const bool retrigger = rawParam("metro") > 0.5f;
        startNote(last.input, last.velocity, retrigger);
    }
    else if (!droneOn())
    {
        gate_ = false; // pitch kept through release
    }
}

void ProOneProcessor::releaseHeldNotes()
{
    held_.erase(std::remove_if(held_.begin(), held_.end(), [](const HeldNote& h) { return h.released; }), held_.end());
    if (seqDriving() || (int) rawParam("upDown") != 1)
    {
        if (held_.empty() && !seqDriving() && !droneOn())
        {
            gate_ = false;
        }
        return;
    }
    if (held_.empty())
    {
        if (!droneOn())
        {
            gate_ = false;
        }
    }
    else
    {
        auto& last = held_.back();
        startNote(last.input, last.velocity, false);
    }
}

void ProOneProcessor::allNotesOff(bool soundOff)
{
    held_.clear();
    gate_ = false;
    if (soundOff)
    {
        active_ = false;
    }
}

// One arpeggiator/sequencer step. Arp: held notes sorted, span 3
// octaves (pro1Arpeggiate sets RANGE 2 when switched off, and the
// memory load at startup dispatches off before any use), direction
// up (slider 2) or up/down (slider 0), retrigger each step
// (ARPEG_TRIGGER 1). Seq: learned notes in order, span 1, dir up,
// retrigger each step (SEQ_TRIGGER 1).
void ProOneProcessor::stepArpSeq()
{
    stepCountdown_ = rateSamples(rawParam("lfoRate"), sampleRate_);
    if (seqDriving())
    {
        const int note = sequence_[seqIndex_ % sequence_.size()];
        seqIndex_ = (seqIndex_ + 1) % sequence_.size();
        startNote(note, 0.9f, true);
        return;
    }
    if (!arpDriving())
    {
        return;
    }
    std::vector<int> notes;
    for (auto& h : held_)
    {
        if (!h.released)
        {
            notes.push_back(h.input);
        }
    }
    if (notes.empty())
    {
        return;
    }
    std::sort(notes.begin(), notes.end());
    notes.erase(std::unique(notes.begin(), notes.end()), notes.end());
    std::vector<int> expanded;
    for (int octave = 0; octave < 3; ++octave)
    {
        for (int n : notes)
        {
            if (n + octave * 12 <= 127)
            {
                expanded.push_back(n + octave * 12);
            }
        }
    }
    if ((int) rawParam("upDown") == 0 && expanded.size() > 2)
    {
        std::vector<int> seq = expanded;
        for (int i = (int) expanded.size() - 2; i >= 1; --i)
        {
            seq.push_back(expanded[(size_t) i]);
        }
        expanded = seq;
    }
    const int note = expanded[arpIndex_ % expanded.size()];
    arpIndex_ = (arpIndex_ + 1) % expanded.size();
    startNote(note, held_.back().velocity, true);
}

void ProOneProcessor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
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

    // Drone: gate forced open on the last note (BRISTOL_HOLD).
    if (droneOn() && currentNote_ >= 0 && !gate_)
    {
        gate_ = true;
        active_ = true;
    }

    if (active_ && currentNote_ >= 0)
    {
        auto params = readParams();
        voice_.update(params);
        // gtune: +-1 semitone (pro1Controller case 2:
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

void ProOneProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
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
        std::vector<GuiMsg> msgs;
        {
            std::lock_guard<std::mutex> lock(guiMutex_);
            notes.swap(guiNotes_);
            msgs.swap(guiMsgs_);
        }
        for (auto& m : msgs)
        {
            if (m.controller == 0x1003) // save sequence with slot
            {
                seqSlots_[m.oper] = sequence_;
            }
            else if (m.controller == 0x1004) // load sequence from slot
            {
                auto it = seqSlots_.find(m.oper);
                if (it != seqSlots_.end())
                {
                    sequence_ = it->second;
                    seqIndex_ = 0;
                }
            }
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

    // Mode transitions (direct / arp / seq).
    const int mode = seqDriving() ? 2 : arpDriving() ? 1 : 0;
    if (mode != lastMode_)
    {
        if (mode == 0)
        {
            if (!held_.empty())
            {
                startNote(held_.back().input, held_.back().velocity, true);
            }
            else if (!droneOn())
            {
                gate_ = false;
            }
        }
        else
        {
            arpIndex_ = 0;
            seqIndex_ = 0;
            stepArpSeq();
        }
        lastMode_ = mode;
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
        const bool stepping = seqDriving() || arpDriving();
        if (stepping)
        {
            nextEvent = std::min(nextEvent, pos + std::max(1, stepCountdown_));
        }
        if (nextEvent > pos)
        {
            renderSegment(buffer, pos, nextEvent - pos);
            if (stepping)
            {
                stepCountdown_ -= (nextEvent - pos);
            }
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
                if (!droneOn())
                {
                    allNotesOff(false);
                }
                else
                {
                    held_.clear();
                }
            }
            else if (msg.isAllSoundOff()) // CC120
            {
                allNotesOff(true);
            }
        }
        if ((seqDriving() || arpDriving()) && stepCountdown_ <= 0 && pos < numSamples)
        {
            stepArpSeq();
            progressed = true;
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

void ProOneProcessor::handleBrightonMsg(int controller, int oper, int value)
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
    auto setInt = [this](const char* id, int v, int hi) {
        if (auto* p = apvts.getParameter(id))
        {
            p->setValueNotifyingHost((float) juce::jlimit(0, hi, v) / (float) hi);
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
    if (controller == 0x1003 || controller == 0x1004)
    {
        std::lock_guard<std::mutex> lock(guiMutex_);
        guiMsgs_.push_back({controller, oper, value});
        return;
    }
    if (controller == 127) // pro1Hold / pro1Midi
    {
        if (oper == 0 && (value & ~1) == 0xc00) // BRISTOL_HOLD|on
        {
            setBool("drone", (value & 1) != 0);
        }
        return; // MIDI channel buttons: host channel covers this
    }
    if (controller == 64) // BRISTOL_ARPEGGIATOR (seq/arp routines)
    {
        switch (oper)
        {
            case 0: // ARPEG_ENABLE: derive slider from dir state
                if (value == 0)
                {
                    setInt("upDown", 1, 2);
                }
                break;
            case 1: // ARPEG_DIR: 2 = up, 1 = up/down
                setInt("upDown", value == 2 ? 2 : 0, 2);
                break;
            case 32: // SEQ_ENABLE
                setBool("seqOn", value != 0);
                break;
            case 38: // SEQ_RESEQ: 1 = learn start, 0 = learn end
                if (value != 0)
                {
                    seqLearn_ = true;
                    sequence_.clear();
                    seqIndex_ = 0;
                    setBool("recPlay", true);
                }
                else
                {
                    seqLearn_ = false;
                    setBool("recPlay", false);
                }
                break;
            case 39: // SEQ_KEY (fillSequencer; unused, see shim)
                if (sequence_.size() < 256)
                {
                    sequence_.push_back(juce::jlimit(0, 127, value));
                }
                break;
            default: // range/rate/trigger: constants in stepArpSeq
                break;
        }
        return;
    }

    // Panel dispatch table from brightonProOne.c pro1Init().
    // pro1Init also sends at startup: (3,5,0) filter env velocity
    // off, (2,1,1) LFO retrigger, (4,4,4) filter type -- constants
    // in the voice, ignored here.
    switch (controller)
    {
        case 0: // Osc A
            if (oper == 0)
            {
                setFloat("oscAPW", v);
            }
            else if (oper == 1)
            {
                setInt("oscAOct", value, 3);
            }
            else if (oper == 2)
            {
                setFloat("oscAFine", v);
            }
            else if (oper == 4)
            {
                setBool("oscASaw", value > 0);
            }
            else if (oper == 6)
            {
                setBool("oscAPulse", value > 0);
            }
            else if (oper == 7)
            {
                setBool("oscASync", value > 0);
            }
            break;
        case 1: // Osc B
            if (oper == 0)
            {
                setFloat("oscBPW", v);
            }
            else if (oper == 1)
            {
                setInt("oscBOct", value, 3);
            }
            else if (oper == 2)
            {
                setFloat("oscBFine", v);
            }
            else if (oper == 4)
            {
                setBool("oscBSaw", value > 0);
            }
            else if (oper == 5)
            {
                setBool("oscBTri", value > 0);
            }
            else if (oper == 6)
            {
                setBool("oscBPulse", value > 0);
            }
            break;
        case 2: // LFO (rate also sent as arp/seq rate, controller 64)
            if (oper == 0)
            {
                setFloat("lfoRate", v);
            }
            break;
        case 3: // Filter ADSR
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
            else if (oper == 3)
            {
                setFloat("filtRelease", v);
            }
            else if (oper == 4)
            {
                setFloat("modFiltEnv", v);
            }
            break;
        case 4: // Filter
            if (oper == 0)
            {
                setFloat("cutoff", v);
            }
            else if (oper == 1)
            {
                setFloat("emphasis", v);
            }
            else if (oper == 3)
            {
                setFloat("keyAmt", v);
            }
            break;
        case 5: // Amp ADSR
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
            else if (oper == 4)
            {
                setFloat("masterVolume", v);
            }
            break;
        case 126: // pro1Controller panel parameters
            switch (oper)
            {
                case 0:
                    setFloat("glide", v);
                    break;
                case 2:
                    setFloat("tune", v);
                    break;
                case 3:
                    setBool("filtEnvWheel", value > 0);
                    break;
                case 4:
                    setFloat("modOscB", v);
                    break;
                case 5:
                    setBool("oscBWheel", value > 0);
                    break;
                case 6:
                    setFloat("modLfo", v);
                    break;
                case 7:
                    setBool("lfoWheel", value > 0);
                    break;
                case 8:
                    setBool("glideAuto", value > 0);
                    break;
                case 9:
                    setBool("repeat", value > 0);
                    break;
                case 10:
                    setInt("modOscAFreq", value, 2);
                    break;
                case 11:
                    setInt("modOscAPW", value, 2);
                    break;
                case 12:
                    setInt("modOscBFreq", value, 2);
                    break;
                case 13:
                    setInt("modOscBPW", value, 2);
                    break;
                case 14:
                    setInt("modFilter", value, 2);
                    break;
                case 18:
                    setBool("oscBLfo", value > 0);
                    break;
                case 19:
                    setBool("oscBKey", value > 0);
                    break;
                case 20:
                    setFloat("mixA", v);
                    break;
                case 21:
                    setFloat("mixB", v);
                    break;
                case 22:
                    setFloat("mixNoise", v);
                    break;
                case 23:
                    setFloat("envAmt", v);
                    break;
                case 24:
                    setBool("lfoSaw", value > 0);
                    break;
                case 25:
                    setBool("lfoTri", value > 0);
                    break;
                case 26:
                    setBool("lfoPulse", value > 0);
                    break;
                case 27:
                    setBool("metro", value > 0);
                    break;
                case 28:
                    setBool("drone", value > 0);
                    break;
                default:
                    break;
            }
            break;
        default:
            break;
    }
}

juce::AudioProcessorEditor* ProOneProcessor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<ProOneEditor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void ProOneProcessor::getStateInformation(juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    std::vector<float> slots((size_t) BJ_MEMORY_SLOTS * BJ_MEMORY_ACTIVE);
    std::vector<unsigned char> occupied((size_t) BJ_MEMORY_SLOTS);
    bjMemoryExport(slots.data(), occupied.data());
    juce::MemoryBlock memBlock;
    memBlock.append(occupied.data(), occupied.size());
    memBlock.append(slots.data(), slots.size() * sizeof(float));
    state.setProperty("brightonMemory", memBlock.toBase64Encoding(), nullptr);
    // Current sequence + per-slot sequences.
    juce::StringArray seqParts;
    for (int n : sequence_)
    {
        seqParts.add(juce::String(n));
    }
    state.setProperty("proOneSequence", seqParts.joinIntoString(","), nullptr);
    juce::StringArray slotParts;
    for (auto& kv : seqSlots_)
    {
        juce::StringArray notes;
        for (int n : kv.second)
        {
            notes.add(juce::String(n));
        }
        slotParts.add(juce::String(kv.first) + ":" + notes.joinIntoString(","));
    }
    state.setProperty("proOneSeqSlots", slotParts.joinIntoString(";"), nullptr);
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, dest);
}

void ProOneProcessor::setStateInformation(const void* data, int size)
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
        sequence_.clear();
        for (auto& tok : juce::StringArray::fromTokens(state.getProperty("proOneSequence").toString(), ",", ""))
        {
            if (tok.isNotEmpty())
            {
                sequence_.push_back(juce::jlimit(0, 127, tok.getIntValue()));
            }
        }
        seqSlots_.clear();
        for (auto& part : juce::StringArray::fromTokens(state.getProperty("proOneSeqSlots").toString(), ";", ""))
        {
            auto colon = part.indexOfChar(':');
            if (colon <= 0)
            {
                continue;
            }
            std::vector<int> notes;
            for (auto& tok : juce::StringArray::fromTokens(part.substring(colon + 1), ",", ""))
            {
                if (tok.isNotEmpty())
                {
                    notes.push_back(juce::jlimit(0, 127, tok.getIntValue()));
                }
            }
            seqSlots_[part.substring(0, colon).getIntValue()] = notes;
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ProOneProcessor();
}
