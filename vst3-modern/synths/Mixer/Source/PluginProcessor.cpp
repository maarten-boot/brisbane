/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "BjEditorHost.h" // P4.7 (S-V19): Classic | Simple views
#include "BjLog.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
juce::AudioParameterFloat* floatParam(const char* id, const char* name, float lo, float hi, float def)
{
    return new juce::AudioParameterFloat(juce::ParameterID{id, 1}, name, juce::NormalisableRange<float>(lo, hi), def);
}

const char* const kChanKnobs[17] = {
    "Gain", "Pre Send", "Dyn Sens",  "Dyn Attack", "Dyn Decay", "Dyn Sustain", "Dyn Release", "Treble", "Treble Freq",
    "Mid",  "Bass",     "Bass Freq", "Post Send",  "FX Amount", "FX Speed",    "FX Depth",    "Pan",
};
const char* const kFxNames[7] = {
    "Reverb", "Echo", "Chorus", "Flanger", "Tremolo", "Vibrato", "Delay",
};
const char* const kBusKnobs[6] = {
    "Input Gain", "FX Speed", "FX Depth", "FX Mix", "Pan", "Gain",
};

juce::String paramName(int i, bool& isButton)
{
    isButton = false;
    if (i == 0)
    {
        return "Master Gain";
    }
    if (i < 253)
    {
        int dev = i - 1;
        if (dev >= 240)
        {
            int v = (dev - 240) / 3, d = (dev - 240) % 3;
            return "Stereo Bus " + juce::String(v + 1) + " " + (d == 0 ? "Pan" : d == 1 ? "Left" : "Right");
        }
        int bus = dev / 30, d = dev % 30;
        juce::String pre = bus < 4 ? "Pre " + juce::String(bus + 1) : "Post " + juce::String(bus - 3);
        if (d < 6)
        {
            return pre + " Bus " + kBusKnobs[d];
        }
        isButton = true;
        if (d < 14)
        {
            return pre + " Bus FX " + (d == 6 ? juce::String("Off") : juce::String(kFxNames[d - 7]));
        }
        return pre + " Bus Output " + juce::String(d - 13);
    }
    int chan = (i - 253) / 80, d = (i - 253) % 80;
    juce::String pre = "Ch " + juce::String(chan + 1) + " ";
    if (d < 16)
    {
        isButton = true;
        return pre + "Input " + juce::String(d + 1);
    }
    if (d < 20)
    {
        isButton = true;
        return pre + "Pre Send " + juce::String(d - 15);
    }
    if (d < 23)
    {
        isButton = true;
        const char* n[3] = {"Compressor", "Gate", "Limiter"};
        return pre + "Dynamics " + n[d - 20];
    }
    if (d < 27)
    {
        isButton = true;
        const char* n[4] = {"Off", "Lowpass", "Highpass", "Bandpass"};
        return pre + "Filter " + n[d - 23];
    }
    if (d < 31)
    {
        isButton = true;
        return pre + "Post Send " + juce::String(d - 26);
    }
    if (d < 38)
    {
        isButton = true;
        return pre + "FX " + kFxNames[d - 31];
    }
    if (d < 55)
    {
        return pre + kChanKnobs[d - 38];
    }
    if (d == 55)
    {
        isButton = true;
        return pre + "Mute";
    }
    if (d == 56)
    {
        isButton = true;
        return pre + "Solo";
    }
    if (d == 57)
    {
        isButton = true;
        return pre + "Boost";
    }
    if (d < 74)
    {
        isButton = true;
        return pre + "Output " + juce::String(d - 57);
    }
    if (d < 78)
    {
        isButton = true;
        return pre + "Stereo Bus " + juce::String(d - 73);
    }
    if (d == 78)
    {
        return pre + "Volume";
    }
    return pre + "Display";
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout MixerProcessor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    for (int i = 0; i < MixerVoice::kDevices; ++i)
    {
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", i);
        bool isButton = false;
        auto name = paramName(i, isButton);
        // Buttons are Brighton to=1.01 devices; knobs to=1.
        p.emplace_back(floatParam(id, name.toRawUTF8(), 0.0f, isButton ? 1.01f : 1.0f, MixerVoice::defaultDevice(i)));
    }
    return {p.begin(), p.end()};
}

MixerProcessor::MixerProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMETERS", createLayout())
{
    bjLog("processor ctor: end");
}

bool MixerProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
    {
        return false;
    }
    const auto in = layouts.getMainInputChannelSet();
    return in.isDisabled() || in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void MixerProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    bjLog("prepareToPlay");
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    voice_.setSampleRate(sampleRate_);
    const size_t n = (size_t) std::max(1, samplesPerBlock);
    bufL_.assign(n, 0.0f);
    bufR_.assign(n, 0.0f);
}

