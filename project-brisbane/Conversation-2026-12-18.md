# Conversation 2026-12-18

## 1. Cleanup
- User: "pushed, delete tmp/g24td". d63a149 + 34a09ef pushed. `tmp/g24td` and its logs deleted (263 MB). Handover updated.

## 2. Crosscheck after G24 + G22 (user: "pushed, do the crosscheck")
- Spec unchanged; tests and code match. Fixed: stale "$BRIGHTON" comments in 37 BrightonBridge.h + 40 PluginEditor.cpp (comment-only),
  Tests.md results (T-V5, T-V13, T-V18, T-V19, T-V20, T-V23), vst3-modern/README.md G24 paragraph.
- v3w warnings 625 vs 595 last full build: porter sources recompiled, none from G24/P4.4.
- New gap G25: G24 untested on real Windows (Wine only loads). Covered by P4.5 FL Studio test. Plan, Handover updated.
