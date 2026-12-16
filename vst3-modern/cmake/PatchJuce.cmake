# Brisbane P3.6: source fixes for JUCE 7.0.12, applied at configure time to
# the JUCE tree in use (FetchContent download or FETCHCONTENT_SOURCE_DIR_JUCE).
# Idempotent; same source on every platform.
#
# 1. juce_AudioPluginInstance.h: the template constructor taking
#    `const short[numLayouts][2]` forwards to an AudioProcessor constructor
#    that does not exist. gcc accepts the dead template, clang 23 (llvm-mingw)
#    rejects it. Removed, as the porter did (README "JUCE-side compat fixes").
function(brisbane_patch_juce juce_dir)
    set(_f "${juce_dir}/modules/juce_audio_processors/processors/juce_AudioPluginInstance.h")
    if(NOT EXISTS "${_f}")
        message(FATAL_ERROR "brisbane_patch_juce: no ${_f}")
    endif()
    file(READ "${_f}" _txt)
    set(_old "    template <size_t numLayouts>\n    AudioPluginInstance (const short channelLayoutList[numLayouts][2]) : AudioProcessor (channelLayoutList) {}\n")
    set(_new "    // Brisbane: removed the template constructor from const short[numLayouts][2] (no matching AudioProcessor constructor; clang 23 rejects it)\n")
    string(FIND "${_txt}" "${_old}" _at)
    if(_at GREATER -1)
        string(REPLACE "${_old}" "${_new}" _txt "${_txt}")
        file(WRITE "${_f}" "${_txt}")
        message(STATUS "Brisbane: patched ${_f}")
    else()
        string(FIND "${_txt}" "${_new}" _done)
        if(_done EQUAL -1)
            message(FATAL_ERROR "brisbane_patch_juce: unexpected content in ${_f}")
        endif()
    endif()
endfunction()
