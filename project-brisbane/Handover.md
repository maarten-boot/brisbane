# Brisbane: session handover (updated 2026-12-23, schematic view on 39 synths)

Read this first in a new session. Then read Plan.md (P4.7 "Schematic view", "Window and view", "Release
preparation"), Spec.md S-V20 (schematic, 0.24), Tests.md T-V47/T-V48, and Conversation-2026-12-23.md §5–§8.

## Where the work stopped (2026-12-23)
- Committed on `modernise`: a8fec73 pilot (Minimoog), 5ace6a2 batch 1 (21 subtractive synths). Push pending by user.
- **Uncommitted in the main tree** (two parts, keep them apart):
  - Part A, built in `tmp/v3p3` and under test: organs (10), DX7/matrix (DX7, Synthi AKS, ARP 2600, MS-20),
    BjSchematic.h (Block.openLayer, Edge.onlyWhenOn), BjSchematicView.h (triangle output names outside the slanted
    edge; drawTitle() squeezes then shrinks titles), BjEditorHost.h (selftest also probes 0.5), check-schematic.cpp
    (T-V48 28/28), docs (Spec 0.24, Tests, Plan, Conversation §7–§8).
  - Part B, written only (static check 0 problems, NOT built): SID, Granular, BassMaker diagrams
    (`synths/{SID,Granular,BassMaker}/Source/PluginEditor.cpp` + PluginProcessor.h/.cpp wiring).
  - Mixer: no diagram (user 2026-12-23: skip; it has no Simple view and the Schematic needs one).
- Test runs at the stop:
  - `tmp/t-v47-b3` (T-V47 on the Part A build, log `tmp/t-v47-b3.log`, line `schematic: pass=N fail=M` at the end).
    The run before (b2, before the probe/view fixes) was 38/40, only Stratus/Trilogy failing (fixed by the 0.5 probe).
- **Next**:
  1. Check `tmp/t-v47-b3.log` (expect 40/40). Look at screenshots `tmp/t-v47-b3/<synth>/schematic*.png`: ARP 2600,
     AKS, HammondB3 (Lower), Vox 300 (labels outside triangles, "LOWER KEYS" not cut).
  2. T-V39..T-V45: `project-brisbane/tools/check-simple-view.sh tmp/v3p3 tmp/t-sv-b3` (expect 40/40).
  3. Commit Part A only (`git add` the Part A files; leave SID/Granular/BassMaker out). Add the result lines to Tests.md.
  4. Rebuild v3p3 (`cd tmp/v3p3 && ninja -j2`), T-V47 for SID Granular BassMaker Mixer (Mixer: no-diagram PASS),
     screenshots, commit Part B. Update Tests/Plan (39 diagrams).
  5. Clean up tmp (session helpers, see below), worktree `git worktree remove tmp/wt-b1`, `git branch -D schematic-b1`
     (its content is in Part A).
  6. Then: window/view items (Plan P4.7), release formatting round, new packages (tarball, zip) on request.
- Rule: never edit tracked files while a build compiles from the tree (stop it, or use a worktree).

## Schematic helpers (session tools in tmp/, delete after Part B)
- `tmp/schgen_main.py` (c/e/b/emit; emit replaces an existing appended diagram), generators `tmp/{sid,granular,
  bassmaker}-sch.py` (run from repo top), older `tmp/{dx7,arp2600,ms20,voyager}-sch.py`, `tmp/schgen.py` (worktree).
- `tmp/wire-sch-main.sh <synth>` (include + 7th EditorHost arg), `tmp/sch-static-main.sh <synth>` (static check vs
  param ids + `tmp/schst/<S>.ids.extra` and Simple view modules from `tmp/pnames/<S>.names`).
- `tmp/schst/grp <names> 40`: prints the Simple view module of each control (to pick block sections).
- Old test dirs to delete: tmp/t-v47-b2-old, tmp/t-v47-b3 (after use), logs tmp/v3p3-b2.log, v3p3-b3.log, t-v47-b*.log.
- Keep: tmp/brisbane-u2404.tar.gz (handed to the user), tmp/v3p3, tmp/v3c, tmp/v3w.

## How to run the new tests
- `tools/check-schematic-view.sh <builddir> <outdir> [synth...]` (T-V47: selftest, problems=0, click every block
  -> OPEN PASS, reopen schematic; synths without diagram must open Classic).
- `g++ -std=c++17 -O1 -Wall -I vst3-modern/common project-brisbane/tools/check-schematic.cpp -o tmp/check-schematic`
  then `tmp/check-schematic` (T-V48, model unit test).
- Single-app helper for screenshots: write one in tmp (Xvfb + xfwm4, view=schematic in a fake XDG_CONFIG_HOME).
- `tools/check-simple-view.sh <builddir> <outdir> [synth...]` (T-V39..T-V45, incl. keyboard BRISBANE_KEYS).
- `tools/check-presets.sh <builddir> <outdir> [synth...]` (T-V46; default = synths with the box on).
- `g++ -std=c++17 -O1 -Wall -I vst3-modern/common project-brisbane/tools/check-bjmodules.cpp -o tmp/check-bjmodules`
  then `tmp/check-bjmodules` (T-V44) or `tmp/check-bjmodules tmp/pnames/*.names` (review groupings).
- `tools/add-presets.py <synth>...`: wires presets into a synth with a kDeviceSync table (done for 34).
- Parameter name lists of all synths: `tmp/pnames/<synth>.names` (from mini-daw `params`).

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
- `pack-linux.sh <builddir> <out.tar.gz>` (P4.6): tarball `brisbane/` with vst3/, bin/ (apps), `install.sh` (~/.vst3, ~/.local/bin,
  menu entries with the user's real path, clears ~/.cache/brisbane; `--uninstall`), README.txt, BUILD-ID.txt. Use a v3c build.
- `pack-win.sh <builddir> <out.zip>` (P4.6.5, T-V33): Windows zip, `install.cmd` (admin: Common Files\VST3\Brisbane, Program
  Files\Brisbane, Start menu; `/uninstall`; clears %TEMP%\bristol-*-brighton). Use a v3w build.
- `check-standalone-win.sh <builddir> <outdir> [synth...]` (T-V32): Windows apps under Wine/Xvfb (DISP=93), closes via the
  title-bar x (`xdotool windowclose` does not quit under Wine); MIDI not tested (Wine winmm opens only some ALSA ports).
- `check-standalone.sh <builddir> <outdir> [synth...]` (T-V29, T-V30): each app on Xvfb with no settings; MIDI source A before start,
  B hot-plugged after 9 s (`midisrc.c`, built by the script); records only the app's own PipeWire stream; SIGTERM exit 0. Env
  QUIET_NA (default BassMaker EmsSynthiAks: sound without notes by design), NOT_INSTR (Mixer). Per synth `nodes.txt`: recorded PipeWire node vs the app's nodes (G26). `<app> --contrast-report` = T-V31.
- Native `Bristol<synth>_keys` (T-V27, `vst3-modern/brighton/keys_test.c`, built with `-DBRISBANE_TEARDOWN_TEST=ON`): mouse
  keyboard test, only MoogMinimoog applies (others exit 4); `OLD=1` = porter's logic (fails).
- `check-mouse-keys.sh <builddir> <outdir> [synth...]` (T-V27, G27): runs every `Bristol<synth>_keys` (new must PASS, `OLD=1`
  must FAIL). Build only the `_keys` targets in a builddir with `-DBRISBANE_TEARDOWN_TEST=ON` (`tmp/keys`: all 40, ~20 s).
  Editors' keyboard areas: `vst3-modern/synths/<synth>/Source/BjKeyRegion.h`.
- `check-standalone-settings.sh <builddir> <outdir> [synth...]` (T-V36, T-V37, G28): per app on Xvfb with a private HOME
  (`.asoundrc`: ALSA `default` = null PCM, extra null PCM "Brisbane test output"): saved device wins, missing saved device
  falls back to the sound server; Options > Contrast AAA/Max/Custom 10 via xdotool keys, conf + menu colour + restart.
- `check-bitmap-retry.sh <builddir> <outdir> [synth...]` (T-V34, G16): mini-daw `--remote` on Xvfb; read-only cache dir at
  the first editor open, writable at the second: full manifest must be extracted then. Default synth MoogMinimoog.
- `check-lc-twins.sh <builddir> <outdir> [synth...]` (T-V35, G15) + `lc-twin-roots.py`: case-only twin bitmaps draw as in
  Bristol (teardown framebuffers from 4 bitmap roots). Needs teardown binaries.
- `check-simple-view.sh <builddir> <outdir> [synth...]` (T-V39..T-V41, P4.7): Xvfb + xfwm4, per synth private HOME with
  `view = simple`; selftest, Classic/Simple switch cycles (xdotool on header buttons), reopen restores state; CLASSIC_ONLY=Mixer.
- `check-bjwrap.cpp` (T-V38, G18): unit test of `vst3-modern/common/BjWrap.h` (bounded phase wrap); build line in its header.
- `check-presets.sh`, `add-presets.py`, `check-bjmodules.cpp` (P4.7, 2026-12-21): see "How to run the new tests" above.
- `cc-aux.sh`: gcc wrapper producing `-aux-info` files (`AUXDIR=...`), used by `protofix.py` and `krfix.py`, the C23 prototype and K&R converters.

## Status (snapshot 2026-12-20; P4.7 committed, push pending)
- **Done**: Phases 1, 2, 2b, 3, P4.1–P4.4. Today:
  - P4.5 part: **Minimoog mouse-keyboard hang fixed** (d4c0532): its keyboard is the only `BRIGHTON_KEY_PANEL` the port uses (a drag
    presses each crossed key; keys latch). `vst3-modern/brighton/bj_keys.c` `bjReleaseKeys()`/`bjKeyPanelAt()`, used by the
    Minimoog editor only (ArpAxxe tried and reverted: its `axxeApp` keyboard is no key panel). T-V27 PASS.
  - **Build ID** in every module and app (S-V16, T-V28): `strings <so> | grep BRISBANE_BUILD`, or `BRISBANE_BUILD_INFO=1`
    prints it at load. `vst3-modern/cmake/BuildInfo.cmake` at configure time (build-vst3*.sh configure each run).
  - **No-op builds**: `CMAKE_LINK_DEPENDS_USE_LINKER OFF` (linker depfile split the spaced SharedCode.a name; all modules relinked).
  - **P4.6 standalone apps** (S-V17, S-V18): all 40 synths also as apps (`BRISBANE_STANDALONE` ON). `vst3-modern/common/
    BjStandaloneApp.cpp`: sound server's ALSA device ("PipeWire" > "PulseAudio Sound Server" > "Default ALSA Output"; saved
    device wins), every MIDI input + hot-plug (JUCE `autoOpenMidiDevices`), no-output message, clean SIGTERM, stderr report.
    `common/BjContrast.h`: black on white frame/menu/dialog, AA/AAA/Max/custom (`~/.config/brisbane/standalone.conf`, Options >
    Contrast), own title-bar buttons. Install: ~/.local/bin + .desktop. Tests on v3p3: standalone 39 + Mixer SKIP, contrast
    40/40, T-V5 7/7, VST3 GUI smoke 39 + SKIP.
- **Builds now** (all with apps; v3c/v3w at 5cb7f51, see G28 line below): `tmp/v3p3` (host, local use), `tmp/v3c` (Ubuntu 24.04 container: ABI 40/40, apps
  GLIBC ≤ 2.38 + libasound), `tmp/mm` (Minimoog, ArpAxxe, BassMaker, Bme700, CS80, Vox300; teardown tests on; quick work, G15/G16 level). `tmp/v3w` (Windows, d2eda14-level:
  40 plugins + 40 `.exe` apps, T-V20 9/9, T-V32 40/40). Packages for the user: see G28 line below (ID modernise-119-g5cb7f51).
- **Where it stopped**: tarball handed to the user. Waiting for the user's tests on Ubuntu 24.04 (apps from the menu, plugins,
  Minimoog mouse keyboard, the 4 formerly empty editors) and in FL Studio on Windows (G12/G13/G25; needs a new v3w).
