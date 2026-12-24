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

juce::AudioProcessorValueTreeState::ParameterLayout OdysseyProcessor::createLayout()
{
    // Defaults = OdysseyVoice::Params defaults = odyssey11.mem
    // devices 0..59 + device 60 dual off. Order = panel device
    // index (brightonOdyssey.c locations table). altPanel is the
    // panel-switch filter type (4 alt / 0 main), not a device.
    OdysseyVoice::Params d;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    p.emplace_back(floatParam("glide", "Glide", d.glide));                          // 0
    p.emplace_back(intParam("transpose", "Transpose", 0, 2, d.transpose));          // 1
    p.emplace_back(floatParam("vco1Fm1", "VCO1 FM 1", d.vco1Fm1));                  // 2
    p.emplace_back(floatParam("vco1Fm2", "VCO1 FM 2", d.vco1Fm2));                  // 3
    p.emplace_back(floatParam("vco1Pw", "VCO1 PW", d.vco1Pw));                      // 4
    p.emplace_back(floatParam("vco1Pwm", "VCO1 PWM", d.vco1Pwm));                   // 5
    p.emplace_back(floatParam("vco1Coarse", "VCO1 Coarse", d.vco1Coarse));          // 6
    p.emplace_back(floatParam("vco1Fine", "VCO1 Fine", d.vco1Fine));                // 7
    p.emplace_back(boolParam("vco1Mod1Sin", "VCO1 Mod1 Sin/Sqr", d.vco1Mod1Sin));   // 8
    p.emplace_back(boolParam("vco1Mod2Sh", "VCO1 Mod2 SH/Env", d.vco1Mod2Sh));      // 9
    p.emplace_back(boolParam("vco1PwmSine", "VCO1 PWM Sine/Env", d.vco1PwmSine));   // 10
    p.emplace_back(boolParam("vco1Kbd", "VCO1 KBD/LFO", d.vco1Kbd));                // 11
    p.emplace_back(floatParam("vco2Fm1", "VCO2 FM 1", d.vco2Fm1));                  // 12
    p.emplace_back(floatParam("vco2Fm2", "VCO2 FM 2", d.vco2Fm2));                  // 13
    p.emplace_back(floatParam("vco2Pw", "VCO2 PW", d.vco2Pw));                      // 14
    p.emplace_back(floatParam("vco2Pwm", "VCO2 PWM", d.vco2Pwm));                   // 15
    p.emplace_back(floatParam("vco2Coarse", "VCO2 Coarse", d.vco2Coarse));          // 16
    p.emplace_back(floatParam("vco2Fine", "VCO2 Fine", d.vco2Fine));                // 17
    p.emplace_back(boolParam("vco2Mod1Sin", "VCO2 Mod1 Sin/SH", d.vco2Mod1Sin));    // 18
    p.emplace_back(boolParam("vco2Mod2Sh", "VCO2 Mod2 SH/Env", d.vco2Mod2Sh));      // 19
    p.emplace_back(boolParam("vco2PwmSine", "VCO2 PWM Sine/Env", d.vco2PwmSine));   // 20
    p.emplace_back(boolParam("vco2Sync", "VCO2 Sync", d.vco2Sync));                 // 21
    p.emplace_back(floatParam("shMix1", "S/H Mix 1", d.shMix1));                    // 22
    p.emplace_back(floatParam("shMix2", "S/H Mix 2", d.shMix2));                    // 23
    p.emplace_back(floatParam("shGain", "S/H Gain", d.shGain));                     // 24
    p.emplace_back(floatParam("lfoFreq", "LFO Freq", d.lfoFreq));                   // 25
    p.emplace_back(boolParam("shMix1Ramp", "S/H Mix1 Ramp/Sqr", d.shMix1Ramp));     // 26
    p.emplace_back(boolParam("shMix2Noise", "S/H Mix2 Noise/VCO2", d.shMix2Noise)); // 27
    p.emplace_back(boolParam("shTrigKbd", "S/H Trig KBD/LFO", d.shTrigKbd));        // 28
    p.emplace_back(floatParam("mix1", "Mix 1 Level", d.mix1));                      // 29
    p.emplace_back(floatParam("mix2", "Mix 2 Level", d.mix2));                      // 30
    p.emplace_back(floatParam("mix3", "Mix 3 Level", d.mix3));                      // 31
    p.emplace_back(floatParam("vcfMod1", "VCF Mod 1", d.vcfMod1));                  // 32
    p.emplace_back(floatParam("vcfMod2", "VCF Mod 2", d.vcfMod2));                  // 33
    p.emplace_back(floatParam("vcfMod3", "VCF Mod 3", d.vcfMod3));                  // 34
    p.emplace_back(floatParam("vcaEnvLvl", "VCA Env Level", d.vcaEnvLvl));          // 35
    p.emplace_back(floatParam("cutoff", "VCF Cutoff", d.cutoff));                   // 36
    p.emplace_back(floatParam("resonance", "VCF Resonance", d.resonance));          // 37
    p.emplace_back(floatParam("hpfCutoff", "HPF Cutoff", d.hpfCutoff));             // 38
    p.emplace_back(floatParam("vcaGain", "VCA Gain", d.vcaGain));                   // 39
    p.emplace_back(boolParam("mixNoise", "Mix Noise/RM", d.mixNoise));              // 40
    p.emplace_back(boolParam("mixVco1Ramp", "Mix VCO1 Ramp/Sqr", d.mixVco1Ramp));   // 41
    p.emplace_back(boolParam("mixVco2Ramp", "Mix VCO2 Ramp/Sqr", d.mixVco2Ramp));   // 42
    p.emplace_back(boolParam("vcfMod1Sh", "VCF Mod1 KBD/SH", d.vcfMod1Sh));         // 43
    p.emplace_back(boolParam("vcfMod2Sh", "VCF Mod2 SH/LFO", d.vcfMod2Sh));         // 44
    p.emplace_back(boolParam("vcfMod3Adsr", "VCF Mod3 ADSR/AR", d.vcfMod3Adsr));    // 45
    p.emplace_back(boolParam("vcaAr", "VCA ADSR/AR", d.vcaAr));                     // 46
    p.emplace_back(floatParam("attack", "ADSR Attack", d.attack));                  // 47
    p.emplace_back(floatParam("decay", "ADSR Decay", d.decay));                     // 48
    p.emplace_back(floatParam("sustain", "ADSR Sustain", d.sustain));               // 49
    p.emplace_back(floatParam("release", "ADSR Release", d.release));               // 50
    p.emplace_back(floatParam("arAttack", "AR Attack", d.arAttack));                // 51
    p.emplace_back(floatParam("arRelease", "AR Release", d.arRelease));             // 52
    p.emplace_back(boolParam("adsrRepeat", "ADSR Repeat", d.adsrRepeat));           // 53
    p.emplace_back(boolParam("multitrig", "Multitrig", d.multitrig));               // 54
    p.emplace_back(boolParam("arRepeat", "AR Repeat", d.arRepeat));                 // 55
    p.emplace_back(boolParam("noisePink", "Noise White/Pink", d.noisePink));        // 56
    p.emplace_back(boolParam("pitchFlat", "Pitch Flat", d.pitchFlat));              // 57
    p.emplace_back(boolParam("pitchTrill", "Pitch Trill", d.pitchTrill));           // 58
    p.emplace_back(boolParam("pitchSharp", "Pitch Sharp", d.pitchSharp));           // 59
    p.emplace_back(boolParam("vco2Dual", "VCO2 Dual", d.vco2Dual));                 // 60
    p.emplace_back(boolParam("altPanel", "Alt Panel (Filter Type)", true));
    return {p.begin(), p.end()};
}

