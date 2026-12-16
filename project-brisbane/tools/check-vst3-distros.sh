#!/bin/bash
# T-V19 [S-V12]: load every Linux VST3 module of <builddir> in containers of the supported systems
# (dlopen, ModuleEntry, factory, class list, ModuleExit), with only the runtime libraries installed.
# vst3load is built in the Ubuntu 24.04 build image, so it runs on all of them.
# usage: check-vst3-distros.sh <builddir> <outdir> [image ...]
#   default images: ubuntu:24.04 debian:13 fedora:44 fedora:45
# env: BUILD_IMAGE (default localhost/brisbane-build-u2404:1),
#      CA_BUNDLE (host CA file mounted while building the Fedora images, for TLS-intercepting proxies;
#      default /etc/ssl/certs/ca-certificates.crt, empty = none)
set -u
TOP=$(cd "$(dirname "$0")/../.." && pwd)
BUILD_IMAGE=${BUILD_IMAGE:-localhost/brisbane-build-u2404:1}
B=$(cd "$1" && pwd); O=$2; shift 2
[ $# -gt 0 ] || set -- ubuntu:24.04 debian:13 fedora:44 fedora:45
mkdir -p "$O"; O=$(cd "$O" && pwd)
CA_BUNDLE=${CA_BUNDLE-/etc/ssl/certs/ca-certificates.crt}
podman image exists "$BUILD_IMAGE" || { echo "no $BUILD_IMAGE: run build-vst3-compat.sh once"; exit 2; }
podman run --rm --userns=keep-id -v "$TOP/project-brisbane/tools:/src:ro" -v "$O:/out" "$BUILD_IMAGE" \
	gcc -std=c11 -O2 -Wall -o /out/vst3load /src/vst3load.c -ldl || { echo "vst3load build FAILED"; exit 2; }
find "$B/synths" -path '*/VST3/*.vst3/Contents/x86_64-linux/*.so' | sort | sed "s|^$B|/b|" > "$O/modules.txt"
n=$(wc -l < "$O/modules.txt")
fails=0
: > "$O/summary.txt"
for img in "$@"; do
	tag=localhost/brisbane-rt-${img//[:\/]/-}:1
	case $img in
	fedora*) ref=registry.fedoraproject.org/$img; inst='dnf -y -q install freetype libstdc++ && dnf clean all'
		cav=(); [ -n "$CA_BUNDLE" ] && [ -f "$CA_BUNDLE" ] && cav=(-v "$CA_BUNDLE:/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem:ro") ;;
	*) cav=(); ref=docker.io/library/$img; inst='apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends libfreetype6 libstdc++6 >/dev/null && rm -rf /var/lib/apt/lists/*' ;;
	esac
	if ! podman image exists "$tag"; then
		printf 'FROM %s\nRUN %s\n' "$ref" "$inst" | podman build -q "${cav[@]}" -t "$tag" -f - "$O" > /dev/null ||
			{ echo "FAIL $img: image build" | tee -a "$O/summary.txt"; fails=$((fails + 1)); continue; }
	fi
	log="$O/${img//[:\/]/-}.log"
	podman run --rm --userns=keep-id -v "$B:/b:ro" -v "$O:/out:ro" -e HOME=/tmp "$tag" \
		sh -c 'cat /etc/os-release | grep ^PRETTY_NAME; ldd --version | head -1; tr "\n" "\0" < /out/modules.txt | xargs -0 /out/vst3load' > "$log" 2>&1
	ok=$(grep -c '^OK ' "$log")
	os=$(sed -n 's/^PRETTY_NAME=//p' "$log" | tr -d '"')
	glibc=$(sed -n '2p' "$log" | awk '{print $NF}')
	if [ "$ok" -eq "$n" ]; then r=PASS; else r=FAIL; fails=$((fails + 1)); fi
	echo "$r $img ($os, glibc $glibc): $ok/$n loaded" | tee -a "$O/summary.txt"
	grep -m3 '^FAIL' "$log" | sed 's/^/    /' | tee -a "$O/summary.txt"
done
echo "distros: fail=$fails" | tee -a "$O/summary.txt"
[ "$fails" -eq 0 ]
