# Crosscheck Spec / Plan / Tests / code, end of Phase 2 (2026-12-15, after e466f0b)

## OK (Spec item → Plan → Test → code agree)
- S-B1..S-B9: P1.x done; T-B1, T-B2, T-B4..T-B9 PASS; T-B3 run now: 0 strict-prototype / old-style-definition warnings → PASS.
  No -fcommon / -std=gnu17 / -Wno-error in configure.ac or Makefile.am (S-B2). Warnings 225 ≤ 261 (S-B7).
- S-R1, S-R3..S-R7, S-R9: P2.x done, tests PASS, code matches (`bristolrt.c` uses `sched_priority`; `bAAD "default"`; `connectengine` retry).
- S-N1, S-N2, S-N3: names, env vars, IDs unchanged.

## Doc mismatches, fixed in this commit
- S-R2 said `--disable-jack-session` switch; code has `--enable-jack-session`, default off (both spellings accepted by autoconf). Spec reworded.
- S-R8 said "every emulation" registers ports; 5 never did (original too). Spec now names the Phase 7 exceptions.
- C6 said git layout deferred, diff -ru tracking; git exists now (main = upstream, modernise = work). Updated.
- Tests.md pointed at `project-bristol/tests/` (does not exist); all scripts are in `tools/`. Fixed.
- Plan P0.4 tool list incomplete (krfix.py, cc-aux.sh, smoke-all.sh, connect-wait.sh). Added.

## Gaps needing a decision
- G1 S-N4: 129 modified .c/.h files carry no dated modification notice (GPLv3 §5a). Proposal: one scripted line after each
  file's copyright block, e.g. ` * Modified 2026 by the Brisbane project; see git history.` Separate commit.
- G2 S-N4: no top-level README / CREDITS / COPYING, and the GitHub repo is public now. Proposal: short top-level README
  (what Brisbane is, credits Nick Copeland / Retromelon's TOYZ / LMW-Synth, layout, build), CREDITS, COPYING (GPLv3).
- G3 S-N1 launcher `brisbane` is in Spec but in no Plan phase. Proposal: park under Phase 6 (super synth) or drop.
- G4 T-R3b (rtkit from local desktop session) and T-R4 (bare metal FF) still open: user / later.

## Resolution (2026-12-15)
- G1 done: tools/modnotice.py added the notice to 126 files (T-N1); bristolfwd.h got its own Brisbane copyright; ChangeLog entry.
- G2 done: README.md, CREDITS, COPYING at top level (T-N2).
- G3: launcher parked as P6.8.

# Crosscheck Spec / Plan / Tests / code, end of Phase 2b (2026-12-15, after 7fe811a)

## OK
- S-C1: `.clang-format` (Language C) and `.clang-format-ignore` exist; `clang-format --dry-run` over the tracked .c/.h → 0 warnings (T-C1).
- S-C2: 222 `-g0` objects identical across the reformat (T-C2); smoke 38/43, same per emulation as P2.7 (T-C3).
- S-C3: clang 21 → 0 errors (T-C4).
- S-C4: `.git-blame-ignore-revs` holds exactly the 12 `P2b.3` commits, all ancestors of HEAD; `mkdiff.sh -f` works (T-C5).
- C3: `bristol-0.60.11/` and `Bristol - VST3/` unchanged since ef4b6b0.
- Re-run after the reformat: T-B3 (0 strict-prototype/old-style warnings), T-B5 (gnu17), T-B8 (`--disable-jack`, 158 warnings): all rc=0. T-N1: 0 files need a notice.

## Doc mismatches, fixed in this commit
- Findings: clang suspect line numbers were off by one after the notice commit d9f1fe6. Updated; the line numbers now name the commit they apply to.
- Tests T-N1 gave the old count (126); now also records 316 after Phase 2b. T-B3/T-B5/T-B8 re-run noted.
- Handover gave 225 warnings as current and `tmp/bm` as the current build; now marked as the Phase 2 state.
- Spec version line not bumped for S-C → 0.2.
- `bristol-0.60.11-modern/ChangeLog` and top-level README.md did not mention Phase 2b → one entry each (public on next push).

## Gaps
- G5 S-C3 covers clang only. gcc 15 warnings that look like real bugs were never listed: sequence-point (3), aggressive-loop-optimizations (array overrun),
  stringop-overread, nonnull, tautological-compare, restrict (3). Now listed in Findings ("Suspect code"); fixing them = behaviour change → Phase 7 or a separate bug-fix step, user decision.
- G6 User preference (raised during this crosscheck): always braces on if/else/for/while/do bodies. Planned as P2b.7 (todo), guarded by identical objects.
- G7 T-R3b and T-R4 still open (user / bare metal), unchanged.
