# Bristol modernisation — Tests

Each test traces to Spec items. Result column updated as phases complete.
Scripts live in `project-brisbane/tools/`.

## Names and credits
- T-N1 [S-N4] `tools/modnotice.py --check` → 0 files need a notice. Result: PASS 2026-12-15 (126 files); after Phase 2b: PASS (316 files); after P3.1 incl. vst3-modern: PASS (396 files)
- T-N2 [S-N4] Top-level README.md, CREDITS, COPYING exist and name Nick Copeland and Retromelon's TOYZ. Result: PASS 2026-12-15

## Build (phase 1)
- T-B1 [S-B1, S-B2] `./configure && make` with default CFLAGS on gcc 15 → exit 0. Result: PASS 2026-12-14 (out-of-tree, JACK on)
- T-B2 [S-B3] Build log contains none of: implicit-int, implicit-function-declaration, incompatible-pointer-types, int-conversion, return-mismatch. Result: PASS 2026-12-14
- T-B3 [S-B4] Build with `-Wstrict-prototypes -Wold-style-definition` → 0 such warnings. Result: PASS 2026-12-15 (`tmp/tb3/make.log`); re-run after Phase 2b: PASS
- T-B4 [S-B5] Build with `-fno-common` (default) links; `nm` shows no duplicate data symbols across libs. Result: PASS (bufferInfo duplicate in libbristolaudio made static)
- T-B5 [S-B6] Build with `CFLAGS=-std=gnu17` → exit 0. Result: PASS; re-run after Phase 2b: PASS
- T-B6 [S-B7] Warning count ≤ baseline (P0.3). Result: PASS 233 ≤ 261
- T-B7 [S-B8] `autoreconf -fi && ./configure && make` → exit 0. Result: PASS (autoconf 2.72, automake 1.18.1)
- T-B8 [S-B9] Build with JACK headers hidden (`--disable-jack`) → exit 0. Result: PASS; re-run after Phase 2b: PASS
- T-B9 [S-B1] `make install DESTDIR=…` installs bristol, brighton, startBristol, libs, bitmaps, memory. Result: PASS after Makefile.am fix (out-of-tree install was broken)

## Code style (phase 2b)
- T-C1 [S-C1] `clang-format --dry-run` over all tracked .c/.h in the modern tree → 0 warnings; `operator=` (C++-mode damage) occurs 0 times. Result: PASS 2026-12-15
- T-C2 [S-C2] sha256 of all 222 `.o` from a `CFLAGS="-g0 -O2"` build before (ef4b6b0) and after the reformat → identical. Result: PASS 2026-12-15 (after P2b.2 fixes only `brighton.o` differs, as intended)
- T-C3 [S-C2, S-R8] Smoke test on the final Phase 2b build → 38/43, same as Phase 2. Result: PASS 2026-12-15 (`tmp/p2b.4/`, per-emulation results identical to P2.7)
- T-C4 [S-C3] `CC=clang` build → 0 errors. Result: PASS 2026-12-15 (120 warnings, nearly all unused-variable/-function; 4 suspects in Findings.md)
- T-C5 [S-C4] `.git-blame-ignore-revs` lists the 12 reformat commits; `mkdiff.sh -f` → 165 files changed (raw: 355). Result: PASS 2026-12-15
- T-C7 [S-C5, S-C2] `InsertBraces` adds only brace lines; `-g0` objects identical before/after for default, `--enable-jack-session`, `--disable-jack` and `-DBRISTOL_DBG -DDEBUG -DIOCTL_DBG` builds. Result: PASS 2026-12-15 (0 of 222/222/222/219 differ)
- T-C8 [S-C6] in `vst3-modern/`: `git ls-files '*.c' '*.h' '*.cpp' | xargs clang-format --dry-run` → 0 warnings; round 1 diff
  empty after stripping whitespace, round 2 diff adds only `{`/`}` lines; `modnotice.py --check` clean; full v3p3 build and
  the regression tests after each round. Result: PASS 2026-12-24/25 (rounds 1 and 2, Conversation-2026-12-24/25); again 0
  warnings at the 2026-12-25 crosscheck.
- T-C6 [S-B7] gcc 15 default build warnings ≤ Phase 2 (225). Result: PASS 156 (65 misleading-indentation gone after reformat, logged in `logs/p2b-misleading-indentation.log`)

## Runtime (phase 2)
- T-R1 [S-R1] `grep -r iatomic` in source → no hits; JACK build OK. Result: PASS
- T-R2 [S-R2] `--disable-jack-session` build: no `jack_session` symbols referenced, no deprecation warnings. Result: PASS (default = session off; `--enable-jack-session` still builds)
- T-R3 [S-R3, S-R4] With `ulimit -r 0`: engine logs one realtime-refused/rtkit message and keeps running. Result: PASS (one `realtime: <thread>: refused (...)` line per thread; engine, GUI and ports OK; smoke 5/5 in `tmp/smoke-p2.3`)
- T-R3b [S-R4] From a local desktop session (not SSH) with rtkit running: `ps -L -o tid,cls,rtprio` shows `RR` for audio/midi threads, log says `via rtkit`. Result: — (needs user, local session)
- T-R4 [S-R4] With rtprio allowed (bare metal, later): audio/MIDI threads show `FF` class in `ps -L`. Result: —
- T-R5 [S-R5] `pw-jack startBristol -mini -jack` → ports `bristol:out_left/out_right` appear (pw-link). Result: PASS
- T-R6 [S-R6] startBristol from build tree and from install prefix detects JACK; no "Illegal number". Result: PASS (no-JACK build-tree wrapper → "not compiled into bristol", rc=1)
- T-R7 [S-R7] `-alsa` without `-audiodev` opens `default`; `-audiodev` overrides. Result: PASS 2026-12-14 (`AUDIO=alsa smoke-all.sh … mini`: log `opening device default`; `ENGARGS="-audiodev plughw:0,0"` and `"-audiodev pulse"` also PASS; output `tmp/p2.5/`)
- T-R8 [S-R8] `tools/smoke-all.sh` headless runner over every emulation: engine+GUI alive, JACK ports registered, clean SIGINT exit. Result after phase 1: 38/43 PASS; FAIL ms20, cs80, granular, aks, mixer (no ports, identical in original build → Phase 7). Output `tmp/smoke-p1/`. Phase 2 final (2026-12-15, 02d80dc): 38/43, summary identical, `tmp/p2.7/`.
- T-R9 [S-R9] GUI started 3 s before engine still connects; with no engine and `BRIGHTON_CONNECT_TIMEOUT=2` GUI gives up in 2–6 s. Result: PASS 2026-12-15 (`tools/connect-wait.sh`, output `tmp/p2.6/`; smoke 5/5 mini b3 juno prophet dx)

