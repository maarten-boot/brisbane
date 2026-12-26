/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "BrightonBridge.h"
#include <array>

// The editor is a window onto the real Brighton framebuffer: it
// paints what libbrighton rendered (965x720, the mixApp window
// size) and injects mouse events into Brighton. No JUCE widgets
// replace Brighton devices. Host parameters sync into the panel
// (radio groups via the selected button only, as Bristol's
// doLoadMixerMemory does); the function-panel VU device is fed
// from the processor peak level.
class MixerEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MixerEditor(MixerProcessor& p);
    ~MixerEditor() override;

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

    MixerProcessor& processor_;
    void* brightonWin_ = nullptr;
    juce::Image frame_;
    // G29: Brighton renders at the editor's physical pixel size; the timer applies a new size once it has
    // been stable for kResizeSettleMs (a re-render takes ~50 ms at 2x), the old frame is stretched meanwhile.
    static constexpr int kResizeSettleMs = 120;
    juce::uint32 pendingSince_ = 0;
    std::array<float, MixerVoice::kDevices> lastSynced_;
    bool syncedOnce_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MixerEditor)
};
