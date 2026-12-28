#!/bin/bash
# T-V39, T-V40, T-V41 (selftest part), T-V42..T-V45 [S-V19] (P4.7): the Simple view, through the standalone apps on Xvfb.
# usage: check-simple-view.sh <builddir> <outdir> [synth...]
# Per synth, a private HOME/XDG dirs with standalone.conf "view = simple":
#   1. start with BRISBANE_SIMPLE_SELFTEST=1: the editor opens in the Simple view, one control per host parameter
#      (BRISBANE_SIMPLE line), every control moves its parameter (BRISBANE_SIMPLE_SELFTEST PASS); simple.png
#   2. CYCLES times (default 3): click Classic (Brighton panel: classic<n>.png has many colours), click Simple (selftest again)
#   3. click Classic, SIGTERM, start again: the saved state wins over the config file: it opens in Classic
# The editor prints its view and the screen centres of the Classic/Simple buttons (BRISBANE_EDITOR line).
# CLASSIC_ONLY synths (default Mixer: 1533 parameters, no Simple view): must open in Classic despite the config file.
#   4. names (T-V42): counts of names on two lines / below 12 pt / cut with an ellipsis; cut names go to
#      <outdir>/cut-names.txt; more than MAXCUT cut names = FAIL
#   5. modules (T-V43, T-V44): the BRISBANE_SIMPLE line also gives hidden (placeholders left out), largest (controls
#      in the largest module), layers; listed in summary.txt
#   6. keyboard (T-V45): keyboards = manuals shown (1, or 2 for HammondB3, VoxContinental300, SequentialProphet10);
#      BRISBANE_KEYS PASS = one note per manual played through the keyboard state reached processBlock
# env: CYCLES (3), MINCOL (Brighton panel colours, 200), CLASSIC_ONLY, MAXCUT (0)
set -u
B=$(cd "$1" && pwd); O=$2; shift 2
mkdir -p "$O"; O=$(cd "$O" && pwd)
[ $# -eq 0 ] && set -- $(ls "$B/synths")
CYCLES=${CYCLES:-3} MINCOL=${MINCOL:-200} CLASSIC_ONLY=${CLASSIC_ONLY-Mixer} MAXCUT=${MAXCUT:-0}
: > "$O/summary.txt"

DISP=:${DISP:-$((90 + RANDOM % 9))}
Xvfb $DISP -screen 0 1920x1200x24 > "$O/xvfb.log" 2>&1 & XV=$!
sleep 1
export DISPLAY=$DISP
xfwm4 --compositor=off > "$O/wm.log" 2>&1 & WMP=$!
trap 'kill $WMP $XV 2>/dev/null' EXIT
sleep 2

app_of() { find "$B/synths/$1" -path '*Standalone/*' -type f -perm -u+x 2>/dev/null | head -1; }
# wait_count <file> <pattern> <n> [tenths]: until the pattern occurs n times
wait_count() {
	for i in $(seq 1 "${4:-300}"); do
		[ "$(grep -c "$2" "$1" 2>/dev/null)" -ge "$3" ] && return 0
		sleep 0.1
	done
	return 1
}
last_editor() { grep '^BRISBANE_EDITOR' "$1" | tail -1; }
click() { # click <log> <classic|simple>
	local xy
	xy=$(last_editor "$1" | sed -n "s/.* $2=\([0-9]*\),\([0-9]*\).*/\1 \2/p")
	[ -n "$xy" ] || return 1
	set -- $xy
	xdotool mousemove "$1" "$2" click 1
}
# geom <window>: X Y WIDTH HEIGHT of the client area on screen (xwininfo absolute position)
geom() {
	xwininfo -id "$1" 2>/dev/null | awk '/Absolute upper-left X/{x=$NF} /Absolute upper-left Y/{y=$NF}
		/^ *Width:/{w=$NF} /^ *Height:/{h=$NF} END{printf "X=%s\nY=%s\nWIDTH=%s\nHEIGHT=%s\n", x, y, w, h}'
}
shot() { # shot <pid> <png>: the app's window
	local win
	win=$(xdotool search --pid "$1" 2>/dev/null | tail -1)
	[ -n "$win" ] || return 1
	eval "$(geom "$win")" # S-V21: xwininfo, xdotool is off by the frame title under a native frame
	import -window root -crop "${WIDTH}x${HEIGHT}+$X+$Y" +repage "$2" 2>/dev/null
}
colours() { convert "$1" -format '%k' info: 2>/dev/null || echo 0; }
start() { # start <app> <dir> <log>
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
	printf 'view = simple\n' > "$d/config/brisbane/standalone.conf"
	f="" info=""
	start "$a" "$d" "$L"
	case " $CLASSIC_ONLY " in *" $s "*)
		if wait_count "$L" '^BRISBANE_EDITOR' 1; then
			v=$(last_editor "$L" | sed -n 's/.*view=\([a-z]*\).*/\1/p'); sleep 1; shot $ap "$d/classic1.png"
			col=$(colours "$d/classic1.png"); info="classic-only view=$v colours=$col"
			[ "$v" = classic ] || f="$f not-classic"; [ "$col" -ge "$MINCOL" ] || f="$f colours"
		else f="$f no-editor"; fi
		stop; [ "$rc" = 0 ] || f="$f exit=$rc"
		if [ -z "$f" ]; then r=PASS; pass=$((pass + 1)); else r=FAIL; fail=$((fail + 1)); fi
		echo "$r $s $info$f" | tee -a "$O/summary.txt"; continue ;;
	esac
	if ! wait_count "$L" '^BRISBANE_EDITOR view=simple' 1; then
		f="$f no-simple-editor"
	else
		line=$(grep '^BRISBANE_SIMPLE ' "$L" | head -1)
		n() { echo "$line" | sed -n "s/.* $1=\([0-9]*\).*/\1/p"; }
		p=$(n params) fa=$(n faders) t=$(n toggles) c=$(n choices) se=$(n sections)
		n2=$(n names-2line) ns=$(n names-small) nc=$(n names-cut) hi=$(n hidden) lg=$(n largest) ly=$(n layers) kb=$(n keyboards)
		info="params=$p faders=$fa toggles=$t choices=$c sections=$se names-2line=$n2 names-small=$ns names-cut=$nc hidden=$hi largest=$lg layers=$ly keyboards=$kb"
		grep '^BRISBANE_SIMPLE_CUT ' "$L" >> "$O/cut-names.txt"
		[ -n "$nc" ] || f="$f no-name-report"
		[ "${nc:-0}" -le "$MAXCUT" ] || f="$f names-cut=$nc"
		{ [ -n "$p" ] && [ "$p" -gt 0 ] && [ $((fa + t + c)) -eq "$p" ]; } || f="$f controls($line)"
		grep -q '^BRISBANE_SIMPLE_SELFTEST .* PASS' "$L" || f="$f selftest"
		# T-V45: on-screen keyboard notes reach processBlock (1 or 2 manuals as the original)
		if [ "${kb:-0}" -gt 0 ]; then
			wait_count "$L" '^BRISBANE_KEYS ' 1 || true
			grep -q '^BRISBANE_KEYS .* PASS' "$L" || f="$f keys($(grep -m1 '^BRISBANE_KEYS ' "$L"))"
		else f="$f no-keyboard"; fi
		shot $ap "$d/simple.png"
		k=0
		for cyc in $(seq 1 "$CYCLES"); do
			k=$((k + 1))
			click "$L" classic || { f="$f no-buttons"; break; }
			wait_count "$L" '^BRISBANE_EDITOR view=classic' $k || { f="$f no-classic-$cyc"; break; }
			sleep 1
			shot $ap "$d/classic$cyc.png"
			col=$(colours "$d/classic$cyc.png")
			[ "$col" -ge "$MINCOL" ] || f="$f classic-$cyc-colours=$col"
			click "$L" simple || { f="$f no-buttons"; break; }
			wait_count "$L" '^BRISBANE_EDITOR view=simple' $((k + 1)) || { f="$f no-simple-$cyc"; break; }
			[ "$(grep -c '^BRISBANE_SIMPLE_SELFTEST .* PASS' "$L")" -eq $((cyc + 1)) ] || f="$f selftest-$cyc"
		done
		info="$info cycles=$k classic-colours=${col:-?}"
		click "$L" classic && wait_count "$L" '^BRISBANE_EDITOR view=classic' $((k + 1)) || f="$f no-final-classic"
		kill -0 $ap 2>/dev/null || f="$f died"
	fi
	stop
	[ "$rc" = 0 ] || f="$f exit=$rc"
	# 3. reopen: saved state (classic) wins over the config file (simple)
	L2=$d/run2.log
	start "$a" "$d" "$L2"
	if wait_count "$L2" '^BRISBANE_EDITOR' 1; then
		v=$(last_editor "$L2" | sed -n 's/.*view=\([a-z]*\).*/\1/p')
		info="$info reopen=$v"
		[ "$v" = classic ] || f="$f state-not-restored"
	else
		f="$f no-reopen"
	fi
	stop
	if [ -z "$f" ]; then r=PASS; pass=$((pass + 1)); else r=FAIL; fail=$((fail + 1)); fi
	echo "$r $s $info$f" | tee -a "$O/summary.txt"
done
echo "simple: pass=$pass fail=$fail" | tee -a "$O/summary.txt"
[ $fail -eq 0 ]
