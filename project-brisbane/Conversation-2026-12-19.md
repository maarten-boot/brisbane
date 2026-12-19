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

## 4. G28 standalone settings automation (user: "pushed, start G28")
- e652c73 pushed.
- New `tools/check-standalone-settings.sh` (T-V36 device, T-V37 contrast). Private HOME/.asoundrc with null PCMs makes the
  device steps deterministic ("Default ALSA Output" / raw cards were busy or flaky).
- Bug found: a saved device that does not open → JUCE's initialiseFromXML fallback opens ALSA `default`, not our preferred
  sound server. Fix: `BjStandaloneApp.cpp` passes the preferred device name to StandaloneFilterWindow. Also
  `standalone.conf` was CRLF (JUCE replaceWithText default) → `BjContrast.h` writes LF.
- Test fixes: stop_app in a subshell (rc lost); dialog field needs a click for focus; colour check as a 50×10 strip.
- Old v3p3 app: FAIL (control). v3p3 rebuilt: T-V36/T-V37 40/40 PASS, T-V29 39 + Mixer SKIP.
- Docs: Spec 0.18 (S-V17), Tests T-V36/T-V37, Findings, Crosscheck (G28 closed), Plan, README, Handover.

## 5. Rebuild v3c + v3w, tarball + zip (user: "pushed, rebuild v3c and v3w"; "wait for the build and make the tarball and zip")
- 5cb7f51 pushed (gh: remote at 5cb7f51). v3c (container) then v3w, -j2, both rc 0, ID modernise-119-g5cb7f51.
- v3c: ABI 40/40 (max GLIBC 2.39), IDs 40/40, exports 40/40. v3w: T-V20 9/9, T-V32 40/40 + install.
- `tmp/brisbane-u2404.tar.gz` (40 + 40): install.sh in a fake HOME 40 bundles, 40 apps, 40 menu entries; uninstall leaves only
  mimeinfo.cache. `tmp/brisbane-win64.zip` (40 + 40): T-V33 in a fresh Wine prefix PASS.

## 6. User results on the 5cb7f51 packages
- User: mouse keyboard issues gone; standalone works; VST3 works.
- New (later): on a large screen the enlarged editor is hard to read: enlarging only scales the rendered image, a finer
  scale step does not help. Wants sharper rendering at large sizes (render Brighton at the target size, not upscale a bitmap).
- Platform: Ubuntu 24.04 (tarball). Windows / FL Studio still open.

## 7. G23 (user: "commit, ubuntu 24.04, fix G23 next")
- 7244348 docs commit (user results, G29).
- G23 fixed: NULL-name guard at the top of obxaLoadMemory/obxaSaveMemory (brightonOBXa.c). Warnings 4 → 0.
  OberheimObxa: GUI smoke PASS, teardown CYCLES=3 PASS, native object builds clean.

## 8. G20 (user: "pushed, fix G20 next")
- f9bf022 pushed (G23).
- Cause: `std::rand()` (process-wide) for tonewheel phases in HammondB3 and HammondOrgan (same code). Fixed with a local
  fixed-seed `std::minstd_rand`. Renders bit-identical within and across runs; audit tests PASS. Notices added (modnotice.py).
- User question: CS80 ("GS80") presets do not work. Answer: porter's README: the 4 Bristol factory memories (0, 1, 11, 12)
  are silent as shipped (unfinished emulation); other slots empty (FRE). Expected; Phase 7 (P7.2).

## 9. G17 (user: "pushed, fix G17 next")
- 63e10c9 pushed (G20).
- Juno porter's tests built and run as audit apps. Voice test failed as delivered (4710 Hz vs 440): stale since fix round 3
  changed the voice defaults to juno0.mem; now sets its own saw patch, checks A4/A5. Harness: no /tmp writes, real checks.
- run-audit-tests.sh /tmp detector fixed (virtiofs timestamps from host clock). Juno 5/5 PASS.

## 10. G18 (user: "pushed, fix G18 next")
- d89c535 pushed (G17).
- Shared `common/BjWrap.h`; 25 unbounded wrap loops replaced in 10 files (8 synths). Unit test T-V38
  (`tools/check-bjwrap.cpp`) PASS; renders byte-identical before/after (28 WAVs); audit 8/8. Notices added.
