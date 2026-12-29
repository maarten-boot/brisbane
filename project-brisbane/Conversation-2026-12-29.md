# Conversation 2026-12-29 (session started 2026-12-28)

- User: start G43. Design checked against libbrighton and 3 editors: `BRIGHTON_KEY_PANEL` set by only 2 panel
  files (keys found by bitmap name instead); most knob bitmap names carry no colour; device flags differ per type.
- User decisions (2026-12-28): buttons = known families only (press, touch, klunk, rocker, sidb, green/blue); knob
  colour sampled from Bristol's bitmap; On/Off = one rule in the Simple view; proof on Minimoog, Jupiter 8, MS-20.
- Done: `vst3-modern/brighton/bj_controls.c` + `shim/bj_controls.h` (walk, `bjFlat` switch), guards in 5 libbrighton
  display routines + shadows off (native Bristol build unchanged via `#ifdef BRIGHTON_COMPAT_H`),
  `common/BjControls.h` (drawing), one call in 39 editors. Jupiter 8: grey rim on dark knobs and fader caps.
- Tests: Tests.md 2026-12-29 (check-full all 40, audit, native T-V23/27/56). JunoTests4: `bjFlat = 0` in the test.
- Gotcha: `make host` does not build the audit test apps; audit needs `tmp/v3p3` test targets built separately.
- User: levers and Jupiter buttons as shapes too. Done: `BJ_CTL_LEVER` (lever with stick), `jb*` (body sampled,
  red lamp), `sw1.`/`sw2.` button families; guard in `brightonLever.c`. User allowed -j6 for today only.
- Tests: Tests.md 2026-12-29 round 2 (all 40 builds, check-full, audit 44/44).
- User: three-way toggles as shapes, AKS pins stay (after screenshots of Jupiter 8, AKS, Odyssey, BassMaker). Done:
  `BJ_CTL_SWITCH3` (value 2 top/left, 1 middle, 0 bottom/right, from sw3/4/5 bitmaps). Tests.md round 3.
- User: SID Mode in the Simple view looked like a multi-select; use a dropdown. Done: `common/BjRadio.h`, SID Mode
  and LFO Wave groups, narrow dropdown look; T-V64. On/Off: user chose per-synth lists, proof Minimoog, Jupiter 8,
  MS-20. Presets: 548 .mem files, names all "no name"; user: drawbar names for organs (player names, Solina
  registers) after On/Off, G44 in Plan.
- On/Off: 36 more synths wired; all-40 builds, check-full: Bit One simple-view FAIL (its map uses data-entry
  addresses as devices); own list from its range table, PASS. Results Tests.md T-V65. Next G45 (user: start).