## VST3 (phases 3–4)
- T-V1 [S-V1, S-V2] Top-level CMake configure+build, all 40 targets. Result: PASS 2026-12-15 (P3.1: 40 bundles, 0 errors, 864 warnings from JUCE's recommended flags, `logs/p3.1-warnings.txt`; each .so has `GetPluginFactory`, no missing libs, dlopen OK; FetchContent download path also checked: checkout at 4f43011b; P3.2 re-run: 40 bundles, 0 errors, `ldd -r` no undefined symbols)
- T-V2 [S-V3] Only one brighton static library target. Result: PASS 2026-12-15 (P3.2: `brisbane_brighton` + `brisbane_brighton_alloc`
  in `vst3-modern/brighton`; no `libbrighton`/`libbvg` source under `vst3-modern/synths`; per synth only panel + platform layer)
- T-V15 [S-V3, S-V10] `tools/gui-smoke-vst3.sh <builddir> <outdir>`: per plugin in mini-daw on Xvfb: scan, load, editor open/close twice,
  still loaded. Result: PASS 2026-12-15 (P3.1 build and P3.2 build both 39 PASS + Mixer SKIP, an effect; mini-daw loads instruments only; P3.3 build the same).
  `A+B[+C]` mode: plugins together in one mini-daw, editors open at once. Result: PASS 2026-12-15 (P3.3: 5 groups of 2-3 synths,
  Minimoog×2 and SID×2; audio not checked, that is T-V9)
  T-V15b [S-V13] same run: the plugin's cache holds one bitmap per manifest path (else the editor stays empty); `screen.png` kept
  per plugin for a look. Result: PASS 2026-12-16 (P4.1: `tmp/v3c` before the fix 35 PASS + Mixer SKIP + 4 FAIL = the G11 empty
  editors; `tmp/v3p3` after the fix those 4 + 5 others PASS, CS80 screenshot shows the panel). Screen colour count tried as the
  signal: 948 empty vs 1181 drawn, too close, reported only. Rebuilt `tmp/v3c` (after P4.1): 39 PASS + Mixer SKIP, the 4 with full bitmap count.
- T-V16 [S-V3] Native Bristol still builds and runs with the porter's fixes moved into the modern tree. Result: PASS 2026-12-15
  (0 errors, 156 warnings; smoke bassmaker, poly800, b3, mini PASS; granular fails as before, Phase 7)
- T-V3 [S-V4] `nm -D --defined-only` on each .so → only VST3/JUCE entry points. `tools/check-vst3-exports.sh <builddir>`: exactly
  GetPluginFactory, ModuleEntry, ModuleExit, and `ldd -r` without undefined symbols. Result: PASS 2026-12-15 (P3.3: 40/40; P3.2 build: 0/40)
- T-V18 [S-V12] `tools/check-vst3-abi.sh <builddir>`: highest symbol versions and NEEDED libraries per module within the S-V12 limits.
  Result: PASS 2026-12-16 (container build 40/40: max GLIBC_2.38, GLIBCXX_3.4.32; after P4.1 rebuild 40/40, max GLIBC_2.39 (patched JUCE), still within S-V12; host 26.04 build 0/40: GLIBC_2.43 `atan2f`, `sqrtf`). After P4.4 + G24 (2026-12-17): 40/40, max GLIBC_2.39
- T-V19 [S-V12] `tools/check-vst3-distros.sh <builddir> <outdir>`: `vst3load` (dlopen, ModuleEntry, factory, classes, ModuleExit) of every module
  in ubuntu:24.04, debian:13, fedora:44, fedora:45 containers with only the runtime libraries.
  Result: PASS 2026-12-16 (container build: 40/40 on Ubuntu 24.04.5/glibc 2.39, Debian 13/2.41, Fedora 44/2.43, Fedora 45/2.44;
  host 26.04 build on ubuntu:24.04 fails as the user saw). After P4.4 + G24 (2026-12-17): 40/40 on all 4
- T-V20 [S-V7, S-V6] `tools/check-vst3-win.sh <builddir> <outdir>` on a `build-vst3-win.sh` build: layout, PE32+ x86-64 DLL, imports only
  system DLLs + UCRT, exports exactly GetPluginFactory/InitDll/ExitDll, every module loads under Wine (`vst3load.exe`: LoadLibrary, InitDll,
  factory, classes, ExitDll; own WINEPREFIX), staged `cmake --install --prefix --strip` gives the same bundles in `<prefix>/vst3` and nothing
  else but the apps' `<prefix>/bin/*.exe` (G10: JUCE `EXCLUDE_FROM_ALL`). 2026-12-18 with apps (P4.6.5): 9/9. Plus T-V13 on the Windows build. Result: PASS 2026-12-16 (P3.6: 40 bundles, 0 errors; 9/9;
  30 distinct imports; Wine 10.0 loads 40/40; strip 457 → 333 MiB; T-V13 40/40). Not checked: editor and sound on real Windows (user, FL Studio). After P4.1 rebuild: 9/9, Wine 40/40, T-V13 40/40.
  After P4.4 + G24 (2026-12-17): 9/9, Wine 40/40. Wine loads only: no editor open, so G24 itself is untested on Windows (G25).
- T-V21 [S-V7, S-V2] JUCE patch (`cmake/PatchJuce.cmake`): applied once, re-configure is a no-op, unknown content stops configure; Linux build
  with the patched JUCE still builds and loads. Result: PASS 2026-12-16 (`cmake -P` on the pristine header: patched, 2nd run silent, altered text → error rc=1; `tmp/v3lin` Minimoog:
  0 errors, exports 1/1, vst3load OK)
- T-V17 [S-V4] `tools/check-vst3-coload.sh <builddir> A B`: A loaded RTLD_GLOBAL, then B RTLD_NOW; 0 symbols of B bound to A
  (LD_DEBUG=bindings). Result: PASS 2026-12-15 (P3.3: ring of 40 pairs, 0; P3.2 build Minimoog→SID: 462)
- T-V4 [S-V5] No `%TEMP%`/`_WIN32` path left untested on Linux; log file appears under `$XDG_CACHE_HOME` or `/tmp`-equivalent.
  Checked by `gui-smoke-vst3.sh`: one bitmap dir per plugin in `$HOME/.cache/brisbane` (`XDG=1`: in `$XDG_CACHE_HOME/brisbane`), nothing new
  named `bristol-*` in `$TMPDIR`/`/tmp`; DiagLog build (`-DBJ_ENABLE_LOG=ON`) writes its log there. Result: PASS 2026-12-15 (P3.4: 39 + Mixer SKIP;
  XDG run 3/3 incl. OB-Xa memory dir; Minimoog DiagLog `bristol-mini-log.txt` in the cache dir)
- T-V5 [S-V6] Bundle layout check; `cmake --install` to `~/.vst3`. `check-vst3-install.sh <builddir> <outdir>`: layout of the
  build tree; default dir `~/.vst3`; `DESTDIR` install gives the same 40 bundles and nothing else; `--strip` keeps the 3 exports;
  `-DBRISBANE_VST3_INSTALL_DIR=lib/vst3 --prefix` works. Then `VST3DIR=<stage>/~/.vst3 gui-smoke-vst3.sh` loads the stripped installed
  bundles. Result: PASS 2026-12-15 (P3.5: 6/6; smoke from stripped install: Minimoog, SID, OB-Xa, DX7, Minimoog+SID).
  The real `~/.vst3` was not touched. After P4.4 + G24 (v3c, 2026-12-17): 6/6.
  P4.6: also apps + menu entries: only VST3/app/menu dirs written, 40 apps in `BRISBANE_APP_INSTALL_DIR`, 40 `brisbane-*.desktop`
  with Exec = installed app. Result: 7/7 PASS 2026-12-18 (v3p3)
- T-V6 [S-V7] llvm-mingw cross build still produces x86_64-win bundles. Result: covered by T-V20 (layout check), PASS 2026-12-16
- T-V7 [S-V8] `tools/check-vst3-validator.sh <builddir> <outdir> [synth...]`: Steinberg validator (SDK 3.8.1) per plugin, each in
  `<outdir>/<synth>` (`XDG_CACHE_HOME`, `TMPDIR` there); a Windows build runs `validator.exe` under Wine (prefix in outdir). Build recipe in
  the script header (`tmp/vst3sdk-build`, `tmp/vst3sdk-win`). Result: PASS 2026-12-16 (P4.2). First run 0/40: all 46/47, "Programlist
  000->Program 000: has no name" (port returned an empty program name); fixed → `tmp/v3p3` 40/40 (47 tests), `tmp/v3w` 40/40 under Wine, `tmp/v3c` 40/40.
  Extensive (`VARGS=-e`, 537 tests) `tmp/v3p3`: 39/40 in 600 s, EmsSynthiAks timeout = audio-thread hang: matrix feedback drove the
  oscillator phase to inf/>2^24, `while (wtp >= 1024) wtp -= 1024` never ended (gdb). Bounded wrap in `aks_voice.cpp` → AKS 537/537 on
  v3p3, v3c and v3w (Wine); AKS audit test 130/130. Extensive on all 40 only for v3p3 (39 others PASS).
