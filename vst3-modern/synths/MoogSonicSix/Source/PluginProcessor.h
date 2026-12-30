/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "BjPresets.h"
#include "BjRadio.h"
#include "BjSchematic.h"
bj::schematic::Diagram brisbaneSchematic(); // PluginEditor.cpp (P4.7 S-V20)
#include "BjUiKeys.h"
#include "../voice/voices/sonic6_voice.h"
#include "../voice/engines/BristolReverb.h"
#include "BrightonBridge.h"
#include <atomic>
#include <mutex>
#include <vector>

// Bristol - Moog Sonic Six (Brighton Sonic6 GUI) JUCE VST3.
// Voice: Sonic6Voice (bristolsonic6.c port, dual LFO X/Y,
// ringmod, direct outputs, reverb effect). GUI: real Brighton
// (brightonSonic6.c, 900x520, 4-octave keyboard + mods).
// Monophonic (sonic6App emulate.voices = 1), last-note
// priority; OscA no glide, OscB glides (value^2 * 5 s),
// gtune +-1 semitone (Global device 60). Params: devices
// 0..59 (defaults sonic616.mem clamped) + glide/volume/global.
std::vector<bj::PresetMapEntry> brisbanePresetMap(); // PluginEditor.cpp (P4.7)

class Sonic6Processor : public juce::AudioProcessor, public bj::SwitchParams
{
public:
    Sonic6Processor();
    ~Sonic6Processor() override = default;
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
    const juce::String getName() const override { return "Bristol - Moog Sonic Six"; }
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
    Sonic6Voice::Params readParams() const;
    float rawParam(const char* id) const { return apvts.getRawParameterValue(id)->load(); }
    float dev(int i) const
    {
        char id[8];
        std::snprintf(id, sizeof(id), "d%d", i);
        return rawParam(id);
    }
    void setDevRaw(int device, float raw);
    void setNamedRaw(const char* id, float raw);
    void inputNoteOn(int note, float velocity);
    void inputNoteOff(int note);
    void allNotesOff(bool soundOff);
    void renderSegment(juce::AudioBuffer<float>& buffer, int start, int num);

    Sonic6Voice voice_;
    BristolReverb reverb_;
    int note_ = -1;
    bool gate_ = false;
    bool active_ = false;
    bool triggerPending_ = false;
    float velocity_ = 1.0f;
    float currentPitch_ = 0.5f;
    float glideStep_ = 0.0f;
    double sampleRate_ = 44100.0;
    std::atomic<float> pitchWheel_{0.0f};
    std::atomic<float> modWheel_{12.0f / 127.0f}; // configure mod 0.1 -> CC 12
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
    std::vector<float> gateBuf_, trigBuf_, pitchBuf_, glideBuf_;
    std::vector<float> outLBuf_, outRBuf_;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Sonic6Processor)
};
