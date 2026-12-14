# Brisbane: session handover (updated 2026-12-15)

Read this first in a new session. Then read Plan.md, Spec.md, Tests.md and
the latest Conversation-YYYY-MM-DD.md and Crosscheck-2026-12-15.md, all in this folder.

## What the project is
- **Brisbane** is a continuation of Bristol/Brighton 0.60.11 (Nick Copeland, GPLv3+) and of the
  Windows VST3 port of 40 synths by Retromelon's TOYZ (JUCE 7.0.12). The name is a joke on Bristol/Brighton.
  Credit the origins clearly. Keep the original binary names, env vars and VST3 PLUGIN_CODEs/CIDs (Spec S-N1..S-N4).
- Goals, in order:
  1. Original builds and runs on modern Linux. Phases 1–2.
  2. Linux VST3. Phases 3–5.
  3. macOS, later.
  4. Super synth: module docs plus a dynamically configured engine holding all synths. Phase 6, inspired by LMW-Synth.
  5. Finish the unfinished emulations. Phase 7, a todo list; we decide later what to finish.
- Platform: Ubuntu 26.04 KVM/libvirt VM.
  - gcc 15 (C23 default), autoconf 2.72, automake 1.18.1.
  - PipeWire 1.6.2 with pipewire-jack; JACK2 1.9.22 headers.
  - `ulimit -r 0`; rtkit is running.
  - Claude has no root.

## Working rules agreed with the user
- Caveman-style replies; user's global CLAUDE.md applies (logs, Plan/Spec/Tests, contrast rules, CI cleanup warnings).
- Docs live in `project-bristol/`, not `docs/planning/`.
- Keep a daily log in `project-bristol/Conversation-YYYY-MM-DD.md`. Trace tests to Spec items.
- **Claude never pushes.** After commits, give the user the exact `git push` commands. Claude has read-only `gh` access for monitoring.
- Temporary files, builds and test output go to `./tmp/` at the repo top level (gitignored), so the user can reach them.
- Commits end with `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.
- Editing Brighton panel files is fine where needed. Restyling panels is out of scope.
- The user's related repos:
  - github.com/maarten-boot/mini-daw: the VST3 test host, scriptable with `--script`.
  - github.com/maarten-boot/software-synth-LMW: matrix view, 9P remote access, MCP. Its AGPL comes from JUCE 9; keep the Brisbane core plain C/C++ and GPLv3.
- JUCE 7.0.12 is GPLv3. JUCE 8/9 open source is AGPLv3, so a move to it would be a later, separate step.
- The user does not plan commercial use.

## Repository
- Remote: `origin = git@github.com:maarten-boot/brisbane.git`, public. User pushes; Claude's shell has no SSH key (verify with read-only `gh api`).
- Branches:
  - `main`: upstream imports only. Tags `upstream-bristol-0.60.11` and `upstream-vst3-2026-12-13`.
  - `modernise`: all the work. See `git log`.
- Layout:
  - `bristol-0.60.11/`: pristine reference.
  - `bristol-0.60.11-modern/`: the working tree.
  - `Bristol - VST3/`: the Windows port as delivered.
  - `project-bristol/`: docs and tools.

## Memory
Claude memory (this project key) holds: project name, git workflow, docs location, related repos,
and "suggest /clear with an updated Handover.md at break points".

## Tools (project-bristol/tools)
- `build-modern.sh <builddir> [configure args]`: out-of-tree configure, `make -k`, error/warning summary. Install prefix is `<builddir>/inst`.
  Typical: `project-bristol/tools/build-modern.sh $PWD/tmp/bm && (cd tmp/bm && make install)`.
- `smoke-all.sh <prefix> <outdir> [emus...]`: headless Xvfb test. Starts the engine, then the GUI; checks JACK ports and a clean SIGINT exit; writes `summary.txt`.
  Env vars: WAIT, AUDIO, ENGARGS. Run without emus for all 43.
- `mkdiff.sh`: diff of the modern tree against the pristine reference.
- `connect-wait.sh <prefix> <outdir> [emu]`: T-R9, GUI before engine and no-engine timeout.
- `modnotice.py [--check]`: S-N4 modification notices; re-run after each phase, `--check` before a release.
- `cc-aux.sh`: gcc wrapper producing `-aux-info` files (`AUXDIR=...`), used by `protofix.py` and `krfix.py`, the C23 prototype and K&R converters.

## Status
- **Phase 1 done. Phase 2 done** (P2.1–P2.7). Smoke 38/43, identical to Phase 1; ms20, cs80, granular, aks, mixer → Phase 7.
  Default build: 0 errors, 225 warnings. Builds live in `tmp/bm` (prefix `tmp/bm/inst`).
- Open for the user: T-R3b (rtkit from a local desktop session). Later: T-R4 (bare metal).
- Crosscheck at end of Phase 2 done (`Crosscheck-2026-12-15.md`); G1/G2 done (notices, README/CREDITS/COPYING), launcher parked as P6.8.
- **Next: Phase 2b**, style normalisation, no functional change (Plan.md):
  - user decision: braces on their own line (majority custom), `else` on own line, return type on own line, tabs, 120 columns.
  - clang-format 21 and clang 21 are installed. Pick details by trial on samples (least churn).
  - prove no change: identical object code (`-g0`), smoke 38/43; `.git-blame-ignore-revs`; mkdiff option to format both trees.
  - clang check build (P2b.2): fix real warnings only.
  - after 2b: re-run `modnotice.py` (reformat touches every file → many more "modified" files).
- **Then Phase 3**, Linux VST3 build infrastructure (P3.1–P3.6): shared static core plus 40 thin per-synth targets, keep CIDs.
- Once CI and releases exist, run the CLAUDE.md CI/release cleanup check. Currently none.
