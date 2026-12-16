/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "../voice/voices/mixer_voice.h"
#include "BrightonBridge.h"
#include <atomic>
#include <vector>

// Bristol - Mixer (Brighton GUI) JUCE VST3 audio effect.
// GUI: real Brighton code (brightonMixer.c + brightonMixerMenu.c,
// 965x720, 16 channel strips + 8 FX busses + 4 stereo busses +
// function panel) compiled verbatim inside JUCE; only the
// platform layer (X11 -> JUCE framebuffer/mouse) and the memory
// filesystem are new. DSP: MixerVoice, the finished mixing
// engine (Bristol's bristolmixer.c is an empty stub).
// 1533 APVTS params = master gain + bus panel devices +
// channel devices (see mixer_voice.h device order), defaults =
// finished startup preset (strip 1 left / strip 2 right unity).
// Stereo in/out effect; MIDI in only for CC120 panic.
class MixerProcessor : public juce::AudioProcessor
{
public:
    MixerProcessor();
    ~MixerProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
#if BJ_NO_GUI
    bool hasEditor() const override { return false; }
#else
    bool hasEditor() const override { return true; }
#endif

    const juce::String getName() const override
    {
        return "Bristol - Mixer";
    }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; } // S-V8: validator needs a program name
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& dest) override;
    void setStateInformation(const void* data, int size) override;

    juce::AudioProcessorValueTreeState apvts;

    void handleBrightonMsg(int controller, int oper, int value);
    bool syncingToGui = false;
    void requestPanic() { panic_.store(true); }
    float peakLevel() const { return peak_.load(); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    MixerVoice::Params readParams() const;
    float dev(int i) const
    {
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", i);
        return apvts.getRawParameterValue(id)->load();
    }
    void setDev(int i, float v);

    MixerVoice voice_;
    double sampleRate_ = 44100.0;
    std::atomic<bool> panic_{false};
    std::atomic<float> peak_{0.0f};
    std::vector<float> bufL_, bufR_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MixerProcessor)
};
