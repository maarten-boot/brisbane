/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "BjPresets.h"
#include "BjRadio.h"
#include "BjSchematic.h"
bj::schematic::Diagram brisbaneSchematic(); // PluginEditor.cpp (P4.7 S-V20)
#include "BjUiKeys.h"
#include "../voice/voices/vox_voice.h"
#include "BrightonBridge.h"
#include <atomic>
#include <mutex>
#include <vector>

// Bristol - Vox Continental 300 (Brighton VoxM2 GUI, 520x310)
// JUCE VST3. Dual manual as in Bristol: MIDI channel 1 =
// lower manual (notes below 36 = bass oscillator), channel
// 2 = upper manual with percussives; other channels ignored
// for notes (program change recalls memory on any channel).
// Panel keyboards: lower transpose 36, upper transpose 48
// (voxkeyCallback), pedalboard notes 24..35 on lower.
// Params d0..d36 = panel devices in memory order except
// d22 (panel switch, GUI only, no parameter; kept in memory
// slots). Defaults = voxM20.mem (startup slot 0, sounds).
// Memory: 6 panel preset buttons + save (double-click),
// factory slots 0..5, host program change recalls, slots
// persist in host state. Pitch wheel +-2 st per manual.
std::vector<bj::PresetMapEntry> brisbanePresetMap(); // PluginEditor.cpp (P4.7)

class VoxM2Processor : public juce::AudioProcessor, public bj::SwitchParams
{
public:
    VoxM2Processor();
    ~VoxM2Processor() override = default;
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
    const juce::String getName() const override { return "Bristol - Vox Continental 300"; }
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
    bj::UiKeys uiKeys{{{"Upper", [] { return 2; }},
                       {"Lower", [] { return 1; }}}}; // P4.7 on-screen keyboards (ch 1 lower, ch 2 upper)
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
    VoxM2Voice::Params readParams();
    float dev(int i) const
    {
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", i);
        auto* v = apvts.getRawParameterValue(id);
        return v != nullptr ? v->load() : 0.0f;
    }
    void setDevRaw(int device, float raw);
    void inputNoteOn(int manual, int note, float velocity);
    void inputNoteOff(int manual, int note);
    void allNotesOff(int manual, bool soundOff);
    void programChange(int program);
    void renderSegment(juce::AudioBuffer<float>& buffer, int start, int num);

    VoxM2Voice voice_;
    double sampleRate_ = 44100.0;
    std::atomic<float> pitchWheel_[2] = {{0.0f}, {0.0f}};
    // Stateful perc env registers (brightonVoxM2.c dispatch
    // order): startup memFix ends decay=slot0 volume,
    // gain=loud d30. last* = slot0 panel values.
    float percDecay_ = 0.6629847288131714f;
    float percGain_ = 0.7743608355522156f;
    float lastPercL_ = 1.0f, lastPercS_ = 0.0f;
    float lastVolume_ = 0.6629847288131714f;
    std::atomic<bool> panic_{false};
    bool sustainPedal_[2] = {false, false};
    struct HeldNote
    {
        int manual;
        int input;
        float velocity;
        bool released = false;
    };
    std::vector<HeldNote> held_;
    struct GuiNote
    {
        int manual;
        int note;
        bool on;
    };
    std::mutex guiMutex_;
    std::vector<GuiNote> guiNotes_;
    std::vector<float> outLBuf_, outRBuf_;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VoxM2Processor)
};
