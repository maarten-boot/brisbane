# Conversation log 2026-12-16 (continues 2026-12-15 section 11)

## 1. P3.5b: plugins for older systems
- User: the installed plugins fail on Ubuntu 24.04, `GLIBC_2.43` not found. Cause: built on 26.04; only `atan2f` and `sqrtf` need 2.43.
- User: support Debian 13, Ubuntu 24.04 and later, later Fedora 44 and 45 (latest Fedora image here is 45: confirmed).
- `build-vst3-compat.sh`: rootless podman Ubuntu 24.04 container (`containers/build-u2404.Containerfile`). New Spec S-V12, tests T-V18/T-V19.
- `check-vst3-abi.sh` (T-V18) and `check-vst3-distros.sh` with `vst3load.c` (T-V19). Fedora image build needed the host CA bundle (TLS proxy).
- Container build `tmp/v3c`: 40/40; ABI 40/40; loads 40/40 on Ubuntu 24.04, Debian 13, Fedora 44, Fedora 45; exports, IDs, GUI smoke, T-V5 PASS.
- The host build fails T-V18/T-V19 as the user saw (negative control).
- Install default dir in the container was `/home/ubuntu/.vst3`: container now gets the host HOME. Install-time `$ENV{HOME}` tried, does not work in CMake.
