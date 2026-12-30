/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "BjPresets.h"
#include "BjRadio.h"
#include "BjSchematic.h"
bj::schematic::Diagram brisbaneSchematic(); // PluginEditor.cpp (P4.7 S-V20)
#include "BjUiKeys.h"
#include "../voice/voices/ms20_voice.h"
#include "BrightonBridge.h"
#include <array>
#include <atomic>
#include <mutex>
#include <vector>

// Bristol - Korg MS-20 (Brighton GUI) JUCE VST3.
// Voice core: Ms20Voice (Bristol panel finished with Bristol
// operators, see voice/voices/ms20_voice.h -- Bristol 0.60.11
// ships no MS-20 engine or factory memories). GUI: real
// Brighton code (brightonMS20.c, 865x440, keyboard + mods
// panels; panel keyboard is momentary). Monophonic, last-note
// priority, portamento from device 3, pitch bend +/-2
// semitones. 79 APVTS params = panel devices 0..78
// (ACTIVE_DEVS); devices 40..55 are patch outputs (value =
// linked input operator 1..17, 0 = unpatched), defaults =
// finished preset slot 0 (sounding). Optional stereo audio
// input feeds the External Signal Processor (normalled to
// ESP SIG IN).
std::vector<bj::PresetMapEntry> brisbanePresetMap(); // PluginEditor.cpp (P4.7)

class Ms20Processor : public juce::AudioProcessor, public bj::SwitchParams
{
public:
    Ms20Processor();
    ~Ms20Processor() override = default;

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

    const juce::String getName() const override { return "Bristol - Korg MS-20"; }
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
    Ms20Voice::Params readParams() const;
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

    Ms20Voice voice_;
    int note_ = -1;
    bool gate_ = false;
    bool active_ = false;
    bool triggerPending_ = false;
    float velocity_ = 1.0f;
    float currentPitch_ = 0.5f;
    float glideStep_ = 0.0f;
    double sampleRate_ = 44100.0;

    std::atomic<float> pitchWheel_{0.0f};
    std::atomic<float> modWheel_{0.0f};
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

    std::vector<float> gateBuf_, trigBuf_, pitchBuf_;
    std::vector<float> extBuf_, outBuf_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Ms20Processor)
};
