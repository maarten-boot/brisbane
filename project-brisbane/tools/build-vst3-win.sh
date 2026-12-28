#!/bin/sh
# P3.6 (S-V7): Windows x86_64 cross build of vst3-modern with llvm-mingw.
# usage: build-vst3-win.sh <builddir> [synth ...]
# env: LLVM_MINGW_DIR (default <top>/tmp/toolchains/llvm-mingw-20261202-ucrt-ubuntu-22.04-x86_64),
#      WHAT (all, vst, bin), JOBS, JUCE_DIR, CMAKE_ARGS as for build-vst3.sh
set -u
TOP=$(cd "$(dirname "$0")/../.." && pwd)
LLVM_MINGW_DIR=${LLVM_MINGW_DIR:-$TOP/tmp/toolchains/llvm-mingw-20261202-ucrt-ubuntu-22.04-x86_64}
[ -x "$LLVM_MINGW_DIR/bin/x86_64-w64-mingw32-clang++" ] || {
	echo "no llvm-mingw at $LLVM_MINGW_DIR (get llvm-mingw-20261202-ucrt-ubuntu-22.04-x86_64 from github.com/mstorsjo/llvm-mingw)"
	exit 2
}
export LLVM_MINGW_DIR
CMAKE_ARGS="-DCMAKE_TOOLCHAIN_FILE=$TOP/vst3-modern/cmake/toolchain-llvm-mingw.cmake ${CMAKE_ARGS:-}" \
	exec "$TOP/project-brisbane/tools/build-vst3.sh" "$@"
