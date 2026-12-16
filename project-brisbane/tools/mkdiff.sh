#!/bin/sh
# Diff of the modern working tree against the untouched reference tree.
# usage: mkdiff.sh [-f] [outfile]   (default: project-brisbane/logs/bristol-modern.diff)
#   -f  format both trees with the modern tree's .clang-format first (copies in
#       ./tmp/mkdiff-fmt), so the diff shows real changes, not the Phase 2b reformat.
set -e
FMT=0
[ "${1:-}" = "-f" ] && { FMT=1; shift; }
TOP=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$TOP/project-brisbane/logs/bristol-modern.diff}
A=bristol-0.60.11
B=bristol-0.60.11-modern
cd "$TOP"
if [ $FMT = 1 ]; then
	W=$TOP/tmp/mkdiff-fmt
	rm -rf "$W"; mkdir -p "$W"
	cp -a "$A" "$B" "$W/"
	cp "$B/.clang-format" "$B/.clang-format-ignore" "$W/$A/"
	for t in "$A" "$B"; do
		(cd "$W/$t" && find . -name '*.[ch]' -print0 | xargs -0 clang-format -i)
	done
	rm "$W/$A/.clang-format" "$W/$A/.clang-format-ignore"
	cd "$W"
fi
diff -ruN \
  -x '*.o' -x '*.lo' -x '*.la' -x '.libs' -x '.deps' -x 'Makefile' -x 'config.h' \
  -x 'config.log' -x 'config.status' -x 'libtool' -x 'stamp-h1' -x 'startBristol' \
  -x 'autom4te.cache' -x '*~' \
  "$A" "$B" > "$OUT" || true
echo "$OUT: $(grep -c '^+++ ' "$OUT") files changed"
