#!/bin/bash
# T-V56 [S-V22] (G29): runs <builddir>/synths/<synth>/Bristol<synth>_render (vst3-modern/brighton/render_test.c, built
# with -DBRISBANE_TEARDOWN_TEST=ON) with the synth source folder as bitmap root: Brighton re-rendered at 1, 1.5, 2, 3x
# (size, time, <outdir>/<synth>/render-<scale>.ppm) and the same drag on rotaries giving the same value at every scale.
# usage: check-render-scale.sh <builddir> <outdir> [synth...]   env: SCALES ("1 1.5 2 3"), PNG=1 also writes PNGs
# Part of Brisbane (GPLv3); see ../../CREDITS.
set -u
B=$(cd "$1" && pwd); O=$2; shift 2
mkdir -p "$O"; O=$(cd "$O" && pwd)
HERE=$(cd "$(dirname "$0")" && pwd); SRC=$(cd "$HERE/../../vst3-modern/synths" && pwd)
[ $# -eq 0 ] && set -- $(ls "$B/synths")
SCALES=${SCALES:-1 1.5 2 3} PNG=${PNG:-0}
: > "$O/summary.txt"
pass=0 fail=0
for s in "$@"; do
	b=$B/synths/$s/Bristol${s}_render
	[ -x "$b" ] || { echo "SKIP $s (no _render binary)" | tee -a "$O/summary.txt"; continue; }
	mkdir -p "$O/$s"
	( cd "$O/$s" && timeout 120 "$b" "$SRC/$s" "$O/$s" $SCALES > "$O/$s.log" 2>&1 ); rc=$?
	t3=$(sed -n 's/^render: scale 3.00: .* \([0-9]*\) ms .*/\1/p' "$O/$s.log" | head -1)
	clicks=$(grep -c 'click panel' "$O/$s.log")
	bad=$(grep -c 'FAIL' "$O/$s.log")
	if [ "$PNG" = 1 ]; then for f in "$O/$s"/*.ppm; do convert "$f" "${f%.ppm}.png" && rm -f "$f"; done; fi
	if [ $rc -eq 0 ]; then
		echo "PASS $s 3x=${t3:-?}ms clicks=$clicks" | tee -a "$O/summary.txt"; pass=$((pass + 1))
	else
		echo "FAIL $s rc=$rc fails=$bad 3x=${t3:-?}ms clicks=$clicks" | tee -a "$O/summary.txt"; fail=$((fail + 1))
	fi
done
echo "render-scale: pass=$pass fail=$fail" | tee -a "$O/summary.txt"
[ $fail -eq 0 ]
