# Brisbane: handover (2026-12-28)

Rules, commands and which file to read: top-level `CLAUDE.md`. History: `archive/`.

## State
- Branch `modernise`, not pushed by Claude. Release 0.2.0 published 2026-12-27.
- For the next release (CHANGELOG "Unreleased"): G39 Classic size remembered, G40 movable modules, G41 Makefile.
- 2026-12-28: maximise button on Windows and centred restore fixed; ccb1b9e: on Linux the app itself puts Classic
  at its saved size when it leaves maximised (EmsSynthiAks; also after a start in Simple).
- `tools/check-all.sh` (`make check`) is new: tried only with stand-in scripts, not yet with the real tests.
- Docs reorganised the same day: `archive/` holds the old Plan, Tests, Handover, logs.
- Builds: `tmp/v3p3` (this host) and `tmp/v3w` (Windows) apps at ccb1b9e; `tmp/v3c` (Linux for others) at d7c184e.

## Next
1. Tests for ccb1b9e, not run yet on all 40: `make check-full CHECK="classic-size window-view classic-size-win"`.
   Done so far: EmsSynthiAks 12/12, Mixer. Put the result in Tests.md T-V58, close G39 in Plan.
2. By hand in mini-daw: a plugin keeps its Classic size and a moved layout in a saved project.
3. Release only when the user asks: `make dist` at the release commit, checks as in archive Plan G38, CHANGELOG,
   tag. From the third release on: CI cleanup check (global CLAUDE.md).

## Open decisions
- GUI direction, JUCE 8 (AGPL), Phases 5-7: Plan.md.
- `tmp/` leftovers of earlier sessions, ask before deleting: see archive Handover, "tmp leftovers".
