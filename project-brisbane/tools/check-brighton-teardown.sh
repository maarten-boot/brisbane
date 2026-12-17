#!/bin/sh
# T-V23 [S-V10]: native Brighton teardown test per synth (P4.4), meant for an ASan build.
# usage: check-brighton-teardown.sh <builddir> <outdir> [synth ...]
# Build:  cmake -S vst3-modern -B tmp/v3asan -G Ninja -DFETCHCONTENT_SOURCE_DIR_JUCE=$PWD/tmp/juce-7.0.12 \
#           -DBRISBANE_TEARDOWN_TEST=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo \
#           "-DCMAKE_C_FLAGS=-fsanitize=address -fno-omit-frame-pointer" "-DCMAKE_EXE_LINKER_FLAGS=-fsanitize=address"
#         cmake --build tmp/v3asan -j2 --target $(ninja -C tmp/v3asan -t targets all | grep -o '^Bristol[A-Za-z0-9]*_teardown' | sort -u)
# Each synth's Bristol<synth>_teardown creates the Brighton window (bjCreate, bitmap root = synth source folder,
# as the audit tests) and closes it as the editor does (bjDestroy: brightonRemoveInterface + bjFreeSynth, P4.4
# part B), CYCLES times; every reopened framebuffer must equal the first (rc 3 otherwise). Runs in <outdir>/<synth>,
# with TMPDIR and XDG_CACHE_HOME under <outdir>. PASS = exit 0 and no AddressSanitizer error.
# env: CYCLES (default 1), TIMEOUT (seconds, default 60), LEAKS=1 (ASan leak check on; leaks are counted, not failed;
# compare CYCLES=1 with CYCLES=3 for the leak per close), BJ_FBDUMP=<dir> (passed through: fb<N>.ppm per cycle)
set -u
TOP=$(cd "$(dirname "$0")/../.." && pwd)
B=$(cd "$1" && pwd); O=$2; shift 2
mkdir -p "$O"; O=$(cd "$O" && pwd)
SYN=$TOP/vst3-modern/synths
[ $# -gt 0 ] && LIST="$*" || LIST=$(ls "$SYN")
: > "$O/summary.txt"
mkdir -p "$O/tmp" "$O/cache"
pass=0 fail=0 miss=0
for s in $LIST; do
	e=$B/synths/$s/Bristol${s}_teardown
	if [ ! -x "$e" ]; then
		echo "MISSING $s" | tee -a "$O/summary.txt"; miss=$((miss + 1)); continue
	fi
	mkdir -p "$O/$s"
	if [ "${LEAKS:-0}" = 1 ]; then aopt=detect_leaks=1; else aopt=detect_leaks=0; fi
	(cd "$O/$s" && TMPDIR="$O/tmp" XDG_CACHE_HOME="$O/cache" ASAN_OPTIONS="$aopt:exitcode=99" \
		timeout "${TIMEOUT:-60}" "$e" "$SYN/$s" "${CYCLES:-1}") > "$O/$s.log" 2>&1
	rc=$?
	asan=$(grep -m1 '^SUMMARY: AddressSanitizer' "$O/$s.log" | sed 's/^SUMMARY: AddressSanitizer: //')
	leaks=$(grep -c '^Direct leak\|^Indirect leak' "$O/$s.log")
	if [ $rc -eq 0 ] && grep -q '^teardown: PASS' "$O/$s.log"; then
		r=PASS; pass=$((pass + 1))
	elif [ -n "$asan" ] && ! grep -q 'ERROR: AddressSanitizer' "$O/$s.log" && grep -q '^teardown: PASS' "$O/$s.log"; then
		r=PASS; pass=$((pass + 1)) # leak report only
	else
		r=FAIL; fail=$((fail + 1))
	fi
	echo "$r $s rc=$rc leaks=$leaks ${asan:+asan: $asan}" | tee -a "$O/summary.txt"
done
echo "TOTAL pass=$pass fail=$fail missing=$miss" | tee -a "$O/summary.txt"
[ $fail -eq 0 ] && [ $miss -eq 0 ]