OdysseyProcessor::OdysseyProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjLog("processor ctor: end");
}

void OdysseyProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    bjLog("prepareToPlay");
    allNotesOff(true);
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    voice_.setSampleRate(sampleRate_);
    const size_t n = (size_t) std::max(1, samplesPerBlock);
    gateBuf_.assign(n, 0.0f);
    trigBuf_.assign(n, 0.0f);
    pitchBuf_.assign(n, 0.5f);
    pitch2Buf_.assign(n, 0.5f);
    monoBuf_.assign(n, 0.0f);
}

OdysseyVoice::Params OdysseyProcessor::readParams() const
{
    OdysseyVoice::Params p;
    auto get = [this](const char* id) { return rawParam(id); };
    auto getB = [&get](const char* id) { return get(id) > 0.5f; };
    p.glide = get("glide");
    p.transpose = (int) get("transpose");
    p.vco1Fm1 = get("vco1Fm1");
    p.vco1Fm2 = get("vco1Fm2");
    p.vco1Pw = get("vco1Pw");
    p.vco1Pwm = get("vco1Pwm");
    p.vco1Coarse = get("vco1Coarse");
    p.vco1Fine = get("vco1Fine");
    p.vco1Mod1Sin = getB("vco1Mod1Sin");
    p.vco1Mod2Sh = getB("vco1Mod2Sh");
    p.vco1PwmSine = getB("vco1PwmSine");
    p.vco1Kbd = getB("vco1Kbd");
    p.vco2Fm1 = get("vco2Fm1");
    p.vco2Fm2 = get("vco2Fm2");
    p.vco2Pw = get("vco2Pw");
    p.vco2Pwm = get("vco2Pwm");
    p.vco2Coarse = get("vco2Coarse");
    p.vco2Fine = get("vco2Fine");
    p.vco2Mod1Sin = getB("vco2Mod1Sin");
    p.vco2Mod2Sh = getB("vco2Mod2Sh");
    p.vco2PwmSine = getB("vco2PwmSine");
    p.vco2Sync = getB("vco2Sync");
    p.shMix1 = get("shMix1");
    p.shMix2 = get("shMix2");
    p.shGain = get("shGain");
    p.lfoFreq = get("lfoFreq");
    p.shMix1Ramp = getB("shMix1Ramp");
    p.shMix2Noise = getB("shMix2Noise");
    p.shTrigKbd = getB("shTrigKbd");
    p.mix1 = get("mix1");
    p.mix2 = get("mix2");
    p.mix3 = get("mix3");
    p.vcfMod1 = get("vcfMod1");
    p.vcfMod2 = get("vcfMod2");
    p.vcfMod3 = get("vcfMod3");
    p.vcaEnvLvl = get("vcaEnvLvl");
    p.cutoff = get("cutoff");
    p.resonance = get("resonance");
    p.hpfCutoff = get("hpfCutoff");
    p.vcaGain = get("vcaGain");
    p.mixNoise = getB("mixNoise");
    p.mixVco1Ramp = getB("mixVco1Ramp");
    p.mixVco2Ramp = getB("mixVco2Ramp");
    p.vcfMod1Sh = getB("vcfMod1Sh");
    p.vcfMod2Sh = getB("vcfMod2Sh");
    p.vcfMod3Adsr = getB("vcfMod3Adsr");
    p.vcaAr = getB("vcaAr");
    p.attack = get("attack");
    p.decay = get("decay");
    p.sustain = get("sustain");
    p.release = get("release");
    p.arAttack = get("arAttack");
    p.arRelease = get("arRelease");
    p.adsrRepeat = getB("adsrRepeat");
    p.multitrig = getB("multitrig");
    p.arRepeat = getB("arRepeat");
    p.noisePink = getB("noisePink");
    p.pitchFlat = getB("pitchFlat");
    p.pitchTrill = getB("pitchTrill");
    p.pitchSharp = getB("pitchSharp");
    p.vco2Dual = getB("vco2Dual");
    p.filterType = getB("altPanel") ? 4 : 0;
    p.velocity = velocity_;
    return p;
}

