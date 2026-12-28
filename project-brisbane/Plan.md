# Bristol modernisation — Plan

Status legend: [ ] todo, [~] in progress, [x] done. Spec refs in brackets.

## Phase 0 — Setup
- [x] P0.1 Working copy `bristol-0.60.11-modern/`, build artefacts removed [C3, C4]
- [x] P0.2 Spec.md, Plan.md, Tests.md in `project-brisbane/`
- [x] P0.3 Baseline: build log + warning count of unmodified copy with permissive flags [S-B7]
- [x] P0.4 Helpers: `tools/mkdiff.sh`, `tools/build-modern.sh` (out-of-tree), `tools/protofix.py`, later `krfix.py`, `cc-aux.sh`, `smoke-all.sh` [S-R8], `connect-wait.sh` [S-R9], `build-vst3.sh`, `check-vst3-ids.sh` [S-N3] [C6]; Phase 3 tools listed in Handover.md (incl. P3.6 `build-vst3-win.sh`, `check-vst3-win.sh`)
  - Baseline (permissive gnu17 + JACK): 261 warnings, `logs/baseline-p0-permissive-jack.make.log`
  - Default gcc 15 start: 4286 errors

## Phase 1 — Original builds on gcc 15 / C23
- [x] P1.1 Prototypes for empty-parameter declarations (bristolmalloc*, bristolfree, bristolbzero, bristolOPinit, cleanup, bristolAlgo, bristolMidiSend*) [S-B3, S-B4]
- [x] P1.2 Typed K&R parameters (audioGUI*, audioEngine*, bRoutines, bristolcdefs, midiRoutines, socketToolKit, inetClient) [S-B3]
- [x] P1.3 Missing declarations (doPitchWheel, others found) [S-B3]
- [x] P1.4 Remaining type errors in brighton*/bristol* files [S-B1]
- [x] P1.5 Single definition of globals, build with default `-fno-common` [S-B5]
- [x] P1.6 `autoreconf -fi`, configure.ac refresh [S-B8]
- [x] P1.7 Verify gnu17, JACK/no-JACK builds, warning count [S-B6, S-B7, S-B9]

### P1 progress log
- protofix.py from gcc `-aux-info`: 305 declarations in 84 files given real prototypes; 55 never-defined legacy decls left as is.
- `include/bristol/bristolfwd.h`: forward typedefs so header prototypes do not depend on include order.
- Typed callbacks: bristolOPDestroy/Reset, bristolVoiceAlgo/Destroy (bristol.h); palette initialise;
  brightonAppRoutine, brightonPanelRoutine, brightonEventHandler, brightonDeviceConfigure (brighton headers).
- `bristolmalloc/0` K&R → typed; `bristolbzero(void *, int)`.
- Real bug fixed: `struct brightonDevice` (non-existent tag) → `struct BrightonDevice`.
- Panel template `configure` slot is never called (libbrighton installs configurePanel); typed as app routine, panel files untouched.
- Errors: 4286 → 113 → 53 → 0. Default gcc 15 build: rc=0, 233 warnings (baseline 261), no type-safety warnings.
- krfix.py: 73 K&R definitions converted. Typed MIDI callbacks (bristolMidiCallback/Forwarder, midiHandlerRoutine),
  signal handlers take int (wrappers where also called directly), pthread entry adapters.
- Real bugs fixed (behaviour change, runtime-test these):
  - bristol.c: JACK dual MIDI open passed the audiomain struct by value instead of &audiomain.
  - interface.c: bristolMidiJackOpen got devnum as callback param (now param, like all other backends).
  - soundManager.c initSoundAlgo: freeSoundAlgo got one element instead of the array; now frees only that slot.
  - Makefile.am/.in: out-of-tree `make install` put bitmaps under share/bristol/home/...; now relative tar.
- Common symbols (-fno-common): note_diff, samplecount, pidsr, wave1/2, event → static per file;
  granulardco samplerate → extern (it relied on the engine rate from midihandlers.c); blo → extern + one definition in blo.c.

### P1.6/P1.7 notes
- configure.ac modernised: AC_INIT with version, AC_CONFIG_HEADERS, LT_INIT, plain AM_INIT_AUTOMAKE; `==` bashisms → `=` (dash);
  `$TRY_PA=no` typo fixed; `--enable-pulseaudio` now errors clearly (libbristolpulse/ not shipped). Generated files committed so `./configure` works without autotools.
- Builds: default 225 warnings; `-std=gnu17` OK; `--disable-jack` OK; `--enable-jack-session` OK (7 deprecation warnings, opt-in).

## Phase 2 — Realtime and audio runtime
- [x] P2.1 Remove `alsa/iatomic.h` [S-R1] (done early: blocked compile)
- [x] P2.2 JACK Session opt-in: `--enable-jack-session` (default off) [S-R2]
- [x] P2.3 Portable sched_priority + rtkit fallback + clear log [S-R3, S-R4]
  - new `libbristol/bristolrt.c` `bristolRealtimeSelf(prio, name)`: SCHED_FIFO → rtkit (D-Bus, SCHED_RR, capped at MaxRealtimePriority, RLIMIT_RTTIME set) → one log line with hint
  - `spawnThread` starts threads via a trampoline that calls it from inside the thread (rtkit needs the kernel tid); jack-midi block uses it too
  - `--without-rtkit` / `--with-rtkit` (default auto, needs dbus-1 dev files)
  - rtkit success path untested here: SSH session is remote, polkit says "Not authorized" (correct). Test from a local desktop session.
- [x] P2.4 startBristol LD_LIBRARY_PATH, JACK detection, exit code [S-R5, S-R6]
  - keeps caller's LD_LIBRARY_PATH (binaries have RUNPATH); JACK check greps the binary (follows libtool .libs/); `exit 1` (dash: `exit -1` = "Illegal number"); port probe exact-match, ss or netstat
- [x] P2.5 ALSA default device [S-R7]
  - `bAAD` plughw:0,0 → `default` (bristol.h); help text + README "equivalent to" examples updated; explicit examples kept
  - engine opens PCM only after GUI connects, so test needs engine+GUI; smoke-all.sh got `ENGARGS`
  - this VM: `default` = dmix/dsnoop (pipewire-alsa not installed); `-audiodev pulse` → pipewire-pulse works; with pipewire-alsa, `default` routes via PipeWire
- [x] P2.6 brighton waits for engine socket [S-R9]
  - `connectengine` (brightonRoutines.c): retry every 250 ms up to `BRIGHTON_CONNECT_TIMEOUT` s (default 10), one wait line + one give-up line
  - inetClient: no perror on ECONNREFUSED (expected while waiting); midiTCPDevMan: "connfailed" DEBUG only, unix-socket path closes fd on failure
  - help/README document the env var; test `tools/connect-wait.sh`
  - fixed smoke-all.sh P2.5 regression: unset ENGARGS under `set -u` killed the engine start
- [x] P2.7 Headless test runner over all emulations [S-R8]
  - full rerun on final Phase 2 build (02d80dc): 38/43, summary identical to Phase 1 (`tmp/p2.7/`); 5 FAIL = Phase 7

## Credits and notices (crosscheck G1/G2, 2026-12-15)
- [x] PN.1 Modification notice in every changed original .c/.h: `tools/modnotice.py` (idempotent; `--check` before each release, re-run after each phase) [S-N4]
  - crosscheck P3.1: extended to `vst3-modern/synths` (base 55c1c47, also .cpp and CMakeLists.txt): 80 notices
