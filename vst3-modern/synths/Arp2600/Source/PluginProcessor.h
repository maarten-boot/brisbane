/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "BjPresets.h"
#include "BjRadio.h"
#include "BjSchematic.h"
bj::schematic::Diagram brisbaneSchematic(); // PluginEditor.cpp (P4.7 S-V20)
#include "BjUiKeys.h"
#include "../voice/voices/arp2600_voice.h"
#include "BrightonBridge.h"
#include "BristolChorus.h"
#include "BristolReverb.h"
#include <array>
#include <atomic>
#include <mutex>
#include <vector>

// Bristol - ARP 2600 (Brighton GUI) JUCE VST3.
// Voice core: Arp2600Voice (Bristol ARP 2600 port,
// bristolarp2600.c, semi-modular patch matrix) + dimension
// chorus (sound 13, operateArp2600Postops) + reverb (effect[0],
// controller 99). GUI: real Brighton code (brightonArp2600.c,
// 886x500, no keyboard panel; Manual Start is momentary).
// Monophonic (arp2600App emulate.voices = 1), last-note
// priority, glide value^2 * 5 s (glidemax, device 71).
// 123 APVTS params = panel devices 0..121 + 198 (global
// volume); devices 82..121 are patch outputs (value = engine
// input + 1, 0 = normalled), defaults arp26000.mem.
std::vector<bj::PresetMapEntry> brisbanePresetMap(); // PluginEditor.cpp (P4.7)

class Arp2600Processor : public juce::AudioProcessor, public bj::SwitchParams
{
public:
    Arp2600Processor();
    ~Arp2600Processor() override = default;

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

    const juce::String getName() const override { return "Bristol - ARP 2600"; }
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
    Arp2600Voice::Params readParams() const;
    float rawParam(const char* id) const { return apvts.getRawParameterValue(id)->load(); }
    float dev(int i) const
    {
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", i);
        return rawParam(id);
    }

    void inputNoteOn(int note, float velocity);
    void inputNoteOff(int note);
    void allNotesOff(bool soundOff);
    void renderSegment(juce::AudioBuffer<float>& buffer, int start, int num);

    Arp2600Voice voice_;
    BristolChorus chorus_;
    BristolReverb reverb_;
    int note_ = -1; // sounding/last note, kept through release
    bool gate_ = false;
    bool active_ = false;
    bool triggerPending_ = false;
    float velocity_ = 1.0f;
    float currentPitch_ = 0.5f; // normalized, for glide
    float glideStep_ = 0.0f;
    double sampleRate_ = 44100.0;

    std::atomic<float> pitchWheel_{0.0f}; // -1..1, +-2 semitones
    std::atomic<float> modWheel_{0.5f};   // CC1, Bristol default 0.5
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
    std::vector<float> fxBuf_, panBuf_, leftInBuf_, rightInBuf_;
    std::vector<float> outLBuf_, outRBuf_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Arp2600Processor)
};
