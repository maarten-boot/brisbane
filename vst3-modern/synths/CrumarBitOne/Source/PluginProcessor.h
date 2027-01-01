/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "BjPresets.h"
#include "BjRadio.h"
#include "BjSchematic.h"
bj::schematic::Diagram brisbaneSchematic(); // PluginEditor.cpp (P4.7 S-V20)
#include "BjUiKeys.h"
#include "../voice/voices/bitone_voice.h"
#include "BrightonBridge.h"
#include <array>
#include <atomic>
#include <mutex>
#include <vector>

// Bristol - Crumar Bit One (Brighton GUI) JUCE VST3.
// Two Bit One layers (bristolbitone.c voice; 6 voices lower in
// Single mode, 3+3 in Split/Layer) driven exactly as
// brightonBitOne.c drives its two Bristol engines: one shared
// data-entry panel (200 addresses, entry pot, Address/Lower/Upper,
// Split/Double, Stereo, Park/Compare, memory Load/Save) edits the
// selected layer, dispatch routes by sid (5 = lower, 10 = upper).
// Engine messages from the panel are the authoritative audible
// state; host parameters mirror the 200 data-entry addresses per
// layer (a_p0..a_p199, b_p0..b_p199) plus panel globals, and host
// automation is translated through the same bitoneRange table the
// panel uses. Arpeggiator/sequencer/chord per layer via the
// extended addresses 150..165.
std::vector<bj::PresetMapEntry> brisbanePresetMap();                         // PluginEditor.cpp (P4.7)
int brisbanePresetDeviceOf(int index, float value, int* panel, int* device); // PluginEditor.cpp
void brisbanePresetExtra(const float* slot, const std::function<void(const char*, float)>& set); // PluginEditor.cpp
std::vector<juce::String> brisbanePresetExtraParams();                                           // PluginEditor.cpp
void brisbanePresetCaptureExtra(float* slot, const std::function<float(const char*)>& get);      // PluginEditor.cpp

class BitOneProcessor : public juce::AudioProcessor, public bj::SwitchParams
{
public:
    BitOneProcessor();
    ~BitOneProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    // Simple view On/Off (S-V21): the map holds data-entry addresses, not panel devices; the two-state ones
    // come from the bitoneRange table (PluginProcessor.cpp)
    juce::StringArray switchParams() const override;
#if BJ_NO_GUI
    bool hasEditor() const override { return false; }
#else
    bool hasEditor() const override { return true; }
#endif

