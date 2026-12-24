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

juce::AudioProcessorValueTreeState::ParameterLayout ObxProcessor::createLayout()
{
    // Defaults = ObxVoice::Params defaults = obx11.mem.
    ObxVoice::Params d;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    auto F = [&](const char* id, const char* n, float v) { p.emplace_back(floatParam(id, n, v)); };
    auto B = [&](const char* id, const char* n, bool v) { p.emplace_back(boolParam(id, n, v)); };
    F("glide", "Glide", d.glide);                 // 0
    B("unison", "Unison", d.unison);              // 1
    F("osc2Detune", "Osc2 Detune", d.osc2Detune); // 2
    F("lfoFreq", "LFO Frequency", d.lfoFreq);     // 3
    B("lfoSine", "LFO Sine", d.lfoSine);          // 4
    B("lfoSquare", "LFO Square", d.lfoSquare);    // 5
    B("lfoSH", "LFO Sample/Hold", d.lfoSH);       // 6
    F("fmDepth", "LFO FM Depth", d.fmDepth);      // 7
    B("fmOsc1", "LFO FM Osc1", d.fmOsc1);         // 8
    B("fmOsc2", "LFO FM Osc2", d.fmOsc2);         // 9
    B("fmFilt", "LFO FM Filter", d.fmFilt);       // 10
    F("pwmDepth", "LFO PWM Depth", d.pwmDepth);   // 11
    B("pwmOsc1", "LFO PWM Osc1", d.pwmOsc1);      // 12
    B("pwmOsc2", "LFO PWM Osc2", d.pwmOsc2);      // 13
    p.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"osc1Transpose", 1}, "Osc1 Transpose", 0, 5,
                                                          d.osc1Transpose)); // 14
    F("osc1PW", "Osc1 Pulse Width", d.osc1PW);                               // 15 raw in memory
    F("osc2PW", "Osc2 Pulse Width", d.osc2PW);                               // 42 raw in memory
    F("oscPWPanel", "Osc PW Knob", d.oscPWPanel);                            // 15 knob position
    p.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"osc2Tune", 1}, "Osc2 Tune (semitones)", 0,
                                                          47, d.osc2Tune)); // 16
    B("osc1Saw", "Osc1 Sawtooth", d.osc1Saw);                               // 17
    B("osc1Pulse", "Osc1 Pulse", d.osc1Pulse);                              // 18
    B("osc1Tri", "Osc1 Triangle", d.osc1Tri);                               // obxWaveform fallback
    B("crossMod", "Cross Modulation", d.crossMod);                          // 19
    B("sync", "Osc Sync", d.sync);                                          // 20
    B("osc2Saw", "Osc2 Sawtooth", d.osc2Saw);                               // 21
    B("osc2Pulse", "Osc2 Pulse", d.osc2Pulse);                              // 22
    B("osc2Tri", "Osc2 Triangle", d.osc2Tri);                               // obxWaveform fallback
    F("cutoff", "VCF Cutoff", d.cutoff);                                    // 23
    F("resonance", "VCF Resonance", d.resonance);                           // 24
    F("modLevel", "VCF Mod Level", d.modLevel);                             // 25
    B("mixOsc1", "Mix Osc1", d.mixOsc1);                                    // 26
    B("vcfKbd", "VCF Keyboard", d.vcfKbd);                                  // 27
    B("mixOsc2Half", "Mix Osc2 Half", d.mixOsc2Half);                       // 28
    B("mixOsc2Full", "Mix Osc2 Full", d.mixOsc2Full);                       // 29
    B("mixNoiseHalf", "Mix Noise Half", d.mixNoiseHalf);                    // 30
    B("mixNoiseFull", "Mix Noise Full", d.mixNoiseFull);                    // 31
    F("vcfAttack", "VCF Attack", d.vcfAttack);                              // 32
    F("vcfDecay", "VCF Decay", d.vcfDecay);                                 // 33
    F("vcfSustain", "VCF Sustain", d.vcfSustain);                           // 34
    F("vcfRelease", "VCF Release", d.vcfRelease);                           // 35
    F("vcaAttack", "VCA Attack", d.vcaAttack);                              // 36
    F("vcaDecay", "VCA Decay", d.vcaDecay);                                 // 37
    F("vcaSustain", "VCA Sustain", d.vcaSustain);                           // 38
    F("vcaRelease", "VCA Release", d.vcaRelease);                           // 39
    F("masterVolume", "Master Volume", d.masterVolume);                     // 40
    B("reset", "Reset (min release)", d.reset);                             // 41
    B("hold", "Hold", d.hold);                                              // 43, not in memory
    F("masterTuning", "Master Tuning", d.masterTuning);                     // 44, not in memory
    F("bendOsc1", "Bend Osc1", d.bendOsc1);                                 // Mods slider (0,11)
    F("bendOsc2", "Bend Osc2", d.bendOsc2);                                 // Mods slider (1,11)
    return {p.begin(), p.end()};
}

