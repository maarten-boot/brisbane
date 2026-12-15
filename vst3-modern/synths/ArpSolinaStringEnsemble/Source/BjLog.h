/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history. */
// BjLog.h — optional stage logging for diagnostic builds.
// Enabled with BJ_ENABLE_LOG (DiagLog variant). Appends timestamped
// lines to <cache>/bristol-arp-solina-string-ensemble-log.txt so a host crash
// leaves a trail showing the last stage reached. No-op otherwise.
#pragma once
#include <JuceHeader.h>
#include "BjPaths.h" // Brisbane P3.4: <cache> = bjCacheRoot()

#if BJ_ENABLE_LOG
inline void bjLog(const char* stage)
{
    auto file = bjCacheRoot()
                    .getChildFile("bristol-arp-solina-string-ensemble-log.txt");
    file.appendText(juce::Time::getCurrentTime().toString(true, true, true, true)
                    + "  " + stage + "\n");
}
#else
inline void bjLog(const char*) {}
#endif
