# Brisbane: Linux (and Windows cross) VST3 build of the Bristol synths.
#
# One top-level project for all 40 plugins (Spec S-V1). JUCE 7.0.12 (GPLv3)
# is fetched once and pinned by commit (S-V2).
#
#   cmake -S vst3-modern -B tmp/v3 -G Ninja \
#         -DFETCHCONTENT_SOURCE_DIR_JUCE=$PWD/tmp/juce-7.0.12   # optional local copy
#   cmake --build tmp/v3
#
# Build a subset:  -DBRISBANE_SYNTHS="MoogMinimoog;Juno"
cmake_minimum_required(VERSION 3.28) # LINK_GROUP (P3.2), FetchContent EXCLUDE_FROM_ALL (P3.5)
project(BrisbaneVST3 VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
# P4.5: the linker's dependency file lists "libBristol - <synth>_SharedCode.a"
# with unescaped spaces, so ninja saw files that never exist and relinked every
# module on every build. CMake's own link dependencies are enough.
set(CMAKE_LINK_DEPENDS_USE_LINKER OFF)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static helper libraries (brighton, sidchip) are linked into the plugin .so.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# --- JUCE 7.0.12, pinned (tag 7.0.12 = commit 4f43011b) ---
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        4f43011b96eb0636104cb3e433894cda98243626 # 7.0.12
    EXCLUDE_FROM_ALL # P3.5: cmake --install must not install JUCE's SDK files and tools
)
FetchContent_MakeAvailable(JUCE)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/PatchJuce.cmake) # P3.6: clang 23 fix
brisbane_patch_juce(${juce_SOURCE_DIR})
if(NOT COMMAND juce_add_plugin)
    message(FATAL_ERROR "JUCE did not provide juce_add_plugin")
endif()

# --- Build ID (P4.5): git state + time in every plugin, see cmake/BuildInfo.cmake ---
# Made at configure time (build-vst3*.sh configure on every run); a commit or
# checkout (.git/logs/HEAD) reconfigures by itself. The file is rewritten only
# when the ID changes, so an unchanged tree relinks nothing. (An always-run
# custom target made ninja relink every module on every build.)
set(BRISBANE_BUILD_ENV "" CACHE STRING "Build environment name in the build ID (u2404 for the container build)")
get_filename_component(_brisbane_top ${CMAKE_CURRENT_SOURCE_DIR}/.. ABSOLUTE)
set(_bi_c ${CMAKE_CURRENT_BINARY_DIR}/brisbane_build_info.c)
execute_process(COMMAND ${CMAKE_COMMAND} -DSRC=${_brisbane_top} -DOUT=${_bi_c}
    -DENVNAME=${BRISBANE_BUILD_ENV} -DSYS=${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}
    -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/BuildInfo.cmake)
foreach(_g HEAD logs/HEAD)
    if(EXISTS ${_brisbane_top}/.git/${_g})
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_brisbane_top}/.git/${_g})
    endif()
endforeach()
add_library(brisbane_build_info OBJECT ${_bi_c})

# --- Shared Brighton GUI library from the modernised Bristol tree (S-V3) ---
add_subdirectory(brighton)

# --- Formats (P4.6, Spec S-V17): every synth also as a standalone app ---
option(BRISBANE_STANDALONE "Also build each synth as a standalone app" ON)
set(BRISBANE_FORMATS VST3)
if(BRISBANE_STANDALONE)
    list(APPEND BRISBANE_FORMATS Standalone)
endif()

