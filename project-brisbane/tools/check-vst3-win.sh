#!/bin/bash
# T-V20 [S-V7]: checks of the Windows x86_64 cross build (build-vst3-win.sh).
#  1. every built bundle is <name>.vst3/Contents/x86_64-win/<name>.vst3 (a PE32+ DLL) and nothing else
#  2. imports only Windows system DLLs and the UCRT (api-ms-win-crt-*): no libc++/libunwind/winpthread DLLs
#  3. exports exactly GetPluginFactory, InitDll, ExitDll
#  4. loads under Wine: vst3load.exe (LoadLibrary, InitDll, factory, classes, ExitDll), one process per module
#  5. cmake --install --strip into a stage (G10): <prefix>/vst3/<name>.vst3/Contents/x86_64-win/<name>.vst3,
#     same set as the build tree, nothing else installed (no JUCE files) but the apps' <prefix>/bin/*.exe, exports intact
# Wine uses its own prefix under <outdir>; never touches ~/.wine.
# usage: check-vst3-win.sh <builddir> <outdir>      env: LLVM_MINGW_DIR, NOWINE=1 (skip 4)
set -u
TOP=$(cd "$(dirname "$0")/../.." && pwd)
B=$(cd "$1" && pwd)
O=$2
rm -rf "$O"
mkdir -p "$O"
O=$(cd "$O" && pwd)
LLVM_MINGW_DIR=${LLVM_MINGW_DIR:-$TOP/tmp/toolchains/llvm-mingw-20261202-ucrt-ubuntu-22.04-x86_64}
OBJDUMP=$LLVM_MINGW_DIR/bin/llvm-objdump
pass=0 fail=0
ok() { pass=$((pass + 1)); echo "PASS $*"; }
ko() { fail=$((fail + 1)); echo "FAIL $*"; }
[ -x "$OBJDUMP" ] || { echo "no llvm-objdump at $OBJDUMP"; exit 2; }
grep -q 'CMAKE_SYSTEM_NAME:.*=Windows\|toolchain-llvm-mingw' "$B/CMakeCache.txt" || { echo "$B is not a Windows build"; exit 2; }

# Windows system DLLs JUCE and the synths use (lower case); UCRT matched separately.
SYSDLLS=" advapi32.dll comdlg32.dll dxgi.dll gdi32.dll imm32.dll kernel32.dll ole32.dll oleaut32.dll shell32.dll
 shlwapi.dll user32.dll version.dll wininet.dll winmm.dll ws2_32.dll wsock32.dll d2d1.dll dwrite.dll d3d11.dll
 comctl32.dll uuid.dll opengl32.dll dwmapi.dll setupapi.dll uxtheme.dll "
SYSDLLS=$(echo $SYSDLLS) # one line
SYSDLLS=" $SYSDLLS "

