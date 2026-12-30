/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "BjPresets.h"
#include "BjRadio.h"
#include "BjSchematic.h"
bj::schematic::Diagram brisbaneSchematic(); // PluginEditor.cpp (P4.7 S-V20)
#include "BjUiKeys.h"
#include "../voice/voices/hammond_b3_voice.h"
#include "BrightonBridge.h"
#include <atomic>
#include <mutex>
#include <vector>

// Bristol - Hammond B3 (Brighton HammondB3 GUI) JUCE VST3.
// Voice: HammondB3Voice (bristolhammond.c dual-manual port:
// upper Hammond engine + lower/pedal B3 engine merged
// pre-vibrachorus/Leslie; see hammond_b3_voice.h). GUI: real
// Brighton (brightonHammondB3.c, 765x400). Params: panel
// devices 0..76 in memory order (defaults hammondB30.mem,
// startup slot 0). Memory: Memory panel + preset keys
// (factory slots 0..22), leslie view switch toggles
// Opts/Memory vs keyboards; host MIDI program change sets
// location and recalls (empty = FRE). MIDI channel 1 =
// upper manual, channel 2 = lower manual + pedalboard
// (notes < 36), as Bristol's midichannel / midichannel+1;
// other channels play the upper manual. Pitch wheel bends
// +-2 semitones (wavetable mode; preacher tonewheels are
// fixed-pitch as in Bristol). Modwheel CC1 offsets Leslie
// speed (default 0.5); foot pedal CC4 is organ gain
// (default fully open).
std::vector<bj::PresetMapEntry> brisbanePresetMap(); // PluginEditor.cpp (P4.7)

class HammondB3Processor : public juce::AudioProcessor, public bj::SwitchParams
{
public:
    HammondB3Processor();
    ~HammondB3Processor() override = default;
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
    const juce::String getName() const override { return "Bristol - Hammond B3"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; } // S-V8: validator needs a program name
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& dest) override;
    void setStateInformation(const void* data, int size) override;
    juce::AudioProcessorValueTreeState apvts;
    bj::UiKeys uiKeys{{{"Upper", [] { return 1; }},
                       {"Lower", [] { return 2; }}}}; // P4.7 on-screen keyboards (ch 1 upper, ch 2 lower + pedals)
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
    HammondB3Voice::Params readParams() const;
    float rawParam(const char* id) const { return apvts.getRawParameterValue(id)->load(); }
    float dev(int i) const
    {
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", i);
        return rawParam(id);
    }
    void setDevRaw(int device, float raw);
    void inputNoteOn(int manual, int note, float velocity);
    void inputNoteOff(int manual, int note);
    void allNotesOff(bool soundOff);
    void programChange(int program);
    void renderSegment(juce::AudioBuffer<float>& buffer, int start, int num);

    HammondB3Voice voice_;
    double sampleRate_ = 44100.0;
    std::atomic<float> pitchWheel_{0.0f};
    std::atomic<float> modWheel_{0.5f};
    std::atomic<float> footPedal_{1.0f};
    std::atomic<bool> panic_{false};
    bool sustainPedal_[2] = {false, false};
    struct HeldNote
    {
        int manual;
        int input;
        float velocity;
        bool released = false;
    };
    std::vector<HeldNote> held_;
    struct GuiNote
    {
        int manual;
        int note;
        bool on;
    };
    std::mutex guiMutex_;
    std::vector<GuiNote> guiNotes_;
    std::vector<float> outLBuf_, outRBuf_;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HammondB3Processor)
};