- T-V8 [S-V9] `tools/minidaw-vst3.sh <builddir> <outdir> [synth | A+B ...]` (helper `audiocheck.py`), mini-daw on Xvfb, no audio device:
  project with a MIDI take (4 single notes, then a chord), load, offline `export-audio` WAV, peak above -60 dBFS. Result: PASS 2026-12-17
  (P4.3, v3p3 and v3c: 39/39 + Mixer SKIP; Minimoog and DX7 renders bit-identical between v3p3 and v3c)
- T-V9 [S-V4] `minidaw-vst3.sh` with `A+B`: plugins on their own MIDI tracks in one run, stems export, every stem sounds. Result: PASS
  2026-12-17 (v3p3: all 39 instruments in 18 pairs + 1 triple, 19/19)
- T-V10 [S-V10] `minidaw-vst3.sh`: editor open/close 3×, render again ≈ first render (diff < 4.5 dB, larger of envelope and spectrum
  difference); "knob change": every APVTS parameter in the saved state halved (`audiocheck.py tweak`), reopened, render differs (> 4.5 dB) or
  is silent. Result: PASS 2026-12-17 (39/39; reopen diff 0.00 dB except Hammond B3; change min 6.4 dB Rhodes 73, silent after the change:
  Voyager, Voyager Blue Ice, CS-80; CrumarBitOne knob n/a: its sound state is `engineBlob`, loaded after the APVTS parameters, G19).
  Host automation itself is not tested: mini-daw has no parameter command (G19)
- T-V11 [S-V10] `minidaw-vst3.sh`: save, reopen in a new mini-daw run, render ≈ first render (< 4.5 dB). Result: PASS 2026-12-17 (39/39;
  0.00 dB except Hammond B3 2.7 dB: random source, G20)
- T-V12 [S-V11] `tools/run-audit-tests.sh <builddir> <outdir>` on a build with `-DBJ_BUILD_TESTS=ON`: every `*Tests` console app
  exits 0; nothing new in the source tree or `/tmp`. Result: PASS 2026-12-16 (P4.1, `tmp/v3p3`: 42/42 after fixes; first run 38/42,
  BassMaker, Bme700, VoxContinental300, YamahaCS80 BROKEN "bitmap symbols" = G11 cause; first run also left 32 panel dumps in
  the source tree, runner now runs each test in `<outdir>/<synth>`). G17 (2026-12-19): +2 Juno apps (BristolJunoVoiceTests: A4/A5
  saw pitch and level; BristolJunoHarnessTests: panel render, slider drag and key click reach the MIDI callback), 44 apps; Juno
  5/5 PASS. The `/tmp` check missed files written in the first ~0.1 s (virtiofs marker mtime from the host clock): fixed.
- T-V22 [S-V13] `tools/check-vst3-bitmaps.py`: per synth every manifest symbol is the JUCE BinaryData name of a stored file
  (juceaide rules emulated; checked equal to the generated `BinaryData.h` of all 40), no case-only twin files, stored files under
  their Bristol path equal Bristol 0.60.11; since G15 also: no case-only twin extraction paths (was a WARN), each `<name>_lc.xpm`
  equals Bristol's all-lowercase `<name>.xpm` that has a case twin. Result: PASS 2026-12-16 (40/40, 4 WARN: BassMaker, Bme700,
  VoxContinental300, YamahaCS80; before the fix those 4 FAIL). 2026-12-18 (G15): 40/40 PASS, 0 WARN; old BassMaker manifest FAILs
- T-V23 [S-V10] `tools/check-brighton-teardown.sh <builddir> <outdir>` on an ASan build with `-DBRISBANE_TEARDOWN_TEST=ON`: per synth
  `bjInitSynth`, `bjCreate`, `brightonRemoveInterface` (native, no JUCE); exit 0, no AddressSanitizer error. Leaks counted, not failed
  (`LEAKS=1`). Result: PASS 2026-12-17 (`tmp/v3asan`, 40/40 after fixes; first run 35/40 (harness lacked `bjInitSynth`), then BitOne
  global-buffer-overflow (write), HammondOrgan global-buffer-overflow (read), BitOne teardown heap-use-after-free; leaks 0.7–4.3 MB per teardown)
  Part B (2026-12-17): the harness closes with `bjDestroy` (editor path), pumps, and every reopened framebuffer must equal cycle 0
  (rc 3). Result: PASS 2026-12-17, `CYCLES=4` 40/40, 0 ASan errors; `LEAKS=1 CYCLES=3` 0 bytes leaked for all 40 (first runs: libbvg
  use-after-free, wrong palette, pot wobble, panel statics (OBXa, Jupiter8, Mixer), double-click timers (Granular), leaks; all fixed)
  G24 (2026-12-17, teardown-only ASan build `tmp/g24td`): `CYCLES=4` 40/40; `LEAKS=1 CYCLES=3` 0 leaks.
- T-V24 [S-V10, S-V9, S-V4] the P4.3/T-V15 mini-daw tests on an ASan build of all 40 plugins: `MINIDAW=tools/asan-minidaw.sh`
  (libasan preloaded into the unsanitized mini-daw, reports to `$ASAN_LOG_DIR`) with `minidaw-vst3.sh` and `gui-smoke-vst3.sh`, single
  and in groups. PASS = script PASS and no ASan report. Result: PASS 2026-12-17 (`tmp/v3asan`, RelWithDebInfo, mini-daw 1.4.0 879a37d):
  minidaw 39/39 + Mixer SKIP, GUI smoke 39/39 + SKIP, groups (`tmp/t-v24/groups.txt`, 18 pairs + 1 triple) 19/19 in both, 0 reports;
  control `ASAN_EXTRA=atexit=1:print_stats=1` writes one stats file per process
- T-V26 [S-V10] same synth twice in one mini-daw, both editors open at once, closed and reopened (`gui-smoke-vst3.sh A+A`,
  `minidaw-vst3.sh A+A`) on the ASan build; libbrighton's stdout shows one window create/remove per open/close of the shared window.
  Result: PASS 2026-12-17 (`tmp/v3asan`: Minimoog, BitOne, Jupiter8, DX7, OBXa, Arp2600 pairs 6/6 both scripts, 0 ASan reports, ASan
  active (25 stats files); pair: 4 editor opens, 2 creates, 2 removes). T-V24 rerun after part B: GUI 39/39 + SKIP, minidaw 39/39 + SKIP, 0 reports
