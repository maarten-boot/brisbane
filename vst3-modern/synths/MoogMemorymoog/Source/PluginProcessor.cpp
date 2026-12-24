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
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout MemorymoogProcessor::createLayout()
{
    // Defaults = MemorymoogVoice::Params defaults =
    // memoryMoog0.mem + memMoogConfigure forcing, in
    // brightonMemoryMoog.c locations-table order (devices
    // 0..92 + 94; 93 autotune is momentary, no param).
    MemorymoogVoice::Params d;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    auto F = [&](const char* id, const char* n, float v) { p.emplace_back(floatParam(id, n, v)); };
    F("d0", "Osc1 16", d.d[0]);
    F("d1", "Osc1 8", d.d[1]);
    F("d2", "Osc1 4", d.d[2]);
    F("d3", "Osc1 2", d.d[3]);
    F("d4", "Osc1 Sync", d.d[4]);
    F("d5", "Osc1 PW", d.d[5]);
    F("d6", "Osc1 Square", d.d[6]);
    F("d7", "Osc1 Ramp", d.d[7]);
    F("d8", "Osc1 Tri", d.d[8]);
    F("d9", "Osc2 16", d.d[9]);
    F("d10", "Osc2 8", d.d[10]);
    F("d11", "Osc2 4", d.d[11]);
    F("d12", "Osc2 2", d.d[12]);
    F("d13", "Osc2 Tuning", d.d[13]);
    F("d14", "Osc2 PW", d.d[14]);
    F("d15", "Osc2 Square", d.d[15]);
    F("d16", "Osc2 Ramp", d.d[16]);
    F("d17", "Osc2 Tri", d.d[17]);
    F("d18", "Osc3 16", d.d[18]);
    F("d19", "Osc3 8", d.d[19]);
    F("d20", "Osc3 4", d.d[20]);
    F("d21", "Osc3 2", d.d[21]);
    F("d22", "Osc3 Tuning", d.d[22]);
    F("d23", "Osc3 PW", d.d[23]);
    F("d24", "Osc3 Square", d.d[24]);
    F("d25", "Osc3 Ramp", d.d[25]);
    F("d26", "Osc3 Tri", d.d[26]);
    F("d27", "Osc3 LFO", d.d[27]);
    F("d28", "Osc3 KBD", d.d[28]);
    F("d29", "Mix Osc1", d.d[29]);
    F("d30", "Mix Osc2", d.d[30]);
    F("d31", "Mix Osc3", d.d[31]);
    F("d32", "Mix Noise", d.d[32]);
    F("d33", "VCF Cutoff", d.d[33]);
    F("d34", "VCF Resonance", d.d[34]);
    F("d35", "VCF Env", d.d[35]);
    F("d36", "VCF Attack", d.d[36]);
    F("d37", "VCF Decay", d.d[37]);
    F("d38", "VCF Sustain", d.d[38]);
    F("d39", "VCF Release", d.d[39]);
    F("d40", "VCF KBD 1/3", d.d[40]);
    F("d41", "VCF KBD 2/3", d.d[41]);
    F("d42", "VCA Attack", d.d[42]);
    F("d43", "VCA Decay", d.d[43]);
    F("d44", "VCA Sustain", d.d[44]);
    F("d45", "VCA Release", d.d[45]);
    F("d46", "Env ReZero", d.d[46]);
    F("d47", "Env Conditional", d.d[47]);
    F("d48", "Env KBD", d.d[48]);
    F("d49", "Env Release", d.d[49]);
    F("d50", "Prog Volume", d.d[50]);
    F("d51", "Chorus Depth", d.d[51]);
    F("d52", "LFO Freq", d.d[52]);
    F("d53", "LFO Tri", d.d[53]);
    F("d54", "LFO Saw", d.d[54]);
    F("d55", "LFO Ramp", d.d[55]);
    F("d56", "LFO Square", d.d[56]);
    F("d57", "LFO S/H", d.d[57]);
    F("d58", "Mod FM1", d.d[58]);
    F("d59", "Mod FM2", d.d[59]);
    F("d60", "Mod FM3", d.d[60]);
    F("d61", "Mod PW1", d.d[61]);
    F("d62", "Mod PW2", d.d[62]);
    F("d63", "Mod PW3", d.d[63]);
    F("d64", "Mod Filter", d.d[64]);
    F("d65", "PolyMod Osc3", d.d[65]);
    F("d66", "PolyMod Env", d.d[66]);
    F("d67", "PolyMod Contour", d.d[67]);
    F("d68", "PolyMod Invert", d.d[68]);
    F("d69", "PolyMod FM1", d.d[69]);
    F("d70", "PolyMod FM2", d.d[70]);
    F("d71", "PolyMod PM1", d.d[71]);
    F("d72", "PolyMod PM2", d.d[72]);
    F("d73", "PolyMod Filter", d.d[73]);
    F("d74", "Pedal1 Amount", d.d[74]);
    F("d75", "Pedal1 Pitch", d.d[75]);
    F("d76", "Pedal1 Filter", d.d[76]);
    F("d77", "Pedal1 Volume", d.d[77]);
    F("d78", "Pedal2 Amount", d.d[78]);
    F("d79", "Pedal2 Mod", d.d[79]);
    F("d80", "Pedal2 Osc2", d.d[80]);
    F("d81", "Mono", d.d[81]);
    F("d82", "Hold", d.d[82]);
    F("d83", "Multi", d.d[83]);
    F("d84", "Glide", d.d[84]);
    F("d85", "Glide On", d.d[85]);
    F("d86", "Transpose 1", d.d[86]);
    F("d87", "Transpose 2", d.d[87]);
    F("d88", "Transpose 3", d.d[88]);
    F("d89", "Tuning (Bend Range)", d.d[89]);
    F("d90", "Mod Depth", d.d[90]);
    F("d91", "Chorus Gain", d.d[91]);
    F("d92", "Master Volume", d.d[92]);
    F("d94", "Fine Tune", d.d[94]);
    return {p.begin(), p.end()};
}

