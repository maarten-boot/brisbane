/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BjEditorHost.h" // P4.7 (S-V19): Classic | Simple views
#include "BjLog.h"
#include "BristolArpeggiator.h"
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

juce::AudioProcessorValueTreeState::ParameterLayout JunoProcessor::createLayout()
{
    // Defaults = JunoVoice::Params defaults.
    JunoVoice::Params d;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    p.emplace_back(boolParam("power", "Power", true));
    p.emplace_back(boolParam("saw", "Saw", d.saw != 0));
    p.emplace_back(boolParam("pulse", "Pulse", d.pulse != 0));
    p.emplace_back(floatParam("subLevel", "Sub Level", d.subLevel));
    p.emplace_back(floatParam("pwmAmount", "PWM Amount", d.pwmAmount));
    p.emplace_back(floatParam("pulseWidth", "Pulse Width", d.pulseWidth));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"pwmSource", 1}, "PWM Source",
                                                             juce::StringArray{"MAN", "LFO", "ENV"}, d.pwmSource));
    p.push_back(
        std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"transpose", 1}, "Transpose", 0, 5, d.transpose));
    p.emplace_back(floatParam("tune", "Tune", d.tune));
    p.emplace_back(floatParam("dcoGain", "DCO Gain", d.dcoGain));
    // Panel DCO Mod / VCF Mod / Glide (bristoljuno.c 126/9, 126/16, 126/0).
    // Bristol midi_pitch = value * 24 semitones; juno0.mem DCO Mod
    // slider = 0.471 (bend range ~11.3 semitones, fix round 3).
    p.emplace_back(floatParam("pitchBendRange", "DCO Mod (Bend Range)", 0.471f));
    p.emplace_back(floatParam("wheelVcf", "VCF Mod (Wheel)", 0.0f));
    p.emplace_back(floatParam("glide", "Glide", 0.0f));
    p.emplace_back(floatParam("lfoRate", "LFO Rate", d.lfoRate));
    p.emplace_back(floatParam("lfoDelay", "LFO Delay", d.lfoDelay));
    p.emplace_back(boolParam("lfoManual", "LFO Manual", false));
    p.emplace_back(boolParam("lfoAuto", "LFO Man/Auto", true));
    p.emplace_back(floatParam("dcoLfoMod", "DCO-LFO Mod", 0.0f));
    p.emplace_back(floatParam("noiseLevel", "Noise Level", d.noiseLevel));
    p.emplace_back(floatParam("hpf", "HPF", d.hpf));
    p.emplace_back(floatParam("cutoff", "Cutoff", d.cutoff));
    p.emplace_back(floatParam("resonance", "Resonance", d.resonance));
    p.emplace_back(boolParam("envPolarity", "Env +/-", false));
    p.emplace_back(floatParam("envAmt", "Filter Env Amt", d.envAmt));
    p.emplace_back(floatParam("lfoAmt", "Filter LFO Amt", d.lfoAmt));
    p.emplace_back(floatParam("keyTrack", "Filter Key Track", d.keyTrack));
    p.emplace_back(boolParam("ampGate", "Amp Env/Gate", d.ampGate));
    p.emplace_back(floatParam("attack", "Attack", d.attack));
    p.emplace_back(floatParam("decay", "Decay", d.decay));
    p.emplace_back(floatParam("sustain", "Sustain", d.sustain));
    p.emplace_back(floatParam("release", "Release", d.release));
    // Chorus value = Brighton button bits (I=1, II=2, III=4), matching
    // Bristol junoController operator 100 modes 0..7. Old states with
    // 1=I, 2=II, 3=I+II keep their meaning.
    p.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"chorus", 1}, "Chorus", 0, 7, d.chorus));
    p.emplace_back(floatParam("level", "Level", d.level));
    // Arpeggiator (Bristol controller 64): direction 0 down / 1 up-down
    // / 2 up, range 0..2 = 1..3 octaves.
    p.emplace_back(boolParam("arpOn", "Arpeggiator On", false));
    p.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"arpDir", 1}, "Arp Direction", 0, 2, 2));
    p.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"arpRange", 1}, "Arp Range", 0, 2, 0));
    p.emplace_back(floatParam("arpRate", "Arp Rate", 0.75f));
    // Panel Transpose / Hold, as host params so editor sync and state
    // restore cover them. keyTranspose: 0=-12, 1=0, 2=+12.
    p.push_back(
        std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"keyTranspose", 1}, "Key Transpose", 0, 2, 1));
    p.emplace_back(boolParam("hold", "Hold", false));
    return {p.begin(), p.end()};
}

