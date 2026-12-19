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
brisbane_add_brighton(BristolJuno
    PANELS brightonJuno.c
)

# --- Juno voice core (existing, native-verified) ---
file(GLOB VOICE_SOURCES voice/voices/*.cpp voice/engines/*.cpp)

# --- Brighton bitmaps embedded for extraction at editor creation ---
file(GLOB_RECURSE BITMAP_FILES bitmaps/*.xpm)
juce_add_binary_data(BristolJuno_Bitmaps SOURCES ${BITMAP_FILES})

# Variant options (diagnostic builds):
#   -DBristolJuno_PRODUCT_NAME="Bristol Juno DiagNoGUI" -DBristolJuno_PLUGIN_CODE=BjN1 -DBJ_NO_GUI=1
#   -DBristolJuno_PRODUCT_NAME="Bristol Juno DiagLog"   -DBristolJuno_PLUGIN_CODE=BjL1 -DBJ_ENABLE_LOG=1
# Brisbane: plain variables, not CACHE: in the one top-level build a cache
# entry set by the first synth would win for all 40 (same name and code).
# Diagnostic override per synth: -DBristolJuno_PRODUCT_NAME=... -DBristolJuno_PLUGIN_CODE=...
set(BJ_PRODUCT_NAME "Bristol Juno")
set(BJ_PLUGIN_CODE "BjJ1")
if(DEFINED BristolJuno_PRODUCT_NAME)
    set(BJ_PRODUCT_NAME "${BristolJuno_PRODUCT_NAME}")
endif()
if(DEFINED BristolJuno_PLUGIN_CODE)
    set(BJ_PLUGIN_CODE "${BristolJuno_PLUGIN_CODE}")
endif()
option(BJ_NO_GUI "Processor-only diagnostic: no custom editor" OFF)
option(BJ_ENABLE_LOG "Stage logging to bristol-juno-log.txt in the cache dir (common/BjPaths.h)" OFF)

juce_add_plugin(BristolJuno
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

juce_generate_juce_header(BristolJuno)

target_sources(BristolJuno PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    ${VOICE_SOURCES}
)
target_include_directories(BristolJuno PRIVATE Source voice)
# JUCE 7.0.12 relies on <type_traits> arriving transitively via
# juce_core; llvm-mingw's libc++ no longer does that.
target_compile_options(BristolJuno PRIVATE -include type_traits)
target_compile_definitions(BristolJuno PUBLIC
    # GPLv3 build (Bristol/Brighton GPL, full source shipped in the
    # zip): no JUCE splash screen / logo on the editor.
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    BJ_NO_GUI=$<BOOL:${BJ_NO_GUI}>
    BJ_ENABLE_LOG=$<BOOL:${BJ_ENABLE_LOG}>
)
target_link_libraries(BristolJuno PRIVATE
    ${BristolJuno_BRIGHTON_LIBS}
    BristolJuno_Bitmaps
    juce::juce_audio_utils
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)
if(MINGW)
    # Static runtime: the .vst3 must not depend on libc++.dll /
    # libunwind.dll from llvm-mingw on the user's PC.
    if(TARGET BristolJuno_VST3)
        target_link_options(BristolJuno_VST3 PRIVATE -static)
    endif()
endif()

# --- Native fix-round tests (Linux only; not part of the VST3) ---
option(BJ_BUILD_TESTS "Build native processor/voice tests" OFF)
if(BJ_BUILD_TESTS AND NOT CMAKE_CROSSCOMPILING)
    juce_add_console_app(BristolJunoTests PRODUCT_NAME "BristolJunoTests")
    juce_generate_juce_header(BristolJunoTests)
    target_sources(BristolJunoTests PRIVATE
        test/fix2_test.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        ${VOICE_SOURCES}
    )
    target_include_directories(BristolJunoTests PRIVATE Source voice)
    target_compile_options(BristolJunoTests PRIVATE -include type_traits)
    target_compile_definitions(BristolJunoTests PRIVATE
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        BJ_NO_GUI=1
        BJ_ENABLE_LOG=0
    )
    target_link_libraries(BristolJunoTests PRIVATE
        ${BristolJuno_BRIGHTON_LIBS}
        BristolJuno_Bitmaps
        juce::juce_audio_utils
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
    )
endif()

if(BJ_BUILD_TESTS AND NOT CMAKE_CROSSCOMPILING)
    juce_add_console_app(BristolJunoTests3 PRODUCT_NAME "BristolJunoTests3")
    juce_generate_juce_header(BristolJunoTests3)
    target_sources(BristolJunoTests3 PRIVATE
        test/fix3_test.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        ${VOICE_SOURCES}
    )
    target_include_directories(BristolJunoTests3 PRIVATE Source voice)
    target_compile_options(BristolJunoTests3 PRIVATE -include type_traits)
    target_compile_definitions(BristolJunoTests3 PRIVATE
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        BJ_NO_GUI=1
        BJ_ENABLE_LOG=0
    )
    target_link_libraries(BristolJunoTests3 PRIVATE
        ${BristolJuno_BRIGHTON_LIBS}
        BristolJuno_Bitmaps
        juce::juce_audio_utils
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
    )
endif()

if(BJ_BUILD_TESTS AND NOT CMAKE_CROSSCOMPILING)
    juce_add_console_app(BristolJunoTests4 PRODUCT_NAME "BristolJunoTests4")
    juce_generate_juce_header(BristolJunoTests4)
    target_sources(BristolJunoTests4 PRIVATE
        test/fix4_test.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        ${VOICE_SOURCES}
    )
    target_include_directories(BristolJunoTests4 PRIVATE Source voice)
    target_compile_options(BristolJunoTests4 PRIVATE -include type_traits)
    target_compile_definitions(BristolJunoTests4 PRIVATE
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        BJ_NO_GUI=1
        BJ_ENABLE_LOG=0
    )
    target_link_libraries(BristolJunoTests4 PRIVATE
        ${BristolJuno_BRIGHTON_LIBS}
        BristolJuno_Bitmaps
        juce::juce_audio_utils
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
    )
endif()

# Brisbane G17: the porter's two ad hoc tests, built and run like the audit
# tests (run-audit-tests.sh finds Bristol*Tests* under *Tests*_artefacts/).
#   BristolJunoVoiceTests: voice core only, A4 note -> level and pitch.
#   BristolJunoHarnessTests: Brighton panel through the backend framebuffer,
#     slider drag and key click reach the MIDI callback (argv[1]: bitmap root).
if(BJ_BUILD_TESTS AND NOT CMAKE_CROSSCOMPILING)
    set(_bj_g17_dir ${CMAKE_CURRENT_BINARY_DIR}/BristolJunoG17Tests_artefacts)
    add_executable(BristolJunoVoiceTests test/voice_render_test.cpp ${VOICE_SOURCES})
    target_include_directories(BristolJunoVoiceTests PRIVATE voice)
    add_executable(BristolJunoHarnessTests test/native_harness.c)
    target_include_directories(BristolJunoHarnessTests PRIVATE Source)
    target_link_libraries(BristolJunoHarnessTests PRIVATE ${BristolJuno_BRIGHTON_LIBS} m)
    set_target_properties(BristolJunoVoiceTests BristolJunoHarnessTests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${_bj_g17_dir})
endif()
