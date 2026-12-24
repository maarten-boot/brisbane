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

juce::AudioProcessorValueTreeState::ParameterLayout PolysixProcessor::createLayout()
{
    // Defaults = PolysixVoice::Params defaults = poly11.mem,
    // in brightonPoly6.c locations-table order (devices 0..32).
    PolysixVoice::Params d;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    auto F = [&](const char* id, const char* n, float v) { p.emplace_back(floatParam(id, n, v)); };
    auto B = [&](const char* id, const char* n, bool v) { p.emplace_back(boolParam(id, n, v)); };
    auto I = [&](const char* id, const char* n, int hi, int v) { p.emplace_back(intParam(id, n, 0, hi, v)); };
    F("masterVolume", "Master Volume", d.masterVolume);       // 0
    F("masterTuning", "Master Tuning", d.masterTuning);       // 1
    F("bendDepth", "Bend Depth", d.bendDepth);                // 2
    I("transpose", "OSC Transpose", 3, d.transpose);          // 3
    I("wave", "OSC Waveform", 3, d.wave);                     // 4
    F("pwm", "OSC PWM", d.pwm);                               // 5
    F("oscTuning", "Osc Tuning (PWM LFO rate)", d.oscTuning); // 6
    I("subwave", "Sub Oscillator", 2, d.subwave);             // 7
    F("noise", "Noise", d.noise);                             // 8
    F("lfoFreq", "MG Frequency", d.lfoFreq);                  // 9
    F("lfoDelay", "MG Delay", d.lfoDelay);                    // 10
    F("lfoLevel", "MG Level", d.lfoLevel);                    // 11
    I("lfoDest", "MG Destination", 2, d.lfoDest);             // 12
    F("cutoff", "VCF Cutoff", d.cutoff);                      // 13
    F("resonance", "VCF Resonance", d.resonance);             // 14
    F("vcfEnv", "VCF Env", d.vcfEnv);                         // 15
    F("vcfKbd", "VCF Keyboard", d.vcfKbd);                    // 16
    B("hold", "Hold", d.hold);                                // 17
    B("modeMono", "Mode Mono (unison)", d.modeMono);          // 18
    B("modePoly", "Mode Poly", d.modePoly);                   // 19
    F("vcfAttack", "VCF Env Attack", d.vcfAttack);            // 20
    F("vcfDecay", "VCF Env Decay", d.vcfDecay);               // 21
    F("vcfSustain", "VCF Env Sustain", d.vcfSustain);         // 22
    F("vcfRelease", "VCF Env Release", d.vcfRelease);         // 23
    F("vcaAttack", "Env Attack", d.vcaAttack);                // 24
    F("vcaDecay", "Env Decay", d.vcaDecay);                   // 25
    F("vcaSustain", "Env Sustain", d.vcaSustain);             // 26
    F("vcaRelease", "Env Release", d.vcaRelease);             // 27
    B("ampGate", "Amp Env/Gate", d.ampGate);                  // 28
    F("ampGain", "Amp Gain", d.ampGain);                      // 29
    I("chorusMode", "Chorus Mode", 3, d.chorusMode);          // 30
    F("chorusDepth", "Chorus Depth", d.chorusDepth);          // 31
    F("glide", "Glide", d.glide);                             // 32
    return {p.begin(), p.end()};
}

PolysixProcessor::PolysixProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjLog("processor ctor: end");
}

void PolysixProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    bjLog("prepareToPlay");
    allNotesOff(true);
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    for (auto& v : voices_)
    {
        v.voice.setSampleRate(sampleRate_);
    }
    global_.setSampleRate(sampleRate_);
    chorus_.prepare(sampleRate_);
    const size_t n = (size_t) std::max(1, samplesPerBlock);
    gateBuf_.assign(n, 0.0f);
    trigBuf_.assign(n, 0.0f);
    pitchBuf_.assign(n, 0.5f);
    monoBuf_.assign(n, 0.0f);
    mixBuf_.assign(n, 0.0f);
    outLBuf_.assign(n, 0.0f);
    outRBuf_.assign(n, 0.0f);
}

