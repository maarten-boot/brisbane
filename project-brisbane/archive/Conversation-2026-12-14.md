# Conversation log — 2026-12-14

## 1. Request
User: inspect the current directory. One path holds the original Bristol code, which no longer compiles on modern Linux because of changes in realtime handling. The other holds a Windows-only VST3 port.
Goals:
1. Make the original compile on this platform.
2. Build a VST3 for Linux.
3. Possibly macOS later.
Order: inspect and report first, then plan and spec, then step through changes with tests.

## 2. Inspection
- Surveyed both trees and test-built a copy of the original in the scratchpad.
- Build result: original fails under gcc 15 because of its C23 default, not because of realtime code. It builds with `-std=gnu17 -fcommon` plus relaxed error flags.
- JACK path not compiled: no JACK headers installed. JACK Session API and SCHED_FIFO code identified.
- VST3: Brighton GUI code copied verbatim, DSP re-implemented in C++, JUCE 7.0.12 missing, Windows code isolated behind `_WIN32` guards.
- Full detail: `Findings.md`.

## 3. Decision
User: write findings to `project-bristol/` in the current directory. Git handled later. Both sources come from SourceForge (tar.gz/rar), are GPL, and are to be uploaded to the user's GitHub later.
- Created `project-bristol/Findings.md` and this log.
- Plan.md, Spec.md and Tests.md are deferred until the open decisions are settled.

## 4. JACK dependencies
- I have no root, so I gave the user the apt commands for `libjack-jackd2-dev`, `pipewire-jack` and the JUCE dependencies.
- User installed them. `ulimit -r` returns 0. Host is a KVM/libvirt VM.

## 5. Rebuild with JACK and runtime test
- Compile blocker found: `alsa/iatomic.h` no longer exists in alsa-lib. Removing the unused include fixes the build.
- Runtime under PipeWire:
  - `startBristol` overrides `LD_LIBRARY_PATH`, which defeats `pw-jack`, so it fails.
  - Running engine and GUI directly works.
- Realtime: every `SCHED_FIFO` request is refused (`ulimit -r 0`). Engine falls back to normal scheduling. No rtkit support.
- Updated `Findings.md`, section "JACK build + runtime test".

## 6. Plan review
- Plan drafted in the sidebar.
- mini-daw (github.com/maarten-boot/mini-daw) added as the test host for VST3, driven by its `--script` mode.
- User: "Start the plan".

## 7. Phase 0 done
- Working copy `bristol-0.60.11-modern/`.
- Spec.md, Plan.md and Tests.md written.
- Helper scripts added. Baseline: 261 warnings.

## 8. Phase 1 started
- Errors went from 4286 to 113. Details in Plan.md, under "P1 progress log".

## 9. Side question: super synth
- User asked about documenting all Bristol modules and building one "super synth" that configures itself dynamically.
- Answer: every emulation already lives in one engine binary, and the operators describe themselves (bristolOPSpec), so a dump tool can generate the module documentation. The wiring between modules, however, is hard-coded C in each bristol<synth>.c.
- Proposed new Phase 6:
  1. Module dump and documentation.
  2. Wiring documentation.
  3. Data-driven patch engine (load at start first, change at runtime later).
- Waiting for the user's OK before adding it.

## 10. Rejected edit
- User rejected a tool call that added configure wrappers to 6 panel files.
- The edit had nevertheless been applied. I reverted it.
- Same result reached without any panel edits, by retyping the unused template slot in brighton.h.

## 11. Super-synth inspiration
- User pointed to github.com/maarten-boot/software-synth-LMW: matrix view and 9P remote access.
- Read its README and spec. Concepts: normalled patch + cables, pin matrix, dotted parameter paths = 9P files, lock-free cable queue, MCP over 9P, validate-vst3.sh.
- Added Phase 6 (P6.1–P6.7) to Plan.md and S-X1–S-X7 to Spec.md.