# --- Synths ---
file(GLOB _synth_dirs LIST_DIRECTORIES true RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}/synths
     ${CMAKE_CURRENT_SOURCE_DIR}/synths/*)
set(_all_synths "")
foreach(_d IN LISTS _synth_dirs)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/synths/${_d}/CMakeLists.txt)
        list(APPEND _all_synths ${_d})
    endif()
endforeach()
list(SORT _all_synths)

set(BRISBANE_SYNTHS "" CACHE STRING "Synths to build (folder names under synths/, ;-separated). Empty = all.")
if(BRISBANE_SYNTHS)
    set(_build_synths ${BRISBANE_SYNTHS})
else()
    set(_build_synths ${_all_synths})
endif()

foreach(_s IN LISTS _build_synths)
    if(NOT _s IN_LIST _all_synths)
        message(FATAL_ERROR "Unknown synth '${_s}'. Known: ${_all_synths}")
    endif()
    add_subdirectory(synths/${_s})
endforeach()
# --- Exports (P3.3, Spec S-V4): only the VST3 entry points, on ELF platforms ---
# JUCE builds its own targets with hidden visibility; the version script also
# hides what the static helper libraries and libstdc++ instantiations export.
set(BRISBANE_VST3_EXPORTS_MAP ${CMAKE_CURRENT_SOURCE_DIR}/cmake/vst3-linux-exports.map)
foreach(_s IN LISTS _build_synths)
    # P3.4: common/BjPaths.h (cache dir) for the plugin and its native tests (Juno has Tests3, Tests4 too)
    foreach(_ct Bristol${_s} Bristol${_s}Tests Bristol${_s}Tests3 Bristol${_s}Tests4)
        if(TARGET ${_ct})
            target_include_directories(${_ct} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/common)
        endif()
    endforeach()
    set(_t Bristol${_s}_VST3)
    if(NOT TARGET ${_t})
        message(FATAL_ERROR "No target ${_t} for synth ${_s}")
    endif()
    # Object files go straight onto the module's link line (not into a static
    # archive), so the build ID and its load-time print are always kept.
    target_link_libraries(${_t} PRIVATE brisbane_build_info)
    # P4.6: the standalone app (common/BjStandaloneApp.cpp: plays at once, contrast presets)
    if(TARGET Bristol${_s}_Standalone)
        target_sources(Bristol${_s}_Standalone PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/common/BjStandaloneApp.cpp)
        target_compile_definitions(Bristol${_s}_Standalone PRIVATE JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)
        target_link_libraries(Bristol${_s}_Standalone PRIVATE brisbane_build_info)
        if(MINGW)
            target_link_options(Bristol${_s}_Standalone PRIVATE -static) # no llvm-mingw DLLs on the user's PC
            # JUCE 7.0.12 juce_AudioSampleBuffer.h uses std::alignment_of_v, but juce_StandardHeader.h
            # lacks <type_traits>; llvm-mingw's libc++ does not pull it in for the app's sources.
            # Forced include, MinGW apps only (a JUCE patch would rebuild every Linux module).
            target_compile_options(Bristol${_s}_Standalone PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include type_traits>")
        endif()
    endif()
    if(NOT WIN32 AND NOT APPLE)
        target_link_options(${_t} PRIVATE "LINKER:--version-script=${BRISBANE_VST3_EXPORTS_MAP}")
        set_property(TARGET ${_t} APPEND PROPERTY LINK_DEPENDS ${BRISBANE_VST3_EXPORTS_MAP})
    endif()
endforeach()

# --- Install (P3.5, Spec S-V6): whole bundles, <dir>/<name>.vst3/Contents/<arch>/<name>.<ext> ---
#   cmake --install tmp/v3 [--strip]                       -> ~/.vst3 (Linux/BSD default)
#   cmake --install tmp/v3 --prefix /usr/local  with -DBRISBANE_VST3_INSTALL_DIR=lib/vst3  (system-wide)
#   DESTDIR=/some/stage cmake --install tmp/v3             (staging, packaging)
# A relative BRISBANE_VST3_INSTALL_DIR is taken relative to CMAKE_INSTALL_PREFIX.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR CMAKE_SYSTEM_NAME MATCHES ".*BSD")
    set(_vst3_default_dir "$ENV{HOME}/.vst3") # fixed when configuring: reconfigure with -DBRISBANE_VST3_INSTALL_DIR for another user
    set(_vst3_arch_dir "${JUCE_TARGET_ARCHITECTURE}-linux")
elseif(WIN32)
    set(_vst3_default_dir "vst3") # under the prefix; copy to %CommonProgramFiles%\VST3 on the PC
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(_vst3_arch_dir "x86_64-win")
    else()
        set(_vst3_arch_dir "x86-win")
    endif()
else()
    set(_vst3_default_dir "")
endif()
# STRING, not PATH: a PATH cache entry turns a relative -D value into cwd/value.
set(BRISBANE_VST3_INSTALL_DIR "${_vst3_default_dir}" CACHE STRING
    "Where cmake --install puts the .vst3 bundles (relative = under CMAKE_INSTALL_PREFIX)")
if(BRISBANE_VST3_INSTALL_DIR)
    foreach(_s IN LISTS _build_synths)
        get_target_property(_pname Bristol${_s} JUCE_PRODUCT_NAME)
        install(TARGETS Bristol${_s}_VST3
            LIBRARY DESTINATION "${BRISBANE_VST3_INSTALL_DIR}/${_pname}.vst3/Contents/${_vst3_arch_dir}"
            RUNTIME DESTINATION "${BRISBANE_VST3_INSTALL_DIR}/${_pname}.vst3/Contents/${_vst3_arch_dir}"
            COMPONENT vst3)
    endforeach()
    message(STATUS "Brisbane VST3: install dir ${BRISBANE_VST3_INSTALL_DIR}")
else()
    message(STATUS "Brisbane VST3: no install rule on ${CMAKE_SYSTEM_NAME} (set BRISBANE_VST3_INSTALL_DIR)")
endif()

# --- Install the standalone apps (P4.6, Spec S-V17) and a menu entry per app (Linux/BSD) ---
#   default ~/.local/bin and ~/.local/share/applications (fixed when configuring, like the VST3 dir);
#   Windows: bin/ under the prefix. project-brisbane/tools/pack-linux.sh makes a tarball with its own install.sh.
if(BRISBANE_STANDALONE)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR CMAKE_SYSTEM_NAME MATCHES ".*BSD")
        set(_app_default_dir "$ENV{HOME}/.local/bin")
        set(_desktop_default_dir "$ENV{HOME}/.local/share/applications")
    else()
        set(_app_default_dir "bin")
        set(_desktop_default_dir "")
    endif()
    set(BRISBANE_APP_INSTALL_DIR "${_app_default_dir}" CACHE STRING
        "Where cmake --install puts the standalone apps (relative = under CMAKE_INSTALL_PREFIX)")
    set(BRISBANE_DESKTOP_INSTALL_DIR "${_desktop_default_dir}" CACHE STRING
        "Where cmake --install puts the .desktop menu entries (empty = none)")
    if(IS_ABSOLUTE "${BRISBANE_APP_INSTALL_DIR}")
        set(_app_abs "${BRISBANE_APP_INSTALL_DIR}")
    else()
        set(_app_abs "${CMAKE_INSTALL_PREFIX}/${BRISBANE_APP_INSTALL_DIR}")
    endif()
    foreach(_s IN LISTS _build_synths)
        get_target_property(_pname Bristol${_s} JUCE_PRODUCT_NAME)
        install(TARGETS Bristol${_s}_Standalone RUNTIME DESTINATION "${BRISBANE_APP_INSTALL_DIR}" COMPONENT app)
        if(BRISBANE_DESKTOP_INSTALL_DIR)
            string(REGEX REPLACE "[^A-Za-z0-9]" "-" _dname "${_pname}")
            string(REGEX REPLACE "^Bristol - " "" _short "${_pname}")
            set(_df ${CMAKE_CURRENT_BINARY_DIR}/desktop/brisbane-${_dname}.desktop)
            file(WRITE ${_df} "[Desktop Entry]\nType=Application\nName=${_short}\nGenericName=Synthesizer\n"
                "Comment=${_pname}: Bristol synth emulation (Brisbane), plays with the default sound output and any MIDI keyboard\n"
                "Exec=\"${_app_abs}/${_pname}\"\nIcon=audio-x-generic\nTerminal=false\nCategories=AudioVideo;Audio;Music;\n")
            install(FILES ${_df} DESTINATION "${BRISBANE_DESKTOP_INSTALL_DIR}" COMPONENT app)
        endif()
    endforeach()
    message(STATUS "Brisbane apps: install dir ${BRISBANE_APP_INSTALL_DIR}, menu entries ${BRISBANE_DESKTOP_INSTALL_DIR}")
endif()

list(LENGTH _build_synths _n)
message(STATUS "Brisbane VST3: ${_n} synth(s): ${_build_synths}")
