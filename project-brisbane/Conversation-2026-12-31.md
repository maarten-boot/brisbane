# Conversation 2026-12-31

- Read Handover. CI: 2 releases, no artifacts older than 14 days: no cleanup.
- User: Save as dialog tried by hand, OK (Tests.md).
- SID onto the shared G43 controls (Plan G42 open item): editor calls `bj::drawControls`; SID's `bjControls()`
  (shim, bridge) and `sid::drawControl(s)` removed; manifest maps knobs, `sidb*` buttons and `polywhiteV` fader caps
  to Bristol's bitmaps (colour sampling); empty `sidknob`/`sidbutton`/`sidcap` bitmaps removed (make-sidflat.py too).
  `bj_controls.c`: SCALE with `buttons/polywhiteV` is a drawn fader; `sidb*` lamps fixed red/green (first look: pale).
  Results: Tests.md 2026-12-31. Spec 0.47 (S-V25, S-V26), Plan, CHANGELOG, Handover.
