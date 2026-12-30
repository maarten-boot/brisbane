#!/bin/bash
# T-V46 [S-V19] (P4.7): presets. Per synth app on Xvfb (private HOME, view = classic) with BRISBANE_PRESET_SELFTEST=1:
#   1. Classic view: every factory memory loaded through the Brighton panel (its loadMemory, callbacks) and through the
#      preset list (BjPresets.h, no panel) must give the same parameters: BRISBANE_PRESETS PASS; differences are
#      listed as BRISBANE_PRESET_DIFF lines in <outdir>/<synth>/run.log
#   2. second start with view = simple: the header's preset box lists the memories (BRISBANE_PRESETS_LIST count > 0)
# usage: check-presets.sh <builddir> <outdir> [synth...]   (default: synths whose createEditor passes &presets)
# env: TMO (seconds per wait, 30)
set -u
B=$(cd "$1" && pwd); O=$2; shift 2
mkdir -p "$O"; O=$(cd "$O" && pwd)
TOP=$(cd "$(dirname "$0")/../.." && pwd)
[ $# -eq 0 ] && set -- $(grep -lE '&uiKeys, &presets(\)|,)' "$TOP"/vst3-modern/synths/*/Source/PluginProcessor.cpp | sed 's|.*/synths/||; s|/Source.*||')
TMO=${TMO:-30}
: > "$O/summary.txt"

DISP=:${DISP:-$((70 + RANDOM % 9))}
Xvfb $DISP -screen 0 1920x1200x24 > "$O/xvfb.log" 2>&1 & XV=$!
sleep 1
export DISPLAY=$DISP
xfwm4 --compositor=off > "$O/wm.log" 2>&1 & WMP=$!
trap 'kill $WMP $XV 2>/dev/null' EXIT
sleep 2

app_of() { find "$B/synths/$1" -path '*Standalone/*' -type f -perm -u+x 2>/dev/null | head -1; }
wait_for() { # wait_for <file> <pattern>
	for i in $(seq 1 $((TMO * 10))); do
		grep -q "$2" "$1" 2>/dev/null && return 0
		sleep 0.1
	done
	return 1
}
run() { # run <app> <dir> <view> <log> <pattern>
	rm -rf "$2/home" "$2/cache" "$2/config"; mkdir -p "$2/home" "$2/cache" "$2/config/brisbane"
	printf 'view = %s\n' "$3" > "$2/config/brisbane/standalone.conf"
	HOME=$2/home XDG_CONFIG_HOME=$2/config XDG_CACHE_HOME=$2/cache BRISBANE_PRESET_SELFTEST=1 BRISBANE_SIMPLE_REPORT=1 \
		"$1" > "$2/app.out" 2> "$4" &
	local ap=$!
	wait_for "$4" "$5"
	local ok=$?
	kill -TERM $ap 2>/dev/null
	for i in $(seq 1 50); do kill -0 $ap 2>/dev/null || break; sleep 0.2; done
	kill -0 $ap 2>/dev/null && kill -KILL $ap
	wait $ap 2>/dev/null
	return $ok
}

NAMED="HammondB3 HammondOrgan VoxContinental VoxContinental300 ArpSolinaStringEnsemble"
pass=0 fail=0
for s in "$@"; do
	a=$(app_of "$s"); d=$O/$s; mkdir -p "$d"; f=""
	[ -n "$a" ] || { echo "SKIP $s (no app)" | tee -a "$O/summary.txt"; continue; }
	run "$a" "$d" classic "$d/run.log" '^BRISBANE_PRESETS ' || f="$f no-selftest"
	line=$(grep -m1 '^BRISBANE_PRESETS ' "$d/run.log")
	echo "$line" | grep -q ' PASS ' || f="$f selftest"
	checked=$(grep -m1 '^checked ' "$d/run.log")
	mapped=$(echo "$checked" | sed -n 's/.*, \([0-9]*\) mapped.*/\1/p')
	[ "${mapped:-0}" -gt 0 ] || f="$f mapped=${mapped:-?}"
	run "$a" "$d" simple "$d/run2.log" '^BRISBANE_PRESET_LABEL ' || f="$f no-list"
	cnt=$(sed -n 's/^BRISBANE_PRESETS_LIST .* count=\([0-9]*\).*/\1/p' "$d/run2.log" | head -1)
	[ "${cnt:-0}" -gt 0 ] || f="$f list=${cnt:-?}"
	ndiff=$(grep -c '^BRISBANE_PRESET_DIFF' "$d/run.log")
	# G44 (T-V67): organs and Solina name their memories from drawbars / registers
	lab=$(sed -n 's/^BRISBANE_PRESET_LABEL //p' "$d/run2.log" | head -1)
	case " $NAMED " in *" $s "*) case "$lab" in "" | Memory* | -) f="$f no-name" ;; esac ;; esac
	if [ -z "$f" ]; then r=PASS; pass=$((pass + 1)); else r=FAIL; fail=$((fail + 1)); fi
	echo "$r $s list=${cnt:-?} diffs=$ndiff label='$lab' ($checked)$f" | tee -a "$O/summary.txt"
done
echo "presets: pass=$pass fail=$fail" | tee -a "$O/summary.txt"
[ $fail -eq 0 ]
