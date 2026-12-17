# Brisbane: session handover (updated 2026-12-17, after P4.4 part B and its crosscheck)

Read this first in a new session. Then read Plan.md, Spec.md, Tests.md and
the latest Conversation-YYYY-MM-DD.md (2026-12-17 sections 7–8) and the last section of Crosscheck-2026-12-15.md, all in this folder.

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
- Docs live in `project-brisbane/`, not `docs/planning/`.
- Keep a daily log in `project-brisbane/Conversation-YYYY-MM-DD.md`. Trace tests to Spec items.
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
  - `project-brisbane/`: docs and tools.

## Memory
Claude memory (this project key) holds: project name, git workflow, docs location, related repos,
and "suggest /clear with an updated Handover.md at break points".

## Tools (project-brisbane/tools)
- `build-modern.sh <builddir> [configure args]`: out-of-tree configure, `make -k`, error/warning summary. Install prefix is `<builddir>/inst`.
  Typical: `project-brisbane/tools/build-modern.sh $PWD/tmp/bm && (cd tmp/bm && make install)`.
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
- `build-vst3-win.sh <builddir> [synth...]` (P3.6, S-V7): Windows cross build, llvm-mingw from `LLVM_MINGW_DIR`
  (default `tmp/toolchains/llvm-mingw-20261202-ucrt-ubuntu-22.04-x86_64`). `check-vst3-win.sh <builddir> <outdir>` (T-V20): layout,
  imports, exports, Wine load, staged install. `vst3load.c` builds for Linux and Windows.
- All build scripts: `JOBS` parallel jobs, default 2 (host rule: other build sessions run here).
- `check-vst3-exports.sh <builddir>` (T-V3), `check-vst3-coload.sh <builddir> A B` (T-V17): exports and RTLD_GLOBAL clash check.
- `run-audit-tests.sh <builddir> <outdir> [synth...]` (T-V12): the 42 native audit test apps (build with `CMAKE_ARGS=-DBJ_BUILD_TESTS=ON`
  or `cmake -DBJ_BUILD_TESTS=ON` on the builddir); each runs in `<outdir>/<synth>`. `tmp/v3p3` has them built.
- `check-vst3-validator.sh <builddir> <outdir> [synth...]` (T-V7, S-V8): Steinberg validator per plugin; Windows build via Wine. `VARGS=-e`
  extensive, `TMO` timeout. Validators: `tmp/vst3sdk-build` (Linux), `tmp/vst3sdk-win` (llvm-mingw, wrapper `tmp/vst3sdk-wrap`); recipe in header.
- `minidaw-vst3.sh <builddir> <outdir> [synth | A+B ...]` (T-V8..T-V11, P4.3; T-V25 run 4): mini-daw on Xvfb, offline render; per synth
  4 runs (render, editor 3×, save; reopen + `params 1`; tweaked state; host automation with `param`, mini-daw ≥ 1.4.0, `AUTOMATE=0` off).
  `A+B`: stems (T-V9). Helper `audiocheck.py` (MIDI take, WAV stats, compare, tweak, paramscript). `KNOB_NA` default now empty.
- `check-brighton-teardown.sh <builddir> <outdir> [synth...]` (T-V23, P4.4): native `Bristol<synth>_teardown` (built with
  `-DBRISBANE_TEARDOWN_TEST=ON`, source `vst3-modern/brighton/teardown_test.c`) under ASan: create, `bjDestroy`, per cycle; reopened
  framebuffer must equal the first; env CYCLES, LEAKS=1 (leak per close: compare CYCLES=1 and 3), TIMEOUT, BJ_FBDUMP=<dir>.
- `asan-minidaw.sh` (T-V24): MINIDAW wrapper for ASan plugin builds (libasan preloaded, reports in `$ASAN_LOG_DIR`, `ASAN_EXTRA`).
  ASan recipe: `vst3-modern/README.md` "Changes in P4.4".
- `check-vst3-bitmaps.py [synth...]` (T-V22): static manifest/bitmap check, no build needed. `gui-smoke-vst3.sh` now also checks the
  extracted bitmap count (T-V15b, empty-editor detector) and keeps `screen.png` per plugin.
