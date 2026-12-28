# Brisbane: handover (2026-12-28)

Rules, commands and which file to read: top-level `CLAUDE.md`. History: `archive/`.

## State
- Branch `modernise`, not pushed by Claude. Release 0.2.0 published 2026-12-27.
- For the next release (CHANGELOG "Unreleased"): G39 Classic size remembered, G40 movable modules, G41 Makefile.
- 2026-12-28: maximise button on Windows and centred restore fixed; ccb1b9e: on Linux the app itself puts Classic
  at its saved size when it leaves maximised (EmsSynthiAks; also after a start in Simple).
- G39 closed: Classic size tests green on all 40, Linux and Wine (Tests.md, "Results since the archive").
- `make check` / `check-full` proven with the three size tests; the other tests not yet run through it. Side by side:
  `SHARDS=5` and a `DISP0` per run, see `tools/README.md`.
- Docs reorganised the same day: `archive/` holds the old Plan, Tests, Handover, logs.
- Builds: `tmp/v3p3` (this host) and `tmp/v3w` (Windows) apps at ccb1b9e; `tmp/v3c` (Linux for others) at d7c184e.

## Next
1. By hand in mini-daw: a plugin keeps its Classic size and a moved layout in a saved project.
2. Release only when the user asks: `make dist` at the release commit, checks as in archive Plan G38, CHANGELOG,
   tag. From the third release on: CI cleanup check (global CLAUDE.md).

## Open decisions
- GUI direction, JUCE 8 (AGPL), Phases 5-7: Plan.md.
- `tmp/` leftovers of earlier sessions, ask before deleting: see archive Handover, "tmp leftovers".
