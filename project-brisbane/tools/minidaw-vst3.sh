#!/bin/bash
# P4.3: mini-daw script tests of built VST3 plugins, on a private Xvfb display, no audio device (offline export).
# usage: minidaw-vst3.sh <builddir> <outdir> [synth | A+B ...]     (default: every built instrument, one by one)
# One synth, three or four mini-daw runs on one project (a MIDI take: 4 single notes, then a chord):
#   run 1: load, render r1 (T-V8 [S-V9]: not silent); editor open/close 3x, render r2 (T-V10 [S-V10]: still sounds,
#          r2 ~ r1); save.
#   run 2: reopen the saved project, render r3 (T-V11 [S-V10]: state restored, r3 ~ r1).
#   run 3: every parameter in the saved state changed (audiocheck.py tweak), reopen, render r4 (T-V10: the change
#          is heard, r4 differs from r3, or is silent).
#   run 4 (G19, mini-daw 1.4.0+): the saved project again, every visible writable non-zero parameter from run 2's `params 1`
#          halved through host automation (`param`, audiocheck.py paramscript), render r5 (r5 differs from r3, or is silent).
# A+B[+...]: those plugins on their own MIDI tracks in one run, stems rendered (T-V9 [S-V4]: every stem sounds).
# "~" = audiocheck.py compare diff (larger of envelope and spectrum difference) below SAME dB (default 4.5); "differs" = above DIFF dB (default 4.5).
# Measured 2026-12-17: same state max 2.7 dB (Hammond B3, random source; others bit-identical), change min 6.4 dB (Rhodes 73).
# G20 (2026-12-19): Hammond B3 and Hammond Organ now render bit-identically too (fixed-seed tonewheel phases).
# KNOB_NA (default empty): synths whose run-3 change cannot be heard, reported as knob=n/a. Was CrumarBitOne until P4.4: its
#   sound state is `engineBlob`; since G19 its state also carries the applied parameter snapshots, so changed APVTS values apply.
# env: MINIDAW (default ../mini-daw/build/src/mini-daw), WM (default xfwm4 --compositor=off), SILENT (dBFS, default -60),
#      SAME, DIFF, TMO (seconds per mini-daw run, default 300), AUTOMATE (1/0, default: 1 when mini-daw is 1.4.0 or newer)
# Output: <outdir>/<arg>/{project, run*.txt(.report.txt), r*/ *.wav, checks.txt}, <outdir>/summary.txt
set -u
TOP=$(cd "$(dirname "$0")/../.." && pwd)
MINIDAW=${MINIDAW:-$TOP/../mini-daw/build/src/mini-daw}
AC="python3 $TOP/project-brisbane/tools/audiocheck.py"
SAME=${SAME:-4.5} DIFF=${DIFF:-4.5} KNOB_NA=${KNOB_NA-} TMO=${TMO:-300}
# G19: run 4 needs mini-daw's `param` command (1.4.0+); AUTOMATE=0 skips it
if [ -z "${AUTOMATE:-}" ]; then
	if "$MINIDAW" --version 2>/dev/null | grep -qE ' (1\.([4-9]|[1-9][0-9])|[2-9])\.'; then AUTOMATE=1; else AUTOMATE=0; fi
