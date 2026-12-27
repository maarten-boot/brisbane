# Conversation 2026-12-27

## 1. Release 0.2.0 (user: "pushed; prepare release 0.2.0")
- Checks: modnotice 0/1161, clang-format both trees clean. Nit fixed: `(float) w` in toBrighton (40 editors).
- Version 0.2.0, CHANGELOG 0.2.0, README status. Next: v3c + v3w at the release commit, validator, packages.

## 2. Release 0.2.0 builds and checks (user: "read Handover.md and continue release 0.2.0")
- v3c + v3w built at e3e285d (ID modernise-202-ge3e285d, not dirty): v3c 1 h 29, v3w 53 min, 0 errors.
- v3c: ABI 40/40 (max GLIBC_2.39), IDs 40/40, exports 40/40.
- Packages `tmp/r020/brisbane-u2404.tar.gz` (159 MB), `tmp/r020/brisbane-win64.zip` (290 MB), 40 plugins + 40 apps each.
- Tarball install.sh in a fake HOME: 40 vst3 + 40 apps + 40 menu entries, rc 0; uninstall rc 0, only mimeinfo.cache left.
- Validator v3c 40/40, v3w (Wine) 40/40; check-vst3-win 9/9; check-standalone-win 41/41; T-V33 zip install PASS.
- Plan: G38 build/check item ticked; stale boxes ticked (P4.5 G29 sub-item, G29 rollout, P4.6.6).
- Next: user previews packages; then annotated tag v0.2.0 on the docs commit (packages from e3e285d, code identical).

## 3. Todo list (user: "what is still on the todo/planning list?")
- Answered from Plan.md: G38 rest, user tests (G12/G13/G25, Windows HiDPI), G35 watch, P4.7 layouts, GUI direction,
  Phase 5/6/7.

## 4. Release tag; G39 Classic size (user: "packages ok; remember the size of the classic view after resize, start full screen")
- Tag v0.2.0 (annotated, local) on e2509a7; user pushes tag and creates the GitHub release.
- G39 questions answered: apps + plugins; first start maximised, then the last size (maximised if left maximised);
  full screen = maximised in the work area. Plugin: first open fits the screen (no maximise in a host).
- Spec S-V23 (0.34), Plan G39. Code in common/ (all 40 synths). T-V49/T-V57 keep the old start via `classic = native`.
- MoogVoyager: T-V58 PASS; first T-V49 run FAILED (Simple→Classic saved bjClassicMax=1 while still maximised) →
  setView guarded, app fit step pending until done; then T-V49..52, T-V57, simple, schematic, presets, T-V15 PASS.
- Next: full v3p3 rebuild + regressions + T-V58 for all 40.

## 5. G39 regressions; G40 movable modules (user: "no need for an intermediate release …; can we make the modules
##    on the simple and schematic movable (like the LMW synth has)")
- G39 stays for the next normal release (no 0.2.1).
- Full rebuild (0c2c972) + regressions: all PASS except T-V58 Mixer (timing) and RhodesBassPiano; fixed (window fit
  to the editor, Classic no own maximum with the panel <= 3x centred, header buttons before the view, saved size
  clamped to the work area). Subset 6 synths PASS.
- G40 choices: Simple = LMW rack (title-bar drag, reflow, order only); Schematic = single block, grid, overlap
  refused; per instance + own default (standalone.conf); Reset in the right-click menu.
- G40 built: BjLayout.h + T-V59 23/23; Simple and Schematic drag, right-click menu, own default; T-V60 on
  MoogVoyager PASS (test fix: start() overwrote standalone.conf with the own default in it).
