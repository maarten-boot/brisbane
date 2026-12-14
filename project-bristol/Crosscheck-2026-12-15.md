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