- **Next**:
  1. Crosscheck after P4.5 part + P4.6: DONE (Spec 0.16; new gaps G27, G28 in Crosscheck-2026-12-15.md).
     The `BjStandaloneApp.cpp` comment fix makes the next build relink all 40 apps.
  2. P4.6.5: DONE (d2eda14). MinGW apps need forced `-include type_traits` (JUCE gap). `tools/check-standalone-win.sh`
     (T-V32). Zip `tmp/brisbane-win64.zip` handed to the user (ID modernise-109-gf5f39f1-dirty = d2eda14 code).
     Waiting for the user's real Windows / FL Studio results.
  3. G26 CLOSED (2026-12-19): test race in check-standalone.sh (recorded JUCE's probe stream), script fixed, 20/20.
  4. Collect the user's P4.5/P4.6 results; fix list in Findings "First use".
  5. P4.5 G15 + G16 DONE (2026-12-18): twins extract as `<name>_lc.xpm`, xpmread() maps them (T-V35 4/4); editors retry a
     short extraction (T-V34). v3c and v3w rebuilt at 10b1176 (v3c: ABI/IDs/exports 40/40; v3w: T-V20 9/9, T-V32 40/40,
     T-V33 PASS). New packages handed to the user: `tmp/brisbane-u2404.tar.gz`, `tmp/brisbane-win64.zip` (ID
     modernise-114-g10b1176). install.cmd now returns 0/1. v3p3 rebuilt 2026-12-19 (be211b8).
- v3p3 rebuilt 2026-12-19 at be211b8 (ID modernise-116-gbe211b8): IDs 40/40, exports 40/40, standalone 39 + Mixer SKIP
  (one pass), VST3 GUI smoke 39 + Mixer SKIP.
- G27 closed 2026-12-19: T-V27 for all editors, 37 PASS + 3 n/a; 36 editors now include `Source/BjKeyRegion.h` (no behaviour
  change, but the next v3p3/v3c/v3w build recompiles 36 editors and relinks their plugins and apps).
- G28 closed 2026-12-19: apps pass the saved device as JUCE's preferred default (JUCE's initialiseFromXML fallback ignored
  our setup and opened ALSA `default`); `standalone.conf` written with LF. T-V36/T-V37 40/40, T-V29 39 + Mixer SKIP on v3p3
  (rebuilt, ID modernise-116-ge652c73-dirty = G28 code). v3c and v3w rebuilt 2026-12-19 at 5cb7f51 (ID modernise-119-g5cb7f51): v3c ABI 40/40 (max GLIBC 2.39),
  IDs 40/40, exports 40/40; v3w T-V20 9/9, T-V32 40/40 + install. New packages handed to the user: `tmp/brisbane-u2404.tar.gz`
  (install.sh in a fake HOME: 40 + 40 + 40 menu entries, uninstall clean) and `tmp/brisbane-win64.zip` (T-V33 PASS).
