#!/bin/sh
# Diff of the modern working tree against the untouched reference tree.
# usage: mkdiff.sh [outfile]   (default: project-bristol/logs/bristol-modern.diff)
set -e
TOP=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$TOP/project-bristol/logs/bristol-modern.diff}
cd "$TOP"
diff -ruN \
  -x '*.o' -x '*.lo' -x '*.la' -x '.libs' -x '.deps' -x 'Makefile' -x 'config.h' \
  -x 'config.log' -x 'config.status' -x 'libtool' -x 'stamp-h1' -x 'startBristol' \
  -x 'autom4te.cache' -x '*~' \
  bristol-0.60.11 bristol-0.60.11-modern > "$OUT" || true
echo "$OUT: $(grep -c '^+++ ' "$OUT") files changed"