- `cc-aux.sh`: gcc wrapper producing `-aux-info` files (`AUXDIR=...`), used by `protofix.py` and `krfix.py`, the C23 prototype and K&R converters.

## Status (snapshot 2026-12-17, evening)
- **Done**: Phase 1, Phase 2 (P2.1–P2.7), Phase 2b, Phase 3 (P3.1–P3.6, P3.5b), P4.1, P4.2, P4.3, P4.4 part A, G19, **P4.4 part B**.
  Crosschecks: up to "after P4.4 part B" (last section of `Crosscheck-2026-12-15.md`; Spec 0.13; gaps G22–G24).
- **P4.4 part B** (commit 06b0bf2): editor close destroys the Brighton window. `bjDestroy` refcounted (editors of one synth share the
  window), last close → `brightonRemoveInterface` + shim `bjFreeSynth`. Second window per process made equal to the first: libbvg window,
  colour cache/`haveblue`, double-click timers, bitmaps/devices/palette freed (libbrighton); `vst3-modern/brighton/bj_template.c`
  (static app template + pot wobble restored); 27 panels reset statics at the top of init. Results: T-V23 4 cycles 40/40, 0 leak per
  close (was 0.7–4.3 MB); T-V24 rerun + T-V26 (same synth twice) PASS under ASan; v3p3 minidaw/GUI/audit PASS; native 38/43.
  Scripts used for the 40/26 scripted edits: `tmp/p44b/edit.py`, `tmp/p44b/statics.py` (one-off, not in tools).
- **Where it stopped**: part B committed, crosscheck + this handover committed. Nothing running. Not pushed (user pushes).
- **Next** (Plan P4.4 last items):
  1. G24 (Windows): `bjCreate` sets BRIGHTON on every open while libbrighton caches the getenv pointer (`brightonhome`); on Windows
     `_putenv_s` may free it. Set it once per process (40 backends, scripted) or add a setter in libbrighton (open decision in Findings).
  2. G18 decision (phase-wrap loops in 8 synths): ask the user, P4.4 or Phase 7.
  3. G22: rebuild `tmp/v3c` (`build-vst3-compat.sh`) and `tmp/v3w` (`build-vst3-win.sh`), rerun T-V13, T-V18, T-V19, T-V5 (v3c) and
     T-V20 (v3w). Full builds ~25–35 min each at -j2; do not run two builds at once.
  4. Ask user: delete `tmp/v3asan` (23 GB)? Incremental ASan rebuild was 6 min; a fresh one ~4 h.
  5. Close P4.4, then P4.5 (user tests v3c on Ubuntu 24.04, v3w in FL Studio).
- **Open for the user**: try `tmp/v3w` on Windows (FL Studio: editor, sound; G12/G13) — after G24 + G22;
  install a rebuilt v3c on Ubuntu 24.04 and check BassMaker, Bme700, VoxContinental300, YamahaCS80 editors;
  T-R3b (rtkit from a local desktop session); later T-R4 (bare metal).
- **Open decisions**: C++ style for the port's code (Phase 4); `setenv("BRIGHTON")` → setter in libbrighton (Findings, P4; see G24);
  suspect bugs in Findings.md are fixed in Phase 7 (user decision; G23 joins them); JUCE 8/9 (AGPL) later; G18.
- **mini-daw**: 1.4.0 at `../mini-daw/build/src/mini-daw` (commit 879a37d). No open request.

### Native Bristol (Phases 1–2b)
- Smoke 38/43 (again 2026-12-17 after the P4.4 libbrighton fixes, `tmp/bm` rebuilt); ms20, cs80, granular, aks, mixer → Phase 7. gcc: 0 errors, 156 warnings; clang 21: 0 errors, 120 warnings.
- `bristol-0.60.11-modern/.clang-format` (`Language: C`) + `.clang-format-ignore`; code is clang-format clean: run `clang-format -i`
  on touched .c/.h before each commit. `git config blame.ignoreRevsFile .git-blame-ignore-revs` hides the reformat commits.
- `tmp/bm` rebuilt 2026-12-17 (P4.4). Suspect code for Phase 7: Findings.md, `logs/p2b-misleading-indentation.log`.

