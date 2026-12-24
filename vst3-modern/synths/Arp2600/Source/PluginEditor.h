/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "BrightonBridge.h"

// The editor is a window onto the real Brighton framebuffer: it paints
// what libbrighton rendered (886x500, the arp2600App window size) and injects mouse events into
// Brighton. No JUCE widgets replace Brighton devices.
class Arp2600Editor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Arp2600Editor(Arp2600Processor& p);
    ~Arp2600Editor() override;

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

    Arp2600Processor& processor_;
    void* brightonWin_ = nullptr;
    // The Manual Start checkbutton latches (toggle on press,
    // release ignored in libbrighton). In a plugin that reads as
    // a stuck note, so the editor makes it momentary: mouse-up
    // re-presses it to toggle it off.
    juce::Point<int> pressPoint_{0, 0};
    bool pressWasKeyboard_ = false;
    juce::Image frame_;
    std::map<juce::String, float> lastSynced_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Arp2600Editor)
};
