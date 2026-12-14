# Bristol modernisation — Plan

Status legend: [ ] todo, [~] in progress, [x] done. Spec refs in brackets.

## Phase 0 — Setup
- [x] P0.1 Working copy `bristol-0.60.11-modern/`, build artefacts removed [C3, C4]
- [x] P0.2 Spec.md, Plan.md, Tests.md in `project-bristol/`
- [x] P0.3 Baseline: build log + warning count of unmodified copy with permissive flags [S-B7]
- [x] P0.4 Helpers: `tools/mkdiff.sh`, `tools/build-modern.sh` (out-of-tree), `tools/protofix.py` [C6]
  - Baseline (permissive gnu17 + JACK): 261 warnings, `logs/baseline-p0-permissive-jack.make.log`
  - Default gcc 15 start: 4286 errors

## Phase 1 — Original builds on gcc 15 / C23
- [~] P1.1 Prototypes for empty-parameter declarations (bristolmalloc*, bristolfree, bristolbzero, bristolOPinit, cleanup, bristolAlgo, bristolMidiSend*) [S-B3, S-B4]
- [ ] P1.2 Typed K&R parameters (audioGUI*, audioEngine*, bRoutines, bristolcdefs, midiRoutines, socketToolKit, inetClient) [S-B3]
- [ ] P1.3 Missing declarations (doPitchWheel, others found) [S-B3]
- [ ] P1.4 Remaining type errors in brighton*/bristol* files [S-B1]
- [ ] P1.5 Single definition of globals, build with default `-fno-common` [S-B5]
- [ ] P1.6 `autoreconf -fi`, configure.ac refresh [S-B8]
- [ ] P1.7 Verify gnu17, JACK/no-JACK builds, warning count [S-B6, S-B7, S-B9]

### P1 progress log
- protofix.py from gcc `-aux-info`: 305 declarations in 84 files given real prototypes; 55 never-defined legacy decls left as is.
- `include/bristol/bristolfwd.h`: forward typedefs so header prototypes do not depend on include order.
- Typed callbacks: bristolOPDestroy/Reset, bristolVoiceAlgo/Destroy (bristol.h); palette initialise;
  brightonAppRoutine, brightonPanelRoutine, brightonEventHandler, brightonDeviceConfigure (brighton headers).
- `bristolmalloc/0` K&R → typed; `bristolbzero(void *, int)`.
- Real bug fixed: `struct brightonDevice` (non-existent tag) → `struct BrightonDevice`.
- Panel template `configure` slot is never called (libbrighton installs configurePanel); typed as app routine, panel files untouched.
- Errors: 4286 → 113.

## Phase 2 — Realtime and audio runtime
- [x] P2.1 Remove `alsa/iatomic.h` [S-R1] (done early: blocked compile)
- [ ] P2.2 `--disable-jack-session` [S-R2]
- [ ] P2.3 Portable sched_priority + rtkit fallback + clear log [S-R3, S-R4]
- [ ] P2.4 startBristol LD_LIBRARY_PATH, JACK detection, exit code [S-R5, S-R6]
- [ ] P2.5 ALSA default device [S-R7]
- [ ] P2.6 brighton waits for engine socket [S-R9]
- [ ] P2.7 Headless test runner over all emulations [S-R8]

## Phase 3 — Linux VST3 build infrastructure
- [ ] P3.1 VST3 work tree + top-level CMake, JUCE 7.0.12 pinned [S-V1, S-V2]
- [ ] P3.2 Shared brighton static library [S-V3]
- [ ] P3.3 Hidden visibility / version script [S-V4]
- [ ] P3.4 Platform temp/log paths [S-V5]
- [ ] P3.5 Linux bundle layout + install target [S-V6]
- [ ] P3.6 Keep Windows cross build working [S-V7]

## Phase 4 — Linux VST3 validation
- [ ] P4.1 Build all 40, audit tests [S-V11]
- [ ] P4.2 VST3 validator [S-V8]
- [ ] P4.3 mini-daw script tests: load, render, two plugins, reopen, state [S-V4, S-V9, S-V10]
- [ ] P4.4 ASan: Brighton teardown heap overflow [S-V10]

## Phase 5 — Later (separate decisions)
- [ ] JUCE 8 [S-L1]; macOS [S-L2]; libbristol wrap [S-L3]; GitHub publication [S-L4]

## Phase 6 — Module reference and "super synth" (after phase 2)
Inspiration: LMW-Synth (github.com/maarten-boot/software-synth-LMW): normalled patch + cables, pin matrix, dotted parameter paths = 9P files, lock-free cable queue, MCP over 9P.
- [ ] P6.1 Dump tool: instantiate every palette operator, print bristolOPSpec (name, description, params, IO) → generated `docs/modules.md` [S-X1]
- [ ] P6.2 Wiring reference per emulation: extract the hard-coded routing of each `bristol<synth>.c` into a patch description (normalled patch) [S-X2]
- [ ] P6.3 Patch format: operators + cables + levels; dotted parameter paths (`dco1.wave`) [S-X3]
- [ ] P6.4 Generic patch engine: runs any patch file; validate by rendering original vs patch-file version of an emulation [S-X4]
- [ ] P6.5 Runtime re-patching: cable/operator changes via lock-free queue, audio thread without locks/alloc [S-X5]
- [ ] P6.6 Remote control: 9P server exposing patch + parameters as files (alongside Bristol's own TCP control protocol); optional MCP bridge [S-X6]
- [ ] P6.7 Generic matrix / schematic GUI (new UI: white background, WCAG contrast presets) [S-X7]

## Open points
- VST3 sound: keep C++ re-implementations for now (assumed yes).
- Realtime tests: VM now; bare metal later.
