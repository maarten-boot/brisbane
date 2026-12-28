#!/bin/bash
# T-V49..T-V52 [S-V21] (P4.7): window and view of the standalone apps on Xvfb + xfwm4, with a dock window (strutwin.c)
# reserving STRUT px at the bottom like an XFCE panel.
# usage: check-window-view.sh <builddir> <outdir> [synth...]
# Per synth, a private HOME/XDG dirs with standalone.conf "view = simple", BRISBANE_SIMPLE_REPORT=1:
#   T-V49 the Simple view opens maximised (_NET_WM_STATE_MAXIMIZED_VERT/HORZ) in the window manager's frame
#         (parent is not the root), its client area filling _NET_WORKAREA under the frame's title (the panel left
#         free); Classic: not maximised,
#         narrower than the work area; Simple again: maximised.
#   T-V50 header Options → first item (Audio/MIDI Settings...) opens JUCE's settings dialog.
#   T-V51 BRISBANE_SIMPLE size=compact by default; the size button gives size=normal with a wider preferred width;
#         a restart keeps normal (processor state).
#   T-V52 onoff (0/1 parameters shown as On/Off buttons) and toggles listed; toggles + faders + choices = params.
# CLASSIC_ONLY synths (default Mixer): Classic, not maximised, Options works.
# env: STRUT (40), CLASSIC_ONLY
# Part of Brisbane (GPLv3); see ../../CREDITS.
set -u
B=$(cd "$1" && pwd); O=$2; shift 2
mkdir -p "$O"; O=$(cd "$O" && pwd)
[ $# -eq 0 ] && set -- $(ls "$B/synths")
STRUT=${STRUT:-40} CLASSIC_ONLY=${CLASSIC_ONLY-Mixer}
HERE=$(cd "$(dirname "$0")" && pwd)
: > "$O/summary.txt"
cc -O1 -Wall -o "$O/strutwin" "$HERE/strutwin.c" -lX11 || exit 1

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
last_editor() { grep '^BRISBANE_EDITOR' "$1" | tail -1; }
click() { # click <log> <classic|simple|size|options>
	local xy
	xy=$(last_editor "$1" | sed -n "s/.* $2=\([0-9]*\),\([0-9]*\).*/\1 \2/p")
	[ -n "$xy" ] && [ "${xy%% *}" != -1 ] || return 1
	set -- $xy
	xdotool mousemove "$1" "$2" click 1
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
native() { # the client is reparented into a frame
	local root par
	root=$(xwininfo -root | sed -n 's/.*Window id: \(0x[0-9a-f]*\).*/\1/p')
	par=$(xwininfo -tree -id "$1" | sed -n 's/.*Parent window id: \(0x[0-9a-f]*\).*/\1/p')
	[ -n "$par" ] && [ "$par" != "$root" ]
}
# check_fill <tag>: maximised, framed, frame = work area
check_fill() {
	local w g
	w=$(mainwin); [ -n "$w" ] || { f="$f $1-no-window"; return; }
	native "$w" || f="$f $1-no-native-frame"
	maximised "$w" || f="$f $1-not-maximised"
	g=$(framegeom "$w"); set -- "$1" $g
	# the client area: full work-area width, from under the frame's title to the work area's bottom
	{ [ "${2:-x}" = "$WAX" ] && [ "${4:-0}" = "$WAW" ] && [ "${3:-0}" -ge "$WAY" ] && [ "${3:-0}" -lt $((WAY + 60)) ] &&
		[ $(($3 + $5)) -eq $((WAY + WAH)) ]; } || f="$f $1-area($2 $3 $4 $5)"
	info="$info $1=[$2 $3 $4 $5]"
}
# check_classic <tag>: not maximised, narrower than the work area
check_classic() {
	local w g
	w=$(mainwin); [ -n "$w" ] || { f="$f $1-no-window"; return; }
	maximised "$w" && f="$f $1-maximised"
	g=$(framegeom "$w"); set -- "$1" $g
	[ "${4:-9999}" -lt "$WAW" ] || f="$f $1-width($4)"
	info="$info $1=[$2 $3 $4 $5]"
}
# check_options: Options → Audio/MIDI Settings dialog
check_options() {
	click "$1" options || { f="$f no-options"; return; }
	sleep 0.8; xdotool key Down; sleep 0.3; xdotool key Return; sleep 1.5
	local found=""
	for w in $(xdotool search --pid "$ap" 2>/dev/null); do
		case "$(xdotool getwindowname "$w" 2>/dev/null)" in *"Audio/MIDI Settings"*) found=$w ;; esac
	done
	[ -n "$found" ] || f="$f no-settings-dialog"
	import -window root "$d/options.png" 2>/dev/null
	xdotool key Escape; sleep 0.5
}
sv() { echo "$1" | sed -n "s/.* $2=\([a-z0-9]*\).*/\1/p"; }

pass=0 fail=0
for s in "$@"; do
	a=$(app_of "$s"); d=$O/$s; L=$d/run1.log
	if [ -z "$a" ]; then echo "MISSING $s" | tee -a "$O/summary.txt"; fail=$((fail + 1)); continue; fi
	rm -rf "$d"; mkdir -p "$d/home" "$d/cache" "$d/config/brisbane"
	printf 'view = simple\nclassic = native\n' > "$d/config/brisbane/standalone.conf"
	f="" info=""
	start "$a" "$d" "$L"
	case " $CLASSIC_ONLY " in *" $s "*)
		if wait_count "$L" '^BRISBANE_EDITOR view=classic' 1; then
			sleep 1; check_classic classic; check_options "$L"
		else f="$f no-editor"; fi
		stop; [ "$rc" = 0 ] || f="$f exit=$rc"
		if [ -z "$f" ]; then r=PASS; pass=$((pass + 1)); else r=FAIL; fail=$((fail + 1)); fi
		echo "$r $s classic-only$info$f" | tee -a "$O/summary.txt"; continue ;;
	esac
	if ! wait_count "$L" '^BRISBANE_EDITOR view=simple' 1; then
		f="$f no-simple-editor"
	else
		sleep 1
		check_fill fill1
		import -window root "$d/simple-compact.png" 2>/dev/null
		l1=$(grep -m1 '^BRISBANE_SIMPLE ' "$L")
		p=$(sv "$l1" params) fa=$(sv "$l1" faders) t=$(sv "$l1" toggles) c=$(sv "$l1" choices)
		oo=$(sv "$l1" onoff) z1=$(sv "$l1" size) w1=$(sv "$l1" width) cut1=$(sv "$l1" names-cut)
		[ "$z1" = compact ] || f="$f default-size=$z1"
		[ $((fa + t + c)) -eq "${p:-0}" ] || f="$f controls"
		info="$info onoff=$oo toggles=$t faders=$fa compact-width=$w1 compact-cut=$cut1"
		# T-V51: Normal
		click "$L" size || f="$f no-size-button"
		if wait_count "$L" '^BRISBANE_SIMPLE ' 2 && wait_count "$L" '^BRISBANE_EDITOR view=simple' 2; then
			l2=$(grep '^BRISBANE_SIMPLE ' "$L" | sed -n 2p)
			z2=$(sv "$l2" size) w2=$(sv "$l2" width) cut2=$(sv "$l2" names-cut)
			[ "$z2" = normal ] || f="$f size-not-normal($z2)"
			[ "${w2:-0}" -gt "${w1:-0}" ] || f="$f normal-not-wider($w2)"
			info="$info normal-width=$w2 normal-cut=$cut2"
			sleep 1; import -window root "$d/simple-normal.png" 2>/dev/null
		else f="$f no-normal"; fi
		# T-V49: Classic, then Simple again
		click "$L" classic || f="$f no-classic-button"
		if wait_count "$L" '^BRISBANE_EDITOR view=classic' 1; then
			sleep 1; check_classic classic
		else f="$f no-classic"; fi
		click "$L" simple || f="$f no-simple-button"
		if wait_count "$L" '^BRISBANE_EDITOR view=simple' 3; then
			sleep 1; check_fill fill2
		else f="$f no-simple-again"; fi
		# T-V50
		check_options "$L"
	fi
	kill -0 $ap 2>/dev/null || f="$f died"
	stop; [ "$rc" = 0 ] || f="$f exit=$rc"
	# T-V51: restart keeps Normal
	L2=$d/run2.log
	start "$a" "$d" "$L2"
	if wait_count "$L2" '^BRISBANE_SIMPLE ' 1; then
		z=$(sv "$(grep -m1 '^BRISBANE_SIMPLE ' "$L2")" size)
		info="$info reopen=$z"
		[ "$z" = normal ] || f="$f size-not-restored"
	else f="$f no-reopen"; fi
	stop
	if [ -z "$f" ]; then r=PASS; pass=$((pass + 1)); else r=FAIL; fail=$((fail + 1)); fi
	echo "$r $s$info$f" | tee -a "$O/summary.txt"
done
echo "window: pass=$pass fail=$fail" | tee -a "$O/summary.txt"
[ "$fail" -eq 0 ]