- T-V27 [S-V15] native `Bristol<synth>_keys` (`vst3-modern/brighton/keys_test.c`, built with `-DBRISBANE_TEARDOWN_TEST=ON`, run
  with the synth source folder as bitmap root) for synths with a `BRIGHTON_KEY_PANEL` (only MoogMinimoog; others exit 4, n/a: their drags press no other key):
  the editor's mouse logic around injected events; click, same key twice, drag over all keys, drag released off the keyboard, drag
  back and forth. PASS = no note held after each gesture, at most one during a drag. `OLD=1` runs the porter's logic (must FAIL).
  Result: MoogMinimoog PASS 2026-12-18 (5/5; `OLD=1`: FAIL 3/5, drag left 25 notes on = the user's hang); ArpAxxe exit 4 (n/a)
  G27 (2026-12-19): the other editors too. Their keyboard area moved to `Source/BjKeyRegion.h` (`bjKeyboardArea()`, shared by
  PluginEditor.cpp and the test); their logic = re-press the first key on mouse-up. Keyboard panels found at run time (all
  devices are keys: `newkeys/` or `keys/` bitmaps). Per keyboard panel: click every key (no note held after, no key drawn
  down), same key twice, drag over all keys, drag released off the keyboard, drag back and forth (exactly 1 note during).
  Without a keyboard panel (Arp2600, EmsSynthiAks: one key button): the area's centre clicked twice. `OLD=1` = no re-press.
  Tool: `tools/check-mouse-keys.sh <builddir> <outdir> [synth...]` (new must PASS, OLD=1 must FAIL; only the `_keys` targets).
  Result 2026-12-19 (`tmp/keys`): 37 PASS, 3 n/a (BassMaker, HammondOrgan, Mixer: no keyboard); OLD=1 FAILs all 37.
  HammondB3: 12 preset keys per manual send no note and latch as in Bristol; the editor's area leaves them out (by design).
- T-V28 [S-V16] `strings <module> | grep BRISBANE_BUILD` shows the ID; `BRISBANE_BUILD_INFO=1` load prints it once, unset prints
  nothing; a second `cmake --build` with no change: "no work to do". Result: PASS 2026-12-18 (`tmp/mm`, MoogMinimoog); apps too:
  v3c 40/40 apps carry the line (crosscheck 2026-12-18)
- T-V29 [S-V17] each standalone app, no settings file, on Xvfb with the PipeWire session: opens the default output (log or
  `pw-dump` shows its stream), runs 5 s, SIGTERM → clean exit; records the sink: silent without input.
  Tool: `tools/check-standalone.sh <builddir> <outdir> [synth...]` (T-V29 + T-V30 in one run; `tools/midisrc.c` = MIDI source).
  Result: MoogMinimoog PASS 2026-12-18 (`tmp/mm`: ALSA "PulseAudio Sound Server"/"Default ALSA Output" 48 kHz, quiet -240 dBFS,
  A -15.4, B -15.4, exit 0, settings written). Only the app's own PipeWire stream is recorded (node of its PID).
  All 40 2026-12-18 (`tmp/v3p3`, 14f182a): 39 PASS + Mixer SKIP (not an instrument) after the run's first pass gave 36/40:
  BassMaker (sequencer runs from start) and EmsSynthiAks (drones) sound without notes = expected (`QUIET_NA`; their A/B sound
  check proves little, the MIDI-open checks still count); VoxContinental300 silent once, then 12/12 PASS alone (G26, closed 2026-12-19: test race, see below).
  Every app chose "PulseAudio Sound Server" 48 kHz, 512 samples
  G26 (2026-12-19): JUCE's device scan opens and closes a probe stream before the real one; the script sometimes recorded
  the probe node → digital silence (reproduced 1/16, VoxContinental). Script now waits for the app's `audio` log line and
  records the newest output stream of the PID; `nodes.txt` per synth lists the app's nodes. Vox pair 20/20 PASS after the fix.
  All 40 2026-12-19 (`tmp/v3p3`, be211b8): 39 PASS + Mixer SKIP in one pass, recorded node = app node 40/40
- T-V30 [S-V17] MIDI: a virtual MIDI port (ALSA seq / PipeWire) present at start and one created after start (hot-plug) both
  get opened; notes sent to each → the recorded sink is not silent. Result: MoogMinimoog PASS 2026-12-18 (with T-V29). Gotcha: the app
  opens every MIDI input, also other programs' (`ams out`, another session's `FakeKbd`): run on a quiet machine
- T-V31 [S-V18] contrast: every colour pair of the standalone frame, menu and settings dialog ≥ 4.5:1 (AA), ≥ 7:1 (AAA),
  21:1 (Max), ≥ custom; preset from the config file and from the menu; panel pixels unchanged. Tool: `<app> --contrast-report`
  (exit 0 = all pairs pass). Result: 40/40 apps PASS 2026-12-18 (v3p3). Minimoog details: AA grey #767676 4.54:1, AAA #595959 7.00:1, Max 21:1, custom 10 →
  #424242 10.05:1); config `contrast = AAA` read; screenshot: white frame, black text and title buttons (JUCE's yellow minimise
  button, ~2:1, replaced), menu highlight #767676 with white text. Menu change: by hand
- T-V32 [S-V17, S-V7] Windows apps (`build-vst3-win.sh` build) under Wine on Xvfb: PE32+ exe, imports only system DLLs + UCRT, build ID
  `target=Windows-x86_64`; no settings → window titled with the product name, an audio output opens, no crash; the title bar's x
  closes it, exit code 0 within 20 s; `cmake --install --component app` stages exactly `bin/<product>.exe` per synth.
  MIDI not checked (Wine maps only some ALSA ports to winmm; T-V30 covers it on Linux). Tool: `tools/check-standalone-win.sh`.
  Result: MoogMinimoog by hand 2026-12-18 (`tmp/v3w`): panel drawn, Wine "PulseAudio Output" 48 kHz, MIDI Through opened, x → rc 0
  All 40 2026-12-18 (`tmp/v3w`, f5f39f1 + fix): 40/40 PASS + install PASS (40 apps in bin/); Mixer opens an output too;
  every app: Windows Audio "PulseAudio Output" 48 kHz 480 samples; all screenshots show the panel
- T-V33 [S-V6, S-V17] `tools/pack-win.sh` zip: `install.cmd` under Wine installs 40 bundles (one module file each, byte-identical)
  in `%CommonProgramFiles%\VST3\Brisbane` and 40 apps in `%ProgramFiles%\Brisbane`, removes `%TEMP%\bristol-*-brighton`;
  `/uninstall` leaves neither folder. Start menu shortcuts (PowerShell) and the UAC prompt: real Windows only (user).
  Result: PASS 2026-12-18 by hand (Wine). Wine gotchas: its xcopy rejects quoted paths, its for does not expand a quoted absolute
  wildcard: install.cmd uses copy and pushd + relative wildcards.
  2026-12-18 night (10b1176 build, G15/G16): PASS 40 + 40 byte-identical, uninstall clean; install.cmd now exits 0 on success
  and 1 on failure (before: the closing `find "/pause"` set exit code 1/2 even after a good install)
  2026-12-19 (5cb7f51 build, G27/G28): PASS fresh Wine prefix, install rc 0, 40 + 40 byte-identical, cache removed, uninstall
  rc 0, both folders gone
- T-V34 [S-V13] (G16) a failed bitmap extraction is retried on the next editor open in the same host process:
  `tools/check-bitmap-retry.sh <builddir> <outdir> [synth...]` (mini-daw `--remote` on Xvfb): the synth's cache dir read-only
  at the first editor open (0 files, host lives), writable before the second open (full manifest on disk).
  Result: PASS 2026-12-18 `tmp/mm` MoogMinimoog 108/108, ArpAxxe 96/96; negative control (code before the fix) FAIL 0/108
- T-V35 [S-V13, S-V7] (G15) case-only twins draw as in Bristol: `tools/check-lc-twins.sh <builddir> <outdir> [synth...]` (teardown
  binaries, `-DBRISBANE_TEARDOWN_TEST=ON`; default = synths with `_lc` entries). Four bitmap roots from the manifest
  (`lc-twin-roots.py`): new (plugin extraction, `_lc` names) must draw the same framebuffer as orig (Bristol layout); mergedL/U
  (one image under both twin names, as the old extraction on Windows/macOS) at least one must differ (control).
  Result: PASS 2026-12-18 `tmp/mm` BassMaker, Bme700, VoxContinental300, YamahaCS80 (BassMaker's start panel shows only the
  lowercase twin: mergedL equal, mergedU differs). Real Windows look: user (G12). Also T-V15 6/6, T-V23 CYCLES=4 4/4 on `tmp/mm`
- T-V36 [S-V17] (G28) saved output device, per app on Xvfb with a private HOME whose `~/.asoundrc` adds "Brisbane test output"
  (null PCM with a hint) and makes ALSA `default` a null PCM: run 1 without settings opens the preferred output P and saves
  it; settings naming "Brisbane test output" → that device opens (saved wins); settings naming a missing device → P again.
  Tool: `tools/check-standalone-settings.sh <builddir> <outdir> [synth...]` (with T-V37). Control: the P4.6 app (JUCE's
  fallback, ALSA `default`) FAILs the missing-device step. Result: see T-V37