MemorymoogProcessor::MemorymoogProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjLog("processor ctor: end");
}

void MemorymoogProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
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

MemorymoogVoice::Params MemorymoogProcessor::readParams() const
{
    MemorymoogVoice::Params p;
    for (int i = 0; i < 95; ++i)
    {
        if (i != 93)
        {
            p.d[(size_t) i] = dev(i);
        }
    }
    p.modWheel = modWheel_.load();
    p.pedal1 = pedal1_.load();
    p.pedal2 = pedal2_.load();
    return p;
}

// ---------------------------------------------------------------- voices

void MemorymoogProcessor::voiceNoteOn(int note, float velocity)
{
    note = juce::jlimit(0, 127, note);
    // G-Mono (BRISTOL_V_UNISON): the same note goes to every
    // voice. Otherwise allocate one: same-note gated, free,
    // oldest releasing, then steal the oldest gated voice.
    std::vector<Voice*> targets;
    if (dev(81) > 0.0001f)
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

    const float bend = pitchWheel_.load() * dev(89) * 12.0f;
    const float targetPitch = 0.5f + ((float) note + bend - 69.0f) / 120.0f;
    // memoryGlide: glide knob only counts while Glide-On is on.
    const float glide = dev(85) > 0.0001f ? dev(84) : 0.0f;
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

void MemorymoogProcessor::voiceNoteOff(int note)
{
    for (auto& v : voices_)
    {
        if (v.active && v.gate && v.note == note)
        {
            v.gate = false; // pitch (v.note) kept through release
        }
    }
}

void MemorymoogProcessor::inputNoteOn(int note, float velocity)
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

void MemorymoogProcessor::inputNoteOff(int note)
{
    // G-Hold (BRISTOL_HOLD / KEYHOLD): note-offs are ignored
    // while Hold is on (midinote.c). Turning Hold off releases
    // them (see processBlock prevHold_ transition).
    if (dev(82) > 0.0001f)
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

void MemorymoogProcessor::releaseHeldNotes()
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

void MemorymoogProcessor::allNotesOff(bool soundOff)
{
    held_.clear();
    for (auto& v : voices_)
    {
        v.gate = false;
        if (soundOff)
        {
            v.active = false;
            v.voice.resetEnvelopes(); // panic: no stale env state
        }
    }
}

void MemorymoogProcessor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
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
    // Global preops run every block (noise/LFO free-run).
    global_.update(params);
    global_.render(num);

    // Fine tune gtune = 1 + (note_diff - 1) * (value*2 - 1),
    // note_diff = 2^(1/12) (memorymoogController case 1, device 94).
    const double gtune = 1.0 + (std::pow(2.0, 1.0 / 12.0) - 1.0) * ((double) params.d[94] * 2.0 - 1.0);
    const float gtuneSemis = (float) (12.0 * std::log2(gtune));
    // Tuning knob (89) = midi_pitch = value * 12 semitones.
    const float bendSemis = pitchWheel_.load() * params.d[89] * 12.0f;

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

    // Postops gain (memorymoogPostops): master (92) + pedal vol.
    float gain = params.d[92];
    if (params.on(77))
    {
        gain += params.d[74] * pedal1_.load();
    }
    if (gain != 1.0f)
    {
        for (int i = 0; i < num; ++i)
        {
            mixBuf_[(size_t) i] *= gain;
        }
    }

    // Global stereo vibrachorus (effect[0], dimensionD).
    chorus_.setMemoryMoog(params.d[51], params.d[91]);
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

void MemorymoogProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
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
    const bool hold = dev(82) > 0.0001f;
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
            else if (msg.isController() && msg.getControllerNumber() == 7)
            {
                pedal1_.store((float) msg.getControllerValue() / 127.0f);
            }
            else if (msg.isController() && msg.getControllerNumber() == 11)
            {
                pedal2_.store((float) msg.getControllerValue() / 127.0f);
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

void MemorymoogProcessor::handleBrightonMsg(int controller, int oper, int value)
{
    if (syncingToGui)
    {
        return;
    }
    auto setDev = [this](int device, float v01) {
        if (device == 93 || device < 0 || device > 94)
        {
            return;
        }
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", device);
        if (auto* par = apvts.getParameter(id))
        {
            par->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, v01));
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
    {                        // already scaled by Tuning knob 89 in
                             // memMoogModCallback, verbatim)
        pitchWheel_.store(juce::jlimit(-1.0f, 1.0f, (v - 0.5f) * 2.0f));
        return;
    }
    if (controller == 0x1001) // Mods mod wheel (memMoogModCallback)
    {
        if (oper == 1)
        {
            modWheel_.store((float) value / 127.0f);
        }
        return;
    }
    if (controller == 0x1002) // shim mem.param diff forward:
    {                         // operator = device index (covers
                              // transpose/glide/joint-release/
                              // Osc3-LFO/autotune + memory loads)
        setDev(oper, v);
        return;
    }
    if (controller == 127) // BRISTOL_HOLD (keyHold, device 82)
    {
        if ((value & 0x0c00) == 0x0c00)
        {
            setDev(82, (value & 1) != 0 ? 1.0f : 0.0f);
        }
        return;
    }

    // Seam triples from the brightonMemoryMoog.c dispatch table.
    // Radio/stepped sends carry raw values; continuous sends
    // 0..16383. Ambiguous result-only sends ((126,0) glide,
    // (6,3) joint release, (3,3) filter track, (2,1,10)
    // Osc3-LFO) are covered by the 0x1002 diff forward above.
    switch (controller)
    {
        case 0: // Osc1: (0,0) PW, (0,1) transpose step,
            // (0,4/5/6) ramp/tri/square; (0,2) tune init
            if (oper == 0)
            {
                setDev(5, v);
            }
            else if (oper == 1 && value >= 0 && value <= 3)
            {
                for (int i = 0; i < 4; ++i)
                {
                    setDev(i, i == value ? 1.0f : 0.0f);
                }
            }
            else if (oper == 6)
            {
                setDev(6, v);
            }
            else if (oper == 4)
            {
                setDev(7, v);
            }
            else if (oper == 5)
            {
                setDev(8, v);
            }
            break;
        case 1: // Osc2 + Osc1-Sync (1,7)
            if (oper == 7)
            {
                setDev(4, v);
            }
            else if (oper == 1 && value >= 0 && value <= 3)
            {
                for (int i = 0; i < 4; ++i)
                {
                    setDev(9 + i, i == value ? 1.0f : 0.0f);
                }
            }
            else if (oper == 2)
            {
                setDev(13, v);
            }
            else if (oper == 0)
            {
                setDev(14, v);
            }
            else if (oper == 6)
            {
                setDev(15, v);
            }
            else if (oper == 4)
            {
                setDev(16, v);
            }
            else if (oper == 5)
            {
                setDev(17, v);
            }
            break;
        case 2: // Osc3; (2,1,10) = Osc3-LFO, diff forward covers it
            if (oper == 1 && value >= 0 && value <= 3)
            {
                for (int i = 0; i < 4; ++i)
                {
                    setDev(18 + i, i == value ? 1.0f : 0.0f);
                }
            }
            else if (oper == 2)
            {
                setDev(22, v);
            }
            else if (oper == 0)
            {
                setDev(23, v);
            }
            else if (oper == 6)
            {
                setDev(24, v);
            }
            else if (oper == 4)
            {
                setDev(25, v);
            }
            else if (oper == 5)
            {
                setDev(26, v);
            }
            break;
        case 3: // Filter (3,0/1); (3,2) mod amount + (3,4) type
            // init constants ignored; (3,3) filterTrack result
            if (oper == 0)
            {
                setDev(33, v);
            }
            else if (oper == 1)
            {
                setDev(34, v);
            }
            break;
        case 4: // Filter ADSR; (4,4) gain/(4,5) velocity init
            if (oper >= 0 && oper <= 3)
            {
                setDev(36 + oper, v);
            }
            break;
        case 6: // Amp ADSR (6,0..2,4,6,7,8); (6,3) joint release
            if (oper == 0)
            {
                setDev(42, v);
            }
            else if (oper == 1)
            {
                setDev(43, v);
            }
            else if (oper == 2)
            {
                setDev(44, v);
            }
            else if (oper == 4)
            {
                setDev(50, v);
            }
            else if (oper == 6)
            {
                setDev(46, v);
            }
            else if (oper == 7)
            {
                setDev(47, v);
            }
            else if (oper == 8)
            {
                setDev(48, v);
            }
            break;
        case 7: // Noise gain init constant, no panel device
            break;
        case 8: // LFO rate
            if (oper == 0)
            {
                setDev(52, v);
            }
            break;
        case 100: // Chorus: (100,0) depth, (100,1) gain
            if (oper == 0)
            {
                setDev(51, v);
            }
            else if (oper == 1)
            {
                setDev(91, v);
            }
            break;
        case 126: // memorymoogController panel parameters
            switch (oper)
            {
                case 1:
                    setDev(94, v);
                    break; // fine tune gtune
                case 2:
                    setDev(81, v);
                    break; // G-Mono unison
                case 3:
                    setDev(90, v);
                    break; // ModDepth lfogain
                case 4:    // LFO waveform radio, raw 0..4
                    if (value >= 0 && value <= 4)
                    {
                        for (int i = 0; i < 5; ++i)
                        {
                            setDev(53 + i, i == value ? 1.0f : 0.0f);
                        }
                    }
                    break;
                case 6:
                    setDev(83, v);
                    break; // G-Multi
                case 7:
                    setDev(28, v);
                    break; // Osc3-KBD
                case 8:
                    setDev(58, v);
                    break;
                case 9:
                    setDev(59, v);
                    break;
                case 10:
                    setDev(60, v);
                    break;
                case 11:
                    setDev(61, v);
                    break;
                case 12:
                    setDev(62, v);
                    break;
                case 13:
                    setDev(63, v);
                    break;
                case 14:
                    setDev(64, v);
                    break;
                case 16:
                    setDev(92, v);
                    break; // master gain
                case 17:
                    setDev(35, v);
                    break; // VCF env amount
                case 20:
                    setDev(65, v);
                    break;
                case 21:
                    setDev(66, v);
                    break;
                case 22:
                    setDev(69, v);
                    break;
                case 23:
                    setDev(70, v);
                    break;
                case 24:
                    setDev(71, v);
                    break;
                case 25:
                    setDev(72, v);
                    break;
                case 26:
                    setDev(73, v);
                    break;
                case 27:
                    setDev(67, v);
                    break;
                case 28:
                    setDev(68, v);
                    break;
                case 30:
                    setDev(29, v);
                    break;
                case 31:
                    setDev(30, v);
                    break;
                case 32:
                    setDev(31, v);
                    break;
                case 33:
                    setDev(32, v);
                    break;
                case 40:
                    setDev(74, v);
                    break;
                case 41:
                    setDev(75, v);
                    break;
                case 42:
                    setDev(76, v);
                    break;
                case 43:
                    setDev(77, v);
                    break;
                case 44:
                    setDev(78, v);
                    break;
                case 45:
                    setDev(79, v);
                    break;
                case 46:
                    setDev(80, v);
                    break;
                case 47:
                    setDev(89, v);
                    break; // Tuning/bend range
                default:
                    break; // (126,0) glide result, diff covers
            }
            break;
        default:
            break;
    }
    // Memory/MIDI buttons are handled inside Brighton
    // (memMoogMemory/memMoogMidi in brightonMemoryMoog.c + shim
    // slots); a memory load dispatches every device through the
    // cases above and the 0x1002 diff forward.
}

juce::AudioProcessorEditor* MemorymoogProcessor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<MemorymoogEditor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void MemorymoogProcessor::getStateInformation(juce::MemoryBlock& dest)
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

void MemorymoogProcessor::setStateInformation(const void* data, int size)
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
    return new MemorymoogProcessor();
}