fi
B=$(cd "$1" && pwd); O=$2; shift 2
[ -x "$MINIDAW" ] || { echo "no mini-daw at $MINIDAW (set MINIDAW)"; exit 2; }
mkdir -p "$O"; O=$(cd "$O" && pwd)
if [ $# -eq 0 ]; then
	set -- $(ls "$B/synths")
fi

DISP=:${DISP:-$((80 + RANDOM % 9))}
Xvfb $DISP -screen 0 1920x1200x24 > "$O/xvfb.log" 2>&1 & XV=$!
sleep 1
export DISPLAY=$DISP
WM=${WM:-xfwm4 --compositor=off}
$WM > "$O/wm.log" 2>&1 & WMP=$!
trap 'kill $WMP $XV 2>/dev/null' EXIT
sleep 2
$AC mkmid "$O/keys.mid"

# run_md <W> <tag>: mini-daw on <W>/<tag>.txt; rc 0 when every script line worked
run_md() {
	HOME="$1/home" XDG_CONFIG_HOME= XDG_CACHE_HOME= TMPDIR="$1/tmp" timeout "$TMO" "$MINIDAW" --config "$1/cfg/config.ini" \
		--script "$1/$2.txt" > "$1/$2.stdout.log" 2>&1
	local rc=$?
	cp "$1/cfg/mini-daw.log" "$1/$2.mini-daw.log" 2>/dev/null
	return $rc
}
# within <a> <b> <limit>: envelope difference below limit
envdiff() { $AC compare "$1" "$2" | sed -n 's/.* diff=\([0-9.]*\)dB.*/\1/p'; }
lt() { awk -v a="$1" -v b="$2" 'BEGIN{exit !(a < b)}'; }
wav1() { ls "$1"/*.wav 2>/dev/null | head -1; }

: > "$O/summary.txt"
for arg in "$@"; do
	IFS=+ read -r -a parts <<< "$arg"
	W="$O/$arg"; rm -rf "$W"; mkdir -p "$W/home" "$W/tmp" "$W/cfg" "$W/takes" "$W/project/takes/t1" "$W/vst3"
	names=(); skip=""
	for p in "${parts[@]}"; do
		bundle=$(find "$B/synths/$p" -path '*/VST3/*.vst3' -prune -name '*.vst3' 2>/dev/null | head -1)
		[ -n "$bundle" ] || { skip="NOBUNDLE $p"; break; }
		if grep -q "IS_SYNTH FALSE" "$TOP/vst3-modern/synths/$p/CMakeLists.txt" 2>/dev/null; then
			skip="SKIP $p (not an instrument, mini-daw loads instruments only)"; break
		fi
		names+=("$(basename "$bundle" .vst3)")
		ln -sfn "$bundle" "$W/vst3/"
	done
	if [ -n "$skip" ]; then
		echo "$skip" | tee -a "$O/summary.txt"; continue
	fi
	cat > "$W/cfg/config.ini" <<-EOF
	[audio]
	input_device = (none)
	output_device = (none)
	[recording]
	folder = "$W/takes"
	[instruments]
	folder1 = "$W/vst3"
	EOF
	# MIDI track k (1-based instrument) is track 2k-1: each load adds its sound track after it
	{
		printf '{"format": "mini-daw project", "version": 1, "sampleRate": 48000, "tracks": [\n'
		for ((k = 0; k < ${#names[@]}; k++)); do
			cp "$O/keys.mid" "$W/project/takes/t1/$((2 * k + 1))-Keys.mid"
			[ $k -gt 0 ] && printf ',\n'
			printf '  {"number": %d, "name": "Keys%d", "kind": "midi", "midiInput": "", "midiChannel": 0, "midiOutput": "",' $((2 * k + 1)) $((k + 1))
			printf ' "armed": false, "volumeDb": 0, "mute": false, "solo": false, "take": "takes/t1/%d-Keys.mid", "takeStart": 0}' $((2 * k + 1))
		done
		printf ']}\n'
	} > "$W/project/project.json"
	fail=""; info=""
	: > "$W/checks.txt"
	if [ ${#names[@]} -gt 1 ]; then
		# T-V9: all on their own tracks, one stem each
		{
			echo "stop-on-failure on"; echo "scan"; echo "open \"$W/project\""
			for ((k = 0; k < ${#names[@]}; k++)); do
				echo "instrument $((2 * k + 1)) \"${names[$k]}\""
				echo "wait-for 30 tracks.$((2 * k + 1)).loaded == true"
			done
			echo "export-audio \"$W/stems\" song wav stems"
		} > "$W/run1.txt"
		run_md "$W" run1 || fail="$fail run1-rc$?"
		n=0
		for f in "$W"/stems/*.wav; do
			[ -f "$f" ] || continue
			n=$((n + 1))
			$AC stats "$f" >> "$W/checks.txt" || fail="$fail silent:$(basename "$f")"
		done
		info="stems=$n"
		[ "$n" -ge ${#names[@]} ] || fail="$fail stems=$n<${#names[@]}"
	else
		name=${names[0]}
		{
			echo "stop-on-failure on"; echo "scan"; echo "open \"$W/project\""
			echo "instrument 1 \"$name\""; echo "wait-for 30 tracks.1.loaded == true"
			echo "export-audio \"$W/r1\" song wav"
			for i in 1 2 3; do echo "edit 1"; echo "wait 1"; echo "close-edit 1"; done
			echo "expect tracks.1.loaded true"
			echo "export-audio \"$W/r2\" song wav"
			echo "save"
		} > "$W/run1.txt"
		reopen() {
			{
				echo "stop-on-failure on"; echo "scan"; echo "open \"$W/project\""
				echo "wait-for 30 tracks.1.loaded == true"
				[ -n "${3:-}" ] && echo "$3"
				echo "export-audio \"$W/$1\" song wav"
			} > "$W/$2.txt"
		}
		reopen r3 run2 "$( [ "$AUTOMATE" = 1 ] && echo "params 1")"
		reopen r4 run3
		run_md "$W" run1 || fail="$fail run1-rc$?"
		if [ -z "$fail" ]; then
			run_md "$W" run2 || fail="$fail run2-rc$?"
			cp "$W/project/project.json" "$W/project.saved.json"
			$AC tweak "$W/project/project.json" 1 >> "$W/checks.txt" 2>&1 || fail="$fail tweak"
			run_md "$W" run3 || fail="$fail run3-rc$?"
			if [ "$AUTOMATE" = 1 ]; then
				# run 4 (G19): saved project again, every parameter halved through host automation (mini-daw `param`)
				cp "$W/project.saved.json" "$W/project/project.json"
				$AC paramscript "$W/run2.report.txt" 1 > "$W/params.txt" 2>> "$W/checks.txt" || fail="$fail no-params"
				reopen r5 run4 "$(cat "$W/params.txt")"
				run_md "$W" run4 || fail="$fail run4-rc$?"
			fi
		fi
		for r in r1 r2 r3; do
			f=$(wav1 "$W/$r")
			[ -n "$f" ] || { fail="$fail no-$r"; continue; }
			$AC stats "$f" >> "$W/checks.txt" || fail="$fail silent-$r"
		done
		r1=$(wav1 "$W/r1"); r2=$(wav1 "$W/r2"); r3=$(wav1 "$W/r3"); r4=$(wav1 "$W/r4")
		if [ -n "$r1" ] && [ -n "$r2" ]; then
			d=$(envdiff "$r1" "$r2"); info="$info r1~r2=$d"; lt "$d" "$SAME" || fail="$fail reopen-editor-changed($d)"
		fi
		if [ -n "$r1" ] && [ -n "$r3" ]; then
			d=$(envdiff "$r1" "$r3"); info="$info r1~r3=$d"; lt "$d" "$SAME" || fail="$fail state-not-restored($d)"
		fi
		if case " $KNOB_NA " in *" $arg "*) true ;; *) false ;; esac; then
			info="$info knob=n/a"
		elif [ -n "$r3" ] && [ -n "$r4" ]; then
			if $AC stats "$r4" >> "$W/checks.txt"; then
				d=$(envdiff "$r3" "$r4"); info="$info r3/r4=$d"; lt "$DIFF" "$d" || fail="$fail change-not-heard($d)"
			else
				info="$info r4=silent"
			fi
		else
			fail="$fail no-r4"
		fi
		if [ "$AUTOMATE" = 1 ]; then
			r5=$(wav1 "$W/r5")
			if [ -z "$r5" ] || [ -z "$r3" ]; then
				fail="$fail no-r5"
			elif $AC stats "$r5" >> "$W/checks.txt"; then
				d=$(envdiff "$r3" "$r5"); info="$info r3/r5=$d"; lt "$DIFF" "$d" || fail="$fail automation-not-heard($d)"
			else
				info="$info r5=silent"
			fi
		fi
	fi
	echo "$([ -z "$fail" ] && echo PASS || echo FAIL) $arg (${names[*]}) $info${fail:+ ;$fail}" | tee -a "$O/summary.txt"
done
echo "pass=$(grep -c ^PASS "$O/summary.txt") skip=$(grep -c ^SKIP "$O/summary.txt") total=$(wc -l < "$O/summary.txt")" | tee -a "$O/summary.txt"
! grep -q '^FAIL\|^NOBUNDLE' "$O/summary.txt"