// ------------------------------------------------------------- mono voice

int OdysseyProcessor::dualNote() const
{
    // A_VCO_DUAL: VCO2 takes the other held extreme (lowest when
    // the sounding note is the highest and vice versa).
    if (rawParam("vco2Dual") < 0.5f || held_.size() < 2)
    {
        return currentNote_;
    }
    int lo = 127, hi = 0;
    for (auto& h : held_)
    {
        if (!h.released)
        {
            lo = std::min(lo, h.input);
            hi = std::max(hi, h.input);
        }
    }
    if (lo > hi)
    {
        return currentNote_;
    }
    return currentNote_ >= hi ? lo : hi;
}

void OdysseyProcessor::startNote(int note, float velocity, bool retrigger)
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
    // odysseyController case 0), constant log-frequency rate. No
    // glide-auto switch on the Odyssey: glide from the last pitch.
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

void OdysseyProcessor::inputNoteOn(int note, float velocity)
{
    note = juce::jlimit(0, 127, note);
    held_.erase(std::remove_if(held_.begin(), held_.end(), [note](const HeldNote& h) { return h.input == note; }),
                held_.end());
    const bool wasGated = gate_ && !held_.empty();
    held_.push_back({note, velocity, false});
    // Legato: retrigger only with multitrig (device 54) on.
    const bool retrigger = !wasGated || rawParam("multitrig") > 0.5f;
    startNote(note, velocity, retrigger);
}

