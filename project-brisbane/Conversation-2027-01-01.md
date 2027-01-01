# Conversation 2027-01-01

- Rebuilt all 40 + check-full (Linux 8/8, audit 42/42; results Tests.md). First audit try failed: my script lacked
  `-S vst3-modern`.
- User: J8 custom preset after restart: faders changed before saving do not come back. Cause: a J8 memory is one
  layer; edits were on the upper layer (linked memory). User chose: both layers, 2 slots. `setSaveCompanion`
  (BjPresets.h), `brisbanePresetLayerImage` (J8), arp off restored on load. Strict save test (J8 only): red then green.
  Tried on SID/OB-Xa/Bit One: fails there, in Findings. Spec 0.49, Tests, CHANGELOG, Handover.
