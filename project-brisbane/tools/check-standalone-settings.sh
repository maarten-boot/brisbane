#!/bin/bash
# T-V36 [S-V17] saved output device, T-V37 [S-V18] contrast from the Options menu (G28). Standalone apps on Xvfb.
# Per synth, own XDG_CONFIG_HOME/XDG_CACHE_HOME under <outdir>/<synth>:
#   T-V36 1. no settings: the app opens its preferred output P (stderr "preferred output", "audio ALSA ...") and saves it;
#         2. settings name another device: it opens that one (saved wins). The device: "Brisbane test output", an ALSA
#            null PCM with a hint in a private ~/.asoundrc (HOME=<outdir>/<synth>/home for every run; JUCE lists no
#            "null", and the raw card is often busy under PipeWire);
#         3. settings name a missing device: it opens P again (G28 fix; JUCE alone took ALSA "default").
#   T-V37 the header's Contrast menu (S-V21: Linux apps use the window manager's frame, JUCE's Options button is gone;
#         the button's screen centre from the BRISBANE_EDITOR line; keyboard: Down = AA, Down..., Return)
#         → AAA, then Max, then Custom 10:
#         stderr "contrast <name>", standalone.conf "contrast = <name>", and the highlighted first row (AA) drawn in
#         that preset's grey (from <app> --contrast-report; a 30x6 strip of the row); a restart reads the last choice.
#         Custom: the dialog's text field gets a click first (under Xvfb it has no keyboard focus).
# usage: check-standalone-settings.sh <builddir> <outdir> [synth ...]      (no synth: all with an app)
# env: WM (default xfwm4 --compositor=off), NOT_INSTR (skipped, default Mixer: same app code, no keyboard needed though)
# Part of Brisbane (GPLv3); see ../../CREDITS.
set -u
B=$(cd "${1:?builddir}" && pwd)
O=${2:?outdir}
shift 2
mkdir -p "$O"; O=$(cd "$O" && pwd)
NOT_INSTR=${NOT_INSTR-}
[ $# -eq 0 ] && set -- $(ls "$B/synths")

DISP=:${DISP:-$((90 + RANDOM % 9))}
Xvfb $DISP -screen 0 1920x1200x24 > "$O/xvfb.log" 2>&1 & XV=$!
sleep 1
export DISPLAY=$DISP
WM=${WM:-xfwm4 --compositor=off}
$WM > "$O/wm.log" 2>&1 & WMP=$!
trap 'kill $WMP $XV 2>/dev/null' EXIT
sleep 2

# start_app <app> <dir> <log>: start, wait for the window and the audio line (sets ap, win); stop_app: SIGTERM, sets rc
start_app() {
	HOME=$2/home XDG_CONFIG_HOME=$2/config XDG_CACHE_HOME=$2/cache BRISBANE_SIMPLE_REPORT=1 "$1" > "$2/app.out" 2> "$3" &
	ap=$!
	for i in $(seq 1 50); do
		win=$(xdotool search --pid $ap 2>/dev/null | head -1)
		[ -n "$win" ] && grep -q '^brisbane standalone: audio ' "$3" 2>/dev/null && break
		sleep 0.2
	done
	sleep 1
}
stop_app() {
	kill -TERM $ap 2>/dev/null
	for i in $(seq 1 50); do kill -0 $ap 2>/dev/null || break; sleep 0.2; done
	if kill -0 $ap 2>/dev/null; then kill -KILL $ap; rc=killed; else wait $ap; rc=$?; fi
}
audio_of() { sed -n 's/^brisbane standalone: audio ALSA "\(.*\)" [0-9]* Hz.*/\1/p' "$1" | head -1; }
set_saved() { sed -i "s/audioOutputDeviceName=\"[^\"]*\"/audioOutputDeviceName=\"$2\"/" "$1"; }
# geom <window>: X Y WIDTH HEIGHT of the client area on screen (xwininfo; xdotool is off by a native frame's title)
geom() {
	xwininfo -id "$1" 2>/dev/null | awk '/Absolute upper-left X/{x=$NF} /Absolute upper-left Y/{y=$NF}
		/^ *Width:/{w=$NF} /^ *Height:/{h=$NF} END{printf "X=%s\nY=%s\nWIDTH=%s\nHEIGHT=%s\n", x, y, w, h}'
}
# the header's Contrast button (screen centre from the last BRISBANE_EDITOR line of log $1)
contrast_xy() { grep '^BRISBANE_EDITOR' "$1" | tail -1 | sed -n 's/.* contrast=\([0-9]*\),\([0-9]*\).*/\1 \2/p'; }
# open the header's Contrast menu; keys follow
menu() {
	local xy; xy=$(contrast_xy "$L37")
	[ -n "$xy" ] || return 1
	set -- $xy "$@"
	CX=$1 CY=$2; shift 2
	xdotool mousemove "$CX" "$CY" click 1
	sleep 0.8
	for k in "$@"; do xdotool key "$k"; sleep 0.3; done
}
# pixels of colour $1 (RRGGBB) in a 30x6 strip of the highlighted first row right of its text, under the Contrast
# button (of 180)
row_pixels() {
	import -window root -crop 30x6+$((CX + 22))+$((CY + 21)) +repage "$2" 2>/dev/null
	convert "$2" -fill black +opaque "#$1" -fill white -opaque "#$1" -format '%[fx:round(mean*w*h)]' info: 2>/dev/null
}

pass=0 fail=0 skip=0
: > "$O/summary.txt"
for s in "$@"; do
	case " $NOT_INSTR " in *" $s "*) echo "SKIP $s" | tee -a "$O/summary.txt"; skip=$((skip + 1)); continue ;; esac
	app=$(find "$B/synths/$s" -path '*/Standalone/*' -type f -perm -u+x 2>/dev/null | head -1)
	[ -z "$app" ] && { echo "SKIP $s (no standalone app)" | tee -a "$O/summary.txt"; skip=$((skip + 1)); continue; }
	d=$O/$s; rm -rf "$d"; mkdir -p "$d/config" "$d/cache" "$d/home"
	ALT="Brisbane test output"
	# ALSA "default" = a null PCM too: JUCE's own fallback ("Default ALSA Output") is then never the sound server,
	# as on a desktop without pipewire-alsa (default = the raw card)
	printf 'pcm.!default {\n\ttype null\n}\n' > "$d/home/.asoundrc"
	printf 'pcm.brisbanetest {\n\ttype null\n\thint {\n\t\tshow on\n\t\tdescription "%s"\n\t}\n}\n' "$ALT" >> "$d/home/.asoundrc"
	why="" notes="" crlf=0

	# ---- T-V36
	start_app "$app" "$d" "$d/run1.log"; stop_app
	P=$(audio_of "$d/run1.log")
	st=$(ls "$d/config/brisbane/"*.settings 2>/dev/null | head -1)
	[ -n "$P" ] || why="$why run1-no-audio"
	[ "$rc" = 0 ] || why="$why run1-exit=$rc"
	if [ -z "$st" ] || ! grep -q "audioOutputDeviceName=\"$P\"" "$st"; then
		why="$why run1-not-saved"
	else
		set_saved "$st" "$ALT"
		start_app "$app" "$d" "$d/run2.log"; stop_app
		got=$(audio_of "$d/run2.log")
		[ "$got" = "$ALT" ] || why="$why saved-device-lost(got:$got)"
		set_saved "$st" "Brisbane missing device"
		start_app "$app" "$d" "$d/run3.log"; stop_app
		got=$(audio_of "$d/run3.log")
		[ "$got" = "$P" ] || why="$why missing-device-fallback(got:$got)"
	fi

	# ---- T-V37
	rm -rf "$d/config" "$d/cache"; mkdir -p "$d/config" "$d/cache"
	declare -A grey=()
	while read -r name col; do grey[$name]=$col; done < <("$app" --contrast-report 2>&1 |
		sed -n 's/.*contrast-report \([^ ]*\) highlighted text on highlight [0-9A-F]* on \([0-9A-F]*\) .*/\1 \2/p')
	conf=$d/config/brisbane/standalone.conf
	L37=$d/menu.log
	start_app "$app" "$d" "$L37"
	for i in $(seq 1 50); do grep -q '^BRISBANE_EDITOR' "$L37" && break; sleep 0.2; done
	n=0
	# name, keys in the header's Contrast menu (AA, AAA, Max, Custom), the name stored and logged
	for step in "AAA:Down Down Return" "Max:Down Down Down Return" "10.00:Down Down Down Down Return"; do
		name=${step%%:*}; keys=${step#*:}; n=$((n + 1))
		menu $keys || why="$why no-contrast-button"
		if [ "$name" = 10.00 ]; then
			sleep 1
			dw=""
			for w in $(xdotool search --pid $ap 2>/dev/null); do
				[ "$(xdotool getwindowname "$w" 2>/dev/null)" = Contrast ] && dw=$w
			done
			if [ -n "$dw" ]; then
				eval "$(geom "$dw")"
				xdotool mousemove $((X + WIDTH / 2)) $((Y + 102)) click 1; sleep 0.3
				xdotool key ctrl+a; sleep 0.2; xdotool type --delay 50 "10"; sleep 0.3; xdotool key Return
			else
				why="$why no-custom-dialog"
			fi
		fi
		sleep 1
		grep -q "^brisbane standalone: contrast $name " "$d/menu.log" || why="$why menu-$name-not-applied"
		tr -d '\r' < "$conf" 2>/dev/null | grep -qx "contrast = $name" || why="$why menu-$name-not-saved"
		grep -q $'\r' "$conf" 2>/dev/null && crlf=1
		# the menu again, its first row highlighted: the highlight in the new grey, none of the old
		menu Down
		sleep 0.5
		import -window root "$d/screen$n.png" 2>/dev/null
		px=$(row_pixels "${grey[$name]:-000001}" "$d/menu$n.png")
		xdotool key Escape; sleep 0.8
		[ "${px:-0}" -eq 180 ] || why="$why menu-$name-colour($px/180)"
		notes="$notes $name:#${grey[$name]:-?}"
	done
	stop_app
	[ "$rc" = 0 ] || why="$why menu-exit=$rc"
	start_app "$app" "$d" "$d/restart.log"; stop_app
	grep -q '^brisbane standalone: contrast 10.00 ' "$d/restart.log" || why="$why restart-not-10.00"
	unset grey
	[ $crlf = 1 ] && notes="$notes conf:CRLF"

	if [ -z "$why" ]; then
		echo "PASS $s  P=\"$P\"$notes" | tee -a "$O/summary.txt"; pass=$((pass + 1))
	else
		echo "FAIL $s ;$why  P=\"$P\"$notes" | tee -a "$O/summary.txt"; fail=$((fail + 1))
	fi
done
echo "pass=$pass fail=$fail skip=$skip total=$#" | tee -a "$O/summary.txt"
[ $fail -eq 0 ]
