// BjWindowHooks.h — Brisbane P4.7 (Spec S-V21): what the standalone window and the editor tell each other.
// The editor (bj::EditorHost) is a WindowHooksTarget; the standalone app (BjStandaloneApp.cpp) finds it with a
// dynamic_cast and hands it the hooks. In a DAW nobody sets them: the editor then shows no Options button and asks
// for no window size.
// Part of Brisbane (GPLv3); see ../../CREDITS.
#pragma once

#include <JuceHeader.h>
#include <functional>

#include "BjContrast.h"

namespace bj {

struct WindowHooks
{
    // Linux standalone with the window manager's frame: JUCE's Options items in the header's Options button
    std::function<void(juce::PopupMenu&)> addWindowItems; // ids 1..4 as JUCE's StandaloneFilterWindow
    std::function<void(int)> windowItemChosen;
    // the editor's view wants the work area (Simple, Schematic) or its own size (Classic)
    std::function<void(bool fill)> viewWantsFill;
    // the header's Contrast changed: the app's menus and dialogs follow
    std::function<void(const ContrastSetting&)> contrastChanged;
    std::function<bool()> windowBusy; // a maximise / restore step is still to run (test announce waits)
    // S-V23: the window covers the work area (maximised), and a maximise / restore step of the app is running
    std::function<bool()> windowMaximised;
    std::function<bool()> windowPending;
};

class WindowHooksTarget
{
public:
    virtual ~WindowHooksTarget() = default;
    virtual void setWindowHooks(WindowHooks hooks) = 0;
    virtual juce::Point<int> naturalSize() const = 0;           // the current view's own size (Classic: panel + header)
    virtual juce::Point<int> restoreSize() const { return {}; } // S-V23: size to go back to from maximised, or none
};

} // namespace bj
