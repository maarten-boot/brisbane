# Brisbane: session handover (2026-12-14)

Read this first in a new session. Then read Plan.md, Spec.md, Tests.md and
Conversation-2026-12-14.md, all in this folder.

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
- Remote: `origin = git@github.com:maarten-boot/brisbane.git`. Public and still empty.
  The repo description has a typo: "a continuation of bristol an brighton" should be "and".
- Branches:
  - `main`: upstream imports only. Tags `upstream-bristol-0.60.11` and `upstream-vst3-2026-12-13`.
  - `modernise`: all the work. Last commit ec61ca2 (P2.4).
- Layout:
  - `bristol-0.60.11/`: pristine reference.
  - `bristol-0.60.11-modern/`: the working tree.
  - `Bristol - VST3/`: the Windows port as delivered.
  - `project-bristol/`: docs and tools.
- First push, by the user, after the move:
  ```
  git push -u origin main
  git push -u origin modernise
  git push origin upstream-bristol-0.60.11 upstream-vst3-2026-12-13
  ```

## After moving the folder
- Delete and rebuild any builds: the configure output and RUNPATHs contain absolute paths. `./tmp` now holds only smoke-test results.
- New Claude memory lives under a new project key. The memories from this session, condensed:
  - **Project name:** Brisbane; keep the original names and IDs.
  - **Git workflow:** no pushing by Claude; temp files in `./tmp`.
  - **Docs location:** `project-bristol/`.
  - **Related projects:** mini-daw and LMW-Synth (see above).

## Tools (project-bristol/tools)
- `build-modern.sh <builddir> [configure args]`: out-of-tree configure, `make -k`, error/warning summary. Install prefix is `<builddir>/inst`.
  Typical: `project-bristol/tools/build-modern.sh $PWD/tmp/bm && (cd tmp/bm && make install)`.
- `smoke-all.sh <prefix> <outdir> [emus...]`: headless Xvfb test. Starts the engine, then the GUI; checks JACK ports and a clean SIGINT exit; writes `summary.txt`.
  Env vars: WAIT, AUDIO. Run without emus for all 43.
- `mkdiff.sh`: diff of the modern tree against the pristine reference.
- `cc-aux.sh`: gcc wrapper producing `-aux-info` files (`AUXDIR=...`), used by `protofix.py` and `krfix.py`, the C23 prototype and K&R converters.

## Status
- **Phase 1 is done.**
  - gcc 15 default build: 0 errors, 225 warnings, none of them type safety.
  - gnu17, no-JACK and JACK-session builds pass.
  - Autotools are modernised and regenerate with `autoreconf -fi`. Generated files are committed.
  - Real bugs fixed: JACK MIDI struct passed by value, wrong JACK MIDI callback parameter, `freeSoundAlgo` misuse, out-of-tree install of the bitmaps.
- **Smoke test:** 38 of 43 emulations pass. ms20, cs80, granular, aks and mixer register no JACK ports, the same as in the original build (Phase 7).
- **Phase 2:**
  - Done:
    - P2.1: iatomic removed.
    - P2.2: JACK Session is opt-in.
    - P2.3: realtime helper `libbristol/bristolrt.c`: SCHED_FIFO, then rtkit, then one log line.
    - P2.4: `startBristol` under pw-jack, JACK detection, exit codes.
  - Open:
    - **P2.5:** ALSA opens `plughw:0,0` directly. It should default to `default`, so PipeWire/ALSA routing works (T-R7).
    - **P2.6:** brighton exits when the engine socket isn't listening yet. It should retry with a timeout (T-R9).
    - **P2.7:** `smoke-all.sh` exists. Mark it done after a full rerun on the final Phase 2 build.
    - T-R3b: user test from a local desktop session. In SSH sessions polkit denies rtkit, which is correct.
- **Next phase:** Phase 3, Linux VST3 build infrastructure (Plan P3.1–P3.6).
  Packaging decision: one shared static core plus thin per-synth targets (40 bundles), keeping the existing CIDs.
  A multi-class module or a single super-synth plugin is revisited in Phase 6. See "Open points" in Plan.md.
- After Phase 2, suggest a crosscheck of Spec.md, Plan.md and the code.
- Once CI and releases exist, run the CLAUDE.md CI/release cleanup check. Currently there are none.