### VST3 (Phase 3): `vst3-modern/` (read its README.md)
- JUCE 7.0.12 via FetchContent pinned to 4f43011b, `EXCLUDE_FROM_ALL`; local copy `tmp/juce-7.0.12`. CMake ≥ 3.28.
- One Brighton library (`vst3-modern/brighton/`, `brisbane_add_brighton()`), shared `shim/`; 3 exports per module (version script);
  cache dir `~/.cache/brisbane` (`common/BjPaths.h`); install to `~/.vst3` (`BRISBANE_VST3_INSTALL_DIR`, fixed at configure time).
- Builds (G22: only v3p3 has the P4.4 fixes):
  - `tmp/v3p3`: host 26.04 build (`build-vst3.sh`), needs glibc 2.43: local use only.
  - `tmp/v3c`: Ubuntu 24.04 container build (`build-vst3-compat.sh`), runs on Ubuntu 24.04+, Debian 13+, Fedora 44/45 (S-V12). Use this one for others.
- Full build ~25–35 min; reconfigure regenerates binary data but ninja restat keeps rebuilds small.
- Last results: exports, IDs, ABI (v3c) 40/40; distro loads 40/40 ×4; GUI smoke 39 + Mixer SKIP; install 6/6.
- Third build `tmp/v3w`: Windows x86_64 (llvm-mingw), 40/40; T-V20 9/9, Wine load 40/40. The user installed v3p3 on Ubuntu 24.04 by
  mistake once (GLIBC_2.43): give others v3c; `build-vst3.sh` now warns. Session test output (v3lin, t-v20, Wine prefix) deleted; kept `tmp/v3w`, `tmp/toolchains`.
- JUCE copy `tmp/juce-7.0.12` is patched in the work tree (`cmake/PatchJuce.cmake`, still at commit 4f43011b): v3p3/v3c rebuild the
  JUCE modules on their next build.

### Gotchas
- Wine: Ubuntu's wine has no `wineserver` on PATH (script copes). `check-vst3-win.sh` uses its own WINEPREFIX under the outdir.
- Container: rootless podman, images `localhost/brisbane-build-u2404:1` and `localhost/brisbane-rt-<distro>:1`. Builddir must be inside
  the repo and made by `build-vst3-compat.sh` (cache marker). The container gets the host `HOME` (install default).
- The network intercepts TLS: Fedora's dnf in containers needs the host CA bundle (`check-vst3-distros.sh` mounts it; env `CA_BUNDLE`).
- GUI smoke needs mini-daw at `../mini-daw/build/src`, Xvfb and xfwm4 (JUCE BadAtom without a window manager).
- `build-vst3*.sh <builddir> <synth>` narrows `BRISBANE_SYNTHS` in the cache: `cmake --install` then installs only that synth. Rerun
  without synth args before installing or staging.
- Never `git stash` while a background build runs (it briefly reverts the build's inputs).
- Audit tests write panel dumps into their cwd: always run them through `run-audit-tests.sh`.
- Waiting on background jobs: `pgrep -f '<pattern>'` inside a shell loop matches the loop's own command line; wait on a result line instead.
- Porter's README.txt/README.md in each synth folder still describe the old file list (left as delivered).
- ASan plugin builds: use RelWithDebInfo (Debug JUCE stops on assertions). A stale `_artefacts/Debug` (or other config) folder is
  picked by the scripts' `find ... | head -1`: delete it. In `sh`, `VAR=x exec cmd` does not reliably export VAR: export first.
- JUCE VST3 plugins list 2048+ "MIDI CC ch|cc" proxy parameters in `params`; `paramscript` skips them by name.
- `tmp/v3asan` (23 GB): full ASan build (RelWithDebInfo, ~4 h fresh, incremental minutes) incl. teardown tests and part B; delete on user OK.
- A second Brighton window per process needs libbrighton/panel state reset (P4.4 part B): new static state in a panel or libbrighton
  must be reset too, or T-V23's framebuffer check (cycles > 1) fails. Run `CYCLES=4 check-brighton-teardown.sh` after panel edits.
- `run-audit-tests.sh` reports other sessions' `/tmp/GMfifo*` (make jobserver) and untracked new files as new-in-/tmp / new-in-source.
- Once CI and releases exist, run the CLAUDE.md CI/release cleanup check. Currently none.
