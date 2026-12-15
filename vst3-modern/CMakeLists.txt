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
cmake_minimum_required(VERSION 3.22)
project(BrisbaneVST3 VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# TEMPORARY (P3.1): the per-synth brighton copies are pristine Bristol 0.60.11
# C (K&R, empty-parameter prototypes) and fail under gcc 15's C23 default.
# P3.2 replaces them with the modernised libbrighton, then this goes.
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_EXTENSIONS ON)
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
)
FetchContent_MakeAvailable(JUCE)
if(NOT COMMAND juce_add_plugin)
    message(FATAL_ERROR "JUCE did not provide juce_add_plugin")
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
list(LENGTH _build_synths _n)
message(STATUS "Brisbane VST3: ${_n} synth(s): ${_build_synths}")
