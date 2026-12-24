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
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout ProphetProcessor::createLayout()
{
    // Defaults = ProphetVoice::Params defaults = prophet5211.mem
    // (devices 0..46) plus Chorus devices 47..50 from the same file.
    ProphetVoice::Params d;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    p.emplace_back(floatParam("polyModFilt", "PolyMod Filter Env", d.polyModFilt));
    p.emplace_back(floatParam("polyModOscB", "PolyMod Osc B", d.polyModOscB));
    p.emplace_back(boolParam("pmFreqA", "PolyMod Freq A", d.pmFreqA));
    p.emplace_back(boolParam("pmPwA", "PolyMod PW A", d.pmPwA));
    p.emplace_back(boolParam("pmFilter", "PolyMod Filter", d.pmFilter));
    p.emplace_back(floatParam("lfoFreq", "LFO Frequency", d.lfoFreq));
    p.emplace_back(boolParam("lfoRamp", "LFO Ramp", d.lfoRamp));
    p.emplace_back(boolParam("lfoTri", "LFO Triangle", d.lfoTri));
    p.emplace_back(boolParam("lfoSquare", "LFO Square", d.lfoSquare));
    p.emplace_back(floatParam("wheelMix", "Wheel Mix (Noise/LFO)", d.wheelMix));
    p.emplace_back(boolParam("wmFreqA", "WheelMod Freq A", d.wmFreqA));
    p.emplace_back(boolParam("wmFreqB", "WheelMod Freq B", d.wmFreqB));
    p.emplace_back(boolParam("wmPwA", "WheelMod PW A", d.wmPwA));
    p.emplace_back(boolParam("wmPwB", "WheelMod PW B", d.wmPwB));
    p.emplace_back(boolParam("wmFilter", "WheelMod Filter", d.wmFilter));
    p.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"oscATranspose", 1}, "Osc A Transpose", 0,
                                                          5, d.oscATranspose));
    p.emplace_back(boolParam("oscARamp", "Osc A Sawtooth", d.oscARamp));
    p.emplace_back(boolParam("oscAPulse", "Osc A Pulse", d.oscAPulse));
    p.emplace_back(floatParam("oscAPW", "Osc A Pulse Width", d.oscAPW));
    p.emplace_back(boolParam("oscASync", "Osc A Sync", d.oscASync));
    p.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"oscBTranspose", 1}, "Osc B Transpose", 0,
                                                          5, d.oscBTranspose));
    p.emplace_back(floatParam("oscBTune", "Osc B Tuning", d.oscBTune));
    p.emplace_back(boolParam("oscBRamp", "Osc B Sawtooth", d.oscBRamp));
    p.emplace_back(boolParam("oscBTri", "Osc B Triangle", d.oscBTri));
    p.emplace_back(boolParam("oscBPulse", "Osc B Pulse", d.oscBPulse));
    p.emplace_back(floatParam("oscBPW", "Osc B Pulse Width", d.oscBPW));
    p.emplace_back(boolParam("oscBLfo", "Osc B LFO", d.oscBLfo));
    p.emplace_back(boolParam("oscBKbd", "Osc B Keyboard", d.oscBKbd));
    p.emplace_back(floatParam("glide", "Glide", d.glide));
    p.emplace_back(boolParam("unison", "Unison", d.unison));
    p.emplace_back(floatParam("mixA", "Mixer Osc A", d.mixA));
    p.emplace_back(floatParam("mixB", "Mixer Osc B", d.mixB));
    p.emplace_back(floatParam("mixNoise", "Mixer Noise", d.mixNoise));
    p.emplace_back(floatParam("cutoff", "VCF Cutoff", d.cutoff));
    p.emplace_back(floatParam("resonance", "VCF Resonance", d.resonance));
    p.emplace_back(floatParam("vcfEnv", "VCF Envelope Amt", d.vcfEnv));
    p.emplace_back(boolParam("vcfKbd", "VCF Keyboard", d.vcfKbd));
    p.emplace_back(floatParam("vcfAttack", "VCF Attack", d.vcfAttack));
    p.emplace_back(floatParam("vcfDecay", "VCF Decay", d.vcfDecay));
    p.emplace_back(floatParam("vcfSustain", "VCF Sustain", d.vcfSustain));
    p.emplace_back(floatParam("vcfRelease", "VCF Release", d.vcfRelease));
    p.emplace_back(floatParam("vcaAttack", "VCA Attack", d.vcaAttack));
    p.emplace_back(floatParam("vcaDecay", "VCA Decay", d.vcaDecay));
    p.emplace_back(floatParam("vcaSustain", "VCA Sustain", d.vcaSustain));
    p.emplace_back(floatParam("vcaRelease", "VCA Release", d.vcaRelease));
    p.emplace_back(floatParam("masterTuning", "Master Tuning", d.masterTuning));
    p.emplace_back(floatParam("masterVolume", "Master Volume", d.masterVolume));
    // Chorus devices 47..50 (in memory, ACTIVE_DEVS = 51).
    // Defaults from prophet5211.mem.
    p.emplace_back(floatParam("chorusSpeed", "Chorus Speed", 0.05511811f));
    p.emplace_back(floatParam("chorusDepth", "Chorus Depth", 0.53993207f));
    p.emplace_back(floatParam("chorusPhase", "Chorus Phase", 0.05511811f));
    p.emplace_back(floatParam("chorusGain", "Chorus Gain", 0.55905509f));
    // Device 52, not in memory (ACTIVE_DEVS = 51).
    p.emplace_back(boolParam("a440", "A-440", false));
    return {p.begin(), p.end()};
}

