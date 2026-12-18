#!/bin/bash
# T-V5 [S-V6]: bundle layout and install target of the Linux VST3 build.
#  1. every built bundle is <name>.vst3/Contents/x86_64-linux/<name>.so and nothing else
#  2. cmake --install into a staging DESTDIR (default rule: ~/.vst3, so the stage
#     holds <stage>/$HOME/.vst3) gives the same set of bundles, same layout
#  3. --strip install: modules stripped, still export the 3 VST3 entry points
#  4. relative BRISBANE_VST3_INSTALL_DIR + --prefix (system-style) also works
# Never touches the real ~/.vst3. Reconfigures <builddir> for step 4 and restores it.
# usage: check-vst3-install.sh <builddir> <outdir>
set -u
B=$(cd "$1" && pwd)
O=$2
rm -rf "$O"
mkdir -p "$O"
O=$(cd "$O" && pwd)
pass=0 fail=0
ok() { pass=$((pass + 1)); echo "PASS $*"; }
ko() { fail=$((fail + 1)); echo "FAIL $*"; }

# layout <dir with .vst3 bundles> -> prints "name" per good bundle, FAIL lines for bad
layout() {
	local d=$1 bad=0 b name extra
	for b in "$d"/*.vst3; do
		[ -d "$b" ] || continue
		name=$(basename "$b" .vst3)
		extra=$(cd "$b" && find . -mindepth 1 ! -path ./Contents ! -path ./Contents/x86_64-linux \
			! -path "./Contents/x86_64-linux/$name.so")
		if [ -f "$b/Contents/x86_64-linux/$name.so" ] && [ -z "$extra" ]; then
			echo "$name"
		else
			echo "BAD $name: ${extra:-missing .so}" >&2
			bad=1
		fi
	done
	return $bad
}

# 1. build tree
find "$B/synths" -path '*/Release/VST3/*.vst3' -prune -type d | sort > "$O/built-bundles.txt"
nb=$(wc -l < "$O/built-bundles.txt")
: > "$O/built-names.txt"
bad=0
while IFS= read -r b; do
	layout "$(dirname "$b")" >> "$O/built-names.txt" || bad=1
done < "$O/built-bundles.txt"
sort -o "$O/built-names.txt" "$O/built-names.txt"
[ "$bad" -eq 0 ] && [ "$nb" -gt 0 ] && ok "build-tree layout ($nb bundles)" || ko "build-tree layout"

# 2. default rule into a stage
grep -q '^BRISBANE_VST3_INSTALL_DIR:[A-Z]*=' "$B/CMakeCache.txt" || { ko "no BRISBANE_VST3_INSTALL_DIR in cache"; exit 1; }
orig=$(sed -n 's/^BRISBANE_VST3_INSTALL_DIR:[A-Z]*=//p' "$B/CMakeCache.txt")
[ "$orig" = "$HOME/.vst3" ] && ok "default install dir is ~/.vst3" || ko "default install dir is '$orig'"
DESTDIR="$O/stage" cmake --install "$B" > "$O/install.log" 2>&1 || ko "cmake --install rc=$?"
D="$O/stage$orig"
layout "$D" 2> "$O/stage-bad.txt" | sort > "$O/stage-names.txt"
if [ -s "$O/stage-bad.txt" ]; then ko "staged layout: $(head -3 "$O/stage-bad.txt")"
elif cmp -s "$O/built-names.txt" "$O/stage-names.txt"; then ok "staged layout ($(wc -l < "$O/stage-names.txt") bundles = build tree)"
else ko "staged set differs from build tree"; diff "$O/built-names.txt" "$O/stage-names.txt" | head; fi
# P4.6: apart from the bundles only the standalone apps and their menu entries (BRISBANE_APP_INSTALL_DIR,
# BRISBANE_DESKTOP_INSTALL_DIR from the cache), one each per bundle when BRISBANE_STANDALONE is on
AD=$(sed -n 's/^BRISBANE_APP_INSTALL_DIR:[A-Z]*=//p' "$B/CMakeCache.txt")
DD=$(sed -n 's/^BRISBANE_DESKTOP_INSTALL_DIR:[A-Z]*=//p' "$B/CMakeCache.txt")
other=$(find "$O/stage" -type f ! -path "$D/*" ${AD:+! -path "$O/stage$AD/*"} ${DD:+! -path "$O/stage$DD/*"})
[ -z "$other" ] && ok "nothing installed outside the VST3, app and menu dirs" || ko "files outside VST3/app/menu dirs: $(echo "$other" | head -2)"
if grep -q '^BRISBANE_STANDALONE:BOOL=ON' "$B/CMakeCache.txt"; then
	nb=$(wc -l < "$O/stage-names.txt")
	na=$(find "$O/stage$AD" -maxdepth 1 -type f -perm -u+x 2>/dev/null | wc -l)
	nd=$(find "$O/stage$DD" -maxdepth 1 -name 'brisbane-*.desktop' 2>/dev/null | wc -l)
	bad=$(grep -L '^Exec="'"$AD"'/' "$O/stage$DD"/brisbane-*.desktop 2>/dev/null | head -1)
	[ "$na" = "$nb" ] && [ "$nd" = "$nb" ] && [ -z "$bad" ] && ok "standalone: $na apps in $AD, $nd menu entries in $DD (Exec = installed app)" \
		|| ko "standalone: apps $na, menu entries $nd, bundles $nb${bad:+, bad Exec in $bad}"
fi

# 3. strip
DESTDIR="$O/stage-strip" cmake --install "$B" --strip > "$O/install-strip.log" 2>&1 || ko "--strip install rc=$?"
ns=0 nbad=0
while IFS= read -r so; do
	ns=$((ns + 1))
	exp=$(nm -D --defined-only "$so" | awk '{print $3}' | sort | tr '\n' ' ')
	if file "$so" | grep -q 'not stripped' || [ "$exp" != "GetPluginFactory ModuleEntry ModuleExit " ]; then
		nbad=$((nbad + 1)); echo "  strip bad: $so ($exp)"
	fi
done < <(find "$O/stage-strip" -name '*.so')
before=$(du -sb "$D" | cut -f1); after=$(du -sb "$O/stage-strip$orig" | cut -f1)
[ "$nbad" -eq 0 ] && [ "$ns" -eq "$nb" ] && ok "--strip: $ns stripped, exports intact, $((before / 1048576)) -> $((after / 1048576)) MiB" ||
	ko "--strip: $nbad bad of $ns"

# 4. relative dir under a prefix
cmake "$B" -DBRISBANE_VST3_INSTALL_DIR=lib/vst3 > "$O/reconf1.log" 2>&1 &&
	cmake --install "$B" --prefix "$O/prefix" > "$O/install-prefix.log" 2>&1
n4=$(layout "$O/prefix/lib/vst3" 2>/dev/null | wc -l)
[ "$n4" -eq "$nb" ] && ok "relative dir under --prefix ($n4 bundles in <prefix>/lib/vst3)" || ko "relative dir: $n4 of $nb"
cmake "$B" -DBRISBANE_VST3_INSTALL_DIR="$orig" > "$O/reconf2.log" 2>&1 || ko "restore cache"

echo "install: pass=$pass fail=$fail (out: $O)"
[ "$fail" -eq 0 ]
