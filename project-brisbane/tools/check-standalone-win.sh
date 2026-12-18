#!/bin/bash
# T-V32 [S-V17, S-V7]: the Windows standalone apps (build-vst3-win.sh build), checked under Wine on Xvfb.
#  1. each app is <builddir>/synths/<s>/Bristol<s>_artefacts/Release/Standalone/<product>.exe, PE32+ x86-64
#  2. imports only Windows system DLLs and the UCRT (statically linked: no llvm-mingw DLLs to ship)
#  3. build ID (S-V16) with target=Windows-x86_64
#  4. Wine: started with no settings, the window titled <product> appears, an audio output opens
#     (stderr "audio ..." line), no crash; screenshot screen.png
#  5. closing with the title bar's x button ends the process with exit code 0 within 20 s
#  6. cmake --install --component app into a stage: <prefix>/bin/<product>.exe, the same set, nothing else
# MIDI is not tested here: Wine maps only some ALSA ports to winmm (T-V30 covers MIDI on Linux).
# Wine uses its own prefix under <outdir>; never touches ~/.wine or the user's settings.
# usage: check-standalone-win.sh <builddir> <outdir> [synth...]
#   env: LLVM_MINGW_DIR, WAIT (s before the checks, default 20), DISP (Xvfb display, default 93), NOT_INSTR (default Mixer)
set -u
TOP=$(cd "$(dirname "$0")/../.." && pwd)
B=$(cd "$1" && pwd)
O=$2
shift 2
rm -rf "$O"
mkdir -p "$O"
O=$(cd "$O" && pwd)
LLVM_MINGW_DIR=${LLVM_MINGW_DIR:-$TOP/tmp/toolchains/llvm-mingw-20261202-ucrt-ubuntu-22.04-x86_64}
OBJDUMP=$LLVM_MINGW_DIR/bin/llvm-objdump
WAIT=${WAIT:-20}
DISP=${DISP:-93}
NOT_INSTR=" ${NOT_INSTR-Mixer} "
[ -x "$OBJDUMP" ] || { echo "no llvm-objdump at $OBJDUMP"; exit 2; }
grep -q 'CMAKE_SYSTEM_NAME:.*=Windows\|toolchain-llvm-mingw' "$B/CMakeCache.txt" || { echo "$B is not a Windows build"; exit 2; }
for t in wine Xvfb xfwm4 xdotool xwininfo import; do command -v $t > /dev/null || { echo "missing $t"; exit 2; }; done
[ -e /tmp/.X$DISP-lock ] && { echo "display :$DISP in use (set DISP)"; exit 2; }

SYSDLLS=" advapi32.dll comdlg32.dll dxgi.dll gdi32.dll imm32.dll kernel32.dll ole32.dll oleaut32.dll shell32.dll
 shlwapi.dll user32.dll version.dll wininet.dll winmm.dll ws2_32.dll wsock32.dll d2d1.dll dwrite.dll d3d11.dll
 comctl32.dll uuid.dll opengl32.dll dwmapi.dll setupapi.dll uxtheme.dll "
SYSDLLS=$(echo $SYSDLLS)

