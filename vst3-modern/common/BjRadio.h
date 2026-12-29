#pragma once
// Radio groups (S-V21, user 2026-12-29): a set of 0/1 host parameters of which the panel keeps exactly one on
// (Bristol's "memory buttons", e.g. the SID's Mono/Poly1/Poly2/Arpeg1/Arpeg2). The Simple view (BjSimpleView.h)
// shows each group as one dropdown in place of its first member; choosing an item sets that parameter to 1 and the
// others to 0. Parameter ids, ranges and saved states are unchanged.
// A processor lists its groups by also deriving from bj::RadioGroups.

#include <JuceHeader.h>

#include <vector>

namespace bj {
struct RadioGroup
{
    juce::String label;         // the dropdown's name in the Simple view
    juce::StringArray paramIds; // the members, in the dropdown's order
    juce::StringArray items;    // one text per member
};

struct RadioGroups
{
    virtual ~RadioGroups() = default;
    virtual std::vector<RadioGroup> radioGroups() const = 0;
};
// On/Off buttons (S-V21, user 2026-12-29): host parameters with a continuous 0..1 range that drive a two-state
// panel button. The Simple view shows them as On/Off buttons like the 0/1 parameters; ids, ranges, states unchanged.
// A synth lists them (its device tables + bjAppIsSwitch, vst3-modern/brighton/bj_controls.c).
struct SwitchParams
{
    virtual ~SwitchParams() = default;
    virtual juce::StringArray switchParams() const = 0;
};
} // namespace bj
