// BjPaths.h — Brisbane P3.4 (Spec S-V5): where a plugin writes its extracted
// Brighton bitmaps, memories and DiagLog file. Shared by all synths.
//   Linux/BSD: $XDG_CACHE_HOME/brisbane (absolute only), else ~/.cache/brisbane
//   macOS:     ~/Library/Caches/brisbane
//   Windows:   %TEMP%, unchanged from the delivered port
// Part of Brisbane (GPLv3); see ../../CREDITS.
#pragma once
#include <JuceHeader.h>

inline juce::File bjCacheRoot()
{
#if JUCE_WINDOWS
    return juce::File::getSpecialLocation(juce::File::tempDirectory);
#else
#if JUCE_MAC
    auto base = juce::File("~/Library/Caches");
#else
    auto base = juce::File("~/.cache");
    auto xdg = juce::SystemStats::getEnvironmentVariable("XDG_CACHE_HOME", {});
    if (juce::File::isAbsolutePath(xdg))
    {
        base = juce::File(xdg);
    }
#endif
    auto root = base.getChildFile("brisbane");
    root.createDirectory();
    return root;
#endif
}
