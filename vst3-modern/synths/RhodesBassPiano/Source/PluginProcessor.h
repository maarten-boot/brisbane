/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "BjPresets.h"
#include "BjRadio.h"
#include "BjSchematic.h"
bj::schematic::Diagram brisbaneSchematic(); // PluginEditor.cpp (P4.7 S-V20)
#include "BjUiKeys.h"
#include "../voice/voices/rhodes_bass_voice.h"
#include "BrightonBridge.h"
#include <atomic>
#include <mutex>
#include <vector>

// Bristol - Rhodes Bass Piano (Brighton Rhodes Bass GUI)
// JUCE VST3. Voice: RhodesBassVoice (bristoldx.c DX port:
// rBassInit sets synthtype 3 = BRISTOL_DX, so 6 DX operators,
// algorithm 3, NO chorus effect, 32 voices; see
// rhodes_bass_voice.h). GUI: real Brighton
// (brightonRhodesBass.c, 290x200, Opts/Mods/Mem/Keyboard
// panels, transpose 48, 2-octave keyboard). The panel-switch
// rocker is commented out in brightonRhodesBass.c, so the
// Opts (programme buttons) and Mem panels stay withdrawn
// exactly as in Bristol; programmes are selected through the
// host parameters / memory recall. Params: panel devices
// 0..9 (8 programme buttons, Bass, Volume; defaults =
// rBassConfigure startup, programme 1 sounding). Memory: 1000
// slots x 9 devices (ACTIVE_DEVS quirk: Volume not stored),
// no Bristol panel factory memories; DX programmes
// rhodes1000..1007 are the 8 programme buttons; host MIDI
// program change sets location and recalls the slot (empty
// slot = FRE, nothing changes); slots persist in host state.
// Pitch wheel bends +-2 semitones (engine default; programme
// load sends no 126/99). Bass knob and host CC1 both write
// contcontroller[1].
std::vector<bj::PresetMapEntry> brisbanePresetMap(); // PluginEditor.cpp (P4.7)

class RhodesBassProcessor : public juce::AudioProcessor, public bj::SwitchParams
{
public:
    RhodesBassProcessor();
    ~RhodesBassProcessor() override = default;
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
    const juce::String getName() const override { return "Bristol - Rhodes Bass Piano"; }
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
    RhodesBassVoice::Params readParams();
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

    RhodesBassVoice voice_;
    double sampleRate_ = 44100.0;
    std::atomic<float> pitchWheel_{0.0f};
    std::atomic<float> modWheel_{0.5f}; // contcontroller[1] init
    float lastBass_ = 0.5f;
    // Stateful engine programme/volume (programme dispatch
    // loads + sends volume full; Volume knob dispatch writes
    // engine volume). lastProgBtn_ = startup button state.
    int engineProgramme_ = 0;
    float engineVolume_ = 1.0f;
    float lastProgBtn_[8] = {1, 0, 0, 0, 0, 0, 0, 0};
    float lastVolumeKnob_ = 1.0f;
    bool suppressProgramme_ = false;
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
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RhodesBassProcessor)
};
