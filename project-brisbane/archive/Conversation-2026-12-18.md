# Conversation 2026-12-18

## 1. Cleanup
- User: "pushed, delete tmp/g24td". d63a149 + 34a09ef pushed. `tmp/g24td` and its logs deleted (263 MB). Handover updated.

## 2. Crosscheck after G24 + G22 (user: "pushed, do the crosscheck")
- Spec unchanged; tests and code match. Fixed: stale "$BRIGHTON" comments in 37 BrightonBridge.h + 40 PluginEditor.cpp (comment-only),
  Tests.md results (T-V5, T-V13, T-V18, T-V19, T-V20, T-V23), vst3-modern/README.md G24 paragraph.
- v3w warnings 625 vs 595 last full build: porter sources recompiled, none from G24/P4.4.
- New gap G25: G24 untested on real Windows (Wine only loads). Covered by P4.5 FL Studio test. Plan, Handover updated.

## 3. P4.5 while the user's tests wait (user: "continue"; chose "Minimoog hang")
- User asked how to test on Ubuntu 24.04: made `tmp/brisbane-vst3-u2404.tar.gz` (stripped staged install of `tmp/v3c`, 40 bundles,
  65 MB) and gave install/check steps (`~/.vst3`, clear `~/.cache/brisbane`, ldd, host rescan, per-plugin checklist).
- User: Minimoog from the tarball still hangs (expected: no fix in it yet); asked for a way to see the build version/timestamp.
- Build ID (S-V16, T-V28): `vst3-modern/cmake/BuildInfo.cmake`, configure time, `BRISBANE_BUILD git=<branch>-<count>-g<hash>[-dirty-<h>]
  built=<UTC> env=<host|u2404> target=...` in every module; `strings` or `BRISBANE_BUILD_INFO=1`. First try (always-run custom target)
  relinked every build; cause found to be older: linker depfile with unescaped spaces in `libBristol - <synth>_SharedCode.a` →
  `CMAKE_LINK_DEPENDS_USE_LINKER OFF`; no-op build now "no work to do" (was: relink all 40 LTO modules each build).
- Minimoog hang (S-V15, T-V27): Brighton keys latch; the Mini keyboard is a `BRIGHTON_KEY_PANEL` (drag presses each crossed key);
  the porter's mouse-up re-press only switched off the first key. `vst3-modern/brighton/bj_keys.c` `bjReleaseKeys()` +
  `bjKeyPanelAt()`; Minimoog editor uses them. Native test `keys_test.c` (`Bristol<synth>_keys`): new logic 5/5 PASS, porter's
  (`OLD=1`) FAIL 3/5 (25 notes held after one drag). ArpAxxe first changed too, reverted: the port uses `axxeApp`, whose keyboard is
  not a key panel (the test reported n/a; the edit would have latched every Axxe key). Other 38 panels: no key panel, re-press correct.
- `tmp/mm` (Minimoog + Axxe, tests on): GUI smoke PASS 108/108 bitmaps, minidaw PASS.

## 4. Tarball, P4.6 standalone apps (user: "pushed, make the tarball"; "yes add P4.6 standalone ... like LMW"; "Start the plan")
- v3c rebuilt (container, 40/40, ABI 40/40, IDs 40/40). `tools/pack-linux.sh` → `tmp/brisbane-u2404.tar.gz` (40 plugins, ID
  `modernise-103-g97921bc`, `install.sh` tested in a fake HOME). Old `tmp/brisbane-vst3-u2404.tar.gz` deleted.
- User asked whether the synths run standalone: native Bristol does; JUCE Standalone format added as P4.6 (Plan, Spec S-V17/S-V18,
  Tests T-V29..T-V31); plan reviewed in the sidebar; open questions taken by default (~/.local/bin + menu, QWERTY later, native as is).
- `common/BjStandaloneApp.cpp`, `common/BjContrast.h`; CMake `BRISBANE_FORMATS`, install rules, `.desktop` files.
  JUCE 7 has `autoOpenMidiDevices` (all inputs + hot-plug poll), off by default on desktop: switched on.