ObxProcessor::ObxProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjLog("processor ctor: end");
}

void ObxProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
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
}

ObxVoice::Params ObxProcessor::readParams() const
{
    ObxVoice::Params p;
    auto get = [this](const char* id) { return rawParam(id); };
    p.glide = get("glide");
    p.unison = get("unison") > 0.5f;
    p.osc2Detune = get("osc2Detune");
    p.lfoFreq = get("lfoFreq");
    p.lfoSine = get("lfoSine") > 0.5f;
    p.lfoSquare = get("lfoSquare") > 0.5f;
    p.lfoSH = get("lfoSH") > 0.5f;
    p.fmDepth = get("fmDepth");
    p.fmOsc1 = get("fmOsc1") > 0.5f;
    p.fmOsc2 = get("fmOsc2") > 0.5f;
    p.fmFilt = get("fmFilt") > 0.5f;
    p.pwmDepth = get("pwmDepth");
    p.pwmOsc1 = get("pwmOsc1") > 0.5f;
    p.pwmOsc2 = get("pwmOsc2") > 0.5f;
    p.osc1Transpose = (int) get("osc1Transpose");
    p.osc1PW = get("osc1PW");
    p.osc2PW = get("osc2PW");
    p.oscPWPanel = get("oscPWPanel");
    p.osc2Tune = (int) get("osc2Tune");
    p.osc1Saw = get("osc1Saw") > 0.5f;
    p.osc1Pulse = get("osc1Pulse") > 0.5f;
    p.osc1Tri = get("osc1Tri") > 0.5f;
    p.crossMod = get("crossMod") > 0.5f;
    p.sync = get("sync") > 0.5f;
    p.osc2Saw = get("osc2Saw") > 0.5f;
    p.osc2Pulse = get("osc2Pulse") > 0.5f;
    p.osc2Tri = get("osc2Tri") > 0.5f;
    p.cutoff = get("cutoff");
    p.resonance = get("resonance");
    p.modLevel = get("modLevel");
    p.mixOsc1 = get("mixOsc1") > 0.5f;
    p.vcfKbd = get("vcfKbd") > 0.5f;
    p.mixOsc2Half = get("mixOsc2Half") > 0.5f;
    p.mixOsc2Full = get("mixOsc2Full") > 0.5f;
    p.mixNoiseHalf = get("mixNoiseHalf") > 0.5f;
    p.mixNoiseFull = get("mixNoiseFull") > 0.5f;
    p.vcfAttack = get("vcfAttack");
    p.vcfDecay = get("vcfDecay");
    p.vcfSustain = get("vcfSustain");
    p.vcfRelease = get("vcfRelease");
    p.vcaAttack = get("vcaAttack");
    p.vcaDecay = get("vcaDecay");
    p.vcaSustain = get("vcaSustain");
    p.vcaRelease = get("vcaRelease");
    p.masterVolume = get("masterVolume");
    p.reset = get("reset") > 0.5f;
    p.hold = get("hold") > 0.5f;
    p.masterTuning = get("masterTuning");
    p.bendOsc1 = get("bendOsc1");
    p.bendOsc2 = get("bendOsc2");
    return p;
}

