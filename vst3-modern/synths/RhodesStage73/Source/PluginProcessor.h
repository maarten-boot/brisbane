/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "BjPresets.h"
#include "BjRadio.h"
#include "BjSchematic.h"
bj::schematic::Diagram brisbaneSchematic(); // PluginEditor.cpp (P4.7 S-V20)
#include "BjUiKeys.h"
#include "../voice/voices/rhodes_voice.h"
#include "BrightonBridge.h"
#include <atomic>
#include <mutex>
#include <vector>

// Bristol - Rhodes Stage 73 (Brighton Rhodes GUI)
// JUCE VST3. Voice: RhodesVoice (bristoldx.c Rhodes port: 6 DX
// operators, algorithm 3, dimensionD chorus, 32 voices; see
// rhodes_voice.h). GUI: real Brighton (brightonRhodes.c,
// 750x250, Opts/Mods/Mem/Keyboard panels, transpose 36).
// Params: panel devices 0..15 (8 programme buttons, 4 chorus
// knobs, Bass, Volume, panel switch, Chorus; defaults =
// rhodesConfigure startup, programme 1 sounding). Memory: Mem
// panel digits + Load/Save (1000 slots x 15 devices, no Bristol
// panel factory memories; DX programmes rhodes1000..1007 are
// the 8 programme buttons); the Mods rocker switches Opts/Mem
// panels in/out; host MIDI program change sets location and
// recalls the slot (empty slot = FRE, nothing changes); slots
// persist in host state. Pitch wheel does nothing:
// rhodesProgramme sends 126/99 = 0 (midi_pitch = 0).
// Bass knob and host CC1 both write contcontroller[1].
std::vector<bj::PresetMapEntry> brisbanePresetMap(); // PluginEditor.cpp (P4.7)

class RhodesProcessor : public juce::AudioProcessor, public bj::SwitchParams
{
public:
    RhodesProcessor();
    ~RhodesProcessor() override = default;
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
    const juce::String getName() const override { return "Bristol - Rhodes Stage 73"; }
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
    RhodesVoice::Params readParams();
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

    RhodesVoice voice_;
    double sampleRate_ = 44100.0;
    std::atomic<float> pitchWheel_{0.0f};
    std::atomic<float> modWheel_{0.5f}; // contcontroller[1] init
    float lastBass_ = 0.5f;
    // Stateful engine programme/volume (programme dispatch
    // loads + sends volume full; Volume knob dispatch writes
    // engine volume). lastProgBtn_ = startup button state.
    int engineProgramme_ = 0;
    float engineVolume_ = 1.0f;
    float lastProgBtn_[8] = {1, 0, 0, 0, 0, 0, 0, 0};
    float lastVolumeKnob_ = 1.0f;
    bool suppressProgramme_ = false;
    float lastChorusKnob_ = 0.0f;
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
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RhodesProcessor)
};
