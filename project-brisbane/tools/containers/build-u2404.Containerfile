# Brisbane VST3 build environment: Ubuntu 24.04 (glibc 2.39, gcc 13).
# Binaries built here run on Ubuntu 24.04+, Debian 13+, Fedora 44+ (Spec S-V12).
# Used by project-brisbane/tools/build-vst3-compat.sh; the repository is mounted, nothing is copied in.
FROM docker.io/library/ubuntu:24.04
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        g++ cmake ninja-build pkg-config git ca-certificates file binutils \
        libx11-dev libxext-dev libxinerama-dev libxrandr-dev libxcursor-dev libxcomposite-dev \
        libfreetype-dev libfontconfig1-dev libasound2-dev \
    && rm -rf /var/lib/apt/lists/*