- [x] PN.2 Top-level README.md, CREDITS, COPYING (GPLv3); ChangeLog entry in the modern tree [S-N4]

## Phase 2b — Code style normalisation, clang check build (confirmed 2026-12-15) [S-C1..S-C4]
No functional change. Bristol C code only (not the VST3/JUCE tree, not generated autotools files).
- [x] P2b.1 `bristol-0.60.11-modern/.clang-format`, following the majority custom (user decision): Allman braces, `else` on its own line,
  return type on its own line for definitions, tabs (width 4: only 2431 lines >80 cols vs 12407 at width 8), 120 columns.
  Least-churn trial on 28 sample files decided: continuation indent 4, `case` indented, space after cast (3748 vs 22),
  `T *p`, no space before call parens (19671 vs 3009), comment reflow and include sorting off, consecutive macros aligned.
  - `Language: C`: C++ mode mangled the identifiers `operator`, `new` and `template` (2271 `operator=` sites) and skipped some regions. First attempt reset before push.
  - `.clang-format-ignore`: click.h, granulardco.h, thesermon.h (hand-laid numeric tables).
  - Known trade-off: the 120-column limit re-joins short wrapped lines (most of the churn); the user chose 120.
- [x] P2b.2 clang 21 check build: 0 errors. Fixed: NULL for `(int) 0` pointers (8 panels), self-assign, int→void* cast, array-param mismatch,
  `#pragma` notes → comments, `brighton -mbi` uninitialised/argv overread. Unclear-intent suspects → Findings.md (Phase 7).
- [x] P2b.3 Reformat in one commit per directory (12); `.git-blame-ignore-revs` lists them
- [x] P2b.4 Proof of no change: all 222 `-g0` objects byte-identical (T-C2); smoke on final build 38/43, identical to P2.7 (T-C3)
- [x] P2b.5 `mkdiff.sh -f`: formats copies of both trees in `tmp/mkdiff-fmt` before diffing (165 vs 355 files)
- [x] P2b.6 `modnotice.py` re-run: notices added to 190 files the reformat touched (316 modified originals in total)
- [x] P2b.7 Braces on every if/else/for/while/do body, even one-line ones (user preference 2026-12-15, to avoid later errors) [S-C5]
  - clang-format `InsertBraces: true`: only `{`/`}` lines added, 14305 lines in 198 files, 11 commits, added to `.git-blame-ignore-revs`
  - ambiguity guard, all passed with 0 objects differing: default (222 objects), `--enable-jack-session` (222), `--disable-jack` (222),
    `-DBRISTOL_DBG -DDEBUG -DIOCTL_DBG` (219; 3 files fail in debug mode both before and after, debug-only bugs → Findings)
  - no files excluded; smoke not re-run (binaries identical)

## Phase 3 — Linux VST3 build infrastructure
- [x] P3.1 VST3 work tree + top-level CMake, JUCE 7.0.12 pinned [S-V1, S-V2]
  - decisions 2026-12-15: tree `vst3-modern/`; JUCE by FetchContent pinned to commit 4f43011b (tag 7.0.12), local copy `tmp/juce-7.0.12`;
    porter's C++ style kept for now (decide in Phase 4)
  - `vst3-modern/synths/<Folder>/` = verbatim copy of each `<Name>/source/` (import commit), Folder = target minus `Bristol`; logs left out
  - top-level `CMakeLists.txt` adds all synths, `BRISBANE_SYNTHS` subset; per-synth CMakeLists: unique helper target names, no `../JUCE`
  - bug found: `BJ_PRODUCT_NAME`/`BJ_PLUGIN_CODE` were CACHE vars, so in one build all 40 got the first synth's name and code → plain vars
  - `shim/sys/wait.h` (empty, for MinGW) hid the system header on Linux → `#include_next` outside `_WIN32`
  - temporary gnu17 for C (pristine brighton copies), removed in P3.2
  - tools: `build-vst3.sh` (build + summary), `check-vst3-ids.sh` (T-V13)
  - full build: 40/40 bundles, 0 errors, 864 warnings (JUCE recommended flags: float-equal, sign-conversion, overloaded-virtual), 35 min at -j4, 4.6 GB
  - T-V1, T-V13, T-V14 PASS. Noted for P3.3: each .so exports 544 dynamic symbols
- [x] P3.2 Shared brighton static library [S-V3]
  - survey of the 40 copies: 32/33 libbrighton files pristine; `brightonDevice.c` has the same index -1 guard in HammondB3,
    KorgPoly800, Granular; panels: only `brightonBassMaker.c` changed; CrumarBitOne replaces `brightonC.c`; shim variants differ
    only in `BRISTOL_VOICECOUNT` (details in Findings)
  - porter's two fixes moved into `bristol-0.60.11-modern` (brightonDevice.c guard, BassMaker devlocn index): native Bristol gets them too
  - `vst3-modern/brighton/`: `brisbane_brighton` (libbrighton minus brightonC.c, libbvg), `brisbane_brighton_alloc` (brightonC.c),
    `brisbane_brighton_cflags`, `brisbane_add_brighton()` for panel + platform layer per synth; one shared `shim/`
  - link as `$<LINK_GROUP:RESCAN,...>` (libbrighton calls the per-synth backend); CMake minimum 3.24
  - 40 `brighton/` + `shim/` copies removed (2685 files); SID uses the modernised `libbristolic/sid.c`
    (`bristolmalloc(int)` in sid_voice.cpp); Mixer keeps its `functionOp` rename on the new panel path
  - gnu17 removed: C at gcc 15's default (gnu23). Crosscheck gap G9 done (per-synth `project()`, C++ standard, build type removed)
  - result: 40/40 bundles, 0 errors; IDs 40/40; no undefined symbols; GUI smoke 39 PASS + Mixer SKIP, same as P3.1;
    native Bristol 0 errors / 156 warnings, smoke bassmaker/poly800/b3/mini PASS (granular fails as before)
  - new tool `gui-smoke-vst3.sh` (mini-daw on Xvfb + xfwm4); `modnotice.py` skips deleted files
- [x] P3.3 Hidden visibility / version script [S-V4]
  - JUCE already builds its targets hidden; the ~533 exports came from the static helpers and libstdc++ instantiations
  - linker version script `vst3-modern/cmake/vst3-linux-exports.map` on every `<Target>_VST3` (ELF only): exports
    GetPluginFactory, ModuleEntry, ModuleExit; plus `C_VISIBILITY_PRESET hidden` on the Brighton libs and SID's sidchip
  - proof of the clash it removes: RTLD_GLOBAL load of Minimoog then SID bound 462 SID symbols to Minimoog (P3.2 build); now 0
  - result: 40/40, 0 errors, 868 warnings (clean build); exports 40/40; IDs 40/40; GUI smoke 39 + Mixer SKIP;
    5 groups of 2-3 different plugins and 2 same-plugin pairs in one mini-daw PASS; co-load ring of 40 pairs: 0 clashes
  - tools: `check-vst3-exports.sh` (T-V3), `check-vst3-coload.sh` (T-V17), `gui-smoke-vst3.sh` A+B mode