## 12. LMW licence
- User: LMW-Synth's AGPLv3 comes from JUCE or another dependency. Confirmed in its THIRD_PARTY.md: JUCE 9.0.5 is used under its AGPL option. The VST3 SDK is MIT (2025).
- Spec note updated: keep the Phase 6 core in plain C/C++ so Bristol stays GPLv3.

## 13. Panel files and git
- User: editing panel files is OK where needed.
- Git advice given: one repository containing everything, with the delivered sources imported unchanged and tagged, and binaries kept to Releases.
- P1.2: krfix.py converted 73 K&R definitions (log: `logs/p1.2-krfix.txt`). Errors now 53.
- User: "git init on the top-level dir". Done: `git init -b main`, plus a `.gitignore` that excludes `.vst3` bundles, autotools/CMake build output and logs, but keeps the porter's audit/validator logs and `project-bristol/logs`.
- No commits yet. Waiting for the user's OK on the commit layout.

## 14. Commits and project name
- Commits made:
  - main: 99e100c, Bristol 0.60.11 import, tag `upstream-bristol-0.60.11`
  - main: d36b366, VST3 sources import, tag `upstream-vst3-2026-12-13`
  - modernise: eb77ca4, unchanged working copy
  - modernise: 91fa9bb, Phase 0 + Phase 1 work in progress
  - Repository size after gc: 8 MiB.
- User idea: name the project "Brisbane", a play on Bristol and Brighton, crediting the origins clearly.
- GitHub search for "brisbane synth/vst" found no clash.
- Proposal sent to the user.

- Decision: project name Brisbane recorded as S-N1–S-N4 in Spec.md. Phase 1 continues.

## 15. Phase 1 compile done, remote, unfinished synths
- The default gcc 15 build passes: 0 errors, 233 warnings. Real bugs fixed are listed in Plan.md.
- User added the remote git@github.com:maarten-boot/brisbane.git. Claude cannot push and gives push commands instead. Temp files go in ./tmp (gitignored).
- smoke-all.sh: 38 of 43 pass. ms20, cs80, granular, aks and mixer register no JACK ports, the same as in the original build.
- User: add all unfinished synths to the todo plan. Added as Phase 7.
- User: continue with Phase 2 after the commit.

## 16. Phase 2 started
- P1.6/P1.7: configure.ac modernised, autoreconf OK. Builds pass with gnu17, no-JACK and with JACK session.
- P2.2: JACK Session is now opt-in.
- P2.3: realtime helper tries SCHED_FIFO first, then rtkit, otherwise logs one clear line. rtkit refuses over SSH (polkit, remote session). That is correct; a local-session test is left to the user (T-R3b).
- P2.4: startBristol keeps LD_LIBRARY_PATH (pw-jack works now), detects JACK by grepping the binary, uses exit 1 and an exact port probe.
- User asked: VST3 as separate binaries, or one binary that configures itself by its file name (symlinks), including on Windows/mac? Answer and decision are under Plan.md "Open points".
- User is moving the repo to a path with GitHub config. Wrote Handover.md and kept cc-aux.sh in tools/. Deleted stale builds (absolute paths) from ./tmp and the scratchpad; kept the smoke-test results in ./tmp.

## 17. Session resumed after folder move
- Read Handover.md, Plan, Spec, Tests. Memories recreated under new project key.
- `git ls-remote origin` → Permission denied (publickey) from Claude's shell: no SSH key here. First push still pending, by user.
- User pushed main, modernise and both tags. Verified via gh; repo description typo fixed. No releases, no CI artifacts.
- Rebuilt in tmp/bm after the move: 0 errors, 225 warnings (unchanged).

## 18. P2.5 ALSA default device
- `bAAD` changed from plughw:0,0 to `default`; help/README defaults updated. smoke-all.sh got ENGARGS.
- T-R7 PASS: default, plughw:0,0 override and pulse all work. On this VM `default` is dmix (no pipewire-alsa package).
- Note for crosscheck: S-N4 dated modification notices not yet in any modified original file.