- G23 closed 2026-12-19 (OBXa NULL-name guard). User confirmed Ubuntu 24.04 (5cb7f51): VST3, apps, mouse keyboard OK. New G29 (later): editor upscaling.
- G20 closed 2026-12-19 (Hammond B3 + Organ fixed-seed phases, renders bit-identical).
- G17 closed 2026-12-19 (Juno voice + harness tests built, run by run-audit-tests.sh; its /tmp check fixed).
- G18 closed 2026-12-19 (`common/BjWrap.h`, 25 sites in 8 synths; T-V38). Phase 7 P7.10 done.
- v3c + v3w rebuilt 2026-12-20 at a00650b (ID modernise-125-ga00650b): v3c ABI/IDs/exports 40/40; v3w T-V20 9/9, T-V32 40/40;
  new tarball + zip (install checks PASS, T-V33 PASS) handed to the user. Waiting for results (Ubuntu 24.04, Windows/FL Studio).
- P4.7 Simple view done 2026-12-20 (v3p3 only): `common/BjSimpleView.h`, `common/BjEditorHost.h`; every editor has a header
  with Classic | Simple + Contrast; Classic default; Mixer Classic only. Tests T-V39..T-V41 40/40, regressions PASS.
  Env hooks: `BRISBANE_SIMPLE_REPORT=1`, `BRISBANE_SIMPLE_SELFTEST=1` (stderr lines `BRISBANE_SIMPLE…`, `BRISBANE_EDITOR`).
  Long names fixed 2026-12-20 (fitName, T-V42 40/40, v3p3 only; v3c/v3w on request).
  v3c + v3w rebuilt with P4.7 2026-12-20 (ID modernise-128-g09cf160): v3c ABI/IDs/exports 40/40, Simple view 3/3; v3w T-V20
  9/9, T-V32 40/40; new tarball + zip (install checks, T-V33 PASS) handed to the user. Follow-ups: Plan P4.7 open items.