void OdysseyProcessor::inputNoteOff(int note)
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

void OdysseyProcessor::releaseHeldNotes()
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

void OdysseyProcessor::allNotesOff(bool soundOff)
{
    held_.clear();
    gate_ = false;
    if (soundOff)
    {
        active_ = false;
    }
}

void OdysseyProcessor::renderSegment(juce::AudioBuffer<float>& buffer, int start, int num)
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
        pitch2Buf_.assign((size_t) num, 0.5f);
        monoBuf_.assign((size_t) num, 0.0f);
    }
    std::fill(monoBuf_.begin(), monoBuf_.begin() + num, 0.0f);

    if (active_ && currentNote_ >= 0)
    {
        auto params = readParams();
        voice_.update(params);
        // PPC gtune: flat -1 st / sharp +1 st (odysseyController
        // cases 57/59, gtune = 1 + (note_diff - 1) * (v * 2 - 1)
        // with v = -1/+1). Flat wins if both are on (Bristol:
        // last dispatch wins; params cannot express order).
        const float ppcSemis = params.pitchFlat ? -1.0f : params.pitchSharp ? 1.0f : 0.0f;
        const float bendSemis = pitchWheel_.load() * 2.0f;
        const float targetPitch = 0.5f + ((float) currentNote_ + bendSemis + ppcSemis - 69.0f) / 120.0f;
        const float dualPitch = 0.5f + ((float) dualNote() + bendSemis + ppcSemis - 69.0f) / 120.0f;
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
            // Dual VCO2 pitch is not glided in Bristol (dFreq is
            // set directly in odysseyPreops).
            pitch2Buf_[(size_t) i] = rawParam("vco2Dual") > 0.5f ? dualPitch : currentPitch_;
        }
        std::fill(trigBuf_.begin(), trigBuf_.begin() + num, 0.0f);
        if (triggerPending_)
        {
            trigBuf_[0] = 1.0f;
            triggerPending_ = false;
        }
        voice_.render(gateBuf_.data(), trigBuf_.data(), pitchBuf_.data(), pitch2Buf_.data(), num, monoBuf_.data());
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

void OdysseyProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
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

