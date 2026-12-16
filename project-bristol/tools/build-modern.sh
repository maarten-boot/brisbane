#!/bin/sh
# Out-of-tree build of bristol-0.60.11-modern.
# usage: build-modern.sh <builddir> [configure args...]   env CFLAGS honoured, JOBS (default 2)
# Prints error/warning summary; full log in <builddir>/make.log
set -u
TOP=$(cd "$(dirname "$0")/../.." && pwd)
SRC=$TOP/bristol-0.60.11-modern
B=$1; shift
rm -rf "$B"; mkdir -p "$B"; cd "$B"
"$SRC/configure" --prefix="$B/inst" "$@" > configure.log 2>&1 || { echo "configure FAILED"; tail -20 configure.log; exit 2; }
make -k -j"${JOBS:-2}" > make.log 2>&1; rc=$?
echo "make rc=$rc errors=$(grep -c ' error:' make.log) warnings=$(grep -c ' warning:' make.log)"
grep -oE '\[-W[a-z0-9-]+(=[a-z0-9-]+)?\]' make.log | sort | uniq -c | sort -rn | head -20
exit $rc
