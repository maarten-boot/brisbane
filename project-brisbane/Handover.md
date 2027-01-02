# Brisbane: handover (2027-01-02, Windows build green, G48 planned)

Rules, commands and which file to read: top-level `CLAUDE.md`. History: `archive/`.

## State
- Branch `modernise`, not pushed by Claude. Release 0.2.0 published 2026-12-27. CHANGELOG "Unreleased": G39-G45, SID onto G43, G47.
- G43 shared flat controls (Spec S-V26, T-V63) done for all 40: libbrighton draws no shadows and leaves out the bitmaps
  of knobs, faders (not drawbars), levers, known button families (incl. Jupiter `jb*`, `sw1.`/`sw2.`), `newkeys/`
  keys, mod wheels and three-way toggles (AKS five-way pins stay) (`bjFlat`, `bjDrawnType()` in
  `vst3-modern/brighton/bj_controls.c`); editors draw them (`common/BjControls.h`, one call after `drawImage(frame_)`).
  Colours sampled from Bristol's bitmaps. Results: Tests.md 2026-12-29 (check-full all 40, audit, native tests).
- SID Simple view: Mode, LFO Wave as dropdowns (`common/BjRadio.h`, S-V21, T-V64).
- G45 Preset box + "Save as..." in all views (`BjPresets.h` saveAs/label/pollPanelLoad, `BjEditorHost.h` askSaveAs;
  shims call `bjMemoryNoteLoad`, `brighton/bj_memory.c`), all 39; names in state child `BjPresetNames`. T-V46, T-V66.
- Simple view On/Off for panel switches, per-synth lists (`bj::SwitchParams`, `bjAppIsSwitch`; Bit One own list), T-V65.
- SID on the shared G43 drawing (2026-12-31): own `bjControls()` and drawing gone, `SidLabels.h` texts only; manifest
  points knobs/buttons/fader caps at Bristol's bitmaps (colours); `bj_controls.c`: `polywhiteV` faders, `sidb*` lamp
  colours (only SID uses both). SID built in `tmp/v3p3-part` + `tmp/v3c-part`; Tests.md 2026-12-31. Other 39 not rebuilt.
- Builds (G44, all 40, JOBS=6, 2026-12-30): `tmp/v3c` (Ubuntu 24.04), `tmp/v3p3` (host; audit test apps not built).
  `tmp/v3c-part`: SYNTHS= builds (test those with LINUX_DIR=tmp/v3c-part). `tmp/v3w`: Windows all 40 (2027-01-02, 4b88eb7).
- G47 Jupiter 8 readable (S-V27, T-V68): `tools/make-j8flat.py` -> `jupiterflat.xpm`, `jupitermodsflat.xpm`,
  `Source/J8Labels.h`; `drawLabels()` in J8's PluginEditor.cpp. Committed.
- G44 organ preset names (S-V19, T-V67): `Presets::setAutoName`, `bj::drawbarDigits/organName/organPlayer`
  (BjPresets.h), set in the processor ctors of B3, Hammond, Vox, Vox 300, Solina. Player table empty: FAQ not fetched.
- `Makefile` local change `JOBS ?= 6` (user's ubu24): keep uncommitted, never commit it.
- Crosscheck 2026-12-30 done (Conversation-2026-12-30.md): docs match code; Plan tidied (G45 in archive).

## Next
0. J8 VCO buttons + Save as OK by user. VCO buttons multiselect = Bristol design (hardware: rotary); radio only if user asks.
0b. Strict Save as fixed for SID, OB-Xa, Bit One (BjPresets.h `captureExtra`, `setSaveDerived`; Bit One upper
    companion). All 40 rebuilt, check-full + audit green (Tests.md 2027-01-01). Committed. Still: user checks Bit One
    Split/Double Save as and OB-Xa buttons/mode by hand (strict test moves continuous parameters only).
1. G44: user checks names by eye; paste the Hammond-Leslie FAQ drawbar list -> fill `bj::organPlayer`.
2. G48 readable texts all synths (S-V28, T-V69 planned): step 1 generalise `tools/make-j8flat.py` + shared label
   drawer in `common/`; step 2 CS-80 (with G46). Overlaps open GUI direction decision (b).
3. Windows build + check-full (Windows checks) + audit green 2027-01-02 (Tests.md). User checks a few synths
   (Linux + Windows). Release only when the user asks.

## How to test
- By eye: `tools/check-classic-scale.sh tmp/v3c <out> <synth...>` -> `<out>/<synth>/w2.png`.
- `LINUX_DIR=tmp/v3c make check-full`; audit: build `Bristol*Tests*` targets in `tmp/v3p3`, then
  (targets: `cmake --build . --target help`, names `Bristol*Tests*` without `_artefacts`),
  `tools/run-audit-tests.sh $PWD/tmp/v3p3 $PWD/tmp/<out>` (check-all's audit fails MISSING on `tmp/v3c`).

## Gotchas
- Brighton device flags are per device type (e.g. THREEWAY = REDRAW = 0x100); `bj_controls.c` follows Bristol's tests.
- Tests that look at Brighton's control pixels must set `bjFlat = 0` (Juno `test/fix4_test.cpp`).
- Brighton's XPM reader: GIMP key order, transparent colour from "None".
- Stopping a background `make linux` leaves its podman container running: stop that container too.

## Open decisions
- GUI direction, JUCE 8 (AGPL), Phases 5-7: Plan.md.
- `tmp/` leftovers of earlier sessions, ask before deleting: see archive Handover, "tmp leftovers".