ProphetProcessor::ProphetProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjLog("processor ctor: end");
}

void ProphetProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    bjLog("prepareToPlay");
    allNotesOff(true);
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    for (auto& v : voices_)
    {
        v.voice.setSampleRate(sampleRate_);
    }
    global_.setSampleRate(sampleRate_);
    const size_t n = (size_t) std::max(1, samplesPerBlock);
    gateBuf_.assign(n, 0.0f);
    trigBuf_.assign(n, 0.0f);
    pitchBuf_.assign(n, 0.5f);
    monoBuf_.assign(n, 0.0f);
    mixBuf_.assign(n, 0.0f);
    chorusL_.assign(n, 0.0f);
    chorusR_.assign(n, 0.0f);
    chorus_.prepare(sampleRate_);
}

ProphetVoice::Params ProphetProcessor::readParams() const
{
    ProphetVoice::Params p;
    auto get = [this](const char* id) { return rawParam(id); };
    p.polyModFilt = get("polyModFilt");
    p.polyModOscB = get("polyModOscB");
    p.pmFreqA = get("pmFreqA") > 0.5f;
    p.pmPwA = get("pmPwA") > 0.5f;
    p.pmFilter = get("pmFilter") > 0.5f;
    p.lfoFreq = get("lfoFreq");
    p.lfoRamp = get("lfoRamp") > 0.5f;
    p.lfoTri = get("lfoTri") > 0.5f;
    p.lfoSquare = get("lfoSquare") > 0.5f;
    p.wheelMix = get("wheelMix");
    p.wmFreqA = get("wmFreqA") > 0.5f;
    p.wmFreqB = get("wmFreqB") > 0.5f;
    p.wmPwA = get("wmPwA") > 0.5f;
    p.wmPwB = get("wmPwB") > 0.5f;
    p.wmFilter = get("wmFilter") > 0.5f;
    p.oscATranspose = (int) get("oscATranspose");
    p.oscARamp = get("oscARamp") > 0.5f;
    p.oscAPulse = get("oscAPulse") > 0.5f;
    p.oscAPW = get("oscAPW");
    p.oscASync = get("oscASync") > 0.5f;
    p.oscBTranspose = (int) get("oscBTranspose");
    p.oscBTune = get("oscBTune");
    p.oscBRamp = get("oscBRamp") > 0.5f;
    p.oscBTri = get("oscBTri") > 0.5f;
    p.oscBPulse = get("oscBPulse") > 0.5f;
    p.oscBPW = get("oscBPW");
    p.oscBLfo = get("oscBLfo") > 0.5f;
    p.oscBKbd = get("oscBKbd") > 0.5f;
    p.glide = get("glide");
    p.unison = get("unison") > 0.5f;
    p.mixA = get("mixA");
    p.mixB = get("mixB");
    p.mixNoise = get("mixNoise");
    p.cutoff = get("cutoff");
    p.resonance = get("resonance");
    p.vcfEnv = get("vcfEnv");
    p.vcfKbd = get("vcfKbd") > 0.5f;
    p.vcfAttack = get("vcfAttack");
    p.vcfDecay = get("vcfDecay");
    p.vcfSustain = get("vcfSustain");
    p.vcfRelease = get("vcfRelease");
    p.vcaAttack = get("vcaAttack");
    p.vcaDecay = get("vcaDecay");
    p.vcaSustain = get("vcaSustain");
    p.vcaRelease = get("vcaRelease");
    p.masterTuning = get("masterTuning");
    p.masterVolume = get("masterVolume");
    p.modWheel = modWheel_.load();
    return p;
}

