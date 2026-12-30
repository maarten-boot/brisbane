/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "BjPresets.h"
#include "BjRadio.h"
#include "BjSchematic.h"
bj::schematic::Diagram brisbaneSchematic(); // PluginEditor.cpp (P4.7 S-V20)
#include "BjUiKeys.h"
#include "../voice/voices/prophet_voice.h"
#include "BrightonBridge.h"
#include <array>
#include <atomic>
#include <mutex>
#include <vector>

// Bristol - Sequential Prophet-10 (Brighton GUI) JUCE VST3.
// Two Prophet engines (bristolprophet.c, the Prophet-5 voice) as
// upper/lower manuals, exactly as brightonProphet10.c drives them:
// one shared Brighton panel edits the selected manual
// (PANEL_SWITCH, Upper/Lower buttons), dispatch routes by sid
// (5 upper / 10 lower). Modes (pro10DLP): Dual = separate MIDI
// channels (upper base, lower base+1), 5+5 voices; Layer = same
// channel, 5+5; Poly (third button) = upper 10 voices, lower
// lowkey 127. Master volume/balance (pro10Balance) and layer
// tuning + master tune (pro10Tune) combine per Bristol formulas;
// layer panning is operateProphetPostops pan. Arpeggiator /
// sequencer / chord per layer (controller 64, arpeggiator.c
// semantics). A-440: Bristol audioEngine a440() sine. Release
// button: BRISTOL_ALL_NOTES_OFF. Retune: multiTune() in the panel
// file resets layer/Osc B tuning through normal dispatch.
std::vector<bj::PresetMapEntry> brisbanePresetMap(); // PluginEditor.cpp (P4.7)
void brisbanePresetExtra(const float* slot, const std::function<void(const char*, float)>& set); // PluginEditor.cpp

class Prophet10Processor : public juce::AudioProcessor, public bj::SwitchParams
{
public:
    Prophet10Processor();
    ~Prophet10Processor() override = default;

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

    const juce::String getName() const override { return "Bristol - Sequential Prophet-10"; }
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
    bj::UiKeys uiKeys{
        {{"Upper", [this] { return upperChannel_ + 1; }},
         {"Lower", [this] { return lowerChannel_ + 1; }}}}; // P4.7 on-screen keyboards (follow Dual/Layer)
    bj::Presets presets{apvts,
                        {bjMemoryEnsureSeeded,
                         bjMemoryExport,
                         bjMemoryLoadViaPanel,
                         BJ_MEMORY_SLOTS,
                         BJ_MEMORY_ACTIVE,
                         brisbanePresetMap,
                         bjMemoryDeviceOf,
                         brisbanePresetExtra,
                         {"mode"}},
                        bjMemoryImport,
                        bjMemoryLastLoad}; // P4.7 presets, G45 Save as

    // Brighton dispatch seam: chan is BJ_SID_UPPER/BJ_SID_LOWER for
    // panel devices, or the manual MIDI channel for keyboard/mod.
    void handleBrightonMsg(int controller, int oper, int value, int chan);
    bool syncingToGui = false;
    void requestPanic() { panic_.store(true); }
    // Editor host->GUI mode sync: update channel/lowkey routing to
    // match the mode parameter before clicking the mode button in
    // Brighton (whose dispatch is suppressed while syncing).
    void applyGuiMode(int mode);

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    ProphetVoice::Params readParams(int layer) const;
    float rawParam(const char* id) const { return apvts.getRawParameterValue(id)->load(); }
    float rawLayer(int layer, const char* base) const
    {
        return rawParam(((layer == 0 ? "u_" : "l_") + juce::String(base)).toRawUTF8());
    }
    int mode() const { return (int) rawParam("mode"); }
    int appliedMode_ = -1; // P4.7: routing follows the mode parameter without the panel (processBlock)
    int voiceLimit(int layer) const { return (layer == 0 && mode() == 2) ? 10 : 5; }

    struct Voice
    {
        ProphetVoice voice;
        int note = -1; // sounding/last note, kept through release
        bool gate = false;
        bool active = false;
        bool triggerPending = false;
        float velocity = 1.0f;
        float currentPitch = 0.5f; // normalized, for glide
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
        std::array<Voice, 10> voices; // upper uses 10 in Poly mode
        ProphetGlobal global;
        std::vector<HeldNote> held;
        bool sustainPedal = false;
        float pitchWheel = 0.0f; // -1..1, range +-2 st
        float modWheel = 0.5f;   // CC1, Bristol default 0.5
        // Arpeggiator / sequencer / chord (arpeggiator.c).
        // Defaults from pro10Configure panel-4 paramChanges:
        // direction down, range 2 octaves, env trigger on.
        bool arpOn = false;
        bool seqOn = false;
        bool seqLearn = false;
        bool chordOn = false;
        bool chordLearn = false;
        bool arpTrigger = true;
        int arpDir = 0;   // 0 down / 1 up-down / 2 up
        int arpRange = 1; // span = range + 1 octaves
        float arpRate = 0.0f;
        std::vector<int> seqOffsets{0, 4, 7, 12, 16}; // Bristol init
        std::vector<int> chordOffsets{0, 4, 7, 12};   // Bristol init
        std::vector<int> learnBuf;
        int learnFirst = 0;
        int stepIndex = 0;
        int countdown = 0;
        int currentStepNote = -1;
        float stepVelocity = 0.9f;
    };
    std::array<Layer, 2> layers_; // 0 upper, 1 lower
    int ageCounter_ = 0;
    double sampleRate_ = 44100.0;
    double a440Phase_ = 0.0;
    int baseChannel_ = 0; // upper manual MIDI channel (0-based)
    int upperChannel_ = 0;
    int lowerChannel_ = 1;               // Dual default
    int lowerLowkey_ = 0;                // 127 in Poly mode (pro10DLP)
    float lastGain_[2] = {-1.0f, -1.0f}; // pro10Balance pair

    std::atomic<bool> panic_{false};

    void voiceNoteOn(int layer, int note, float velocity);
    void voiceNoteOff(int layer, int note);
    void layerNoteOn(int layer, int note, float velocity);
    void layerNoteOff(int layer, int note);
    void inputNoteOn(int note, float velocity, int channel);
    void inputNoteOff(int note, int channel);
    void releaseHeldNotes(int layer);
    void allNotesOff(int layer, bool soundOff); // layer -1 = both
    std::vector<int> layersForChannel(int channel) const;
    void stepArpSeq(int layer);
    void stopStep(int layer);
    int rateSamples(int layer) const;
    void renderSegment(juce::AudioBuffer<float>& buffer, int start, int num);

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

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Prophet10Processor)
};
