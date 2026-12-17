# Conversation 2026-12-17

## 1. Crosscheck commit, P4.3 mini-daw script tests (continued from 2026-12-16)
- Reconfigure builds finished: `BRISBANE_SYNTHS` empty in v3p3/v3c/v3w; validator 40/40 each, v3c ABI 40/40. Crosscheck committed (c875a92).
- User: start P4.3 after the commit. mini-daw `--script` has `export-audio` (offline render, no audio device needed), project.json
  stores the instrument state (base64 VST3 component state = JUCE `VC2!` XML with APVTS `<PARAM>`s).
- New `tools/audiocheck.py` and `tools/minidaw-vst3.sh` (T-V8..T-V11). First full run 37/39: knob change first set values to
  0/1 (Minimoog silent, weak test) → now halves every parameter; SID change only 2.3 dB on the envelope → spectrum compare added
  (24 dB); CrumarBitOne no change at all: its sound state is `engineBlob`, loaded after APVTS → knob=n/a (G19).
- Limits: same state max 2.7 dB (Hammond B3, random), change min 6.4 dB (Rhodes 73): SAME = DIFF = 4.5 dB.
- Result: v3p3 39/39 + Mixer SKIP, v3c 39/39 (renders bit-identical to v3p3); T-V9 19/19 groups (18 pairs + 1 triple), ~30 s.
- New gaps: G19 host automation untested (mini-daw has no parameter command), G20 Hammond B3 not reproducible.

## 2. G19: parameter command for mini-daw
- User: yes, have the mini-daw session add it to its todo list. Message sent to the only peer session ("Handover planning document"):
  it answered it is alsamodular-ams, nothing added; no mini-daw session running, so still pending. Requested command: `param <track> <id> <value>` as host automation (setParamNormalized + process parameter queue), id by
  ParamID or title, normalized value; extras: read back via state, `params <track>` list. Todo only, no implementation.
- mini-daw session started; request sent again. Reply: added as P38 in mini-daw Plan.md (todo, commit d985113 on mini-daw main, not
  pushed). mini-daw path unchanged as sibling (`../mini-daw/build/src/mini-daw`, binary from 2026-11-27; P4.3 ran with it).

