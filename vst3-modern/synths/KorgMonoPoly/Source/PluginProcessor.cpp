/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BjEditorHost.h" // P4.7 (S-V19): Classic | Simple views
#include "BjLog.h"
#include <algorithm>
#include <cmath>
#include <cstring>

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

juce::AudioProcessorValueTreeState::ParameterLayout MonoPolyProcessor::createLayout()
{
    // Defaults = MonoPolyVoice::Params defaults = monopoly11.mem,
    // in brightonPoly.c locations-table order (devices 0..55).
    MonoPolyVoice::Params d;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    auto F = [&](const char* id, const char* n, float v) { p.emplace_back(floatParam(id, n, v)); };
    auto B = [&](const char* id, const char* n, bool v) { p.emplace_back(boolParam(id, n, v)); };
    auto I = [&](const char* id, const char* n, int hi, int v) { p.emplace_back(intParam(id, n, 0, hi, v)); };
    I("osc1Wave", "Osc1 Wave", 3, d.oscWave[0]);                // 0
    I("osc1Transpose", "Osc1 Transpose", 3, d.oscTranspose[0]); // 1
    F("osc1Gain", "Osc1 Gain", d.oscGain[0]);                   // 2
    F("osc2Tune", "Osc2 Tune", d.oscTune[1]);                   // 3
    I("osc2Wave", "Osc2 Wave", 3, d.oscWave[1]);                // 4
    I("osc2Transpose", "Osc2 Transpose", 3, d.oscTranspose[1]); // 5
    F("osc2Gain", "Osc2 Gain", d.oscGain[1]);                   // 6
    F("osc3Tune", "Osc3 Tune", d.oscTune[2]);                   // 7
    I("osc3Wave", "Osc3 Wave", 3, d.oscWave[2]);                // 8
    I("osc3Transpose", "Osc3 Transpose", 3, d.oscTranspose[2]); // 9
    F("osc3Gain", "Osc3 Gain", d.oscGain[2]);                   // 10
    F("osc4Tune", "Osc4 Tune", d.oscTune[3]);                   // 11
    I("osc4Wave", "Osc4 Wave", 3, d.oscWave[3]);                // 12
    I("osc4Transpose", "Osc4 Transpose", 3, d.oscTranspose[3]); // 13
    F("osc4Gain", "Osc4 Gain", d.oscGain[3]);                   // 14
    F("cutoff", "VCF Cutoff", d.cutoff);                        // 15
    F("resonance", "VCF Resonance", d.resonance);               // 16
    F("vcfEnv", "VCF Env", d.vcfEnv);                           // 17
    F("vcfKbd", "VCF Keyboard", d.vcfKbd);                      // 18
    F("vcfAttack", "VCF Attack", d.vcfAttack);                  // 19
    F("vcfDecay", "VCF Decay", d.vcfDecay);                     // 20
    F("vcfSustain", "VCF Sustain", d.vcfSustain);               // 21
    F("vcfRelease", "VCF Release", d.vcfRelease);               // 22
    F("vcaAttack", "VCA Attack", d.vcaAttack);                  // 23
    F("vcaDecay", "VCA Decay", d.vcaDecay);                     // 24
    F("vcaSustain", "VCA Sustain", d.vcaSustain);               // 25
    F("vcaRelease", "VCA Release", d.vcaRelease);               // 26
    F("volume", "Volume", d.volume);                            // 27
    I("arpegMode", "Arpeg Mode", 2, d.arpegMode);               // 28
    F("mg1Rate", "MG1 Rate", d.mg1Rate);                        // 29
    I("mg1Wave", "MG1 Wave", 3, d.mg1Wave);                     // 30
    F("mg2Rate", "MG2 Rate / Arp Rate", d.mg2Rate);             // 31
    I("pwSource", "PW Source", 2, d.pwSource);                  // 32
    F("pwmDepth", "PWM Depth", d.pwmDepth);                     // 33
    F("pw", "Pulse Width", d.pw);                               // 34
    F("xmod", "X-Mod", d.xmod);                                 // 35
    F("modFreq", "Mod Freq", d.modFreq);                        // 36
    I("modSource", "Mod Source", 1, d.modSource);               // 37
    I("modMode", "Mod Mode", 2, d.modMode);                     // 38
    I("modSingle", "Mod Single/Double", 1, d.modSingle);        // 39
    F("glide", "Glide", d.glide);                               // 40
    F("detune", "Detune", d.detune);                            // 41
    I("transpose", "Transpose (panel kbd)", 2, d.transpose);    // 42
    F("noise", "Noise", d.noise);                               // 43
    B("multiTrigger", "Trigger (multi)", d.multiTrigger);       // 44
    B("damp", "Damp", d.damp);                                  // 45
    B("fx", "Effects On/Off", d.fx);                            // 46
    F("masterTuning", "Master Tuning", d.masterTuning);         // 47
    F("bendDepth", "Bend Depth", d.bendDepth);                  // 48
    I("bendDest", "Bend Destination", 2, d.bendDest);           // 49
    F("modDepth", "Mod Wheel Depth", d.modDepth);               // 50
    I("modDest", "Mod Wheel Destination", 2, d.modDest);        // 51
    B("hold", "Hold (chord/arp)", d.hold);                      // 52
    B("modeMono", "Mode Mono", d.modeMono);                     // 53
    B("modePoly", "Mode Poly", d.modePoly);                     // 54
    B("modeShare", "Mode Share", d.modeShare);                  // 55
    return {p.begin(), p.end()};
}

