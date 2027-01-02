# Bristol modernisation — Tests (index)

One line per test: id [Spec] what, tool. Full steps, limits and results up to 2026-12-28:
`archive/Tests-2026-12.md` (search by id). Run: `make check`, `make check-full` (`tools/check-all.sh`).

## Names and credits
- T-N1 [S-N4] `tools/modnotice.py --check` → 0 files need a notice.
- T-N2 [S-N4] Top-level README.md, CREDITS, COPYING exist and name Nick Copeland and Retromelon's TOYZ.

## Build (phase 1)
- T-B1 [S-B1, S-B2] `./configure && make` with default CFLAGS on gcc 15 → exit 0.
- T-B2 [S-B3] Build log contains none of: implicit-int, implicit-function-declaration, incompatible-pointer-types, int-conversion, return-mismatch.
- T-B3 [S-B4] Build with `-Wstrict-prototypes -Wold-style-definition` → 0 such warnings.
- T-B4 [S-B5] Build with `-fno-common` (default) links; `nm` shows no duplicate data symbols across libs.
- T-B5 [S-B6] Build with `CFLAGS=-std=gnu17` → exit 0.
- T-B6 [S-B7] Warning count ≤ baseline (P0.3).
- T-B7 [S-B8] `autoreconf -fi && ./configure && make` → exit 0.
- T-B8 [S-B9] Build with JACK headers hidden (`--disable-jack`) → exit 0.
- T-B9 [S-B1] `make install DESTDIR=…` installs bristol, brighton, startBristol, libs, bitmaps, memory.

## Code style (phase 2b)
- T-C1 [S-C1] `clang-format --dry-run` over all tracked .c/.h in the modern tree → 0 warnings; `operator=` (C++-mode damage) occurs 0 times.
- T-C2 [S-C2] sha256 of all 222 `.o` from a `CFLAGS="-g0 -O2"` build before (ef4b6b0) and after the reformat → identical.
- T-C3 [S-C2, S-R8] Smoke test on the final Phase 2b build → 38/43, same as Phase 2.
- T-C4 [S-C3] `CC=clang` build → 0 errors.
- T-C5 [S-C4] `.git-blame-ignore-revs` lists the 12 reformat commits; `mkdiff.sh -f` → 165 files changed (raw: 355).
- T-C7 [S-C5, S-C2] `InsertBraces` adds only brace lines; `-g0` objects identical before/after for default, `--enable-jack-session`, `--disable-jack` and `-DBRISTOL_DBG ...`
- T-C8 [S-C6] in `vst3-modern/`: `git ls-files '*.c' '*.h' '*.cpp' | xargs clang-format --dry-run` → 0 warnings; round 1 diff empty after stripping whitespace, round 2 ... (modnotice.py)
- T-C6 [S-B7] gcc 15 default build warnings ≤ Phase 2 (225).

## Runtime (phase 2)
- T-R1 [S-R1] `grep -r iatomic` in source → no hits; JACK build OK.
- T-R2 [S-R2] `--disable-jack-session` build: no `jack_session` symbols referenced, no deprecation warnings.
- T-R3 [S-R3, S-R4] With `ulimit -r 0`: engine logs one realtime-refused/rtkit message and keeps running.
- T-R3b [S-R4] From a local desktop session (not SSH) with rtkit running: `ps -L -o tid,cls,rtprio` shows `RR` for audio/midi threads, log says `via rtkit`.
- T-R4 [S-R4] With rtprio allowed (bare metal, later): audio/MIDI threads show `FF` class in `ps -L`.
- T-R5 [S-R5] `pw-jack startBristol -mini -jack` → ports `bristol:out_left/out_right` appear (pw-link).
- T-R6 [S-R6] startBristol from build tree and from install prefix detects JACK; no "Illegal number".
- T-R7 [S-R7] `-alsa` without `-audiodev` opens `default`; `-audiodev` overrides. (smoke-all.sh)
- T-R8 [S-R8] `tools/smoke-all.sh` headless runner over every emulation: engine+GUI alive, JACK ports registered, clean SIGINT exit.
- T-R9 [S-R9] GUI started 3 s before engine still connects; with no engine and `BRIGHTON_CONNECT_TIMEOUT=2` GUI gives up in 2–6 s. (connect-wait.sh)

