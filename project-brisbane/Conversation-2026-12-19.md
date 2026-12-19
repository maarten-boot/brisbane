# Conversation 2026-12-19

## 1. G26 standalone silence flake (after /clear; user: "continue", chose G26 while waiting for 24.04 / Windows results)
- `fe1319b` not pushed yet: user to push.
- `check-standalone.sh` gets `nodes.txt` per synth (recorded node vs all PipeWire nodes of the app at the end).
- Loop VoxContinental + VoxContinental300 ×8 (`tmp/v3p3`): 1 FAIL, VoxContinental (not 300): recorded node 232, app played on
  237. JUCE's ALSA device scan opens and closes a short stream before the real one; pw-record on the vanished node = zeros.
- Fix: wait (≤ 3 s) for `brisbane standalone: audio` in app.log, then take the highest serial `Stream/Output/Audio` node of
  the PID. Recording now starts ~2.1 s after launch (quiet window from 3 s). Loop ×10: 20/20 PASS, no node mismatch.
- G26 closed: test race, no app change.
