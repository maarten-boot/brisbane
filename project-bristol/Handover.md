# Brisbane: session handover (updated 2026-12-16)

Read this first in a new session. Then read Plan.md, Spec.md, Tests.md and
the latest Conversation-YYYY-MM-DD.md (2026-12-16) and Crosscheck-2026-12-15.md, all in this folder.

## What the project is
- **Brisbane** is a continuation of Bristol/Brighton 0.60.11 (Nick Copeland, GPLv3+) and of the
  Windows VST3 port of 40 synths by Retromelon's TOYZ (JUCE 7.0.12). The name is a joke on Bristol/Brighton.
  Credit the origins clearly. Keep the original binary names, env vars and VST3 PLUGIN_CODEs/CIDs (Spec S-N1..S-N4).
- Goals, in order:
  1. Original builds and runs on modern Linux. Phases 1–2.
  2. Linux VST3. Phases 3–5.
  3. macOS, later.
  4. Super synth: module docs plus a dynamically configured engine holding all synths. Phase 6, inspired by LMW-Synth.
  5. Finish the unfinished emulations. Phase 7, a todo list; we decide later what to finish.
- Platform: Ubuntu 26.04 KVM/libvirt VM (dev). Plugin targets: Ubuntu 24.04+, Debian 13+, Fedora 44/45 (S-V12). User also runs Ubuntu 24.04.
  - gcc 15 (C23 default), autoconf 2.72, automake 1.18.1.
  - PipeWire 1.6.2 with pipewire-jack; JACK2 1.9.22 headers.
  - `ulimit -r 0`; rtkit is running.
  - Claude has no root.

## Working rules agreed with the user
- Caveman-style replies; user's global CLAUDE.md applies (logs, Plan/Spec/Tests, contrast rules, CI cleanup warnings).
- Docs live in `project-bristol/`, not `docs/planning/`.
- Keep a daily log in `project-bristol/Conversation-YYYY-MM-DD.md`. Trace tests to Spec items.
- **Claude never pushes.** After commits, give the user the exact `git push` commands. Claude has read-only `gh` access for monitoring.
- Temporary files, builds and test output go to `./tmp/` at the repo top level (gitignored), so the user can reach them.
- Commits end with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.
- Editing Brighton panel files is fine where needed. Restyling panels is out of scope.
- The user's related repos:
  - github.com/maarten-boot/mini-daw: the VST3 test host, scriptable with `--script`.
  - github.com/maarten-boot/software-synth-LMW: matrix view, 9P remote access, MCP. Its AGPL comes from JUCE 9; keep the Brisbane core plain C/C++ and GPLv3.
- JUCE 7.0.12 is GPLv3. JUCE 8/9 open source is AGPLv3, so a move to it would be a later, separate step.
- The user does not plan commercial use.

## Repository
- Remote: `origin = git@github.com:maarten-boot/brisbane.git`, public. User pushes; Claude's shell has no SSH key (verify with read-only `gh api`).
- Branches:
  - `main`: upstream imports only. Tags `upstream-bristol-0.60.11` and `upstream-vst3-2026-12-13`.
  - `modernise`: all the work. See `git log`.
- Layout:
  - `bristol-0.60.11/`: pristine reference.
  - `bristol-0.60.11-modern/`: the working tree.
  - `Bristol - VST3/`: the Windows port as delivered.
  - `project-bristol/`: docs and tools.

## Memory
Claude memory (this project key) holds: project name, git workflow, docs location, related repos,
and "suggest /clear with an updated Handover.md at break points".

## Tools (project-bristol/tools)
- `build-modern.sh <builddir> [configure args]`: out-of-tree configure, `make -k`, error/warning summary. Install prefix is `<builddir>/inst`.
  Typical: `project-bristol/tools/build-modern.sh $PWD/tmp/bm && (cd tmp/bm && make install)`.
- `smoke-all.sh <prefix> <outdir> [emus...]`: headless Xvfb test. Starts the engine, then the GUI; checks JACK ports and a clean SIGINT exit; writes `summary.txt`.
  Env vars: WAIT, AUDIO, ENGARGS. Run without emus for all 43.
- `mkdiff.sh [-f]`: diff of the modern tree against the pristine reference; `-f` formats both first.
- `connect-wait.sh <prefix> <outdir> [emu]`: T-R9, GUI before engine and no-engine timeout.
- `modnotice.py [--check]`: S-N4 modification notices (Bristol tree and vst3-modern/synths); re-run after each phase, `--check` before a release.
- `build-vst3.sh <builddir> [synth...]`, `check-vst3-ids.sh <builddir>`: VST3 build and T-V13 name/code check.
- `gui-smoke-vst3.sh <builddir> <outdir> [synth | A+B ...]`: T-V15, mini-daw on Xvfb, load + editor open/close per plugin or group.
- `build-vst3-compat.sh <builddir> [synth...]`: same as build-vst3.sh, in the Ubuntu 24.04 container (S-V12).
- `check-vst3-abi.sh <builddir>` (T-V18), `check-vst3-distros.sh <builddir> <outdir> [image...]` + `vst3load.c` (T-V19).
- `check-vst3-install.sh <builddir> <outdir>` (T-V5): layout, staged/stripped/relative installs; never touches the real `~/.vst3`.
- `check-vst3-exports.sh <builddir>` (T-V3), `check-vst3-coload.sh <builddir> A B` (T-V17): exports and RTLD_GLOBAL clash check.
- `cc-aux.sh`: gcc wrapper producing `-aux-info` files (`AUXDIR=...`), used by `protofix.py` and `krfix.py`, the C23 prototype and K&R converters.

