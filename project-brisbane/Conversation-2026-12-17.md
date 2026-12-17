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
