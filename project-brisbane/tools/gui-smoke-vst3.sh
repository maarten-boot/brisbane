#!/bin/bash
# GUI smoke test of built VST3 plugins in mini-daw, on a private Xvfb display.
# Per plugin, in its own mini-daw run: scan, load on a MIDI track, open and
# close the editor twice, check it is still loaded. No audio device (audio = Phase 4).
# usage: gui-smoke-vst3.sh <builddir> <outdir> [synth folder | A+B[+...] ...]   (default: all built, one by one)
#   A+B: load those plugins together in one mini-daw (S-V4: no clashes), editors open at the same time.
# Also T-V4: bitmaps in $HOME/.cache/brisbane (one dir per distinct plugin), nothing new in $TMPDIR or /tmp
#   (CACHECHECK=0 skips the cache part, for builds before P3.4; XDG=1 sets XDG_CACHE_HOME and expects them there).
# T-V15b: the editor can draw. Its editor starts Brighton only when every bitmap of Source/BitmapManifest.h was
#   extracted, else it shows "bitmaps failed to extract" on grey: so the cache must hold one file per manifest path.
#   For a look, the root window is grabbed every second; the most colourful grab is kept as <outdir>/<synth>/screen.png
#   (colour count reported only: it does not separate a drawn panel from an empty editor reliably).
#   DRAWCHECK=0 skips both. The grab needs xwd and ImageMagick convert.
# T-V5: VST3DIR=<dir> loads the bundles of that name from <dir> (an installed or staged ~/.vst3) instead of the build tree.
# env: WM (window manager command, default xfwm4 --compositor=off), MINIDAW (default ../mini-daw/build/src/mini-daw next to this repo), WAIT (editor seconds, default 2)
# Output: <outdir>/<synth>/{config, script, report, log}, <outdir>/summary.txt
set -u
TOP=$(cd "$(dirname "$0")/../.." && pwd)
MINIDAW=${MINIDAW:-$TOP/../mini-daw/build/src/mini-daw}
WAIT=${WAIT:-2}
VST3DIR=${VST3DIR:-}
SYSTMP=${TMPDIR:-/tmp}
B=$(cd "$1" && pwd); O=$2; shift 2
[ -x "$MINIDAW" ] || { echo "no mini-daw at $MINIDAW (set MINIDAW)"; exit 2; }
mkdir -p "$O"; O=$(cd "$O" && pwd)