MonoPolyProcessor::MonoPolyProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjLog("processor ctor: end");
}

void MonoPolyProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    bjLog("prepareToPlay");
    allNotesOff(true);
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    voice_.setSampleRate(sampleRate_);
    monoBuf_.assign((size_t) std::max(1, samplesPerBlock), 0.0f);
}

MonoPolyVoice::Params MonoPolyProcessor::readParams() const
{
    MonoPolyVoice::Params p;
    auto get = [this](const char* id) { return rawParam(id); };
    p.oscWave[0] = (int) get("osc1Wave");
    p.oscTranspose[0] = (int) get("osc1Transpose");
    p.oscGain[0] = get("osc1Gain");
    p.oscTune[1] = get("osc2Tune");
    p.oscWave[1] = (int) get("osc2Wave");
    p.oscTranspose[1] = (int) get("osc2Transpose");
    p.oscGain[1] = get("osc2Gain");
    p.oscTune[2] = get("osc3Tune");
    p.oscWave[2] = (int) get("osc3Wave");
    p.oscTranspose[2] = (int) get("osc3Transpose");
    p.oscGain[2] = get("osc3Gain");
    p.oscTune[3] = get("osc4Tune");
    p.oscWave[3] = (int) get("osc4Wave");
    p.oscTranspose[3] = (int) get("osc4Transpose");
    p.oscGain[3] = get("osc4Gain");
    p.oscTune[0] = 0.5f;
    p.cutoff = get("cutoff");
    p.resonance = get("resonance");
    p.vcfEnv = get("vcfEnv");
    p.vcfKbd = get("vcfKbd");
    p.vcfAttack = get("vcfAttack");
    p.vcfDecay = get("vcfDecay");
    p.vcfSustain = get("vcfSustain");
    p.vcfRelease = get("vcfRelease");
    p.vcaAttack = get("vcaAttack");
    p.vcaDecay = get("vcaDecay");
    p.vcaSustain = get("vcaSustain");
    p.vcaRelease = get("vcaRelease");
    p.volume = get("volume");
    p.arpegMode = (int) get("arpegMode");
    p.mg1Rate = get("mg1Rate");
    p.mg1Wave = (int) get("mg1Wave");
    p.mg2Rate = get("mg2Rate");
    p.pwSource = (int) get("pwSource");
    p.pwmDepth = get("pwmDepth");
    p.pw = get("pw");
    p.xmod = get("xmod");
    p.modFreq = get("modFreq");
    p.modSource = (int) get("modSource");
    p.modMode = (int) get("modMode");
    p.modSingle = (int) get("modSingle");
    p.glide = get("glide");
    p.detune = get("detune");
    p.transpose = (int) get("transpose");
    p.noise = get("noise");
    p.multiTrigger = get("multiTrigger") > 0.5f;
    p.damp = get("damp") > 0.5f;
    p.fx = get("fx") > 0.5f;
    p.masterTuning = get("masterTuning");
    p.bendDepth = get("bendDepth");
    p.bendDest = (int) get("bendDest");
    p.modDepth = get("modDepth");
    p.modDest = (int) get("modDest");
    p.hold = get("hold") > 0.5f;
    p.modeMono = get("modeMono") > 0.5f;
    p.modePoly = get("modePoly") > 0.5f;
    p.modeShare = get("modeShare") > 0.5f;
    p.pitchWheel = pitchWheel_.load();
    p.modWheel = modWheel_.load();
    return p;
}

// ---------------------------------------------------------------- notes

void MonoPolyProcessor::inputNoteOn(int note, float velocity)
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
    // Voice params must be current for the assigner (mode/hold/
    // detune/trigger); update before noteOn.
    voice_.update(readParams());
    voice_.noteOn(note, velocity);
}

