/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "BjPresets.h"
#include "BjRadio.h"
#include "BjSchematic.h"
bj::schematic::Diagram brisbaneSchematic(); // PluginEditor.cpp (P4.7 S-V20)
#include "BjUiKeys.h"
#include "../voice/voices/proone_voice.h"
#include "BrightonBridge.h"
#include <atomic>
#include <map>
#include <mutex>
#include <vector>

// Bristol - Sequential Pro-One (Brighton GUI) JUCE VST3.
// Voice core: ProOneVoice (Bristol Pro-One port, bristolprophet1.c).
// GUI: real Brighton code (see BrightonBackend.c / BrightonShim.c).
// Monophonic, last-note priority, legato glide (Auto = no glide on
// first note), Metro = multitrig (plus Bristol's fall-through to
// Drone), Repeat = LFO envelope retrigger, Drone = gate held open.
// Panel sequencer (SEQ 1/2 + Rec/Play learn) and arpeggiator
// (Up/Down slider) follow brightonProOne.c / arpeggiator.c: rate
// from the LFO Rate knob, 2000 + (1-value)*samplerate samples.
std::vector<bj::PresetMapEntry> brisbanePresetMap(); // PluginEditor.cpp (P4.7)

class ProOneProcessor : public juce::AudioProcessor, public bj::SwitchParams
{
public:
    ProOneProcessor();
    ~ProOneProcessor() override = default;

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

    const juce::String getName() const override { return "Bristol - Sequential Pro-One"; }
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
    ProOneVoice::Params readParams() const;
    float rawParam(const char* id) const { return apvts.getRawParameterValue(id)->load(); }
    bool droneOn() const
    {
        // pro1Controller case 27 (Metro) falls through to case 28
        // (Drone): Metro on also drones.
        return rawParam("drone") > 0.5f || rawParam("metro") > 0.5f;
    }
    bool seqDriving() const { return rawParam("seqOn") > 0.5f && rawParam("recPlay") < 0.5f && !sequence_.empty(); }
    bool arpDriving() const { return (int) rawParam("upDown") != 1 && !held_.empty() && !seqDriving(); }

    void inputNoteOn(int note, float velocity);
    void inputNoteOff(int note);
    void releaseHeldNotes();
    void allNotesOff(bool soundOff);
    void startNote(int note, float velocity, bool retrigger);
    void stepArpSeq();
    void renderSegment(juce::AudioBuffer<float>& buffer, int start, int num);

    ProOneVoice voice_;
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

    std::atomic<float> pitchWheel_{0.0f}; // -1..1, range +-2 st
    std::atomic<float> modWheel_{0.2f};   // CC1, pro1Configure 0.2
    std::atomic<bool> panic_{false};
    bool sustainPedal_ = false;

    struct HeldNote
    {
        int input;
        float velocity;
        bool released = false;
    };
    std::vector<HeldNote> held_; // last = highest priority

    // Sequencer / arpeggiator (arpeggiator.c semantics).
    std::vector<int> sequence_;                // learned notes
    std::map<int, std::vector<int>> seqSlots_; // per memory slot
    bool seqLearn_ = false;
    size_t seqIndex_ = 0;
    size_t arpIndex_ = 0;
    int stepCountdown_ = 0;
    int lastMode_ = 0; // 0 direct, 1 arp, 2 seq

    struct GuiNote
    {
        int note;
        bool on;
    };
    std::mutex guiMutex_;
    std::vector<GuiNote> guiNotes_;
    struct GuiMsg
    {
        int controller, oper, value;
    };
    std::vector<GuiMsg> guiMsgs_; // seq slot save/load (0x1003/4)

    std::vector<float> gateBuf_, trigBuf_, pitchBuf_, monoBuf_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ProOneProcessor)
};
