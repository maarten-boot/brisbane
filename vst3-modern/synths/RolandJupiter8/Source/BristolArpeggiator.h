/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
#pragma once
#include <algorithm>
#include <vector>

// Bristol arpeggiator (arpeggiator.c) sequence generation.
//
// Panel/Bristol direction values (bristolarpeggiation.h):
//   0 = down, 1 = up/down, 2 = up, 3 = random
// Range panel value 0..3 means span = value + 1 octaves
// (arpeggiator.c: span = tval + 1).
// Rate panel value 0..1: rateSamples = 2000 + (1-value)*samplerate.
namespace bristolarp {
inline std::vector<int> buildSequence(std::vector<int> heldNotes, int direction, int range)
{
    // Bristol keeps the arp list in press order, not key order
    // (arpeggiator.c: "ordered by time not by key id"); direction
    // steps through that list. Dedupe preserving press order.
    std::vector<int> uniq;
    for (int n : heldNotes)
    {
        if (std::find(uniq.begin(), uniq.end(), n) == uniq.end())
        {
            uniq.push_back(n);
        }
    }
    heldNotes = uniq;
    if (heldNotes.empty())
    {
        return {};
    }

    const int span = std::max(1, std::min(4, range + 1));
    std::vector<int> expanded;
    for (int octave = 0; octave < span; ++octave)
    {
        for (int note : heldNotes)
        {
            const int n = note + octave * 12;
            if (n >= 0 && n <= 127)
            {
                expanded.push_back(n);
            }
        }
    }
    if (expanded.empty())
    {
        return {};
    }

    if (direction == 0) // down
    {
        std::reverse(expanded.begin(), expanded.end());
        return expanded;
    }
    if (direction == 1 && expanded.size() > 2) // up/down, no endpoint repeat
    {
        std::vector<int> seq = expanded;
        for (int i = (int) expanded.size() - 2; i >= 1; --i)
        {
            seq.push_back(expanded[(size_t) i]);
        }
        return seq;
    }
    if (direction == 3 && expanded.size() > 1) // random
    {
        // Deterministic shuffle (fixed seed) so the pattern is
        // stable across blocks while the same notes are held;
        // Bristol picks a random step each tick.
        std::vector<int> seq = expanded;
        unsigned state = 0x2545F491u;
        for (int i = (int) seq.size() - 1; i > 0; --i)
        {
            state = state * 1664525u + 1013904223u;
            const int j = (int) ((state >> 16) % (unsigned) (i + 1));
            std::swap(seq[(size_t) i], seq[(size_t) j]);
        }
        return seq;
    }
    return expanded; // up
}

inline int rateSamples(float rate01, double sampleRate)
{
    const float v = std::max(0.0f, std::min(1.0f, rate01));
    const double sr = sampleRate > 0.0 ? sampleRate : 44100.0;
    return std::max(64, (int) (2000.0 + (1.0 - (double) v) * sr));
}
} // namespace bristolarp
