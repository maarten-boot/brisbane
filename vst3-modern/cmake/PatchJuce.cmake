# Brisbane P3.6: source fixes for JUCE 7.0.12, applied at configure time to
# the JUCE tree in use (FetchContent download or FETCHCONTENT_SOURCE_DIR_JUCE).
# Idempotent; same source on every platform.
#
# 1. juce_AudioPluginInstance.h: the template constructor taking
#    `const short[numLayouts][2]` forwards to an AudioProcessor constructor
#    that does not exist. gcc accepts the dead template, clang 23 (llvm-mingw)
#    rejects it. Removed, as the porter did (README "JUCE-side compat fixes").
# 2. juce_Windowing_linux.cpp (G29): JUCE reads X events only when the X socket
#    is readable. A round trip (XSync, XGetGeometry, ...) can move events into
#    Xlib's own queue, where they wait for the next X input: after a window
#    resize the editor kept its old size and picture until the mouse moved
#    (Xvfb + xfwm4, about 1 in 4 runs once Brighton re-rendered at the new
#    size). Each vblank tick now dispatches events Xlib has already queued.

# Replace _old by _new in _f once; fine if _new is already there (idempotent).
function(_brisbane_patch_one _f _old _new)
    if(NOT EXISTS "${_f}")
        message(FATAL_ERROR "brisbane_patch_juce: no ${_f}")
    endif()
    file(READ "${_f}" _txt)
    string(FIND "${_txt}" "${_new}" _done)
    if(_done GREATER -1)
        return()
    endif()
    string(FIND "${_txt}" "${_old}" _at)
    if(_at EQUAL -1)
        message(FATAL_ERROR "brisbane_patch_juce: unexpected content in ${_f}")
    endif()
    string(REPLACE "${_old}" "${_new}" _txt "${_txt}")
    file(WRITE "${_f}" "${_txt}")
    message(STATUS "Brisbane: patched ${_f}")
endfunction()

function(brisbane_patch_juce juce_dir)
    _brisbane_patch_one("${juce_dir}/modules/juce_audio_processors/processors/juce_AudioPluginInstance.h"
        "    template <size_t numLayouts>\n    AudioPluginInstance (const short channelLayoutList[numLayouts][2]) : AudioProcessor (channelLayoutList) {}\n"
        "    // Brisbane: removed the template constructor from const short[numLayouts][2] (no matching AudioProcessor constructor; clang 23 rejects it)\n")

    set(_w "${juce_dir}/modules/juce_gui_basics/native/juce_Windowing_linux.cpp")
    _brisbane_patch_one("${_w}"
        "    void onVBlank()\n    {\n        vBlankListeners.call"
        "    void onVBlank()\n    {\n        // Brisbane G29: dispatch X events that a round trip left in Xlib's queue (the socket is not readable for them)\n        if (auto* d = XWindowSystem::getInstance()->getDisplay())\n        {\n            int queued = 0;\n            {\n                XWindowSystemUtilities::ScopedXLock xLock;\n                queued = X11Symbols::getInstance()->xEventsQueued (d, QueuedAlready);\n            }\n\n            if (queued > 0)\n                LinuxEventLoopInternal::invokeEventLoopCallbackForFd (X11Symbols::getInstance()->xConnectionNumber (d));\n        }\n\n        vBlankListeners.call")
    _brisbane_patch_one("${_w}"
        "namespace juce\n{\n"
        "#include <juce_events/native/juce_EventLoopInternal_linux.h> // Brisbane G29\n\nnamespace juce\n{\n")
endfunction()