- T-V37 [S-V18] (G28) contrast from the Options menu (since S-V21 on Linux: the header's Contrast button, its centre from
  the BRISBANE_EDITOR line, keys Down = AA …, Return; highlight strip 30x6 right of the first row's text; was JUCE's
  Options: Down ×5 = Contrast, Right, …, Return): AAA, Max, Custom
  10 (click into the dialog's field, type, Return). Each: stderr `contrast <name>`, `standalone.conf` `contrast = <name>`,
  the reopened menu's highlighted Contrast row (50×10 strip) entirely in that preset's grey from `--contrast-report`
  (AAA #595959, Max #000000, 10 #424242); restart reads 10.00. Result: MoogMinimoog PASS 2026-12-19 (`tmp/mm`, G28 fix);
  P4.6 app (v3p3 be211b8): FAIL missing-device (control), conf had CRLF. All 40 PASS 2026-12-19 (v3p3 rebuilt with the G28
  fix, ID modernise-116-ge652c73-dirty; T-V36 + T-V37, P = "PulseAudio Sound Server"); T-V29 same build: 39 + Mixer SKIP
- T-V38 [S-V8] (G18) bounded phase wrap: `tools/check-bjwrap.cpp` (build line in its header) tests `vst3-modern/common/BjWrap.h`:
  bit-identical to the old `while` loops for x in [-n, 2n) (2M values, n = 1024, 4096, 1000, 3), inf/NaN/±1e30/±(2^24 + n)/±FLT_MAX
  land in [0, n), far values give x mod n. Plus: renders of the 7 affected instruments (mini-daw, AUTOMATE=0) byte-identical before
  and after; T-V12 audit for the 8 synths. Result: PASS 2026-12-19 (12/12; 28 WAVs identical; audit 8/8).
- T-V25 [S-V14] `minidaw-vst3.sh` run 4 (mini-daw 1.4.0+, `AUTOMATE`): saved project, every visible writable non-zero parameter
  halved with `param` (from run 2's `params 1`, `audiocheck.py paramscript`; JUCE "MIDI CC" proxies skipped), render r5 differs from
  r3 (> 4.5 dB) or is silent. Result: PASS 2026-12-17 (v3p3 rebuilt with the P4.4 fixes, mini-daw 879a37d: 39/39 + Mixer SKIP, min
  6.40 dB, silent: MoogVoyager, MoogVoyagerBlueIce, YamahaCS80; first BitOne 0.00 dB = bug, fixed; BitOne run-3 knob check now on too)
- T-V13 [S-N3] `tools/check-vst3-ids.sh <builddir>`: every bundle keeps the port's product name, PLUGIN_CODE and manufacturer code `RtTo`. Result: PASS 2026-12-15 (40/40; again after P3.2; v3c after P4.4 + G24 2026-12-17: 40/40)
- T-V14 [S-V2] `build-vst3.sh` refuses a JUCE copy not at commit 4f43011b; top-level CMake pins the same commit. Result: PASS 2026-12-15 (fake repo → "JUCE at …, expected 4f43011b", rc=2, no build dir)
- T-V39 [S-V19] (P4.7) Simple view per synth on Xvfb (mini-daw, config `view = simple`): editor opens and closes, one
  control per host parameter (report on stderr with `BRISBANE_SIMPLE_REPORT=1`: params, faders, toggles, choices, sections),
  screenshot not empty; all 40. Tool: `tools/check-simple-view.sh <builddir> <outdir> [synth...]` (T-V39..T-V41 in one run;
  Mixer = Classic only, must open Classic despite the config). Result: 40/40 PASS 2026-12-20 (v3p3; largest: BassMaker 532,
  CrumarBitOne 407, EmsSynthiAks 319 controls; Minimoog 26 faders + 16 toggles, 8 sections).
- T-V40 [S-V19, S-V10] (P4.7) view switch: Classic → Simple → Classic several times in one editor (xdotool on the header
  switch), no crash, Brighton panel draws again (screenshot), the view is saved in the state and restored on reopen.
  Result: 40/40 PASS 2026-12-20 (3 cycles each, Classic screenshots ≥ 200 colours, reopen = Classic: state wins over config).
- T-V41 [S-V19, S-V18] (P4.7) colours: every colour pair the Simple view draws reaches the preset ratio (AA, AAA, Max,
  custom 10), unit test on the palette; a fader moved in the Simple view changes the host parameter (selftest
  `BRISBANE_SIMPLE_SELFTEST=1`: each control set to min/max, parameter read back, restored). Result 2026-12-20: selftest
  40/40 PASS (every view open). Colours: the Simple view draws only palette pairs (text/bg, accent/bg; fader cap has a 1px bg
  edge, so cap-on-track needs no ratio), covered by T-V31 `--contrast-report` (Minimoog rc 0; T-V36 40/40 uses it too).
  G30 (2026-12-24): the selftest also requires every control to want keyboard focus (`NOFOCUS <name>`) and Up on a fader
  at its minimum to raise the parameter (`NOKEY <name>`). Minimoog PASS (v3p3); all 40 with the next full v3p3 run.
  No separate palette unit test.
- T-V42 [S-V19] (P4.7) names: `check-simple-view.sh` reads `names-2line`, `names-small` (below 12 pt), `names-cut` from the
  BRISBANE_SIMPLE line; cut names listed in `<outdir>/cut-names.txt`; more than MAXCUT (0) cut = FAIL. Result: 40/40 PASS
  2026-12-20 (v3p3): 3668 names, 1056 on two lines, 12 below 12 pt, 0 cut. First run: 15 cut in 7 synths (hyphenated and
  camelCase names) → splits at '-', '/', camelCase, short forms. Wait for a view switch raised to 30 s (Memorymoog once
  needed more than 15 s on a busy host).
- T-V43 [S-V19] (P4.7) sections and placeholders: the BRISBANE_SIMPLE line also gives `hidden` (placeholders left out),
  `largest` (controls in the largest module) and `layers`; `check-simple-view.sh` lists them. Expect BassMaker hidden=130
  (128 step pads + Control Pad1/Pad2), 64 step modules, largest ≤ 40 everywhere; DX7 hidden=25 (18 spares, 7 pictures);
  CS80 layers=2 (CH-I, CH-II); params + hidden = host parameter count.
- T-V44 [S-V19] (P4.7) module classifier: `tools/check-bjmodules.cpp` (build line in its header) runs built-in cases
  (CS80, Prophet-10, Jupiter-8 ids, DX7 OP, envelopes, FX, sequencer, placeholders): exit 0 = PASS. With name files (one
  name per line, e.g. from mini-daw `params`) it prints layers and modules for review. 2026-12-21: PASS; all 38 instrument
  name lists reviewed (largest module 39, Arp2600).
- T-V45 [S-V19] (P4.7) on-screen keyboard: `check-simple-view.sh` reads `keyboards` (1, or 2 for HammondB3,
  VoxContinental300, SequentialProphet10) and needs `BRISBANE_KEYS … PASS`: under SELFTEST the editor plays one note per
  manual through the keyboard state; after 1.5 s processBlock must have seen them (needs the app's audio device running).
  Contrast of the new pairs (module tints, gap): T-V31 `--contrast-report`. 2026-12-21 v3p3: T-V39..T-V45 39/40 (Bme700
  one cut name → leading "Opts" dropped, then PASS on tmp/mm), 3347 controls, largest module 39; HammondB3, Vox300,
  Prophet-10 keyboards=2; CS80, OBXa, Jupiter-8, Prophet-10, B3, Vox300 layers=2, DX7 6; contrast report all ok.
- T-V46 [S-V19] (P4.7) presets: `tools/check-presets.sh <builddir> <outdir> [synth...]`: app in Classic with
  BRISBANE_PRESET_SELFTEST=1 loads every memory through the panel (Brighton loadMemory) and through the preset list;
  every mapped parameter must agree (BRISBANE_PRESETS PASS, differences as BRISBANE_PRESET_DIFF); then in Simple the
  preset box lists them (count > 0). Pilot MoogMinimoog: first run 60/62 memories differed (stepped controls keep
  0..5 positions) → conversion through the parameter range; then 62/62 equal. v3p3 2026-12-21: 14/34 PASS (ArpAxxe,
  CrumarTrilogy, Juno, KorgMonoPoly, Minimoog, VoyagerBlueIce, Voyager, Prophet52, Mg1, RhodesBassPiano, RhodesStage73,
  ProOne, Prophet5 — and KorgPoly800 with 0 mapped, now a FAIL); 20 FAIL (Findings "Memory loads on multi-panel
  synths"). The box is on only where T-V46 passes. Regression on the same build: IDs/exports 40/40, T-V39..T-V45 40/40,
  T-V15 39 + Mixer SKIP, T-V29 39 + SKIP, T-V36/37 40/40, T-V12 44/44, mini-daw Minimoog/CS80/B3 PASS, T-V44 PASS,
  T-V31 all ok.
  Run 2 (2026-12-21, bj_memory.c walk in Classic loadMemory and in the list, all 34 boxes on for the run): 14 PASS
  (the 13 above + KorgPoly800, 3 mapped), 20 FAIL (same synths as before; Arp2600 lists no memories). Boxes on for the
  14. Output tmp/t-v46m. After the relink: T-V46 14/14 on the default set (tmp/t-v46on).
  Run 3 (2026-12-21 evening, per-synth fixes: Roadrunner layout, poll after the panel load, Obx/Polysix Load-button
  replays, MISSING guard): 29 of 34 PASS, boxes on; off: ArpOdyssey, ArpSolinaStringEnsemble, OberheimObxa, SID,
  YamahaCS80.
  Later the same night: ArpOdyssey (processor fix), ArpSolinaStringEnsemble (Load layout), SID (deterministic Poly-1
  load) PASS: 32 of 34 on; off: OberheimObxa (two-layer loader needed), YamahaCS80. Package build adbc66c
  (2026-12-22): v3c ABI/IDs/exports 40/40, tarball install PASS; v3w T-V20 9/9, T-V32 41/41, T-V33 PASS.
  Package build 2b6d5ce (2026-12-22): presets on all 39 synths with memories; v3c ABI/IDs/exports 40/40, tarball
  install PASS; v3w T-V20 9/9, T-V32 41/41, T-V33 PASS.
- T-V47 [S-V20] (P4.7) Schematic view: `tools/check-schematic-view.sh <builddir> <outdir> [synth...]`: app on Xvfb with
  `view = schematic` and BRISBANE_SIMPLE_SELFTEST=1. Synth with a diagram: opens in Schematic; BRISBANE_SCHEMATIC
  problems=0 (diagram vs parameter ids and Simple view modules, no overlapping blocks, an output block; per edge and
  condition, with the edge's other conditions made to hold, the parameter at 0, 1 and the condition's own value turns
  the edge on and off, so the middle of a 3-way switch counts; also 0.5, the middle of the range, for a window such as > 0 and < 1); layered diagram: each layer button is clicked
  (BRISBANE_SCHEMATIC_LAYERS, screenshot `schematic-<layer>.png`) and that layer's blocks are clicked;
  every block that names a module is clicked: BRISBANE_SCHEMATIC_OPEN PASS (Simple view on that module), the Schematic
  button brings the drawing back; restart: the saved view wins. Synth without a diagram: no Schematic button
  (schematic=-1,-1), opens in Classic. Pilot 2026-12-23: MoogMinimoog PASS (12 blocks, 23 edges, 21 conditions, opened
  12/12, reopen schematic); MoogSonicSix (no diagram) PASS.
- T-V48 [S-V20] (P4.7) schematic model: `g++ -std=c++17 -O1 -Wall -Wextra -I vst3-modern/common
  project-brisbane/tools/check-schematic.cpp -o tmp/check-schematic && tmp/check-schematic`: conditions, edge on/off,
  used blocks to a fixed point (chain, branch into a block without output, cycle), solid lines, and every kind of
  problem check() reports; layers: overlap across layers allowed, same-layer overlap found, a layer line naming a
  shared module accepted; a shared block opening a layer (openLayer), a line drawn only while on (onlyWhenOn).
  2026-12-23: 23/23 PASS; with layers 25/25 PASS; with openLayer/onlyWhenOn 28/28 PASS.
- Result 2026-12-23 (v3p3 full rebuild): T-V47 40/40 PASS; T-V39..T-V45 regression 40/40 PASS.
- Result 2026-12-23 (batch 1, v3p3 full rebuild): T-V47 40/40 PASS (22 diagrams, layered Prophet-10 28/28, Jupiter-8
  32/32, OB-Xa 22/22, CS-80 28/28, Bit One 24/24 opened); T-V39..T-V45 40/40 PASS; T-V48 25/25 PASS.
- Result 2026-12-23 (organs, DX7/matrix, label/title placement; v3p3 full rebuild): T-V47 40/40 PASS (ARP 2600 19/19,
  Hammond B3 22/22 opened; one run had MoogMemorymoog FAIL "reopen=simple": the click back to Schematic missed after
  the window moved, rerun PASS: test timing, not the view); T-V39..T-V45 40/40 PASS; T-V48 28/28 PASS.
- Result 2026-12-23 (SID, Granular, BassMaker: 39 diagrams, same build): T-V47 SID 14/14, Granular 10/10, BassMaker 8/8
  opened, Mixer no-diagram PASS (opens Classic).
- T-V49..T-V52 [S-V21] (P4.7) tool: `tools/check-window-view.sh <builddir> <outdir> [synth...]` (Xvfb + xfwm4 + a dock
  window `tools/strutwin.c` reserving STRUT=40 px at the bottom, like an XFCE panel; work area 0 0 1920 1160). Per synth
  with `view = simple`: T-V49 maximised (`_NET_WM_STATE_MAXIMIZED_*`), reparented (native frame), client area = work-area
  width, from under the frame title to the work area's bottom; Classic not maximised and narrower; Simple again
  maximised. T-V50 Options → Down, Return → "Audio/MIDI Settings" window. T-V51 `size=compact` default, size button →
  `size=normal` with a larger `width`, restart keeps normal. T-V52 `onoff`, toggles + faders + choices = params.
  Mixer: Classic not maximised, Options works. Screenshots simple-compact.png, simple-normal.png, options.png.
  First run 2026-12-23 (Minimoog only, v3p3 partial build): PASS (fill [0 37 1920 1123], Classic 700x430, compact
  width 2588 / normal 3070, reopen normal). T-V37 via the header: PASS (Minimoog).
  Result 2026-12-24 (v3p3 full rebuild): 40/40 PASS (fill [0 37 1920 1123] for all 39 with a Simple view, Classic
  not maximised and narrower, Options dialog 40/40, reopen normal 39/39; onoff 136 of 448 toggles; names cut 0 in
  Compact and Normal). Earlier runs the same day: 15/40, then 29/40 → fixes: _NET_WM_STATE remove/add sent directly,
  maximise asked again while the window does not cover the work area, announce waits for that (WindowHooks::windowBusy),
  Classic at least header width (Rhodes Bass Piano 290 px panel overlapped the buttons). Same build: T-V39..T-V45 40/40
  (after short forms Amount/Tracking/Duration/Scatter/Bandpass: 3 names cut in Compact before), T-V47 40/40, T-V36/T-V37
  40/40, T-V31 contrast report 40/40 (On button pair 21:1), T-V48 PASS.
- T-V49 [S-V21] (P4.7) work area and frame: standalone on Xvfb + xfwm4 (with a fake panel reserving a strut, or the
  `_NET_WORKAREA` xfwm4 sets): Simple / Schematic open maximised to the work area (window geometry = work area,
  `_NET_WM_STATE_MAXIMIZED_*` set), Classic opens at panel size + header; switch Simple → Classic → Simple follows;
  native frame (window has a WM frame parent). PASS 40/40 2026-12-24 (tool above).
- T-V50 [S-V21] (P4.7) header Options (Linux): `BRISBANE_EDITOR` line gives the Options and Contrast button centres;
  check-standalone-settings.sh T-V37 drives Contrast through the header (was JUCE's Options); Options opens the
  Audio/MIDI Settings dialog (window name). PASS 40/40 2026-12-24.
- T-V51 [S-V21] (P4.7) Normal / Compact: `BRISBANE_SIMPLE ... size=compact|normal width=` (preferred width); compact
  default; Compact narrower than Normal for every synth; switch saved (reopen keeps it); names-cut no worse than
  Normal + a few (report). PASS 40/40 2026-12-24 (cut 0 both sizes).
- T-V52 [S-V21] (P4.7) On/Off: `BRISBANE_SIMPLE` `toggles` counts bool + 0/1 parameters, faders fewer by the 0/1 count;
  selftest (T-V41) moves each button to both ends; contrast report covers the On/Off pairs. PASS 40/40 2026-12-24.
- T-V53 [S-V19] (P4.7) Bit One names: `check-simple-view.sh … CrumarBitOne`: `BRISBANE_SIMPLE` params=269 hidden=138
  (Unused + Reserved, both layers; a missing name would be a null pointer = crash at load); mini-daw `params` names
  through `tmp/check-bjmodules <names>`: no stray "VCO"/"MOD" module; T-V47 (Bit One: every block opens its module, problems 0), T-V39..T-V45, T-V46,
  T-V49..T-V52, mini-daw (state reopen by id) PASS. PASS 2026-12-24 (v3p3, Bit One only).
- T-V54 [S-V19] (P4.7) module order: large OTHER families (8+ modules, same first word and word count: BassMaker
  "Page A Step n", Synthi "Pin X") after the other modules. `tmp/check-bjmodules` built-in "family order" case (FAILs on
  the old classifier); name lists of all synths: only BassMaker and EmsSynthiAks change. T-V39..T-V45 + T-V47 on both
  PASS 2026-12-24 (v3p3); screenshots: globals (Speed, Direction, Page A..D, Cont / Joystick, Monitor) first.
- T-V55 [S-V19, G32] Bit One value text: every one of the 400 address parameters shows Bristol's entry display value
  (float32 int(min + v·(max−min+1)) clamped; B1_INACTIVE 0). `tools/check-bitone-text.py <minidaw run2.report.txt>`
  (from `minidaw-vst3.sh <builddir> <outdir> CrumarBitOne`, AUTOMATE=1 default). PASS 2026-12-24 (v3p3: seen=400 bad=0;
  mini-daw PASS, T-V39..T-V45 PASS, Simple screenshot integers e.g. LFO-1 Frequency 13, Gain 10).
- T-V56 [S-V22, G29] Brighton at other sizes, native (no JUCE): `tools/check-render-scale.sh <builddir> <outdir>
  [synth...]` runs `<synth>_render <bitmap root> <outdir> [scale...]` (vst3-modern/brighton/render_test.c; built with
  `-DBRISBANE_TEARDOWN_TEST=ON`). Per scale (default 1 1.5 2 3; env SCALES): `bjResize`, framebuffer and Brighton window
  = asked size, re-render time, no control's value changed by the resize (output-only devices skipped: a flashing
  LED toggles its phase per redraw), `render-<scale>.ppm` (PNG=1: PNG); then up to 6 rotaries (those Brighton's
  locator finds at the centre of their hit box) are pressed there (the press must select the device) and dragged to
  the same scaled offset: same value at every scale (±0.03). ASan: the same in a builddir with
  `-fsanitize=address` (tmp/g29/asan), `ASAN_OPTIONS=detect_leaks=1`, SCALES "1 0.5 0.75 1.25 1.5 2 2.5 3 3.33 4 1".
  - 2026-12-26 MoogVoyager (step 0): PASS, 2x 45 ms, 3x 106 ms; `BRISBANE_AA=1|3|5` also PASS, 3x 113..202 ms.
  - 2026-12-26 rollout, 40 synths: first runs found (a) test faults: clicks outside the device (location box larger
    than the device: a miss at 1x was the reference) → hit-box centre + press must select; overlapped devices → only
    those the locator finds; (b) Bristol heap overflows at other sizes: `brightonStretch` (CS80 at 3x: panel edge one
    row outside the canvas), `brightonRenderShadow` (sliders: runaway `x != end` loops, writes outside the window;
    6 synths under ASan) → fixed in libbrighton; (c) KorgMs20 backend: programmer-display press rectangle in native
    pixels → scaled. Then: tmp/keys 40/40 PASS (3x 33..385 ms; ArpAxxe, ArpOdyssey, VoxContinental have no rotary:
    sizes only); ASan 10 sizes 40/40 PASS, no ASan/LSan report.
  - 2026-12-26 crosscheck: value check added (first run: BassMaker LED flash phase → output devices skipped); 40/40,
    0 changed values; 3x re-render on a quiet host 23..262 ms, median 118 ms, 10 of 40 over 150 ms.
- T-V57 [S-V22, G29] Classic view follows window resizes: `tools/check-classic-scale.sh <builddir> <outdir> [synth...]`
  (Xvfb 4000x3200 + xfwm4; standalone app, view classic; 1x, 2x, 3x, back to 2x of the panel (native size from
  BrightonBridge.h), fixed part above it (header; Mixer has one more strip) unchanged; each
  screenshot after 1.5 s must show the header's Options button at the right edge and have the asked size; `HIDPI=1`:
  display scale 2 via GSettings keyfile backend, 2x and back to 1x; `RUNS=n`). Negative control (same check, ad hoc
  script tmp/g29/gui.sh, before the JUCE patch): stale picture after the shrink in 3 of 12 runs (old build 0 of 8).
  PASS 2026-12-26 MoogVoyager (v3p3, JUCE patch 2): RUNS=6 6/6, HIDPI=1 RUNS=2 2/2; ad hoc 16/16 + 8/8 after the patch.
  2026-12-26 rollout, 40 synths (full v3p3 rebuild): 40/40 PASS (first run: 38, the 2 FAILs were test faults:
  Mixer's 3x is taller than the old screen and its fixed part is 60 px; RhodesBassPiano's panel, 290 px, is narrower
  than the header minimum, 492, so window width x f overshot the 3x cap; test fixed). HIDPI=1: 39/40; HammondOrgan
  FAIL: its window opens at scale 1 (808x289) where all others open at 2 (header 30 px, so the button check misses
  and reports "stale"); resizing works. Not caused by G29 (no Hammond-specific editor code); open, Plan G29.
  Fixed 2026-12-26 (crosscheck): Hammond's plugin target had `JUCE_USE_XRANDR=0` (porter's, test-target flags on the
  main target) → removed: HIDPI RUNS=3 3/3 (first 1616x578), 1x RUNS=2 2/2; Hammond simple, schematic, presets, window
  view, GUI smoke, standalone, mini-daw PASS.
- T-V58 [S-V23, G39] Classic size remembered: `tools/check-classic-size.sh <builddir> <outdir> [synth...]` (Xvfb
  1920x1200 + xfwm4 + 40 px dock, standalone, view classic, helper `wmmax.c`): run 1 opens maximised (client = work
  area), window manager restore + `xdotool windowsize` 1000x640 gives S1; run 2 opens at S1 (± 4 px), not maximised,
  then maximised; run 3 opens maximised, restore gives S1; SIGTERM exit 0 each run. Plugin side (first open fits the
  screen, saved size per instance): mini-daw by hand. Run 3 also switches Simple → Classic while maximised: Classic
  comes back maximised. Result 2026-12-27 MoogVoyager (v3p3): PASS max 1920x1123, S1 1000x640 kept, restore 1000x640;
  T-V15 screen.png: plugin editor first open 1720x1060 (fits 90 % x 85 % of 1920x1200).
  Full suite 2026-12-27 (0c2c972, tmp/g39): 38/40, Mixer (timing; rerun PASS), RhodesBassPiano (window kept JUCE's
  frame size 878x664; small panel could not fill a maximised window): fixed; subset MoogVoyager, Mixer,
  MoogMinimoog, HammondB3, YamahaDX7, RhodesBassPiano 6/6, T-V57 6/6, T-V49..T-V52 6/6 (tmp/g39/sub).
- T-V61 [S-V23, G39] Classic size on Windows: `tools/check-classic-size-win.sh <builddir> <outdir> [synth...]` (Wine,
  Xvfb 1920x1200 + xfwm4, JUCE's title bar; env DISP for shards): run 1 opens full, maximise button restores, corner
  dragged = S1; run 2 opens at S1, button fills; run 3 opens full, Simple and back stays full, button gives S1
  centred. The test waits for an invisible full-screen window of Wine's explorer.exe that takes the clicks for some
  seconds after a quick start (`wine-overlay=n`). Before the fix 3/3 FAIL (button did nothing on a first start).
  Result 2026-12-28 (d7c184e, tmp/v3w): 40/40; T-V32 the same day 40/40 + install.
  Linux at d7c184e (v3p3 apps): T-V58 39/40 (EmsSynthiAks run 3, 4/6 on repeats, see Plan), window view 40 PASS of 40.
- T-V59 [S-V24, G40] layout model unit test: `g++ -std=c++17 -O1 -Wall -Wextra -I vst3-modern/common
  project-brisbane/tools/check-layout.cpp -o tmp/check-layout`, then `tmp/check-layout`: escaping, order text, applying
  a saved order (unknown skipped, missing kept in place, duplicates), moves, positions text, snap, overlap (touching
  allowed). Result 2026-12-27: 23/23.
- T-V60 [S-V24, G40] moving modules: `tools/check-layout-view.sh <builddir> <outdir> [synth...]` (Xvfb + xfwm4,
  standalone): Simple: drag module 2 of the first layer before module 1 → order saved; Save layout as my default →
  standalone.conf; restart keeps it; Factory layout → empty and kept over the own default; new instance (settings
  removed) → own default; Forget my default. Schematic: block A onto block B refused; A below the drawing → pos
  saved; restart keeps it; Reset layout → empty. Result 2026-12-27 MoogVoyager (v3p3): PASS.
  Full suite 2026-12-28 (b9db788, tmp/g40/full): 38 PASS, 1 skip (Mixer), HammondB3 FAIL (test: block A = tonewheels
  is ~325 px tall, 150 px down covers PERC ENV/PERC, refused correctly) → the move now uses the lowest listed block
  M. Untitled layers keyed "#<index>" (were all ""). Rerun HammondB3, MoogVoyager, RolandJupiter8, YamahaDX7: 4/4,
  with the layer-key fix (tmp/g40/sub) HammondB3, MoogVoyager, RolandJupiter8 3/3.
- Regression 2026-12-28 at b9db788 (v3p3 full rebuild, G39 fixes + G40, tmp/g40/full): T-V58 40/40, window view
  40/40, T-V57 40/40, simple view 40/40, schematic 40/40, presets 39/39, mini-daw 39 + 1 skip, audit 44/44, T-V55
  bitone PASS.
- Regression 2026-12-26 G29 rollout, other builds: v3w check-vst3-win 9/9 (wine load 40/40), check-standalone-win
  41/41; v3c check-vst3-abi 40/40 (max GLIBC_2.39, GLIBCXX_3.4.32).
- Regression 2026-12-26 MoogVoyager after G29 step 0 (v3p3 + tmp/keys): T-V15 GUI smoke PASS, T-V49..T-V52 PASS,
  T-V27 keys PASS (44 keys, OLD=1 fails), T-V23 teardown PASS (leaks=0).
- Regression 2026-12-26 G29 rollout, native (tmp/keys): T-V27 37 PASS + 3 n/a (as 2026-12-19), T-V23 40/40 (leaks=0).
- Regression 2026-12-26 G29 rollout, v3p3 full rebuild: simple view 40/40, schematic 40/40, presets 39/39, window view
  40/40, audit 44/44, T-V15 GUI smoke 39 + 1 skip, mini-daw 39 + 1 skip, standalone 39 + 1 skip (skip = Mixer, as
  before), T-V55 bitone-text PASS (400 seen, 0 bad).
- Regression 2026-12-24 at fc5a9ac (v3p3 full rebuild, G30 + G32): T-V39..T-V45 40/40 (selftest incl. focus/Up key),
  T-V47 40/40, T-V49..T-V52 40/40, T-V46 38/39 + Bit One flake (Memory 006 a_p27/a_p38 DCO 4' panel 1 vs simple 0;
  3 reruns PASS; G33). check-presets.sh default list fixed (grep missed the added schematic argument: ran 0 synths).
- Regression 2026-12-24 after format round 1 (v3p3 full rebuild, 0 errors): T-V39..T-V45 40/40, T-V47 40/40, T-V46 39/39,
  T-V49..T-V52 40/40, mini-daw (T-V8..T-V11) 39 + Mixer SKIP, T-V55 400/400, T-V12 audit 43/44: Jupiter8 49/52 (G34;
  same failures built at 3fe157f, before the round: not caused by formatting).
- Regression 2026-12-25 after format round 2 (v3p3 full rebuild 3.5 h, all JUCE objects recompiled, 0 errors): T-V47 40/40,
  T-V49..T-V52 40/40, mini-daw 39 + Mixer SKIP, T-V55 400/400, T-V12 43/44 (G34 again, same 3 checks); T-V39..T-V45
  39/40: RhodesBassPiano no-classic-2 once (view-switch click), 3 reruns PASS; T-V46 38/39: Bit One G33 (Memory 004
  a_p26/a_p38), reruns 2 PASS 1 FAIL (Memory 000 a_p26/a_p38): G33 is a real race in the DCO footage addresses.
- G33 fix 2026-12-25 (T-V46, T-V12): Bit One audit test new checks "preset load keeps footages" (presets.load(0) + one
  render: 24, 26, 35, 38 stay on) and "footage edit exclusive" (25 on after the load clears 24, 26). With the fix
  disabled the first is BROKEN (26, 38 → 0, the T-V46 symptom); with it both WORK. T-V46 Bit One 8/8 PASS (was 3 FAIL
  in 6); Bit One T-V39..T-V45, T-V47, mini-daw, T-V55 PASS. Other synths: BjPresets.h changed (new optional hook,
  no behaviour change) → recompiled at the next full build.
- G34 fix 2026-12-25 (T-V12): bisect f64237d 52/52 / fd05ade 49/52; Jupiter8 audit test updated (Hold Upper, 1 s
  double-click window, shown layer) and port's MIDI Release releases both layers: audit 52/52 ×3. Jupiter8 + Bit One
  rebuilt with BjPresets.h {} initializers (0 errors, 0 -Wmissing-field-initializers): T-V12 52/52 + Bit One 100/100,
  T-V46 2/2, T-V39..T-V45 2/2, mini-daw 2/2. Other 38 synths: next full rebuild.
- Regression 2026-12-25 after G33 + G34 (v3p3 full rebuild 64 min, 0 errors, 0 -Wmissing-field-initializers; tmp/fmt3):
  T-V47 40/40, T-V46 39/39, T-V49..T-V52 40/40, mini-daw 39 + Mixer SKIP, T-V12 audit 44/44, T-V55 400/400; T-V39..T-V45
  39/40: RhodesBassPiano no-simple-2 (the switch came, after the 30 s wait; G35), reruns 3/3 and CYCLES=12 ×3 PASS.
- Package build 875a344 (2026-12-25, G31): v3c ABI/IDs/exports 40/40, Simple view 3/3, tarball install PASS; v3w T-V20
  9/9, T-V32 41/41, T-V33 PASS.
- T-V7 before release 2026-12-25 (875a344, G36): v3c 40/40 (47 tests each), v3w under Wine 40/40, v3p3 extensive (`-e`,
  537 tests each) 40/40. Output tmp/val.
- Release 0.2.0 builds 2026-12-27 (e3e285d, ID modernise-202-ge3e285d, G38; output tmp/r020): v3c ABI 40/40 (max
  GLIBC_2.39), IDs 40/40, exports 40/40, T-V7 40/40; v3w T-V7 under Wine 40/40, T-V20 9/9, T-V32 41/41; tarball
  install.sh in a fake HOME PASS (40 + 40 + 40 menu entries, uninstall leaves only mimeinfo.cache); T-V33 PASS (fresh
  prefix, install rc 0, 40 + 40 byte-identical, one file per bundle, cache removed, uninstall rc 0, both folders gone).
