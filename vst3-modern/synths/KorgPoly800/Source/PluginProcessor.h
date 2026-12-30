/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "BjPresets.h"
#include "BjRadio.h"
#include "BjSchematic.h"
bj::schematic::Diagram brisbaneSchematic(); // PluginEditor.cpp (P4.7 S-V20)
#include "BjUiKeys.h"
#include "../voice/voices/poly800_voice.h"
#include "BrightonBridge.h"
#include "BristolChorus.h"
#include <atomic>
#include <mutex>
#include <vector>

// Bristol - Korg Poly-800 (Brighton GUI) JUCE VST3.
// Voice core: poly800::Engine (8 voices, 4 in Double mode;
// bristolpoly800.c port) + global dimensionD chorus (effect[0]).
// GUI: real Brighton code (brightonPoly800.c membrane + Mods +
// keyboard panels). 64 APVTS params = parameters 11..88
// (defaults poly80011.mem) + Mods volume/tune/bend slider.
// Poly/Chord/Hold buttons, MIDI channel/omni (DE86/88) and
// program-change memory load (DE87) follow the panel source.
std::vector<bj::PresetMapEntry> brisbanePresetMap(); // PluginEditor.cpp (P4.7)

class Poly800Processor : public juce::AudioProcessor, public bj::SwitchParams
{
public:
    Poly800Processor();
    ~Poly800Processor() override = default;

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

    const juce::String getName() const override { return "Bristol - Korg Poly-800"; }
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
    poly800::Params readParams() const;
    float rawParam(const char* id) const { return apvts.getRawParameterValue(id)->load(); }
    void setParamByIndex(int index, float v01);
    void loadMemorySlot(int slot);

    void inputNoteOn(int note, float velocity);
    void inputNoteOff(int note);
    void releaseHeldNotes();
    void allNotesOff(bool soundOff);
    void renderSegment(juce::AudioBuffer<float>& buffer, int start, int num);

    poly800::Engine engine_;
    BristolChorus chorus_;
    double sampleRate_ = 44100.0;

    std::atomic<float> pitchWheel_{0.0f}; // -1..1
    std::atomic<float> modWheel_{0.5f};   // CC1, Bristol centre default
    std::atomic<bool> panic_{false};
    std::atomic<bool> holdMode_{false};
    std::atomic<bool> chordEnable_{false};
    std::atomic<bool> chordLearn_{false};
    bool sustainPedal_ = false;
    bool prevHold_ = false;

    std::mutex chordMutex_;
    std::vector<int> chordIntervals_; // semitones from first learned note
    int chordBase_ = -1;

    struct HeldNote
    {
        int input;
        std::vector<int> expanded;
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

    std::vector<float> monoBuf_, outLBuf_, outRBuf_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Poly800Processor)
};
