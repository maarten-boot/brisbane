/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BjEditorHost.h" // P4.7 (S-V19): Classic | Simple views
#include "BjLog.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
juce::AudioParameterFloat* floatParam(const char* id, const char* name, float lo, float hi, float step, float def)
{
    juce::NormalisableRange<float> range(lo, hi);
    if (step > 0.0f)
    {
        range.interval = step;
    }
    return new juce::AudioParameterFloat(juce::ParameterID{id, 1}, name, range, def);
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout Arp2600Processor::createLayout()
{
    // Defaults = Arp2600Voice::Params defaults = arp26000.mem
    // (arp2600Configure loads slot 0), devices 0..121 in
    // brightonArp2600.c locations-table order + device 198
    // global volume (configure forces 0.8). Stepped ranges:
    // transpose sliders 0..4, tracking switches 0..2, patch
    // outputs 0..60 (stored connect value).
    Arp2600Voice::Params d;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    auto F = [&](const char* id, const char* n, float lo, float hi, float v) {
        p.emplace_back(floatParam(id, n, lo, hi, 0.0f, v));
    };
    auto S = [&](const char* id, const char* n, float lo, float hi, float step, float v) {
        p.emplace_back(floatParam(id, n, lo, hi, step, v));
    };
    F("d0", "EnvFollow Gain", 0.0f, 1.0f, d.d[0]);
    F("d1", "RM in1 level", 0.0f, 1.0f, d.d[1]);
    F("d2", "RM in2 level", 0.0f, 1.0f, d.d[2]);
    S("d3", "VCO1 Transpose", 0.0f, 4.0f, 1.0f, d.d[3]);
    S("d4", "VCO1 Tracking", 0.0f, 2.0f, 1.0f, d.d[4]);
    F("d5", "VCO1 FM Mod1 lvl", 0.0f, 1.0f, d.d[5]);
    F("d6", "VCO1 FM Mod2 lvl", 0.0f, 1.0f, d.d[6]);
    F("d7", "VCO1 FM Mod3 lvl", 0.0f, 1.0f, d.d[7]);
    F("d8", "VCO1 Sync 2->1", 0.0f, 1.0f, d.d[8]);
    F("d9", "VCO1 Tune Coarse", 0.0f, 1.0f, d.d[9]);
    F("d10", "VCO1 Tune Fine", 0.0f, 1.0f, d.d[10]);
    S("d11", "VCO2 Transpose", 0.0f, 4.0f, 1.0f, d.d[11]);
    S("d12", "VCO2 Tracking", 0.0f, 2.0f, 1.0f, d.d[12]);
    F("d13", "VCO2 FM Mod1 lvl", 0.0f, 1.0f, d.d[13]);
    F("d14", "VCO2 FM Mod2 lvl", 0.0f, 1.0f, d.d[14]);
    F("d15", "VCO2 FM Mod3 lvl", 0.0f, 1.0f, d.d[15]);
    F("d16", "VCO2 PWM", 0.0f, 1.0f, d.d[16]);
    F("d17", "VCO2 Tune Coarse", 0.0f, 1.0f, d.d[17]);
    F("d18", "VCO2 Tune Fine", 0.0f, 1.0f, d.d[18]);
    F("d19", "VCO2 PW", 0.0f, 1.0f, d.d[19]);
    S("d20", "VCO3 Transpose", 0.0f, 4.0f, 1.0f, d.d[20]);
    S("d21", "VCO3 Tracking", 0.0f, 2.0f, 1.0f, d.d[21]);
    F("d22", "VCO3 FM Mod1 lvl", 0.0f, 1.0f, d.d[22]);
    F("d23", "VCO3 FM Mod2 lvl", 0.0f, 1.0f, d.d[23]);
    F("d24", "VCO3 FM Mod3 lvl", 0.0f, 1.0f, d.d[24]);
    F("d25", "VCO3 PWM", 0.0f, 1.0f, d.d[25]);
    F("d26", "VCO3 Tune Coarse", 0.0f, 1.0f, d.d[26]);
    F("d27", "VCO3 Tune Fine", 0.0f, 1.0f, d.d[27]);
    F("d28", "VCO3 PW", 0.0f, 1.0f, d.d[28]);
    F("d29", "VCF Mix1 lvl", 0.0f, 1.0f, d.d[29]);
    F("d30", "VCF Mix2 lvl", 0.0f, 1.0f, d.d[30]);
    F("d31", "VCF Mix3 lvl", 0.0f, 1.0f, d.d[31]);
    F("d32", "VCF Mix4 lvl", 0.0f, 1.0f, d.d[32]);
    F("d33", "VCF Mix5 lvl", 0.0f, 1.0f, d.d[33]);
    F("d34", "VCF Mod1 lvl", 0.0f, 1.0f, d.d[34]);
    F("d35", "VCF Mod2 lvl", 0.0f, 1.0f, d.d[35]);
    F("d36", "VCF Mod3 lvl", 0.0f, 1.0f, d.d[36]);
    F("d37", "VCF Cutoff", 0.0f, 1.0f, d.d[37]);
    F("d38", "VCF Resonance", 0.0f, 1.0f, d.d[38]);
    F("d39", "Attack", 0.0f, 1.0f, d.d[39]);
    F("d40", "Decay", 0.0f, 1.0f, d.d[40]);
    F("d41", "Sustain", 0.0f, 1.0f, d.d[41]);
    F("d42", "Release", 0.0f, 1.0f, d.d[42]);
    F("d43", "AR Attack", 0.0f, 1.0f, d.d[43]);
    F("d44", "AR Release", 0.0f, 1.0f, d.d[44]);
    F("d45", "AR Gate", 0.0f, 1.0f, d.d[45]);
    F("d46", "VCA Mix1 lvl", 0.0f, 1.0f, d.d[46]);
    F("d47", "VCA Mix2 lvl", 0.0f, 1.0f, d.d[47]);
    F("d48", "VCA Mod1 lvl", 0.0f, 1.0f, d.d[48]);
    F("d49", "VCA Mod2 lvl", 0.0f, 1.0f, d.d[49]);
    F("d50", "Mix lvl1", 0.0f, 1.0f, d.d[50]);
    F("d51", "Mix lvl2", 0.0f, 1.0f, d.d[51]);
    F("d52", "FX Return Left", 0.0f, 1.0f, d.d[52]);
    F("d53", "FX Return Right", 0.0f, 1.0f, d.d[53]);
    F("d54", "Chorus Speed", 0.0f, 1.0f, d.d[54]);
    F("d55", "Chorus Depth", 0.0f, 1.0f, d.d[55]);
    F("d56", "Chorus Scan", 0.0f, 1.0f, d.d[56]);
    F("d57", "Chorus Gain", 0.0f, 1.0f, d.d[57]);
    F("d58", "Reverb Delay", 0.0f, 1.0f, d.d[58]);
    F("d59", "Reverb Feedback", 0.0f, 1.0f, d.d[59]);
    F("d60", "Reverb Crossover", 0.0f, 1.0f, d.d[60]);
    F("d61", "Reverb Wet", 0.0f, 1.0f, d.d[61]);
    F("d62", "Manual Start", 0.0f, 1.0f, d.d[62]);
    F("d63", "Noise White/Pink", 0.0f, 1.0f, d.d[63]);
    F("d64", "Noise Level", 0.0f, 1.0f, d.d[64]);
    F("d65", "LFO Level", 0.0f, 1.0f, d.d[65]);
    F("d66", "LFO Rate", 0.0f, 1.0f, d.d[66]);
    F("d67", "LFO Sync", 0.0f, 1.0f, d.d[67]);
    F("d68", "Volume Program", 0.0f, 1.0f, d.d[68]);
    F("d69", "Volume Pan", 0.0f, 1.0f, d.d[69]);
    F("d70", "Input Gain", 0.0f, 1.0f, d.d[70]);
    F("d71", "Glide", 0.0f, 1.0f, d.d[71]);
    F("d72", "Mix1 Gain1", 0.0f, 1.0f, d.d[72]);
    F("d73", "Mix1 Gain2", 0.0f, 1.0f, d.d[73]);
    F("d74", "Mix2 Gain1", 0.0f, 1.0f, d.d[74]);
    F("d75", "Mix3 LagRate", 0.0f, 1.0f, d.d[75]);
    F("d76", "VCA Initial Vol", 0.0f, 1.0f, d.d[76]);
    F("d77", "Dummy 77", 0.0f, 1.0f, d.d[77]);
    F("d78", "Dummy 78", 0.0f, 1.0f, d.d[78]);
    F("d79", "Dummy 79", 0.0f, 1.0f, d.d[79]);
    F("d80", "Dummy 80", 0.0f, 1.0f, d.d[80]);
    F("d81", "Dummy 81", 0.0f, 1.0f, d.d[81]);
    S("d82", "Output Preamp", 0.0f, 60.0f, 1.0f, d.d[82]);
    S("d83", "Patch Output 1", 0.0f, 60.0f, 1.0f, d.d[83]);
    S("d84", "Patch Output 2", 0.0f, 60.0f, 1.0f, d.d[84]);
    S("d85", "Patch Output 3", 0.0f, 60.0f, 1.0f, d.d[85]);
    S("d86", "Patch Output 4", 0.0f, 60.0f, 1.0f, d.d[86]);
    S("d87", "Patch Output 5", 0.0f, 60.0f, 1.0f, d.d[87]);
    S("d88", "Patch Output 6", 0.0f, 60.0f, 1.0f, d.d[88]);
    S("d89", "Patch Output 7", 0.0f, 60.0f, 1.0f, d.d[89]);
    S("d90", "Patch Output 8", 0.0f, 60.0f, 1.0f, d.d[90]);
    S("d91", "Patch Output 9", 0.0f, 60.0f, 1.0f, d.d[91]);
    S("d92", "Patch Output 10", 0.0f, 60.0f, 1.0f, d.d[92]);
    S("d93", "Patch Output 11", 0.0f, 60.0f, 1.0f, d.d[93]);
    S("d94", "Patch Output 12", 0.0f, 60.0f, 1.0f, d.d[94]);
    S("d95", "Patch Output 13", 0.0f, 60.0f, 1.0f, d.d[95]);
    S("d96", "Patch Output 14", 0.0f, 60.0f, 1.0f, d.d[96]);
    S("d97", "Patch Output 15", 0.0f, 60.0f, 1.0f, d.d[97]);
    S("d98", "Patch Output 16", 0.0f, 60.0f, 1.0f, d.d[98]);
    S("d99", "Patch Output 17", 0.0f, 60.0f, 1.0f, d.d[99]);
    S("d100", "Patch Output 18", 0.0f, 60.0f, 1.0f, d.d[100]);
    S("d101", "Patch Output 19", 0.0f, 60.0f, 1.0f, d.d[101]);
    S("d102", "Patch Output 20", 0.0f, 60.0f, 1.0f, d.d[102]);
    S("d103", "Patch Output 21", 0.0f, 60.0f, 1.0f, d.d[103]);
    S("d104", "Patch Output 22", 0.0f, 60.0f, 1.0f, d.d[104]);
    S("d105", "Patch Output 23", 0.0f, 60.0f, 1.0f, d.d[105]);
    S("d106", "Patch Output 24", 0.0f, 60.0f, 1.0f, d.d[106]);
    S("d107", "Patch Output 25", 0.0f, 60.0f, 1.0f, d.d[107]);
    S("d108", "Patch Output 26", 0.0f, 60.0f, 1.0f, d.d[108]);
    S("d109", "Patch Output 27", 0.0f, 60.0f, 1.0f, d.d[109]);
    S("d110", "Patch Output 28", 0.0f, 60.0f, 1.0f, d.d[110]);
    S("d111", "Patch Output 29", 0.0f, 60.0f, 1.0f, d.d[111]);
    S("d112", "Patch Output 30", 0.0f, 60.0f, 1.0f, d.d[112]);
    S("d113", "Patch Output 31", 0.0f, 60.0f, 1.0f, d.d[113]);
    S("d114", "Patch Output 32", 0.0f, 60.0f, 1.0f, d.d[114]);
    S("d115", "Patch Output 33", 0.0f, 60.0f, 1.0f, d.d[115]);
    S("d116", "Patch Output 34", 0.0f, 60.0f, 1.0f, d.d[116]);
    S("d117", "Patch Output 35", 0.0f, 60.0f, 1.0f, d.d[117]);
    S("d118", "Patch Output 36", 0.0f, 60.0f, 1.0f, d.d[118]);
    S("d119", "Patch Output 37", 0.0f, 60.0f, 1.0f, d.d[119]);
    S("d120", "Patch Output 38", 0.0f, 60.0f, 1.0f, d.d[120]);
    S("d121", "Patch Output 39", 0.0f, 60.0f, 1.0f, d.d[121]);
    F("d198", "Volume Global", 0.0f, 1.0f, d.globalVolume);
    return {p.begin(), p.end()};
}

Arp2600Processor::Arp2600Processor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjLog("processor ctor: end");
}

