#!/bin/bash
# T-V17 [S-V4]: load two plugin modules in one process the way a host with
# RTLD_GLOBAL would (A global, then B with RTLD_NOW) and count the symbols of B
# that the dynamic linker binds to A instead of to B itself (LD_DEBUG=bindings).
# 0 = no clash. Loads only (static initialisers run); no factory call.
# usage: check-vst3-coload.sh <builddir> <synthA> <synthB>
set -u
B=$1 A=$2 C=$3
so() { find "$B/synths/$1" -path '*/VST3/*.vst3/Contents/x86_64-linux/*.so' | head -1; }
a=$(so "$A") b=$(so "$C")
[ -n "$a" ] && [ -n "$b" ] || { echo "missing module"; exit 2; }
log=$(mktemp -d "${TMPDIR:-/tmp}/coload.XXXXXX")
LD_DEBUG=bindings LD_DEBUG_OUTPUT="$log/ld" python3 -I -c '
import ctypes, os, sys
ctypes.CDLL(sys.argv[1], mode=os.RTLD_NOW | os.RTLD_GLOBAL)
ctypes.CDLL(sys.argv[2], mode=os.RTLD_NOW | os.RTLD_LOCAL)
print("loaded both")' "$a" "$b" || { rm -rf "$log"; exit 2; }
n=$(cat "$log"/ld.* | grep -F "binding file $b " | grep -cF " to $a ")
cat "$log"/ld.* | grep -F "binding file $b " | grep -F " to $a " | sed -n 's/.*symbol `\(.*\)'"'"'.*/\1/p' | head -5 | sed 's/^/    /'
rm -rf "$log"
echo "coload $A -> $C: $n symbol(s) of $C bound to $A"
[ "$n" -eq 0 ]
