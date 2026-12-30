/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "BjPresets.h"
#include "BjRadio.h"
#include "BjSchematic.h"
bj::schematic::Diagram brisbaneSchematic(); // PluginEditor.cpp (P4.7 S-V20)
#include "BjUiKeys.h"
#include "../voice/voices/roadrunner_voice.h"
#include "BrightonBridge.h"
#include <atomic>
#include <mutex>
#include <vector>

// Bristol - Crumar Roadrunner (Brighton RoadRunner GUI)
// JUCE VST3. Voice: RoadrunnerVoice (bristolroadrunner.c port:
// 64-voice polyphonic electric piano, 3 ARP DCOs Mid x1 /
// Treble x2 / Bass x0.5 with waveform-pair switches, piano
// ADSR with sustain 0, LFO PWM/vibrato/tremelo single or
// multi, reverb -> Dimension stereo chorus). GUI: real
// Brighton (brightonRoadRunner.c, 660x138, Options/Keyboard/
// Memory/Front Panel Mods panels, transpose 36). Params:
// panel devices 0..27 in memory order (defaults
// roadrunner0.mem). Memory: Memory Panel buttons load slots
// 0..5, double-click orange saves; host MIDI program change
// sets the location and recalls the slot (empty slot = FRE,
// nothing changes); slots persist in host state.
std::vector<bj::PresetMapEntry> brisbanePresetMap(); // PluginEditor.cpp (P4.7)

class RoadrunnerProcessor : public juce::AudioProcessor, public bj::SwitchParams
{
public:
    RoadrunnerProcessor();
    ~RoadrunnerProcessor() override = default;
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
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
    const juce::String getName() const override { return "Bristol - Crumar Roadrunner"; }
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
    bj::UiKeys uiKeys; // P4.7 on-screen keyboard (Simple view)
    bj::Presets presets{apvts,
                        {bjMemoryEnsureSeeded, bjMemoryExport, bjMemoryLoadViaPanel, BJ_MEMORY_SLOTS, BJ_MEMORY_ACTIVE,
                         brisbanePresetMap, bjMemoryDeviceOf},
                        bjMemoryImport,
                        bjMemoryLastLoad}; // P4.7 presets, G45 Save as
    void handleBrightonMsg(int controller, int oper, int value);
    bool syncingToGui = false;
    void requestPanic() { panic_.store(true); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    RoadrunnerVoice::Params readParams() const;
    float rawParam(const char* id) const { return apvts.getRawParameterValue(id)->load(); }
    float dev(int i) const
    {
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", i);
        return rawParam(id);
    }
    void setDevRaw(int device, float raw);
    void inputNoteOn(int note, float velocity);
    void inputNoteOff(int note);
    void allNotesOff(bool soundOff);
    void programChange(int program);
    void renderSegment(juce::AudioBuffer<float>& buffer, int start, int num);

    RoadrunnerVoice voice_;
    double sampleRate_ = 44100.0;
    std::atomic<float> pitchWheel_{0.0f};
    std::atomic<bool> panic_{false};
    bool sustainPedal_ = false;
    struct HeldNote
    {
        int input;
        float velocity;
        bool released = false;
    };
    std::vector<HeldNote> held_;
    struct GuiNote
    {
        int note;
        bool on;
    };
    std::mutex guiMutex_;
    std::vector<GuiNote> guiNotes_;
    std::vector<float> outLBuf_, outRBuf_;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RoadrunnerProcessor)
};
