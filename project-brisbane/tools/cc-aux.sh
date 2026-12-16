#!/bin/sh
# gcc wrapper: adds -aux-info <dir>/<source>.aux for each compile
src=""; for a in "$@"; do case "$a" in *.c) src="$a";; esac; done
if [ -n "$src" ]; then
  exec gcc "$@" -aux-info "$AUXDIR/$(echo "$src" | sed 's|.*/bristol-0.60.11-modern/||; s|/|__|g').aux"
fi
exec gcc "$@"