- 2026-12-21: P4.7 follow-ups on v3p3: new `common/BjModules.h` (classifier), `BjUiKeys.h`, `BjKeyboardPanel.h`,
  `BjPresets.h`; all 39 instrument processors hold `uiKeys` (merged first in processBlock) and `presets`; EditorHost
  ctor `(p, apvts, classic, simpleAvailable, &uiKeys, &presets|nullptr)`. Tests: T-V39..T-V45 40/40, T-V46 13 on /
  21 off, regressions PASS (Tests.md). Effects audit: nothing missing (Spec S-V19).
- **Next candidates while waiting**: open gaps G12/G13, G25, G29 (Crosscheck-2026-12-15.md); Phase 7 items; or wait for
  the user's results on these packages.
- **Open for the user**: tests above; T-R3b; later T-R4. QWERTY playing in apps = later (decided by default, user may change);
  native Bristol menu entries: none (default).
- **Open decisions**: C++ style for the port's code; suspect bugs (Findings) → Phase 7, incl. possible clipping at 0 dBFS
  (Bme700, Juno, RhodesBassPiano, KorgMs20) and G18, G23; JUCE 8/9 (AGPL) later.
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
- Builds (all three rebuilt 2026-12-17 with P4.4 + G24):
  - `tmp/v3p3`: host 26.04 build (`build-vst3.sh`), needs glibc 2.43: local use only.
  - `tmp/v3c`: Ubuntu 24.04 container build (`build-vst3-compat.sh`), runs on Ubuntu 24.04+, Debian 13+, Fedora 44/45 (S-V12). Use this one for others.
