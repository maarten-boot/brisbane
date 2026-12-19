#!/bin/sh
# T-V12 [S-V11]: run the port's native audit tests (*Tests console apps, built with -DBJ_BUILD_TESTS=ON).
# usage: run-audit-tests.sh <builddir> <outdir> [synth ...]      e.g. run-audit-tests.sh $PWD/tmp/v3p3 $PWD/tmp/t-v12
# Each test gets the synth source folder as argv[1] (bitmap root) and runs in <outdir>/<synth>, where its panel
# dumps (panel.png, *.ppm) land; TMPDIR and XDG_CACHE_HOME are under <outdir>, so nothing lands in the source
# tree, /tmp or ~/.cache. PASS = exit 0. Writes <outdir>/<test>.log and <outdir>/summary.txt.
# env: TIMEOUT (seconds per test, default 600)
set -u
TOP=$(cd "$(dirname "$0")/../.." && pwd)
B=$(cd "$1" && pwd); O=$2; shift 2
mkdir -p "$O"; O=$(cd "$O" && pwd)
SYN=$TOP/vst3-modern/synths
[ $# -gt 0 ] && LIST="$*" || LIST=$(ls "$SYN")
: > "$O/summary.txt"
mkdir -p "$O/tmp" "$O/cache"
# G17: the start time from this machine's clock, not a marker file's mtime: the repo is on virtiofs, whose timestamps
# come from the host clock (seen ~0.1 s ahead), so a /tmp file written just after the marker looked older than it.
START=$(date +%s.%N)
pass=0 fail=0 miss=0
for s in $LIST; do
	exes=$(find "$B/synths/$s" -type f -perm -u+x -path '*Tests*_artefacts/*' -name 'Bristol*Tests*' 2>/dev/null | sort)
	if [ -z "$exes" ]; then
		echo "MISSING $s" | tee -a "$O/summary.txt"; miss=$((miss + 1)); continue
	fi
	for e in $exes; do
		n=$(basename "$e")
		t0=$(date +%s)
		mkdir -p "$O/$s"
		(cd "$O/$s" && TMPDIR="$O/tmp" XDG_CACHE_HOME="$O/cache" timeout "${TIMEOUT:-600}" "$e" "$SYN/$s") > "$O/$n.log" 2>&1
		rc=$?
		dt=$(($(date +%s) - t0))
		works=$(grep -c 'WORKS' "$O/$n.log"); broken=$(grep -c 'BROKEN' "$O/$n.log")
		last=$(grep -E 'RESULT|SUMMARY|PASSED|FAILURES' "$O/$n.log" | tail -1)
		if [ $rc -eq 0 ]; then r=PASS; pass=$((pass + 1)); else r=FAIL; fail=$((fail + 1)); fi
		printf '%-4s %-44s rc=%-3s %4ss works=%-3s broken=%-3s %s\n' "$r" "$n" "$rc" "$dt" "$works" "$broken" "$last" | tee -a "$O/summary.txt"
	done
done
# other sessions also write to /tmp: list what is new (gcc temporaries cc* left out), check by name
find /tmp -maxdepth 1 -newermt "@$START" ! -path /tmp ! -name 'cc*' > "$O/new-in-tmp.txt" 2>/dev/null
git -C "$TOP" status --short --ignored -- vst3-modern | grep '^??' > "$O/new-in-src.txt"
echo "TOTAL pass=$pass fail=$fail missing=$miss new-in-/tmp=$(wc -l < "$O/new-in-tmp.txt") (see new-in-tmp.txt) new-in-source=$(wc -l < "$O/new-in-src.txt")" | tee -a "$O/summary.txt"
[ $fail -eq 0 ] && [ $miss -eq 0 ]