- Minimoog (`tmp/mm`): check-standalone PASS (default output via PipeWire, MIDI A at start, B hot-plugged, sound from both, silent
  before, clean SIGTERM). First run FAILED: another session's MIDI ports (`ams out`, `FakeKbd`) fed the app (test gotcha).
  `--contrast-report` PASS; screenshot: JUCE's yellow minimise button (~2:1) replaced by palette title buttons.
- User stopped me once mid-wait (no reason given); resumed on "Start the plan".
- User: "pushed, continue with the 40/40 tests". v3p3 full build with apps: rc=0, 40 bundles. Other session (LMW host tests) built
  and ran meanwhile. check-standalone.sh now records only the app's own PipeWire stream (node of the app's PID).
- Found: ALSA `default` = raw card on this VM (no pipewire-alsa) → app prefers the sound server's ALSA device (Findings).
  Minimoog PASS again (PulseAudio Sound Server, quiet -240, A/B -15.4 dBFS). v3p3 rebuilt for the 40/40 run.
- 40/40 (user: "wait for the build and run the 40/40 tests"): check-standalone 36/40 first; Mixer → SKIP, BassMaker/AKS sound
  without notes by design (QUIET_NA), Vox300 silent once then 12/12 PASS (flake G26) → 39 + SKIP. `--contrast-report` 40/40.
  T-V5 needed the apps/menu dirs: 7/7. VST3 GUI smoke 39 + Mixer SKIP (unchanged).
- v3c with apps (user: "go build v3c and make the tarball"; later "switch to -4 for the remaining (other sessions are currently not
  doing any work)": that run only resumed at -j4). rc=0, 40 bundles, ABI 40/40 (max GLIBC 2.39); apps max GLIBC 2.38, need
  libasound.so.2 (not in the minimal 24.04 runtime image; every desktop has it): install.sh/README mention it.
  `tmp/brisbane-u2404.tar.gz` (134 MB, 40 plugins + 40 apps, ID modernise-106-gf271616), install.sh tested in a fake HOME.

## 5. Crosscheck after P4.5 part + P4.6 (user: "do the crosscheck first", after a status request)
- Code matches S-V15..S-V18; v3c apps: 40/40 build ID, libasound + GLIBC 2.38; modnotice 0 of 606.
- Spec 0.16: S-V17 output = sound server's ALSA device (was "ALSA default"), install dirs, Windows plan; S-V15 drag = at most one key;
  S-V16 apps too; S-V12 apps need libasound. README, Plan P4.6.2, Tests T-V28, BjStandaloneApp.cpp header comment updated.
- New gaps G27 (S-V15 untested on 38 non-key-panel editors), G28 (saved device / menu contrast not automated).

## 6. P4.6.5 Windows apps (after /clear; user: "continue")
- Minimoog-only Windows build: apps failed to compile: JUCE 7.0.12 `juce_AudioSampleBuffer.h` uses `std::alignment_of_v`,
  `juce_StandardHeader.h` lacks `<type_traits>`, llvm-mingw libc++ does not include it transitively for the Standalone sources.
  Fix: `-include type_traits` on MinGW `_Standalone` targets only (a JUCE patch would rebuild every Linux module).
- Wine on Xvfb: exe imports only system DLLs + UCRT; panel drawn; Wine "PulseAudio Output" 48 kHz 480 samples; MIDI Through on,
  PipeWire ports "off" (Wine winmm cannot open them: Wine artefact); `xdotool windowclose` (X destroy) does not quit, a click on
  the own title bar's x does: exit 0.
- New `tools/check-standalone-win.sh` (T-V32). Full v3w build (40 + 40 apps) started at -j2.
- User: "wait for the build and run the 40/40 tests". v3w full build rc=0: 40 plugins + 40 apps. T-V32 40/40 + install PASS
  (all panels drawn; every app Wine "PulseAudio Output" 48 kHz). T-V20 first 8/9: the stage now holds the apps' `bin/*.exe`;
  check-vst3-win.sh allows them → 9/9 (Wine load 40/40, strip 457 → 333 MiB).
