# Conversation log 2026-12-24

## 1. Window and view: 40-synth runs (continued from 2026-12-23 §10)
- Full v3p3 build OK (no new warnings in common/). First 40-synth runs: T-V47 40/40, T-V36/T-V37 40/40, T-V31
  contrast report 40/40 (new On-button pair 21:1), T-V48 PASS; T-V49..T-V52 15/40, T-V39..T-V45 24/40.
- Found: the "maximise through JUCE, then let go" trick did nothing for 25 synths (Classic stayed maximised; ARP Axxe
  reproducible) → the app now sends _NET_WM_STATE remove MAXIMIZED_HORZ/VERT itself (dlopen'd libX11, EWMH client
  message to the root), whatever JUCE's flag says.
- Found: the first BRISBANE_EDITOR line still came before the window manager's maximise on a busy host (window at the
  5 %-smaller size) → clicks at stale button positions. The window now tells the editor when a maximise / restore step
  is still to run (WindowHooks::windowBusy); the announce waits for it as well as for still bounds.
- Found: Compact cut 3 names (BME-700 "Filter Tracking Amount", Granular "Noise to Duration Scatter", MS-20 "ESP
  Bandpass OUT") → short forms Amount/Amt, Tracking/Trk, Duration/Dur, Scatter/Scat, Bandpass/BP.
- ARP Axxe, ARP Odyssey, Minimoog T-V49..T-V52 PASS after the first two fixes; full rebuild for the 40-synth rerun.
- Rerun 1 (after the two fixes): T-V49..T-V52 29/40, T-V39..T-V45 24/40; T-V47, T-V36/T-V37 40/40. Causes:
  - the window manager had not maximised yet when the announce printed (JUCE's request sent, WM slow, or the window
    not yet mapped at start-up, when a request is ignored) → busy also while a fill view's window does not cover the
    work area; the app asks the WM directly and again every 700 ms (at most 8 times); announce waits up to ~10 s.
  - narrow Classic panels (Rhodes Bass Piano 290 px) overlapped the header buttons → Classic is at least as wide as
    the header (`headerMinWidth()`, 798 px with Preset, Schematic and Options), the panel centred on white.
- Subsets (Solina, Stratus, Axxe, Rhodes Bass, Bit One, OB-Xa, Minimoog) PASS on window + simple; full rebuild + rerun.
- Final (v3p3 full rebuild): T-V49..T-V52 40/40, T-V39..T-V45 40/40, T-V47 40/40, T-V36/T-V37 40/40, T-V31 40/40,
  T-V48 PASS. Spec 0.27, Tests, Plan (Window and view done) updated. Committed (see git log).

## 2. Crumar Bit One parameter names (P4.7)
- New session after /clear; handover read; branch already pushed.
- `synths/CrumarBitOne/Source/BitOneNames.h`: 200 names from Bristol README "CRUMAR BIT-1, BIT-99, BIT-100" data-entry
  list; host names "Lower …"/"Upper …"; ids a_pN/b_pN unchanged. B1_INACTIVE → "Unused nnn"; NO_LOAD/internal →
  "Reserved …"; `BjModules.h` placeholder list + "reserved" (no other synth has the word).
- Names tuned for the classifier: 65 "Split Upper Key Shift", 122 "MIDI Layer 2 Key Shift" (no stray VCO module),
  109 "Debug Mode" (not VCA), 68 "MIDI Wheel Depth"; 34 "Noise Level" goes to NOISE.
- Bit One schematic: 20 block + 40 edge section links "000 .. 019" etc. → module names (LFO 1, VCO 1, VCF, …).
- v3p3 Bit One rebuilt; T-V47, T-V39..T-V45, T-V46, T-V49..T-V52, mini-daw PASS; T-V44, T-V48 PASS. New T-V53.
- Note: `common/BjModules.h` changed → next full build recompiles every editor (no behaviour change elsewhere).

## 3. BassMaker / Synthi module order (P4.7)
- `BjModules.h` group(): OTHER modules of a family of 8+ (first word + word count by spaces; tokens split "Ch1" so
  they were not used) sort after the rest. Only BassMaker and EmsSynthiAks change (diff of all name lists).
- `check-bjmodules.cpp`: "family order" case (old classifier FAILs) and "Reserved" placeholder case. T-V54.
- v3p3 BassMaker, EmsSynthiAks rebuilt: T-V39..T-V45, T-V47 PASS; screenshots show globals first.

## 4. Crosscheck after P4.7 (user: "yes, do the crosscheck")
- Scope S-V19..S-V21, T-V38..T-V54, Plan P4.7, README. Result in Crosscheck-2026-12-15.md "after P4.7".
- Fixed docs: Spec 0.29 (sections wording, what the Simple view lacks, Bit One paragraph place), Plan boxes, README P4.7.
- New gaps: G30 faders without keyboard focus (code), G31 Windows S-V21 uncompiled, G32 Bit One value display.
  Plan "After the P4.7 crosscheck" lists the next steps.

## 5. G30 fix (after /clear, "continue")
- Push confirmed (origin/modernise = 6a23998).
- `BjSimpleView.h` addControl: faders `setWantsKeyboardFocus(true)`. Selftest: every control wants focus (NOFOCUS),
  Up on a fader at its minimum raises the parameter (NOKEY). Buttons/combos take focus by JUCE default.
- v3p3 Minimoog app rebuilt; check-simple-view: run 1 FAIL (audio device not opened → keys notes=0, follow-on
  no-simple-1: sound-server flake, not G30), run 2 PASS (3 cycles, selftest PASS, keys PASS).
- Next: full v3p3 rebuild + 40-synth regressions.

## 6. Full v3p3 rebuild; G32 (user: "pushed; show Bit One values in Bristol ranges")
- v3p3 full rebuild at 568a962: 72 min, 0 errors.
- G32: Bit One address parameters get stringFromValue/valueFromString (panel entry display value; typed value →
  middle of its step). Storage stays 0..1: states, automation, engine unchanged. 0/1 addresses stay faders.
- New `tools/check-bitone-text.py` (T-V55): 400/400 PASS (float32 emulation needed: Pan Mono 0.78 → 78 as in C).
- Bit One rebuilt: mini-daw PASS, Simple view PASS, screenshot shows integers.
- Next: 40-synth regressions on v3p3.
- Regressions on v3p3 (fc5a9ac): Simple 40/40, Schematic 40/40, Window 40/40. check-presets.sh ran 0 synths (stale
  grep after the schematic argument) → fixed; T-V46 38/39, Bit One flake once (G33), 3 reruns PASS.

## 7. Release preparation round 1: clang-format (user: "start the clang-format round")
- Bristol tree: 0 deviations against its config (InsertBraces already on): nothing to do, round 2 also done there.
- vst3-modern: C files (BrightonShim/Backend/C.c, brighton/*.c) tab Allman like Bristol; C++ porter code mixed
  (if-brace attached 209 vs own line 218; 80 vs 120 cols). Trials: every config changes ~50% of porter lines.
- User decisions: C++ one style for all (common/ style, recommended); C files exact Bristol config (recommended).
- BreakStringLiterals off (first try split long literals: only non-whitespace change). Second pass changed 24 files,
  third 0. 819 files, 75k+/51k-, whitespace-stripped identical. 4 commits + blame-ignore; S-N4 notices on 502 files.
- Next: full v3p3 rebuild + regressions, then round 2 (braces).
- v3p3 rebuilt after round 1: 70.5 min, 0 errors. simple-view 40/40, schematic-view 40/40; rest running.
- User: handover before reboot; round 2 approved to start after round 1 tests pass.
- Round 1 regressions done: all PASS except audit Jupiter8 49/52 → built at 3fe157f in a worktree: same 3 failures,
  so pre-existing (G34). Handover rewritten for the reboot; round 2 next.

## 8. Release preparation round 2: braces (user: "continue")
- `InsertBraces: true` in both sections of vst3-modern/.clang-format. 468 files, +22261 (all `{`/`}` lines), 9 lines
  changed = trailing comment alignment. Stable in one pass. 4 commits, blame-ignored. modnotice --check clean.
- Full v3p3 rebuild + regressions started (tmp/fmt2).
- Round 2 regressions (2026-12-25): build 3.5 h (every target recompiled JUCE), 0 errors. All PASS except G34 (same),
  G33 again (2 of 4 runs: footage addresses), Rhodes view-switch click once (3 reruns PASS).

## 9. G33 Bit One footage race (2026-12-25, user: "fix the Bit One footage race first")
- Cause: preset box sets params (message thread); audio thread pollHostParams applies ascending, 95/96 exclusivity
  enable then clears footages after the first (p26/p38 → 0) at a random time vs the selftest read. Panel (Bristol)
  keeps them: exclusivity reads the scratchpad, not written while MEM_LOADING; Bristol's enable branch is dead code.
- Fix: `bj::PresetBackend::loadPhase(bool)` (optional, called around Presets::load); Bit One `presetLoading_` /
  `presetLoadDone_` atomics → pollHostParams sets `memLoading_`; applySlotToLayer (program change) too; harmonics
  and 95/96 skip exclusivity while `memLoading_`.
- Audit test: 2 new checks (load keeps footages; edit stays exclusive). Negative check: fix off → BROKEN (26, 38 = 0).
- T-V46 Bit One 8/8; T-V39..45, T-V47, mini-daw, T-V55, audit PASS.