## Status
- **Phase 1 done. Phase 2 done** (P2.1–P2.7). Smoke 38/43, identical to Phase 1; ms20, cs80, granular, aks, mixer → Phase 7.
  Default build at end of Phase 2: 0 errors, 225 warnings (156 after Phase 2b). `tmp/bm` is a Phase 2 build: rebuild before use.
- Open for the user: T-R3b (rtkit from a local desktop session). Later: T-R4 (bare metal).
- Crosscheck at end of Phase 2 done (`Crosscheck-2026-12-15.md`); G1/G2 done (notices, README/CREDITS/COPYING), launcher parked as P6.8.
- **Phase 2b done** (P2b.1–P2b.7, S-C1..S-C5, T-C1..T-C7 PASS).
  - `bristol-0.60.11-modern/.clang-format` (`Language: C`; C++ mode mangles `operator`/`new`/`template`) and `.clang-format-ignore` (3 data tables).
  - Code is clang-format clean. Run `clang-format -i` on touched .c/.h before each commit.
  - `-g0` objects byte-identical across the reformat. Smoke 38/43, identical to P2.7. gcc: 0 errors, 156 warnings. clang 21: 0 errors, 120 warnings.
  - `git config blame.ignoreRevsFile .git-blame-ignore-revs` hides the 23 reformat/brace commits in blame.
  - `mkdiff.sh -f` diffs formatted copies of both trees.
  - Suspect code for Phase 7 is in Findings.md ("Suspect code found in Phase 2b"), plus `logs/p2b-misleading-indentation.log`.
- Crosscheck end of Phase 2b done (second section of `Crosscheck-2026-12-15.md`).
- P2b.7 done: braces on every control body (`InsertBraces`), objects identical in 4 build configs.
- User decision: the suspect bugs in Findings.md are fixed in Phase 7, not before.
- **Phase 3 started.** P3.1 done: `vst3-modern/` (see its README.md), JUCE 7.0.12 via FetchContent pinned to 4f43011b,
  local copy `tmp/juce-7.0.12`. Build: `project-bristol/tools/build-vst3.sh $PWD/tmp/v3 [synth...]`; IDs: `tools/check-vst3-ids.sh tmp/v3`.
  All 40 build on Linux (35 min -j4), names/codes match the port. `tmp/v3` holds that full build.
- **P3.2 done**: one Brighton library `vst3-modern/brighton/` from the modernised tree (`brisbane_add_brighton()` per synth,
  LINK_GROUP RESCAN), shared `shim/`, gnu17 gone, 40 copies removed. Builds `tmp/v3` (P3.1) and `tmp/v3p2` (P3.2) deleted.
  GUI smoke: `project-bristol/tools/gui-smoke-vst3.sh tmp/v3p3 tmp/gs-p33` (needs mini-daw at ../mini-daw/build/src, Xvfb, xfwm4).
  Porter's README.txt/README.md inside each synth folder still describe the old file list (left as delivered).
- **P3.3 done**: version script `vst3-modern/cmake/vst3-linux-exports.map`, 3 exports per module; co-load clash test 0.
  `tmp/v3p3` holds the full P3.3 build. Checks: `check-vst3-exports.sh`, `check-vst3-coload.sh`, `gui-smoke-vst3.sh` (A+B mode).
- **P3.4 done**: `vst3-modern/common/BjPaths.h` `bjCacheRoot()`; bitmaps, DiagLog and OB-Xa memories in `~/.cache/brisbane`
  (or `$XDG_CACHE_HOME/brisbane`), Windows unchanged. `gui-smoke-vst3.sh` checks this (T-V4; `XDG=1`, `CACHECHECK=0`).
- **P3.5 done**: `cmake --install <builddir> [--strip]` puts the 40 bundles in `~/.vst3` (`BRISBANE_VST3_INSTALL_DIR`, DESTDIR, relative dir
  under the prefix). JUCE fetched `EXCLUDE_FROM_ALL`, CMake ≥ 3.28. Check: `check-vst3-install.sh <builddir> <outdir>` (T-V5);
  `VST3DIR=<dir> gui-smoke-vst3.sh` loads installed bundles. `tmp/v3p3` now holds the P3.5 build.
- **P3.5b done** [S-V12]: plugins for others are built in an Ubuntu 24.04 container: `project-bristol/tools/build-vst3-compat.sh $PWD/tmp/v3c`
  (rootless podman, image `localhost/brisbane-build-u2404:1`, builddir must be inside the repo and made by this script).
  They run on Ubuntu 24.04+, Debian 13+, Fedora 44/45. Host (26.04) builds need glibc 2.43: local use only.
  Checks: `check-vst3-abi.sh <builddir>` (T-V18), `check-vst3-distros.sh <builddir> <outdir>` (T-V19, containers; host CA bundle mounted for dnf).
  `tmp/v3c` = full container build, `tmp/v3p3` = full host build (P3.5).
- **Next: P3.6** Windows cross build [S-V7] (llvm-mingw; check the Windows install rule there, `<prefix>/vst3/<name>.vst3/Contents/x86_64-win/`).
  Later candidate (Findings): replace `setenv("BRIGHTON")` with a setter in libbrighton. C++ style: decide in Phase 4.
- modernise pushed at 4dcb287 (P3.4).
- Once CI and releases exist, run the CLAUDE.md CI/release cleanup check. Currently none.