PolysixVoice::Params PolysixProcessor::readParams() const
{
    PolysixVoice::Params p;
    auto get = [this](const char* id) { return rawParam(id); };
    p.masterVolume = get("masterVolume");
    p.masterTuning = get("masterTuning");
    p.bendDepth = get("bendDepth");
    p.transpose = (int) get("transpose");
    p.wave = (int) get("wave");
    p.pwm = get("pwm");
    p.oscTuning = get("oscTuning");
    p.subwave = (int) get("subwave");
    p.noise = get("noise");
    p.lfoFreq = get("lfoFreq");
    p.lfoDelay = get("lfoDelay");
    p.lfoLevel = get("lfoLevel");
    p.lfoDest = (int) get("lfoDest");
    p.cutoff = get("cutoff");
    p.resonance = get("resonance");
    p.vcfEnv = get("vcfEnv");
    p.vcfKbd = get("vcfKbd");
    p.hold = get("hold") > 0.5f;
    p.modeMono = get("modeMono") > 0.5f;
    p.modePoly = get("modePoly") > 0.5f;
    p.vcfAttack = get("vcfAttack");
    p.vcfDecay = get("vcfDecay");
    p.vcfSustain = get("vcfSustain");
    p.vcfRelease = get("vcfRelease");
    p.vcaAttack = get("vcaAttack");
    p.vcaDecay = get("vcaDecay");
    p.vcaSustain = get("vcaSustain");
    p.vcaRelease = get("vcaRelease");
    p.ampGate = get("ampGate") > 0.5f;
    p.ampGain = get("ampGain");
    p.chorusMode = (int) get("chorusMode");
    p.chorusDepth = get("chorusDepth");
    p.glide = get("glide");
    p.modWheel = modWheel_.load();
    p.lfoEnvRelease = lfoEnvRelease_.load();
    return p;
}

// ---------------------------------------------------------------- voices

void PolysixProcessor::voiceNoteOn(int note, float velocity)
{
    note = juce::jlimit(0, 127, note);
    // Unison (Mode Mono, BRISTOL_V_UNISON): the same note goes to
    // every voice (midinote.c voices = voicecount). Otherwise
    // allocate one: same-note gated, free, oldest releasing,
    // then steal the oldest gated voice.
    std::vector<Voice*> targets;
    if (rawParam("modeMono") > 0.5f)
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

    const float bend = pitchWheel_.load() * rawParam("bendDepth") * 2.0f;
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

void PolysixProcessor::voiceNoteOff(int note)
{
    for (auto& v : voices_)
    {
        if (v.active && v.gate && v.note == note)
        {
            v.gate = false; // pitch (v.note) kept through release
        }
    }
}

void PolysixProcessor::inputNoteOn(int note, float velocity)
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

void PolysixProcessor::inputNoteOff(int note)
{
    // Hold (BRISTOL_HOLD / KEYHOLD): note-offs are ignored while
    // Hold is on (midinote.c). Turning Hold off releases them
    // (see processBlock prevHold_ transition).
    if (rawParam("hold") > 0.5f)
    {
        return;
    }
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
    voiceNoteOff(note);
}

void PolysixProcessor::releaseHeldNotes()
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

void PolysixProcessor::allNotesOff(bool soundOff)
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

void PolysixProcessor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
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
        outLBuf_.assign((size_t) num, 0.0f);
        outRBuf_.assign((size_t) num, 0.0f);
    }
    std::fill(mixBuf_.begin(), mixBuf_.begin() + num, 0.0f);

    auto params = readParams();
    // Global preops run every block (MG/noise/PWM LFO free-run).
    bool anyGate = false;
    for (auto& v : voices_)
    {
        anyGate = anyGate || (v.active && v.gate);
    }
    global_.update(params);
    global_.render(anyGate, num);

    // Master tuning gtune = 1 + (note_diff - 1) * (value*2 - 1),
    // note_diff = 2^(1/12) (poly6Controller case 1).
    const double gtune = 1.0 + (std::pow(2.0, 1.0 / 12.0) - 1.0) * ((double) params.masterTuning * 2.0 - 1.0);
    const float gtuneSemis = (float) (12.0 * std::log2(gtune));
    const float bendSemis = pitchWheel_.load() * params.bendDepth * 2.0f;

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
        v.voice.render(gateBuf_.data(), trigBuf_.data(), pitchBuf_.data(), global_.mg(), global_.noise(),
                       global_.pmod(), num, monoBuf_.data());
        for (int i = 0; i < num; ++i)
        {
            mixBuf_[(size_t) i] += monoBuf_[(size_t) i];
        }
        if (!v.gate && v.voice.envelopeDone())
        {
            v.active = false;
        }
    }

    // Global stereo vibrachorus (effect[0], dimensionD).
    chorus_.setPolysix(params.chorusMode, params.chorusDepth);
    chorus_.process(mixBuf_.data(), outLBuf_.data(), outRBuf_.data(), num);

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

void PolysixProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const int numSamples = buffer.getNumSamples();
    uiKeys.merge(midi, numSamples); // P4.7: notes from the on-screen keyboard

    if (panic_.exchange(false))
    {
        allNotesOff(true); // editor closed / panic: nothing stuck
    }

    // Hold released: notes held only by KEYHOLD let go.
    const bool hold = rawParam("hold") > 0.5f;
    if (prevHold_ && !hold)
    {
        std::vector<int> heldNotes;
        for (auto& h : held_)
        {
            heldNotes.push_back(h.input);
        }
        held_.clear();
        for (int n : heldNotes)
        {
            voiceNoteOff(n);
        }
    }
    prevHold_ = hold;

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

void PolysixProcessor::handleBrightonMsg(int controller, int oper, int value)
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
    if (controller == 0xf00) // BRISTOL_EVENT_PITCH (panel bend wheel,
    {                        // already scaled by BendDepth knob)
        const float eff = ((float) value / 16383.0f - 0.5f) * 2.0f;
        const float depth = rawParam("bendDepth");
        pitchWheel_.store(depth > 0.001f ? juce::jlimit(-1.0f, 1.0f, eff / depth) : 0.0f);
        return;
    }
    if (controller == 0x1001) // Mods mod wheel (poly6ModCallback)
    {
        if (oper == 1)
        {
            modWheel_.store((float) value / 127.0f);
        }
        return;
    }
    if (controller == 0x1002) // shim forward: dual-purpose devices
    {
        if (oper == 0)
        {
            setFloat("masterVolume", v);
        }
        else if (oper == 29)
        {
            setFloat("ampGain", v);
        }
        else if (oper == 28)
        {
            setBool("ampGate", value > 0);
        }
        else if (oper == 24)
        {
            setFloat("vcaAttack", v);
        }
        else if (oper == 25)
        {
            setFloat("vcaDecay", v);
        }
        else if (oper == 26)
        {
            setFloat("vcaSustain", v);
        }
        else if (oper == 27)
        {
            setFloat("vcaRelease", v);
        }
        return;
    }
    if (controller == 127) // BRISTOL_HOLD / BRISTOL_MIDICHANNEL
    {
        if ((value & 0x0c00) == 0x0c00)
        {
            setBool("hold", (value & 1) != 0);
        }
        return;
    }

    switch (controller)
    {
        case 0: // Main OSC: (0,0) PW, (0,1) transpose,
            // (0,4/5/6) ramp/tri/pulse (poly6Waveform)
            if (oper == 0)
            {
                setFloat("pwm", v);
            }
            else if (oper == 1)
            {
                setInt("transpose", value, 3);
            }
            else if (oper == 4 && value > 0)
            {
                setInt("wave", 1, 3);
            }
            else if (oper == 5 && value > 0)
            {
                setInt("wave", 0, 3);
            }
            else if (oper == 6 && value > 0 && rawParam("wave") < 2.0f)
            {
                setInt("wave", 2, 3);
            }
            break;
        case 1: // SUBOSC: (1,1) transpose step, (1,6) on/off;
            // (1,0) pulse-width init constant ignored
            if (oper == 1)
            {
                setInt("subwave", value, 2);
            }
            else if (oper == 6 && value == 0)
            {
                setInt("subwave", 2, 2);
            }
            break;
        case 2: // MG LFO rate
            if (oper == 0)
            {
                setFloat("lfoFreq", v);
            }
            break;
        case 3: // Filter ((3,4,4) type init ignored)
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
        case 4: // Filter ADSR ((4,4,max) gain init ignored)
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
        case 6: // Amp ADSR from poly6Gain: env knob values when
            // Gate is off; gate shape (ignored, ampGate and
            // the knob values arrive via the 0x1002 forward)
            // when Gate is on. (6,4) is the combined gain.
            if (rawParam("ampGate") < 0.5f)
            {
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
            }
            break;
        case 7: // Noise
            if (oper == 0)
            {
                setFloat("noise", v);
            }
            break;
        case 8: // LFO delay ADSR: (8,0) delay, (8,3) release seam,
            // (8,4) level; (8,1/2/5) init constants ignored
            if (oper == 0)
            {
                setFloat("lfoDelay", v);
            }
            else if (oper == 3)
            {
                lfoEnvRelease_.store(v);
            }
            else if (oper == 4)
            {
                setFloat("lfoLevel", v);
            }
            break;
        case 10: // PWM LFO rate ("Osc-Tuning" knob, verbatim)
            if (oper == 0)
            {
                setFloat("oscTuning", v);
            }
            break;
        case 99: // Amp env knobs (poly6Gain case 99)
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
            break;
        case 100: // Chorus: (100,0) mode stepped, (100,1) depth
            if (oper == 0)
            {
                setInt("chorusMode", value, 3);
            }
            else if (oper == 1)
            {
                setFloat("chorusDepth", v);
            }
            break;
        case 126: // poly6Controller panel parameters
            switch (oper)
            {
                case 0:
                    setFloat("glide", v);
                    break;
                case 1:
                    setFloat("masterTuning", v);
                    break;
                case 2:
                    setFloat("bendDepth", v);
                    break;
                case 4:
                    break; // PWM depth duplicate of (0,0)
                case 5:    // P6_PWM flag: pulse <-> pulse+PWM
                    if (rawParam("wave") >= 2.0f)
                    {
                        setInt("wave", value > 0 ? 3 : 2, 3);
                    }
                    break;
                case 6:
                    setInt("lfoDest", value, 2);
                    break;
                case 7: // Mode Mono (unison)
                    setBool("modeMono", true);
                    setBool("modePoly", false);
                    setBool("hold", false);
                    break;
                case 8: // Mode Poly
                    setBool("modeMono", false);
                    setBool("modePoly", true);
                    setBool("hold", false);
                    break;
                default:
                    break;
            }
            break;
        default:
            break;
    }
    // Memory/MIDI buttons are handled inside Brighton
    // (poly6Memory/poly6Midi in brightonPoly6.c + shim slots);
    // a memory load dispatches every device through the cases
    // above, and fixModes() re-sends hold/unison.
}

juce::AudioProcessorEditor* PolysixProcessor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<PolysixEditor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void PolysixProcessor::getStateInformation(juce::MemoryBlock& dest)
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

void PolysixProcessor::setStateInformation(const void* data, int size)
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
    return new PolysixProcessor();
}
