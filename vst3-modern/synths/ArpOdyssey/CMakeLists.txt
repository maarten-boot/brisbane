# Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history.
# Brisbane P3.2: added by ../../CMakeLists.txt; project(), C++ standard and build type come from there.

# Brisbane: JUCE comes from the top-level vst3-modern/CMakeLists.txt.
if(NOT COMMAND juce_add_plugin)
    message(FATAL_ERROR "Configure from vst3-modern/ (top level); it provides JUCE 7.0.12.")
endif()

# --- Brighton GUI (Bristol 0.60.11, GPL) ---
# Brisbane P3.2: libbrighton + libbvg come from the shared library in
# vst3-modern/brighton (modernised Bristol tree); only the panel and the
# porter's platform layer are built here: Source/BrightonBackend.c replaces
# libbrightonX11, Source/BrightonShim.c replaces the brighton.c app layer.
brisbane_add_brighton(BristolArpOdyssey
    PANELS brightonOdyssey.c
)

# --- Odyssey voice core (Bristol Odyssey port) ---
file(GLOB VOICE_SOURCES voice/voices/*.cpp voice/engines/*.cpp)

# --- Brighton bitmaps embedded for extraction at editor creation ---
file(GLOB_RECURSE BITMAP_FILES bitmaps/*.xpm)
juce_add_binary_data(BristolArpOdyssey_Bitmaps SOURCES ${BITMAP_FILES})

# Variant options (diagnostic builds):
#   -DBristolArpOdyssey_PRODUCT_NAME="Bristol - ARP Odyssey DiagNoGUI" -DBristolArpOdyssey_PLUGIN_CODE=BsN2 -DBJ_NO_GUI=1
#   -DBristolArpOdyssey_PRODUCT_NAME="Bristol - ARP Odyssey DiagLog"   -DBristolArpOdyssey_PLUGIN_CODE=BsL2 -DBJ_ENABLE_LOG=1
# Brisbane: plain variables, not CACHE: in the one top-level build a cache
# entry set by the first synth would win for all 40 (same name and code).
# Diagnostic override per synth: -DBristolArpOdyssey_PRODUCT_NAME=... -DBristolArpOdyssey_PLUGIN_CODE=...
set(BJ_PRODUCT_NAME "Bristol - ARP Odyssey")
set(BJ_PLUGIN_CODE "BsOd")
if(DEFINED BristolArpOdyssey_PRODUCT_NAME)
    set(BJ_PRODUCT_NAME "${BristolArpOdyssey_PRODUCT_NAME}")
endif()
if(DEFINED BristolArpOdyssey_PLUGIN_CODE)
    set(BJ_PLUGIN_CODE "${BristolArpOdyssey_PLUGIN_CODE}")
endif()
option(BJ_NO_GUI "Processor-only diagnostic: no custom editor" OFF)
option(BJ_ENABLE_LOG "Stage logging to bristol-odyssey-log.txt in the cache dir (common/BjPaths.h)" OFF)

juce_add_plugin(BristolArpOdyssey
    COMPANY_NAME "RetromelonToyz"
    PLUGIN_MANUFACTURER_CODE RtTo
    PLUGIN_CODE ${BJ_PLUGIN_CODE}
    FORMATS ${BRISBANE_FORMATS} # P4.6: VST3 [Standalone], set in ../../CMakeLists.txt
    PRODUCT_NAME "${BJ_PRODUCT_NAME}"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_AUTO_MANIFEST FALSE
    VST3_CATEGORIES Instrument Synth
)

juce_generate_juce_header(BristolArpOdyssey)

target_sources(BristolArpOdyssey PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    ${VOICE_SOURCES}
)
target_include_directories(BristolArpOdyssey PRIVATE Source voice)
# JUCE 7.0.12 relies on <type_traits> arriving transitively via
# juce_core; llvm-mingw's libc++ no longer does that.
target_compile_options(BristolArpOdyssey PRIVATE -include type_traits)
target_compile_definitions(BristolArpOdyssey PUBLIC
    # GPLv3 build (Bristol/Brighton GPL, full source shipped in the
    # zip): no JUCE splash screen / logo on the editor.
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    BJ_NO_GUI=$<BOOL:${BJ_NO_GUI}>
    BJ_ENABLE_LOG=$<BOOL:${BJ_ENABLE_LOG}>
)
target_link_libraries(BristolArpOdyssey PRIVATE
    ${BristolArpOdyssey_BRIGHTON_LIBS}
    BristolArpOdyssey_Bitmaps
    juce::juce_audio_utils
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)
if(MINGW)
    # Static runtime: the .vst3 must not depend on libc++.dll /
    # libunwind.dll from llvm-mingw on the user's PC.
    if(TARGET BristolArpOdyssey_VST3)
        target_link_options(BristolArpOdyssey_VST3 PRIVATE -static)
    endif()
endif()

# --- Native audit tests (Linux only; not part of the VST3) ---
option(BJ_BUILD_TESTS "Build native processor/voice tests" OFF)
if(BJ_BUILD_TESTS AND NOT CMAKE_CROSSCOMPILING)
    juce_add_console_app(BristolArpOdysseyTests PRODUCT_NAME "BristolArpOdysseyTests")
    juce_generate_juce_header(BristolArpOdysseyTests)
    target_sources(BristolArpOdysseyTests PRIVATE
        test/odyssey_audit_test.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        ${VOICE_SOURCES}
    )
    target_include_directories(BristolArpOdysseyTests PRIVATE Source voice)
    target_compile_options(BristolArpOdysseyTests PRIVATE -include type_traits)
    target_compile_definitions(BristolArpOdysseyTests PRIVATE
        JUCE_USE_XRANDR=0
        JUCE_USE_XINERAMA=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        BJ_NO_GUI=1
        BJ_ENABLE_LOG=0
    )
    target_link_libraries(BristolArpOdysseyTests PRIVATE
        ${BristolArpOdyssey_BRIGHTON_LIBS}
        BristolArpOdyssey_Bitmaps
        juce::juce_audio_utils
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
    )
endif()
