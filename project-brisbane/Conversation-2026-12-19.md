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