void OdysseyProcessor::handleBrightonMsg(int controller, int oper, int value)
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

    // Panel dispatch table from brightonOdyssey.c odysseyInit().
    // odysseyInit also sends operator constants at startup (filter
    // mod amount/type, ringmod gains, grooming envelope, AR fixed
    // params) — constants in the voice, ignored here except filter
    // type, which the panel switch also sends.
    switch (controller)
    {
        case 0: // VCO1
            if (oper == 0)
            {
                setFloat("vco1Pw", v);
            }
            else if (oper == 1)
            {
                setBool("vco1Kbd", value == 2);
            }
            else if (oper == 2)
            {
                setFloat("vco1Coarse", v);
            }
            else if (oper == 10)
            {
                setFloat("vco1Fine", v);
            }
            break;
        case 1: // VCO2
            if (oper == 0)
            {
                setFloat("vco2Pw", v);
            }
            else if (oper == 2)
            {
                setFloat("vco2Coarse", v);
            }
            else if (oper == 7)
            {
                setBool("vco2Sync", value > 0);
            }
            else if (oper == 10)
            {
                setFloat("vco2Fine", v);
            }
            break;
        case 2: // LFO
            if (oper == 0)
            {
                setFloat("lfoFreq", v);
            }
            break;
        case 3: // Filter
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
                // odysseyFiltOpt: the VCF Mod 1 slider sends (3,3) or
                // (126,23) by memory 43 (which a memory load sets before
                // the slider's own state follows); either carries the
                // slider. After a toggle message both are the toggle's.
                if (filtToggleSkip_ > 0)
                {
                    --filtToggleSkip_;
                }
                else
                {
                    setFloat("vcfMod1", v);
                }
            }
            else if (oper == 4)
            {
                setBool("altPanel", value == 4);
            }
            break;
        case 4: // ADSR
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
        case 7: // AR envelope (decay/sustain derived, see voice)
            if (oper == 0)
            {
                setFloat("arAttack", v);
            }
            else if (oper == 3)
            {
                setFloat("arRelease", v);
            }
            break;
        case 9: // HPF
            if (oper == 0)
            {
                setFloat("hpfCutoff", v);
            }
            break;
        case 126: // odysseyController panel parameters
            switch (oper)
            {
                case 0:
                    setFloat("glide", v);
                    break;
                case 2:
                    setFloat("vco1Fm1", v);
                    break;
                case 3:
                    setFloat("vco1Fm2", v);
                    break;
                case 4:
                    setFloat("vco1Pwm", v);
                    break;
                case 5:
                    setBool("vco1Mod1Sin", value > 0);
                    break;
                case 6:
                    setBool("vco1Mod2Sh", value > 0);
                    break;
                case 7:
                    setBool("vco1PwmSine", value > 0);
                    break;
                case 8:
                    setFloat("vco2Fm1", v);
                    break;
                case 9:
                    setFloat("vco2Fm2", v);
                    break;
                case 10:
                    setFloat("vco2Pwm", v);
                    break;
                case 11:
                    setBool("vco2Mod1Sin", value > 0);
                    break;
                case 12:
                    setBool("vco2Mod2Sh", value > 0);
                    break;
                case 13:
                    setBool("vco2PwmSine", value > 0);
                    break;
                case 14:
                    setFloat("shMix1", v);
                    break;
                case 15:
                    setFloat("shMix2", v);
                    break;
                case 16:
                    setFloat("shGain", v);
                    break;
                case 17:
                    setBool("shMix1Ramp", value > 0);
                    break;
                case 18:
                    setBool("shMix2Noise", value > 0);
                    break;
                case 19:
                    setBool("shTrigKbd", value > 0);
                    break;
                case 20:
                    setFloat("mix1", v);
                    break;
                case 21:
                    setFloat("mix2", v);
                    break;
                case 22:
                    setFloat("mix3", v);
                    break;
                case 23:
                    // VCF Mod 1 slider (other route, see (3,3) above)
                    if (filtToggleSkip_ > 0)
                    {
                        --filtToggleSkip_;
                    }
                    else
                    {
                        setFloat("vcfMod1", v);
                    }
                    break;
                case 24:
                    setFloat("vcfMod2", v);
                    break;
                case 25:
                    setFloat("vcfMod3", v);
                    break;
                case 26:
                    setFloat("vcaEnvLvl", v);
                    break;
                case 27:
                    setFloat("vcaGain", v);
                    break;
                case 28:
                    setBool("mixNoise", value > 0);
                    break;
                case 29:
                    setBool("mixVco1Ramp", value > 0);
                    break;
                case 30:
                    setBool("mixVco2Ramp", value > 0);
                    break;
                case 31: // panel 1=KBD
                    setBool("vcfMod1Sh", value == 0);
                    filtToggleSkip_ = 2;
                    break;
                case 32:
                    setBool("vcfMod2Sh", value > 0);
                    break;
                case 33:
                    setBool("vcfMod3Adsr", value > 0);
                    break;
                case 34:
                    setBool("vcaAr", value > 0);
                    break;
                case 49:
                    setBool("multitrig", value == 0);
                    break;
                case 53:
                    setBool("adsrRepeat", value == 0);
                    break;
                case 55:
                    setBool("arRepeat", value != 0);
                    break;
                case 57:
                    setBool("pitchFlat", value > 0);
                    break;
                case 58:
                    setBool("pitchTrill", value > 0);
                    break;
                case 59:
                    setBool("pitchSharp", value > 0);
                    break;
                case 60:
                    setBool("vco2Dual", value == 0);
                    break;
                default:
                    break;
            }
            break;
        default:
            break;
    }
}

juce::AudioProcessorEditor* OdysseyProcessor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<OdysseyEditor>(*this); }, true, &uiKeys, &presets,
        brisbaneSchematic); // P4.7: Classic | Simple | Schematic
#endif
}

void OdysseyProcessor::getStateInformation(juce::MemoryBlock& dest)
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

void OdysseyProcessor::setStateInformation(const void* data, int size)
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
    return new OdysseyProcessor();
}