    const juce::String getName() const override { return "Bristol - Crumar Bit One"; }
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
                        {bjMemoryEnsureSeeded, bjMemExport, bjMemoryLoadViaPanel, BJ_MEMORY_SLOTS, BJ_MEMORY_ACTIVE,
                         brisbanePresetMap, brisbanePresetDeviceOf, brisbanePresetExtra, brisbanePresetExtraParams(),
                         [this](bool start) { presetLoadPhase(start); }, brisbanePresetCaptureExtra},
                        bjMemImport,
                        bjMemoryLastLoad}; // P4.7 presets, G45 Save as

    void handleBrightonMsg(int controller, int oper, int value, int chan);
    bool syncingToGui = false;
    void requestPanic() { panic_.store(true); }

    // Editor host->panel sync: addresses whose host value differs
    // from what the panel scratchpad holds (panelMirror), so the
    // editor can inject them through the verbatim data-entry path.
    // Returns count; fills layer/addr/value arrays (max 400).
    int pendingPanelSync(int* layers, int* addrs, float* values) const;
    void panelSyncDone(int layer, int addr, float value);
    int keyMode() const { return keyMode_; } // 0 single 1 split 2 layer

    // Audit/test access (native test target only uses these).
    const bitonevoice::Params& layerParams(int layer) const { return layers_[(size_t) layer].params; }
    int activeVoiceCount(int layer) const;
    int heldCount(int layer) const { return (int) layers_[(size_t) layer].held.size(); }
    int layerTranspose(int layer) const { return layers_[(size_t) layer].transpose; }
    int splitHigh() const { return highKey_; }
    int splitLow() const { return lowKey_; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    float rawParam(const char* id) const { return apvts.getRawParameterValue(id)->load(); }
    float rawAddr(int layer, int addr) const { return apvts.getRawParameterValue(addrId(layer, addr))->load(); }
    static juce::String addrId(int layer, int addr) { return (layer == 0 ? "a_p" : "b_p") + juce::String(addr); }
    int voiceLimit(int layer) const;

    struct Voice
    {
        bitonevoice::Voice voice;
        int note = -1;
        bool gate = false;
        bool active = false;
        float velocity = 1.0f;
        float currentPitch = 0.5f;
        float glideStep = 0.0f;
        int age = 0;
        int index = 0;
    };
    struct HeldNote
    {
        int input;
        float velocity;
        bool released = false;
    };
    struct Layer
    {
        std::array<Voice, 6> voices; // upper uses first 3
        bitonevoice::Globals globals;
        bitonevoice::Params params;
        std::vector<HeldNote> held;
        bool sustainPedal = false;
        float pitchWheel = 0.0f; // -1..1, +-2 semitones
        float modWheel = 0.0f;   // contcontroller[1]
        int transpose = 0;       // semitones (127/TRANSPOSE)
        int channel = 0;         // MIDI channel (127/MIDICHANNEL)
        float glideValue = 0.0f; // addr 79 (126/0)
        float glideMax = 5.0f;   // NRP glide (addr 138), default 5
        float velPower = 1.0f;   // addr 69 velocity curve exponent
        float emuGain = 0.0f;    // addr 139 NRP gain (unused in engine)
        bool nrpEnable = false;  // addr 123
        // Arpeggiator/sequencer/chord (arpeggiator.c, addr 150..165)
        bool arpOn = false, seqOn = false, chordOn = false;
        bool arpTrigger = false;
        int arpDir = 2, arpRange = 0;
        float arpRate = 0.0f;
        std::vector<int> seqOffsets{0, 4, 7, 12};
        std::vector<int> chordOffsets{0, 4, 7, 12};
        bool seqLearnArmed = false, chordLearnArmed = false;
        std::vector<int> learnBuf, fillBuf;
        int learnFirst = 0;
        bool fillSeqActive = false, fillChordActive = false;
        int stepIndex = 0, countdown = 0, currentStepNote = -1;
        float stepVelocity = 0.9f;
    };
    std::array<Layer, 2> layers_; // 0 = lower (sid), 1 = upper (sid2)
    int keyMode_ = 0;             // 0 single, 1 split, 2 layer
    int highKey_ = 127, lowKey_ = 126;
    int bank_ = 0;
    float masterTune_ = 0.5f; // device 203 (126/1), both layers
    int ageCounter_ = 0;
    double sampleRate_ = 44100.0;
    std::atomic<bool> panic_{false};
    // G33: a preset-box load sets ~300 parameters on the message thread; pollHostParams applies them as a memory
    // load (Bristol MEM_LOADING: no footage exclusivity), until the poll after the load ended
    std::atomic<bool> presetLoading_{false}, presetLoadDone_{false};
    bool memLoading_ = false; // audio thread: applyAddress is applying a memory, not an edit
    void presetLoadPhase(bool start)
    {
        if (start)
        {
            presetLoadDone_.store(false);
            presetLoading_.store(true);
        }
        else
        {
            presetLoadDone_.store(true);
        }
    }

    // Host parameter snapshots: engineSnapshot detects host
    // automation to apply to the engine; panelMirror tracks what
    // the panel scratchpad holds for editor injection.
    std::array<std::array<float, 200>, 2> engineSnapshot_{};
    std::array<std::array<float, 200>, 2> panelMirror_{};
    std::array<float, 8> globalSnapshot_{};

    void applyAddress(int layer, int addr, float raw, bool fromPanel);
    void applyEngineMsg(int layer, int controller, int oper, int value);
    void reverseMap(int layer, int controller, int oper, int value);
    void setAddrParam(int layer, int addr, float raw);
    void setGlobalParam(const char* id, float v);
    void pollHostParams();
    void applySlotToLayer(int layer, int slot, int fromAddr);
    float mapVelocity(int layer, float vel01) const;

    void voiceNoteOn(int layer, int note, float velocity);
    void voiceNoteOff(int layer, int note);
    void layerNoteOn(int layer, int note, float velocity);
    void layerNoteOff(int layer, int note);
    void inputNoteOn(int note, float velocity, int channel, bool gui);
    void inputNoteOff(int note, int channel, bool gui);
    void releaseHeldNotes(int layer);
    void allNotesOff(int layer, bool soundOff);
    void stepArpSeq(int layer);
    void stopStep(int layer);
    int rateSamples(int layer) const;
    void renderSegment(juce::AudioBuffer<float>& buffer, int start, int num);
    void syncPatternToGui(int layer);

    struct GuiNote
    {
        int note;
        bool on;
        int chan;
    };
    std::mutex guiMutex_;
    std::vector<GuiNote> guiNotes_;

    std::vector<float> gateBuf_, pitchBuf_, mixL_, mixR_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BitOneProcessor)
};
