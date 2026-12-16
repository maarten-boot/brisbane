# Brisbane P3.6 (Spec S-V7): llvm-mingw cross toolchain for Windows x86_64,
# shared by the whole vst3-modern project.
#
#   LLVM_MINGW_DIR=/path/to/llvm-mingw-20261202-ucrt-ubuntu-22.04-x86_64 \
#   cmake -S vst3-modern -B tmp/v3w -G Ninja \
#         -DCMAKE_TOOLCHAIN_FILE=$PWD/vst3-modern/cmake/toolchain-llvm-mingw.cmake
#
# LLVM_MINGW_DIR: environment or -D; default is the porter's location.
# Tested with llvm-mingw 20261202 (LLVM 23.1.7, UCRT).
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
if(NOT LLVM_MINGW_DIR)
    if(DEFINED ENV{LLVM_MINGW_DIR})
        set(LLVM_MINGW_DIR "$ENV{LLVM_MINGW_DIR}")
    else()
        set(LLVM_MINGW_DIR "$ENV{HOME}/workspace/build/llvm-mingw-20261202-ucrt-ubuntu-22.04-x86_64")
    endif()
endif()
# try_compile() projects re-read this file: pass the value on.
set(ENV{LLVM_MINGW_DIR} "${LLVM_MINGW_DIR}")
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES LLVM_MINGW_DIR)
if(NOT EXISTS "${LLVM_MINGW_DIR}/bin/x86_64-w64-mingw32-clang++")
    message(FATAL_ERROR "No llvm-mingw at LLVM_MINGW_DIR=${LLVM_MINGW_DIR}")
endif()
set(CMAKE_C_COMPILER   "${LLVM_MINGW_DIR}/bin/x86_64-w64-mingw32-clang")
set(CMAKE_CXX_COMPILER "${LLVM_MINGW_DIR}/bin/x86_64-w64-mingw32-clang++")
set(CMAKE_RC_COMPILER  "${LLVM_MINGW_DIR}/bin/x86_64-w64-mingw32-windres")
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
set(CMAKE_FIND_ROOT_PATH "${LLVM_MINGW_DIR}/x86_64-w64-mingw32")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