// ---------------------------------------------------------------- voices

void ObxProcessor::voiceNoteOn(int note, float velocity)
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

void ObxProcessor::voiceNoteOff(int note)
{
    for (auto& v : voices_)
    {
        if (v.active && v.gate && v.note == note)
        {
            v.gate = false; // pitch (v.note) is kept through release
        }
    }
}

void ObxProcessor::inputNoteOn(int note, float velocity)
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

void ObxProcessor::inputNoteOff(int note)
{
    bool known = false;
    for (auto& h : held_)
    {
        if (h.input == note)
        {
            known = true;
            if (sustainPedal_ || rawParam("hold") > 0.5f)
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

void ObxProcessor::releaseHeldNotes()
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

void ObxProcessor::allNotesOff(bool soundOff)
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

void ObxProcessor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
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
    }
    std::fill(mixBuf_.begin(), mixBuf_.begin() + num, 0.0f);

    auto params = readParams();
    // Global preops run every block (LFO free-runs, as in Bristol).
    global_.update(params);
    global_.render(num);

    // Master tuning gtune = 1 + (note_diff - 1) * (value*2 - 1),
    // note_diff = 2^(1/12) (obxController case 2).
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
        v.voice.render(gateBuf_.data(), trigBuf_.data(), pitchBuf_.data(), global_.lfo(), global_.noise(), num,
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

    // Postops pan fixed 0.5 (mono synth): mono duplicated to stereo.
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        float* out = buffer.getWritePointer(ch) + start;
        if (ch < 2)
        {
            std::copy(mixBuf_.begin(), mixBuf_.begin() + num, out);
        }
        else
        {
            std::fill(out, out + num, 0.0f);
        }
    }
}

void ObxProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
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
            if (n.note == -2)
            {
                releaseHeldNotes(); // Hold button off
            }
            else if (n.note < 0)
            {
                allNotesOff(false);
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
            else if (msg.isController() && msg.getControllerNumber() == 64)
            {
                const bool pedal = msg.getControllerValue() >= 64;
                if (sustainPedal_ && !pedal)
                {
                    sustainPedal_ = false;
                    if (rawParam("hold") <= 0.5f)
                    {
                        releaseHeldNotes();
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

void ObxProcessor::handleBrightonMsg(int controller, int oper, int value)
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
    // Reset button: obxDecay never forwards (41,0); it sends
    // both releases = 20 when Reset goes on and the stored knob
    // values when it goes off. Infer Reset from that pair and
    // keep the release knob params untouched while it is on
    // (the voice applies the 20/16383 override).
    auto releaseDispatch = [this, &setFloat, &setBool](const char* id, int rawValue, float v01) {
        if (rawValue == 20)
        {
            setBool("reset", true);
            return;
        }
        if (rawParam("reset") > 0.5f)
        {
            setBool("reset", false);
        }
        setFloat(id, v01);
    };
    const float v = (float) value / 16383.0f;

    // Keyboard / pitch wheel (brightonKeyboards.h). The Mods
    // panel sliders dispatch through obxModCallback instead:
    // bend slider (0,11)/(1,11), mod slider (2,0) = LFO freq.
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
    if (controller == 0x1001) // mod wheel CC1: OB-X has no wheel
    {
        return; // mod routing (dead in Bristol too)
    }
    if (controller == 127)
    {
        // Hold button (obxHold): BRISTOL_HOLD|1 / BRISTOL_HOLD|0.
        // MIDI channel buttons: BRISTOL_MIDICHANNEL|chan, host
        // channel covers this.
        if ((value & ~1) == 0xc00)
        {
            const bool on = (value & 1) != 0;
            setBool("hold", on);
            if (!on)
            {
                std::lock_guard<std::mutex> lock(guiMutex_);
                guiNotes_.push_back({-2, false});
            }
        }
        return;
    }

    // Panel dispatch table from brightonOBX.c obxInit().
    // obxInit also sends at startup: (0,2,8192)/(1,2,8192) DCO
    // tune, (0,3)/(1,3) DCO gain max, (3,4) filter env gain max,
    // (4,4,4) filter type, (4,7,4096) pole remix -- constants
    // in the voice, ignored here. Auto (multiTune) paramChanges
    // devices 2 and 44, arriving as (1,10) and (126,2) below.
    // PW knob (obxWaveform): sends (pwSelect,0,raw) where
    // pwSelect follows the last pulse button touched; memory
    // load sends (0,0,param[15]) and (1,0,param[42]) raw.
    switch (controller)
    {
        case 0: // Osc1 DCO
            if (oper == 0)
            {
                setFloat("osc1PW", v);
                setFloat("oscPWPanel", v);
            }
            else if (oper == 1)
            {
                setInt("osc1Transpose", value, 5);
            }
            else if (oper == 4)
            {
                setBool("osc1Saw", value > 0);
            }
            else if (oper == 5)
            {
                setBool("osc1Tri", value > 0);
            }
            else if (oper == 6)
            {
                setBool("osc1Pulse", value > 0);
            }
            else if (oper == 11)
            {
                setFloat("bendOsc1", v);
            }
            break;
        case 1: // Osc2 DCO
            if (oper == 0)
            {
                setFloat("osc2PW", v);
            }
            else if (oper == 4)
            {
                setBool("osc2Saw", value > 0);
            }
            else if (oper == 5)
            {
                setBool("osc2Tri", value > 0);
            }
            else if (oper == 6)
            {
                setBool("osc2Pulse", value > 0);
            }
            else if (oper == 7)
            {
                setBool("sync", value > 0);
            }
            else if (oper == 9)
            {
                setInt("osc2Tune", value, 47);
            }
            else if (oper == 10)
            {
                setFloat("osc2Detune", v);
            }
            else if (oper == 11)
            {
                setFloat("bendOsc2", v);
            }
            break;
        case 2: // LFO (knob and Mods mod slider both send this)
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
                releaseDispatch("vcfRelease", value, v);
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
            else if (oper == 2)
            {
                setFloat("modLevel", v);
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
                releaseDispatch("vcaRelease", value, v);
            }
            else if (oper == 4)
            {
                setFloat("masterVolume", v);
            }
            break;
        case 41: // Reset button via obxDecay
            if (oper == 0)
            {
                setBool("reset", value > 0);
            }
            break;
        case 126: // obxController panel parameters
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
                case 4:
                    setFloat("fmDepth", v);
                    break;
                case 5:
                    setBool("fmOsc1", value > 0);
                    break;
                case 6:
                    setBool("fmOsc2", value > 0);
                    break;
                case 7:
                    setBool("fmFilt", value > 0);
                    break;
                case 8:
                    setFloat("pwmDepth", v);
                    break;
                case 9:
                    setBool("pwmOsc1", value > 0);
                    break;
                case 10:
                    setBool("pwmOsc2", value > 0);
                    break;
                case 11:
                    setBool("crossMod", value > 0);
                    break;
                case 12:
                    setBool("mixOsc1", value > 0);
                    break;
                case 14:
                    setBool("mixOsc2Half", value > 0);
                    break;
                case 15:
                    setBool("mixOsc2Full", value > 0);
                    break;
                case 16:
                    setBool("mixNoiseHalf", value > 0);
                    break;
                case 17:
                    setBool("mixNoiseFull", value > 0);
                    break;
                case 19:
                    setBool("lfoSine", value > 0);
                    break;
                case 20:
                    setBool("lfoSquare", value > 0);
                    break;
                case 21:
                    setBool("lfoSH", value > 0);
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

juce::AudioProcessorEditor* ObxProcessor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<ObxEditor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void ObxProcessor::getStateInformation(juce::MemoryBlock& dest)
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

void ObxProcessor::setStateInformation(const void* data, int size)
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
    return new ObxProcessor();
}
