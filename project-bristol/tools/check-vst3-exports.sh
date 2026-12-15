#!/bin/bash
# T-V3 [S-V4]: every built Linux VST3 module exports exactly GetPluginFactory,
# ModuleEntry and ModuleExit (dynamic symbol table, defined symbols), and has
# no undefined symbols left after loading (ldd -r).
# usage: check-vst3-exports.sh <builddir>
set -u
B=$1
want=$'GetPluginFactory\nModuleEntry\nModuleExit'
pass=0 fail=0
while IFS= read -r so; do
	got=$(nm -D --defined-only "$so" | awk '{print $3}' | sort)
	undef=$(ldd -r "$so" 2>&1 | grep -c 'undefined symbol')
	n=$(printf '%s\n' "$got" | grep -c .)
	if [ "$got" = "$want" ] && [ "$undef" -eq 0 ]; then
		pass=$((pass + 1))
	else
		fail=$((fail + 1))
		echo "FAIL $(basename "$so"): $n exported, $undef undefined"
		printf '%s\n' "$got" | grep -vxF "$want" | head -5 | sed 's/^/    /'
	fi
done < <(find "$B/synths" -path '*/VST3/*.vst3/Contents/x86_64-linux/*.so' | sort)
echo "exports: pass=$pass fail=$fail"
[ "$fail" -eq 0 ] && [ "$pass" -gt 0 ]
