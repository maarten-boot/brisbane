# Conversation 2026-12-30

- G45 (started 2026-12-29): Preset box in all views + Save as by name, all 39 synths. Fixes on the way: include
  order (BassMaker, Bit One), save test compares only what the base load sets, loads another memory instead of
  flipping (SID radio), SID Save sets memory 109 (as brightonSID.c). Results Tests.md; Findings: Odyssey, J8 masks.
- G46 idea noted (fader caps over panel labels). Makefile clean targets.
- Plan tidied (G45 to archive, G42/G43 open items regrouped; 13d5637).
- Crosscheck G42/G43/G45/On-Off/radio (docs vs code, no build): S-V19 G45 (slot rule, Save new/Overwrite, names
  `BjPresetNames`, SID fixup 109), S-V21 switches (`SwitchParams`/`bjAppIsSwitch` in 42 files), S-V26 families and
  three-way/levers in `bj_controls.c`: match. T-V46, T-V63..66 have results; T-V61 Windows not run for G43 (Plan).
  Fixed: Spec 0.45 S-V26 notes SID's own drawing until G42 moves (BjControls.h in 39 synths); CHANGELOG labels G45.
- `make clean` by user removed tmp/v3c, v3p3, v3w; Handover updated (rebuild before checks). JOBS 6 stays local.
- `make linux` JOBS=6: 40 bundles + 40 apps, 0 errors, 1006 warnings. `make check`: Linux 7/7 PASS; Windows checks no-exe (no v3w). Tests.md.
- G44 started: `Presets::setAutoName`, `bj::drawbarDigits/organName/organPlayer` (BjPresets.h); B3, Hammond, Vox,
  Vox 300, Solina; T-V67 in check-presets (waits for BRISBANE_PRESET_LABEL). User: upper | lower, FAQ player names,
  Solina short tags. FAQ fetch failed (theatreorgans TLS, Scribd shell, archive.org blocked): player table empty.
  Note: SYNTHS= builds go to `tmp/v3c-part`, test with LINUX_DIR=tmp/v3c-part. 5/5 PASS (Tests.md).
- G44 all 40 + check-full: green except 3 start-of-suite classic-size flakes (rerun PASS). Tests.md.
