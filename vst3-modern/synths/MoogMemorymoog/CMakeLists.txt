# Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified 2026 by the Brisbane project; see git history.
cmake_minimum_required(VERSION 3.22)
project(BristolMoogMemorymoogJUCE VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Brisbane: JUCE comes from the top-level vst3-modern/CMakeLists.txt.
if(NOT COMMAND juce_add_plugin)
    message(FATAL_ERROR "Configure from vst3-modern/ (top level); it provides JUCE 7.0.12.")
endif()

# --- Real Brighton code (Bristol 0.60.11, GPL), compiled verbatim ---
# libbrighton device/render logic + brightonMemoryMoog.c panel + libbvg.
# Only the platform layer is new: Source/BrightonBackend.c replaces
# libbrightonX11, Source/BrightonShim.c replaces the brighton.c app
# layer. See README.md for the exact file list.
file(GLOB LIBBRIGHTON_SOURCES brighton/libbrighton/*.c)
add_library(BristolMoogMemorymoog_brighton STATIC
    ${LIBBRIGHTON_SOURCES}
    brighton/panel/brightonMemoryMoog.c
    brighton/libbvg/bvg.c
    Source/BrightonBackend.c
    Source/BrightonShim.c
)
target_include_directories(BristolMoogMemorymoog_brighton PRIVATE
    shim
    Source
    brighton/include/brighton
    brighton/include/bristol
    brighton/panel
    brighton/libbrighton
    brighton/libbvg
)
target_compile_options(BristolMoogMemorymoog_brighton PRIVATE
    -w -O1
    # Bristol configure default (configure.ac _BRISTOL_VOICES=32);
    # brightonMemoryMoog.c compares synth->voices against it.
    -DBRISTOL_VOICECOUNT=32
    -include ${CMAKE_CURRENT_SOURCE_DIR}/shim/brighton_compat.h
)

# --- Memorymoog voice core (Bristol MemoryMoog port) ---
file(GLOB VOICE_SOURCES voice/voices/*.cpp voice/engines/*.cpp)

# --- Brighton bitmaps embedded for extraction at editor creation ---
file(GLOB_RECURSE BITMAP_FILES bitmaps/*.xpm)
juce_add_binary_data(BristolMoogMemorymoog_Bitmaps SOURCES ${BITMAP_FILES})

# Variant options (diagnostic builds):
#   -DBristolMoogMemorymoog_PRODUCT_NAME="Bristol - Moog Memorymoog DiagNoGUI" -DBristolMoogMemorymoog_PLUGIN_CODE=BsNm -DBJ_NO_GUI=1
#   -DBristolMoogMemorymoog_PRODUCT_NAME="Bristol - Moog Memorymoog DiagLog"   -DBristolMoogMemorymoog_PLUGIN_CODE=BsLm -DBJ_ENABLE_LOG=1
# Brisbane: plain variables, not CACHE: in the one top-level build a cache
# entry set by the first synth would win for all 40 (same name and code).
# Diagnostic override per synth: -DBristolMoogMemorymoog_PRODUCT_NAME=... -DBristolMoogMemorymoog_PLUGIN_CODE=...
set(BJ_PRODUCT_NAME "Bristol - Moog Memorymoog")
set(BJ_PLUGIN_CODE "BsMm")
if(DEFINED BristolMoogMemorymoog_PRODUCT_NAME)
    set(BJ_PRODUCT_NAME "${BristolMoogMemorymoog_PRODUCT_NAME}")
endif()
if(DEFINED BristolMoogMemorymoog_PLUGIN_CODE)
    set(BJ_PLUGIN_CODE "${BristolMoogMemorymoog_PLUGIN_CODE}")
endif()
option(BJ_NO_GUI "Processor-only diagnostic: no custom editor" OFF)
option(BJ_ENABLE_LOG "Stage logging to %TEMP%/bristol-moog-memorymoog-log.txt" OFF)

juce_add_plugin(BristolMoogMemorymoog
    COMPANY_NAME "RetromelonToyz"
    PLUGIN_MANUFACTURER_CODE RtTo
    PLUGIN_CODE ${BJ_PLUGIN_CODE}
    FORMATS VST3
    PRODUCT_NAME "${BJ_PRODUCT_NAME}"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_AUTO_MANIFEST FALSE
    VST3_CATEGORIES Instrument Synth
)

juce_generate_juce_header(BristolMoogMemorymoog)

target_sources(BristolMoogMemorymoog PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    ${VOICE_SOURCES}
)
target_include_directories(BristolMoogMemorymoog PRIVATE Source voice)
# JUCE 7.0.12 relies on <type_traits> arriving transitively via
# juce_core; llvm-mingw's libc++ no longer does that.
target_compile_options(BristolMoogMemorymoog PRIVATE -include type_traits)
target_compile_definitions(BristolMoogMemorymoog PUBLIC
    # GPLv3 build (Bristol/Brighton GPL, full source shipped in the
    # zip): no JUCE splash screen / logo on the editor.
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    BJ_NO_GUI=$<BOOL:${BJ_NO_GUI}>
    BJ_ENABLE_LOG=$<BOOL:${BJ_ENABLE_LOG}>
)
target_link_libraries(BristolMoogMemorymoog PRIVATE
    BristolMoogMemorymoog_brighton
    BristolMoogMemorymoog_Bitmaps
    juce::juce_audio_utils
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)
if(MINGW)
    # Static runtime: the .vst3 must not depend on libc++.dll /
    # libunwind.dll from llvm-mingw on the user's PC.
    if(TARGET BristolMoogMemorymoog_VST3)
        target_link_options(BristolMoogMemorymoog_VST3 PRIVATE -static)
    endif()
endif()

# --- Native audit tests (Linux only; not part of the VST3) ---
option(BJ_BUILD_TESTS "Build native processor/voice tests" OFF)
if(BJ_BUILD_TESTS AND NOT CMAKE_CROSSCOMPILING)
    juce_add_console_app(BristolMoogMemorymoogTests PRODUCT_NAME "BristolMoogMemorymoogTests")
    juce_generate_juce_header(BristolMoogMemorymoogTests)
    target_sources(BristolMoogMemorymoogTests PRIVATE
        test/memorymoog_audit_test.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        ${VOICE_SOURCES}
    )
    target_include_directories(BristolMoogMemorymoogTests PRIVATE Source voice)
    target_compile_options(BristolMoogMemorymoogTests PRIVATE -include type_traits)
    target_compile_definitions(BristolMoogMemorymoogTests PRIVATE
        JUCE_USE_XRANDR=0
        JUCE_USE_XINERAMA=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        BJ_NO_GUI=1
        BJ_ENABLE_LOG=0
    )
    target_link_libraries(BristolMoogMemorymoogTests PRIVATE
        BristolMoogMemorymoog_brighton
        BristolMoogMemorymoog_Bitmaps
        juce::juce_audio_utils
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
    )
endif()
