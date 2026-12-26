# Brisbane P3.2: requires CMake 3.24 ($<LINK_GROUP>), set in ../CMakeLists.txt.
# Brisbane: one Brighton GUI library for all VST3 plugins (Spec S-V3, Plan P3.2).
#
# Built from the modernised Bristol tree (../bristol-0.60.11-modern), not from
# 40 pristine copies. Per synth only the panel file(s) and the porter's
# platform layer (Source/BrightonBackend.c, Source/BrightonShim.c) remain;
# brisbane_add_brighton() below builds those.
#
# Targets:
#   brisbane_brighton        libbrighton (without brightonC.c) + libbvg
#   brisbane_brighton_alloc  libbrighton/brightonC.c (brightonmalloc etc.);
#                            separate so a synth can replace it (CrumarBitOne)
#   brisbane_brighton_cflags INTERFACE: C include dirs, forced compat header,
#                            BRISTOL_VOICECOUNT; C sources only
set(BRISBANE_BRISTOL_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../bristol-0.60.11-modern
    CACHE PATH "Modernised Bristol 0.60.11 tree")
set(_bd ${BRISBANE_BRISTOL_DIR})
if(NOT EXISTS ${_bd}/libbrighton/brightonDevice.c)
    message(FATAL_ERROR "BRISBANE_BRISTOL_DIR=${_bd} is not a Bristol tree")
endif()
set(_shim ${CMAKE_CURRENT_SOURCE_DIR}/shim)
# P4.4: one native <target>_teardown per synth (teardown_test.c, T-V23), and
# P4.5: <target>_keys (keys_test.c, T-V27, momentary mouse keyboard);
# combine with -DCMAKE_C_FLAGS=-fsanitize=address for the ASan run.
option(BRISBANE_TEARDOWN_TEST "Build native Brighton teardown tests" OFF)

add_library(brisbane_brighton_cflags INTERFACE)
target_include_directories(brisbane_brighton_cflags INTERFACE
    $<$<COMPILE_LANGUAGE:C>:${_shim}>
    $<$<COMPILE_LANGUAGE:C>:${_bd}/include/brighton>
    $<$<COMPILE_LANGUAGE:C>:${_bd}/include/bristol>
    $<$<COMPILE_LANGUAGE:C>:${_bd}/brighton>
    $<$<COMPILE_LANGUAGE:C>:${_bd}/libbrighton>
    $<$<COMPILE_LANGUAGE:C>:${_bd}/libbvg>
)
target_compile_options(brisbane_brighton_cflags INTERFACE
    # Porter's choice (-O1); Bristol's own libbrighton Makefile uses -O0.
    $<$<COMPILE_LANGUAGE:C>:-O1>
    "$<$<COMPILE_LANGUAGE:C>:SHELL:-include ${_shim}/brighton_compat.h>"
)
target_compile_definitions(brisbane_brighton_cflags INTERFACE
    # Bristol configure default (_BRISTOL_VOICES=32); some panels
    # (OBXa, Prophet10, Poly800, Poly6, MemoryMoog) compare against it.
    $<$<COMPILE_LANGUAGE:C>:BRISTOL_VOICECOUNT=32>
)

file(GLOB _libbrighton_sources ${_bd}/libbrighton/*.c)
list(REMOVE_ITEM _libbrighton_sources ${_bd}/libbrighton/brightonC.c)
add_library(brisbane_brighton STATIC ${_libbrighton_sources} ${_bd}/libbvg/bvg.c
    ${CMAKE_CURRENT_SOURCE_DIR}/bj_template.c # P4.4 part B
    ${CMAKE_CURRENT_SOURCE_DIR}/bj_keys.c # P4.5: momentary mouse keyboard
    ${CMAKE_CURRENT_SOURCE_DIR}/bj_memory.c) # P4.7: Bristol loadMemory panel walk
target_link_libraries(brisbane_brighton PRIVATE brisbane_brighton_cflags)
# P3.3: hidden by default (the module's version script hides them too).
set_target_properties(brisbane_brighton PROPERTIES C_VISIBILITY_PRESET hidden)

add_library(brisbane_brighton_alloc STATIC ${_bd}/libbrighton/brightonC.c)
target_link_libraries(brisbane_brighton_alloc PRIVATE brisbane_brighton_cflags)
set_target_properties(brisbane_brighton_alloc PROPERTIES C_VISIBILITY_PRESET hidden)

# brisbane_add_brighton(<plugin target> PANELS <file.c>... [SOURCES <file.c>...] [NO_ALLOC])
#   Creates <plugin target>_brighton (static): the panel files from
#   ${BRISBANE_BRISTOL_DIR}/brighton plus Source/BrightonBackend.c,
#   Source/BrightonShim.c and SOURCES of the calling synth.
#   Sets <plugin target>_BRIGHTON_LIBS in the caller's scope: pass it to
#   target_link_libraries of the plugin (and test) target. The libraries
#   reference each other (libbrighton calls the backend), so they are
#   linked as one rescanned group.
#   NO_ALLOC: the synth provides its own brightonC.c replacement in SOURCES.
function(brisbane_add_brighton target)
    cmake_parse_arguments(PARSE_ARGV 1 A "NO_ALLOC" "" "PANELS;SOURCES")
    set(_panels "")
    foreach(_p IN LISTS A_PANELS)
        list(APPEND _panels ${BRISBANE_BRISTOL_DIR}/brighton/${_p})
    endforeach()
    add_library(${target}_brighton STATIC
        ${_panels}
        Source/BrightonBackend.c
        Source/BrightonShim.c
        ${A_SOURCES}
    )
    target_include_directories(${target}_brighton PRIVATE Source)
    target_link_libraries(${target}_brighton PRIVATE brisbane_brighton_cflags)
    set_target_properties(${target}_brighton PROPERTIES C_VISIBILITY_PRESET hidden)
    set(_libs ${target}_brighton brisbane_brighton)
    if(NOT A_NO_ALLOC)
        list(APPEND _libs brisbane_brighton_alloc)
    endif()
    list(JOIN _libs "," _libs)
    set(${target}_BRIGHTON_LIBS "$<LINK_GROUP:RESCAN,${_libs}>" PARENT_SCOPE)
    # P4.4 (T-V23): native Brighton teardown test, <target>_teardown
    if(BRISBANE_TEARDOWN_TEST AND NOT CMAKE_CROSSCOMPILING)
        add_executable(${target}_teardown ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/teardown_test.c)
        target_link_libraries(${target}_teardown PRIVATE "$<LINK_GROUP:RESCAN,${_libs}>" m)
        # P4.5 (T-V27): momentary mouse keyboard, <target>_keys
        add_executable(${target}_keys ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/keys_test.c)
        target_link_libraries(${target}_keys PRIVATE brisbane_brighton_cflags "$<LINK_GROUP:RESCAN,${_libs}>" m)
        # G27: the editor's keyboard area (Source/BjKeyRegion.h, if the synth has one)
        target_include_directories(${target}_keys PRIVATE Source)
        # G29: <target>_render (render_test.c), for backends that have bjResize
        file(READ ${CMAKE_CURRENT_SOURCE_DIR}/Source/BrightonBackend.c _backend)
        if(_backend MATCHES "bjResize")
            add_executable(${target}_render ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/render_test.c)
            target_link_libraries(${target}_render PRIVATE brisbane_brighton_cflags "$<LINK_GROUP:RESCAN,${_libs}>" m)
        endif()
    endif()
endfunction()
