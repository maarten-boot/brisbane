/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "BjPresets.h"
#include "BjRadio.h"
#include "BjSchematic.h"
bj::schematic::Diagram brisbaneSchematic(); // PluginEditor.cpp (P4.7 S-V20)
#include "BjUiKeys.h"
#include "../voice/voices/obx_voice.h"
#include "BrightonBridge.h"
#include <array>
#include <atomic>
#include <mutex>
#include <vector>

// Bristol - Oberheim OB-X (Brighton GUI) JUCE VST3.
// Voice core: ObxVoice x5 + ObxGlobal preops (Bristol OB-X port,
// bristolobx.c). GUI: real Brighton code (see BrightonBackend.c /
// BrightonShim.c). 5-voice polyphonic (obxApp emulate.voices=5);
// panel Unison sends the same note to every voice
// (BRISTOL_V_UNISON). Glide value^2 * 5 s. Hold button
// (BRISTOL_HOLD) holds notes like the sustain pedal. Auto
// (multiTune) resets Osc2 detune + master tune via dispatch.
// Reset forces both releases to minimum (obxDecay).
std::vector<bj::PresetMapEntry> brisbanePresetMap(); // PluginEditor.cpp (P4.7)
void brisbanePresetExtra(const float* slot, const std::function<void(const char*, float)>& set); // PluginEditor.cpp

class ObxProcessor : public juce::AudioProcessor, public bj::SwitchParams
{
public:
    ObxProcessor();
    ~ObxProcessor() override = default;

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

    const juce::String getName() const override { return "Bristol - Oberheim OB-X"; }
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
                        {bjMemoryEnsureSeeded,
                         bjMemoryExport,
                         bjMemoryLoadViaPanel,
                         BJ_MEMORY_SLOTS,
                         BJ_MEMORY_ACTIVE,
                         brisbanePresetMap,
                         bjMemoryDeviceOf,
                         brisbanePresetExtra,
                         {"osc1PW", "osc2PW"}},
                        bjMemoryImport,
                        bjMemoryLastLoad}; // P4.7 presets, G45 Save as

    void handleBrightonMsg(int controller, int oper, int value);
    bool syncingToGui = false;
    void requestPanic() { panic_.store(true); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    ObxVoice::Params readParams() const;
    float rawParam(const char* id) const { return apvts.getRawParameterValue(id)->load(); }

    void voiceNoteOn(int note, float velocity);
    void voiceNoteOff(int note);
    void inputNoteOn(int note, float velocity);
    void inputNoteOff(int note);
    void releaseHeldNotes();
    void allNotesOff(bool soundOff);
    void renderSegment(juce::AudioBuffer<float>& buffer, int start, int num);

    struct Voice
    {
        ObxVoice voice;
        int note = -1; // sounding/last note, kept through release
        bool gate = false;
        bool active = false;
        bool triggerPending = false;
        float velocity = 1.0f;
        float currentPitch = 0.5f; // normalized, for glide
        float glideStep = 0.0f;
        int age = 0;
    };
    std::array<Voice, 5> voices_; // OB-X: 5 voices (obxApp)
    ObxGlobal global_;
    int ageCounter_ = 0;
    double sampleRate_ = 44100.0;

    std::atomic<float> pitchWheel_{0.0f}; // -1..1, range +-2 st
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

    std::vector<float> gateBuf_, trigBuf_, pitchBuf_, monoBuf_, mixBuf_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ObxProcessor)
};
