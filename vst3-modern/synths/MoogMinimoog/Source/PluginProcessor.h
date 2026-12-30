/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "BjPresets.h"
#include "BjRadio.h"
#include "BjSchematic.h"
#include "BjUiKeys.h"
#include "../voice/voices/mini_voice.h"
#include "BrightonBridge.h"
#include <atomic>
#include <mutex>
#include <vector>

// Bristol - Moog Minimoog (Brighton GUI) JUCE VST3.
// Voice core: MiniVoice (Bristol Mini port, bristolmm.c).
// GUI: real Brighton code (see BrightonBackend.c / BrightonShim.c).
// Monophonic, last-note priority, legato glide; Multitrig switch
// retriggers envelopes on legato note changes (Bristol
// BRISTOL_MULTITRIG / KEYREON semantics).
bj::schematic::Diagram brisbaneSchematic();          // PluginEditor.cpp (P4.7 S-V20)
std::vector<bj::PresetMapEntry> brisbanePresetMap(); // PluginEditor.cpp (P4.7)

class MiniProcessor : public juce::AudioProcessor, public bj::SwitchParams
{
public:
    MiniProcessor();
    ~MiniProcessor() override = default;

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

    const juce::String getName() const override { return "Bristol - Moog Minimoog"; }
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
    MiniVoice::Params readParams() const;
    float rawParam(const char* id) const { return apvts.getRawParameterValue(id)->load(); }
    bool powerOn() const { return rawParam("power") > 0.5f; }

    void inputNoteOn(int note, float velocity);
    void inputNoteOff(int note);
    void releaseHeldNotes();
    void allNotesOff(bool soundOff);
    void startNote(int note, float velocity, bool retrigger);
    void renderSegment(juce::AudioBuffer<float>& buffer, int start, int num);

    MiniVoice voice_;
    int currentNote_ = -1; // sounding/last note, kept in release
    bool gate_ = false;
    bool active_ = false;
    bool triggerPending_ = false;
    int gatePulse_ = 0; // forced-low gate samples (multitrig restrike)
    float velocity_ = 1.0f;
    float currentPitch_ = 0.5f; // normalized, for glide
    float glideStep_ = 0.0f;
    bool hasLastKey_ = false;
    double sampleRate_ = 44100.0;
    double a440Phase_ = 0.0;

    std::atomic<float> pitchWheel_{0.0f}; // -1..1, range +-2 st default
    std::atomic<float> modWheel_{0.5f};   // CC1, Bristol default 0.5
    std::atomic<bool> panic_{false};
    bool sustainPedal_ = false;

    struct HeldNote
    {
        int input;
        float velocity;
        bool released = false;
    };
    std::vector<HeldNote> held_; // last = highest priority

    struct GuiNote
    {
        int note;
        bool on;
    };
    std::mutex guiMutex_;
    std::vector<GuiNote> guiNotes_;

    std::vector<float> gateBuf_, trigBuf_, pitchBuf_, monoBuf_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MiniProcessor)
};
