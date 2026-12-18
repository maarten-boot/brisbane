# Conversation 2026-12-18

## 1. Cleanup
- User: "pushed, delete tmp/g24td". d63a149 + 34a09ef pushed. `tmp/g24td` and its logs deleted (263 MB). Handover updated.

## 2. Crosscheck after G24 + G22 (user: "pushed, do the crosscheck")
- Spec unchanged; tests and code match. Fixed: stale "$BRIGHTON" comments in 37 BrightonBridge.h + 40 PluginEditor.cpp (comment-only),
  Tests.md results (T-V5, T-V13, T-V18, T-V19, T-V20, T-V23), vst3-modern/README.md G24 paragraph.
- v3w warnings 625 vs 595 last full build: porter sources recompiled, none from G24/P4.4.
- New gap G25: G24 untested on real Windows (Wine only loads). Covered by P4.5 FL Studio test. Plan, Handover updated.

## 3. P4.5 while the user's tests wait (user: "continue"; chose "Minimoog hang")
- User asked how to test on Ubuntu 24.04: made `tmp/brisbane-vst3-u2404.tar.gz` (stripped staged install of `tmp/v3c`, 40 bundles,
  65 MB) and gave install/check steps (`~/.vst3`, clear `~/.cache/brisbane`, ldd, host rescan, per-plugin checklist).
- User: Minimoog from the tarball still hangs (expected: no fix in it yet); asked for a way to see the build version/timestamp.
- Build ID (S-V16, T-V28): `vst3-modern/cmake/BuildInfo.cmake`, configure time, `BRISBANE_BUILD git=<branch>-<count>-g<hash>[-dirty-<h>]
  built=<UTC> env=<host|u2404> target=...` in every module; `strings` or `BRISBANE_BUILD_INFO=1`. First try (always-run custom target)
  relinked every build; cause found to be older: linker depfile with unescaped spaces in `libBristol - <synth>_SharedCode.a` →
  `CMAKE_LINK_DEPENDS_USE_LINKER OFF`; no-op build now "no work to do" (was: relink all 40 LTO modules each build).
- Minimoog hang (S-V15, T-V27): Brighton keys latch; the Mini keyboard is a `BRIGHTON_KEY_PANEL` (drag presses each crossed key);
  the porter's mouse-up re-press only switched off the first key. `vst3-modern/brighton/bj_keys.c` `bjReleaseKeys()` +
  `bjKeyPanelAt()`; Minimoog editor uses them. Native test `keys_test.c` (`Bristol<synth>_keys`): new logic 5/5 PASS, porter's
  (`OLD=1`) FAIL 3/5 (25 notes held after one drag). ArpAxxe first changed too, reverted: the port uses `axxeApp`, whose keyboard is
  not a key panel (the test reported n/a; the edit would have latched every Axxe key). Other 38 panels: no key panel, re-press correct.
- `tmp/mm` (Minimoog + Axxe, tests on): GUI smoke PASS 108/108 bitmaps, minidaw PASS.
