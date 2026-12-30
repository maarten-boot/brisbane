/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "BjPresets.h"
#include "BjRadio.h"
#include "BjSchematic.h"
bj::schematic::Diagram brisbaneSchematic(); // PluginEditor.cpp (P4.7 S-V20)
#include "BjUiKeys.h"
#include "../voice/voices/juno_voice.h"
#include "BrightonBridge.h"
#include "BristolChorus.h"
#include <array>
#include <atomic>
#include <vector>
#include <mutex>

// Bristol Juno (Brighton GUI) JUCE VST3.
// Voice core: JunoVoice (Bristol Juno port).
// GUI: real Brighton code (see BrightonBackend.c / BrightonShim.c).
// Chorus: one global stereo Bristol Dimension effect after the mix.
// Arpeggiator: Bristol panel controls (controller 64).
std::vector<bj::PresetMapEntry> brisbanePresetMap(); // PluginEditor.cpp (P4.7)

class JunoProcessor : public juce::AudioProcessor, public bj::SwitchParams
{
public:
    JunoProcessor();
    ~JunoProcessor() override = default;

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

    const juce::String getName() const override { return "Bristol Juno"; }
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

    // Called on the message thread from Brighton device callbacks
    // (bristolMidiSendMsg seam). Maps Bristol controller/operator/value
    // to APVTS parameters and GUI keyboard notes.
    void handleBrightonMsg(int controller, int oper, int value);
    // Set while the editor pushes APVTS values into Brighton, so the
    // resulting device callbacks don't feed back.
    bool syncingToGui = false;
    // Editor close / panic: next processBlock silences everything.
    void requestPanic() { panic_.store(true); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    JunoVoice::Params readParams() const;
    float rawParam(const char* id) const { return apvts.getRawParameterValue(id)->load(); }
    bool arpEnabled() const { return rawParam("arpOn") > 0.5f; }
    bool powerOn() const { return rawParam("power") > 0.5f; }

    // Held-note layer (host MIDI + Brighton keyboard share this).
    // input = note as received; sounding = input + transpose offset
    // captured at note-on, so changing Transpose while holding can
    // never orphan a note-off (stuck note, fix round 3).
    void inputNoteOn(int note, float velocity);
    void inputNoteOff(int note);
    void releaseHeldNotes(); // hold/sustain pedal let go
    void allNotesOff(bool soundOff);
    void rebuildArpSequence();
    void arpStep();
    void startArpNote(int note, float velocity);
    void stopArpVoice();

    // Voice allocation. A voice keeps its sounding note through
    // release: noteOff only drops the gate, never the pitch.
    void voiceNoteOn(int note, float velocity);
    void voiceNoteOff(int note);
    void renderSegment(juce::AudioBuffer<float>& buffer, int start, int num);

    struct Voice
    {
        JunoVoice voice;
        int note = -1; // sounding/last note, kept in release
        bool gate = false;
        bool active = false; // allocated (sounding or releasing)
        bool triggerPending = false;
        int gatePulse = 0; // samples of forced-low gate (arp retrigger)
        float velocity = 1.0f;
        float currentPitch = 0.5f; // normalized, for glide
        float glideStep = 0.0f;    // normalized pitch units/sample
        uint64_t age = 0;
    };
    static constexpr int kNumVoices = 6; // Juno-106 polyphony
    std::array<Voice, kNumVoices> voices_;
    uint64_t ageCounter_ = 0;
    double sampleRate_ = 44100.0;

    // Wheels are written on the message thread (Brighton panel) and
    // the audio thread (host MIDI), read on the audio thread.
    std::atomic<float> pitchWheel_{0.0f}; // -1..1
    std::atomic<float> modWheel_{0.5f};   // 0..1, Bristol default 0.5
    std::atomic<bool> panic_{false};
    int transposeOffset_ = 0; // panel Transpose button: -12/0/+12
    bool hold_ = false;
    bool sustainPedal_ = false;
    bool powerWasOn_ = true;

    struct HeldNote
    {
        int input;
        int sounding;
        float velocity;
        bool released = false; // key up, kept by hold/sustain
    };
    std::vector<HeldNote> held_;
    std::vector<int> arpSequence_;
    size_t arpIndex_ = 0;
    int arpCountdown_ = 0;
    int arpCurrentNote_ = -1;
    bool arpWasOn_ = false;

    BristolChorus chorus_;

    struct GuiNote
    {
        int note;
        bool on;
    };
    std::mutex guiMutex_;
    std::vector<GuiNote> guiNotes_;

    std::vector<float> gateBuf_, trigBuf_, pitchBuf_, monoBuf_, mixBuf_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(JunoProcessor)
};
