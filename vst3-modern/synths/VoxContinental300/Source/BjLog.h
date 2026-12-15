// BjLog.h — optional stage logging for diagnostic builds.
// Enabled with BJ_ENABLE_LOG (DiagLog variant). Appends timestamped
// lines to %TEMP%\bristol-vox-continental-300-log.txt (Windows) so a host crash
// leaves a trail showing the last stage reached. No-op otherwise.
#pragma once
#include <JuceHeader.h>

#if BJ_ENABLE_LOG
inline void bjLog(const char* stage)
{
    auto file = juce::File::getSpecialLocation(juce::File::tempDirectory)
                    .getChildFile("bristol-vox-continental-300-log.txt");
    file.appendText(juce::Time::getCurrentTime().toString(true, true, true, true)
                    + "  " + stage + "\n");
}
#else
inline void bjLog(const char*) {}
#endif