// ---------------------------------------------------------------- voices

void ProphetProcessor::voiceNoteOn(int note, float velocity)
{
    note = juce::jlimit(0, 127, note);
    // Unison (BRISTOL_V_UNISON): the same note goes to every voice
    // (midinote.c voices = voicecount). Otherwise allocate one:
    // same-note gated voice, then free, then oldest releasing,
    // then steal the oldest gated voice.
    std::vector<Voice*> targets;
    if (rawParam("unison") > 0.5f)
    {
        for (auto& v : voices_)
        {
            targets.push_back(&v);
        }
    }
    else
    {
        Voice* target = nullptr;
        for (auto& v : voices_)
        {
            if (v.active && v.gate && v.note == note)
            {
                target = &v;
            }
        }
        if (target == nullptr)
        {
            for (auto& v : voices_)
            {
                if (!v.active)
                {
                    target = &v;
                    break;
                }
            }
        }
        if (target == nullptr)
        {
            for (auto& v : voices_)
            {
                if (!v.gate && (target == nullptr || v.age < target->age))
                {
                    target = &v;
                }
            }
        }
        if (target == nullptr)
        {
            target = &voices_[0];
            for (auto& v : voices_)
            {
                if (v.age < target->age)
                {
                    target = &v;
                }
            }
        }
        targets.push_back(target);
    }

    const float bend = pitchWheel_.load() * 2.0f; // midi_pitch default 2
    const float targetPitch = 0.5f + ((float) note + bend - 69.0f) / 120.0f;
    const float glide = rawParam("glide");
    const double glideSeconds = (double) glide * glide * 5.0; // glidemax 5

    for (auto* target : targets)
    {
        const bool hadLastKey = target->note >= 0;
        target->note = note;
        target->gate = true;
        target->active = true;
        target->triggerPending = true;
        target->velocity = velocity;
        target->age = ++ageCounter_;
        // Bristol glide: time = value^2 * glidemax, constant
        // log-frequency rate reaching the target in that time.
        // No last key => no glide, start on pitch (fillFreqBuf).
        target->glideStep = 0.0f;
        if (hadLastKey && glideSeconds > 0.0)
        {
            target->glideStep = (float) (std::abs(targetPitch - target->currentPitch) / (glideSeconds * sampleRate_));
        }
        if (!hadLastKey)
        {
            target->currentPitch = targetPitch;
        }
    }
}

void ProphetProcessor::voiceNoteOff(int note)
{
    for (auto& v : voices_)
    {
        if (v.active && v.gate && v.note == note)
        {
            v.gate = false; // pitch (v.note) is kept through release
        }
    }
}

void ProphetProcessor::inputNoteOn(int note, float velocity)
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
    voiceNoteOn(note, velocity);
}

void ProphetProcessor::inputNoteOff(int note)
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
    voiceNoteOff(note);
}

void ProphetProcessor::releaseHeldNotes()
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
        voiceNoteOff(h.input);
    }
}

void ProphetProcessor::allNotesOff(bool soundOff)
{
    held_.clear();
    for (auto& v : voices_)
    {
        v.gate = false;
        if (soundOff)
        {
            v.active = false;
        }
    }
}