if [ $# -eq 0 ]; then
	set -- $(ls "$B/synths")
fi

DISP=:${DISP:-$((90 + RANDOM % 9))}
Xvfb $DISP -screen 0 1920x1200x24 > "$O/xvfb.log" 2>&1 & XV=$!
sleep 1
export DISPLAY=$DISP
# A window manager: without one, JUCE editors hit X BadAtom (atom 0) on X_GetProperty.
WM=${WM:-xfwm4 --compositor=off}
$WM > "$O/wm.log" 2>&1 & WMP=$!
trap 'kill $WMP $XV 2>/dev/null' EXIT
sleep 2

: > "$O/summary.txt"
for arg in "$@"; do
	# arg: one synth folder, or several joined by + (all loaded at once, editors open together)
	IFS=+ read -r -a parts <<< "$arg"
	s=$arg
	W="$O/$s"; rm -rf "$W"; mkdir -p "$W/home" "$W/cfg" "$W/takes" "$W/project" "$W/vst3"
	names=(); skip=""
	for p in "${parts[@]}"; do
		bundle=$(find "$B/synths/$p" -path '*/VST3/*.vst3' -prune -name '*.vst3' 2>/dev/null | head -1)
		[ -n "$bundle" ] || { skip="NOBUNDLE $p"; break; }
		if [ -n "$VST3DIR" ]; then
			bundle="$VST3DIR/$(basename "$bundle")"
			[ -d "$bundle" ] || { skip="NOBUNDLE $p (not in $VST3DIR)"; break; }
		fi
		if grep -q "IS_SYNTH FALSE" "$TOP/vst3-modern/synths/$p/CMakeLists.txt" 2>/dev/null; then
			skip="SKIP $p ($(basename "$bundle" .vst3): not an instrument, mini-daw loads instruments only)"; break
		fi
		names+=("$(basename "$bundle" .vst3)")
		ln -sf "$bundle" "$W/vst3/"
	done
	if [ -n "$skip" ]; then
		echo "$skip" | tee -a "$O/summary.txt"; continue
	fi
	name=$(IFS=+; echo "${names[*]}")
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
	# instrument k (0-based) sits on MIDI track 2k+1; each load adds its sound track after it
	{
		echo "stop-on-failure on"
		echo "open \"$W/project\""
		echo "scan"
		k=0
		for n in "${names[@]}"; do
			t=$((2 * k + 1))
			[ $k -gt 0 ] && echo "add-track midi"
			echo "instrument $t \"$n\""
			echo "wait-for 20 tracks.$t.loaded == true"
			k=$((k + 1))
		done
		for round in 1 2; do
			for ((i = 0; i < k; i++)); do echo "edit $((2 * i + 1))"; done
			echo "wait $WAIT"
			for ((i = 0; i < k; i++)); do echo "close-edit $((2 * i + 1))"; done
		done
		for ((i = 0; i < k; i++)); do echo "expect tracks.$((2 * i + 1)).loaded true"; done
	} > "$W/script.txt"
	tmpbefore=$(ls -d "$SYSTMP"/bristol-* 2>/dev/null)
	# XDG=1: run with XDG_CACHE_HOME=$W/xdg and expect the bitmaps in $W/xdg/brisbane
	xdg=""; cachedir="$W/home/.cache/brisbane"
	if [ "${XDG:-0}" = 1 ]; then xdg="$W/xdg"; cachedir="$W/xdg/brisbane"; fi
	HOME="$W/home" XDG_CONFIG_HOME= XDG_CACHE_HOME="$xdg" timeout 120 "$MINIDAW" --config "$W/cfg/config.ini" \
		--script "$W/script.txt" > "$W/stdout.log" 2>&1 &
	mdp=$!
	# T-V15b: grab the screen while the editors are open
	best=0
	while kill -0 $mdp 2>/dev/null; do
		[ "${DRAWCHECK:-1}" = 1 ] || { sleep 1; continue; }
		xwd -root -silent > "$W/grab.xwd" 2>/dev/null &&
			k=$(convert "xwd:$W/grab.xwd" -format %k info: 2>/dev/null) &&
			[ "${k:-0}" -gt "$best" ] && { best=$k; convert "xwd:$W/grab.xwd" "$W/screen.png" 2>/dev/null; }
		sleep 1
	done
	rm -f "$W/grab.xwd"
	wait $mdp
	rc=$?
	cp "$W/cfg/mini-daw.log" "$W/" 2>/dev/null
	case $rc in
	0) r=PASS ;; 124) r=TIMEOUT ;; 1) r=FAIL ;; *) r="RC$rc" ;;
	esac
	# T-V4 [S-V5]: bitmaps go to $HOME/.cache/brisbane, nothing new in the system temp dir
	extra=""
	tmpnew=$(comm -13 <(printf '%s\n' "$tmpbefore" | sort) <(ls -d "$SYSTMP"/bristol-* 2>/dev/null | sort) | grep .)
	if [ -n "$tmpnew" ]; then
		[ "$r" = PASS ] && r=FAIL
		extra=" temp-dir leak: $(echo $tmpnew)"
	fi
	nb=$(ls -d "$cachedir"/*-brighton 2>/dev/null | wc -l)
	nu=$(printf '%s\n' "${names[@]}" | sort -u | wc -l)
	if [ "$nb" -ne "$nu" ] && [ "${CACHECHECK:-1}" = 1 ]; then
		[ "$r" = PASS ] && r=FAIL
		extra="$extra cache: $nb bitmap dir(s) in $cachedir, want $nu"
	fi
	if [ "${DRAWCHECK:-1}" = 1 ]; then
		want=0
		for p in $(printf '%s\n' "${parts[@]}" | sort -u); do
			m=$(grep -oE '\{ *"bitmaps/[^"]+"' "$TOP/vst3-modern/synths/$p/Source/BitmapManifest.h" | sort -u | wc -l)
			want=$((want + m))
		done
		got=$(find "$cachedir" -path '*-brighton/bitmaps/*' -type f 2>/dev/null | wc -l)
		extra="$extra bitmaps=$got/$want colours=$best"
		if [ "$got" -ne "$want" ]; then
			[ "$r" = PASS ] && r=FAIL
			extra="$extra (incomplete: editor stays empty, see screen.png)"
		fi
	fi
	echo "$r $s (${names[*]})$extra" | tee -a "$O/summary.txt"
done
echo "pass=$(grep -c ^PASS "$O/summary.txt") skip=$(grep -c ^SKIP "$O/summary.txt") total=$(wc -l < "$O/summary.txt")" | tee -a "$O/summary.txt"
