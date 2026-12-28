# Conversation log 2026-12-16 (continues 2026-12-15 section 11)

## 1. P3.5b: plugins for older systems
- User: the installed plugins fail on Ubuntu 24.04, `GLIBC_2.43` not found. Cause: built on 26.04; only `atan2f` and `sqrtf` need 2.43.
- User: support Debian 13, Ubuntu 24.04 and later, later Fedora 44 and 45 (latest Fedora image here is 45: confirmed).
- `build-vst3-compat.sh`: rootless podman Ubuntu 24.04 container (`containers/build-u2404.Containerfile`). New Spec S-V12, tests T-V18/T-V19.
- `check-vst3-abi.sh` (T-V18) and `check-vst3-distros.sh` with `vst3load.c` (T-V19). Fedora image build needed the host CA bundle (TLS proxy).
- Container build `tmp/v3c`: 40/40; ABI 40/40; loads 40/40 on Ubuntu 24.04, Debian 13, Fedora 44, Fedora 45; exports, IDs, GUI smoke, T-V5 PASS.
- The host build fails T-V18/T-V19 as the user saw (negative control).
- Install default dir in the container was `/home/ubuntu/.vst3`: container now gets the host HOME. Install-time `$ENV{HOME}` tried, does not work in CMake.

## 2. Cleanup and crosscheck
- User pushed 2cd74c1. Session test output in tmp/ and the stray ubuntu:latest image deleted; kept tmp/v3c, tmp/v3p3, build and runtime images.
- Crosscheck after P3.5/P3.5b appended to Crosscheck-2026-12-15.md: README deps/runtime fixed; gaps G10 (Windows side, P3.6), G11 (editor/sound on target systems, P4.5).

