#!/bin/bash
# T-V47 [S-V20] (P4.7): the Schematic view, through the standalone apps on Xvfb.
# usage: check-schematic-view.sh <builddir> <outdir> [synth...]   (default: all synths)
# Per synth, a private HOME/XDG dirs with standalone.conf "view = schematic":
#   synth with a diagram: opens in the Schematic view; BRISBANE_SCHEMATIC problems=0 (diagram vs parameter ids and
#     Simple view modules, no overlap, an output block; with BRISBANE_SIMPLE_SELFTEST=1 every edge condition turns its
#     edge on and off); schematic.png; then every block that names a module is clicked: the Simple view opens on that
#     module (BRISBANE_SCHEMATIC_OPEN PASS), the Schematic button brings the drawing back; layered synths: each layer
#     button in turn (BRISBANE_SCHEMATIC_LAYERS), then that layer's blocks; SIGTERM, start again: the
#     saved view (schematic) wins.
#   synth without one: no Schematic button (schematic=-1,-1), the config value falls back to Classic.
set -u
B=$(cd "$1" && pwd); O=$2; shift 2
mkdir -p "$O"; O=$(cd "$O" && pwd)
[ $# -eq 0 ] && set -- $(ls "$B/synths")
: > "$O/summary.txt"

DISP=:${DISP:-$((90 + RANDOM % 9))}
Xvfb $DISP -screen 0 1920x1200x24 > "$O/xvfb.log" 2>&1 & XV=$!
sleep 1
export DISPLAY=$DISP
xfwm4 --compositor=off > "$O/wm.log" 2>&1 & WMP=$!
trap 'kill $WMP $XV 2>/dev/null' EXIT
sleep 2

app_of() { find "$B/synths/$1" -path '*Standalone/*' -type f -perm -u+x 2>/dev/null | head -1; }
wait_count() { # wait_count <file> <pattern> <n> [tenths]
	for i in $(seq 1 "${4:-300}"); do
		[ "$(grep -c "$2" "$1" 2>/dev/null)" -ge "$3" ] && return 0
		sleep 0.1
	done
	return 1
}
last_editor() { grep '^BRISBANE_EDITOR' "$1" | tail -1; }
xy_of() { sed -n "s/.* $2=\(-\{0,1\}[0-9]*\),\(-\{0,1\}[0-9]*\).*/\1 \2/p" <<< "$1"; }
# geom <window>: X Y WIDTH HEIGHT of the client area on screen (xwininfo absolute position)
geom() {
	xwininfo -id "$1" 2>/dev/null | awk '/Absolute upper-left X/{x=$NF} /Absolute upper-left Y/{y=$NF}
		/^ *Width:/{w=$NF} /^ *Height:/{h=$NF} END{printf "X=%s\nY=%s\nWIDTH=%s\nHEIGHT=%s\n", x, y, w, h}'
}
shot() {
	local win
	win=$(xdotool search --pid "$1" 2>/dev/null | tail -1)
	[ -n "$win" ] || return 1
	eval "$(geom "$win")" # S-V21: xwininfo, xdotool is off by the frame title under a native frame
	import -window root -crop "${WIDTH}x${HEIGHT}+$X+$Y" +repage "$2" 2>/dev/null
}
start() {
	HOME=$2/home XDG_CONFIG_HOME=$2/config XDG_CACHE_HOME=$2/cache BRISBANE_SIMPLE_SELFTEST=1 "$1" > "$2/app.out" 2> "$3" &
	ap=$!
}
stop() {
	kill -TERM $ap 2>/dev/null
	for i in $(seq 1 50); do kill -0 $ap 2>/dev/null || break; sleep 0.2; done
	if kill -0 $ap 2>/dev/null; then kill -KILL $ap; rc=killed; else wait $ap; rc=$?; fi
}

pass=0 fail=0
for s in "$@"; do
	a=$(app_of "$s"); d=$O/$s; L=$d/run1.log
	if [ -z "$a" ]; then echo "MISSING $s" | tee -a "$O/summary.txt"; fail=$((fail + 1)); continue; fi
	rm -rf "$d"; mkdir -p "$d/home" "$d/cache" "$d/config/brisbane"
	printf 'view = schematic\n' > "$d/config/brisbane/standalone.conf"
	f="" info=""
	start "$a" "$d" "$L"
	if ! wait_count "$L" '^BRISBANE_EDITOR' 1; then
		f="$f no-editor"
	else
		ed=$(last_editor "$L")
		v=$(sed -n 's/.*view=\([a-z]*\).*/\1/p' <<< "$ed")
		if [ "$(xy_of "$ed" schematic)" = "-1 -1" ]; then
			info="no-diagram view=$v"
			[ "$v" = classic ] || f="$f not-classic"
		else
			[ "$v" = schematic ] || f="$f view=$v"
			wait_count "$L" '^BRISBANE_SCHEMATIC_AT' 1 || f="$f no-at"
			line=$(grep -m1 '^BRISBANE_SCHEMATIC ' "$L")
			n() { sed -n "s/.* $1=\([0-9]*\).*/\1/p" <<< "$line"; }
			info="blocks=$(n blocks) edges=$(n edges) solid=$(n solid) used=$(n used) conds=$(n conds) problems=$(n problems)"
			[ "$(n problems)" = 0 ] || f="$f problems"
			grep '^BRISBANE_SCHEMATIC_PROBLEM' "$L" >> "$O/problems.txt"
			sleep 0.5
			shot $ap "$d/schematic.png"
			cnt() { grep -c "$1" "$L"; }
			# layered synths: every layer button in turn (it re-prints the AT line), its blocks clicked as below
			layers=$(grep '^BRISBANE_SCHEMATIC_LAYERS' "$L" | tail -1 | tr ' ' '\n' | grep '=' | grep -v '^shown=' | cut -d= -f1)
			[ -n "$layers" ] || layers=-
			k=0 opened=0 nl=0
			for ly in $layers; do
				if [ "$ly" != - ]; then
					nl=$((nl + 1))
					shown=$(grep '^BRISBANE_SCHEMATIC_LAYERS' "$L" | tail -1 | sed -n 's/.* shown=\([^ ]*\).*/\1/p')
					if [ "$shown" != "$ly" ]; then
						lxy=$(grep '^BRISBANE_SCHEMATIC_LAYERS' "$L" | tail -1 | tr ' ' '\n' | sed -n "s/^$ly=//p")
						na=$(cnt '^BRISBANE_SCHEMATIC_AT')
						xdotool mousemove ${lxy%,*} ${lxy#*,} click 1
						wait_count "$L" '^BRISBANE_SCHEMATIC_AT' $((na + 1)) || { f="$f no-layer-$ly"; break; }
					fi
					shot $ap "$d/schematic-$ly.png"
				fi
				at=$(grep '^BRISBANE_SCHEMATIC_AT' "$L" | tail -1 | sed 's/^BRISBANE_SCHEMATIC_AT//')
				for item in $at; do
					id=${item%%=*}
					xy=$(grep '^BRISBANE_SCHEMATIC_AT' "$L" | tail -1 | tr ' ' '\n' | sed -n "s/^$id=//p")
					k=$((k + 1))
					no=$(cnt '^BRISBANE_SCHEMATIC_OPEN'); ns=$(cnt '^BRISBANE_EDITOR view=simple'); na=$(cnt '^BRISBANE_SCHEMATIC_AT')
					xdotool mousemove ${xy%,*} ${xy#*,} click 1
					if ! wait_count "$L" '^BRISBANE_SCHEMATIC_OPEN' $((no + 1)) 50; then f="$f open-$id"; break 2; fi
					grep '^BRISBANE_SCHEMATIC_OPEN' "$L" | tail -1 | grep -q ' PASS$' && opened=$((opened + 1)) || f="$f open-$id"
					wait_count "$L" '^BRISBANE_EDITOR view=simple' $((ns + 1)) || { f="$f no-simple-$id"; break 2; }
					[ $k -eq 1 ] && shot $ap "$d/opened.png"
					sxy=$(xy_of "$(last_editor "$L")" schematic)
					xdotool mousemove $sxy click 1
					wait_count "$L" '^BRISBANE_SCHEMATIC_AT' $((na + 1)) || { f="$f no-back-$id"; break 2; }
				done
			done
			[ $nl -gt 0 ] && info="$info layers=$nl"
			info="$info opened=$opened/$k"
		fi
		kill -0 $ap 2>/dev/null || f="$f died"
	fi
	stop
	[ "$rc" = 0 ] || f="$f exit=$rc"
	case "$info" in no-diagram*) ;; *)
		L2=$d/run2.log
		start "$a" "$d" "$L2"
		if wait_count "$L2" '^BRISBANE_EDITOR' 1; then
			v=$(last_editor "$L2" | sed -n 's/.*view=\([a-z]*\).*/\1/p'); info="$info reopen=$v"
			[ "$v" = schematic ] || f="$f state-not-restored"
		else f="$f no-reopen"; fi
		stop ;;
	esac
	if [ -z "$f" ]; then r=PASS; pass=$((pass + 1)); else r=FAIL; fail=$((fail + 1)); fi
	echo "$r $s $info$f" | tee -a "$O/summary.txt"
done
echo "schematic: pass=$pass fail=$fail" | tee -a "$O/summary.txt"
[ $fail -eq 0 ]