void MonoPolyProcessor::inputNoteOff(int note)
{
    bool known = false;
    for (auto& h : held_)
    {
        if (h.input == note)
        {
            known = true;
            if (sustainPedal_)
            {
                h.released = true; // kept until the pedal lets go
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
    voice_.update(readParams());
    voice_.noteOff(note);
}

void MonoPolyProcessor::releaseHeldNotes()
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
        voice_.update(readParams());
        voice_.noteOff(h.input);
    }
}

void MonoPolyProcessor::allNotesOff(bool soundOff)
{
    held_.clear();
    voice_.allNotesOff(soundOff);
}

void MonoPolyProcessor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
{
    if (num <= 0)
    {
        return;
    }
    if ((int) monoBuf_.size() < num)
    {
        monoBuf_.assign((size_t) num, 0.0f);
    }
    std::fill(monoBuf_.begin(), monoBuf_.begin() + num, 0.0f);

    voice_.update(readParams());
    voice_.render(num, monoBuf_.data());

    // Mono synth: duplicated to stereo.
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

void MonoPolyProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const int numSamples = buffer.getNumSamples();
    uiKeys.merge(midi, numSamples); // P4.7: notes from the on-screen keyboard

    if (panic_.exchange(false))
    {
        allNotesOff(true); // editor closed / panic: nothing stuck
    }

    // Panel keyboard notes queued from the message thread. The
    // editor makes Brighton keys momentary (re-press on release),
    // so these arrive as matched on/off pairs.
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
            break; // safety: never spin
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

void MonoPolyProcessor::handleBrightonMsg(int controller, int oper, int value)
{
    if (syncingToGui)
    {
        return;
    }
    auto setFloat = [this](const char* id, float v01) {
        if (auto* par = apvts.getParameter(id))
        {
            par->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, v01));
        }
    };
    auto setBool = [this](const char* id, bool on) {
        if (auto* par = apvts.getParameter(id))
        {
            par->setValueNotifyingHost(on ? 1.0f : 0.0f);
        }
    };
    auto setInt = [this](const char* id, int v, int hi) {
        if (auto* par = apvts.getParameter(id))
        {
            par->setValueNotifyingHost((float) juce::jlimit(0, hi, v) / (float) hi);
        }
    };
    const float v = (float) value / 16383.0f;

    // Keyboard (brightonKeyboards.h; note already includes the
    // panel transpose octave).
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
    if (controller == 0x1001) // Mods wheels (polyModCallback)
    {
        if (oper == 2) // pitch wheel, value 0..127
        {
            pitchWheel_.store(((float) value - 63.5f) / 63.5f);
        }
        else if (oper == 1) // mod wheel, value 0..127
        {
            modWheel_.store((float) value / 127.0f);
        }
        return;
    }

    // Oscillator groups: Osc1 c0, Osc2 c1, Osc3 c2, Osc4 c8.
    // polyWaveform sends (c,4,ramp)/(c,5,tri)/(c,6,pulse) plus
    // (126,22..25,pwmFlag); PW knob sends (c,0,pw) to all four.
    // Init sends (c,7,8192) sync / (c,3,max) gain: constants.
    auto oscGroup = [&](int osc) -> bool {
        static const char* waveId[4] = {"osc1Wave", "osc2Wave", "osc3Wave", "osc4Wave"};
        static const char* transpId[4] = {"osc1Transpose", "osc2Transpose", "osc3Transpose", "osc4Transpose"};
        static const char* tuneId[4] = {nullptr, "osc2Tune", "osc3Tune", "osc4Tune"};
        if (oper == 0)
        {
            setFloat("pw", v);
        }
        else if (oper == 1)
        {
            setInt(transpId[osc], value, 3);
        }
        else if (oper == 4 && value > 0)
        {
            setInt(waveId[osc], 1, 3);
        }
        else if (oper == 5 && value > 0)
        {
            setInt(waveId[osc], 0, 3);
        }
        else if (oper == 6 && value > 0)
        {
            setInt(waveId[osc], 2, 3);
        }
        else if (oper == 10 && tuneId[osc])
        {
            setFloat(tuneId[osc], v);
        }
        return true;
    };

    switch (controller)
    {
        case 0:
            oscGroup(0);
            break;
        case 1:
            oscGroup(1);
            break;
        case 2:
            oscGroup(2);
            break;
        case 8:
            oscGroup(3);
            break;
        case 3: // Filter ADSR
            if (oper == 0)
            {
                setFloat("vcfAttack", v);
            }
            else if (oper == 1)
            {
                setFloat("vcfDecay", v);
            }
            else if (oper == 2)
            {
                setFloat("vcfSustain", v);
            }
            else if (oper == 3)
            {
                setFloat("vcfRelease", v);
            }
            break;
        case 4: // Filter ((4,4,4) type init ignored)
            if (oper == 0)
            {
                setFloat("cutoff", v);
            }
            else if (oper == 1)
            {
                setFloat("resonance", v);
            }
            else if (oper == 2)
            {
                setFloat("vcfEnv", v);
            }
            else if (oper == 3)
            {
                setFloat("vcfKbd", v);
            }
            break;
        case 5: // Amp ADSR + Volume
            if (oper == 0)
            {
                setFloat("vcaAttack", v);
            }
            else if (oper == 1)
            {
                setFloat("vcaDecay", v);
            }
            else if (oper == 2)
            {
                setFloat("vcaSustain", v);
            }
            else if (oper == 3)
            {
                setFloat("vcaRelease", v);
            }
            else if (oper == 4)
            {
                setFloat("volume", v);
            }
            break;
        case 7: // Noise
            if (oper == 0)
            {
                setFloat("noise", v);
            }
            break;
        case 9: // MG1 LFO rate
            if (oper == 0)
            {
                setFloat("mg1Rate", v);
            }
            break;
        case 10: // MG2 LFO rate ((10,2,8192) init ignored)
            if (oper == 0)
            {
                setFloat("mg2Rate", v);
            }
            break;
        case 126: // polyController panel parameters
            switch (oper)
            {
                case 0:
                    setFloat("glide", v);
                    break;
                case 2:
                    setFloat("masterTuning", v);
                    break;
                case 3:
                    setInt("mg1Wave", value, 3);
                    break;
                case 4:
                    setInt("pwSource", value, 2);
                    break;
                case 5:
                    setFloat("pwmDepth", v);
                    break;
                case 6:
                    setFloat("xmod", v);
                    break;
                case 7:
                    setFloat("modFreq", v);
                    break;
                case 8:
                    setInt("modSource", value, 1);
                    break;
                case 9:
                    setInt("modMode", value, 2);
                    break;
                case 10:
                    setInt("modSingle", value, 1);
                    break;
                case 11:
                    setFloat("detune", v);
                    break;
                case 12:
                    setBool("multiTrigger", value > 0);
                    break;
                case 13:
                    setBool("damp", value > 0);
                    break;
                case 14:
                    setBool("fx", value > 0);
                    if (value > 0)
                    {
                        // polyEffect forces Mono mode (device 53
                        // paramChange also dispatches 126,19).
                        setBool("modeMono", true);
                        setBool("modePoly", false);
                        setBool("modeShare", false);
                    }
                    break;
                case 15:
                    setFloat("bendDepth", v);
                    break;
                case 16:
                    setInt("bendDest", value, 2);
                    break;
                case 17:
                    setFloat("modDepth", v);
                    break;
                case 18:
                    setInt("modDest", value, 2);
                    break;
                case 19: // Mono (unison)
                    setBool("modeMono", value > 0);
                    if (value > 0)
                    {
                        setBool("modePoly", false);
                        setBool("modeShare", false);
                    }
                    break;
                case 20: // Poly
                    if (value > 0)
                    {
                        setBool("modeMono", false);
                        setBool("modePoly", true);
                        setBool("modeShare", false);
                    }
                    break;
                case 21: // Share
                    if (value > 0)
                    {
                        setBool("modeMono", false);
                        setBool("modePoly", false);
                        setBool("modeShare", true);
                    }
                    break;
                case 22:
                case 23:
                case 24:
                case 25:
                {
                    // PWM-applied flag per osc (polyWaveform):
                    // pulse with flag = wave 2, without = wave 3.
                    static const char* waveId[4] = {"osc1Wave", "osc2Wave", "osc3Wave", "osc4Wave"};
                    const int osc = oper - 22;
                    if (rawParam(waveId[osc]) >= 2.0f)
                    {
                        setInt(waveId[osc], value > 0 ? 2 : 3, 3);
                    }
                    break;
                }
                case 26:
                    break; // arp rate: mg2Rate already set
                case 27:
                    setBool("hold", value > 0);
                    break;
                case 28:
                    setInt("arpegMode", value, 2);
                    break;
                case 30:
                    setFloat("osc1Gain", v);
                    break;
                case 31:
                    setFloat("osc2Gain", v);
                    break;
                case 32:
                    setFloat("osc3Gain", v);
                    break;
                case 33:
                    setFloat("osc4Gain", v);
                    break;
                default:
                    break;
            }
            break;
        default:
            break;
    }
    // Memory/MIDI buttons and the Transpose switch are handled
    // inside Brighton (loadMemory/saveMemory/polyTranspose in
    // BrightonShim.c / brightonPoly.c); nothing to map here.
}

juce::AudioProcessorEditor* MonoPolyProcessor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<MonoPolyEditor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void MonoPolyProcessor::getStateInformation(juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    // Brighton memory slots ride along in host state.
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

void MonoPolyProcessor::setStateInformation(const void* data, int size)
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
    return new MonoPolyProcessor();
}
