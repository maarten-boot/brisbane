#!/bin/bash
# T-V27 [S-V15] (P4.5, G27): momentary mouse keyboard, all synths, native (no host, no display).
# Runs <builddir>/synths/<synth>/Bristol<synth>_keys (vst3-modern/brighton/keys_test.c, built with
# -DBRISBANE_TEARDOWN_TEST=ON) with the synth source folder as bitmap root, twice:
#   new: the editors' logic (Minimoog key panel: bjReleaseKeys; others: re-press on mouse-up inside
#        Source/BjKeyRegion.h) → must PASS (rc 0) or be n/a (rc 4: no keyboard);
#   OLD=1: control (Minimoog: porter's logic; others: no re-press) → must FAIL (rc 3) where new passed.
# Only the _keys targets are needed: ninja -C <builddir> $(ninja -C <builddir> -t targets all | grep -o '^Bristol[A-Za-z0-9]*_keys')
# usage: check-mouse-keys.sh <builddir> <outdir> [synth...]
# Output: <outdir>/<synth>.log, <outdir>/old/<synth>.log, <outdir>/summary.txt
# Part of Brisbane (GPLv3); see ../../CREDITS.
set -u
B=$(cd "${1:?builddir}" && pwd)
O=${2:?outdir}
shift 2
TOP=$(cd "$(dirname "$0")/../.." && pwd)
mkdir -p "$O/old"; O=$(cd "$O" && pwd)
[ $# -eq 0 ] && set -- $(ls "$B/synths")
pass=0 fail=0 na=0
: > "$O/summary.txt"
for s in "$@"; do
	b=$B/synths/$s/Bristol${s}_keys
	[ -x "$b" ] || { echo "SKIP $s (no _keys binary)" | tee -a "$O/summary.txt"; na=$((na + 1)); continue; }
	# the test may write next to its cwd: run it inside the outdir
	(cd "$O" && timeout 60 "$b" "$TOP/vst3-modern/synths/$s" > "$O/$s.log" 2>&1); rn=$?
	(cd "$O/old" && OLD=1 timeout 60 "$b" "$TOP/vst3-modern/synths/$s" > "$O/old/$s.log" 2>&1); ro=$?
	info=$(grep -h 'click every key' "$O/$s.log" | awk '{printf "%s%s keys/%s silent", sep, $5, $11; sep=" + "}')
	[ -z "$info" ] && { grep -q 'no keyboard panel; key area' "$O/$s.log" && info="key button (area centre)" || info="BRIGHTON_KEY_PANEL"; }
	if [ $rn = 4 ]; then
		echo "N/A  $s (no keyboard)" | tee -a "$O/summary.txt"; na=$((na + 1))
	elif [ $rn = 0 ] && [ $ro = 3 ]; then
		echo "PASS $s  $info  (OLD=1 control fails)" | tee -a "$O/summary.txt"; pass=$((pass + 1))
	else
		echo "FAIL $s  rc=$rn OLD rc=$ro (want 0 / 3)  $info" | tee -a "$O/summary.txt"; fail=$((fail + 1))
	fi
done
echo "pass=$pass fail=$fail n/a=$na total=$#" | tee -a "$O/summary.txt"
[ $fail -eq 0 ]
