#!/bin/bash
# Brisbane P4.6, T-V29 + T-V30 [S-V17]: the standalone apps play at once, no setup.
# Per synth, on a private Xvfb display, with the desktop's PipeWire session and no settings file:
#   - MIDI source A (an ALSA sequencer port, as a USB keyboard) exists before the app starts;
#   - the app opens the default audio output (stderr "audio ...") and source A ("midi on A");
#   - before any note the output is silent; A plays 4 notes → sound;
#   - source B appears 9 s after the start (hot-plug): "midi on B"; B plays 4 notes → sound;
#   - SIGTERM → clean quit, exit code 0; the settings file is written.
# Audio: only the app's own PipeWire output stream is recorded (pw-record --target), other programs do not count;
# their MIDI ports do: the app opens every MIDI input, so no other program may send MIDI meanwhile.
# usage: check-standalone.sh <builddir> <outdir> [synth ...]      (no synth: all with an app)
# env: WM (default xfwm4 --compositor=off), SILENT (dBFS, default -60),
#      QUIET_NA (synths that sound without notes: BassMaker sequencer starts running, EmsSynthiAks drones like the real one),
#      NOT_INSTR (skipped: Mixer is not an instrument)
# Part of Brisbane (GPLv3); see ../../CREDITS.
set -u
B=$(cd "${1:?builddir}" && pwd)
O=${2:?outdir}
shift 2
T=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$O"; O=$(cd "$O" && pwd)
SILENT=${SILENT:--60}
QUIET_NA=${QUIET_NA-BassMaker EmsSynthiAks}
NOT_INSTR=${NOT_INSTR-Mixer}

