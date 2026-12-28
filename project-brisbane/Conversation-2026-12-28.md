# Conversation 2026-12-28

## 1. G39 + G40 regressions (user: "ok, wait for the regressions")
- Full v3p3 rebuild at b9db788 (0 errors) + all regressions: all PASS except T-V60 HammondB3.
- HammondB3: test fault (moved the tall tonewheels block onto PERC ENV/PERC, refused correctly); the test now moves
  the lowest block.
- Found: untitled Simple layers shared the key "" in the saved order → "#<index>" (Spec S-V24 0.36).
- Subset rebuild (HammondB3, MoogVoyager, RolandJupiter8) T-V60 3/3.
- Open: mini-daw by hand (Classic size + layout in a project), v3w build.

## 2. Crosscheck + handover (user: "yes, crosscheck and write the handover")
- Spec S-V23/S-V24 vs code: match; Spec 0.36 wording (nudge not onto a block, line wrap).
- CHANGELOG "Unreleased" lists G39 + G40. Plan crosscheck entry with the open items.
- tmp/g39, tmp/g40, tmp/check-layout removed (session output); tmp/r020 kept until 0.2.0 is published.
- Handover.md rewritten (top part; tools for T-V58/T-V59/T-V60 added).

## 3. Windows build, G39 on Windows (user: "continue")
- 0.2.0 is published; two releases, no CI artifacts listed: nothing to clean.
- v3w built, 0 errors. Found: maximise button dead on a first start (window stuck full). Fixed 3b66285, new T-V61.
- T-V61 needed several rounds: Wine's own invisible window took the first clicks of a quick restart.

## 4. Centred restore, Makefile (user: "center the restored window too; ... centralized makefile")
- Restored Classic window centred; top-level `Makefile`; `WHAT=all|vst|bin` in build-vst3*.sh (d7c184e).
- make linux 40 + 40, windows-bin 40, host-bin 40, 0 errors; make dist SYNTHS=SID packs both.
- Open: EmsSynthiAks restore on Linux intermittent (Plan).

## 5. EmsSynthiAks restore, reorganisation to cut cost (user: "fix the EmsSynthiAks restore", "how can we reorg ...")
- ccb1b9e: the window manager ignores sizes while maximised; the app corrects the size itself. tmp/r020 deleted.
- Docs: small Handover, Plan and Tests; old text in `archive/`; `CLAUDE.md`; `tools/README.md`; `make check`.
- User left early: tests on all 40 skipped today, first step of the next session.

## 6. Size tests on all 40 (user: "small run first, then full if green")
- SID + Mixer green, then all 40 green in three tests; results in Tests.md. G39 closed.
- `check-all.sh`: new env `DISP0`, so tests can run side by side (about 7 min).

## 7. SID readable, G42 (user: shadows, 0/1 faders, three voices in one box, two-colour metal panels)
- User checked in mini-daw: positions and changed schematic layout are kept.
- New `sidflat.xpm` + no-shadow flag from the SID shim; buttons 0/1; layers Voice 1..3; Schematic clicks follow.
- User: build always for Ubuntu 24.04 too (after the host build; also in CLAUDE.md).
- User: grey body without metal look, real scalable fonts. `SidLabels.h` draws all texts; bitmaps without texts.
  Gotcha: Brighton's XPM reader counts on GIMP's key order and takes its transparent colour from "None".
- User: knobs, buttons and faders sharp too: `drawControls()` in `SidLabels.h`, Brighton's bitmaps for them empty.
- User: piano keys and mod wheel sharp too: also drawn by `drawControls()`.
- User: no shadow at the wheel, no relief on the body edges: sidshade replaced by an empty bitmap.
- User: plain corners on the red panels (done), then "apply that to all other synths" (asked what exactly).