void ProphetProcessor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
{
    if (num <= 0)
    {
        return;
    }
    if ((int) mixBuf_.size() < num)
    {
        gateBuf_.assign((size_t) num, 0.0f);
        trigBuf_.assign((size_t) num, 0.0f);
        pitchBuf_.assign((size_t) num, 0.5f);
        monoBuf_.assign((size_t) num, 0.0f);
        mixBuf_.assign((size_t) num, 0.0f);
        chorusL_.assign((size_t) num, 0.0f);
        chorusR_.assign((size_t) num, 0.0f);
    }
    std::fill(mixBuf_.begin(), mixBuf_.begin() + num, 0.0f);

    auto params = readParams();
    // Global preops run every block (LFO free-runs, as in Bristol).
    global_.update(params);
    global_.render(num);

    // Master tuning gtune = 1 + (note_diff - 1) * (value*2 - 1),
    // note_diff = 2^(1/12) (prophetController case 2).
    const double gtune = 1.0 + (std::pow(2.0, 1.0 / 12.0) - 1.0) * ((double) params.masterTuning * 2.0 - 1.0);
    const float gtuneSemis = (float) (12.0 * std::log2(gtune));
    const float bendSemis = pitchWheel_.load() * 2.0f;

    for (auto& v : voices_)
    {
        if (!v.active)
        {
            continue; // never render idle voices
        }
        auto p = params;
        p.velocity = v.velocity;
        v.voice.update(p);

        std::fill(gateBuf_.begin(), gateBuf_.begin() + num, v.gate ? 1.0f : 0.0f);
        std::fill(trigBuf_.begin(), trigBuf_.begin() + num, 0.0f);
        if (v.triggerPending)
        {
            trigBuf_[0] = 1.0f;
            v.triggerPending = false;
        }
        // Pitch from the voice's own note, held through release.
        // Glide moves currentPitch toward it; bend/gtune add on top.
        const float targetPitch = 0.5f + ((float) v.note + bendSemis + gtuneSemis - 69.0f) / 120.0f;
        const float glideTarget = 0.5f + ((float) v.note + bendSemis - 69.0f) / 120.0f;
        for (int i = 0; i < num; ++i)
        {
            if (v.glideStep > 0.0f)
            {
                const float diff = glideTarget - v.currentPitch;
                if (std::abs(diff) <= v.glideStep)
                {
                    v.currentPitch = glideTarget;
                    v.glideStep = 0.0f;
                }
                else
                {
                    v.currentPitch += diff > 0.0f ? v.glideStep : -v.glideStep;
                }
                pitchBuf_[(size_t) i] = v.currentPitch + gtuneSemis / 120.0f;
            }
            else
            {
                v.currentPitch = glideTarget;
                pitchBuf_[(size_t) i] = targetPitch;
            }
        }

        std::fill(monoBuf_.begin(), monoBuf_.begin() + num, 0.0f);
        v.voice.render(gateBuf_.data(), trigBuf_.data(), pitchBuf_.data(), global_.wmod(), global_.noise(), num,
                       monoBuf_.data());
        for (int i = 0; i < num; ++i)
        {
            mixBuf_[(size_t) i] += monoBuf_[(size_t) i];
        }

        if (!v.gate && v.voice.envelopeDone())
        {
            v.active = false;
        }
    }

    // A-440 reference sine (audioEngine a440(), amplitude
    // normalized to port scale).
    if (rawParam("a440") > 0.5f)
    {
        const double step = 2.0 * juce::MathConstants<double>::pi * 440.0 / sampleRate_;
        for (int i = 0; i < num; ++i)
        {
            mixBuf_[(size_t) i] += 0.25f * (float) std::sin(a440Phase_);
            a440Phase_ += step;
            if (a440Phase_ > 2.0 * juce::MathConstants<double>::pi)
            {
                a440Phase_ -= 2.0 * juce::MathConstants<double>::pi;
            }
        }
    }

    // Stereo dimensionD chorus (Bristol effect[0], always in the
    // chain; Chorus knobs via prophetController cases 30..33).
    chorus_.setParams(rawParam("chorusSpeed"), rawParam("chorusDepth"), rawParam("chorusPhase"),
                      rawParam("chorusGain"));
    chorus_.process(mixBuf_.data(), chorusL_.data(), chorusR_.data(), num);
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        float* out = buffer.getWritePointer(ch) + start;
        if (ch == 0)
        {
            std::copy(chorusL_.begin(), chorusL_.begin() + num, out);
        }
        else if (ch == 1)
        {
            std::copy(chorusR_.begin(), chorusR_.begin() + num, out);
        }
        else
        {
            std::fill(out, out + num, 0.0f);
        }
    }
}

void ProphetProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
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
            if (n.note < 0)
            {
                allNotesOff(false); // panel Release button
            }
            else if (n.on)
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

