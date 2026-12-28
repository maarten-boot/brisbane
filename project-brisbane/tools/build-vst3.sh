#!/bin/sh
# Build vst3-modern (all 40 plugins, or a subset) with a local JUCE 7.0.12 copy.
# usage: build-vst3.sh <builddir> [synth ...]      e.g. build-vst3.sh $PWD/tmp/v3 MoogMinimoog SID
# env: WHAT (all, default: plugins + apps; vst: only the plugins; bin: only the standalone apps)
# env: JOBS (parallel jobs, default 2: host rule, leave room for other builds), JUCE_DIR (default <top>/tmp/juce-7.0.12, cloned if missing), CMAKE_ARGS (extra configure args)
# Keeps <builddir> (incremental). Logs: <builddir>/configure.log, <builddir>/build.log
set -u
TOP=$(cd "$(dirname "$0")/../.." && pwd)
JUCE_COMMIT=4f43011b96eb0636104cb3e433894cda98243626 # tag 7.0.12
JUCE_DIR=${JUCE_DIR:-$TOP/tmp/juce-7.0.12}
B=$1; shift
SYNTHS=$(echo "$*" | tr ' ' ';')
WHAT=${WHAT:-all}
case $WHAT in
all) kind= ;;
vst) kind=VST3 ;;
bin) kind=Standalone ;;
*) echo "WHAT=$WHAT: use all, vst or bin"; exit 2 ;;
esac

if [ ! -d "$JUCE_DIR" ]; then
	git clone -q --depth 1 --branch 7.0.12 https://github.com/juce-framework/JUCE.git "$JUCE_DIR" || exit 2
fi
have=$(git -C "$JUCE_DIR" rev-parse HEAD)
[ "$have" = "$JUCE_COMMIT" ] || { echo "JUCE at $have, expected $JUCE_COMMIT"; exit 2; }

mkdir -p "$B"
# shellcheck disable=SC2086
cmake -S "$TOP/vst3-modern" -B "$B" -G Ninja -DFETCHCONTENT_SOURCE_DIR_JUCE="$JUCE_DIR" \
	-DBRISBANE_SYNTHS="$SYNTHS" ${CMAKE_ARGS:-} > "$B/configure.log" 2>&1 ||
	{ echo "configure FAILED"; tail -20 "$B/configure.log"; exit 2; }
targets=
if [ -n "$kind" ]; then
	targets=$(sed -n "s/^build \(Bristol[A-Za-z0-9]*_$kind\): phony.*/\1/p" "$B/build.ninja" | sort -u)
	[ -n "$targets" ] || { echo "no $kind targets in $B"; exit 2; }
fi
# shellcheck disable=SC2086
cmake --build "$B" -j"${JOBS:-2}" ${targets:+--target $targets} -- -k 0 > "$B/build.log" 2>&1; rc=$?
n=$(find "$B/synths" -type f -path '*/VST3/*.vst3/Contents/x86_64-*/*' \( -name '*.so' -o -name '*.vst3' \) 2>/dev/null | wc -l)
a=$(find "$B/synths" -type f -path '*/Standalone/*' \( -name '*.exe' -o -perm -u+x \) 2>/dev/null | wc -l)
echo "build rc=$rc what=$WHAT bundles=$n apps=$a errors=$(grep -c ' error:' "$B/build.log") warnings=$(grep -c ' warning:' "$B/build.log")"
grep '^FAILED:' "$B/build.log" | head -20
# S-V12: say which glibc the Linux modules need (host 26.04 builds need 2.43: local use only)
g=$(find "$B/synths" -type f -path '*/VST3/*.vst3/Contents/x86_64-linux/*.so' -exec objdump -T {} + 2>/dev/null |
	grep -oE 'GLIBC_[0-9.]+' | sort -Vu | tail -1)
if [ -n "$g" ]; then
	case $g in
	GLIBC_2.[0-9] | GLIBC_2.[0-3][0-9]) echo "needs $g: fine for S-V12 (Ubuntu 24.04+)" ;;
	*) echo "WARNING: needs $g, newer than Ubuntu 24.04 (glibc 2.39): local use only; for others use build-vst3-compat.sh" ;;
	esac
fi
grep -oE '\[-W[a-z0-9-]+(=[a-z0-9-]+)?\]' "$B/build.log" | sort | uniq -c | sort -rn | head -10
exit $rc
