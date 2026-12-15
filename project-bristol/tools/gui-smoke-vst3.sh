#!/bin/bash
# GUI smoke test of built VST3 plugins in mini-daw, on a private Xvfb display.
# Per plugin, in its own mini-daw run: scan, load on a MIDI track, open and
# close the editor twice, check it is still loaded. No audio device (audio = Phase 4).
# usage: gui-smoke-vst3.sh <builddir> <outdir> [synth folder ...]   (default: all built)
# env: WM (window manager command, default xfwm4 --compositor=off), MINIDAW (default ../mini-daw/build/src/mini-daw next to this repo), WAIT (editor seconds, default 2)
# Output: <outdir>/<synth>/{config, script, report, log}, <outdir>/summary.txt
set -u
TOP=$(cd "$(dirname "$0")/../.." && pwd)
MINIDAW=${MINIDAW:-$TOP/../mini-daw/build/src/mini-daw}
WAIT=${WAIT:-2}
B=$(cd "$1" && pwd); O=$2; shift 2
[ -x "$MINIDAW" ] || { echo "no mini-daw at $MINIDAW (set MINIDAW)"; exit 2; }
mkdir -p "$O"; O=$(cd "$O" && pwd)

if [ $# -eq 0 ]; then
	set -- $(ls "$B/synths")
fi

DISP=:$((90 + RANDOM % 9))
Xvfb $DISP -screen 0 1920x1200x24 > "$O/xvfb.log" 2>&1 & XV=$!
sleep 1
export DISPLAY=$DISP
# A window manager: without one, JUCE editors hit X BadAtom (atom 0) on X_GetProperty.
WM=${WM:-xfwm4 --compositor=off}
$WM > "$O/wm.log" 2>&1 & WMP=$!
trap 'kill $WMP $XV 2>/dev/null' EXIT
sleep 2

: > "$O/summary.txt"
for s in "$@"; do
	bundle=$(find "$B/synths/$s" -path '*/VST3/*.vst3' -prune -name '*.vst3' 2>/dev/null | head -1)
	W="$O/$s"; rm -rf "$W"; mkdir -p "$W/home" "$W/cfg" "$W/takes" "$W/project" "$W/vst3"
	if [ -z "$bundle" ]; then
		echo "NOBUNDLE $s" | tee -a "$O/summary.txt"; continue
	fi
	name=$(basename "$bundle" .vst3)
	if grep -q "IS_SYNTH FALSE" "$TOP/vst3-modern/synths/$s/CMakeLists.txt" 2>/dev/null; then
		echo "SKIP $s ($name: not an instrument, mini-daw loads instruments only)" | tee -a "$O/summary.txt"; continue
	fi
	ln -s "$bundle" "$W/vst3/"
	cat > "$W/cfg/config.ini" <<-EOF
	[audio]
	input_device = (none)
	output_device = (none)
	[recording]
	folder = "$W/takes"
	[instruments]
	folder1 = "$W/vst3"
	EOF
	cat > "$W/project/project.json" <<-'EOF'
	{"format": "mini-daw project", "version": 1, "sampleRate": 48000, "tracks": [
	  {"number": 1, "name": "Keys", "kind": "midi", "midiInput": "", "midiChannel": 0,
	   "midiOutput": "", "armed": false, "volumeDb": 0, "mute": false, "solo": false,
	   "take": "", "takeStart": 0}]}
	EOF
	cat > "$W/script.txt" <<-EOF
	stop-on-failure on
	open "$W/project"
	scan
	instrument 1 "$name"
	wait-for 20 tracks.1.loaded == true
	edit 1
	wait $WAIT
	close-edit 1
	edit 1
	wait $WAIT
	close-edit 1
	expect tracks.1.loaded true
	EOF
	HOME="$W/home" XDG_CONFIG_HOME= timeout 120 "$MINIDAW" --config "$W/cfg/config.ini" \
		--script "$W/script.txt" > "$W/stdout.log" 2>&1
	rc=$?
	cp "$W/cfg/mini-daw.log" "$W/" 2>/dev/null
	case $rc in
	0) r=PASS ;; 124) r=TIMEOUT ;; 1) r=FAIL ;; *) r="RC$rc" ;;
	esac
	echo "$r $s ($name)" | tee -a "$O/summary.txt"
done
echo "pass=$(grep -c ^PASS "$O/summary.txt") skip=$(grep -c ^SKIP "$O/summary.txt") total=$(wc -l < "$O/summary.txt")" | tee -a "$O/summary.txt"