# layout <dir with .vst3 bundles> -> "name" per good bundle on stdout, BAD lines on stderr
layout() {
	local d=$1 bad=0 b name extra
	for b in "$d"/*.vst3; do
		[ -d "$b" ] || continue
		name=$(basename "$b" .vst3)
		extra=$(cd "$b" && find . -mindepth 1 ! -path ./Contents ! -path ./Contents/x86_64-win \
			! -path "./Contents/x86_64-win/$name.vst3")
		if [ -f "$b/Contents/x86_64-win/$name.vst3" ] && [ -z "$extra" ]; then
			echo "$name"
		else
			echo "BAD $name: ${extra:-missing module}" >&2
			bad=1
		fi
	done
	return $bad
}
exports() { "$OBJDUMP" -p "$1" | awk '/^Export Table/{e=1} e&&/^ +[0-9]+ +0x[0-9a-f]+ +/{print $3} /^$/{if(e)exit}' | sort | tr '\n' ' '; }

# 1. build tree
find "$B/synths" -path '*/Release/VST3/*.vst3' -prune -type d | sort > "$O/built-bundles.txt"
nb=$(wc -l < "$O/built-bundles.txt")
: > "$O/built-names.txt"
bad=0
while IFS= read -r b; do layout "$(dirname "$b")" >> "$O/built-names.txt" || bad=1; done < "$O/built-bundles.txt"
sort -o "$O/built-names.txt" "$O/built-names.txt"
[ "$bad" -eq 0 ] && [ "$nb" -gt 0 ] && ok "build-tree layout ($nb bundles)" || ko "build-tree layout"
find "$B/synths" -type f -path '*/Release/VST3/*.vst3/Contents/x86_64-win/*.vst3' | sort > "$O/modules.txt"

# 2. imports, 3. exports
nbi=0 nbe=0 npe=0
while IFS= read -r m; do
	file "$m" | grep -q 'PE32+ executable.*(DLL).*x86-64' || { npe=$((npe + 1)); echo "  not a PE32+ x86-64 DLL: $m"; }
	"$OBJDUMP" -p "$m" | sed -n 's/^ *DLL Name: //p' | tr 'A-Z' 'a-z' | sort -u > "$O/imports.tmp"
	cat "$O/imports.tmp" >> "$O/imports-all.txt"
	while IFS= read -r d; do
		case $d in api-ms-win-crt-*-l1-1-0.dll) continue ;; esac
		case $SYSDLLS in *" $d "*) continue ;; esac
		nbi=$((nbi + 1)); echo "  import $d: $(basename "$m")"
	done < "$O/imports.tmp"
	e=$(exports "$m")
	[ "$e" = "ExitDll GetPluginFactory InitDll " ] || { nbe=$((nbe + 1)); echo "  exports '$e': $(basename "$m")"; }
done < "$O/modules.txt"
rm -f "$O/imports.tmp"
sort -u -o "$O/imports-all.txt" "$O/imports-all.txt" 2>/dev/null
nm=$(wc -l < "$O/modules.txt")
[ "$npe" -eq 0 ] && ok "PE32+ x86-64 DLLs ($nm)" || ko "PE format: $npe bad"
[ "$nbi" -eq 0 ] && ok "imports: system DLLs and UCRT only ($(wc -l < "$O/imports-all.txt") distinct, see imports-all.txt)" || ko "imports: $nbi unexpected"
[ "$nbe" -eq 0 ] && ok "exports: exactly GetPluginFactory, InitDll, ExitDll ($nm)" || ko "exports: $nbe bad"

# 4. Wine load
if [ "${NOWINE:-0}" = 1 ]; then
	echo "SKIP wine load (NOWINE=1)"
elif ! command -v wine > /dev/null; then
	ko "wine not found (NOWINE=1 to skip)"
else
	"$LLVM_MINGW_DIR/bin/x86_64-w64-mingw32-clang" -O2 -Wall -Wextra -static -o "$O/vst3load.exe" "$TOP/project-brisbane/tools/vst3load.c" ||
		ko "build vst3load.exe"
	export WINEPREFIX="$O/wineprefix" WINEDEBUG=-all
	wineboot -i > "$O/wineboot.log" 2>&1
	WINESERVER=$(command -v wineserver || ls /usr/lib/wine/wineserver64 /usr/lib/wine/wineserver 2> /dev/null | head -1)
	[ -n "$WINESERVER" ] && "$WINESERVER" -p 60 # keep one server for all runs
	nl=0 nf=0
	while IFS= read -r m; do
		if timeout 120 wine "$O/vst3load.exe" "$m" >> "$O/wine-load.txt" 2>> "$O/wine-stderr.txt"; then
			nl=$((nl + 1))
		else
			nf=$((nf + 1)); echo "  wine load failed: $(basename "$m")"
		fi
	done < "$O/modules.txt"
	[ -n "$WINESERVER" ] && "$WINESERVER" -k 2> /dev/null
	[ "$nf" -eq 0 ] && [ "$nl" -eq "$nm" ] && ok "wine load: $nl/$nm (wine-load.txt)" || ko "wine load: $nf failed of $nm"
fi

# 5. install (G10): default rule is <prefix>/vst3
dir=$(sed -n 's/^BRISBANE_VST3_INSTALL_DIR:[A-Z]*=//p' "$B/CMakeCache.txt")
[ "$dir" = vst3 ] && ok "default install dir is <prefix>/vst3" || ko "default install dir is '$dir'"
DESTDIR="$O/stage" cmake --install "$B" --prefix /brisbane --strip > "$O/install.log" 2>&1 || ko "cmake --install rc=$?"
D="$O/stage/brisbane/vst3"
layout "$D" 2> "$O/stage-bad.txt" | sort > "$O/stage-names.txt"
if [ -s "$O/stage-bad.txt" ]; then ko "staged layout: $(head -3 "$O/stage-bad.txt")"
elif cmp -s "$O/built-names.txt" "$O/stage-names.txt"; then ok "staged layout ($(wc -l < "$O/stage-names.txt") bundles = build tree)"
else ko "staged set differs from build tree"; diff "$O/built-names.txt" "$O/stage-names.txt" | head; fi
# P4.6: the apps go to <prefix>/bin/*.exe (component app, checked by T-V32 check-standalone-win.sh)
[ -z "$(find "$O/stage" -type f ! -path "$D/*" ! -path "$O/stage/brisbane/bin/*.exe")" ] &&
	ok "nothing installed outside <prefix>/vst3 and <prefix>/bin/*.exe (JUCE EXCLUDE_FROM_ALL)" || {
	ko "files outside <prefix>/vst3 and <prefix>/bin/*.exe"; find "$O/stage" -type f ! -path "$D/*" ! -path "$O/stage/brisbane/bin/*.exe" | head; }
ns=0 nsb=0
while IFS= read -r m; do
	ns=$((ns + 1))
	[ "$(exports "$m")" = "ExitDll GetPluginFactory InitDll " ] || { nsb=$((nsb + 1)); echo "  stripped exports bad: $m"; }
	"$OBJDUMP" -h "$m" | grep -q '\.debug_' && { nsb=$((nsb + 1)); echo "  not stripped: $m"; }
done < <(find "$D" -type f -name '*.vst3')
before=$(cat "$O/modules.txt" | tr '\n' '\0' | du -cb --files0-from=- | tail -1 | cut -f1)
after=$(du -sb "$D" | cut -f1)
[ "$nsb" -eq 0 ] && [ "$ns" -eq "$nb" ] && ok "--strip: $ns modules, exports intact, $((before / 1048576)) -> $((after / 1048576)) MiB" ||
	ko "--strip: $nsb bad of $ns"

echo "win: pass=$pass fail=$fail (out: $O)"
[ "$fail" -eq 0 ]
