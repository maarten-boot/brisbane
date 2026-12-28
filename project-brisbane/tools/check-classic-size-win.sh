#!/bin/bash
# T-V61 [S-V23] (G39): the Windows standalone's Classic size, under Wine with JUCE's own title bar (T-V58 is Linux).
# usage: check-classic-size-win.sh <builddir> <outdir> [synth...]   env: DISP (93), BY ("-300 -200": corner drag), TOL (4)
# <outdir> is emptied first. Shards run side by side with their own DISP and <outdir>.
#  run 1: no saved size -> covers the work area; maximise button -> smaller; corner dragged by BY (S1); close
#  run 2: size S1; maximise button -> work area; close
#  run 3: work area; Simple and back to Classic: work area; maximise button -> S1, centred; close
# Part of Brisbane (GPLv3); see ../../CREDITS.
set -u
B=$(cd "$1" && pwd); O=$2; shift 2
rm -rf "$O"; mkdir -p "$O"; O=$(cd "$O" && pwd)
DISP=${DISP:-93} BY=${BY:--300 -200} TOL=${TOL:-4}
[ $# -eq 0 ] && set -- $(ls "$B/synths")
[ -e /tmp/.X$DISP-lock ] && { echo "display :$DISP in use"; exit 2; }
export WINEPREFIX="$O/wineprefix" WINEDEBUG=-all DISPLAY=:$DISP BRISBANE_SIMPLE_REPORT=1
Xvfb :$DISP -screen 0 1920x1200x24 > /dev/null 2>&1 & XP=$!
sleep 1
xfwm4 --compositor=off > /dev/null 2>&1 & WP=$!
trap 'wineserver -k 2>/dev/null; kill $WP $XP 2>/dev/null' EXIT
wineboot -i > "$O/wineboot.log" 2>&1
: > "$O/summary.txt"
geom() { xwininfo -id "$wid" 2>/dev/null | awk '/Absolute upper-left X/{x=$NF} /Absolute upper-left Y/{y=$NF} /^ *Width:/{w=$NF} /^ *Height:/{h=$NF} END{print x+0,y+0,w+0,h+0}'; }
near() { [ $(($1 - $2)) -le "$TOL" ] && [ $(($2 - $1)) -le "$TOL" ]; }
full() { [ "$3" -ge 1880 ] && [ "$4" -ge 1120 ]; }
# A quick start after another app: for some seconds an invisible input-only window of Wine's explorer.exe covers the
# screen and takes the clicks. Wait (max 15 s) until the pointer is on the app's own window (counted: wine-overlay=).
overlay() {
	local i p; set -- $(geom); xdotool mousemove $(($1 + $3 / 4)) $(($2 + 16))
	for i in $(seq 1 75); do
		p=$(xdotool getmouselocation --shell | sed -n 's/^WINDOW=//p'); [ "$p" = "$wid" ] && break; sleep 0.2; done
	[ "$i" -gt 1 ] && ov=$((ov + 1)); [ "$p" = "$wid" ] || f="$f overlay-stays"; sleep 0.3; }
btn() { # btn <n>: title-bar button n from the right (0 close, 1 maximise)
	set -- "$1" $(geom); xdotool mousemove $(($2 + $4 - 20 - $1 * BW)) $(($3 + 16)); sleep 0.3; g0=$(geom); xdotool click 1
	for i in $(seq 1 50); do [ "$(geom)" != "$g0" ] && break; [ "$1" = 0 ] && break; sleep 0.2; done; sleep 0.8; }
view() { # view <simple|classic>: header button
	local xy; xy=$(grep 'BRISBANE_EDITOR' "$L" | tail -1 | sed -n "s/.* $1=\([0-9]*\),\([0-9]*\).*/\1 \2/p")
	[ -n "$xy" ] || { f="$f no-$1-button"; return 1; }
	xdotool mousemove $xy; sleep 0.3; xdotool click 1
	for i in $(seq 1 50); do grep 'BRISBANE_EDITOR' "$L" | tail -1 | grep -q "view=$1 " && break; sleep 0.2; done; sleep 1
	grep 'BRISBANE_EDITOR' "$L" | tail -1 | grep -q "view=$1 " || { f="$f no-$1"; return 1; }; }
start() { # start <run>
	L=$d/run$1.log; wine "$e" > "$L" 2>&1 & ap=$!
	for i in $(seq 1 300); do grep -q 'BRISBANE_EDITOR view=classic' "$L" && break; sleep 0.2; done
	sleep 2.5; wid=$(xdotool search --name "^$prod\$" 2>/dev/null | head -1)
	[ -n "$wid" ] || { f="$f run$1-no-window"; return 1; }; overlay; }
stop() { # stop <run>
	sleep 1; import -window root "$d/run$1-end.png" 2>/dev/null
	btn 0; for i in $(seq 1 40); do kill -0 $ap 2>/dev/null || break; sleep 0.5; done
	if kill -0 $ap 2>/dev/null; then f="$f run$1-no-exit"; kill $ap; wineserver -k; else wait $ap; rc=$?; [ $rc = 0 ] || f="$f run$1-rc=$rc"; fi; sleep 1; }
BW=${BW:-31}; pass=0 fail=0
for s in "$@"; do
	e=$(find "$B/synths/$s" -path '*/Standalone/*.exe' | head -1); d=$O/$s; mkdir -p "$d"; f="" i1="" ov=0
	[ -n "$e" ] || { echo "FAIL $s no-exe" | tee -a "$O/summary.txt"; fail=$((fail+1)); continue; }
	prod=$(basename "$e" .exe); rm -rf "$WINEPREFIX/drive_c/users/$USER/AppData/Roaming/"*
	if start 1; then
		g1=$(geom); full $g1 || f="$f run1-not-full"
		import -window root "$d/run1-start.png"
		btn 1; g2=$(geom); full $g2 && f="$f run1-restore-stuck"
		read -r x y w h <<< "$g2"; read -r bx by <<< "$BY"
		cx=$((x + w - 7)) cy=$((y + h - 7))
		xdotool mousemove $cx $cy; sleep 0.3; xdotool mousedown 1; sleep 0.2
		for k in 1 2 3 4; do xdotool mousemove $((cx + bx * k / 4)) $((cy + by * k / 4)); sleep 0.2; done
		xdotool mouseup 1; sleep 1.5; g3=$(geom); read -r _ _ SW SH <<< "$g3"
		{ near $SW $w && near $SH $h; } && f="$f run1-not-sized"
		i1="start=[$g1] restored=[$g2] S1=[$g3]"; stop 1
	fi
	if start 2; then
		g=$(geom); read -r _ _ w h <<< "$g"; { near $w $SW && near $h $SH; } || f="$f run2-size"
		btn 1; g2=$(geom); full $g2 || f="$f run2-not-full"; i1="$i1 run2=[$g] max=[$g2]"; stop 2
	fi
	if start 3; then
		g=$(geom); full $g || f="$f run3-not-full"
		{ ! grep -q 'BRISBANE_EDITOR.* simple=[0-9]' "$L" || { view simple && view classic; }; } # Mixer has no Simple view
		 g=$(geom); full $g || f="$f run3-switch-not-full"
		btn 1; g2=$(geom); read -r x y w h <<< "$g2"; { near $w $SW && near $h $SH; } || f="$f run3-restore"
		{ near $x $(((1920 - w) / 2)) && near $y $(((1200 - h) / 2)); } || f="$f run3-not-centred"
		i1="$i1 run3=[$g] restored=[$g2]"; stop 3
	fi
	if [ -z "$f" ]; then r=PASS; pass=$((pass+1)); else r=FAIL; fail=$((fail+1)); fi
	echo "$r $s $i1 wine-overlay=$ov$f" | tee -a "$O/summary.txt"
done
echo "classic-size-win: pass=$pass fail=$fail" | tee -a "$O/summary.txt"
[ $fail -eq 0 ]