- User: "pushed, make the Windows zip". `tools/pack-win.sh` → `tmp/brisbane-win64.zip` (40 plugins + 40 apps, install.cmd,
  README, BUILD-ID, CRLF). install.cmd: admin (UAC via PowerShell), plugins → Common Files\VST3\Brisbane, apps → Program
  Files\Brisbane + Start menu, clears %TEMP%\bristol-*-brighton, `/uninstall`. Wine test (T-V33) found Wine's xcopy and quoted
  for-wildcard bugs → copy + pushd; then 40/40 installed byte-identical, uninstall clean. ID says dirty-f5f39f1: built before
  the d2eda14 commit, same code.

## 7. G16 bitmap extraction retry (after /clear; user: "continue")
- Waiting on the user's 24.04 / Windows tests; took G16 meanwhile. 40 editors: `if (extractedCount >= 0)` → cache only when
  the count equals the manifest size (sed, one line each, comment added). modnotice 0 of 606.
- New `tools/check-bitmap-retry.sh` (T-V34): mini-daw `--remote` (HTTP per command), read-only cache subdir for the first
  editor open, writable for the second. Needs `scan` before `instrument`. `tmp/mm`: Minimoog 108/108, ArpAxxe 96/96 PASS;
  Minimoog with the old editor code: FAIL 0/108 (control), then rebuilt with the fix.

## 8. G15 case-only twin bitmaps (user: "pushed, start G15")
- Twins: BassMaker (touchnlw/W), Bme700 + CS80 (touchnl g/o/r/w), Vox300 (voxm2/voxM2). Lowercase twin's extraction path →
  `<name>_lc.xpm` (manifests); libbrighton `xpmread()` tries `<name>_lc.xpm` first for an all-lowercase basename, under
  `BRISBANE_LC_TWINS` (brighton_compat.h, VST3 only). Uppercase names never try `_lc` (case-insensitive FS would match it).
- T-V22 checker: twin extraction paths FAIL (was WARN), `_lc` file checked against Bristol's original. 40/40, old manifest FAIL.
- New `check-lc-twins.sh` + `lc-twin-roots.py` (T-V35): teardown framebuffer from 4 roots; new == orig 4/4; merged control
  differs (BassMaker only with the uppercase image: its start panel shows only the lowercase twin).
- `tmp/mm` now has 6 synths (Minimoog, ArpAxxe + the 4 twin synths), built 32 min CPU. T-V15 6/6, T-V23 CYCLES=4 4/4.

## 9. Rebuild v3c + v3w, tarball + zip (user: "pushed, rebuild v3c and v3w and make the tarball and zip")
- v3c 22:13–23:25 (paused ~20 min with `podman pause` for another session's speed test, user asked; resumed on "continue the
  build"). v3w 2 min after it (no LTO, only the 40 editors + 4 manifests changed). Both build ID modernise-114-g10b1176.
- v3c: ABI 40/40 (max GLIBC 2.39), IDs 40/40, exports 40/40, build ID 40/40. Tarball `tmp/brisbane-u2404.tar.gz` (40 + 40),
  install.sh in a fake HOME: 40 bundles, 40 apps, 40 menu entries; uninstall leaves only update-desktop-database's mimeinfo.cache.
- v3w: T-V20 9/9, T-V32 40/40 + install. Under Wine (case-insensitive) the CS80 cache holds 8 distinct twin images (G15 live).
- `tools/pack-win.sh` → `tmp/brisbane-win64.zip`. T-V33 under Wine: install rc was 2 after a good install (last line
  `find "/pause"` no match) → install.cmd exits with its own rc (0/1). Repacked: install rc 0, 40 + 40 byte-identical,
  uninstall rc 0, both folders gone.
