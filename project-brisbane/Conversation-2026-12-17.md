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
