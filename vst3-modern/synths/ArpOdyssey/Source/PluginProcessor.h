/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "BjPresets.h"
#include "BjRadio.h"
#include "BjSchematic.h"
bj::schematic::Diagram brisbaneSchematic(); // PluginEditor.cpp (P4.7 S-V20)
#include "BjUiKeys.h"
#include "../voice/voices/odyssey_voice.h"
#include "BrightonBridge.h"
#include <atomic>
#include <mutex>
#include <vector>

// Bristol - ARP Odyssey (Brighton GUI) JUCE VST3.
// Voice core: OdysseyVoice (Bristol Odyssey port,
// bristolodyssey.c). GUI: real Brighton code (see
// BrightonBackend.c / BrightonShim.c), alternate-view panels
// (main = Chamberlain filter, alt = Huovilainen) switched by the
// memory-strip panel button exactly as brightonOdyssey.c does.
// Monophonic, last-note priority, legato glide (value^2 * 5 s);
// VCO2-Dual makes VCO2 take the other held extreme (duophonic,
// bristolodyssey.c A_VCO_DUAL); multitrig (device 54) retriggers
// envelopes on legato note changes.
std::vector<bj::PresetMapEntry> brisbanePresetMap(); // PluginEditor.cpp (P4.7)

class OdysseyProcessor : public juce::AudioProcessor, public bj::SwitchParams
{
public:
    OdysseyProcessor();
    ~OdysseyProcessor() override = default;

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

    const juce::String getName() const override { return "Bristol - ARP Odyssey"; }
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
    OdysseyVoice::Params readParams() const;
    float rawParam(const char* id) const { return apvts.getRawParameterValue(id)->load(); }

    void inputNoteOn(int note, float velocity);
    void inputNoteOff(int note);
    void releaseHeldNotes();
    void allNotesOff(bool soundOff);
    void startNote(int note, float velocity, bool retrigger);
    int dualNote() const;
    void renderSegment(juce::AudioBuffer<float>& buffer, int start, int num);

    OdysseyVoice voice_;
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
    std::atomic<float> modWheel_{0.0f};   // CC1 (no Bristol dest)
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
    // odysseyFiltOpt: a KBD/SH toggle message (126,31) is followed by a (126,23) and a (3,3) message, one 0 and one
    // the slider value, routed the other way than the slider's own messages; the slider does not move: skip both.
    int filtToggleSkip_ = 0;
    std::mutex guiMutex_;
    std::vector<GuiNote> guiNotes_;

    std::vector<float> gateBuf_, trigBuf_, pitchBuf_, pitch2Buf_, monoBuf_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(OdysseyProcessor)
};
