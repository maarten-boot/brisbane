# Conversation 2026-12-25

## 1. Format round 2 regressions
- Round 2 regressions (2026-12-25): build 3.5 h (every target recompiled JUCE), 0 errors. All PASS except G34 (same),
  G33 again (2 of 4 runs: footage addresses), Rhodes view-switch click once (3 reruns PASS).

## 2. G33 Bit One footage race (2026-12-25, user: "fix the Bit One footage race first")
- Cause: preset box sets params (message thread); audio thread pollHostParams applies ascending, 95/96 exclusivity
  enable then clears footages after the first (p26/p38 → 0) at a random time vs the selftest read. Panel (Bristol)
  keeps them: exclusivity reads the scratchpad, not written while MEM_LOADING; Bristol's enable branch is dead code.
- Fix: `bj::PresetBackend::loadPhase(bool)` (optional, called around Presets::load); Bit One `presetLoading_` /
  `presetLoadDone_` atomics → pollHostParams sets `memLoading_`; applySlotToLayer (program change) too; harmonics
  and 95/96 skip exclusivity while `memLoading_`.
- Audit test: 2 new checks (load keeps footages; edit stays exclusive). Negative check: fix off → BROKEN (26, 38 = 0).
- T-V46 Bit One 8/8; T-V39..45, T-V47, mini-daw, T-V55, audit PASS.

## 3. G34 Jupiter8 audit 49/52 (user: "bisect the Jupiter8 audit failure next")
- Bisect (worktree, Jupiter8 + tests only): f64237d 52/52, fd05ade 49/52 → fd05ade (Jupiter8 presets + Classic fixes).
- Not a code bug: three stale test assumptions:
  - Hold: test expected Bristol's bug (Hold Upper → holdLower); fd05ade fixed it. Now holdUpper 1, holdLower 0.
  - Memory load: Load single 13, then Load twice within 1 s = two chained double clicks: full load 11, then full load
    of the link 12 (into lower since fd05ade). Old "shown layer" load gave the expected values by luck. Test now waits
    out the 1 s window before the double click and before the FRE single load.
  - Save/recall: a linked full load leaves the upper layer shown; single loads go there. Test reads the shown layer.
- Then midi chan/release BROKEN (rms 0.0163; was 0.0093, just under 0.01 by luck): port's BRISTOL_ALL_NOTES_OFF
  released only the lower layer; Bristol's engine releases all (bristolsystem.c allNotesOff(audiomain, -1)). Port fixed:
  allNotesOff(-1, false). Release rms now 0.0000.
- Audit 52/52 ×3.
- BjPresets.h: `extra`, `extraParams`, `loadPhase` get `{}` initializers: 332 -Wmissing-field-initializers in the last
  full build (166 synth TUs × extra/extraParams; loadPhase would have added more).

## 4. Full v3p3 rebuild + regressions (user: "start the full v3p3 rebuild and regressions")
- Build 64 min, 0 errors, 0 missing-initializer warnings. All PASS (audit 44/44 now) except Simple view Rhodes once:
  no-simple-2; log shows the Simple switch did happen, later than the 30 s wait, then no answer to the final Classic
  click. Reruns 3/3, CYCLES=12 ×3 PASS. Second round in a row (round 2: no-classic-2). Logged as G35 (watch).

## 5. G31: v3w + v3c rebuilt (user: "start G31: rebuild v3w and v3c"; later "6 cpu's, -j6 if needed, no other builds")
- ID modernise-188-g875a344. v3w (-j2): 7 min, 0 errors; T-V20 9/9, T-V32 40/40 + install.
- v3c: started at -j2, restarted at -j6 (user, one-off): 26 min, 0 errors, GLIBC ≤ 2.39; ABI/IDs/exports 40/40,
  Simple view on v3c 3/3 (Minimoog, DX7, Mixer classic-only).
- Packages `tmp/brisbane-u2404.tar.gz` (158 MB), `tmp/brisbane-win64.zip` (290 MB): tarball install.sh in a fake HOME
  40/40/40, uninstall leaves only mimeinfo.cache; T-V33 fresh Wine prefix: install rc 0, 40 + 40 byte-identical,
  cache removed, uninstall rc 0, both folders gone.

## 6. Crosscheck before release (user: "start the crosscheck before release")
- modnotice 0/1161; clang-format 0 in both trees. Spec 0.31: S-C6 (vst3-modern style), T-C8. README (goal 2 status),
  vst3-modern/README ("Code style"), Findings (G33, G34). New G36 (validator last 12-16: rerun started), G37 (release
  checklist undefined: user).
- User: "if you build the tar bundle again i can do a last preview": the tarball from 875a344 is current (no code change
  since); no rebuild.
- G36 closed: validator v3c 40/40, v3w (Wine) 40/40, v3p3 extensive 40/40 (537 tests each).

## 7. Release 0.1.0 (user: "i'll test the tarball first; ok proceed")
- User answers: version 0.1.0, tag v0.1.0; CHANGELOG.md + the same as release notes; GitHub release (user runs it).
- Plugins already report 0.1.0 (`project(BrisbaneVST3 VERSION 0.1.0)`, JucePlugin_VersionString); packages from
  875a344 stay valid (code unchanged since). CHANGELOG.md written; README status line.
- Tag waits for the user's tarball preview.
- User: "tarball looks fine, make the v0.1.0 tag": annotated tag v0.1.0 on 84fa542 (local; user pushes it and creates
  the release).
- User pushed and released. Cleanup check (CLAUDE.md, read-only gh): 1 release (v0.1.0, Latest, not draft/pre; assets
  brisbane-u2404.tar.gz 158397651 B, brisbane-win64.zip 290334122 B = local files), 0 workflows, 0 CI artifacts, no
  .github/: nothing to clean.
