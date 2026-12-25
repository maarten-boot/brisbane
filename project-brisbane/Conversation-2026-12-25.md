# Conversation 2026-12-25

## 1. Format round 2 regressions
- Round 2 regressions (2026-12-25): build 3.5 h (every target recompiled JUCE), 0 errors. All PASS except G34 (same),
  G33 again (2 of 4 runs: footage addresses), Rhodes view-switch click once (3 reruns PASS).

## 2. G33 Bit One footage race (2026-12-25, user: "fix the Bit One footage race first")
- Cause: preset box sets params (message thread); audio thread pollHostParams applies ascending, 95/96 exclusivity
  enable then clears footages after the first (p26/p38 → 0) at a random time vs the selftest read. Panel (Bristol)
  keeps them: exclusivity reads the scratchpad, not written while MEM_LOADING; Bristol's enable branch is dead code.
- Fix: `bj::PresetBackend::loadPhase(bool)` (optional, called around Presets::load); Bit One `presetLoading_` /
  `presetLoadDone_` atomics → pollHostParams sets `memLoading_`; applySlotToLayer (program change) too; harmonics
  and 95/96 skip exclusivity while `memLoading_`.
- Audit test: 2 new checks (load keeps footages; edit stays exclusive). Negative check: fix off → BROKEN (26, 38 = 0).
- T-V46 Bit One 8/8; T-V39..45, T-V47, mini-daw, T-V55, audit PASS.