if [ $# -gt 0 ]; then
	SYNTHS="$*"
else
	SYNTHS=$(ls -d "$B"/synths/*/ | xargs -n1 basename)
fi

export WINEPREFIX="$O/wineprefix" WINEDEBUG=-all DISPLAY=:$DISP
Xvfb :$DISP -screen 0 1920x1080x24 > /dev/null 2>&1 &
XP=$!
sleep 1
xfwm4 > /dev/null 2>&1 &
WP=$!
cleanup() { wineserver -k 2> /dev/null; kill $WP $XP 2> /dev/null; }
trap cleanup EXIT
wineboot -i > "$O/wineboot.log" 2>&1

pass=0 fail=0 skip=0
: > "$O/summary.txt"
res() { echo "$1 $2 ${3:-}" | tee -a "$O/summary.txt"; }

for s in $SYNTHS; do
	d="$O/$s"
	mkdir -p "$d"
	e=$(find "$B/synths/$s/Bristol${s}_artefacts" -path '*/Standalone/*.exe' 2> /dev/null | head -1)
	if [ -z "$e" ]; then
		res FAIL "$s" "no .exe"
		fail=$((fail + 1))
		continue
	fi
	prod=$(basename "$e" .exe)
	why=""
	file -b "$e" | grep -q 'PE32+ executable.*x86-64' || why="$why not-PE32+-exe"
	bad=$("$OBJDUMP" -p "$e" | sed -n 's/^ *DLL Name: //p' | tr 'A-Z' 'a-z' | sort -u |
		while read -r dll; do
			case "$dll" in api-ms-win-crt-*) continue ;; esac
			case " $SYSDLLS " in *" $dll "*) ;; *) echo -n "$dll " ;; esac
		done)
	[ -n "$bad" ] && why="$why imports:$bad"
	strings "$e" | grep -q 'BRISBANE_BUILD .*target=Windows-x86_64' || why="$why no-build-id"

	# 4. start under Wine with no settings (fresh %APPDATA% per app)
	rm -rf "$WINEPREFIX/drive_c/users/$USER/AppData/Roaming/"*
	wine "$e" > "$d/app.log" 2>&1 &
	ap=$!
	sleep "$WAIT"
	wid=$(xdotool search --name "^$prod\$" 2> /dev/null | head -1)
	import -window root "$d/screen.png" 2> /dev/null
	if ! kill -0 $ap 2> /dev/null; then
		why="$why died-early"
	elif [ -z "$wid" ]; then
		why="$why no-window"
	fi
	case "$NOT_INSTR" in
	*" $s "*) ;;
	*) grep -q '^brisbane standalone: audio ' "$d/app.log" || why="$why no-audio" ;;
	esac

	# 5. close with the x button: title bar is the top 32 px of the window, x at (w - 20, 16)
	if [ -n "$wid" ] && kill -0 $ap 2> /dev/null; then
		eval "$(xdotool getwindowgeometry --shell "$wid")"
		xdotool mousemove $((X + WIDTH - 20)) $((Y + 16)) click 1
		i=0
		while kill -0 $ap 2> /dev/null && [ $i -lt 20 ]; do sleep 1; i=$((i + 1)); done
		if kill -0 $ap 2> /dev/null; then
			why="$why no-exit-on-close"
			kill $ap 2> /dev/null
			wait $ap 2> /dev/null
		else
			wait $ap
			rc=$?
			[ $rc -eq 0 ] || why="$why exit-rc=$rc"
		fi
	else
		kill $ap 2> /dev/null
		wait $ap 2> /dev/null
	fi
	wineserver -k 2> /dev/null
	sleep 1
	grep -qi 'unhandled exception\|assertion' "$d/app.log" && why="$why crash-msg"

	if [ -z "$why" ]; then
		res PASS "$s"
		pass=$((pass + 1))
	elif [ "$why" = " no-audio" ] && case "$NOT_INSTR" in *" $s "*) true ;; *) false ;; esac then
		res SKIP "$s"
		skip=$((skip + 1))
	else
		res FAIL "$s" "$why"
		fail=$((fail + 1))
	fi
done

# 6. staged install of the app component
st="$O/stage"
if cmake --install "$B" --prefix "$st" --component app --strip > "$O/install.log" 2>&1; then
	want=$(cd "$B" && find synths -path '*/Standalone/*.exe' -printf '%f\n' | sort)
	got=$(cd "$st" && find . -type f -printf '%P\n' | sort)
	exp=$(echo "$want" | sed 's|^|bin/|' | sort)
	if [ "$got" = "$exp" ]; then
		res PASS install "$(echo "$got" | wc -l) apps in bin/"
		pass=$((pass + 1))
	else
		diff <(echo "$exp") <(echo "$got") > "$O/install.diff"
		res FAIL install "see install.diff"
		fail=$((fail + 1))
	fi
else
	res FAIL install "cmake --install failed, see install.log"
	fail=$((fail + 1))
fi

echo "pass=$pass fail=$fail skip=$skip" | tee -a "$O/summary.txt"
[ $fail -eq 0 ]
