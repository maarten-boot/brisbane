/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "BjPresets.h"
#include "BjRadio.h"
#include "BjSchematic.h"
bj::schematic::Diagram brisbaneSchematic(); // PluginEditor.cpp (P4.7 S-V20)
#include "BjUiKeys.h"
#include "../voice/voices/jupiter_voice.h"
#include "BrightonBridge.h"
#include <array>
#include <atomic>
#include <mutex>
#include <vector>

// Bristol - Roland Jupiter-8 (Brighton GUI) JUCE VST3.
// Two Jupiter layers (bristoljupiter.c voice; 8 voices lower in
// All mode, 4+4 in Dual/Split) driven exactly as
// brightonJupiter.c drives its two Bristol engines: one shared
// panel edits the selected layer (Layer Select button), dispatch
// routes by sid (5 = lower, 10 = upper). Key modes Dual/Split/All,
// poly modes Solo/Uni/Poly1/Poly2 per layer, arpeggiator (up/down/
// up-down/random, 1-4 octaves), sequencer and chord per layer
// (Hold buttons both act on the lower layer — Bristol's
// jupiterChord checks c==81 but dispatch sends c=64, preserved),
// Mods panel bend/LFO2 depths, glide lower/both/upper, transpose
// per layer, Function-key env/noise/LFO options.
std::vector<bj::PresetMapEntry> brisbanePresetMap(); // PluginEditor.cpp (P4.7)
void brisbanePresetExtra(const float* slot, const std::function<void(const char*, float)>& set); // PluginEditor.cpp
std::vector<juce::String> brisbanePresetExtraParams();                                           // PluginEditor.cpp
void brisbanePresetLayerImage(float* v, const char* pre, juce::AudioProcessorValueTreeState& s); // PluginEditor.cpp

class JupiterProcessor : public juce::AudioProcessor, public bj::SwitchParams
{
public:
    JupiterProcessor();
    ~JupiterProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    // Simple view On/Off (S-V21): parameters on two-state panel buttons; the map has layer A, layer B the same
    juce::StringArray switchParams() const override
    {
        auto ids = bj::switchParamsFrom(brisbanePresetMap(), bjDeviceIsSwitch);
        for (int i = ids.size(); --i >= 0;)
        {
            if (ids[i].startsWith("a_"))
            {
                ids.add("b_" + ids[i].substring(2));
            }
        }
        return ids;
    }
#if BJ_NO_GUI
    bool hasEditor() const override { return false; }
#else
    bool hasEditor() const override { return true; }
#endif

    const juce::String getName() const override { return "Bristol - Roland Jupiter-8"; }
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
                         brisbanePresetMap, bjMemoryDeviceOf, brisbanePresetExtra, brisbanePresetExtraParams()},
                        bjMemImport,
                        bjMemoryLastLoad}; // P4.7 presets, G45 Save as

    void handleBrightonMsg(int controller, int oper, int value, int chan);
    bool syncingToGui = false;
    void requestPanic() { panic_.store(true); }
    // Editor host->GUI mode sync (dispatch suppressed while syncing).
    void applyGuiMode(int keyMode, int splitPoint);
    int baseChannel() const { return baseChannel_; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    JupiterVoice::Params readParams(int layer) const;
    float rawParam(const char* id) const { return apvts.getRawParameterValue(id)->load(); }
    float rawLayer(int layer, const char* base) const
    {
        return rawParam(((layer == 0 ? "a_" : "b_") + juce::String(base)).toRawUTF8());
    }
    int keyMode() const { return (int) rawParam("keyMode"); } // 0 dual 1 split 2 all
    int voiceLimit(int layer) const;

    struct Voice
    {
        JupiterVoice voice;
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
        std::array<Voice, 8> voices; // lower uses 8 in All mode
        JupiterGlobal global;
        std::vector<HeldNote> held;
        bool sustainPedal = false;
        float pitchWheel = 0.0f;
        int transpose = 0;       // semitones (Mods switches)
        float glideValue = 0.0f; // dispatch 126/0
        float layerGain = 0.45f; // dispatch 126/3
        int voiceCountMode = 0;  // 126/2: 0 half 1 full 2 solo
        bool unison = false;     // 126/7
        bool poly2 = false;      // arp oper 6
        bool modEnable = false;  // 126/40
        // Arpeggiator/sequencer/chord (arpeggiator.c)
        bool arpOn = false, seqOn = false, chordOn = false;
        bool arpTrigger = true;
        int arpDir = 2, arpRange = 2;
        float arpRate = 0.6852f;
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
    int ageCounter_ = 0;
    double sampleRate_ = 44100.0;
    int baseChannel_ = 0;
    std::atomic<bool> panic_{false};

    // Mods depths (DSM dispatch, switch-gated) + Function flags.
    float bendVco1Depth_ = 0.35f, bendVco2Depth_ = 0.0f;
    float bendVcfDepth_ = 0.45f;
    float lfo2VcoDepth_ = 0.05f, lfo2VcfDepth_ = 0.5f;
    bool env1Rezero_ = false, env1Cond_ = false, env1AtkTrack_ = false;
    bool env2Rezero_ = false, env2Cond_ = false, env2AtkTrack_ = false;
    bool noiseUni_ = false, pinkNoise_ = false, lfoUni_ = false;
    bool lfoVelTrack_ = false, lfo2Kbd_ = false;

    void voiceNoteOn(int layer, int note, float velocity);
    void voiceNoteOff(int layer, int note);
    void layerNoteOn(int layer, int note, float velocity);
    void layerNoteOff(int layer, int note);
    void inputNoteOn(int note, float velocity, int channel);
    void inputNoteOff(int note, int channel);
    void releaseHeldNotes(int layer);
    void allNotesOff(int layer, bool soundOff);
    void stepArpSeq(int layer);
    void stopStep(int layer);
    int rateSamples(int layer) const;
    void renderSegment(juce::AudioBuffer<float>& buffer, int start, int num);
    void syncPatternToGui(int layer);
    void setParam(const char* id, float v);
    void setLayerParam(int layer, const char* base, float v);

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

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(JupiterProcessor)
};