JunoProcessor::JunoProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjLog("processor ctor: end");
}

void JunoProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    bjLog("prepareToPlay");
    allNotesOff(true);
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    for (auto& v : voices_)
    {
        v.voice.setSampleRate(sampleRate_);
    }
    chorus_.prepare(sampleRate_);
    const size_t n = (size_t) std::max(1, samplesPerBlock);
    gateBuf_.assign(n, 0.0f);
    trigBuf_.assign(n, 0.0f);
    pitchBuf_.assign(n, 0.5f);
    monoBuf_.assign(n, 0.0f);
    mixBuf_.assign(n, 0.0f);
}

JunoVoice::Params JunoProcessor::readParams() const
{
    JunoVoice::Params p;
    auto get = [this](const char* id) { return rawParam(id); };
    p.saw = get("saw") > 0.5f ? 1 : 0;
    p.pulse = get("pulse") > 0.5f ? 1 : 0;
    p.subLevel = get("subLevel");
    p.pwmAmount = get("pwmAmount");
    p.pulseWidth = get("pulseWidth");
    p.pwmSource = (int) get("pwmSource");
    p.transpose = (int) get("transpose");
    p.tune = get("tune");
    p.dcoGain = get("dcoGain");
    p.lfoRate = get("lfoRate");
    p.lfoDelay = get("lfoDelay");
    p.lfoManual = get("lfoManual") > 0.5f;
    p.lfoAuto = get("lfoAuto") > 0.5f;
    p.dcoLfoMod = get("dcoLfoMod");
    p.noiseLevel = get("noiseLevel");
    p.hpf = get("hpf");
    p.cutoff = get("cutoff");
    p.resonance = get("resonance");
    p.envPolarity = get("envPolarity") > 0.5f;
    p.envAmt = get("envAmt");
    p.lfoAmt = get("lfoAmt");
    p.keyTrack = get("keyTrack");
    p.ampGate = get("ampGate") > 0.5f;
    p.attack = get("attack");
    p.decay = get("decay");
    p.sustain = get("sustain");
    p.release = get("release");
    p.chorus = (int) get("chorus");
    p.level = get("level");
    p.wheelVcfMod = pitchWheel_.load() * get("wheelVcf");
    p.modWheel = modWheel_.load();
    return p;
}

// ---------------------------------------------------------------- voices

void JunoProcessor::voiceNoteOn(int note, float velocity)
{
    note = juce::jlimit(0, 127, note);
    Voice* target = nullptr;
    // Retrigger the same note's voice if it is still gated.
    for (auto& v : voices_)
    {
        if (v.active && v.gate && v.note == note)
        {
            target = &v;
        }
    }
    // Then a free voice.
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
    // Then the oldest releasing voice.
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
    // Then steal the oldest gated voice.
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
    const bool hadLastKey = target->note >= 0;
    target->note = note;
    target->gate = true;
    target->active = true;
    target->triggerPending = true;
    target->gatePulse = 0;
    target->velocity = velocity;
    target->age = ++ageCounter_;
    // Bristol glide: time = value^2 * glidemax (glidemax default 5 s,
    // audiothread.c; bristoljuno.c case 0), constant log-frequency
    // rate reaching the target in that time (audioEngine.c
    // cfreqmult = exp(log(dfreq/cfreq)/(glide*samplerate))).
    target->glideStep = 0.0f;
    if (hadLastKey)
    {
        const float glide = rawParam("glide");
        const double glideSeconds = (double) glide * glide * 5.0;
        if (glideSeconds > 0.0)
        {
            const float bend = pitchWheel_.load() * rawParam("pitchBendRange") * 24.0f;
            const float targetPitch = 0.5f + ((float) note + bend - 69.0f) / 120.0f;
            target->glideStep = (float) (std::abs(targetPitch - target->currentPitch) / (glideSeconds * sampleRate_));
        }
    }
    if (!hadLastKey)
    {
        // Bristol fillFreqBuf: lastkey==0 => no glide, start on pitch.
        // Otherwise the voice's cfreq persists and glide runs from
        // its previous note (polyphonic portamento).
        const float bend = pitchWheel_.load() * rawParam("pitchBendRange") * 24.0f;
        target->currentPitch = 0.5f + ((float) note + bend - 69.0f) / 120.0f;
    }
}

