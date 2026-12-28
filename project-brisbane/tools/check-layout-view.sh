#!/bin/bash
# T-V60 [S-V24] (G40): moving modules in the Simple and Schematic views of the standalone apps (Xvfb + xfwm4).
# usage: check-layout-view.sh <builddir> <outdir> [synth...]
# Per synth, a private HOME/XDG dirs, BRISBANE_SIMPLE_REPORT=1 (stderr lines BRISBANE_LAYOUT, BRISBANE_SCHEMATIC_AT):
#   Simple (standalone.conf view = simple):
#     run 1: in the first layer with two modules on screen, drag module 2's title bar onto module 1's left half:
#            the order text is no longer empty; right-click the moved (first) module → Save layout as my default
#            (keys: Down x4, Return): standalone.conf has "simple layout <synth> = ..."
#     run 2: the same order at start (processor state); right-click → Factory layout (Down x4): order empty
#     run 3: still empty (the factory choice wins over the own default)
#     run 4: no saved state (settings file removed): the own default's order; right-click → Forget my default
#            (Down x6): gone from standalone.conf
#   Schematic (view = schematic, synths with a diagram):
#     run 1: drag block A onto block B (centres from BRISBANE_SCHEMATIC_AT): refused (no new pos line); drag the
#            lowest listed block M down by DROP px (free space; a tall block A, e.g. HammondB3's tonewheels,
#            would cover the blocks below it there and be refused): pos names M
#     run 2: the same pos at start; right-click empty space at the top left → Reset layout (Down, Return): pos empty
# Each run ends with SIGTERM, exit code 0. CLASSIC_ONLY synths (default Mixer): SKIP.
# env: CLASSIC_ONLY, DROP (150)
# Part of Brisbane (GPLv3); see ../../CREDITS.
set -u
B=$(cd "$1" && pwd); O=$2; shift 2
mkdir -p "$O"; O=$(cd "$O" && pwd)
[ $# -eq 0 ] && set -- $(ls "$B/synths")
CLASSIC_ONLY=${CLASSIC_ONLY-Mixer} DROP=${DROP:-150}
: > "$O/summary.txt"

DISP=:${DISP:-$((90 + RANDOM % 9))}
Xvfb $DISP -screen 0 1920x1200x24 > "$O/xvfb.log" 2>&1 & XV=$!
sleep 1
export DISPLAY=$DISP
xfwm4 --compositor=off > "$O/wm.log" 2>&1 & WMP=$!
trap 'kill $WMP $XV 2>/dev/null' EXIT
sleep 2

app_of() { find "$B/synths/$1" -path '*Standalone/*' -type f -perm -u+x 2>/dev/null | head -1; }
wait_count() { # <file> <pattern> <n> [tenths]
	for i in $(seq 1 "${4:-300}"); do
		[ "$(grep -c "$2" "$1" 2>/dev/null)" -ge "$3" ] && return 0
		sleep 0.1
	done
	return 1
}
start() { # start <conf view> <log>
	local c=$d/config/brisbane/standalone.conf # keep other lines (the own default layouts)
	{ grep -v '^view =\|^classic =' "$c" 2>/dev/null; printf 'view = %s\nclassic = native\n' "$1"; } > "$c.new"
	mv "$c.new" "$c"
	HOME=$d/home XDG_CONFIG_HOME=$d/config XDG_CACHE_HOME=$d/cache BRISBANE_SIMPLE_REPORT=1 "$a" > "$d/app.out" 2> "$2" &
	ap=$!
}
stop() { # stop <tag>
	kill -0 $ap 2>/dev/null || f="$f $1-died"
	kill -TERM $ap 2>/dev/null
	for i in $(seq 1 50); do kill -0 $ap 2>/dev/null || break; sleep 0.2; done
	if kill -0 $ap 2>/dev/null; then kill -KILL $ap; rc=killed; else wait $ap; rc=$?; fi
	[ "$rc" = 0 ] || f="$f $1-exit=$rc"
}
drag() { # drag x1 y1 x2 y2: press, move in steps, release
	local i
	xdotool mousemove "$1" "$2"; sleep 0.3
	xdotool mousedown 1; sleep 0.2
	for i in 1 2 3 4 5 6; do
		xdotool mousemove $(($1 + ($3 - $1) * i / 6)) $(($2 + ($4 - $2) * i / 6)); sleep 0.1
	done
	sleep 0.3; xdotool mouseup 1; sleep 1
}
menu() { # menu x y downs: right-click, Down x n, Return
	local i
	xdotool mousemove "$1" "$2"; sleep 0.3; xdotool click 3; sleep 0.8
	for i in $(seq 1 "$3"); do xdotool key Down; sleep 0.15; done
	xdotool key Return; sleep 1
}
last_simple() { grep '^BRISBANE_LAYOUT simple ' "$1" | tail -1; }
order_of() { sed -n 's/.* order=\(.*\) at=.*/\1/p' <<< "$1"; }
at_of() { sed -n "s/.* $2=\([0-9]*\),\([0-9]*\).*/\1 \2/p" <<< "$1"; } # <line> <layer.module>
last_pos() { grep '^BRISBANE_LAYOUT schematic ' "$1" | tail -1 | sed -n 's/.* pos=\(.*\)/\1/p'; }

simple_part() {
	local L l o p1 p2 li
	L=$d/simple1.log; start simple "$L"
	if ! wait_count "$L" '^BRISBANE_LAYOUT simple ' 1; then f="$f simple-no-layout"; stop s1; return; fi
	sleep 1.5
	l=$(last_simple "$L")
	[ -z "$(order_of "$l")" ] || f="$f simple-not-default"
	li=""
	for k in 0 1 2 3 4 5 6 7 8 9; do
		if [ -n "$(at_of "$l" "$k.0")" ] && [ -n "$(at_of "$l" "$k.1")" ]; then li=$k; break; fi
	done
	if [ -z "$li" ]; then info="$info simple=n/a(one-module-layers)"; stop s1; return; fi
	p1=$(at_of "$l" "$li.0"); p2=$(at_of "$l" "$li.1")
	set -- $p1 $p2
	n=$(grep -c '^BRISBANE_LAYOUT simple ' "$L")
	drag "$3" "$4" $(($1 - 4)) "$2"
	wait_count "$L" '^BRISBANE_LAYOUT simple ' $((n + 1)) 40 || f="$f simple-no-report"
	l=$(last_simple "$L"); o=$(order_of "$l")
	[ -n "$o" ] || f="$f simple-not-moved"
	info="$info layer=$li order=[$o]"
	import -window root "$d/simple-moved.png" 2>/dev/null
	# moved module is first: Move right, Move last, Reset layout, Save layout as my default
	p1=$(at_of "$l" "$li.0"); [ -n "$p1" ] && menu $p1 4
	grep -qi '^simple layout .* = .*|' "$d/config/brisbane/standalone.conf" || f="$f simple-default-not-saved"
	stop s1
	# run 2: kept; Move right, Move last, Reset layout (my default), Factory layout
	L=$d/simple2.log; start simple "$L"
	if ! wait_count "$L" '^BRISBANE_LAYOUT simple ' 1; then f="$f simple2-no-layout"; stop s2; return; fi
	sleep 1.5
	l=$(last_simple "$L")
	[ "$(order_of "$l")" = "$o" ] || f="$f simple-not-kept($(order_of "$l"))"
	p1=$(at_of "$l" "$li.0")
	n=$(grep -c '^BRISBANE_LAYOUT simple ' "$L")
	[ -n "$p1" ] && menu $p1 4
	wait_count "$L" '^BRISBANE_LAYOUT simple ' $((n + 1)) 40 || f="$f simple-factory-no-report"
	[ -z "$(order_of "$(last_simple "$L")")" ] || f="$f simple-not-factory"
	stop s2
	# run 3: factory kept over the own default
	L=$d/simple3.log; start simple "$L"
	if wait_count "$L" '^BRISBANE_LAYOUT simple ' 1; then
		sleep 1
		[ -z "$(order_of "$(last_simple "$L")")" ] || f="$f simple-factory-not-kept"
	else f="$f simple3-no-layout"; fi
	stop s3
	# run 4: a new instance (no saved state) gets the own default; then Forget my default (6th item)
	rm -f "$d/config/brisbane/"*.settings
	L=$d/simple4.log; start simple "$L"
	if wait_count "$L" '^BRISBANE_LAYOUT simple ' 1; then
		sleep 1.5
		l=$(last_simple "$L")
		[ "$(order_of "$l")" = "$o" ] || f="$f simple-own-default-not-used($(order_of "$l"))"
		p1=$(at_of "$l" "$li.0"); [ -n "$p1" ] && menu $p1 6
		grep -qi '^simple layout .* = .*|' "$d/config/brisbane/standalone.conf" && f="$f simple-default-not-forgotten"
	else f="$f simple4-no-layout"; fi
	stop s4
}

schematic_part() {
	local L at a1 b1 ida idm xa ya xb yb xm maxy n p
	L=$d/sch1.log; start schematic "$L"
	if ! wait_count "$L" '^BRISBANE_SCHEMATIC_AT' 1; then
		if grep -q '^BRISBANE_EDITOR view=classic' "$L"; then info="$info schematic=n/a"; else f="$f sch-no-at"; fi
		stop c1; return
	fi
	sleep 1.5
	at=$(grep '^BRISBANE_SCHEMATIC_AT' "$L" | tail -1 | sed 's/^BRISBANE_SCHEMATIC_AT//')
	set -- $at
	if [ $# -lt 2 ]; then info="$info schematic=n/a(blocks<2)"; stop c1; return; fi
	ida=${1%%=*}; a1=${1#*=}; b1=${2#*=}
	xa=${a1%,*}; ya=${a1#*,}; xb=${b1%,*}; yb=${b1#*,}
	maxy=-1; for e in "$@"; do
		y=${e##*,}; [ "$y" -gt "$maxy" ] && { maxy=$y; idm=${e%%=*}; xm=${e#*=}; xm=${xm%,*}; }
	done
	[ -z "$(last_pos "$L")" ] || f="$f sch-not-default"
	n=$(grep -c '^BRISBANE_LAYOUT schematic ' "$L")
	drag "$xa" "$ya" "$xb" "$yb"
	[ "$(grep -c '^BRISBANE_LAYOUT schematic ' "$L")" -eq "$n" ] || f="$f sch-overlap-accepted"
	drag "$xm" "$maxy" "$xm" $((maxy + DROP))
	wait_count "$L" '^BRISBANE_LAYOUT schematic ' $((n + 1)) 40 || f="$f sch-no-move"
	p=$(last_pos "$L")
	case ";$p" in *";$idm:"*) ;; *) f="$f sch-not-moved($p)" ;; esac
	info="$info block=$idm pos=[$p]"
	import -window root "$d/schematic-moved.png" 2>/dev/null
	stop c1
	L=$d/sch2.log; start schematic "$L"
	if ! wait_count "$L" '^BRISBANE_SCHEMATIC_AT' 1; then f="$f sch2-no-at"; stop c2; return; fi
	sleep 1.5
	[ "$(last_pos "$L")" = "$p" ] || f="$f sch-not-kept($(last_pos "$L"))"
	n=$(grep -c '^BRISBANE_LAYOUT schematic ' "$L")
	# empty space: just under the header, left (layer buttons sit at x >= 8 only on layered synths: go right of them)
	w=$(xdotool search --onlyvisible --pid "$ap" 2>/dev/null | tail -1)
	eval "$(xdotool getwindowgeometry --shell "$w" 2>/dev/null)"
	menu $((X + WIDTH - 20)) $((Y + 30 + 36)) 1
	wait_count "$L" '^BRISBANE_LAYOUT schematic ' $((n + 1)) 40 || f="$f sch-reset-no-report"
	[ -z "$(last_pos "$L")" ] || f="$f sch-not-reset"
	stop c2
}

pass=0 fail=0 skip=0
for s in "$@"; do
	a=$(app_of "$s"); d=$O/$s
	if [ -z "$a" ]; then echo "MISSING $s" | tee -a "$O/summary.txt"; fail=$((fail + 1)); continue; fi
	case " $CLASSIC_ONLY " in *" $s "*) echo "SKIP $s classic-only" | tee -a "$O/summary.txt"; skip=$((skip + 1)); continue ;; esac
	rm -rf "$d"; mkdir -p "$d/home" "$d/cache" "$d/config/brisbane"
	f="" info=""
	simple_part
	schematic_part
	if [ -z "$f" ]; then r=PASS; pass=$((pass + 1)); else r=FAIL; fail=$((fail + 1)); fi
	echo "$r $s$info$f" | tee -a "$O/summary.txt"
done
echo "layout-view: pass=$pass fail=$fail skip=$skip" | tee -a "$O/summary.txt"
[ "$fail" -eq 0 ]
