# Conversation 2026-12-19

## 1. G26 standalone silence flake (after /clear; user: "continue", chose G26 while waiting for 24.04 / Windows results)
- `fe1319b` not pushed yet: user to push.
- `check-standalone.sh` gets `nodes.txt` per synth (recorded node vs all PipeWire nodes of the app at the end).
- Loop VoxContinental + VoxContinental300 ×8 (`tmp/v3p3`): 1 FAIL, VoxContinental (not 300): recorded node 232, app played on
  237. JUCE's ALSA device scan opens and closes a short stream before the real one; pw-record on the vanished node = zeros.
- Fix: wait (≤ 3 s) for `brisbane standalone: audio` in app.log, then take the highest serial `Stream/Output/Audio` node of
  the PID. Recording now starts ~2.1 s after launch (quiet window from 3 s). Loop ×10: 20/20 PASS, no node mismatch.
- G26 closed: test race, no app change.

## 2. v3p3 rebuild + tests (user: "pushed" → chose v3p3 rebuild; "wait for the build and run the tests")
- be211b8 pushed (gh: remote at be211b8; 0 releases, 0 CI artifacts: no cleanup).
- `build-vst3.sh tmp/v3p3`: rc 0, ID modernise-116-gbe211b8, 40 plugins + 40 apps.
- IDs 40/40, exports 40/40, `check-standalone.sh` 39 PASS + Mixer SKIP in one pass (recorded node = app node 40/40),
  `gui-smoke-vst3.sh` 39 PASS + Mixer SKIP (bitmaps complete). Output `tmp/t1219` deleted after the run.

## 3. G27 mouse keyboard test for all editors (user: "pushed, start G27")
- 7a2d7f9 pushed (gh: remote at 7a2d7f9).
- Survey: 37 editors re-press the first key on mouse-up inside a hard-coded area; Minimoog uses its key panel logic; Mixer
  and HammondOrgan have none (no keyboard panel); BassMaker `false`.
- keys_test.c `LIST=1`: panels per synth. Keyboard panels = all devices keys (`newkeys/` or `keys/` bitmaps): 35 synths +
  Minimoog. Arp2600 / EmsSynthiAks: one key button, no keyboard panel.
- Area moved to `Source/BjKeyRegion.h` (`bjKeyboardArea()`), 36 editors (script, no behaviour change); keys_test.c includes
  it (`__has_include`) and runs the re-press gestures: click every key, same key twice, 3 drags.
- Test fixes on the way: drags must start on a white note key; HammondB3's 12 preset keys per manual send no note and latch
  (Bristol design, outside the editor's area): not a key-down failure; Vox300 upper manual sends on chan + 1 (shim puts chan
  in controller bits 16+): notes tracked per channel; VoxContinental keys use `keys/` bitmaps.
- Result `tmp/keys` (only `_keys` targets, 20 s): 37 PASS, 3 n/a; `OLD=1` (no re-press) FAILs all 37. New
  `tools/check-mouse-keys.sh`. 36 PluginEditor.cpp objects compiled.