void JunoProcessor::voiceNoteOff(int note)
{
    for (auto& v : voices_)
    {
        if (v.active && v.gate && v.note == note)
        {
            v.gate = false; // pitch (v.note) is kept through release
        }
    }
}

void JunoProcessor::stopArpVoice()
{
    if (arpCurrentNote_ >= 0)
    {
        voiceNoteOff(arpCurrentNote_);
    }
    arpCurrentNote_ = -1;
}

void JunoProcessor::rebuildArpSequence()
{
    std::vector<int> notes;
    notes.reserve(held_.size());
    for (auto& h : held_)
    {
        notes.push_back(h.sounding);
    }
    arpSequence_ = bristolarp::buildSequence(notes, (int) rawParam("arpDir"), (int) rawParam("arpRange"));
    if (arpIndex_ >= arpSequence_.size())
    {
        arpIndex_ = 0;
    }
}

void JunoProcessor::startArpNote(int note, float velocity)
{
    // Bristol arpeggiator retriggers its voice each step (trigger flag
    // set by brightonJuno init). Reuse the arp voice: change pitch and
    // pulse the gate low briefly so the envelope restrikes, instead
    // of allocating a fresh voice per step.
    Voice* target = nullptr;
    for (auto& v : voices_)
    {
        if (v.active && v.note == arpCurrentNote_ && arpCurrentNote_ >= 0)
        {
            target = &v;
        }
    }
    if (target == nullptr)
    {
        voiceNoteOn(note, velocity);
        arpCurrentNote_ = note;
        return;
    }
    target->note = note;
    target->gate = true;
    target->active = true;
    target->triggerPending = true;
    target->gatePulse = 32;
    target->velocity = velocity;
    target->age = ++ageCounter_;
    arpCurrentNote_ = note;
}

void JunoProcessor::arpStep()
{
    if (arpSequence_.empty())
    {
        return;
    }
    if (arpIndex_ >= arpSequence_.size())
    {
        arpIndex_ = 0;
    }
    const int note = arpSequence_[arpIndex_];
    arpIndex_ = (arpIndex_ + 1) % arpSequence_.size();
    float velocity = 0.9f;
    for (auto& h : held_)
    {
        if (h.sounding % 12 == note % 12)
        {
            velocity = h.velocity;
        }
    }
    startArpNote(note, velocity);
    arpCountdown_ = bristolarp::rateSamples(rawParam("arpRate"), sampleRate_);
}

void JunoProcessor::inputNoteOn(int note, float velocity)
{
    note = juce::jlimit(0, 127, note);
    const int sounding = juce::jlimit(0, 127, note + transposeOffset_);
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
        held_.push_back({note, sounding, velocity, false});
    }

    if (arpEnabled())
    {
        const bool wasEmpty = arpSequence_.empty();
        rebuildArpSequence();
        if (wasEmpty && !arpSequence_.empty())
        {
            arpIndex_ = 0;
            arpStep();
            // arpStep wrapped index to 0 on the 1-note sequence; if
            // more chord notes join before the next step, continue at
            // index 1 instead of repeating the first note.
            arpIndex_ = 1;
        }
    }
    else
    {
        voiceNoteOn(sounding, velocity);
    }
}

void JunoProcessor::inputNoteOff(int note)
{
    // Match by input note; the sounding pitch was captured at
    // note-on, so a Transpose change while holding cannot orphan
    // this note-off (stuck note, fix round 3).
    int sounding = -1;
    for (auto& h : held_)
    {
        if (h.input == note)
        {
            if (hold_ || sustainPedal_)
            {
                h.released = true; // kept until hold/sustain lets go
                return;
            }
            sounding = h.sounding;
        }
    }
    if (sounding < 0)
    {
        return; // unknown note-off: nothing held under this input
    }
    held_.erase(std::remove_if(held_.begin(), held_.end(), [note](const HeldNote& h) { return h.input == note; }),
                held_.end());
    if (arpEnabled())
    {
        rebuildArpSequence();
        if (held_.empty())
        {
            stopArpVoice();
        }
    }
    else
    {
        voiceNoteOff(sounding);
    }
}

