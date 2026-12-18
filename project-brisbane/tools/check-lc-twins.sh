#!/bin/sh
# T-V35 [S-V13, S-V7] (G15): case-only twin bitmaps (touchnlG/touchnlg, voxM2/voxm2) draw as in Bristol.
# usage: check-lc-twins.sh <builddir> <outdir> [synth ...]   (default: every synth whose manifest has a <name>_lc.xpm)
# Needs Bristol<synth>_teardown (build with -DBRISBANE_TEARDOWN_TEST=ON). Per synth, lc-twin-roots.py makes three
# bitmap roots; the teardown binary draws the panel once from each (BJ_FBDUMP) and the framebuffers are compared:
#   new    (plugin's extraction: lowercase twin as <name>_lc.xpm, xpmread() maps it) must equal
#   orig   (Bristol's layout, both twins under their real names), and
#   mergedL/U (old extraction on Windows/macOS: one image for both twins, either one) at least one must differ from
#   orig (the test can see G15; the start panel may show only one twin).
# PASS = all four runs exit 0, new == orig, mergedL or mergedU != orig.
# Output: <outdir>/<synth>/{roots/, new|orig|mergedL|mergedU/fb0.ppm, *.log}, <outdir>/summary.txt
set -u
TOP=$(cd "$(dirname "$0")/../.." && pwd)
B=$(cd "$1" && pwd); O=$2; shift 2
mkdir -p "$O"; O=$(cd "$O" && pwd)
SYN=$TOP/vst3-modern/synths
if [ $# -gt 0 ]; then LIST="$*"; else
	LIST=$(grep -l '_lc\.xpm"' "$SYN"/*/Source/BitmapManifest.h | sed 's|.*/synths/\([^/]*\)/.*|\1|')
fi
: > "$O/summary.txt"
for s in $LIST; do
	e=$B/synths/$s/Bristol${s}_teardown
	[ -x "$e" ] || { echo "MISSING $s" | tee -a "$O/summary.txt"; continue; }
	W=$O/$s; rm -rf "$W"; mkdir -p "$W/tmp" "$W/cache"
	pairs=$(python3 "$TOP/project-brisbane/tools/lc-twin-roots.py" "$s" "$W/roots")
	fail=""
	for r in new orig mergedL mergedU; do
		mkdir -p "$W/$r"
		(cd "$W/$r" && TMPDIR="$W/tmp" XDG_CACHE_HOME="$W/cache" BJ_FBDUMP="$W/$r" ASAN_OPTIONS=detect_leaks=0 \
			timeout 60 "$e" "$W/roots/$r" 1) > "$W/$r.log" 2>&1 || fail="$fail $r-rc$?"
		[ -s "$W/$r/fb0.ppm" ] || fail="$fail $r-nofb"
	done
	cmp -s "$W/new/fb0.ppm" "$W/orig/fb0.ppm" || fail="$fail new!=orig"
	if cmp -s "$W/mergedL/fb0.ppm" "$W/orig/fb0.ppm" && cmp -s "$W/mergedU/fb0.ppm" "$W/orig/fb0.ppm"; then
		fail="$fail merged==orig"
	fi
	if [ -z "$fail" ]; then echo "PASS $s twins=$pairs"; else echo "FAIL $s twins=$pairs:$fail"; fi | tee -a "$O/summary.txt"
done
grep -q '^FAIL\|^MISSING' "$O/summary.txt" && exit 1
exit 0