- [x] P3.4 Platform temp/log paths [S-V5]
  - found: on Linux JUCE's tempDirectory is $TMPDIR or /tmp, so all 40 wrote `/tmp/bristol-<name>-brighton` (fixed names in a shared
    directory) and OB-Xa `/tmp/bristol-oberheim-ob-xa-memory`; the GUI smoke runs had left 40 such dirs in /tmp (removed)
  - `vst3-modern/common/BjPaths.h` `bjCacheRoot()`: Linux `$XDG_CACHE_HOME/brisbane` or `~/.cache/brisbane`, macOS
    `~/Library/Caches/brisbane`, Windows %TEMP% as delivered; used by the bitmap extraction (40 PluginEditor.cpp) and DiagLog (40 BjLog.h);
    the editor's error text names the real directory instead of "%TEMP%"; OB-Xa's C memory root follows the same rule
  - left: native audit tests write `/tmp/*.ppm` and Granular's test uses tempDirectory (test-only, Phase 4 / T-V12)
  - result: 40/40, 0 errors; exports and IDs 40/40; GUI smoke 39 + Mixer SKIP with the T-V4 checks (bitmaps in `$HOME/.cache/brisbane`,
    nothing new in /tmp); `XDG=1` run (Minimoog, OB-Xa, Minimoog+SID) uses `$XDG_CACHE_HOME/brisbane`; DiagLog build logs there too
- [x] P3.5 Linux bundle layout + install target [S-V6]
  - JUCE already writes the layout; added `install(TARGETS <Target>_VST3 ...)` per synth into `<dir>/<name>.vst3/Contents/<arch>/`,
    component `vst3`; `BRISBANE_VST3_INSTALL_DIR` (default `~/.vst3` on Linux/BSD, `vst3` under the prefix on Windows)
  - JUCE fetched `EXCLUDE_FROM_ALL` (CMake minimum 3.28): without it `cmake --install` also put JUCE's headers, cmake files and
    juceaide in `/usr/local`
  - result: build 40/40, 0 errors; T-V5 6/6; exports and IDs 40/40; GUI smoke 39 + Mixer SKIP; smoke from the stripped install PASS
  - tools: `check-vst3-install.sh` (T-V5), `gui-smoke-vst3.sh` `VST3DIR=`
- [x] P3.5b Linux builds for older systems [S-V12]
  - found by the user: the 26.04 build fails on Ubuntu 24.04, `GLIBC_2.43` not found (`atan2f`, `sqrtf` got new versions in glibc 2.43)
  - `build-vst3-compat.sh`: builds in a rootless podman Ubuntu 24.04 container (`tools/containers/build-u2404.Containerfile`)
  - checks: `check-vst3-abi.sh` (T-V18), `check-vst3-distros.sh` + `vst3load.c` (T-V19)
  - result `tmp/v3c`: 40/40, 0 errors, 904 warnings (gcc 13); ABI 40/40; loads 40/40 on all 4 systems; exports, IDs 40/40;
    GUI smoke 39 + Mixer SKIP; T-V5 6/6
  - the container gets the host `HOME`: the default install dir is fixed at configure time (an install-time `$ENV{HOME}`
    is taken as relative by CMake and prefixed)
