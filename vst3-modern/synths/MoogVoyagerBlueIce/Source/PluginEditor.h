/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "BrightonBridge.h"

// The editor is a window onto the real Brighton framebuffer: it paints
// what libbrighton rendered (817x472, the voyagerApp window size) and
// injects mouse events into Brighton. No JUCE widgets replace
// Brighton devices.
class VoyagerBlueIceEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit VoyagerBlueIceEditor(VoyagerBlueIceProcessor& p);
    ~VoyagerBlueIceEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    void mouseDown(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseMove(const juce::MouseEvent& e) override;

private:
    void timerCallback() override;
    juce::Point<int> toBrighton(juce::Point<float> pos) const;
    juce::Point<int> targetSize() const;
    void applyPendingResize(bool now);
    void syncParamsToGui();

    VoyagerBlueIceProcessor& processor_;
    void* brightonWin_ = nullptr;
    // Brighton keyboard keys latch (toggle on press, release ignored
    // in libbrighton). In a plugin that reads as a stuck note, so the
    // editor makes the panel keyboard momentary: mouse-up re-presses
    // the same key to toggle it off .
    juce::Point<int> pressPoint_{0, 0};
    bool pressWasKeyboard_ = false;
    juce::Image frame_;
    // G29: Brighton renders at the editor's physical pixel size; the timer applies a new size once it has
    // been stable for kResizeSettleMs (a re-render takes ~50 ms at 2x), the old frame is stretched meanwhile.
    static constexpr int kResizeSettleMs = 120;
    juce::uint32 pendingSince_ = 0;
    std::map<juce::String, float> lastSynced_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VoyagerBlueIceEditor)
};
