# Conversation 2026-12-31

- Read Handover. CI: 2 releases, no artifacts older than 14 days: no cleanup.
- User: Save as dialog tried by hand, OK (Tests.md).
- SID onto the shared G43 controls (Plan G42 open item): editor calls `bj::drawControls`; SID's `bjControls()`
  (shim, bridge) and `sid::drawControl(s)` removed; manifest maps knobs, `sidb*` buttons and `polywhiteV` fader caps
  to Bristol's bitmaps (colour sampling); empty `sidknob`/`sidbutton`/`sidcap` bitmaps removed (make-sidflat.py too).
  `bj_controls.c`: SCALE with `buttons/polywhiteV` is a drawn fader; `sidb*` lamps fixed red/green (first look: pale).
  Results: Tests.md 2026-12-31. Spec 0.47 (S-V25, S-V26), Plan, CHANGELOG, Handover.
- Committed SID work (abe5dda). User: "verify on J8 and Odyssey" = Findings G45 preset bugs (both open), explained.
- User: J8 texts grainy, buttons with an extra square. Cause: buttons painted in Bristol's panel picture. User chose:
  paint them out, real-font texts. G47 (G46 taken): `tools/make-j8flat.py` (44 buttons, 167 labels from detected
  word boxes, read by eye), `J8Labels.h`, `drawLabels()`; manifest points at our pictures. 4 rounds by eye; checks in
  Tests.md 2026-12-31. Spec 0.48 (S-V27), T-V68, Plan, CHANGELOG, tools/README, Handover.
- Committed G47 (7907e43). User: fix the Odyssey preset bug. Cause: T-V46 Save as took the last memory, damaged slot
  88 (all -1, Bristol loads 6 devices of it). Test now starts from the fullest memory: 59 of 60. Tests.md, Findings.
- Committed Odyssey test fix (33d0383). User: fix the J8 Save as bug. `bjJupiterFunctionSave()` in brightonJupiter.c,
  save fixup sets memory 88 (FUNCTION_SAVE) as Bristol's Save. Builds 0 errors, presets PASS; by hand open.
- Committed J8 masks (c6cb40b); built Ubuntu 24.04 standalones SID, ArpOdyssey, RolandJupiter8 for review. User:
  Save as by hand done, a saved item jumps back to another memory; font OK. Cause: peer layer load noted as last load.
  Fix in J8 shim; T-V46 follow check (red without fix, green on 3 synths). Tests.md, Findings.