## 3. P3.6 Windows cross build (done)
- llvm-mingw 20261202 (LLVM 23.1.7, UCRT; the porter's version) downloaded to `tmp/toolchains/`, sha256 checked against the GitHub release digest.
- `vst3-modern/cmake/toolchain-llvm-mingw.cmake` (one for the project; `LLVM_MINGW_DIR`), `tools/build-vst3-win.sh`.
- clang 23 rejects a dead JUCE 7.0.12 template constructor (`AudioPluginInstance` from `short[n][2]`); the porter deleted it.
  `cmake/PatchJuce.cmake` removes it at configure time from the JUCE tree in use (idempotent, all platforms).
- Minimoog for Windows: imports only system DLLs and UCRT, exports InitDll/ExitDll/GetPluginFactory, loads under Wine
  (`vst3load.c` now builds for Windows too). `tools/check-vst3-win.sh` (T-V20) written. Full 40 build running.
- User: Ubuntu 24.04 failure was the v3p3 build installed by mistake; reinstalled from v3c (staged `cmake --install --strip`), ldd OK.
  `build-vst3.sh` now warns when a build needs glibc > 2.39.
- User (G11): YamahaCS80 shows no editor; Minimoog notes hang when played with the mouse. Recorded in Findings and Plan P4.5.
- User: host is mini-daw; fix G11 issues in P4.5, continue P3.6.
- User: host rule, at most `-j2`; build scripts default to `JOBS=2` (also in the container), rule added to the global CLAUDE.md.
- Full Windows build `tmp/v3w`: 40/40, 0 errors. T-V20 9/9 (after fixing two script bugs: allowlist newline, wineserver path),
  T-V13 40/40, T-V21 PASS; Linux Minimoog rebuild with the patched JUCE OK. G10 closed. Spec 0.7 (S-V7 detail).

## 4. Crosscheck after P3.6
- Appended to Crosscheck-2026-12-15.md. Fixed: S-V2 wording, Plan P0.4 tools, Findings P3.6 section, P4.5 includes Windows.
  Gaps G12 (Windows editor/sound), G13 (Windows %TEMP% path), G14 (unused per-synth toolchain files, decision).
- User: remove the per-synth toolchain files (G14). Removed all 40; README, Plan, Findings, Handover updated.

## 5. Folder renamed
- User: rename `project-bristol` to `project-brisbane`. `git mv`, references updated in 13 files (scripts, .gitignore, READMEs,
  .clang-format comments, Containerfile comment, Plan, Tests, Handover); dated logs and crosschecks keep the old name (history).
- Checked: logs/*.log still tracked, mkdiff.sh OK, compat container build of Minimoog OK (GLIBC_2.38), T-V20 9/9. Claude memory updated.

## 6. P4.1 audit tests (new session from Handover.md)
- Start check: branch pushed, no releases, no CI artifacts.
- `-DBJ_BUILD_TESTS=ON` on `tmp/v3p3`, 42 test apps. Juno Tests3/4 failed (no `common/` include): fixed in top-level CMakeLists.
- New `tools/run-audit-tests.sh` (T-V12). First run 38/42; also found the tests leave panel dumps in the source tree (32 files,
  removed) and `/tmp`: runner now runs in `<outdir>/<synth>`, Minimoog/ProOne PPM via `$TMPDIR`.
- The 4 failures (BassMaker, Bme700, VoxContinental300, YamahaCS80: bitmap symbols missing) are the G11 empty editors: case-only
  twin bitmaps lost in the port's copy. Restored from Bristol 0.60.11, lowercase twin stored as `<name>_lc.xpm`. 42/42 PASS.
- New `tools/check-vst3-bitmaps.py` (T-V22, Spec S-V13), emulation checked against all 40 generated BinaryData.h.
- `gui-smoke-vst3.sh`: T-V15b bitmap count + `screen.png` (colour count too weak as signal). On the old v3c exactly the 4 fail = the
  full list the user asked for. Fixed CS80 screenshot shows the panel. Spec 0.8.
- Mistake: `git stash` during a background build briefly reverted its inputs; rebuilt afterwards. Avoid stash while building.
- `tmp/v3c` rebuild for the user started.
- User: shutdown for the day. v3c rebuild interrupted at ~37%; Handover.md updated (rerun v3c, then v3w, then P4.2).

## 7. Rebuilds after P4.1 (new session from Handover.md)
- `tmp/v3c` rebuild resumed (ninja continued from ~37%): 40/40, 0 errors, 437 warnings. Podman "acquiring lock" refresh noise after reboot, harmless.
- v3c: ABI 40/40 (max GLIBC_2.39, GLIBCXX_3.4.32); GUI smoke 39 PASS + Mixer SKIP, the 4 G11 editors full bitmap count. Ready for the user.
- `tmp/v3w` rebuild: 40/40, 0 errors, 53 warnings. T-V20 9/9, Wine load 40/40, strip 457 -> 333 MiB.
- Test output (t-v20 1.6G, gs-v3c) deleted.

## 8. Crosscheck after P4.1 (user: "do the crosscheck first", before P4.2)
- Code matches S-V11/S-V13; checks re-run: T-V22 40/40 (4 WARN), modnotice 0/444, IDs 40/40 v3c+v3w, exports 40/40.
- Fixed docs: Spec 0.9 (S-V13 order + Windows/macOS limit G15), Tests T-V18/T-V15b/T-V20/T-V6, Plan P4.1.
- New gaps: G16 (extraction failure not retried, P4.5), G17 (Juno ad hoc test files not built). Handover.md updated.

## 9. P4.2 VST3 validator (new session from Handover.md)
- Start check: no releases, no CI runs.
- (Claude replied in German by mistake once; user asked for English.)
- VST 3 SDK v3.8.1_build_84 cloned to `tmp/vst3sdk` (now MIT); only base, pluginterfaces, public.sdk, cmake submodules. Validator built
  with hosting examples OFF (editorhost needs gtkmm).
- New `tools/check-vst3-validator.sh` (T-V7). First run on `tmp/v3p3`: 0/40, each 46/47, only "Program 000: has no name".
  Port's `getProgramName()` returned `{}` in all 40 `PluginProcessor.h`: now "Default"; modnotice added 40 notices.
- User: also run the validator on the Windows build. `validator.exe` cross-built with llvm-mingw: SDK detects the platform before
  `project()`, so a wrapper project (`tmp/vst3sdk-wrap`) is needed; `-municode` for `wmain`. Script detects a Windows build and uses Wine.
  Old v3w under Wine: same single failure (Wine results match Linux).
- Rebuilt v3p3 (1075 warnings, 0 errors) and v3w (595 warnings, 0 errors; more than P4.1's 53 because 278 TUs recompiled, all
  warnings pre-existing in voice headers). Result: v3p3 40/40, v3w 40/40 (Wine, 77 s).
- Extensive mode (`-e`, 537 tests) on v3p3: 39/40; EmsSynthiAks timed out at 600 s (2400 parameters, still progressing). Rerun with 3600 s.
- Mistake: a build started with `&` inside a foreground command died with the shell; restarted as a background task.
- `tmp/v3c` rebuilt (366 warnings, 0 errors): validator 40/40, ABI 40/40, IDs 40/40. Ready for the user.
- User: "commit when done". AKS extensive rerun (3600 s) timed out again. Process at 100% CPU (first misread: `time` did not count it).
  `ptrace_scope=1` blocks attach, so ran the validator under gdb and interrupted it: main thread in `AksProcessor::renderSegment`.
  Cause: `aks_voice.cpp` phase wrap `while (wtp >= 1024) wtp -= 1024` never ends once matrix feedback drives wtp to inf or > 2^24
  (validator sets all 2400 pins). Bounded wrap (floor, non-finite → 0). AKS -e 537/537 on v3p3/v3c/v3w, audit 130/130.
  Same pattern in other synths (crosscheck: 8 synths, 10 files), they pass -e: gap G18 (P4.4 or Phase 7). Default validator after AKS rebuild: v3p3/v3c/v3w 40/40.

## 10. Crosscheck after P4.2 (user: "do the crosscheck")
- Docs ↔ code match (S-V8, T-V7, script, 40 program names, AKS wrap, modnotice 0/485); no writes to `~/.cache/brisbane` or `/tmp`.
- Found: AKS-only rebuild left `BRISBANE_SYNTHS=EmsSynthiAks` in all three build caches (install would take AKS only): reconfigured
  without synth args; gotcha in Handover. G18 count corrected (8 synths, 10 files), entry moved to a new crosscheck section.
- Reconfigured builds (synth list empty = all): validator v3p3/v3c/v3w 40/40, v3c ABI 40/40.
