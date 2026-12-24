// BjUiKeys.h — Brisbane P4.7 (Spec S-V19): the on-screen keyboard's notes for a processor.
// Each instrument processor holds one `bj::UiKeys uiKeys` and calls `uiKeys.merge(midi, numSamples)` first in
// processBlock: notes played on the Simple view's keyboard join the host's MIDI there (and host notes light up
// the keys). `manuals` lists the keyboards top to bottom with their MIDI channel (1-based), as the original:
// two for HammondB3, VoxContinental300 and SequentialProphet10, one for the rest.
// Part of Brisbane (GPLv3); see ../../CREDITS.
#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <functional>
#include <vector>

namespace bj {

struct Manual
{
    juce::String name;            // "Upper", "Lower"; empty for a single keyboard
    std::function<int()> channel; // 1..16, read again while the keyboard is shown
};

struct UiKeys
{
    UiKeys() : manuals{{juce::String(), [] { return 1; }}} {}
    explicit UiKeys(std::vector<Manual> m) : manuals(std::move(m)) {}

    void merge(juce::MidiBuffer& midi, int numSamples)
    {
        state.processNextMidiBuffer(midi, 0, numSamples, true);
        int n = 0;
        for (const auto m : midi)
        {
            n += m.getMessage().isNoteOn() ? 1 : 0;
        }
        if (n)
        {
            noteOns.fetch_add(n, std::memory_order_relaxed);
        }
    }

    juce::MidiKeyboardState state;
    std::atomic<int> noteOns{0}; // note-ons that reached processBlock (T-V45 keyboard selftest)
    std::vector<Manual> manuals;
};

} // namespace bj
