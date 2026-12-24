// BjKeyboardPanel.h — Brisbane P4.7 (Spec S-V19): one or two on-screen keyboards under the Simple view,
// collapsible like LMW's: a bar with a Hide / Show keyboard button; open, one 61-key strip (C2..C7) per manual of the
// original, the upper one on top, each with its name and MIDI channel. Black and white keys, pressed keys in
// the palette's grey; no computer-keyboard playing (Tab keeps moving between the controls).
// Part of Brisbane (GPLv3); see ../../CREDITS.
#pragma once

#include <JuceHeader.h>
#include <memory>
#include <vector>

#include "BjContrast.h"
#include "BjUiKeys.h"

namespace bj {

class KeyboardPanel : public juce::Component, private juce::Timer
{
public:
    static constexpr int kBarH = 26, kKeysH = 76, kNameW = 64, kLow = 36, kHigh = 96;

    explicit KeyboardPanel(UiKeys& keys) : keys_(keys)
    {
        toggle_.setClickingTogglesState(false);
        toggle_.setTooltip("Show or hide the keyboard");
        toggle_.onClick = [this] {
            setOpen(!open_);
            if (onToggle)
            {
                onToggle(open_);
            }
        };
        addAndMakeVisible(toggle_);
        for (auto& m : keys_.manuals)
        {
            auto s = std::make_unique<Strip>(keys_.state);
            s->name = m.name;
            s->kb.setAvailableRange(kLow, kHigh);
            s->kb.setScrollButtonsVisible(false);
            s->kb.setOctaveForMiddleC(4); // note 60 = C4, so the strip reads C2..C7
            s->kb.setWantsKeyboardFocus(false);
            s->kb.setKeyPressBaseOctave(0);
            s->kb.clearKeyMappings(); // no QWERTY playing (decided by default, see Plan)
            s->kb.setTitle(m.name.isEmpty() ? juce::String("Keyboard") : m.name + " keyboard");
            addChildComponent(s->kb);
            strips_.push_back(std::move(s));
        }
        refreshChannels();
        setOpen(true);
        startTimerHz(4);
    }

    std::function<void(bool)> onToggle;

    bool isOpen() const { return open_; }
    void setOpen(bool o)
    {
        open_ = o;
        toggle_.setButtonText(o ? "Hide keyboard" : "Show keyboard");
        for (auto& s : strips_)
        {
            s->kb.setVisible(o);
        }
        resized();
        repaint();
    }
    int preferredHeight() const { return kBarH + (open_ ? (int) strips_.size() * kKeysH + 4 : 0); }
    int manuals() const { return (int) strips_.size(); }

    void setPalette(const Palette& p)
    {
        palette_ = p;
        for (auto& s : strips_)
        {
            auto& kb = s->kb;
            kb.setColour(juce::MidiKeyboardComponent::whiteNoteColourId, p.bg);
            kb.setColour(juce::MidiKeyboardComponent::blackNoteColourId, p.text);
            kb.setColour(juce::MidiKeyboardComponent::keySeparatorLineColourId, p.text);
            kb.setColour(juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, p.accent.withAlpha(0.35f));
            kb.setColour(juce::MidiKeyboardComponent::keyDownOverlayColourId, p.accent);
            kb.setColour(juce::MidiKeyboardComponent::textLabelColourId, p.text);
            kb.setColour(juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack);
        }
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(palette_.bg);
        g.setColour(palette_.text);
        g.drawHorizontalLine(0, 0.0f, (float) getWidth());
        if (!open_)
        {
            return;
        }
        g.setFont(juce::Font(13.0f, juce::Font::bold));
        for (auto& s : strips_)
        {
            auto r = s->nameArea;
            g.drawFittedText(s->label, r.reduced(4, 2), juce::Justification::centred, 3);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto bar = r.removeFromTop(kBarH).reduced(6, 2);
        toggle_.setBounds(bar.removeFromLeft(120));
        r.removeFromTop(2);
        for (auto& s : strips_)
        {
            auto row = r.removeFromTop(kKeysH);
            s->nameArea = row.removeFromLeft(kNameW);
            row = row.reduced(2, 2);
            s->kb.setBounds(row);
            const int whites = 36; // C2..C7
            s->kb.setKeyWidth(juce::jmax(6.0f, (float) (row.getWidth() - 1) / (float) whites));
        }
    }

private:
    struct Strip
    {
        explicit Strip(juce::MidiKeyboardState& st) : kb(st, juce::MidiKeyboardComponent::horizontalKeyboard) {}
        juce::MidiKeyboardComponent kb;
        juce::String name, label;
        juce::Rectangle<int> nameArea;
        int channel = 0;
    };

    void timerCallback() override { refreshChannels(); }

    // the Prophet-10's lower manual follows its Dual / Layer mode: read the channel again
    void refreshChannels()
    {
        for (size_t i = 0; i < strips_.size(); ++i)
        {
            auto& s = *strips_[i];
            const int ch = juce::jlimit(1, 16, keys_.manuals[i].channel ? keys_.manuals[i].channel() : 1);
            if (ch == s.channel)
            {
                continue;
            }
            s.channel = ch;
            s.kb.setMidiChannel(ch);
            s.kb.setMidiChannelsToDisplay(1 << (ch - 1));
            s.label = (s.name.isEmpty() ? juce::String() : s.name + "\n") + "ch " + juce::String(ch);
            repaint();
        }
    }

    UiKeys& keys_;
    Palette palette_{4.5};
    bool open_ = true;
    juce::TextButton toggle_;
    std::vector<std::unique_ptr<Strip>> strips_;
};

} // namespace bj
