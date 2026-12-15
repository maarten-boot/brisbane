#!/bin/sh
# Build vst3-modern (all 40 plugins, or a subset) with a local JUCE 7.0.12 copy.
# usage: build-vst3.sh <builddir> [synth ...]      e.g. build-vst3.sh $PWD/tmp/v3 MoogMinimoog SID
# env: JUCE_DIR (default <top>/tmp/juce-7.0.12, cloned if missing), CMAKE_ARGS (extra configure args)
# Keeps <builddir> (incremental). Logs: <builddir>/configure.log, <builddir>/build.log
set -u
TOP=$(cd "$(dirname "$0")/../.." && pwd)
JUCE_COMMIT=4f43011b96eb0636104cb3e433894cda98243626 # tag 7.0.12
JUCE_DIR=${JUCE_DIR:-$TOP/tmp/juce-7.0.12}
B=$1; shift
SYNTHS=$(echo "$*" | tr ' ' ';')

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
cmake --build "$B" -j"$(nproc)" -- -k 0 > "$B/build.log" 2>&1; rc=$?
n=$(find "$B/synths" -path '*/VST3/*.vst3/Contents/x86_64-linux/*.so' 2>/dev/null | wc -l)
echo "build rc=$rc bundles=$n errors=$(grep -c ' error:' "$B/build.log") warnings=$(grep -c ' warning:' "$B/build.log")"
grep '^FAILED:' "$B/build.log" | head -20
grep -oE '\[-W[a-z0-9-]+(=[a-z0-9-]+)?\]' "$B/build.log" | sort | uniq -c | sort -rn | head -10
exit $rc
