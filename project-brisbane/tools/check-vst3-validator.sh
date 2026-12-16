#!/bin/bash
# T-V7 [S-V8]: every VST3 module passes the Steinberg VST3 validator (VST 3 SDK, MIT).
# usage: check-vst3-validator.sh <builddir> <outdir> [synth...]
# env:   VALIDATOR (default tmp/vst3sdk-build/bin/Release/validator, Windows: tmp/vst3sdk-win/bin/validator.exe),
#        VARGS (extra validator args, e.g. -e), TMO (seconds per plugin, default 600), LLVM_MINGW_DIR (Windows)
# A Windows build (build-vst3-win.sh) is checked with validator.exe under Wine, WINEPREFIX=<outdir>/wineprefix.
# Builds nothing. Get the validator once:
#   git clone --depth 1 -b v3.8.1_build_84 https://github.com/steinbergmedia/vst3sdk.git tmp/vst3sdk
#   (cd tmp/vst3sdk && git submodule update --init --depth 1 base pluginterfaces public.sdk cmake)
#   cmake -S tmp/vst3sdk -B tmp/vst3sdk-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSMTG_ENABLE_VSTGUI_SUPPORT=OFF \
#     -DSMTG_ENABLE_VST3_PLUGIN_EXAMPLES=OFF -DSMTG_ENABLE_VST3_HOSTING_EXAMPLES=OFF -DSMTG_RUN_VST_VALIDATOR=OFF \
#     -DSMTG_CREATE_PLUGIN_LINK=OFF && ninja -C tmp/vst3sdk-build -j2 validator
# Windows validator (llvm-mingw; the wrapper makes the SDK detect WIN32 after the toolchain is active):
#   tmp/vst3sdk-wrap/CMakeLists.txt = cmake_minimum_required(VERSION 3.28) project(w CXX C) add_subdirectory(../vst3sdk vst3sdk)
#   LLVM_MINGW_DIR=... cmake -S tmp/vst3sdk-wrap -B tmp/vst3sdk-win -G Ninja \
#     -DCMAKE_TOOLCHAIN_FILE=$PWD/vst3-modern/cmake/toolchain-llvm-mingw.cmake "-DCMAKE_EXE_LINKER_FLAGS=-static -municode" \
#     <same -D options as above> && ninja -C tmp/vst3sdk-win -j2 validator
# Each plugin runs in <outdir>/<synth> with XDG_CACHE_HOME and TMPDIR there (never ~/.cache, /tmp).
set -u
top=$(cd "$(dirname "$0")/../.." && pwd)
B=$(cd "$1" && pwd)
mkdir -p "$2"
O=$(cd "$2" && pwd)
shift 2
TMO=${TMO:-600}
win=0
grep -q 'CMAKE_SYSTEM_NAME:.*=Windows\|toolchain-llvm-mingw' "$B/CMakeCache.txt" && win=1
if [ $win -eq 1 ]; then
	V=${VALIDATOR:-$top/tmp/vst3sdk-win/bin/validator.exe}
	[ -f "$V" ] || { echo "no validator at $V (see header)"; exit 2; }
	command -v wine > /dev/null || { echo "wine not found"; exit 2; }
	export WINEPREFIX="$O/wineprefix" WINEDEBUG=-all
	run() { wine "$V" ${VARGS:-} "$(winepath -w "$1" 2>/dev/null)"; }
else
	V=${VALIDATOR:-$top/tmp/vst3sdk-build/bin/Release/validator}
	[ -x "$V" ] || { echo "no validator at $V (see header)"; exit 2; }
	run() { "$V" ${VARGS:-} "$1"; }
fi
export -f run 2>/dev/null; export V
want=" $* "
pass=0 fail=0
: > "$O/summary.txt"
while IFS= read -r b; do
	s=$(echo "$b" | sed -n 's|.*/synths/\([^/]*\)/.*|\1|p')
	[ $# -eq 0 ] || case "$want" in *" $s "*) ;; *) continue ;; esac
	d="$O/$s"
	rm -rf "$d"
	mkdir -p "$d/cache" "$d/tmp"
	(cd "$d" && XDG_CACHE_HOME="$d/cache" TMPDIR="$d/tmp" timeout "$TMO" bash -c 'run "$1"' _ "$b" > validator.log 2>&1)
	rc=$?
	res=$(grep -E '^Result: ' "$d/validator.log" | tail -1 | sed 's/^Result: //; s/-*$//')
	if [ "$rc" -eq 0 ] && [ -n "$res" ] && ! grep -q 'Failed\]' "$d/validator.log"; then
		pass=$((pass + 1)); line="PASS $s: $res"
	else
		fail=$((fail + 1))
		why=$(grep -B1 'Failed\]' "$d/validator.log" | grep -v 'Failed\]\|^--' | sort | uniq -c | sort -rn | head -3 | sed 's/^ *//' | tr '\n' ';')
		line="FAIL $s: rc=$rc ${res:-no result} $why"
	fi
	echo "$line" | tee -a "$O/summary.txt"
done < <(find "$B/synths" -path '*/VST3/*.vst3' -prune -name '*.vst3' -type d | sort)
echo "validator: pass=$pass fail=$fail ($([ $win -eq 1 ] && printf "Windows/Wine, "; ([ $win -eq 1 ] && wine "$V" -version || "$V" -version) 2>&1 | grep -m1 Validator))" | tee -a "$O/summary.txt"
[ "$fail" -eq 0 ] && [ "$pass" -gt 0 ]
