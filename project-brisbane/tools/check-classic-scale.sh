#!/bin/bash
# T-V57 [S-V22] (G29): the Classic view follows window resizes on Xvfb + xfwm4. Per synth, the standalone app (private
# HOME/XDG, standalone.conf "view = classic") is sized to 1x, 2x, 3x and back to 2x of its first panel size (the header
# keeps its height); each screenshot,
# taken after SETTLE s, must show the header's Options button at the window's right edge (a window that kept its old
# picture fails: G29 JUCE Xlib-queue stall) and the window must have the size asked for.
# Screenshots: <outdir>/<synth>/w1.png, w2.png, w3.png, shrink.png.
# usage: check-classic-scale.sh <builddir> <outdir> [synth...]
# env: HIDPI=1 display scale 2 (GSettings keyfile backend, scaling-factor 2; steps 2x and back to 1x), SETTLE (1.5),
#      RUNS (1) per synth
# Part of Brisbane (GPLv3); see ../../CREDITS.
set -u
B=$(cd "$1" && pwd); O=$2; shift 2
SRC=$(cd "$(dirname "$0")/../../vst3-modern/synths" && pwd)
mkdir -p "$O"; O=$(cd "$O" && pwd)
[ $# -eq 0 ] && set -- $(ls "$B/synths")
SETTLE=${SETTLE:-1.5} RUNS=${RUNS:-1} HIDPI=${HIDPI:-0}
: > "$O/summary.txt"

DISP=:${DISP:-$((90 + RANDOM % 9))}
Xvfb $DISP -screen 0 4000x3200x24 > "$O/xvfb.log" 2>&1 & XV=$!
sleep 1
export DISPLAY=$DISP
xfwm4 --compositor=off > "$O/wm.log" 2>&1 & WMP=$!
sleep 2
ap=
trap 'kill $ap $WMP $XV 2>/dev/null' EXIT

geom() { xwininfo -id "$1" 2>/dev/null | awk '/Absolute upper-left X/{x=$NF} /Absolute upper-left Y/{y=$NF}
	/^ *Width:/{w=$NF} /^ *Height:/{h=$NF} END{print x, y, w, h}'; }
shot() { # shot <win> <png>
	local X Y W H
	read -r X Y W H <<< "$(geom "$1")"
	import -window root -crop "${W}x${H}+$X+$Y" +repage "$2" 2>/dev/null
	echo "$W $H"
}
# the header's Options button: dark border pixels near the right edge of row 15 (header scale 1) or 30 (scale 2)
fresh() {
	python3 -I - "$1" "$2" << 'EOF'
import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert('L'); W = im.width; y = 15 * int(sys.argv[2])
sys.exit(0 if sum(1 for x in range(max(0, W - 90 * int(sys.argv[2])), W - 5) if im.getpixel((x, y)) < 200) >= 2 else 1)
EOF
}

pass=0 fail=0
for s in "$@"; do
	app=$(find "$B/synths/$s" -path '*Standalone/*' -type f -perm -u+x 2>/dev/null | head -1)
	[ -n "$app" ] || { echo "SKIP $s (no Standalone app)" | tee -a "$O/summary.txt"; continue; }
	for run in $(seq 1 "$RUNS"); do
		d=$O/$s; [ "$RUNS" -gt 1 ] && d=$O/$s/run$run
		rm -rf "$d/home" "$d/config" "$d/cache"
		mkdir -p "$d/home" "$d/config/brisbane" "$d/cache"
		printf 'view = classic\nclassic = native\n' > "$d/config/brisbane/standalone.conf"
		sc=1 envx=
		if [ "$HIDPI" = 1 ]; then
			sc=2 envx=GSETTINGS_BACKEND=keyfile
			mkdir -p "$d/config/glib-2.0/settings"
			printf '[org/gnome/desktop/interface]\nscaling-factor=uint32 2\n' > "$d/config/glib-2.0/settings/keyfile"
		fi
		env HOME="$d/home" XDG_CONFIG_HOME="$d/config" XDG_CACHE_HOME="$d/cache" $envx "$app" > "$d/app.out" 2> "$d/app.err" &
		ap=$!
		win=
		for i in $(seq 1 100); do
			win=$(xdotool search --onlyvisible --pid $ap 2>/dev/null | tail -1)
			[ -n "$win" ] && break
			sleep 0.1
		done
		sleep 2
		bad=
		if [ -z "$win" ]; then
			bad="no window"
		else
			xdotool windowmove "$win" 0 0; sleep 1
			read -r W0 H0 <<< "$(shot "$win" "$d/w1.png")"
			PW=$(sed -n 's/^#define BJ_WIDTH \([0-9]*\).*/\1/p' "$SRC/$s/Source/BrightonBridge.h" 2>/dev/null)
			PW=${PW:-$W0}
			# fixed part above the panel: the header (30 px x scale), Mixer has one more strip
			PH=$(sed -n 's/^#define BJ_HEIGHT \([0-9]*\).*/\1/p' "$SRC/$s/Source/BrightonBridge.h" 2>/dev/null)
			PH=${PH:-$(((H0 - 30 * sc) / sc))}
			fresh "$d/w1.png" $sc || bad="$bad w1-stale"
			steps="w2:2 w3:3 shrink:2"
			[ "$HIDPI" = 1 ] && steps="w2:2 shrink:1"
			for step in $steps; do
				n=${step%%:*} f=${step##*:}
				# the fixed part keeps its height; the panel scales. A panel narrower than the
				# header's minimum (RhodesBassPiano) starts at that minimum: scale its native width instead
				pw=$((W0 / sc)); [ "$PW" -lt "$pw" ] && pw=$PW
				ww=$((pw * sc * f)); [ "$ww" -lt "$W0" ] && ww=$W0
				want="$ww $((PH * sc * f + H0 - PH * sc))"
				xdotool windowsize "$win" $want; sleep "$SETTLE"
				read -r W H <<< "$(shot "$win" "$d/$n.png")"
				[ "$W $H" = "$want" ] || bad="$bad $n-size=${W}x$H"
				fresh "$d/$n.png" $sc || bad="$bad $n-stale"
			done
		fi
		kill -TERM $ap 2>/dev/null
		for i in $(seq 1 50); do kill -0 $ap 2>/dev/null || break; sleep 0.2; done
		kill -KILL $ap 2>/dev/null
		wait $ap 2>/dev/null
		tag=$s; [ "$RUNS" -gt 1 ] && tag="$s run $run"
		if [ -z "$bad" ]; then
			echo "PASS $tag first=${W0}x$H0" | tee -a "$O/summary.txt"; pass=$((pass + 1))
		else
			echo "FAIL $tag:$bad" | tee -a "$O/summary.txt"; fail=$((fail + 1))
		fi
	done
done
echo "classic-scale: pass=$pass fail=$fail" | tee -a "$O/summary.txt"
[ $fail -eq 0 ]
