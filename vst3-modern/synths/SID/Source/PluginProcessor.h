/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "BjPresets.h"
#include "BjRadio.h"
#include "BjSchematic.h"
bj::schematic::Diagram brisbaneSchematic(); // PluginEditor.cpp (P4.7 S-V20)
#include "BjUiKeys.h"
#include "../voice/voices/sid_voice.h"
#include "BrightonBridge.h"
#include <atomic>
#include <mutex>
#include <vector>

// Bristol - SID (Brighton SID GUI) JUCE VST3.
// Voice: SidVoice (verbatim Bristol SID chip emulator x2 +
// bristolsid1.c controller/operate transcription; see
// sid_voice.h). GUI: real Brighton (brightonSID.c, 1000x330,
// main panel, 5-octave keyboard transpose 24, mods). Params:
// panel devices 0..117 (defaults = sidney11.mem startup
// programme after loadMemoryShim mode fix, Poly2, sounding).
// Memory: panel memory buttons bank*10+digit + Load/Save
// (double-click save; 1000 slots x 118 devices, 9 factory
// sidney<N>.mem seeded); host MIDI program change sets
// bank/location and recalls the slot with the loadMemoryShim
// transform (empty slot = FRE, nothing changes); slots
// persist in host state. Pitch wheel acts only with the
// mods Pitch select on (Bristol verbatim); mod wheel / host
// CC1 write contcontroller[1].
std::vector<bj::PresetMapEntry> brisbanePresetMap(); // PluginEditor.cpp (P4.7)
void brisbanePresetExtra(const float* slot, const std::function<void(const char*, float)>& set); // PluginEditor.cpp

class SidProcessor : public juce::AudioProcessor, public bj::RadioGroups, public bj::SwitchParams
{
public:
    SidProcessor();
    ~SidProcessor() override = default;
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    // Simple view On/Off (S-V21): parameters on two-state panel buttons
    juce::StringArray switchParams() const override
    {
        return bj::switchParamsFrom(brisbanePresetMap(), bjDeviceIsSwitch);
    }
    // Simple view: the panel's memory buttons as dropdowns (BjRadio.h; brightonSID.c sidMode, sidLFO wave)
    std::vector<bj::RadioGroup> radioGroups() const override
    {
        return {{"Mode", {"d69", "d70", "d71", "d72", "d73"}, {"Mono", "Poly1", "Poly2", "Arp1", "Arp2"}},
                {"LFO Wave", {"d76", "d77", "d78", "d79"}, {"Noise", "Tri", "Ramp", "Square"}}};
    }
#if BJ_NO_GUI
    bool hasEditor() const override { return false; }
#else
    bool hasEditor() const override { return true; }
#endif
    const juce::String getName() const override { return "Bristol - SID"; }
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
                         {}},
                        bjMemoryImport,
                        bjMemoryLastLoad}; // P4.7 presets, G45 Save as
    void handleBrightonMsg(int controller, int oper, int value);
    bool syncingToGui = false;
    void requestPanic() { panic_.store(true); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    SidVoice::Params readParams() const;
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

    SidVoice voice_;
    double sampleRate_ = 44100.0;
    std::atomic<float> pitchWheel_{0.0f};
    std::atomic<float> modWheel_{0.5f}; // contcontroller[1] init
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
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SidProcessor)
};
