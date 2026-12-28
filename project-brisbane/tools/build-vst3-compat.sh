#!/bin/sh
# S-V12: build vst3-modern in an Ubuntu 24.04 container (podman, rootless), so the plugins
# run on Ubuntu 24.04+, Debian 13+ and Fedora 44+. Same arguments as build-vst3.sh.
# usage: build-vst3-compat.sh <builddir> [synth ...]
# env: WHAT (all, vst, bin), JOBS: as build-vst3.sh
# env: IMAGE (default localhost/brisbane-build-u2404:1), CMAKE_ARGS (passed on)
# The builddir must be inside the repository (it is the only mount). Do not reuse a builddir made on the host.
set -u
TOP=$(cd "$(dirname "$0")/../.." && pwd)
IMAGE=${IMAGE:-localhost/brisbane-build-u2404:1}
B=$1; shift
mkdir -p "$B"; B=$(cd "$B" && pwd)
case "$B" in "$TOP"/*) ;; *) echo "builddir must be inside $TOP"; exit 2 ;; esac
if [ -f "$B/CMakeCache.txt" ] && ! grep -q '^BRISBANE_BUILD_ENV:STRING=u2404' "$B/CMakeCache.txt"; then
	echo "$B was configured outside the container: use a new builddir"; exit 2
fi
if ! podman image exists "$IMAGE"; then
	podman build -q -t "$IMAGE" -f "$TOP/project-brisbane/tools/containers/build-u2404.Containerfile" \
		"$TOP/project-brisbane/tools/containers" > /dev/null || { echo "image build FAILED"; exit 2; }
fi
# JUCE copy: tmp/juce-7.0.12 inside the repo, so the one mount covers it.
# HOME: the default install dir (~/.vst3) is taken from it at configure time.
exec podman run --rm --userns=keep-id -v "$TOP:$TOP" -w "$TOP" -e HOME="$HOME" -e JOBS="${JOBS:-2}" -e WHAT="${WHAT:-all}" -e CMAKE_ARGS="${CMAKE_ARGS:-} -DBRISBANE_BUILD_ENV:STRING=u2404" \
	"$IMAGE" sh "$TOP/project-brisbane/tools/build-vst3.sh" "$B" "$@"
