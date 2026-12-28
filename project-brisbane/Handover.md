# Brisbane: handover (2026-12-28)

Rules, commands and which file to read: top-level `CLAUDE.md`. History: `archive/`.

## State
- Branch `modernise`, not pushed by Claude. Release 0.2.0 published 2026-12-27. CHANGELOG "Unreleased": G39, G40,
  G41, G42.
- G39 closed (all 40 green). Mini-daw by hand done by the user (size + layout kept).
- G42 SID readable (Spec S-V25, T-V62): Classic panel flat, no shadows or relief, texts in a real font, knobs,
  faders, buttons, keys and wheel drawn as shapes (`synths/SID/Source/SidLabels.h`, `bjControls()` in its shim,
  bitmaps from `tools/make-sidflat.py`); 61 buttons 0/1; Simple view one box per voice. SID 12/12 green.
- User rules: build only SID until told (ask first); always build for Ubuntu 24.04 too (`make linux SYNTHS=SID`).
- Builds: SID only current: `tmp/v3c-part` (Ubuntu 24.04), `tmp/v3p3-part` (host, older G42 step).
  `tmp/v3c`, `tmp/v3p3`, `tmp/v3w`: all 40 at ccb1b9e or a partly built G42 state: do not hand out.

## Next
1. User checks SID (install line in the last answer: `tmp/v3c-part/.../Bristol - SID.vst3` to `~/.vst3`).
2. Ask: build and test the other 39 (`common/` changed): `make linux`, then `make check-full LINUX_DIR=tmp/v3c`.
3. Ask: same look for other synths (one at a time); Windows build of SID.
4. Release only when the user asks.

## Gotchas
- Brighton's XPM reader: GIMP key order (first char changes fastest, 92 chars), transparent colour from "None".
- Stopping a background `make linux` leaves its podman container running: stop that container too.

## Open decisions
- GUI direction, JUCE 8 (AGPL), Phases 5-7: Plan.md.
- `tmp/` leftovers of earlier sessions, ask before deleting: see archive Handover, "tmp leftovers".