cc -O2 -o "$O/midisrc" "$T/midisrc.c" -lasound || exit 2
[ $# -eq 0 ] && set -- $(ls "$B/synths")

DISP=:${DISP:-$((90 + RANDOM % 9))}
Xvfb $DISP -screen 0 1920x1200x24 > "$O/xvfb.log" 2>&1 & XV=$!
sleep 1
export DISPLAY=$DISP
WM=${WM:-xfwm4 --compositor=off}
$WM > "$O/wm.log" 2>&1 & WMP=$!
trap 'kill $WMP $XV 2>/dev/null' EXIT
sleep 2

pass=0 fail=0 skip=0
: > "$O/summary.txt"
for s in "$@"; do
	case " $NOT_INSTR " in *" $s "*)
		echo "SKIP $s (not an instrument)" | tee -a "$O/summary.txt"; skip=$((skip + 1)); continue ;;
	esac
	app=$(find "$B/synths/$s" -path '*/Standalone/*' -type f -perm -u+x 2>/dev/null | head -1)
	if [ -z "$app" ]; then
		echo "SKIP $s (no standalone app)" | tee -a "$O/summary.txt"; skip=$((skip + 1)); continue
	fi
	d=$O/$s; rm -rf "$d"; mkdir -p "$d/config" "$d/cache"
	"$O/midisrc" 6 4 1 "Brisbane MIDI A" 2> "$d/midiA.log" & ma=$!
	sleep 0.5
	t0=$(date +%s.%N)
	XDG_CONFIG_HOME=$d/config XDG_CACHE_HOME=$d/cache "$app" > "$d/app.out" 2> "$d/app.log" & ap=$!
	# record only the app's own output stream (other sessions may play on the same sink)
	# G26: JUCE's device scan opens and closes a probe stream first; wait until the app reports its device
	# open ("audio ..."), then take the newest output stream of the pid (the probe one may still be listed)
	for i in $(seq 1 30); do
		grep -q '^brisbane standalone: audio ' "$d/app.log" 2>/dev/null && break
		sleep 0.1
	done
	node=""
	for i in $(seq 1 40); do
		node=$(pw-dump 2>/dev/null | python3 -c '
import json, sys
pid, found = sys.argv[1], []
for o in json.load(sys.stdin):
    p = (o.get("info") or {}).get("props") or {}
    if o.get("type", "").endswith("Node") and str(p.get("application.process.id")) == pid and p.get("media.class") == "Stream/Output/Audio":
        found.append(int(p.get("object.serial", o["id"])))
if found:
    print(max(found))' $ap)
		[ -n "$node" ] && break
		sleep 0.1
	done
	tr=$(date +%s.%N)
	if [ -n "$node" ]; then
		pw-record --target "$node" --rate 48000 --channels 2 "$d/out.wav" 2> "$d/rec.log" & rec=$!
	else
		echo "no stream node for pid $ap" > "$d/rec.log"; rec=""
	fi
	off=$(python3 -c "print(round($tr - $t0, 2))")
	sleep $(python3 -c "print(max(0.1, 9 - $off))")
	"$O/midisrc" 3 4 1 "Brisbane MIDI B" 2> "$d/midiB.log" & mb=$!
	sleep 7
	# diagnostics (G26): every PipeWire node of the app at the end, against the recorded one
	{ echo "recorded node: ${node:-none} (found ${off}s after start)"
	  pw-dump 2>/dev/null | python3 -c '
import json, sys
pid = sys.argv[1]
for o in json.load(sys.stdin):
    p = (o.get("info") or {}).get("props") or {}
    if o.get("type", "").endswith("Node") and str(p.get("application.process.id")) == pid:
        print(p.get("object.serial", o["id"]), p.get("media.class"), p.get("node.name"), (o.get("info") or {}).get("state"))' $ap
	} > "$d/nodes.txt"
	kill -TERM $ap 2>/dev/null
	for i in $(seq 1 50); do kill -0 $ap 2>/dev/null || break; sleep 0.2; done
	if kill -0 $ap 2>/dev/null; then kill -KILL $ap; rc=killed; else wait $ap; rc=$?; fi
	[ -n "$rec" ] && { kill -INT $rec 2>/dev/null; wait $rec 2>/dev/null; }
	wait $ma $mb 2>/dev/null

	why=""
	grep -q '^brisbane standalone: audio .* Hz' "$d/app.log" || why="$why no-audio-device"
	grep -q '^brisbane standalone: midi on Brisbane MIDI A' "$d/app.log" || why="$why midi-A-not-opened"
	grep -q '^brisbane standalone: midi on Brisbane MIDI B' "$d/app.log" || why="$why midi-B-not-opened(hot-plug)"
	[ "$rc" = 0 ] || why="$why exit=$rc"
	ls "$d/config/brisbane/"*.settings > /dev/null 2>&1 || why="$why no-settings-file"
	# app time: silent 3..5 s, A notes 5.5..7.5 s, B notes 12..14 s; the recording starts $off s after the app
	w=$(python3 - "$T" "$d/out.wav" "$SILENT" "$off" <<'EOF'
import sys
sys.path.insert(0, sys.argv[1])
import numpy as np, audiocheck as ac
try:
    x, rate = ac.load(sys.argv[2])
except Exception:
    print("no recording no-recording(silent)"); sys.exit()
lim, off = float(sys.argv[3]), float(sys.argv[4])
def peak(a, b):
    seg = x[max(0, int((a - off) * rate)):max(0, int((b - off) * rate))]
    return ac.db(float(np.max(np.abs(seg)))) if seg.size else -240.0
q, a, b = peak(3.0, 5.0), peak(5.5, 8.0), peak(12.0, 14.5)
bad = [n for n, ok in (("not-silent-before-notes", q < lim), ("A-silent", a >= lim), ("B-silent", b >= lim)) if not ok]
print(f"quiet={q:.1f} A={a:.1f} B={b:.1f} dBFS {' '.join(bad)}")
EOF
)
	case " $QUIET_NA " in *" $s "*) w=${w/ not-silent-before-notes/} ; w="$w (sounds without notes: expected)" ;; esac
	case $w in *A-silent*|*B-silent*|*no-recording*|*not-silent-before*) why="$why ${w#* dBFS }" ;; esac
	dev=$(sed -n 's/^brisbane standalone: audio //p' "$d/app.log" | head -1)
	if [ -z "$why" ]; then
		echo "PASS $s  $w  [$dev]" | tee -a "$O/summary.txt"; pass=$((pass + 1))
	else
		echo "FAIL $s  $w ;$why  [$dev]" | tee -a "$O/summary.txt"; fail=$((fail + 1))
	fi
done
echo "pass=$pass fail=$fail skip=$skip total=$#" | tee -a "$O/summary.txt"
[ $fail -eq 0 ]