- Full build ~25–35 min; reconfigure regenerates binary data but ninja restat keeps rebuilds small.
- Last results: exports, IDs, ABI (v3c) 40/40; distro loads 40/40 ×4; GUI smoke 39 + Mixer SKIP; install 6/6.
- Third build `tmp/v3w`: Windows x86_64 (llvm-mingw), 40/40; T-V20 9/9, Wine load 40/40. The user installed v3p3 on Ubuntu 24.04 by
  mistake once (GLIBC_2.43): give others v3c; `build-vst3.sh` now warns. Session test output (v3lin, t-v20, Wine prefix) deleted; kept `tmp/v3w`, `tmp/toolchains`.
- JUCE copy `tmp/juce-7.0.12` is patched in the work tree (`cmake/PatchJuce.cmake`, still at commit 4f43011b): v3p3/v3c rebuild the
  JUCE modules on their next build.

### Gotchas
- Repo is on virtiofs: file mtimes come from the host clock (~0.1 s ahead of the VM). Do not compare repo marker files with
  /tmp mtimes; use `find -newermt @$(date +%s.%N)`.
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
- `tmp/v3asan` deleted (user OK, 2026-12-17); recreate with the README P4.4 recipe (~4 h at -j2).
- A second Brighton window per process needs libbrighton/panel state reset (P4.4 part B): new static state in a panel or libbrighton
  must be reset too, or T-V23's framebuffer check (cycles > 1) fails. Run `CYCLES=4 check-brighton-teardown.sh` after panel edits.
- `run-audit-tests.sh` reports other sessions' `/tmp/GMfifo*` (make jobserver) and untracked new files as new-in-/tmp / new-in-source.
- Once CI and releases exist, run the CLAUDE.md CI/release cleanup check. Currently none.
- Full builds now link 80 LTO targets (40 plugins + 40 apps): v3c full ~2 h+ at -j2. The user allowed -j4 once (2026-12-18) when
  other sessions were idle; the default stays 2 (JOBS=2). A changed `common/BjStandaloneApp.cpp` recompiles and relinks all 40 apps.
- Standalone tests on this VM: no `pipewire-alsa` (ALSA `default` = raw Intel card); two PipeWire stacks for this user (sockets
  belong to pid 3448's). The apps open every MIDI input, also other sessions' (`ams out`, `FakeKbd`): their MIDI gets into the
  test; run check-standalone.sh when no other session plays MIDI. Audio is recorded per app stream, so others' sound is harmless.
- The minimal runtime images (`brisbane-rt-*`) have no libasound: apps cannot be load-tested there without installing alsa-lib.
- Do not run a test loop with `until grep ... ; do sleep; done` without a timeout in a background job: stale waiters stayed alive.
