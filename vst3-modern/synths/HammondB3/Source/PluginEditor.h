/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "BrightonBridge.h"

// The editor is a window onto the real Brighton framebuffer: it paints
// what libbrighton rendered (765x400, the hammondB3App window size) and
// injects mouse events into Brighton. No JUCE widgets replace
// Brighton devices.
class HammondB3Editor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit HammondB3Editor(HammondB3Processor& p);
    ~HammondB3Editor() override;

    void paint(juce::Graphics& g) override;
    void resized() override {}

    void mouseDown(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseMove(const juce::MouseEvent& e) override;

private:
    void timerCallback() override;
    juce::Point<int> toBrighton(juce::Point<float> pos) const;
    void syncParamsToGui();

    HammondB3Processor& processor_;
    void* brightonWin_ = nullptr;
    juce::Image frame_;
    std::map<juce::String, float> lastSynced_;
    juce::Point<int> pressPoint_;
    bool pressWasKeyboard_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HammondB3Editor)
};
