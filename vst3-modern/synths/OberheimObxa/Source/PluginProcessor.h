/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "BjPresets.h"
#include "BjRadio.h"
#include "BjSchematic.h"
bj::schematic::Diagram brisbaneSchematic(); // PluginEditor.cpp (P4.7 S-V20)
#include "BjUiKeys.h"
#include "../voice/voices/obxa_voice.h"
#include "BrightonBridge.h"
#include <array>
#include <atomic>
#include <mutex>
#include <vector>

// Bristol - Oberheim OB-Xa (Brighton GUI) JUCE VST3.
// Two OB-X layers (bristolobx.c voice, 5 voices each; layer A
// takes 10 in Poly mode) driven exactly as brightonOBXa.c drives
// its two Bristol engines: one shared panel edits the selected
// layer (LayerSelect button), dispatch routes by sid (5 = A,
// 10 = B). Modes (obxaSetMode): Poly = A 10 voices, B lowkey
// 127; Split = A up to the split point (set by pressing Split
// then a panel key), B above it; Layer = both together.
// Arpeggiator/sequencer/chord live on layer A (controller 64),
// Hold is chord enable, Function+Hold/Seq learn. Mods panel:
// second LFO with Lower(=B)/Upper(=A) routing, bend/mod sliders,
// transpose down/up, MULTI LFO, layer copy.
std::vector<bj::PresetMapEntry> brisbanePresetMap(); // PluginEditor.cpp (P4.7)
void brisbanePresetExtra(const float* slot, const std::function<void(const char*, float)>& set); // PluginEditor.cpp
std::vector<juce::String> brisbanePresetExtraParams();                                           // PluginEditor.cpp
void brisbanePresetCaptureExtra(float* slot, const std::function<float(const char*)>& get);      // PluginEditor.cpp

class ObxaProcessor : public juce::AudioProcessor, public bj::SwitchParams
{
public:
    ObxaProcessor();
    ~ObxaProcessor() override = default;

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

    const juce::String getName() const override { return "Bristol - Oberheim OB-Xa"; }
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
                         brisbanePresetExtraParams(),
                         {},
                         brisbanePresetCaptureExtra},
                        bjMemoryImport,
                        bjMemoryLastLoad}; // P4.7 presets, G45 Save as

    void handleBrightonMsg(int controller, int oper, int value, int chan);
    bool syncingToGui = false;
    void requestPanic() { panic_.store(true); }
    // Editor host->GUI mode sync (dispatch suppressed while syncing).
    void applyGuiMode(int mode, int splitPoint);

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    ObxaVoice::Params readParams(int layer) const;
    float rawParam(const char* id) const { return apvts.getRawParameterValue(id)->load(); }
    float rawLayer(int layer, const char* base) const
    {
        return rawParam(((layer == 0 ? "a_" : "b_") + juce::String(base)).toRawUTF8());
    }
    int mode() const { return (int) rawParam("mode"); } // 0 poly 1 split 2 layer
    int voiceLimit(int layer) const { return (layer == 0 && mode() == 0) ? 10 : 5; }

    struct Voice
    {
        ObxaVoice voice;
        int note = -1;
        bool gate = false;
        bool active = false;
        bool triggerPending = false;
        float velocity = 1.0f;
        float currentPitch = 0.5f;
        float glideStep = 0.0f;
        int age = 0;
    };
    struct HeldNote
    {
        int input;
        float velocity;
        bool released = false;
    };
    struct Layer
    {
        std::array<Voice, 10> voices; // A uses 10 in Poly mode
        ObxaGlobal global;
        std::vector<HeldNote> held;
        bool sustainPedal = false;
        float pitchWheel = 0.0f;
        float modWheel = 0.5f;
        bool modOsc1 = false, modOsc2 = false, modPwm = false;
        bool modTriggerPending = false;
    };
    std::array<Layer, 2> layers_; // 0 = A (sid), 1 = B (sid2)
    int ageCounter_ = 0;
    double sampleRate_ = 44100.0;
    int baseChannel_ = 0;
    int splitPoint_ = 0;
    std::atomic<bool> panic_{false};

    // Arpeggiator/sequencer/chord (layer A, arpeggiator.c).
    bool arpOn_ = false, seqOn_ = false, chordOn_ = false;
    bool seqLearn_ = false, chordLearn_ = false;
    bool arpTrigger_ = true;
    int arpDir_ = 0;   // 0 down / 1 up-down / 2 up
    int arpRange_ = 1; // span = range + 1 (configure: 2 octaves)
    float arpRate_ = 0.4f;
    std::vector<int> seqOffsets_{0, 4, 7, 12};   // Bristol init
    std::vector<int> chordOffsets_{0, 4, 7, 12}; // Bristol init
    std::vector<int> learnBuf_;
    int learnFirst_ = 0;
    int fillSeqFirst_ = 0;
    bool fillSeqActive_ = false, fillChordActive_ = false;
    int stepIndex_ = 0, countdown_ = 0, currentStepNote_ = -1;
    float stepVelocity_ = 0.9f;

    void voiceNoteOn(int layer, int note, float velocity);
    void voiceNoteOff(int layer, int note);
    void layerNoteOn(int layer, int note, float velocity);
    void layerNoteOff(int layer, int note);
    void inputNoteOn(int note, float velocity, int channel);
    void inputNoteOff(int note, int channel);
    void releaseHeldNotes(int layer);
    void allNotesOff(int layer, bool soundOff);
    void stepArpSeq();
    void stopStep();
    int rateSamples() const;
    void renderSegment(juce::AudioBuffer<float>& buffer, int start, int num);
    void pollModsAndMode();

    struct GuiNote
    {
        int note;
        bool on;
        int chan;
    };
    std::mutex guiMutex_;
    std::vector<GuiNote> guiNotes_;

    std::vector<float> gateBuf_, trigBuf_, pitchBuf_, monoBuf_;
    std::vector<float> mixL_, mixR_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ObxaProcessor)
};
