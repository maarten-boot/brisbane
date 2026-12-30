/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "BjPresets.h"
#include "BjRadio.h"
#include "BjSchematic.h"
bj::schematic::Diagram brisbaneSchematic(); // PluginEditor.cpp (P4.7 S-V20)
#include "BjUiKeys.h"
#include "../voice/voices/monopoly_voice.h"
#include "BrightonBridge.h"
#include <atomic>
#include <mutex>
#include <vector>

// Bristol - Korg Mono/Poly (Brighton GUI) JUCE VST3.
// Bundle/product name uses Mono-Poly (slash would nest the
// .vst3 path; see CMakeLists.txt / README.txt).
// Voice core: MonoPolyVoice, one Bristol voice with 4-oscillator
// key assignment (Mono unison / Poly / Share), chord Hold with
// oscillator arpeggiator, single filter + 2 envelopes
// (bristolpoly.c). GUI: real Brighton code (brightonPoly.c).
// 56 APVTS params = panel devices 0..55, defaults monopoly11.mem.
std::vector<bj::PresetMapEntry> brisbanePresetMap(); // PluginEditor.cpp (P4.7)

class MonoPolyProcessor : public juce::AudioProcessor, public bj::SwitchParams
{
public:
    MonoPolyProcessor();
    ~MonoPolyProcessor() override = default;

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

    const juce::String getName() const override { return "Bristol - Korg Mono-Poly"; }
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
    MonoPolyVoice::Params readParams() const;
    float rawParam(const char* id) const { return apvts.getRawParameterValue(id)->load(); }

    void inputNoteOn(int note, float velocity);
    void inputNoteOff(int note);
    void releaseHeldNotes();
    void allNotesOff(bool soundOff);
    void renderSegment(juce::AudioBuffer<float>& buffer, int start, int num);

    MonoPolyVoice voice_;
    double sampleRate_ = 44100.0;

    std::atomic<float> pitchWheel_{0.0f}; // -1..1 (bend dest/depth)
    std::atomic<float> modWheel_{0.0f};   // 0..1 (CC1 / panel wheel)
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

    std::vector<float> monoBuf_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MonoPolyProcessor)
};