## VST3 (phases 3–4)
- T-V1 [S-V1, S-V2] Top-level CMake configure+build, all 40 targets.
- T-V2 [S-V3] Only one brighton static library target.
- T-V15 [S-V3, S-V10] `tools/gui-smoke-vst3.sh <builddir> <outdir>`: per plugin in mini-daw on Xvfb: scan, load, editor open/close twice, still loaded.
- T-V16 [S-V3] Native Bristol still builds and runs with the porter's fixes moved into the modern tree.
- T-V3 [S-V4] `nm -D --defined-only` on each .so → only VST3/JUCE entry points. `tools/check-vst3-exports.sh <builddir>`: exactly GetPluginFactory, ModuleEntry, ...
- T-V18 [S-V12] `tools/check-vst3-abi.sh <builddir>`: highest symbol versions and NEEDED libraries per module within the S-V12 limits.
- T-V19 [S-V12] `tools/check-vst3-distros.sh <builddir> <outdir>`: `vst3load` (dlopen, ModuleEntry, factory, classes, ModuleExit) of every module in ubuntu:24.04, ...
- T-V20 [S-V7, S-V6] `tools/check-vst3-win.sh <builddir> <outdir>` on a `build-vst3-win.sh` build: layout, PE32+ x86-64 DLL, imports only system DLLs + UCRT, exports ...
- T-V21 [S-V7, S-V2] JUCE patch (`cmake/PatchJuce.cmake`): applied once, re-configure is a no-op, unknown content stops configure; Linux build with the patched JUCE ...
- T-V17 [S-V4] `tools/check-vst3-coload.sh <builddir> A B`: A loaded RTLD_GLOBAL, then B RTLD_NOW; 0 symbols of B bound to A (LD_DEBUG=bindings).
- T-V4 [S-V5] No `%TEMP%`/`_WIN32` path left untested on Linux; log file appears under `$XDG_CACHE_HOME` or `/tmp`-equivalent. Checked by `gui-smoke-vst3.sh`: one bitmap ...
- T-V5 [S-V6] Bundle layout check; `cmake --install` to `~/.vst3`. `check-vst3-install.sh <builddir> <outdir>`: layout of the build tree; default dir `~/.vst3`; ...
- T-V6 [S-V7] llvm-mingw cross build still produces x86_64-win bundles.
- T-V7 [S-V8] `tools/check-vst3-validator.sh <builddir> <outdir> [synth...]`: Steinberg validator (SDK 3.8.1) per plugin, each in `<outdir>/<synth>` (`XDG_CACHE_HOME`, ...
- T-V8 [S-V9] `tools/minidaw-vst3.sh <builddir> <outdir> [synth | A+B ...]` (helper `audiocheck.py`), mini-daw on Xvfb, no audio device: project with a MIDI take (4 ...
- T-V9 [S-V4] `minidaw-vst3.sh` with `A+B`: plugins on their own MIDI tracks in one run, stems export, every stem sounds.
- T-V10 [S-V10] `minidaw-vst3.sh`: editor open/close 3×, render again ≈ first render (diff < 4.5 dB, larger of envelope and spectrum difference); "knob change": every ...
- T-V11 [S-V10] `minidaw-vst3.sh`: save, reopen in a new mini-daw run, render ≈ first render (< 4.5 dB).
- T-V12 [S-V11] `tools/run-audit-tests.sh <builddir> <outdir>` on a build with `-DBJ_BUILD_TESTS=ON`: every `*Tests` console app exits 0; nothing new in the source tree ...
- T-V22 [S-V13] `tools/check-vst3-bitmaps.py`: per synth every manifest symbol is the JUCE BinaryData name of a stored file (juceaide rules emulated; checked equal to ...
- T-V23 [S-V10] `tools/check-brighton-teardown.sh <builddir> <outdir>` on an ASan build with `-DBRISBANE_TEARDOWN_TEST=ON`: per synth `bjInitSynth`, `bjCreate`, ...
- T-V24 [S-V10, S-V9, S-V4] the P4.3/T-V15 mini-daw tests on an ASan build of all 40 plugins: `MINIDAW=tools/asan-minidaw.sh` (libasan preloaded into the unsanitized ...
- T-V26 [S-V10] same synth twice in one mini-daw, both editors open at once, closed and reopened (`gui-smoke-vst3.sh A+A`, `minidaw-vst3.sh A+A`) on the ASan build; ...
- T-V27 [S-V15] native `Bristol<synth>_keys` (`vst3-modern/brighton/keys_test.c`, built with `-DBRISBANE_TEARDOWN_TEST=ON`, run with the synth source folder as bitmap ... (check-mouse-keys.sh)
- T-V28 [S-V16] `strings <module> | grep BRISBANE_BUILD` shows the ID; `BRISBANE_BUILD_INFO=1` load prints it once, unset prints nothing; a second `cmake --build` with ...
- T-V29 [S-V17] each standalone app, no settings file, on Xvfb with the PipeWire session: opens the default output (log or `pw-dump` shows its stream), runs 5 s, SIGTERM ... (check-standalone.sh)
- T-V30 [S-V17] MIDI: a virtual MIDI port (ALSA seq / PipeWire) present at start and one created after start (hot-plug) both get opened; notes sent to each → the ...
- T-V31 [S-V18] contrast: every colour pair of the standalone frame, menu and settings dialog ≥ 4.5:1 (AA), ≥ 7:1 (AAA), 21:1 (Max), ≥ custom; preset from the config ...
- T-V32 [S-V17, S-V7] Windows apps (`build-vst3-win.sh` build) under Wine on Xvfb: PE32+ exe, imports only system DLLs + UCRT, build ID `target=Windows-x86_64`; no ...
- T-V33 [S-V6, S-V17] `tools/pack-win.sh` zip: `install.cmd` under Wine installs 40 bundles (one module file each, byte-identical) in ...
- T-V34 [S-V13] (G16) a failed bitmap extraction is retried on the next editor open in the same host process: `tools/check-bitmap-retry.sh <builddir> <outdir> ...`
- T-V35 [S-V13, S-V7] (G15) case-only twins draw as in Bristol: `tools/check-lc-twins.sh <builddir> <outdir> [synth...]` (teardown binaries, ...
- T-V36 [S-V17] (G28) saved output device, per app on Xvfb with a private HOME whose `~/.asoundrc` adds "Brisbane test output" (null PCM with a hint) and makes ALSA ... (check-standalone-settings.sh)
- T-V37 [S-V18] (G28) contrast from the Options menu (since S-V21 on Linux: the header's Contrast button, its centre from the BRISBANE_EDITOR line, keys Down = AA …, ...
- T-V38 [S-V8] (G18) bounded phase wrap: `tools/check-bjwrap.cpp` (build line in its header) tests `vst3-modern/common/BjWrap.h`: bit-identical to the old `while` loops ...
- T-V25 [S-V14] `minidaw-vst3.sh` run 4 (mini-daw 1.4.0+, `AUTOMATE`): saved project, every visible writable non-zero parameter halved with `param` (from run 2's `params ...`
- T-V13 [S-N3] `tools/check-vst3-ids.sh <builddir>`: every bundle keeps the port's product name, PLUGIN_CODE and manufacturer code `RtTo`.
- T-V14 [S-V2] `build-vst3.sh` refuses a JUCE copy not at commit 4f43011b; top-level CMake pins the same commit.
- T-V39 [S-V19] (P4.7) Simple view per synth on Xvfb (mini-daw, config `view = simple`): editor opens and closes, one control per host parameter (report on stderr with ... (check-simple-view.sh)
- T-V40 [S-V19, S-V10] (P4.7) view switch: Classic → Simple → Classic several times in one editor (xdotool on the header switch), no crash, Brighton panel draws again ...
- T-V41 [S-V19, S-V18] (P4.7) colours: every colour pair the Simple view draws reaches the preset ratio (AA, AAA, Max, custom 10), unit test on the palette; a fader ...
- T-V42 [S-V19] (P4.7) names: `check-simple-view.sh` reads `names-2line`, `names-small` (below 12 pt), `names-cut` from the BRISBANE_SIMPLE line; cut names listed in ...
- T-V43 [S-V19] (P4.7) sections and placeholders: the BRISBANE_SIMPLE line also gives `hidden` (placeholders left out), `largest` (controls in the largest module) and ... (check-simple-view.sh)
- T-V44 [S-V19] (P4.7) module classifier: `tools/check-bjmodules.cpp` (build line in its header) runs built-in cases (CS80, Prophet-10, Jupiter-8 ids, DX7 OP, envelopes, ...
- T-V45 [S-V19] (P4.7) on-screen keyboard: `check-simple-view.sh` reads `keyboards` (1, or 2 for HammondB3, VoxContinental300, SequentialProphet10) and needs ...
- T-V46 [S-V19] (P4.7) presets: `tools/check-presets.sh <builddir> <outdir> [synth...]`: app in Classic with BRISBANE_PRESET_SELFTEST=1 loads every memory through the ...
- T-V47 [S-V20] (P4.7) Schematic view: `tools/check-schematic-view.sh <builddir> <outdir> [synth...]`: app on Xvfb with `view = schematic` and ...
- T-V48 [S-V20] (P4.7) schematic model: `g++ -std=c++17 -O1 -Wall -Wextra -I vst3-modern/common project-brisbane/tools/check-schematic.cpp -o tmp/check-schematic && ...`
- T-V49..T-V52 [S-V21] (P4.7) tool: `tools/check-window-view.sh <builddir> <outdir> [synth...]` (Xvfb + xfwm4 + a dock window `tools/strutwin.c` reserving STRUT=40 px at ...
- T-V49 [S-V21] (P4.7) work area and frame: standalone on Xvfb + xfwm4 (with a fake panel reserving a strut, or the `_NET_WORKAREA` xfwm4 sets): Simple / Schematic open ...
- T-V50 [S-V21] (P4.7) header Options (Linux): `BRISBANE_EDITOR` line gives the Options and Contrast button centres; check-standalone-settings.sh T-V37 drives Contrast ...
- T-V51 [S-V21] (P4.7) Normal / Compact: `BRISBANE_SIMPLE ... size=compact|normal width=` (preferred width); compact default; Compact narrower than Normal for every ...
- T-V52 [S-V21] (P4.7) On/Off: `BRISBANE_SIMPLE` `toggles` counts bool + 0/1 parameters, faders fewer by the 0/1 count; selftest (T-V41) moves each button to both ends; ...
- T-V53 [S-V19] (P4.7) Bit One names: `check-simple-view.sh … CrumarBitOne`: `BRISBANE_SIMPLE` params=269 hidden=138 (Unused + Reserved, both layers; a missing name ...
- T-V54 [S-V19] (P4.7) module order: large OTHER families (8+ modules, same first word and word count: BassMaker "Page A Step n", Synthi "Pin X") after the other ...
- T-V55 [S-V19, G32] Bit One value text: every one of the 400 address parameters shows Bristol's entry display value (float32 int(min + v·(max−min+1)) clamped; ... (check-bitone-text.py)
- T-V56 [S-V22, G29] Brighton at other sizes, native (no JUCE): `tools/check-render-scale.sh <builddir> <outdir> [synth...]` runs `<synth>_render <bitmap root> <outdir> ...`
- T-V57 [S-V22, G29] Classic view follows window resizes: `tools/check-classic-scale.sh <builddir> <outdir> [synth...]` (Xvfb 4000x3200 + xfwm4; standalone app, view ...
- T-V58 [S-V23, G39] Classic size remembered: `tools/check-classic-size.sh <builddir> <outdir> [synth...]` (Xvfb 1920x1200 + xfwm4 + 40 px dock, standalone, view ...
- T-V61 [S-V23, G39] Classic size on Windows: `tools/check-classic-size-win.sh <builddir> <outdir> [synth...]` (Wine, Xvfb 1920x1200 + xfwm4, JUCE's title bar; env DISP ...
- T-V59 [S-V24, G40] layout model unit test: `g++ -std=c++17 -O1 -Wall -Wextra -I vst3-modern/common project-brisbane/tools/check-layout.cpp -o tmp/check-layout`, then ...
- T-V60 [S-V24, G40] moving modules: `tools/check-layout-view.sh <builddir> <outdir> [synth...]` (Xvfb + xfwm4, standalone): Simple: drag module 2 of the first layer ...
- T-V62 [S-V25, G42] SID readable: `tools/make-sidflat.py` (contrast of the texts on each colour, exit 1 below 4.5:1),
  `tools/check-vst3-bitmaps.py SID`, `check-bjmodules` ("V1-" cases); simple-view shows layers=3 onoff=61,
  schematic-view problems=0; Classic by eye at 1000 and 1920 px width.
- T-V63 [S-V26, G43] shared flat controls: Classic screenshots (`check-classic-scale.sh`, w2.png) by eye on
  MoogMinimoog, RolandJupiter8, KorgMs20: knobs, faders, known buttons, keys, wheels drawn; patch jacks, digits,
  levers, other buttons still bitmaps; no shadows; SID unchanged. Then `make check-full` on all 40 and the native
  T-V23, T-V27, T-V56 (libbrighton display routines changed).
- T-V64 [S-V21] radio groups: `check-simple-view.sh` selftest picks each item of a group's dropdown and reads all
  members back (only the chosen one at 1), then restores; by eye the item text fits (SID simple.png).
- T-V46 (G45) [S-V19] Save as: after the loads, `saveAs` into a free slot, load another memory, load it back; every
  parameter the base memory's load set must come back (less those the synth's own Save changes); the name must
  survive a state XML round trip; slot and name removed again. Log: `saved and loaded back slot N, P parameters ok`.
  Follow (2026-12-31): after each panel load the box's slot (`bjMemoryLastLoad`) must be that slot, else
  `BRISBANE_PRESET_FOLLOW`. Strict (J8, `setStrictSaveTest`, 2027-01-01): every compared continuous parameter is moved
  before the save; a companion slot (J8 upper layer) is logged `slot N + companion M`.
- T-V66 [S-V19] Classic Preset box: `BRISBANE_PRESETS_LIST ... view=other save=1` in Classic (check-presets, simple-view
  logs); by eye the header fits at Classic's minimum width (classic-size `run1-sized.png`).
- T-V69 [S-V28, G48] readable texts, per synth (CS-80 first; planned): the shared tool reruns without changing a file;
  `tools/check-vst3-bitmaps.py <synth>`; Classic by eye (`check-classic-scale.sh`, w2.png): every text sharp, in
  its place, >= 4.5:1, none left in the pictures, no drawn fader over a text (G46).
- T-V68 [S-V27, G47] Jupiter 8 readable: `tools/make-j8flat.py` (44 buttons, 167 labels; a rerun changes no file),
  `tools/check-vst3-bitmaps.py RolandJupiter8`; Classic by eye (`check-classic-scale.sh`, w2.png): no painted button
  beside a drawn one, every text sharp and in its place, brackets (HOLD, MOD) whole, no text left in the pictures.
- T-V67 [S-V19, G44] organ/Solina preset names: check-presets prints `BRISBANE_PRESET_LABEL` (first preset); Hammond B3,
  Hammond, Vox, Vox 300, Solina FAIL `no-name` on "Memory nnn"; label compared by hand with the .mem values.
- T-V65 [S-V21] panel switches: `check-simple-view.sh` on all synths: params = faders + toggles + choices, selftest
  PASS with the listed switches as On/Off; `BRISBANE_SIMPLE ... switches=X/Y` shows how many were made On/Off.

## Results since the archive
- 2026-12-28 T-V58 at ccb1b9e: EmsSynthiAks 12/12 with run 4 (start in Simple), Mixer PASS; the build
  before the fix fails run 4 (MoogVoyager restored 1728x1044).
- 2026-12-28 all 40, `make check-full` with 3 tests side by side, apps at ccb1b9e: T-V58 classic-size 40/40,
  T-V49 window-view 40/40, T-V61 classic-size-win (Wine) 40/40. 432 s in all.
- 2026-12-28 by hand (user, mini-daw): Classic size and moved Schematic layout kept in a saved project (S-V23, S-V24).
- 2026-12-28 G42, SID (Ubuntu 24.04 build, final state: flat panel, real font, drawn controls, keys, wheel): T-V62
  PASS; `check-all.sh` 9/9 (classic-size, classic-scale, window-view, simple-view, schematic-view, layout-view,
  presets, minidaw, audit), T-V27 mouse keys, T-V23 teardown, T-V56 render scale PASS; mouse on knob, fader, button,
  key, wheel, memory by eye. Module grouping of the other 39 unchanged (check-bjmodules dump); the other 39 not
  rebuilt or run since the `common/` change (user: SID only for now).
- 2026-12-29 G43 (all 40, Ubuntu 24.04 build `tmp/v3c`): T-V63 PASS by eye (Minimoog, Jupiter 8, MS-20; also
  Prophet-5, ARP 2600, Hammond B3, DX7, OB-X, Rhodes 73 from the check screenshots). `make check-full`: 10/11 tests,
  all synths PASS; audit first MISSING (`tmp/v3c` has no test apps), then on `tmp/v3p3` 43/44: JunoTests4 checks
  Brighton's own cap/button pixels, fixed with `bjFlat = 0` in `test/fix4_test.cpp` -> 22/22. Native T-V23, T-V27,
  T-V56 PASS on SID, Minimoog, Jupiter 8, MS-20. SID unchanged by eye.
- 2026-12-29 G43 round 2 (levers, `jb*`, `sw1.`/`sw2.` buttons): T-V63 PASS by eye (Jupiter 8 buttons coloured, lit
  lamps red; CS-80 levers; Juno-6, Polysix). Host and Ubuntu 24.04 builds all 40 rc=0; `make check-full` (8 tests on
  `tmp/v3c`) all PASS; audit on `tmp/v3p3` 44/44. Native T-V23/27/56 not rerun (native Bristol build unchanged).
- 2026-12-29 G43 round 3 (three-way toggles, `BJ_CTL_SWITCH3`): T-V63 PASS by eye (Jupiter 8, Odyssey, BassMaker,
  Sonic Six: positions as Bristol's; Synthi AKS pins unchanged). Host and Ubuntu 24.04 all 40 rc=0; `make check-full`
  (8 tests, `tmp/v3c`) all PASS; audit on `tmp/v3p3` 44/44 (test apps rebuilt).
- 2026-12-29 T-V64 SID radio groups: simple-view PASS (choices=2, selftest), Mode shows "Arp1", LFO Wave "Tri".
  `make check` (7 GUI tests) on SID + the 5 quick synths, Ubuntu 24.04 build `tmp/v3c-part`: all PASS 6/6.
- 2026-12-29 T-V65 panel switches, all 39 wired: proof Minimoog 0/16, Jupiter 8 0/46, MS-20 0/0 (already On/Off).
  Host + Ubuntu 24.04 all 40 rc=0; `make check-full` (8 tests, `tmp/v3c`) all PASS except simple-view Bit One (map
  holds data-entry addresses, not panel devices: 15 Lower faders BROKEN); fixed (Bit One list from its range table),
  simple-view + presets PASS. Audit `tmp/v3p3` 44/44. New On/Off: Memorymoog 61, Bit One 54, Voyager and Blue Ice 15,
  CS-80 12, Sonic Six 11, ARP 2600 3, DX7 1; the other 31 had theirs already.
- 2026-12-30 G45 Preset box + Save as (T-V46 G45, T-V66): proof Minimoog, MS-20, Jupiter 8 (presets, classic-size,
  window-view, simple-view PASS; header by eye OK). All 40: host + Ubuntu 24.04 rc=0; check-full 8 tests PASS but
  presets (save test too strict: globals, radio flip) -> fixed; SID Save as lost the mode (memory 109) -> fixup;
  final presets 39/39 (round trip ok on all; Poly-800 nothing to compare), simple-view 40/40; audit 44/44.
- 2026-12-30 rebuild after `make clean` (`tmp/v3c`, all 40, JOBS=6, 0 errors): `make check` quick, 5 synths: classic-size,
  classic-scale, window-view, simple-view, schematic-view, layout-view, presets PASS 5/5 each; classic-size-win and
  standalone-win FAIL no-exe (no Windows build).
- 2026-12-30 G44 (T-V67, `tmp/v3c-part`, JOBS=6): presets PASS 5/5: HammondB3 '000 88 8080 004 | 84 8040 004',
  VoxContinental '000 8008 81', ArpSolinaStringEnsemble '000 Str16 Horn16 Horn8 BassHorn', HammondOrgan
  '001 74 3770 007', VoxContinental300 '000 840 01 85 | 8027 48' (all match the .mem files). Player names: none yet.
- 2026-12-30 G44 all 40 (`tmp/v3p3` host + `tmp/v3c` Ubuntu 24.04, JOBS=6, 0 errors): check-full: classic-scale 40/40,
  window-view 40/40, simple-view 40/40, schematic-view 40/40, layout-view 39 + 1 skip, presets 39/39 (T-V67 5/5 named),
  minidaw 39 + 1 skip PASS. classic-size 37/40: ArpOdyssey, Arp2600, ArpAxxe (first three of the run) no-simple
  no-classic-again; rerun alone 3/3 PASS (start-of-suite flake). Windows checks no-exe (no v3w); audit 0/40 (test
  apps not built in v3p3, as known).
- 2026-12-31 G42 onto G43 (SID only; host `tmp/v3p3-part` + Ubuntu 24.04 `tmp/v3c-part`, 0 errors): T-V63 SID by
  eye (w2.png) PASS: knobs red/green/blue/yellow, faders, keys, wheel as G42; lamps red, Memory 1 green after a
  fix (lit `sidb*` bitmaps are pale photos). `check-full` Linux 8/8 PASS (classic-size, classic-scale, window-view,
  simple-view, schematic-view, layout-view, presets, minidaw); Windows no-exe; audit (`tmp/v3p3-part`) 1/1 PASS.
  T-V62: make-sidflat.py contrast OK, no bitmap changed; check-vst3-bitmaps SID PASS.
- 2026-12-31 T-V46 (G45) Save as dialog: user by hand, OK.
- 2026-12-31 G47 Jupiter 8 (host `tmp/v3p3-part` + Ubuntu 24.04 `tmp/v3c-part`, 0 errors): T-V68 PASS by eye after 4
  rounds (strip halo, transparent boxes, HOLD/MOD brackets, f(n) height); LOWER/UPPER and DUAL/SPLIT sit as close as
  Bristol's own. check-vst3-bitmaps PASS; `check-full` Linux 8/8 PASS, Windows no-exe; audit 2/2 PASS.
- 2026-12-31 T-V46 (G45) Odyssey "6 parameters": the Save as base was damaged slot 88; `saveSelftest` now starts from
  the memory that sets the most parameters (BjPresets.h). Host + Ubuntu 24.04 ArpOdyssey 0 errors; presets PASS:
  ArpOdyssey 59 parameters, RolandJupiter8 132 (Minimoog skip, not built in v3c).
- 2026-12-31 T-V46 (G45) J8 Save as keeps the function masks: save fixup writes memory 88 from
  `bjJupiterFunctionSave()`. Host + Ubuntu 24.04 RolandJupiter8 0 errors; presets PASS (132 parameters). The masks
  themselves: by hand (no automatic check), open.
- 2026-12-31 T-V46 (G45) J8 by hand: Save as with function keys OK, but a saved memory jumped back to another one in
  the box. Cause: the full load's peer layer (MEM_LINK) was noted as the last load. New follow check proved red on J8
  without the fix (011->12, 012->11, 017->12, 018->12), then green: presets PASS RolandJupiter8, SID, ArpOdyssey (host
  + Ubuntu 24.04 0 errors). J8 font by eye OK (T-V68).
- 2027-01-01 all 40 rebuilt (host `tmp/v3p3` + Ubuntu 24.04 `tmp/v3c`, 0 errors), `make check-full`: Linux 8/8 PASS
  (classic-size, classic-scale, window-view, simple-view, schematic-view 40; layout-view 39 + 1 skip; presets 39;
  minidaw 39 + 1 skip); classic-size-win/standalone-win FAIL no-exe (no Windows build). Audit (BJ_BUILD_TESTS in
  `tmp/v3p3`, reset OFF): 42/42 PASS.
- 2027-01-01 T-V46 J8 Save as both layers: user found upper-layer fader edits lost after restart. Strict test red
  without the fix (b_* faders, a_ radios, keyMode), green with it: `slot 1 + companion 2, 134 parameters ok`. presets
  PASS RolandJupiter8, SID, ArpOdyssey, OberheimObxa, CrumarBitOne (strict off for those). Host + Ubuntu 24.04 J8
  0 errors. Overwrite path: by hand.
- 2027-01-01 T-V46 J8 Save as both layers: user by hand OK ("saving now works as expected").
- 2027-01-01 T-V63 J8 VCO1/VCO2 range + wave buttons "do not work": they toggled (parameters set), but the lit lamp
  was presson.xpm's average, dark red (52,30,31) on 0x181818, 1.1:1. Fix: `press*` lamps red 0xfff01818
  (bj_controls.c), `litColour` >= 3:1 keeping the hue (BjControls.h). By eye on Xvfb, maximised: clicks 8', ramp, 16'
  toggle red lamps. Host + Ubuntu 24.04 J8 0 errors; classic-size, presets PASS. Other press synths not rebuilt.
- 2027-01-01 all 40 rebuilt after companion save + red press lamps (e2655d1; host `tmp/v3p3` + Ubuntu 24.04 `tmp/v3c`,
  0 errors), `make check-full`: Linux 8/8 PASS (same counts as above); classic-size-win/standalone-win FAIL no-exe.
  Audit 42/42 PASS, no new files in /tmp or source; BJ_BUILD_TESTS reset OFF.
- 2027-01-01 T-V46 strict Save as on SID, OB-Xa, Bit One (Findings 2027-01-01): `captureExtra` (inverse of `extra`),
  Bit One upper-layer companion (Split/Double), `setSaveDerived` (SID Poly-1 voices 2/3 + d110, OB-Xa PW knob),
  Bit One keyMode whole steps. check-presets on `tmp/v3p3-part`: PASS SID (slot 1, 118 ok), OberheimObxa (slot 3,
  106 ok), CrumarBitOne (slot 8 + companion 9, 131 ok), RolandJupiter8 (slot 1 + companion 2, 134 ok). Host + Ubuntu
  24.04 (`tmp/v3c-part`) 0 errors. Then all 40 rebuilt (host `tmp/v3p3` + Ubuntu 24.04 `tmp/v3c`, 0 errors),
  `LINUX_DIR=tmp/v3c make check-full`: Linux 8/8 PASS (presets 39/39, layout-view/minidaw 39 + 1 skip);
  classic-size-win/standalone-win FAIL no-exe. Audit (BJ_BUILD_TESTS in `tmp/v3p3`, reset OFF): 44/44 PASS, nothing new
  in /tmp or source.
- 2027-01-02 Windows build all 40 (`make windows`, `tmp/v3w`, 4b88eb7): 40 bundles + 40 apps, 0 errors.
  `LINUX_DIR=tmp/v3c make check-full`: Linux 8/8 PASS (same counts as 2027-01-01), classic-size-win 40/40 PASS (T-V61),
  standalone-win 43/43 PASS (T-V32). check-full's audit MISSING on `tmp/v3c` (known); audit on `tmp/v3p3`: 44/44 PASS,
  nothing new in /tmp or source.
