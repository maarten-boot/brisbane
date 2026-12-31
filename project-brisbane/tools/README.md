# Tools

Quick use: `make check`. Faster for all 40: one `make check-full CHECK=<test>` per test, side by side, each with
`SHARDS=5` and its own `DISP0` (170, 180, 190): three size tests in 7 min. Paths below are relative to this folder.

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
- `check-render-scale.sh <builddir> <outdir> [synth...]` (T-V56, G29): native `Bristol<S>_render` at other sizes
  (sizes, re-render time, rotary drags give the same value at each size).
- `check-classic-scale.sh <builddir> <outdir> [synth...]` (T-V57, G29): standalone Classic view follows resizes.
- `check-brighton-teardown.sh <builddir> <outdir> [synth...]` (T-V23, P4.4): native `Bristol<synth>_teardown` (built with
  `-DBRISBANE_TEARDOWN_TEST=ON`, source `vst3-modern/brighton/teardown_test.c`) under ASan: create, `bjDestroy`, per cycle; reopened
  framebuffer must equal the first; env CYCLES, LEAKS=1 (leak per close: compare CYCLES=1 and 3), TIMEOUT, BJ_FBDUMP=<dir>.
- `asan-minidaw.sh` (T-V24): MINIDAW wrapper for ASan plugin builds (libasan preloaded, reports in `$ASAN_LOG_DIR`, `ASAN_EXTRA`).
  ASan recipe: `vst3-modern/README.md` "Changes in P4.4".
- `make-sidflat.py`: makes the SID's even-coloured, text-free panel bitmaps from Bristol's (G42).
- `make-j8flat.py`: makes the Jupiter 8's panel pictures without painted buttons and pixel texts, and writes
  `Source/J8Labels.h` (the texts' places) from its LABELS table (G47). Rerun after editing LABELS; do not edit the header.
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
  falls back to the sound server; header Contrast AAA/Max/Custom 10 via xdotool keys, conf + menu colour + restart.
- `check-bitmap-retry.sh <builddir> <outdir> [synth...]` (T-V34, G16): mini-daw `--remote` on Xvfb; read-only cache dir at
  the first editor open, writable at the second: full manifest must be extracted then. Default synth MoogMinimoog.
- `check-lc-twins.sh <builddir> <outdir> [synth...]` (T-V35, G15) + `lc-twin-roots.py`: case-only twin bitmaps draw as in
  Bristol (teardown framebuffers from 4 bitmap roots). Needs teardown binaries.
- `check-simple-view.sh <builddir> <outdir> [synth...]` (T-V39..T-V41, P4.7): Xvfb + xfwm4, per synth private HOME with
  `view = simple`; selftest, Classic/Simple switch cycles (xdotool on header buttons), reopen restores state; CLASSIC_ONLY=Mixer.
- `check-bjwrap.cpp` (T-V38, G18): unit test of `vst3-modern/common/BjWrap.h` (bounded phase wrap); build line in its header.
- `check-presets.sh`, `add-presets.py`, `check-bjmodules.cpp` (P4.7, 2026-12-21): see "How to run the new tests" above.
- `cc-aux.sh`: gcc wrapper producing `-aux-info` files (`AUXDIR=...`), used by `protofix.py` and `krfix.py`, the C23 prototype and K&R converters.


## How to run the new tests
- G39 Windows: `tools/check-classic-size-win.sh tmp/v3w <outdir> [synth...]` (T-V61, Wine).
- G39: `tools/check-classic-size.sh <builddir> <outdir> [synth...]` (T-V58; env WANT "1000 640", TOL 4; helper
  `tools/wmmax.c` = EWMH maximise add/remove, built by the script; xdotool 3.2016 has no windowstate). T-V49/T-V57
  scripts write `classic = native` to keep the old start.
- G40: `g++ -std=c++17 -O1 -Wall -Wextra -I vst3-modern/common project-brisbane/tools/check-layout.cpp -o
  tmp/check-layout && tmp/check-layout` (T-V59, 23 checks); `tools/check-layout-view.sh <builddir> <outdir>
  [synth...]` (T-V60; env DROP 150, CLASSIC_ONLY Mixer; menus driven by keys Down xN + Return).
- Test hooks (BRISBANE_SIMPLE_REPORT=1): stderr `BRISBANE_LAYOUT simple order=... at= l.i=x,y`, `BRISBANE_LAYOUT
  schematic pos=...`, plus `BRISBANE_EDITOR`, `BRISBANE_SCHEMATIC_AT`.
- G29: `tools/check-classic-scale.sh tmp/v3p3 tmp/<x> [synth...]` (T-V57; `RUNS=n`, `HIDPI=1`), needs
  `Bristol<S>_Standalone`; `tools/check-render-scale.sh tmp/keys tmp/<x> [synth...]` (T-V56; env SCALES, PNG=1;
  `RENDER_V=1` on `<S>_render` prints click geometry); ASan: same on a `-fsanitize=address` builddir with
  `ASAN_OPTIONS=detect_leaks=1`.
- `tools/check-window-view.sh <builddir> <outdir> [synth...]` (T-V49..T-V52): Xvfb 1920x1200 + xfwm4 + `strutwin`
  (40 px dock, work area 0 0 1920 1160); fill/frame/maximised, Compact→Normal, Classic not maximised, Options dialog,
  restart keeps Normal. Rebuild `Bristol<S>_Standalone` before a one-synth check.
- `tools/check-schematic-view.sh <builddir> <outdir> [synth...]` (T-V47: selftest, problems=0, click every block
  -> OPEN PASS, reopen schematic; synths without diagram must open Classic).
- `g++ -std=c++17 -O1 -Wall -Wextra -I vst3-modern/common project-brisbane/tools/check-schematic.cpp -o tmp/check-schematic`
  then `tmp/check-schematic` (T-V48, model unit test, 28 checks).
- Screenshots: T-V47 writes `<outdir>/<synth>/schematic*.png` and `opened.png`; it runs the Standalone apps
  (build `Bristol<S>_Standalone`, not only `_VST3`, before a quick check of one synth).
- `tools/check-simple-view.sh <builddir> <outdir> [synth...]` (T-V39..T-V45, incl. keyboard BRISBANE_KEYS).
- `tools/check-presets.sh <builddir> <outdir> [synth...]` (T-V46; default = synths with the box on).
- `g++ -std=c++17 -O1 -Wall -I vst3-modern/common project-brisbane/tools/check-bjmodules.cpp -o tmp/check-bjmodules`
  then `tmp/check-bjmodules` (T-V44) or `tmp/check-bjmodules tmp/pnames/*.names` (review groupings).
- `tools/add-presets.py <synth>...`: wires presets into a synth with a kDeviceSync table (done for 34).
- Parameter name lists of all synths: `tmp/pnames/<synth>.names` (from mini-daw `params`).

## Gotchas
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

- `make host`/`make linux` do not build the audit test apps: `check-all.sh` audit on `tmp/v3c` fails "MISSING"; build the `Bristol*Tests*` targets in `tmp/v3p3` (BJ_BUILD_TESTS=ON) and run `run-audit-tests.sh` there (G43).
