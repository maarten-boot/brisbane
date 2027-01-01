# Conversation 2027-01-01

- Rebuilt all 40 + check-full (Linux 8/8, audit 42/42; results Tests.md). First audit try failed: my script lacked
  `-S vst3-modern`.
- User: J8 custom preset after restart: faders changed before saving do not come back. Cause: a J8 memory is one
  layer; edits were on the upper layer (linked memory). User chose: both layers, 2 slots. `setSaveCompanion`
  (BjPresets.h), `brisbanePresetLayerImage` (J8), arp off restored on load. Strict save test (J8 only): red then green.
  Tried on SID/OB-Xa/Bit One: fails there, in Findings. Spec 0.49, Tests, CHANGELOG, Handover.
- Committed J8 two-slot Save as (85637a7). User: J8 saving works. User: J8 VCO1/VCO2 range and wave buttons do not
  work. Reproduced on Xvfb: they toggle, lit lamp too dark to see. Probe builds: float contrast helper broken (1e29),
  doubles fixed. press lamps red + litColour. Tests.md, Findings. (User message about FM-6: wrong session, ignored.)
- Committed e2655d1. User: J8 VCO buttons work; asked multiselect or radio: multiselect is Bristol's design
  ("multiselectors"), hardware has rotary switches. All-40 rebuild + check-full + audit green (Tests.md).
- /clear, read Handover. User: investigate + fix 0b (strict Save as SID, OB-Xa, Bit One). OB-Xa and Bit One real
  losses (extra not captured; Bit One mode/peer/upper layer), SID test artefact. BjPresets.h captureExtra,
  companion may decline, setSaveDerived; strict on for all three. 4 synths host + Ubuntu green, presets PASS (Tests.md).
- User: rebuild all 40, check-full, commit. Host + Ubuntu 0 errors, check-full Linux 8/8, audit 44/44 (Tests.md).
  Committed (Makefile left out).
