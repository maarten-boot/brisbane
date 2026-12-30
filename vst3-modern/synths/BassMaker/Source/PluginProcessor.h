/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "BjPresets.h"
#include "BjRadio.h"
#include "BjSchematic.h"
bj::schematic::Diagram brisbaneSchematic(); // PluginEditor.cpp (P4.7 S-V20)
#include "BjUiKeys.h"
#include "../voice/voices/bassmaker_voice.h"
#include "BrightonBridge.h"
#include <array>
#include <atomic>
#include <mutex>
#include <vector>

// Bristol - BassMaker (Brighton GUI) JUCE VST3.
// Bristol 0.60.11 BassMaker is a 4-page x 16-step GUI
// sequencer (brightonBassMaker.c, 820x410) with an empty
// engine stub. Finished here: audio-thread sequencer with
// Bristol's own laws (tick = 10 + speed^2*990 ms, duty
// fraction, direction up/down/up-down/random, active
// pages, trigger modes 0 on/off 1 tie 2 off-only
// 3 sustain-through, note = knob + (transpose-12) +
// octave switch*12, velocity, CONT knob by ctype), an
// internal mono bass voice from Bristol operators
// (bassmaker_voice.h) so it sounds on startup (factory
// slot 0 pattern, sequencer running), and MIDI out of the
// sequence (its original purpose). 532 APVTS params =
// ACTIVE_DEVS panel devices, defaults = bassmaker0.mem.
// MIDI in: note = root transpose offset (and audition
// voice while stopped), pitch bend +/-2, mod wheel,
// sustain, CC120/123. See README.txt.
std::vector<bj::PresetMapEntry> brisbanePresetMap(); // PluginEditor.cpp (P4.7)

class BassMakerProcessor : public juce::AudioProcessor, public bj::SwitchParams
{
public:
    BassMakerProcessor();
    ~BassMakerProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    juce::AudioProcessorEditor* createEditor() override;
    // Simple view On/Off (S-V21): parameters on two-state panel buttons
    juce::StringArray switchParams() const override
    {
        return bj::switchParamsFrom(brisbanePresetMap(), bjDeviceIsSwitch);
    }
#if BJ_NO_GUI
    bool hasEditor() const override { return false; }
#else
    bool hasEditor() const override { return true; }
#endif

    const juce::String getName() const override { return "Bristol - BassMaker"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 1.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; } // S-V8: validator needs a program name
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& dest) override;
    void setStateInformation(const void* data, int size) override;

    juce::AudioProcessorValueTreeState apvts;
    bj::UiKeys uiKeys; // P4.7 on-screen keyboard (Simple view)
    bj::Presets presets{apvts,
                        {bjMemoryEnsureSeeded, bjMemoryExport, bjMemoryLoadViaPanel, BJ_MEMORY_SLOTS, BJ_MEMORY_ACTIVE,
                         brisbanePresetMap},
                        bjMemoryImport,
                        bjMemoryLastLoad}; // P4.7 presets, G45 Save as

    void handleBrightonMsg(int controller, int oper, int value);
    bool syncingToGui = false;
    int currentPage() const { return curPage_.load(); }
    int currentStep() const { return curStep_.load(); }
    bool sequencerRunning() const { return running_.load(); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    float dev(int i) const
    {
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", i);
        return apvts.getRawParameterValue(id)->load();
    }

    struct Step
    {
        int page;
        int step;
    };
    std::vector<Step> buildSequence() const;
    void triggerStep(const Step& s, juce::MidiBuffer& midiOut, int at);
    void gateOff(juce::MidiBuffer& midiOut, int at, bool soundOff);
    void renderSegment(juce::AudioBuffer<float>& buffer, int start, int num);

    BassMakerVoice voice_;
    double sampleRate_ = 44100.0;

    std::atomic<bool> running_{true}; // startup sounding
    std::vector<Step> sequence_;
    size_t seqPos_ = 0;
    double samplesToNextStep_ = 0.0;
    double samplesToGateOff_ = -1.0;
    bool gate_ = false;
    bool triggerPending_ = false;
    int soundingNote_ = -1;
    int secondNote_ = -1;
    float velocity_ = 0.9f;
    float cont_ = 0.5f;
    float contCutoff_ = 0.0f;
    float tuneSemis_ = 0.0f;
    float glideSeconds_ = 0.0f;
    float currentPitch_ = 0.5f;
    int rootOffset_ = 0;
    int auditionNote_ = -1;
    bool sustainPedal_ = false;
    uint32_t rng_ = 0x2545F491u;

    std::atomic<float> pitchWheel_{0.0f};
    std::atomic<float> modWheel_{0.0f};
    std::atomic<int> curPage_{-1};
    std::atomic<int> curStep_{-1};
    std::atomic<int> guiAction_{0}; // 1 start-toggle 2 stop

    struct GuiNote
    {
        int note;
        int velocity;
        bool on;
        int channel;
    };
    std::mutex guiMutex_;
    std::vector<GuiNote> guiNotes_;

    std::vector<float> gateBuf_, trigBuf_, pitchBuf_, outBuf_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BassMakerProcessor)
};
