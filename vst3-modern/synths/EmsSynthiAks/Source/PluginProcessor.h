/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "BjPresets.h"
#include "BjRadio.h"
#include "BjSchematic.h"
bj::schematic::Diagram brisbaneSchematic(); // PluginEditor.cpp (P4.7 S-V20)
#include "BjUiKeys.h"
#include "../voice/voices/aks_voice.h"
#include "BrightonBridge.h"
#include <array>
#include <atomic>
#include <mutex>
#include <vector>

// Bristol - EMS Synthi AKS (Brighton GUI) JUCE VST3.
// Voice core: AksVoice (Bristol AKS port + completion, see
// voice/voices/aks_voice.h). GUI: real Brighton code
// (brightonSAks.c, 700x500, no keyboard panel; trigger button
// is momentary). Monophonic drone (sAksApp emulate.voices = 1):
// oscillators and the trapezoid envelope run continuously as
// in Bristol; a MIDI note sets the keyboard base frequency and
// triggers the envelope (BRISTOL_KEYON), note-off does not stop
// the trapezoid. 319 APVTS params = panel devices 0..318
// (59 knobs/dummies + 256 pins + joystick + monitor switches),
// defaults aks1.mem (aks0.mem is silent: no output pin).
// Optional stereo audio input feeds the INPUT_1/2 matrix
// outputs through the panel input gains (finished Bristol
// "input streams broken").
std::vector<bj::PresetMapEntry> brisbanePresetMap(); // PluginEditor.cpp (P4.7)

class AksProcessor : public juce::AudioProcessor, public bj::SwitchParams
{
public:
    AksProcessor();
    ~AksProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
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

    const juce::String getName() const override { return "Bristol - EMS Synthi AKS"; }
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
    AksVoice::Params readParams() const;
    float dev(int i) const
    {
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", i);
        return apvts.getRawParameterValue(id)->load();
    }

    void inputNoteOn(int note, float velocity);
    void inputNoteOff(int note);
    void allNotesOff(bool soundOff);
    void renderSegment(juce::AudioBuffer<float>& buffer, int start, int num);

    AksVoice voice_;
    int note_ = 69; // keyboard base note, kept through release
    bool triggerPending_ = false;
    double sampleRate_ = 44100.0;

    std::atomic<float> pitchWheel_{0.0f}; // -1..1, +-2 semitones
    std::atomic<bool> panic_{false};
    bool sustainPedal_ = false;

    struct HeldNote
    {
        int input;
        bool released = false;
    };
    std::vector<HeldNote> held_;

    struct GuiNote
    {
        int note;
        bool on;
    }; // note -1 = trigger only
    std::mutex guiMutex_;
    std::vector<GuiNote> guiNotes_;

    std::vector<float> outLBuf_, outRBuf_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AksProcessor)
};