- [x] P3.6 Keep Windows cross build working [S-V7] (2026-12-16)
  - llvm-mingw 20261202 in `tmp/toolchains/`; `cmake/toolchain-llvm-mingw.cmake`, `tools/build-vst3-win.sh`; `cmake/PatchJuce.cmake` (clang 23)
  - `tools/check-vst3-win.sh` (T-V20) 9/9, T-V13 40/40, T-V21; G10 closed (install rule and EXCLUDE_FROM_ALL checked)
  - open: user tries `tmp/v3w` on Windows (editor, sound; FL Studio) → P4.5
  - the 40 per-synth `toolchain-mingw64.cmake` (porter's, hard-coded path) removed (G14, user decision 2026-12-16)
  - build scripts default to 2 jobs (`JOBS`), host rule
  - crosscheck 2026-12-16: gaps G12 (Windows editor/sound → P4.5), G13 (Windows `%TEMP%` path, with G12), G14 (closed: files removed)

## Phase 4 — Linux VST3 validation
- [x] P4.1 Build all 40, audit tests [S-V11, S-V13] (2026-12-16)
  - `-DBJ_BUILD_TESTS=ON` on `tmp/v3p3`: 42 test apps (Juno 3), ~80 min at -j2. Juno Tests3/Tests4 lacked the `common/` include (fixed)
  - `tools/run-audit-tests.sh` (T-V12): first run 38/42; the 4 failures were all "bitmap symbols missing" and are the G11 empty editors
  - cause: Bristol has case-only twin bitmaps (`touchnlG`/`touchnlg`, `voxM2`/`voxm2`); the port's copy (case-insensitive FS) kept one
    per pair, some holding the twin's image. Restored from 0.60.11; lowercase twin stored as `<name>_lc.xpm`, extracted to its Bristol path
  - tests wrote panel dumps into the source tree and `/tmp`: runner runs each in `<outdir>/<synth>`; Minimoog/ProOne PPM via `$TMPDIR`
  - result: T-V12 42/42; T-V22 (`tools/check-vst3-bitmaps.py`) 40/40 + 4 WARN; T-V15b (`gui-smoke-vst3.sh` bitmap count) old v3c: exactly
    the 4 FAIL, 35 PASS + Mixer SKIP; fixed build PASS. `tmp/v3c` and `tmp/v3w` rebuilt with the fix (v3c ABI 40/40, GUI smoke 39 + SKIP; v3w T-V20 9/9)
  - crosscheck 2026-12-16 (after P4.1): Spec 0.9; gaps G15 (in S-V13 now), G16 (extraction failure not retried), G17 (Juno extras; closed 2026-12-19)
  - left: Juno `voice_render_test.cpp`, `native_harness.c` not in CMake (porter's ad hoc; harness writes fixed `/tmp` PPMs)
- [x] P4.2 VST3 validator [S-V8]
  - VST 3 SDK v3.8.1_build_84 (MIT) in `tmp/vst3sdk`, validator built for Linux (`tmp/vst3sdk-build`) and Windows (llvm-mingw, wrapper
    project `tmp/vst3sdk-wrap` so the SDK detects WIN32; `-municode`); `tools/check-vst3-validator.sh` (T-V7), Wine mode for Windows builds
  - only failure, all 40: empty program name → `getProgramName()` returns "Default" (40 `PluginProcessor.h`, modnotice)
  - result: v3p3 40/40, v3w 40/40 (Wine), v3c 40/40 (rebuilt; ABI 40/40, IDs 40/40); extensive v3p3 39/40 + AKS hang (matrix feedback → phase
    wrap loop never ends) fixed with a bounded wrap in `aks_voice.cpp`: AKS 537/537 on v3p3/v3c/v3w; audit 130/130
  - G18 (new): same unbounded `while (x >= N) x -= N` wrap in 8 other synths, 10 files (Solina, Roadrunner, Granular, Mixer, Trilogy voice,
    `bit1osc_engine.h` in BitOne/Stratus/Trilogy/Jupiter8, Stratus `trilogyosc_engine.h`); validator -e passes them (no feedback path), harden in P4.4 or Phase 7
    → user 2026-12-17: Phase 7
  - crosscheck 2026-12-16 (after P4.2): docs match code; fixed `BRISBANE_SYNTHS` left at EmsSynthiAks in v3p3/v3c/v3w (install
    would take AKS only), G18 count. Next: P4.3; optional `-e` on all 40 for v3c/v3w; G18 in P4.4 or Phase 7
- [x] P4.3 mini-daw script tests: load, render, two plugins, reopen, state [S-V4, S-V9, S-V10]
  - `tools/minidaw-vst3.sh` + `tools/audiocheck.py` (MIDI take writer, WAV stats, envelope/spectrum compare, state tweak); 3 mini-daw runs
    per synth (~6 s each synth), `A+B` groups for T-V9
  - result: T-V8/T-V10/T-V11 39/39 + Mixer SKIP on v3p3 and v3c; T-V9 19/19 groups (all 39 instruments)
  - G19 (new, done in P4.4: T-V25): host automation untested (mini-daw has no parameter command; user agreed 2026-12-17: `param <track> <id> <value>` in mini-daw's Plan.md as P38
    (todo, mini-daw commit d985113, 2026-12-17); then extend `minidaw-vst3.sh`);
    BitOne sound state is `engineBlob`, APVTS parameters only mirror it on load
  - G20 (new, small): Hammond B3 renders not reproducible (2.7 dB run to run): unseeded random source. Closed 2026-12-19:
    fixed-seed local generator in B3 and Hammond Organ voices, renders bit-identical (T-V8 r1~r2 0.00), audit 95/95, 55/55
  - crosscheck 2026-12-17 (after P4.3): docs match code; no writes outside the outdir; Spec 0.11 (S-V9: offline render in tests,
    real-time playback by hand, P4.5). Next: P4.4 ASan; G19 when mini-daw P38 exists; optional T-V9 on v3c
- [x] P4.4 ASan: Brighton teardown heap overflow [S-V10] (closed 2026-12-17)
  - native harness `vst3-modern/brighton/teardown_test.c` (`-DBRISBANE_TEARDOWN_TEST=ON`, `Bristol<synth>_teardown`), runner
    `tools/check-brighton-teardown.sh` (T-V23), ASan build `tmp/v3asan` (Debug, C sanitized, teardown targets only)
  - the porter's "heap overflow" is a heap-use-after-free: `brightonDestroyWindow` freed the display before the bitmaps that free
    colours through its palette; `brightonRemoveInterface` destroyed the last window twice. Native Bristol exits in `cleanout()`
    first. Fixed in libbrighton (display closed last, one destroy, `cleanout(0)`)
  - ASan also found 2 panel bugs on the create path (they run in the plugin too): BitOne `scratchpad0..4[ACTIVE_DEVS]` written at
    `DISPLAY_DEV+4/5` (now `DEVICE_COUNT`, as scratchpad5); HammondOrgan `hammondCallback` read panel 0's locations with the
    synth-wide index (now `resources[panel].devlocn[pindex]`)
  - result: T-V23 40/40 (1 cycle). Teardown leaks 0.7–4.3 MB (panel init allocations never freed): `bjDestroy` still keeps the window
  - user 2026-12-17: both, ASan first, then G19, then (B)
  - (A) done: full ASan build `tmp/v3asan` (RelWithDebInfo, 3 h 55 min at -j2), `tools/asan-minidaw.sh`; T-V24 all PASS, 0 ASan
    reports (single, GUI, 19 groups). Gotcha: an empty `_artefacts/Debug` from an earlier configure is picked by the scripts' `find`
  - G19 done: `minidaw-vst3.sh` run 4 = host automation (T-V25, Spec S-V14), `audiocheck.py paramscript`. Found a BitOne bug: host
    values set while no block runs were lost on save/reload (state took the "applied" snapshots from APVTS); the state now also saves
    `engineSnap`/`globalSnap`. v3p3 rebuilt: T-V25 39/39; `KNOB_NA` default empty (BitOne's state edit is heard now)
  - crosscheck 2026-12-17 (after part A + G19): docs match code; native smoke 38/43 unchanged; README P4.4 section added;
    gaps G21 (`bjDestroy` comments outdated), G22 (v3c/v3w lack the P4.4 fixes)
  - (B) done 2026-12-17: `bjDestroy` refcounted (editors of one synth share the window), last close = `brightonRemoveInterface`
    + shim `bjFreeSynth`; G21 comments fixed. For a second window per process: libbvg window, colour cache/`haveblue`, double-click
    timers, bitmaps (loop stopped at a shared one), devices, palette (libbrighton); `brighton/bj_template.c` (app template + pot
    wobble); 27 panels reset statics in init. T-V23 4 cycles 40/40, 0 leaks; T-V24 rerun PASS; T-V26 (same synth twice) PASS
  - crosscheck 2026-12-17 (after part B): docs match code; new gaps G23 (OBXa format warnings; closed 2026-12-19), G24 (Windows:
    `brightonhome` caches getenv("BRIGHTON"), bjCreate sets it each open: set once or setter in libbrighton)
  - G24 done 2026-12-17 (user: setter): `brightonSetHome()` in libbrighton, 40 backends call it instead of setenv/_putenv_s.
    G18 → Phase 7 (user). T-V23 (ASan, `tmp/g24td` teardown-only) 4 cycles 40/40, 0 leaks; v3p3 minidaw + GUI 39/39 + SKIP
  - G22 done 2026-12-17: v3c rebuilt: T-V13 40/40, T-V18 40/40 (max GLIBC_2.39), T-V19 40/40 ×4 distros, T-V5 6/6;
    v3w rebuilt: T-V20 9/9, Wine load 40/40. P4.4 closed.
  - crosscheck 2026-12-18 (after G24 + G22): docs match code; stale $BRIGHTON comments (77 port files), Tests results, README
    fixed; new gap G25 (G24 untested on real Windows: P4.5/FL Studio). Next: P4.5
  - old next (done): rebuild v3c/v3w (G22) + their checks (T-V5, T-V13, T-V18,
    T-V19, T-V20), `tmp/v3asan` deleted (user OK); then close P4.4 and go to P4.5
- [ ] P4.5 Editor and sound on the S-V12 systems and on Windows, not only loading (G11, G12): user on Ubuntu 24.04 with the `tmp/v3c` build, on Windows (FL Studio) with `tmp/v3w`;
  later maybe mini-daw built in the container and run in the distro containers on Xvfb [S-V12, S-V9]
  - first result (user, 2026-12-16, v3c on Ubuntu 24.04): loads; some editors stay empty (YamahaCS80 at least);
    MoogMinimoog notes hang when played with the mouse. Host mini-daw. Collect the full list, then fix in P4.5 (Findings "First use")
  - empty editors: full list = BassMaker, Bme700, VoxContinental300, YamahaCS80; fixed in P4.1 (user to confirm on 24.04 with new v3c)
  - Minimoog hanging notes (mouse): fixed 2026-12-18 (Findings; S-V15, T-V27), MoogMinimoog editor; user to confirm in a host
  - user 2026-12-19 (5cb7f51 tarball, Ubuntu 24.04): mouse keyboard OK, standalone OK, VST3 OK
  - [x] G29 (done 2026-12-26, see G29 section): enlarged editor only upscales Brighton's image, hard to read on large screens; render at target size
  - build ID in every plugin (S-V16, T-V28; user asked 2026-12-18); no-op build no longer relinks all modules
  - [x] G15 Windows/macOS: case-only twin bitmaps overwrote each other on extraction (wrong button image on CS80/Bme700/
    BassMaker touch buttons, Vox300 panel). Fixed 2026-12-18: lowercase twin extracted as `<name>_lc.xpm` (4 manifests),
    `xpmread()` maps an all-lowercase name to it (`BRISBANE_LC_TWINS`); T-V22 twin paths now FAIL (40/40 PASS); T-V35
    `check-lc-twins.sh` 4/4. v3c + v3w rebuilt 2026-12-18 (10b1176), new tarball + zip; v3p3 later; real Windows look: user
  - [x] G16: `extractBitmaps()` cached its count per process; a failed extraction (disk full, permissions) was not retried until
    the host restarted. Fixed 2026-12-18: only a complete count is cached (40 editors); T-V34 `tools/check-bitmap-retry.sh`
    PASS on MoogMinimoog + ArpAxxe (`tmp/mm`), negative control (old code) FAIL. Full 40 build: next v3p3/v3c/v3w rebuild

- [ ] P4.6 Standalone apps: every synth also as a program that plays at once, sound and MIDI without setup, like LMW-Synth
  (user, 2026-12-18) [S-V17, S-V18]
  - [x] P4.6.1 `Standalone` in `FORMATS` of the 40 synths (scripted, `BRISBANE_FORMATS`, option `BRISBANE_STANDALONE` ON); app name = product name
  - [x] P4.6.2 shared custom standalone app `vst3-modern/common/BjStandaloneApp.cpp` (`JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP`):
    sound server's output (ALSA "PipeWire" > "PulseAudio Sound Server" > "Default ALSA Output"), all MIDI inputs opened, hot-plug (JUCE `autoOpenMidiDevices`), no input/no mute banner, settings
    dialog in the Options menu (choice remembered per synth), clear message when no audio device opens
  - [x] P4.6.3 window frame, menu, settings dialog black on white, WCAG AA; contrast presets AA, AAA, Max, custom ratio, from a
    config file and the menu (global GUI rule). The Brighton panel keeps its look
  - [x] P4.6.4 install (rules + `tools/pack-linux.sh` tarball with `install.sh`; Minimoog tested; all-40 build open): apps to `~/.local/bin` (Linux; fixed at configure time like the VST3 dir), a `.desktop` file per synth in
    `~/.local/share/applications`; staged/strip installs as T-V5; Ubuntu 24.04 tarball gets the apps (v3c)
  - [x] P4.6.5 Windows cross build: `.exe` per synth; Wine: starts and exits
    - 2026-12-18: first build failed (JUCE `std::alignment_of_v` without `<type_traits>` on llvm-mingw libc++), fixed with a
      forced include on MinGW app targets; `check-standalone-win.sh` (T-V32): 40/40 + install PASS; T-V20 9/9 (stage check
      now allows `<prefix>/bin/*.exe`). Real Windows / FL Studio test: user (G12/G13/G25)
    - `tools/pack-win.sh` → `tmp/brisbane-win64.zip` (40 + 40, install.cmd; T-V33 Wine PASS); handed to the user
  - [x] P4.6.6 tests T-V29..T-V31: v3p3 39/40 + Mixer SKIP, contrast 40/40, T-V5 7/7, GUI smoke 39 + SKIP (2026-12-18);
    v3c with apps built 2026-12-18 (ABI 40/40, apps GLIBC ≤ 2.38 + libasound), tarball 40 + 40; user to try on Ubuntu 24.04;
    open: Windows `.exe` (P4.6.5); G26 closed (test race, 2026-12-19); by hand (user): Ubuntu 24.04 app menu, USB keyboard, mouse
  - decided by default (user may change): QWERTY playing later; native Bristol (`startBristol`) unchanged, no menu entries
  - crosscheck 2026-12-18 (P4.5 part + P4.6): Spec 0.16 (S-V12, S-V15, S-V16, S-V17 reworded to match code); new gaps G27
    (S-V15 on the 38 non-key-panel editors untested; closed 2026-12-19: T-V27 37 PASS + 3 n/a), G28 (saved device / menu contrast change not automated; closed 2026-12-19: T-V36/T-V37, fallback fix). Next: P4.6.5

- [x] P4.7 Simple view: shared editor for all synths, LMW-like (user 2026-12-20) [S-V19]
  - [x] P4.7.1 `common/BjSimpleView.h`: generic view from `AudioProcessor::getParameters()` (faders, toggles, choices, value box,
    double-click default, hover text), sections by name prefix, wrap + scroll, BjContrast palette
  - [x] P4.7.2 `common/BjEditorHost.h`: header (name, Classic | Simple) around the synth's Brighton editor or the Simple view;
    view saved in `apvts.state` property `bjView`, default from `<config>/standalone.conf` `view =`
  - [x] P4.7.3 MoogMinimoog first (`tmp/mm`), then all 40 by script (createEditor returns BjEditorHost)
  - [x] P4.7.4 tests T-V39..T-V41 on v3p3: 40/40 (2026-12-20); regression T-V29, T-V36/37, T-V15, T-V12 PASS. v3c/v3w on request
  - [ ] later: per-synth layouts (section order and titles). (Compact view: S-V21; keyboard: on-screen keyboard;
    memories: presets box — all done)
  - [x] long names (user 2026-12-20): 2 lines (space, '-', '/', camelCase), 12/11/10 pt, short forms, ellipsis last;
    sections also split at '-' (Solina, Sonic Six, SID got sections); T-V42 40/40, 0 cut
  - [x] BassMaker steps split per step (sections > 40 split by the next word); placeholders hidden by name (Spare, Dummy,
    Unused, Withdrawn, Picture, Pad) — 2026-12-21
  - [x] layers and modules (user 2026-12-21): `common/BjModules.h` classifier (T-V44), layer boxes, LMW unit tints, light
    grey gap, contrast-bound tints (T-V31 pairs)
  - [x] on-screen keyboard(s), collapsible, Simple view only, 1 or 2 manuals as the original (T-V45); pedalboards later
  - [x] effects audit 2026-12-21: every Brighton effect control is a host param (none missing); synths whose engine has
    an effect without a panel control (BitOne, Bme700, DX7, Granular, Jupiter-8, SID) would need new Brisbane-only params
  - [x] presets dropdown (T-V46): `common/BjPresets.h`, `tools/add-presets.py` (34 synths with kDeviceSync),
    `tools/check-presets.sh`; on for 14 synths that pass. [x] shared `brighton/bj_memory.c` with Bristol's panel walk
    for the shims' loadMemory (Classic) and the preset list (2026-12-21; T-V46 14 PASS / 20 FAIL). Next: the 20 per
    synth (Findings "Memory loads on multi-panel synths": Roadrunner shift by 4, Obx oscPWPanel, ...), switch each box
    on when it passes; then BassMaker, CrumarBitOne, EmsSynthiAks, RolandJupiter8, SequentialProphet10 (exports
    bjMemoryDeviceOf already, except BassMaker/BitOne); preset names (none in Bristol).
    2026-12-22: all 34 on; Jupiter-8, Prophet-10 (upper manual + Poly), BassMaker, BitOne (lower + dual
    peer), EmsSynthiAks on: 39, all done
  - (was) presets dropdown in the Simple view (user 2026-12-21: "program switchers … as presets dropdown"): Bristol memory
    slots (1000 per synth in the shim, factory ones seeded at panel init; .mem files have no names → "Memory nnn");
    loading without the panel needs device → param mapping (inverse of each editor's kDeviceSync, 34 synths; Jupiter-8,
    BitOne, BassMaker, Mixer differ); test: Classic memory load vs Simple preset load give the same parameters
  - [x] Schematic view (user 2026-12-21: "a schematic view like LMW … how the synth/organ internally routes"): decided
    per-synth routing from `bristol<synth>.c` (shares P6.2), own drawing code (LMW is AGPL: idea only), third view
    button; batches: subtractive synths, organs, DX7 / matrix synths. After presets.
    2026-12-23 (user: live view, click opens the module; pilot Minimoog): Spec S-V20; `common/BjSchematic.h` (data,
    live state, check), `common/BjSchematicView.h` (drawing), EditorHost 7th arg + Schematic button, SimpleView
    showSection; Minimoog diagram in its PluginEditor.cpp (`brisbaneSchematic`). T-V47 (GUI) and T-V48 (model) PASS.
    Batch 1 (21 subtractive synths, layer buttons for Prophet-10/Jupiter-8/OB-Xa/CS-80/Bit One) committed, T-V47 40/40.
    Organs (10) and DX7/matrix (DX7, Synthi AKS, ARP 2600, MS-20): 36 diagrams. First T-V47 run 38/40: Stratus/Trilogy
    LFO-to-filter window (> 0 and < 1) not seen by the selftest → probe 0.5 added; ARP 2600 (1404 lines) PASS in time.
    Screenshots: output names inside narrow triangles ran into input names → drawn outside the slanted edge; box/keys
    titles cut ("LOWER KE") → squeezed/smaller. Then (2026-12-23) names below the wire in a triangle's lower half,
    titles broken only between words, box titles above the ports; T-V47 40/40. SID, Granular, BassMaker done (T-V47 SID 14/14, Granular 10/10,
    BassMaker 8/8 opened): 39 diagrams. Mixer: no diagram (user 2026-12-23, no Simple view).
  - [x] Window and view (done 2026-12-24, T-V49..T-V52 40/40; user 2026-12-22, "for later"; reading confirmed, standalone only; LMW S6.16 / 2026-11-24..26 as model;
    Spec S-V21 confirmed 2026-12-23, all recommended; tests T-V49..T-V52):
    - standalone opens filling the screen's work area (maximised, task bars stay visible), when Simple view
    - maximise button in the window manager's title bar: fill the screen, or back to the size before
    - Normal / Compact view in the header (like LMW), Compact the default
    - parameters with only values 0 and 1 shown as On/Off buttons, not faders
    - resize problems on XFCE (as LMW had: grey lines, freeze, keeps resizing after release): Linux standalone uses the
      window manager's own frame (setUsingNativeTitleBar), as LMW 2026-11-26
  - [x] BassMaker / Synthi: global controls come after many step / pin modules (order = parameter order)
    (done 2026-12-24: large OTHER families last in `BjModules.h`; T-V54)
  - [x] CrumarBitOne: parameters are numbers only ("Lower 000".."199"), shown in pieces of 20; names from the BitOne table
    (done 2026-12-24: `BitOneNames.h` from Bristol's README data-entry list, ids unchanged, "Reserved" hidden, schematic
    sections remapped; T-V53). Follow-ups: value boxes show 0..1 (could show the address range 0..63 etc.); stepped
    0/1 addresses stay faders (continuous in Bristol by design)
  - decided by default (user may change): Classic stays the default view; first step groups automatically
  - Mixer: Classic only (1533 parameters; user 2026-12-20: "reduce the mixer to 4 or 8 tracks or skip it for now", doubts a
    software mixer still helps) → decide in P7.5 (reduce, or drop)

## After the P4.7 crosscheck (2026-12-24)
- [x] G30: Simple-view faders take keyboard focus (Tab + arrows, S-V19); selftest checks focus + Up key (2026-12-24)
- [x] G31: v3w + v3c rebuilt at 875a344 (2026-12-25): T-V20, T-V32, ABI/IDs/exports, T-V33, tarball install PASS; packages
- [x] G32: Bit One values in Bristol ranges (text only, 0..1 storage kept); 0/1 addresses stay faders (2026-12-24, T-V55)
- [x] G33: Bit One preset-box load race fixed (2026-12-25): memory loads skip footage exclusivity, as Bristol; audit checks
- [x] G34: Jupiter8 audit 49/52 fixed (2026-12-25): bisect → fd05ade; 3 stale test checks updated; MIDI Release now
  releases both layers, as Bristol's engine (52/52)
- [x] full v3p3 rebuild + regressions after G33/G34 (2026-12-25, tmp/fmt3): all PASS, audit 44/44; Rhodes Simple once (G35)
- [ ] G35: watch RhodesBassPiano Simple-view switch delay (> 30 s once per full suite, two rounds; not reproduced alone)
- [x] G36: T-V7 validator before release (2026-12-25, 875a344): v3c 40/40 (47 tests), v3w Wine 40/40, v3p3 extensive 40/40 (537)
- [x] G37: release v0.1.0 (user 2026-12-25: version 0.1.0 / tag v0.1.0, CHANGELOG.md + the same as release notes, GitHub
  release with tarball + zip; user runs push and `gh release create`)
  - [x] CHANGELOG.md, README status; plugins already report 0.1.0 (CMake project VERSION); packages from 875a344 (no rebuild)
  - [x] user's tarball preview OK (2026-12-25); annotated tag v0.1.0 on 84fa542 (Claude, local)
  - [x] user pushed the tag and created the GitHub release (2026-12-25, "Latest", 2 assets, sizes = local packages)
  - [x] cleanup check 2026-12-25: 1 release, 0 workflows, 0 artifacts: nothing to remove
- [x] User: last preview of `tmp/brisbane-u2404.tar.gz` (875a344) before the release (done 2026-12-25)
- [ ] G38: release v0.2.0 (user 2026-12-27: "prepare release 0.2.0"; G29 + Hammond HiDPI + libbrighton fixes)
  - [x] checks: modnotice 0/1161, clang-format both trees 0 deviations; nit fixed (int→float in 40 editors)
  - [x] version 0.2.0 (vst3-modern/CMakeLists.txt), CHANGELOG.md 0.2.0, README status
  - [x] v3c + v3w rebuild at the release commit (version changes every module); validator v3c + v3w (T-V7);
    check-vst3-abi, check-vst3-win, check-standalone-win; packages (pack-linux.sh, pack-win.sh) + install tests
    (2026-12-27, e3e285d = modernise-202-ge3e285d: ABI/IDs/exports 40/40, validator 40/40 + 40/40 Wine, T-V20 9/9,
    T-V32 41/41, tarball install PASS, T-V33 PASS; packages `tmp/r020/brisbane-u2404.tar.gz`, `tmp/r020/brisbane-win64.zip`)
  - [ ] user previews packages; annotated tag v0.2.0 (Claude, local); user pushes tag, `gh release create`
  - [ ] cleanup check after the release (CLAUDE.md: > 2 releases and artifacts > 14 days)
- Open: G12/G13, G25 (user's Windows/FL Studio test), G29 (later)
- [ ] G39: Classic view size remembered, first start maximised (S-V23; user 2026-12-27: "remember the size of the classic
  view after resize, start full screen"; apps + plugins, first start full then last size, full = maximised)
  - [x] code: `common/BjEditorHost.h` (bjClassicSize/bjClassicMax, plugin fit-to-screen, config classic = native),
    `BjWindowHooks.h` (windowMaximised, windowPending, restoreSize), `BjStandaloneApp.cpp` (restore to saved size)
  - [x] T-V49/T-V57 scripts set `classic = native` (old path stays tested)
  - [x] MoogVoyager build; new test T-V58 `tools/check-classic-size.sh` (+ `wmmax.c`) PASS; T-V49..T-V52, T-V57,
    T-V39..T-V45, T-V47, T-V46, T-V15 PASS on Voyager. Found: a Simple→Classic switch laid Classic out in the still
    maximised window and saved bjClassicMax=1 (setView now guarded; the app's fit step counts as pending)
  - [x] full v3p3 rebuild (0c2c972) + regressions: all PASS except T-V58 38/40: Mixer (timing, PASS on rerun),
    RhodesBassPiano: fixed 2026-12-27:
    - the app's fit step shrank the window to JUCE's content component, which kept JUCE's own frame size (878x664)
      after the switch to the native title bar when the editor sat at its maximum: now fits to the editor
    - Classic's maximum was 3x the panel: a small panel (290x200) could not fill a maximised window (editor top
      left in a white window): Classic now has the Simple view's limits, the panel stays <= 3x, centred
    - header buttons are set before the view is built (Classic was 798 px wide after a switch from Simple, with
      the Simple view's preset box counted; 492 px on a fresh start)
    - saved sizes larger than the work area are reduced on open (looked maximised)
  - [x] full v3p3 rebuild + regressions again (b9db788, with G40, tmp/g40/full): T-V58 40/40, window view 40/40,
    T-V57 40/40
  - [ ] plugin reopen at saved size in mini-daw (by hand); v3w (Windows) build for the title-bar path
- [ ] G40: movable modules in the Simple and Schematic views (S-V24; user 2026-12-27 "like the LMW synth has";
  LMW rack model for Simple, single-block grid moves for Schematic, per instance + own default, right-click menu)
  - [x] `common/BjLayout.h` (model, no JUCE) + unit test T-V59 `tools/check-layout.cpp` 23/23
  - [x] `BjSimpleView.h` title-bar drag, marker, Esc, autoscroll, menu; `BjSchematicView.h` block drag, outline,
    overlap refused, Shift+arrows, menu; `BjEditorHost.h` layout stores (bjSimpleOrder, bjSchPos, standalone.conf)
  - [x] T-V60 `tools/check-layout-view.sh`: MoogVoyager PASS (move, kept, own default, factory, forget; schematic
    overlap refused, move, kept, reset)
  - [x] full v3p3 rebuild + all regressions (b9db788, tmp/g40/full): T-V60 38 + 1 fail + 1 skip (Mixer), others all
    PASS (simple 40/40, schematic 40/40, presets 39/39, mini-daw 39 + 1 skip, audit 44/44, bitone). HammondB3 fail
    = test: it moved the first block (tonewheels, ~325 px tall) 150 px down onto PERC ENV/PERC, refused as it
    should; the test now moves the lowest block. Found in the logs: untitled Simple layers all saved under "" →
    keyed "#<index>". Subset (HammondB3, MoogVoyager, RolandJupiter8, YamahaDX7 + Mixer skip) PASS
  - [ ] plugin in mini-daw (layout kept in the project, by hand)
- [x] Crosscheck G39 + G40 (2026-12-28): Spec S-V23/S-V24 against the code (limits, plugin fit 90 % x 85 %,
  clamp work area - frame - 80, drag thresholds 4 / 3 px, snap 0.1, nudge 0.5, menu items, "factory", hooks): match;
  Spec 0.36 wording (nudge refused onto a block, line wrap). CHANGELOG "Unreleased" lists G39 + G40.
  Open: mini-daw by hand (G39 size + G40 layout in a saved project), next release when the user asks (v3c + v3w,
  packages, tag).
- [x] G39 on Windows (2026-12-28, 3b66285 + d7c184e): the maximise button could not restore on a first start (no saved
  size, restoreBounds_ empty); now the work area less 5 %, or the saved Classic size, centred. T-V61 40/40.
- [x] G41 top-level Makefile (user 2026-12-28): windows / linux / host, each also -bin and -vst, all, dist, SYNTHS
  subset in its own dirs. windows-bin, linux, host-bin, dist SYNTHS=SID run; the -vst targets not run on their own.
- [ ] G39 on Linux, intermittent: EmsSynthiAks started maximised, Simple → Classic, then restore: sometimes stays
  1920x1160 instead of the saved size (T-V58 run 3: 3 of 7 runs on 2026-12-28; the other 39 passed). Suspect the
  timed steps in BjWindow::maximise() (300 ms) against a slow panel redraw.
  - Not done (LMW has them): multi-select / group moves (S6.23), keyboard moves of Simple modules other than the
    menu, undo of layout moves, explicit row breaks in the Simple view (Brisbane flows by width)

## G29 Classic editor at the window's pixel size (S-V22; user 2026-12-26: "start on G29 editor upscaling")
- Approach: Brighton re-renders at any size (`brightonWorldChanged`, as on an X11 resize); the porter's backend had a
  fixed BJ_WIDTH x BJ_HEIGHT framebuffer and the editor stretched it (bilinear, max 2x; host allowed 3x).
- [x] Step 0, MoogVoyager (2026-12-26, user: "yes, step 0 on MoogVoyager"):
  - backend: heap framebuffer following the Brighton window, `bjResize(win, w, h)` (CONFIGURE + EXPOSE + pump),
    `BResizeWindow` keeps it in step, freed in `bjDestroy`; `BRISBANE_AA` antialias experiment (default off)
  - editor: target = component size x `getApproximateScaleFactorForComponent` x peer platform scale, capped 4x native;
    applied by the 30 Hz timer once stable 120 ms and no button down, at once on mouse-down; `frame_` follows the
    framebuffer; mouse maps to the framebuffer size; BjKeyRegion.h stays in native pixels; limits native/2..3x
  - JUCE patch 2 (cmake/PatchJuce.cmake, Linux): each vblank tick dispatches X events Xlib already queued. Without it
    a shrink was not seen until the next X input (stale picture ~1 in 4 runs on Xvfb; gdb: main thread idle in poll)
  - T-V56 native render test, T-V57 `check-classic-scale.sh`; numbers: re-render 2x 45 ms, 3x 106 ms; sharpness
    (mean gradient) bilinear 4.77 → native 8.65 at 2x; HiDPI scale 2 renders 1634x944 for an 817x472 panel
  - Seen, not changed: panel labels and shading are Bristol bitmaps at native size (Brighton scales them, blocky but
    readable); LCD dot matrix as Bristol; Explorer wood side panel SP0 overlaps the last key (Bristol layout), at
    2x+ the key's lower part shows beside it; antialias types 1/3/5: no visible gain, up to 2x slower
- [x] Decision (user 2026-12-26: "yes, roll out to all 40"); labels stay (upscaled blueprints would be G29b)
- [x] Rollout (2026-12-26):
  - [x] 39 backends: Voyager's diff applied with `patch` (11 of 12 hunks clean), the app-name hunk by script; 39
    editors: diffs with class names substituted, 3 mouseDown shapes and the size comments by script; all 40 checked
    for the same markers; `bjResize` drains the event queue (up to 16 pumps)
  - [x] KorgMs20 backend: programmer-display rectangle compared in native pixels
  - [x] libbrighton: `brightonStretch` end clipped to the destination; `brightonRenderShadow` loops end with `>` and
    skip pixels outside the window (heap overflows at other sizes, ASan)
  - [x] `_render` for every synth (no longer gated); `tools/check-render-scale.sh` (T-V56): 40/40, ASan 40/40
  - [x] native regressions: T-V27 37 + 3 n/a, T-V23 40/40
  - [x] full v3p3 rebuild (96 min, JOBS=2, no new warnings in G29 lines); T-V57 40/40; HIDPI 39/40
  - [x] regression suite: all PASS (Tests.md, 2026-12-26)
  - [x] native Bristol build (tmp/bm) after the libbrighton fixes: OK
  - [x] HammondOrgan opened at scale 1 under HiDPI: its plugin target had `JUCE_USE_XRANDR=0`/`XINERAMA=0` (only
    the test targets of the other synths have them); removed, HIDPI PASS (2026-12-26)
  - [x] crosscheck 2026-12-26: Spec 0.33 re-render time as measured; T-V56 checks control values unchanged by a resize
  - [x] v3w build (2026-12-26, incremental 7 min): check-vst3-win 9/9 (wine load 40/40), check-standalone-win 41/41
  - [x] v3c build (62 min): ABI 40/40 (max GLIBC_2.39)
  - [x] nit: clang (v3w) -Wimplicit-int-float-conversion in `toBrighton`: `(float) w` (release prep, G38)
- [ ] Windows/macOS check of HiDPI scale (user)

## Release preparation (user 2026-12-21: "as we near the release")
- [x] Round 1: full clang-format pass, fixing code that deviates from the style. Each tree keeps its current brace style
  (`bristol-0.60.11-modern/.clang-format`); `vst3-modern/` needs a `.clang-format` in its current style first.
  - 2026-12-24: Bristol tree already clean (0 deviations, braces done in P2b.7). vst3-modern: porter's C++ had no single
    style (least-churn trials: ~50% of lines change with any config) → user: one style for all = common/ style (Allman,
    4 spaces, 120 cols, `float* p`, `(float) x`, short statements on own line, no string-literal breaking); C files =
    Bristol config. `vst3-modern/.clang-format` (Cpp + C sections), `.clang-format-ignore` (BitmapManifest.h,
    blo_tables.h, hammond tables). 819 files, whitespace only (whitespace-stripped compare), stable after 2 passes.
    Commits 0f47de8 732141d 4f416dd f7bbfc2 (blame-ignored); notices 299b057 (502 port files, modnotice.py).
  - [x] full v3p3 rebuild + regressions: all PASS except audit Jupiter8 (G34, pre-existing, same at 3fe157f)
- [x] Round 2: braces on every if/for/while/do body (no one-liners or brace-less single statements), clang-format
  `InsertBraces: true` + short-statement options off; `switch`/`case` labels need no braces of their own.
  - 2026-12-24: Bristol tree done in P2b.7. vst3-modern: 22261 brace lines in 468 files, nothing else but 9 trailing
    comments re-aligned; stable in one pass; S-N4 check clean. Commits 0a4cd21 1b0e9d2 5bd8656 2e3de5f (blame-ignored).
  - [x] full v3p3 rebuild + regressions (tmp/fmt2): PASS except G34 (pre-existing), G33 (recurs), one Rhodes view-switch flake
- Each round its own commit, listed in `.git-blame-ignore-revs`; full build + regression tests after each.

## Phase 5 — Later (separate decisions)
- [ ] JUCE 8 [S-L1]; macOS [S-L2]; libbristol wrap [S-L3]; GitHub publication [S-L4]

## Phase 6 — Module reference and "super synth" (after phase 2)
Inspiration: LMW-Synth (github.com/maarten-boot/software-synth-LMW): normalled patch + cables, pin matrix, dotted parameter paths = 9P files, lock-free cable queue, MCP over 9P.
- [ ] P6.1 Dump tool: instantiate every palette operator, print bristolOPSpec (name, description, params, IO) → generated `docs/modules.md` [S-X1]
- [ ] P6.2 Wiring reference per emulation: extract the hard-coded routing of each `bristol<synth>.c` into a patch description (normalled patch) [S-X2]
- [ ] P6.3 Patch format: operators + cables + levels; dotted parameter paths (`dco1.wave`) [S-X3]
- [ ] P6.4 Generic patch engine: runs any patch file; validate by rendering original vs patch-file version of an emulation [S-X4]
- [ ] P6.5 Runtime re-patching: cable/operator changes via lock-free queue, audio thread without locks/alloc [S-X5]
- [ ] P6.6 Remote control: 9P server exposing patch + parameters as files (alongside Bristol's own TCP control protocol); optional MCP bridge [S-X6]
- [ ] P6.7 Generic matrix / schematic GUI (new UI: white background, WCAG contrast presets) [S-X7]
- [ ] P6.8 `brisbane` launcher for the new components (parked here 2026-12-15) [S-N1]

## Phase 7 — Unfinished emulations (todo list, decide later what to finish)
Marked unfinished in Bristol's own help text; smoke test 2026-12-14: engine+GUI start, but the five marked * register no JACK audio ports (same in the original build, not a regression).
The VST3 port claims to have completed MS-20, BassMaker, Mixer, Granular, Synthi AKS and CS-80 in its C++ voices: useful reference.
- [ ] P7.1 `-ms20` Korg MS-20 * ("unfinished: -libtest only")
- [ ] P7.2 `-cs80` Yamaha CS-80 *
- [ ] P7.3 `-granular` granular synthesiser *
- [ ] P7.4 `-aks` EMS Synthi-A / AKS *
- [ ] P7.5 `-mixer` 16-track mixer * ("unfinished: -libtest only")
- [ ] P7.6 `-melbourne` C64 SID polyphonic (runs, ports OK, marked unfinished)
- [ ] P7.7 `-bm` BassMaker sequencer (runs; VST3 port lists it as completed by them)
- [ ] P7.8 `-osc` OSC control interface (marked unfinished)
- [ ] P7.9 Suspect bugs listed in Findings.md ("Suspect code found in Phase 2b"): fix each with a test (user decision 2026-12-15)
- [x] P7.10 G18: bounded phase wrap (as AKS `aks_voice.cpp`) in Solina, Roadrunner, Granular, Mixer, Trilogy voice, `bit1osc_engine.h`
  (BitOne/Stratus/Trilogy/Jupiter8), Stratus `trilogyosc_engine.h`; test with validator -e and a feedback/extreme-param case (user 2026-12-17)
  - done 2026-12-19: `vst3-modern/common/BjWrap.h` `bjWrap()` at 25 sites in 10 files (incl. a hidden `while ((wtp -= 1024) >= 1024)`
    in Stratus); T-V38 unit test (inf/NaN/huge) + renders byte-identical before/after + audit 8/8. No synth path to extreme values
    found, so the extreme case is tested on the helper, not through a voice. Chorus `histOut_` and Hammond note loops: bounded (constants).

## Open points
- VST3 packaging (user question 2026-12-14): one binary per synth vs one binary self-configuring by its file name vs one module exposing all synths.
  Decision for Phase 3: shared static core + thin per-synth targets (40 bundles, keeps existing CIDs/PLUGIN_CODEs).
  Name-based self-configuration: possible on Linux (symlink/hardlink, dladdr), awkward on macOS (each bundle needs its own Info.plist + signature) and Windows (no practical symlinks; copies).
  Multi-class factory (one .vst3, 40 entries) is the VST3-native way, but JUCE 7 wraps one plugin per module. Revisit together with Phase 6 (the super synth is itself a single plugin).
- VST3 sound: keep C++ re-implementations for now (assumed yes).
- Realtime tests: VM now; bare metal later.
- GUI direction (user idea 2026-12-20, not decided): (a) Brighton bitmap panels → vector panels; (b) drop the look-alike
  panels and give all synths one simpler, standard look (like LMW) as a first step. Related: G29 (editor upscales a fixed
  framebuffer, max 2x), P6.7 (generic matrix GUI, WCAG presets). User: zoom/resize "looks much better" on the a00650b build.