MixerVoice::Params MixerProcessor::readParams() const
{
    MixerVoice::Params p;
    for (int i = 0; i < MixerVoice::kDevices; ++i)
    {
        p.d[(size_t) i] = dev(i);
    }
    return p;
}

void MixerProcessor::setDev(int i, float v)
{
    if (i < 0 || i >= MixerVoice::kDevices)
    {
        return;
    }
    char id[8];
    std::snprintf(id, sizeof(id), "d%d", i);
    if (auto* par = apvts.getParameter(id))
    {
        par->setValueNotifyingHost(par->convertTo0to1(v));
    }
}

void MixerProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int num = buffer.getNumSamples();
    if (panic_.exchange(false))
    {
        voice_.reset();
    }
    for (const auto meta : midi)
    {
        if (meta.getMessage().isAllSoundOff()) // CC120
        {
            voice_.reset();
        }
    }

    if ((int) bufL_.size() < num)
    {
        bufL_.assign((size_t) num, 0.0f);
        bufR_.assign((size_t) num, 0.0f);
    }
    const int inCh = getTotalNumInputChannels();
    for (int i = 0; i < num; ++i)
    {
        bufL_[(size_t) i] = inCh > 0 ? buffer.getSample(0, i) : 0.0f;
        bufR_[(size_t) i] = inCh > 1 ? buffer.getSample(1, i) : bufL_[(size_t) i];
    }
    voice_.update(readParams());
    voice_.process(bufL_.data(), bufR_.data(), num);
    peak_.store(voice_.peakLevel());
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        float* out = buffer.getWritePointer(ch);
        if (ch == 0 && buffer.getNumChannels() == 1)
        {
            for (int i = 0; i < num; ++i)
            {
                out[i] = 0.5f * (bufL_[(size_t) i] + bufR_[(size_t) i]);
            }
        }
        else if (ch == 0)
        {
            std::copy(bufL_.begin(), bufL_.begin() + num, out);
        }
        else if (ch == 1)
        {
            std::copy(bufR_.begin(), bufR_.begin() + num, out);
        }
        else
        {
            std::fill(out, out + num, 0.0f);
        }
    }
}

void MixerProcessor::handleBrightonMsg(int controller, int oper, int value)
{
    if (syncingToGui)
    {
        return;
    }
    if (controller == 0x1003) // master gain (shim functionOp wrapper)
    {
        setDev(0, (float) value / 16383.0f);
        return;
    }
    if (controller >= 0 && controller < 16) // channel strip
    {
        if (oper < 0 || oper >= 79)
        {
            return;
        }
        bool knob = (oper >= 38 && oper <= 54) || oper == 78;
        setDev(MixerVoice::chanIndex(controller, oper), knob ? (float) value / 16383.0f : (value >= 1 ? 1.01f : 0.0f));
        return;
    }
    if (controller >= 64 && controller < 72) // FX bus
    {
        if (oper < 0 || oper >= 30)
        {
            return;
        }
        bool knob = oper < 6;
        setDev(MixerVoice::busIndex(controller - 64, oper),
               knob ? (float) value / 16383.0f : (value >= 1 ? 1.01f : 0.0f));
        return;
    }
    if (controller == 80) // stereo busses, oper 0..11, all knobs
    {
        if (oper < 0 || oper >= 12)
        {
            return;
        }
        setDev(1 + 240 + oper, (float) value / 16383.0f);
        return;
    }
}

juce::AudioProcessorEditor* MixerProcessor::createEditor()
{
#if BJ_NO_GUI
    bjLog("createEditor: NoGUI variant, returning nullptr");
    return nullptr;
#else
    bjLog("createEditor: creating Brighton editor");
    return new bj::EditorHost(
        *this, apvts, [this] { return std::make_unique<MixerEditor>(*this); },
        false); // P4.7: Classic only (1533 parameters; Simple view skipped, user 2026-12-20)
#endif
}

void MixerProcessor::getStateInformation(juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    int size = bjMixerMemExportSize();
    std::vector<unsigned char> blob((size_t) std::max(0, size));
    if (size > 0)
    {
        bjMixerMemExport(blob.data());
    }
    juce::MemoryBlock memBlock(blob.data(), blob.size());
    state.setProperty("mixerMemories", memBlock.toBase64Encoding(), nullptr);
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, dest);
}

void MixerProcessor::setStateInformation(const void* data, int size)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, size));
    if (xml != nullptr && xml->hasTagName(apvts.state.getType()))
    {
        auto state = juce::ValueTree::fromXml(*xml);
        apvts.replaceState(state);
        auto encoded = state.getProperty("mixerMemories").toString();
        if (encoded.isNotEmpty())
        {
            juce::MemoryBlock memBlock;
            if (memBlock.fromBase64Encoding(encoded))
            {
                bjMixerMemImport((const unsigned char*) memBlock.getData(), (int) memBlock.getSize());
            }
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MixerProcessor();
}