## 3. Crosscheck after P4.3 (user: "do the crosscheck")
- Docs ↔ code match; rerun Minimoog + SID+Juno PASS; no writes outside the outdir (a `/tmp/GMfifo*` pipe belonged to another
  session's `make -j2`). Fixed: Spec 0.11 (S-V9 offline render vs real-time playback), Handover status. Gaps G19, G20 listed.

## 4. P4.4 ASan: Brighton teardown (user: "start P4.4")
- Porter's note: `bjDestroy()` skips `brightonRemoveInterface()` (heap error under ASan); window kept alive, reused. All 40 `bjDestroy` identical.
- New native test `vst3-modern/brighton/teardown_test.c` (`-DBRISBANE_TEARDOWN_TEST=ON`, target `Bristol<synth>_teardown`, T-V23) and
  `tools/check-brighton-teardown.sh`. ASan build `tmp/v3asan` (Debug, C only sanitized).
- BitOne reproduced at once: heap-use-after-free, not an overflow. `brightonDestroyWindow` closed (freed) the display before freeing
  bitmaps whose colours go through the display palette; `brightonRemoveInterface` destroyed the last window twice and passed the freed
  window to `cleanout()`. Native Bristol hid both: its `cleanout()`/`clearout()` call `exit()`. Fixed in the modern libbrighton
  (display closed last, single destroy, `cleanout(0)`). BitOne 1 cycle: ASan clean.
- All 40 (`check-brighton-teardown.sh`, T-V23): first 35/40, 4 null `findSynth` in destroy callbacks + DX7 create crash: the harness
  lacked `bjInitSynth()` (editor calls it first). Then 38/40: BitOne `scratchpad0..4[ACTIVE_DEVS]` written at index 234/235
  (global-buffer-overflow write), HammondOrgan callback reads panel 0's location table with the synth-wide index (read overflow).
  Both fixed in the Bristol tree (also run in the plugin's create path). Result 40/40; clang-format clean; S-N4 notices present.
- Leaks with `LEAKS=1`: 0.7–4.3 MB per teardown (panel init never freed). `bjDestroy` unchanged (window kept and reused).
- User: "Both, ASan first": (A) ASan build of the 40 plugins and mini-daw tests under ASan, then (B) real teardown in `bjDestroy`.
- Full ASan build `tmp/v3asan` (RelWithDebInfo: no JUCE asserts; C and C++ sanitized; teardown targets kept). New
  `tools/asan-minidaw.sh`: MINIDAW wrapper, libasan preloaded into the unsanitized mini-daw, reports in `$ASAN_LOG_DIR` (T-V24).
- mini-daw session: P38 done (`param <track> <ID|"title"> <0..1>`, `params <track>`, `expect tracks.<t>.params.<ID>`), local
  commit daa410a, binary not rebuilt. Answered: rebuild fine before the ASan runs (-j2), not during; G19 after that.
- mini-daw rebuilt by its session: 1.4.0 (daa410a, param/params), Release, -j2; no rebuild during the ASan runs.
- mini-daw rebuilt again 14:08 (879a37d, P38 crosscheck fixes); ASan runs and G19 use it.
- ASan build done: rc 0, 3 h 55 min at -j2 (RelWithDebInfo). T-V23 again 40/40.
- First `minidaw-vst3.sh` run under ASan: all "dlopen failed". Two causes: (1) `asan-minidaw.sh` relied on `LD_PRELOAD=... exec`
  (now exported explicitly); (2) the first Debug configure left 40 empty `_artefacts/Debug/VST3/*.vst3` dirs, which the scripts'
  `find ... | head -1` picked before `RelWithDebInfo` (removed). Arp2600 then PASS, no ASan report; full run started.
- T-V24 `minidaw-vst3.sh` on ASan build: 39/39 PASS + Mixer SKIP, 0 ASan reports, 5 m 42 s.
- Started: `gui-smoke-vst3.sh` all 40, then 19 groups (pairs in folder order + 1 triple, `tmp/t-v24/groups.txt`) with
  gui-smoke and `minidaw-vst3.sh`, all under ASan.
- Groups and GUI under ASan: GUI smoke 39/39 + SKIP, groups 19/19 (gui-smoke and minidaw), 0 ASan reports. Control with
  `print_stats` shows ASan active in mini-daw and writing to the log dir. (A) done; next G19, then (B).

## 5. G19: host automation (user: "do G19 after the ASan runs")
- `audiocheck.py paramscript <report> <track>`: `param` lines from a `params` report, halving every non-zero writable visible
  parameter, not the JUCE "MIDI CC ch|cc" proxies (BitOne: 2488 listed, 408 real, 57 non-zero). `minidaw-vst3.sh`: run 2 also
  lists `params 1`; run 4 (AUTOMATE, default on for mini-daw ≥ 1.4.0) = saved project + `param` lines, render r5, r5 must differ from r3.
- First try: Minimoog r3/r5 56.82 dB (= state edit r4, exactly). BitOne 0.00 dB: real bug. Instrumented build (tmp/v3dbg, reverted):
  mini-daw's live instance never runs a block (no audio device), so its engine never applied the host values; its saved state has
  APVTS 0.4 but `engineBlob` 0.8. The offline instance's `setStateInformation` loads the blob and sets the "applied" snapshots from
  APVTS, so `pollHostParams` sees nothing to do. Same in a DAW: change parameters while the plugin is not processing, save, reload.
- Fix (BitOne `PluginProcessor.cpp`): the state also stores `engineSnap`/`globalSnap` (what the engine applied); on load these are
  restored when present, so the first block applies the pending host values. Old states unchanged. BitOne then r3/r4 84.11 dB,
  r3/r5 84.09 dB: `KNOB_NA` default now empty.
- v3p3 rebuild with all P4.4 fixes + full run with run 4 started.
- v3p3 rebuilt (24 min) with all P4.4 fixes; `minidaw-vst3.sh` with run 4: 39/39 + Mixer SKIP, min automation diff 6.40 dB,
  3 silent (Voyager, Voyager Blue Ice, CS-80). Spec 0.12: S-V14 host automation; T-V25. S-N4 notice added to BitOne processor.

## 6. Crosscheck after P4.4 part A + G19 (user: "do the crosscheck and handover")
- Native rebuild `tmp/bm` + smoke: 38/43, same 5 known failures; gcc 0 errors / 156 warnings. README P4.4 section added; runner
  header to RelWithDebInfo. Gaps G21 (bjDestroy comments), G22 (v3c/v3w without P4.4 fixes). Handover rewritten.
- Cleanup: tmp/g19 deleted; t-v23, t-v24, t-g19, smoke-p44 reduced to summaries/logs (+ groups.txt). Kept tmp/v3asan for part B.

## 7. P4.4 part B: real teardown in bjDestroy (user: "read Handover.md and continue")
- `bjDestroy()` (40 backends, scripted): refcount (`bj_refs`; editors of one synth share the window), on the last close
  `brightonRemoveInterface()`, `bj_window = 0`, new shim `bjFreeSynth()` (frees mem.param, dispatch, second manual's guiSynth
  and its mem.param; clears the guiSynth so `bjInitSynth()` starts clean). Editor comments updated (G21).
- `teardown_test.c`: always the editor close path (`bjDestroy`), pumps 20×, hashes the framebuffer per cycle; a reopened
  frame must equal cycle 0 (FAIL rc 3 otherwise). `BJ_FBDUMP=<dir>` writes fb<N>.ppm.
- Minimoog, 3 cycles, ASan, found and fixed in turn:
  1. heap-use-after-free in `brightonGetGC` from libbvg: `bvg.c` keeps the first window in a static (`bwin`); now set on
     every `bvgRenderInt()`.
  2. reopen drawn with a wrong palette (brown tint): `haveblue` (palette index of transparent Blue) and the colour cache
     outlived the window; `initColorCache()` now frees the old cache and resets `haveblue`.
  3. knob caps differ per cycle with identical params: `brightonRotate()` "wobble" globals `roll`/`rinc` advance on every
     draw. Reset per window in new `vst3-modern/brighton/bj_template.c`, which also saves the static app template before
     the first window and restores it before each later one (`brightonInterface()` sets BRIGHTON_WINDOW in app->flags;
     panels set device flags).
  Then 3 identical frames, 0 ASan reports.
- All 40 (CYCLES=3/4): first 37/40 (frame differs: OBXa, Jupiter8, Mixer). Panel statics (mode, split, seqLearn, `manual`,
  caches...) outlived the window: 26 panels reset their statics at the top of init (`tmp/p44b/statics.py`), Mixer via new
  `mixMenuReset()` in brightonMixerMenu.c. Granular then failed at cycle 2: libbrighton's 128 double-click timers were never
  released; once used up, timer 0 is shared and init saw a "double click" and saved memory. Now cleared with the last window.
  Result 40/40 at 4 cycles, 0 ASan errors.
- Leaks per close were still 0.7–4.3 MB: palette never freed (655 KB), `brightonDestroyWindow` bitmap loop stopped at the
  first shared bitmap (uses > 1) and leaked the rest (Arp2600, Jupiter8: 3.5 MB), devices never freed. All fixed; then
  sequencer memory (seq1/seq2) in `bjFreeSynth`, Mixer's old memory copies, DX7 operator devlocn (template restore frees
  what the panel allocated). Result: LEAKS=1 CYCLES=3: 0 bytes for all 40.
- clang-format on the touched Bristol files; `modnotice.py` added 119 notices (--check 0). Native `tmp/bm`: 0 errors, 156
  warnings; smoke 38/43 (same 5). Full ASan plugin rebuild started (`tmp/v3asan`).
- ASan plugin rebuild (6 min). T-V24 rerun: GUI 39/39 + SKIP, minidaw 39/39 + SKIP, 0 reports. T-V26 (new): same synth twice,
  6 pairs, gui-smoke and minidaw 6/6, 0 reports; logs show 4 editor opens → 2 window creates, 2 removes (shared window).
- v3p3 rebuilt (28 min): minidaw (T-V8..T-V11, T-V25) 39/39 + SKIP, GUI smoke 39/39 + SKIP, audit tests (T-V12) 42/42
  (flags: /tmp/GMfifo* from another session's make; bj_template.c untracked at the time).
- User: "commit when the runs pass, then crosscheck and handover". Committed.

## 8. Crosscheck after P4.4 part B and handover (user: "commit when the runs pass, then crosscheck and handover")
- Part B committed (06b0bf2). Crosscheck: docs match code; Findings risk 1 updated. New gaps G23 (OBXa format warnings, Phase 7),
  G24 (Windows: cached getenv("BRIGHTON") vs `_putenv_s` per open). G22 now covers part A and B. Plan next steps and Handover rewritten.
- Cleanup: tmp/p44b reduced to scripts (edit.py, statics.py), build logs and test summaries.
- User: "yes delete tmp/v3asan": deleted (23 GB freed); Handover/Plan updated.

## 9. G24 and G18 (after /clear; user: "pushed")
- modernise pushed by the user, in sync with origin. No releases, no CI artifacts.
- User decisions: G24 = setter in libbrighton; G18 → Phase 7.
- G24: `brightonSetHome(const char *)` in `libbrighton/brightonBitmaps.c` (declared in brighton.h); `brightonhome` now static,
  own strdup copy; fallback copies `$BRIGHTON` on first image load (native Bristol). 40 `BrightonBackend.c`: setenv/_putenv_s
  block replaced by `brightonSetHome(bitmapRoot)`.
- Native `tmp/bm` rebuilt + installed: 0 errors. ASan teardown-only build `tmp/g24td` started (T-V23).
- `tmp/g24td` (ASan, teardown targets only, ~10 min): T-V23 CYCLES=4 40/40; LEAKS=1 CYCLES=3 40/40, 0 leaks.
- v3p3 rebuild + minidaw (T-V8..T-V11, T-V25) + GUI smoke (T-V15) started.
- v3p3 rebuilt (0 errors, 49 warnings, 40 bundles): minidaw 39/39 + Mixer SKIP, GUI smoke 39/39 + Mixer SKIP. Committed G24.
- G22 v3c rebuilt (0 errors, 40 bundles): T-V13 ids 40/40, T-V18 abi 40/40 (max GLIBC_2.39), T-V19 distros 40/40 x4, T-V5 install 6/6. v3w build started.
- v3w rebuilt (0 errors, 40 bundles): T-V20 9/9, Wine load 40/40. G22 done, P4.4 closed. Test output deleted; summaries in tmp/g24-summaries. Kept tmp/g24td (ASan teardown build, 263 MB).