void JunoProcessor::releaseHeldNotes()
{
    // Hold button / sustain pedal released: only notes whose key is
    // actually up let go; still-pressed keys keep sounding.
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
    if (gone.empty())
    {
        return;
    }
    if (arpEnabled())
    {
        rebuildArpSequence();
        if (held_.empty())
        {
            stopArpVoice();
        }
    }
    else
    {
        for (auto& h : gone)
        {
            voiceNoteOff(h.sounding);
        }
    }
}

void JunoProcessor::allNotesOff(bool soundOff)
{
    held_.clear();
    arpSequence_.clear();
    arpCurrentNote_ = -1;
    for (auto& v : voices_)
    {
        v.gate = false;
        v.gatePulse = 0;
        if (soundOff)
        {
            v.active = false;
        }
    }
}

void JunoProcessor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
{
    if (num <= 0)
    {
        return;
    }
    // Grow scratch if the host gave a bigger block than prepared for.
    if ((int) mixBuf_.size() < num)
    {
        gateBuf_.assign((size_t) num, 0.0f);
        trigBuf_.assign((size_t) num, 0.0f);
        pitchBuf_.assign((size_t) num, 0.5f);
        monoBuf_.assign((size_t) num, 0.0f);
        mixBuf_.assign((size_t) num, 0.0f);
    }
    std::fill(mixBuf_.begin(), mixBuf_.begin() + num, 0.0f);

    if (powerOn())
    {
        auto params = readParams();
        const float bendSemis = pitchWheel_.load() * rawParam("pitchBendRange") * 24.0f;

        for (auto& v : voices_)
        {
            if (!v.active)
            {
                continue; // never render idle voices (fix round 2)
            }
            auto p = params;
            p.velocity = v.velocity;
            v.voice.update(p);

            for (int i = 0; i < num; ++i)
            {
                float g = v.gate ? 1.0f : 0.0f;
                if (v.gatePulse > 0)
                {
                    g = 0.0f;
                    --v.gatePulse;
                }
                gateBuf_[(size_t) i] = g;
            }
            std::fill(trigBuf_.begin(), trigBuf_.begin() + num, 0.0f);
            if (v.triggerPending)
            {
                trigBuf_[0] = 1.0f;
                v.triggerPending = false;
            }
            // Pitch comes from the voice's own note, held constant
            // through attack/decay/sustain/release. Glide moves
            // currentPitch toward it; bend adds on top.
            const float targetPitch = 0.5f + ((float) v.note + bendSemis - 69.0f) / 120.0f;
            for (int i = 0; i < num; ++i)
            {
                if (v.glideStep > 0.0f)
                {
                    const float diff = targetPitch - v.currentPitch;
                    if (std::abs(diff) <= v.glideStep)
                    {
                        v.currentPitch = targetPitch;
                        v.glideStep = 0.0f;
                    }
                    else
                    {
                        v.currentPitch += diff > 0.0f ? v.glideStep : -v.glideStep;
                    }
                }
                else
                {
                    v.currentPitch = targetPitch;
                }
                pitchBuf_[(size_t) i] = v.currentPitch;
            }

            std::fill(monoBuf_.begin(), monoBuf_.begin() + num, 0.0f);
            v.voice.render(gateBuf_.data(), trigBuf_.data(), pitchBuf_.data(), num, monoBuf_.data());
            for (int i = 0; i < num; ++i)
            {
                mixBuf_[(size_t) i] += monoBuf_[(size_t) i];
            }

            if (!v.gate && v.voice.envelopeDone())
            {
                v.active = false;
            }
        }
    }

    // Global stereo chorus (Bristol effect[0]) after the voice mix.
    chorus_.setMode((int) rawParam("chorus"));
    float* outL = buffer.getWritePointer(0) + start;
    float* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) + start : outL;
    if (outR == outL)
    {
        // Mono host bus: chorus to a scratch right channel, keep left.
        chorus_.process(mixBuf_.data(), outL, monoBuf_.data(), num);
    }
    else
    {
        chorus_.process(mixBuf_.data(), outL, outR, num);
    }
    for (int ch = 2; ch < buffer.getNumChannels(); ++ch)
    {
        float* out = buffer.getWritePointer(ch) + start;
        std::fill(out, out + num, 0.0f);
    }
}

void JunoProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const int numSamples = buffer.getNumSamples();
    uiKeys.merge(midi, numSamples); // P4.7: notes from the on-screen keyboard

    if (panic_.exchange(false))
    {
        allNotesOff(true); // editor closed / panic: nothing stuck
    }

    // Panel state that lives in APVTS (also settable by host automation).
    transposeOffset_ = ((int) rawParam("keyTranspose") - 1) * 12;
    const bool holdNow = rawParam("hold") > 0.5f;
    if (hold_ && !holdNow && !sustainPedal_)
    {
        hold_ = false;
        releaseHeldNotes(); // only keys actually up let go
    }
    hold_ = holdNow;

    const bool powerNow = powerOn();
    if (!powerNow)
    {
        for (auto& v : voices_)
        {
            v.gate = false;
        }
    }
    else if (!powerWasOn_)
    {
        // Power back on: held notes sound again (arp or direct).
        if (arpEnabled())
        {
            rebuildArpSequence();
            arpIndex_ = 0;
            if (!arpSequence_.empty())
            {
                arpStep();
            }
        }
        else
        {
            for (auto& h : held_)
            {
                if (!h.released)
                {
                    voiceNoteOn(h.sounding, h.velocity);
                }
            }
        }
    }
    powerWasOn_ = powerNow;

    // Arpeggiator on/off transitions.
    const bool arpNow = arpEnabled();
    if (arpNow && !arpWasOn_)
    {
        // Silence directly-played voices; arp takes over held notes.
        for (auto& v : voices_)
        {
            v.gate = false;
        }
        rebuildArpSequence();
        arpIndex_ = 0;
        if (!arpSequence_.empty())
        {
            arpStep();
        }
    }
    else if (!arpNow && arpWasOn_)
    {
        stopArpVoice();
        for (auto& h : held_)
        {
            voiceNoteOn(h.sounding, h.velocity);
        }
    }
    arpWasOn_ = arpNow;
    if (arpNow)
    {
        // Direction/range may have changed via panel or automation.
        rebuildArpSequence();
        if (held_.empty() && arpCurrentNote_ >= 0)
        {
            stopArpVoice();
        }
    }

    // GUI keyboard notes queued from the message thread.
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

    // Sample-accurate-ish rendering: split at MIDI events and at
    // arpeggiator step boundaries.
    int pos = 0;
    auto midiIt = midi.begin();
    while (pos < numSamples)
    {
        int nextEvent = numSamples;
        if (midiIt != midi.end())
        {
            nextEvent = juce::jlimit(pos, numSamples, (*midiIt).samplePosition);
        }
        int segmentEnd = nextEvent;
        if (arpEnabled() && !arpSequence_.empty())
        {
            segmentEnd = std::min(segmentEnd, pos + std::max(1, arpCountdown_));
        }

        if (segmentEnd > pos)
        {
            renderSegment(buffer, pos, segmentEnd - pos);
            if (arpEnabled() && !arpSequence_.empty())
            {
                arpCountdown_ -= (segmentEnd - pos);
            }
            pos = segmentEnd;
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
                // Mod wheel = LFO rate (Bristol contcontroller[1]);
                // the panel LFO Rate slider is the tune factor.
                modWheel_.store((float) msg.getControllerValue() / 127.0f);
            }
            else if (msg.isController() && msg.getControllerNumber() == 64)
            {
                const bool pedal = msg.getControllerValue() >= 64;
                if (sustainPedal_ && !pedal && !hold_)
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

        if (arpEnabled() && !arpSequence_.empty() && arpCountdown_ <= 0 && pos < numSamples)
        {
            arpStep();
            progressed = true;
        }

        if (!progressed && segmentEnd == pos)
        {
            break; // safety: never spin
        }
    }
    // Drain any MIDI stamped at/after the block end (rare).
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

void JunoProcessor::handleBrightonMsg(int controller, int oper, int value)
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
    auto setNorm = setFloat;
    auto setBool = [this](const char* id, bool on) {
        if (auto* p = apvts.getParameter(id))
        {
            p->setValueNotifyingHost(on ? 1.0f : 0.0f);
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
    if (controller == 1 && oper == 1) // mod wheel CC1
    {
        // Bristol: mod wheel is the LFO rate (contcontroller[1],
        // default 0.5); panel LFO Rate slider tunes it.
        modWheel_.store(juce::jlimit(0.0f, 1.0f, (float) value / 127.0f));
        return;
    }
    if (controller == 100 && oper == 0) // chorus buttons I/II/III bits
    {
        setNorm("chorus", (float) juce::jlimit(0, 7, value) / 7.0f);
        return;
    }
    if (controller == 64) // BRISTOL_ARPEGGIATOR
    {
        switch (oper)
        {
            case 0:
                setBool("arpOn", value > 0);
                break;
            case 1:
                setNorm("arpDir", (float) juce::jlimit(0, 2, value) / 2.0f);
                break;
            case 2:
                setNorm("arpRange", (float) juce::jlimit(0, 2, value) / 2.0f);
                break;
            case 3:
                setFloat("arpRate", v);
                break;
            default:
                break;
        }
        return;
    }
    if (controller == 127)
    {
        // junoTranspose/junoHold send (127, 0, BRISTOL_TRANSPOSE/HOLD
        // value): the payload is in value, not oper.
        (void) oper;
        if (value == 0xb18 - 12 || value == 0xb18 || value == 0xb18 + 12)
        {
            setNorm("keyTranspose", (float) ((value - 0xb18) / 12 + 1) / 2.0f);
        }
        else if ((value & ~1) == 0xc00) // BRISTOL_HOLD
        {
            setBool("hold", (value & 1) != 0);
        }
        return;
    }

    // Panel dispatch table from brightonJuno.c junoInit().
    if (controller == 126)
    {
        switch (oper)
        {
            case 17:
                setBool("power", value > 0);
                break; // On/Off
            case 9:
                setFloat("pitchBendRange", v);
                break; // DCO Mod
            case 16:
                setFloat("wheelVcf", v);
                break; // VCF Mod
            case 1:
                setFloat("tune", v);
                break; // Tuning
            case 0:
                setFloat("glide", v);
                break; // Glide
            case 3:
                setBool("lfoManual", value > 0);
                break; // LFO Manual
            case 4:
                setBool("lfoAuto", value > 0);
                break; // Man/Auto
            case 5:
                setFloat("dcoLfoMod", v);
                break; // DCO-LFO Mod
            case 7:
                setFloat("pwmAmount", v);
                break; // PWM Amount
            case 6:
                setNorm("pwmSource", (float) value / 2.0f);
                break;
            case 11:
                setBool("envPolarity", value > 0);
                break; // Env +/-
            case 12:
                setFloat("envAmt", v);
                break; // FilterEnvMod
            case 13:
                setFloat("lfoAmt", v);
                break; // FilterLFOMod
            case 8:
                setBool("ampGate", value > 0);
                break; // Amp Env/Gate
            case 15:
                setFloat("level", v);
                break; // Amp Level
            default:
                break;
        }
    }
    else if (controller == 0 && oper == 2)
    {
        setFloat("lfoRate", v);
    }
    else if (controller == 7 && oper == 0)
    {
        setFloat("lfoDelay", v);
    }
    else if (controller == 1)
    {
        if (oper == 7)
        {
            setBool("pulse", value > 0);
        }
        else if (oper == 4)
        {
            setBool("saw", value > 0);
        }
        else if (oper == 6)
        {
            setFloat("subLevel", v);
        }
    }
    else if (controller == 6 && oper == 0)
    {
        setFloat("noiseLevel", v);
    }
    else if (controller == 2 && oper == 0)
    {
        setFloat("hpf", v);
    }
    else if (controller == 3)
    {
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
            setFloat("keyTrack", v);
        }
        // oper 4 = filter type init, ignored
    }
    else if (controller == 4)
    {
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
    }
    // Memory/MIDI management devices are handled inside Brighton
    // (loadMemory/saveMemory in BrightonShim.c); nothing to map here.
}

juce::AudioProcessorEditor* JunoProcessor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<JunoEditor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void JunoProcessor::getStateInformation(juce::MemoryBlock& dest)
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

void JunoProcessor::setStateInformation(const void* data, int size)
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
    return new JunoProcessor();
}
