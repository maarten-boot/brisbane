#!/bin/bash
# Run the app and plugin tests in shards, print little: one line per test, the first 3 failures, the rest in logs.
# usage: check-all.sh [quick|full] [test...]
#   quick (default): 5 typical synths; full: all 40
#   tests, default all of: classic-size classic-scale window-view simple-view schematic-view layout-view presets
#   (Linux apps) classic-size-win standalone-win (Windows apps, Wine) audit minidaw (one shard; full only by default)
# env: SYNTHS (own list), SHARDS (3), DISP0 (170: first X display; own range for each run side by side),
#   LINUX_DIR (tmp/v3p3), WIN_DIR (tmp/v3w), OUT (tmp/check, emptied per test)
# exit code 0 only when every test passed. Part of Brisbane (GPLv3); see ../../CREDITS.
set -u
T=$(cd "$(dirname "$0")" && pwd); TOP=$(cd "$T/../.." && pwd)
L=${LINUX_DIR:-$TOP/tmp/v3p3} W=${WIN_DIR:-$TOP/tmp/v3w} O=${OUT:-$TOP/tmp/check} N=${SHARDS:-3}
mode=quick; case "${1:-}" in quick | full) mode=$1; shift ;; esac
GUI="classic-size classic-scale window-view simple-view schematic-view layout-view presets classic-size-win standalone-win"
if [ $# -eq 0 ]; then set -- $GUI; [ $mode = full ] && set -- "$@" audit minidaw; fi
if [ -n "${SYNTHS:-}" ]; then S=$SYNTHS
elif [ $mode = full ]; then S=$(ls "$TOP/vst3-modern/synths")
else S="MoogMinimoog HammondB3 EmsSynthiAks RhodesBassPiano MoogVoyager"; fi
mkdir -p "$O"; bad=0
for t in "$@"; do
	n=$N b=$L list=$S
	case $t in
	classic-size-win | standalone-win) c=$T/check-$t.sh b=$W ;;
	audit) c=$T/run-audit-tests.sh n=1; [ $mode = full ] && [ -z "${SYNTHS:-}" ] && list= ;;
	minidaw) c=$T/minidaw-vst3.sh n=1; [ $mode = full ] && [ -z "${SYNTHS:-}" ] && list= ;;
	presets) c=$T/check-$t.sh; list=$(echo $S | tr ' ' '\n' | grep -vx Mixer) ;;
	*) c=$T/check-$t.sh ;;
	esac
	[ -x "$c" ] || { echo "FAIL $t: no such test"; bad=1; continue; }
	rm -rf "${O:?}/$t"; mkdir -p "$O/$t"; t0=$SECONDS
	for i in $(seq 0 $((n - 1))); do
		part=$(echo $list | tr ' ' '\n' | awk -v i=$i -v n=$n 'NR % n == i')
		[ -z "$part" ] && [ -n "$list" ] && continue
		(DISP=$((${DISP0:-170} + i)) "$c" "$b" "$O/$t/$i" $part > "$O/$t/$i.log" 2>&1; echo $? > "$O/$t/$i.rc") &
	done
	wait
	p=$(cat "$O/$t"/*.log | grep -c '^PASS') f=$(cat "$O/$t"/*.log | grep -c '^\(FAIL\|MISSING\)')
	k=$(cat "$O/$t"/*.log | grep -c '^SKIP') rc=$(cat "$O/$t"/*.rc | sort -n | tail -1)
	r=PASS; { [ "$f" -gt 0 ] || [ "$rc" != 0 ] || [ "$p" = 0 ]; } && { r=FAIL; bad=1; }
	echo "$r $t: pass=$p fail=$f skip=$k rc=$rc $((SECONDS - t0))s"
	[ $r = FAIL ] && { grep -h '^\(FAIL\|MISSING\)' "$O/$t"/*.log | head -3 | cut -c1-240; echo "  logs: $O/$t/"; }
done
exit $bad
