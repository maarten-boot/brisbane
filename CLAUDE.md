# Brisbane: notes for Claude

Bristol/Brighton 0.60.11 revived, plus 40 synths as VST3 plugins and standalone apps (JUCE 7.0.12, GPLv3).
Work on branch `modernise`. **Claude never pushes**: give the user the push command.

## Read
- Start: `project-brisbane/Handover.md` only. The rest on demand, by section (`grep -n`), not whole.
- `Plan.md` open work, `Spec.md` requirements (S-...), `Tests.md` test index (T-...), `Findings.md` known bugs.
- `tools/README.md` what each script does, and gotchas. `archive/` finished work and old results: only by grep.
- App window: `vst3-modern/common/BjStandaloneApp.cpp`; editor and views: `BjEditorHost.h`, `BjSimpleView.h`,
  `BjSchematicView.h`; one synth: `vst3-modern/synths/<name>/Source/`.

## Build and test
- `make` lists all: `make windows|linux|host`, `-vst` / `-bin`, `SYNTHS="A B"`. At most `JOBS=2`.
- After every change build for Ubuntu 24.04 too: `make linux` (or with `SYNTHS=`), after the host build, not beside it.
- `make check`: 5 synths. `make check-full`: all 40, before a release or once at the end of a change in `common/`.
  One test: `make check CHECK=classic-size SYNTHS=SID`.
- Prove a new or changed test on 1-3 synths first; never go to 40 with a test that is not green there.
- No edits of tracked files while a build runs. Temporary files in `./tmp/`; remove your own afterwards.
- `clang-format -i` touched C/C++ in `vst3-modern/`; always `{}`.

## Keep it cheap
- Print counts and the first failures, never whole logs or `pgrep -a` of compiler lines. Few screenshots.
- A test result goes in `Tests.md` once; Plan, Handover and the daily log only point to it.
- Handover stays under 5 KB: state, next, how to run. Move finished Plan items to `archive/Plan-2026-12.md`.
- One task per session; suggest `/clear` after it, with Handover.md up to date.