void ProphetProcessor::handleBrightonMsg(int controller, int oper, int value)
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

    // Keyboard / pitch / mod wheel (brightonKeyboards.h).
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
    if (controller == 127)
    {
        // Release button (midiRelease): BRISTOL_ALL_NOTES_OFF.
        // MIDI channel buttons: BRISTOL_MIDICHANNEL|chan, host
        // channel covers this.
        if (value == 0x800)
        {
            std::lock_guard<std::mutex> lock(guiMutex_);
            guiNotes_.push_back({-1, false}); // drained as all-notes-off
        }
        return;
    }

    // Panel dispatch table from brightonProphet52.c prophet52Init().
    // prophetInit also sends at startup: (0,2,8192) Osc A tune,
    // (3,4,16383) filter env gain, (4,4,4) filter type, (126,36,
    // 16383) postops gain -- constants in the voice, ignored here.
    // Tune button (multiTune) sends (0,2,8191) plus paramChanges
    // on devices 45/21, which arrive as (126,2) and (1,2) below.
    switch (controller)
    {
        case 0: // Osc A
            if (oper == 0)
            {
                setFloat("oscAPW", v);
            }
            else if (oper == 1)
            {
                setInt("oscATranspose", value, 5);
            }
            else if (oper == 4)
            {
                setBool("oscARamp", value > 0);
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
                setInt("oscBTranspose", value, 5);
            }
            else if (oper == 2)
            {
                setFloat("oscBTune", v);
            }
            else if (oper == 4)
            {
                setBool("oscBRamp", value > 0);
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
        case 2: // LFO
            if (oper == 0)
            {
                setFloat("lfoFreq", v);
            }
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
        case 4: // Filter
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
                setBool("vcfKbd", value > 0);
            }
            break;
        case 5: // Amp ADSR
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
                setFloat("masterVolume", v);
            }
            break;
        case 126: // prophetController panel parameters
            switch (oper)
            {
                case 0:
                    setFloat("glide", v);
                    break;
                case 1:
                    setBool("unison", value > 0);
                    break;
                case 2:
                    setFloat("masterTuning", v);
                    break;
                case 3:
                    setBool("a440", value > 0);
                    break;
                case 6:
                    setFloat("polyModFilt", v);
                    break;
                case 7:
                    setFloat("polyModOscB", v);
                    break;
                case 8:
                    setBool("pmFreqA", value > 0);
                    break;
                case 9:
                    setBool("pmPwA", value > 0);
                    break;
                case 10:
                    setBool("pmFilter", value > 0);
                    break;
                case 11:
                    setFloat("wheelMix", v);
                    break;
                case 12:
                    setBool("wmFreqA", value > 0);
                    break;
                case 13:
                    setBool("wmFreqB", value > 0);
                    break;
                case 14:
                    setBool("wmPwA", value > 0);
                    break;
                case 15:
                    setBool("wmPwB", value > 0);
                    break;
                case 16:
                    setBool("wmFilter", value > 0);
                    break;
                case 18:
                    setBool("oscBLfo", value > 0);
                    break;
                case 19:
                    setBool("oscBKbd", value > 0);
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
                    setFloat("vcfEnv", v);
                    break;
                case 24:
                    setBool("lfoRamp", value > 0);
                    break;
                case 25:
                    setBool("lfoTri", value > 0);
                    break;
                case 26:
                    setBool("lfoSquare", value > 0);
                    break;
                // Prophet-52 chorus (prophetController 30..33):
                // Phase knob -> SPEED, Depth -> DEPTH,
                // Speed knob -> SCAN, Gain -> GAIN (Bristol labels).
                case 30:
                    setFloat("chorusPhase", v);
                    break;
                case 31:
                    setFloat("chorusDepth", v);
                    break;
                case 32:
                    setFloat("chorusSpeed", v);
                    break;
                case 33:
                    setFloat("chorusGain", v);
                    break;
                default:
                    break;
            }
            break;
        default:
            break;
    }
    // Memory buttons are handled inside Brighton (loadMemory /
    // saveMemory in BrightonShim.c); nothing to map here.
}

juce::AudioProcessorEditor* ProphetProcessor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<ProphetEditor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void ProphetProcessor::getStateInformation(juce::MemoryBlock& dest)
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

void ProphetProcessor::setStateInformation(const void* data, int size)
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
    return new ProphetProcessor();
}