void Arp2600Processor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    bjLog("prepareToPlay");
    allNotesOff(true);
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    voice_.setSampleRate(sampleRate_);
    chorus_.prepare(sampleRate_);
    reverb_.prepare(sampleRate_);
    const size_t n = (size_t) std::max(1, samplesPerBlock);
    gateBuf_.assign(n, 0.0f);
    trigBuf_.assign(n, 0.0f);
    pitchBuf_.assign(n, 0.5f);
    fxBuf_.assign(n, 0.0f);
    panBuf_.assign(n, 0.0f);
    leftInBuf_.assign(n, 0.0f);
    rightInBuf_.assign(n, 0.0f);
    outLBuf_.assign(n, 0.0f);
    outRBuf_.assign(n, 0.0f);
}

Arp2600Voice::Params Arp2600Processor::readParams() const
{
    Arp2600Voice::Params p;
    for (int i = 0; i < Arp2600Voice::kDevices; ++i)
    {
        p.d[(size_t) i] = dev(i);
    }
    p.globalVolume = dev(198);
    p.modWheel = modWheel_.load();
    return p;
}

// ------------------------------------------------------------------ mono

void Arp2600Processor::inputNoteOn(int note, float velocity)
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

    // Monophonic, last-note priority (emulate.voices = 1).
    const bool hadLastKey = note_ >= 0;
    const float targetPitch = 0.5f + ((float) note - 69.0f) / 120.0f;
    const float glide = dev(71);
    const double glideSeconds = (double) glide * glide * 5.0;
    note_ = note;
    gate_ = true;
    active_ = true;
    triggerPending_ = true;
    velocity_ = velocity;
    glideStep_ = 0.0f;
    if (hadLastKey && glideSeconds > 0.0)
    {
        glideStep_ = (float) (std::abs(targetPitch - currentPitch_) / (glideSeconds * sampleRate_));
    }
    if (!hadLastKey)
    {
        currentPitch_ = targetPitch;
    }
}

