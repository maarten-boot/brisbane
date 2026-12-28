#!/bin/bash
# T-V58 [S-V23] (G39): the standalone Classic view opens maximised at first, then at its remembered size.
# Xvfb 1920x1200 + xfwm4 + a dock window (strutwin.c, STRUT px at the bottom), as T-V49.
# usage: check-classic-size.sh <builddir> <outdir> [synth...]
# Per synth, a private HOME/XDG dirs with standalone.conf "view = classic":
#   run 1: no saved size → maximised, client = work area under the frame's title; the window manager restores it
#          (wmmax.c, as its button), xdotool sizes it to W x H (WANT, default 1000x640; the editor's limits may
#          change it): the size it got is S1
#   run 2: not maximised, client size S1 (± TOL px); maximised by the window manager
#   run 3: maximised again (left maximised); header Simple, then Classic: maximised again (a view switch follows
#          the remembered state); the window manager's restore gives S1 again; maximised, Simple, left so
#   run 4: opens in Simple; Classic: maximised; restore gives S1 (not the size Simple had to go back to)
# Each run ends with SIGTERM (as the close button: state saved), exit code 0.
# env: STRUT (40), WANT ("1000 640"), TOL (4), SETTLE (seconds after a window change, 2)
# Part of Brisbane (GPLv3); see ../../CREDITS.
set -u
B=$(cd "$1" && pwd); O=$2; shift 2
mkdir -p "$O"; O=$(cd "$O" && pwd)
[ $# -eq 0 ] && set -- $(ls "$B/synths")
STRUT=${STRUT:-40} WANT=${WANT:-1000 640} TOL=${TOL:-4} SETTLE=${SETTLE:-2}
HERE=$(cd "$(dirname "$0")" && pwd)
: > "$O/summary.txt"
cc -O1 -Wall -o "$O/strutwin" "$HERE/strutwin.c" -lX11 || exit 1
cc -O1 -Wall -o "$O/wmmax" "$HERE/wmmax.c" -lX11 || exit 1

DISP=:${DISP:-$((90 + RANDOM % 9))} # env DISP: a display number of its own per shard
Xvfb $DISP -screen 0 1920x1200x24 > "$O/xvfb.log" 2>&1 & XV=$!
sleep 1
export DISPLAY=$DISP
xfwm4 --compositor=off > "$O/wm.log" 2>&1 & WMP=$!
sleep 2
"$O/strutwin" "$STRUT" & SP=$!
trap 'kill $SP $WMP $XV 2>/dev/null' EXIT
sleep 1
WA=$(xprop -root _NET_WORKAREA | sed -n 's/.*= \([0-9]*\), \([0-9]*\), \([0-9]*\), \([0-9]*\).*/\1 \2 \3 \4/p')
echo "work area: $WA (screen 1920x1200, strut $STRUT)" | tee -a "$O/summary.txt"
read -r WAX WAY WAW WAH <<< "$WA"

app_of() { find "$B/synths/$1" -path '*Standalone/*' -type f -perm -u+x 2>/dev/null | head -1; }
wait_count() { # <file> <pattern> <n> [tenths]
	for i in $(seq 1 "${4:-300}"); do
		[ "$(grep -c "$2" "$1" 2>/dev/null)" -ge "$3" ] && return 0
		sleep 0.1
	done
	return 1
}
start() { # start <app> <dir> <log>
	HOME=$2/home XDG_CONFIG_HOME=$2/config XDG_CACHE_HOME=$2/cache BRISBANE_SIMPLE_REPORT=1 "$1" > "$2/app.out" 2> "$3" &
	ap=$!
}
stop() {
	kill -TERM $ap 2>/dev/null
	for i in $(seq 1 50); do kill -0 $ap 2>/dev/null || break; sleep 0.2; done
	if kill -0 $ap 2>/dev/null; then kill -KILL $ap; rc=killed; else wait $ap; rc=$?; fi
}
mainwin() { # the app's top-level window with a WM state
	local w
	for w in $(xdotool search --onlyvisible --pid "$ap" 2>/dev/null); do
		xprop -id "$w" _NET_WM_STATE 2>/dev/null | grep -q '=' && { echo "$w"; return; }
	done
	xdotool search --onlyvisible --pid "$ap" 2>/dev/null | tail -1
}
maximised() { xprop -id "$1" _NET_WM_STATE 2>/dev/null | grep -q 'MAXIMIZED_VERT.*MAXIMIZED_HORZ\|MAXIMIZED_HORZ.*MAXIMIZED_VERT'; }
framegeom() { # X Y W H of the client $1 on screen
	xwininfo -id "$1" 2>/dev/null | awk '/Absolute upper-left X/{x=$NF} /Absolute upper-left Y/{y=$NF}
		/^ *Width:/{w=$NF} /^ *Height:/{h=$NF} END{print x, y, w, h}'
}
click() { # click <log> <classic|simple>: a header button, from the last BRISBANE_EDITOR line
	local xy
	xy=$(grep '^BRISBANE_EDITOR' "$1" | tail -1 | sed -n "s/.* $2=\([0-9]*\),\([0-9]*\).*/\1 \2/p")
	[ -n "$xy" ] && [ "${xy%% *}" != -1 ] || return 1
	set -- $xy
	xdotool mousemove "$1" "$2" click 1
}
near() { [ $(($1 - $2)) -le "$TOL" ] && [ $(($2 - $1)) -le "$TOL" ]; }
# check_max <tag>: maximised, client = work area width, bottom = work area bottom
check_max() {
	local g
	maximised "$w" || f="$f $1-not-maximised"
	g=$(framegeom "$w"); set -- "$1" $g
	{ [ "${2:-x}" = "$WAX" ] && [ "${4:-0}" = "$WAW" ] && [ $((${3:-0} + ${5:-0})) -eq $((WAY + WAH)) ]; } ||
		f="$f $1-area($2 $3 $4 $5)"
	info="$info $1=[$4x$5]"
}
# check_size <tag>: not maximised, client size S1
check_size() {
	local g
	maximised "$w" && f="$f $1-maximised"
	g=$(framegeom "$w"); set -- "$1" $g
	{ near "${4:-0}" "$S1W" && near "${5:-0}" "$S1H"; } || f="$f $1-size($4x$5)"
	info="$info $1=[$4x$5]"
}
run() { # run <n> [view]: start, wait for the editor (default classic) and the window
	L=$d/run$1.log
	start "$a" "$d" "$L"
	if ! wait_count "$L" "^BRISBANE_EDITOR view=${2:-classic}" 1; then
		f="$f run$1-no-editor"; w=""; return 1
	fi
	sleep $((SETTLE + 1))
	w=$(mainwin)
	[ -n "$w" ] || { f="$f run$1-no-window"; return 1; }
}
end() { # end <n>
	kill -0 $ap 2>/dev/null || f="$f run$1-died"
	stop; [ "$rc" = 0 ] || f="$f run$1-exit=$rc"
}

pass=0 fail=0
for s in "$@"; do
	a=$(app_of "$s"); d=$O/$s
	if [ -z "$a" ]; then echo "MISSING $s" | tee -a "$O/summary.txt"; fail=$((fail + 1)); continue; fi
	rm -rf "$d"; mkdir -p "$d/home" "$d/cache" "$d/config/brisbane"
	printf 'view = classic\n' > "$d/config/brisbane/standalone.conf"
	f="" info="" S1W=0 S1H=0
	# run 1: first start maximised; restore, size, remember
	if run 1; then
		check_max max1
		import -window root "$d/run1-max.png" 2>/dev/null
		"$O/wmmax" "$w" remove; sleep "$SETTLE"
		xdotool windowsize "$w" $WANT; sleep "$SETTLE"
		set -- $(framegeom "$w"); S1W=${3:-0} S1H=${4:-0}
		maximised "$w" && f="$f run1-still-maximised"
		info="$info S1=[${S1W}x$S1H]"
		import -window root "$d/run1-sized.png" 2>/dev/null
		end 1
	else stop; fi
	# run 2: the remembered size; maximise
	if [ -z "$f" ] && run 2; then
		check_size size2
		import -window root "$d/run2-size.png" 2>/dev/null
		"$O/wmmax" "$w" add; sleep "$SETTLE"
		maximised "$w" || f="$f run2-not-maximised"
		end 2
	elif [ -z "$f" ]; then stop; fi
	# run 3: maximised again; restore gives S1
	if [ -z "$f" ] && run 3; then
		check_max max3
		if grep -q '^BRISBANE_EDITOR.* simple=[0-9]' "$L" && ! grep -q '^BRISBANE_EDITOR.* simple=-1,' "$L"; then
			n=$(grep -c '^BRISBANE_EDITOR view=classic' "$L")
			click "$L" simple || f="$f no-simple-button"
			wait_count "$L" '^BRISBANE_EDITOR view=simple' 1 || f="$f no-simple"
			sleep "$SETTLE"
			click "$L" classic || f="$f no-classic-button"
			wait_count "$L" '^BRISBANE_EDITOR view=classic' $((n + 1)) || f="$f no-classic-again"
			sleep $((SETTLE + 1))
			check_max switch3
		fi
		"$O/wmmax" "$w" remove; sleep "$SETTLE"
		check_size restore3
		import -window root "$d/run3-restore.png" 2>/dev/null
		sw=0
		if [ -z "$f" ] && ! grep -q '^BRISBANE_EDITOR.* simple=-1,' "$L"; then
			"$O/wmmax" "$w" add; sleep "$SETTLE"
			sw=1; n=$(grep -c '^BRISBANE_EDITOR view=simple' "$L")
			click "$L" simple || f="$f no-simple-button"
			wait_count "$L" '^BRISBANE_EDITOR view=simple' $((n + 1)) || f="$f no-simple-again"
			sleep "$SETTLE"
		fi
		end 3
	elif [ -z "$f" ]; then stop; fi
	# run 4: from Simple; restore in Classic gives S1
	if [ -z "$f" ] && [ "${sw:-0}" = 1 ]; then
		if run 4 simple; then
			click "$L" classic || f="$f no-classic-button"
			wait_count "$L" '^BRISBANE_EDITOR view=classic' 1 || f="$f no-classic4"
			sleep $((SETTLE + 1))
			check_max switch4
			"$O/wmmax" "$w" remove; sleep "$SETTLE"
			check_size restore4
			end 4
		else stop; fi
	fi
	if [ -z "$f" ]; then r=PASS; pass=$((pass + 1)); else r=FAIL; fail=$((fail + 1)); fi
	echo "$r $s$info$f" | tee -a "$O/summary.txt"
done
echo "classic-size: pass=$pass fail=$fail" | tee -a "$O/summary.txt"
[ "$fail" -eq 0 ]
