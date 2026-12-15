#!/bin/bash
# T-V18 [S-V12]: every Linux VST3 module needs at most the symbol versions of the oldest
# supported system (Ubuntu 24.04: glibc 2.39, libstdc++ GLIBCXX_3.4.32, CXXABI_1.3.15)
# and only the expected shared libraries.
# usage: check-vst3-abi.sh <builddir>     env: MAX_GLIBC, MAX_GLIBCXX, MAX_CXXABI
set -u
B=$1
MAX_GLIBC=${MAX_GLIBC:-2.39}
MAX_GLIBCXX=${MAX_GLIBCXX:-3.4.32}
MAX_CXXABI=${MAX_CXXABI:-1.3.15}
ALLOWED='libfreetype.so.6 libstdc++.so.6 libm.so.6 libgcc_s.so.1 libc.so.6 ld-linux-x86-64.so.2'
le() { [ "$(printf '%s\n%s\n' "$1" "$2" | sort -V | tail -1)" = "$2" ]; } # $1 <= $2
pass=0 fail=0
while IFS= read -r so; do
	bad=""
	vers=$(objdump -T "$so" | grep -oE '(GLIBC|GLIBCXX|CXXABI)_[0-9.]+' | sort -u)
	for k in GLIBC GLIBCXX CXXABI; do
		max=$(printf '%s\n' "$vers" | sed -n "s/^${k}_//p" | sort -V | tail -1)
		eval lim=\$MAX_$k
		[ -z "$max" ] || le "$max" "$lim" || bad="$bad ${k}_$max>$lim($(objdump -T "$so" | grep -F "${k}_$max)" | awk '{print $NF}' | head -3 | tr '\n' ' '))"
	done
	for n in $(objdump -p "$so" | awk '/NEEDED/{print $2}'); do
		case " $ALLOWED " in *" $n "*) ;; *) bad="$bad needs:$n" ;; esac
	done
	if [ -z "$bad" ]; then pass=$((pass + 1)); else fail=$((fail + 1)); echo "FAIL $(basename "$so"):$bad"; fi
done < <(find "$B/synths" -path '*/VST3/*.vst3/Contents/x86_64-linux/*.so' | sort)
echo "abi: pass=$pass fail=$fail (max GLIBC_$MAX_GLIBC GLIBCXX_$MAX_GLIBCXX CXXABI_$MAX_CXXABI)"
[ "$fail" -eq 0 ] && [ "$pass" -gt 0 ]