void Arp2600Processor::inputNoteOff(int note)
{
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
    if (!held_.empty())
    {
        // Fall back to the most recent still-held note.
        const auto& h = held_.back();
        note_ = h.input;
        velocity_ = h.velocity;
        gate_ = true;
        active_ = true;
        triggerPending_ = true;
    }
    else if (note_ == note)
    {
        gate_ = false; // pitch kept through release
    }
}

void Arp2600Processor::allNotesOff(bool soundOff)
{
    held_.clear();
    gate_ = false;
    if (soundOff)
    {
        active_ = false;
        voice_.resetEnvelopes(); // panic: no stale env state
        chorus_.reset();
        reverb_.reset();
    }
}

void Arp2600Processor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
{
    if (num <= 0)
    {
        return;
    }
    if ((int) gateBuf_.size() < num)
    {
        gateBuf_.assign((size_t) num, 0.0f);
        trigBuf_.assign((size_t) num, 0.0f);
        pitchBuf_.assign((size_t) num, 0.5f);
        fxBuf_.assign((size_t) num, 0.0f);
        panBuf_.assign((size_t) num, 0.0f);
        leftInBuf_.assign((size_t) num, 0.0f);
        rightInBuf_.assign((size_t) num, 0.0f);
        outLBuf_.assign((size_t) num, 0.0f);
        outRBuf_.assign((size_t) num, 0.0f);
    }
    std::fill(outLBuf_.begin(), outLBuf_.begin() + num, 0.0f);
    std::fill(outRBuf_.begin(), outRBuf_.begin() + num, 0.0f);

    auto params = readParams();
    params.velocity = velocity_;

    // Render the voice while gated/releasing, and also while
    // VCA Initial Vol (device 76) holds it open (drone) or the
    // AR envelope is still sounding through a patch. Idle
    // voices are not rendered (FX tails still run below).
    const bool drone = params.d[76] > 0.0001f;
    if (active_ || drone)
    {
        if (note_ < 0)
        {
            note_ = 69;
            currentPitch_ = 0.5f;
        }
        voice_.update(params);
        std::fill(gateBuf_.begin(), gateBuf_.begin() + num, gate_ ? 1.0f : 0.0f);
        std::fill(trigBuf_.begin(), trigBuf_.begin() + num, 0.0f);
        if (triggerPending_)
        {
            // Gate pulse: Bristol KEYON/REON restrikes the
            // envelopes even legato.
            for (int i = 0; i < std::min(num, 32); ++i)
            {
                gateBuf_[(size_t) i] = 0.0f;
            }
            trigBuf_[0] = 1.0f;
            triggerPending_ = false;
        }
        const float bendSemis = pitchWheel_.load() * 2.0f;
        const float targetPitch = 0.5f + ((float) note_ + bendSemis - 69.0f) / 120.0f;
        const float glideTarget = 0.5f + ((float) note_ - 69.0f) / 120.0f;
        for (int i = 0; i < num; ++i)
        {
            if (glideStep_ > 0.0f)
            {
                const float diff = glideTarget - currentPitch_;
                if (std::abs(diff) <= glideStep_)
                {
                    currentPitch_ = glideTarget;
                    glideStep_ = 0.0f;
                }
                else
                {
                    currentPitch_ += diff > 0.0f ? glideStep_ : -glideStep_;
                }
                pitchBuf_[(size_t) i] = currentPitch_ + bendSemis / 120.0f;
            }
            else
            {
                currentPitch_ = glideTarget;
                pitchBuf_[(size_t) i] = targetPitch;
            }
        }
        voice_.render(gateBuf_.data(), trigBuf_.data(), pitchBuf_.data(), nullptr, num, fxBuf_.data(), panBuf_.data(),
                      leftInBuf_.data(), rightInBuf_.data());
        if (!gate_ && voice_.envelopeDone() && !drone)
        {
            active_ = false;
        }

        // operateArp2600Postops: dimension chorus on the MIX_FX
        // feed (leftbuf), then pan merge: left/right buffers
        // scaled by (1-pan)/pan * volume * 2, pan buffer added,
        // LEFT_IN/RIGHT_IN added. Volume = device 68 * device
        // 198 (arp2600Volume), normalized from Bristol's x256.
        chorus_.setDimension(params.d[54], params.d[55], params.d[56], params.d[57]);
        chorus_.process(fxBuf_.data(), outLBuf_.data(), outRBuf_.data(), num);
        const float volume = params.d[68] * params.globalVolume;
        const float pan = juce::jlimit(0.0f, 1.0f, params.d[69]);
        const float gainL = (1.0f - pan) * volume * 2.0f;
        const float gainR = pan * volume * 2.0f;
        for (int i = 0; i < num; ++i)
        {
            outLBuf_[(size_t) i] = (outLBuf_[(size_t) i] + panBuf_[(size_t) i]) * gainL + leftInBuf_[(size_t) i];
            outRBuf_[(size_t) i] = (outRBuf_[(size_t) i] + panBuf_[(size_t) i]) * gainR + rightInBuf_[(size_t) i];
        }
    }

    // Reverb effect[0] (controller 99): always runs so tails
    // decay after the voice stops.
    reverb_.setParams(params.d[58], params.d[59], params.d[60], params.d[61], params.d[52], params.d[53]);
    reverb_.process(outLBuf_.data(), outRBuf_.data(), num);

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

void Arp2600Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const int numSamples = buffer.getNumSamples();
    uiKeys.merge(midi, numSamples); // P4.7: notes from the on-screen keyboard

    if (panic_.exchange(false))
    {
        allNotesOff(true); // editor closed / panic: nothing stuck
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
                    std::vector<int> gone;
                    held_.erase(std::remove_if(held_.begin(), held_.end(),
                                               [&gone](const HeldNote& h) {
                                                   if (h.released)
                                                   {
                                                       gone.push_back(h.input);
                                                   }
                                                   return h.released;
                                               }),
                                held_.end());
                    for (int n : gone)
                    {
                        if (held_.empty() && note_ == n)
                        {
                            gate_ = false;
                        }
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

void Arp2600Processor::handleBrightonMsg(int controller, int oper, int value)
{
    if (syncingToGui)
    {
        return;
    }
    auto setDevRaw = [this](int device, float raw) {
        if (device < 0 || device > 198)
        {
            return;
        }
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", device);
        if (auto* par = apvts.getParameter(id))
        {
            par->setValueNotifyingHost(par->convertTo0to1(raw));
        }
    };

    if (controller == 0xd00) // BRISTOL_EVENT_KEYON (Manual Start)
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
    if (controller == 0x1002) // shim mem.param diff forward:
    {                         // operator = device index,
                              // value = raw * 16383 / 4
        setDevRaw(oper, (float) value * 4.0f / 16383.0f);
        return;
    }
    // Patching seam (arp2600IOSelect / arp2600LoadMemory):
    // 100 add patch (oper = output, value = engine input),
    // 101 clear patch, 102 clear all patches. Stored param
    // value = engine input + 1, 0 = normalled.
    if (controller == 100)
    {
        if (oper >= 0 && oper < 40)
        {
            setDevRaw(82 + oper, (float) (value + 1));
        }
        return;
    }
    if (controller == 101)
    {
        if (oper >= 0 && oper < 40 && (int) std::lround(dev(82 + oper)) == value + 1)
        {
            setDevRaw(82 + oper, 0.0f);
        }
        return;
    }
    if (controller == 102)
    {
        for (int o = 0; o < 40; ++o)
        {
            setDevRaw(82 + o, 0.0f);
        }
        return;
    }
    // All other seam triples (dispatch table values, volume
    // result, MIDI channel 127, init constants) are covered by
    // the 0x1002 diff forward or are Brighton-internal.
}

juce::AudioProcessorEditor* Arp2600Processor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<Arp2600Editor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void Arp2600Processor::getStateInformation(juce::MemoryBlock& dest)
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

void Arp2600Processor::setStateInformation(const void* data, int size)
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
    return new Arp2600Processor();
}
