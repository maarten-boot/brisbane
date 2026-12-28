# Crosscheck Spec / Plan / Tests / code, end of Phase 2 (2026-12-15, after e466f0b)

## OK (Spec item → Plan → Test → code agree)
- S-B1..S-B9: P1.x done; T-B1, T-B2, T-B4..T-B9 PASS; T-B3 run now: 0 strict-prototype / old-style-definition warnings → PASS.
  No -fcommon / -std=gnu17 / -Wno-error in configure.ac or Makefile.am (S-B2). Warnings 225 ≤ 261 (S-B7).
- S-R1, S-R3..S-R7, S-R9: P2.x done, tests PASS, code matches (`bristolrt.c` uses `sched_priority`; `bAAD "default"`; `connectengine` retry).
- S-N1, S-N2, S-N3: names, env vars, IDs unchanged.

## Doc mismatches, fixed in this commit
- S-R2 said `--disable-jack-session` switch; code has `--enable-jack-session`, default off (both spellings accepted by autoconf). Spec reworded.
- S-R8 said "every emulation" registers ports; 5 never did (original too). Spec now names the Phase 7 exceptions.
- C6 said git layout deferred, diff -ru tracking; git exists now (main = upstream, modernise = work). Updated.
- Tests.md pointed at `project-bristol/tests/` (does not exist); all scripts are in `tools/`. Fixed.
- Plan P0.4 tool list incomplete (krfix.py, cc-aux.sh, smoke-all.sh, connect-wait.sh). Added.

## Gaps needing a decision
- G1 S-N4: 129 modified .c/.h files carry no dated modification notice (GPLv3 §5a). Proposal: one scripted line after each
  file's copyright block, e.g. ` * Modified 2026 by the Brisbane project; see git history.` Separate commit.
- G2 S-N4: no top-level README / CREDITS / COPYING, and the GitHub repo is public now. Proposal: short top-level README
  (what Brisbane is, credits Nick Copeland / Retromelon's TOYZ / LMW-Synth, layout, build), CREDITS, COPYING (GPLv3).
- G3 S-N1 launcher `brisbane` is in Spec but in no Plan phase. Proposal: park under Phase 6 (super synth) or drop.
- G4 T-R3b (rtkit from local desktop session) and T-R4 (bare metal FF) still open: user / later.

## Resolution (2026-12-15)
- G1 done: tools/modnotice.py added the notice to 126 files (T-N1); bristolfwd.h got its own Brisbane copyright; ChangeLog entry.
- G2 done: README.md, CREDITS, COPYING at top level (T-N2).
- G3: launcher parked as P6.8.

# Crosscheck Spec / Plan / Tests / code, end of Phase 2b (2026-12-15, after 7fe811a)

## OK
- S-C1: `.clang-format` (Language C) and `.clang-format-ignore` exist; `clang-format --dry-run` over the tracked .c/.h → 0 warnings (T-C1).
- S-C2: 222 `-g0` objects identical across the reformat (T-C2); smoke 38/43, same per emulation as P2.7 (T-C3).
- S-C3: clang 21 → 0 errors (T-C4).
- S-C4: `.git-blame-ignore-revs` holds exactly the 12 `P2b.3` commits, all ancestors of HEAD; `mkdiff.sh -f` works (T-C5).
- C3: `bristol-0.60.11/` and `Bristol - VST3/` unchanged since ef4b6b0.
- Re-run after the reformat: T-B3 (0 strict-prototype/old-style warnings), T-B5 (gnu17), T-B8 (`--disable-jack`, 158 warnings): all rc=0. T-N1: 0 files need a notice.

## Doc mismatches, fixed in this commit
- Findings: clang suspect line numbers were off by one after the notice commit d9f1fe6. Updated; the line numbers now name the commit they apply to.
- Tests T-N1 gave the old count (126); now also records 316 after Phase 2b. T-B3/T-B5/T-B8 re-run noted.
- Handover gave 225 warnings as current and `tmp/bm` as the current build; now marked as the Phase 2 state.
- Spec version line not bumped for S-C → 0.2.
- `bristol-0.60.11-modern/ChangeLog` and top-level README.md did not mention Phase 2b → one entry each (public on next push).

## Gaps
- G5 S-C3 covers clang only. gcc 15 warnings that look like real bugs were never listed: sequence-point (3), aggressive-loop-optimizations (array overrun),
  stringop-overread, nonnull, tautological-compare, restrict (3). Now listed in Findings ("Suspect code"); fixing them = behaviour change → Phase 7 or a separate bug-fix step, user decision.
- G6 User preference (raised during this crosscheck): always braces on if/else/for/while/do bodies. Planned as P2b.7 (todo), guarded by identical objects.
- G7 T-R3b and T-R4 still open (user / bare metal), unchanged.

# Crosscheck Spec / Plan / Tests / code, after P3.1 (2026-12-15, after 07dbd13)

## OK
- S-V1: one top-level CMake builds all 40 on Linux x86_64 (T-V1). S-V2: JUCE pinned to 4f43011b in CMake and in `build-vst3.sh` (T-V14); FetchContent download checked.
- S-N3: product names, PLUGIN_CODEs and manufacturer code `RtTo` match the delivered port for all 40 (T-V13). All 40 codes unique.
- S-V6 (already, from JUCE): bundles are `<name>.vst3/Contents/x86_64-linux/<name>.so`. Install target still P3.5.
- C3: `Bristol - VST3/` and `bristol-0.60.11/` identical to their upstream tags.
- Copy integrity: `vst3-modern/synths` vs `Bristol - VST3/*/source`: 7750 files identical, 80 changed (40 CMakeLists.txt, 40 shim/sys/wait.h, as intended), 14 left out (7 audit.log, 7 validator.log), 0 extra.
- Bristol tree untouched by P3.1; `modnotice.py --check` on it: 0 needed.

## Doc / code mismatches, fixed in this commit
- S-N4: the 80 changed VST3 port files had no dated modification notice. `modnotice.py` extended to `vst3-modern/synths` (base 55c1c47, .c/.h/.cpp and CMakeLists.txt); 80 notices added; T-N1 PASS (396 files). Minimoog rebuilt OK after.
- The "Variant options" comments in the 40 CMakeLists still showed `-DBJ_PRODUCT_NAME=`, which no longer overrides; now `-D<Target>_PRODUCT_NAME=`.
- Spec C4 still said "VST3 work tree to be defined"; now `vst3-modern/`. Spec 0.3. Spec note: S-B1/S-B2 (no gnu17) reach the VST3 C code only after P3.2.
- Plan P0.4 tool list and Handover tool list lacked `build-vst3.sh`, `check-vst3-ids.sh`.
- CREDITS: no mention of `vst3-modern/` or of JUCE itself; added (JUCE fetched at build time, not in the repo).
- vst3-modern/README: `BJ_NO_GUI`/`BJ_ENABLE_LOG` are global for the build; said so.
- Findings: P3.1 build findings added (C23, wait.h shim, CACHE vars, 16 targets without -fPIC, 544 exported symbols); stale scratchpad path in "Artifacts" marked gone.

## Gaps
- G8 `vst3-modern/` has no COPYING of its own (S-L4 asks for one per source folder at publication). Top-level COPYING covers it now; add at S-L4.
- G9 Per-synth CMakeLists keep `if(NOT CMAKE_BUILD_TYPE) set(... Release)` and their own `project()`; harmless under the top level, cleaned up when P3.2 replaces them with thin targets.
- G7 T-R3b and T-R4 still open (user / bare metal), unchanged.


# Crosscheck after P3.5 / P3.5b (2026-12-16)

Spec 0.6 (S-V6, S-V12) against Plan, Tests, vst3-modern and project-bristol/tools.

## OK
- S-V6: install rule in `vst3-modern/CMakeLists.txt`, T-V5 PASS on the host build (`tmp/v3p3`) and the container build (`tmp/v3c`).
- S-V12: `build-vst3-compat.sh` + Containerfile; T-V18 (limits match S-V12: 2.39 / 3.4.32 / 1.3.15) and T-V19 (the 4 named systems) PASS;
  negative control (host build) fails both.
- S-V4, S-N3 still hold on the container build: exports 40/40, IDs 40/40. GUI smoke 39 + Mixer SKIP on both builds.
- Every new tool is in Handover.md and traced to a test; S-N4: 0 of 438 files need a notice.

## Doc mismatches, fixed in this commit
- README build deps lacked Xcomposite (the Containerfile installs it); runtime libraries were not documented (S-V12 names only
  the load-time ones; JUCE opens the X11 libraries itself when the editor opens).

## Gaps
- G10 S-V7: the Windows side of P3.5 (JUCE `EXCLUDE_FROM_ALL`, Windows install rule) is untested. Plan P3.6.
- G11 S-V12: T-V19 proves loading, not editor or sound, on the target systems. Plan P4.5 (first: user on Ubuntu 24.04).
- Cosmetic: Tests.md lists T-V18/T-V19 before T-V17 (grouped by Spec item); left.


# Crosscheck after P3.6 (2026-12-16)

Spec 0.7 (S-V7, S-V2) against Plan, Tests, vst3-modern and project-bristol/tools.

## OK
- S-V7: toolchain file, `build-vst3-win.sh`, 40/40 built; T-V20 9/9 checks each claim of S-V7 (layout, static runtime → system/UCRT
  imports only, 3 exports, install to `<prefix>/vst3`, `--strip`); Wine load 40/40; T-V13 40/40 on the Windows build (S-N3).
- `-static` under `if(MINGW)` and `VST3_AUTO_MANIFEST FALSE` present in all 40 synth CMakeLists.
- T-V21: JUCE patch applies once, is idempotent, stops on unknown content; Linux Minimoog still builds and loads with it.
- S-V5: Windows keeps `%TEMP%` (BjPaths.h), as the Spec allows. S-V6/G10: Windows install rule checked, closed.
- S-N4: 0 of 438 files need a notice. New tools in Handover.md and README, traced to T-V20/T-V21.
- JOBS=2 default in build-modern.sh, build-vst3.sh, build-vst3-compat.sh (passed into the container).

## Doc mismatches, fixed in this commit
- S-V2 said "pinned" without the patch; now names PatchJuce.cmake.
- Plan P0.4 tool list stopped at P2; now points to Handover.md for the Phase 3 tools.
- Findings had no P3.6 section, and still said the Linux log path was missing (done in P3.4).
- Plan P4.5 covered only Linux; Windows editor/sound added (G12).

## Gaps
- G12 S-V7/S-V9/S-V10 on Windows: only loading is tested (Wine); editor and sound need the user's PC (FL Studio). Plan P4.5.
- G13 S-V5 on Windows: `%TEMP%` bitmap/memory extraction not exercised (no editor run). With G12.
- G14 The porter's 40 `synths/*/toolchain-mingw64.cmake` (hard-coded path) are unused: remove or keep as delivered (user decision). Closed: removed (user, 2026-12-16).
- G11 unchanged (first user results recorded: CS80 editor empty, Minimoog hanging notes; T-V15 does not check editor content).

# Crosscheck after P4.1 (2026-12-16)

Spec 0.8 (S-V11, S-V13) against Plan, Tests, vst3-modern and tools; rebuilt `tmp/v3c` and `tmp/v3w`.

## OK
- S-V11/T-V12: 42 test apps (Juno 3); `run-audit-tests.sh` runs each in `<outdir>/<synth>` with `TMPDIR` and `XDG_CACHE_HOME` under the outdir.
- S-V13: all 40 PluginEditor.cpp start Brighton only when `extractBitmaps() == kNumBitmaps`; extraction overwrites old cache files
  (`replaceWithData`), so the user's stale `~/.cache/brisbane` from the old v3c is fixed by the new build. T-V22 40/40 (4 WARN = G15).
  T-V15b on the rebuilt v3c: 39 PASS + Mixer SKIP, the 4 former empty editors with full bitmap count.
- S-V12: rebuilt v3c ABI 40/40 (max GLIBC_2.39, was 2.38: within the limit). S-V7: rebuilt v3w T-V20 9/9, Wine 40/40.
- S-N3: IDs 40/40 on v3c and v3w. S-V4: exports 40/40 on v3c. S-N4: 0 of 444 files need a notice.

## Doc mismatches, fixed in this commit
- Spec: S-V13 stood before S-V12; reordered. S-V13 claims all bitmaps extracted, which does not hold on Windows/macOS (G15): limit noted. Spec 0.9.
- Tests: T-V18 still said max GLIBC_2.38; T-V15b/T-V20 lacked the rebuild results; T-V6 open although T-V20 covers it.
- Plan P4.1 said `tmp/v3w` still had the old bitmaps.

## Gaps
- G15 (open, P4.5): Windows/macOS case-only twin extraction paths collide. Now named in S-V13.
- G16 (new, P4.5, small): `extractBitmaps()` caches its result per process; a failed extraction is not retried until the host restarts.
- G17 (new, Phase 7 or drop): Juno `voice_render_test.cpp` and `native_harness.c` are not built or tested (porter's ad hoc; fixed `/tmp` PPMs).
- G11: fix confirmed by tests; user's look on Ubuntu 24.04 still open. G12/G13 unchanged (Windows editor/sound/`%TEMP%`, user).

# Crosscheck after P4.2 (2026-12-16)

## Checked
- S-V8 ↔ T-V7 ↔ `tools/check-vst3-validator.sh`: SDK 3.8.1 validator, Linux native, Windows build via Wine, default suite gates,
  `VARGS=-e` optional. Script header names T-V7/S-V8, build recipe for both validators. Results in Tests.md match the runs.
- Code: all 40 `PluginProcessor.h` return "Default"; `aks_voice.cpp` bounded wrap present; `modnotice.py --check` 0/485.
- S-V11/S-V5 spirit: validator runs left nothing in `~/.cache/brisbane` (absent) or `/tmp`.
- Plan P4.2 items done; Handover matches.

## Found and fixed
- The AKS-only rebuild (`build-vst3*.sh <builddir> EmsSynthiAks`) left `BRISBANE_SYNTHS=EmsSynthiAks` in the cache of v3p3, v3c and v3w:
  the old bundles stayed, but `cmake --install` would install AKS only. All three reconfigured without synth args. Gotcha added to Handover.
- G18 count: 8 other synths (10 files), not 10 synths; gap entry had been put in the P4.1 list: moved here.

## Gaps
- G18 (new, P4.4 or Phase 7): unbounded phase-wrap loops `while (x >= N) x -= N` in 8 synths besides AKS (fixed there): Solina, Roadrunner,
  Granular, Mixer, Trilogy (voice + `bit1osc_engine.h`), BitOne, Stratus (`bit1osc_engine.h`, `trilogyosc_engine.h`), Jupiter8. Hang the audio
  thread if x reaches inf or > 2^24. No path found (validator -e passes them); harden like `aks_voice.cpp`.
- Extensive validator on all 40 only for v3p3; v3c/v3w only AKS. Optional.
- Spec S-V8 says extensive "per release": no release process yet (Phase 5).
- Open from before: G11 (user look on 24.04), G12/G13 (Windows, user), G15, G16, G17, Minimoog mouse notes (P4.5).

# Crosscheck after P4.3 (2026-12-17)

## Checked
- S-V9/S-V10/S-V4 ↔ T-V8..T-V11 ↔ `tools/minidaw-vst3.sh`, `tools/audiocheck.py`: header, limits (4.5 dB, measured margins 2.7/6.4),
  KNOB_NA, r4-silent rule and T-V9 grouping (18 pairs + 1 triple = 39) match Tests.md and the code.
- Rerun (Minimoog, SID+Juno): PASS. Writes: only below the outdir (HOME, TMPDIR, config there); nothing in `~/.config/mini-daw`,
  `~/.cache/brisbane`, `~/.vst3`. (`/tmp/GMfifo35557` = jobserver pipe of another session's `make -j2`, not ours.)
- mini-daw todo P38 (G19) recorded in Plan/Handover; mini-daw path unchanged.

## Doc mismatches, fixed
- S-V9 says "plays": tests render offline only. Spec 0.11 says so; real-time playback through a device stays a manual P4.5 check.
- Handover still said no crosscheck after P4.3.

## Gaps
- G19 (new, waits for mini-daw P38): host automation untested; CrumarBitOne knob check n/a (`engineBlob` overrides APVTS on load).
- G20 (new, small, Phase 7): Hammond B3 renders differ run to run (2.7 dB): unseeded random source.
- T-V9 only on v3p3 (v3c single-synth tests 39/39). Optional.
- Open from before: G11 (user, 24.04), G12/G13 (Windows, user), G15, G16, G17, G18, Minimoog mouse notes (P4.5).

# Crosscheck after P4.4 part A + G19 (2026-12-17)

## Checked
- S-V10 ↔ T-V23 ↔ `vst3-modern/brighton/teardown_test.c`, `BRISBANE_TEARDOWN_TEST` (brighton/CMakeLists.txt), `tools/check-brighton-teardown.sh`:
  harness order matches the editor (`bjInitSynth`, `bjCreate`); 40/40 on Debug and RelWithDebInfo ASan builds.
- S-V9/S-V10/S-V4 ↔ T-V24 ↔ `tools/asan-minidaw.sh`: libasan preloaded, reports in `$ASAN_LOG_DIR`; control run writes stats files.
- S-V14 (new) ↔ T-V25 ↔ `minidaw-vst3.sh` run 4, `audiocheck.py paramscript`: header, AUTOMATE default (mini-daw ≥ 1.4.0),
  KNOB_NA default empty; v3p3 39/39 + Mixer SKIP.
- BitOne state: `engineSnap`/`globalSnap` written in `getStateInformation`, restored only when both are present (old states as before).
- Native Bristol after the libbrighton/panel fixes: `tmp/bm` rebuilt, gcc 0 errors / 156 warnings (unchanged), smoke 38/43 with the
  same 5 known failures (ms20, cs80, granular, aks, mixer; Phase 7).
- S-N4: `modnotice.py --check` 0 of 486. clang-format clean on the touched Bristol files.
- Writes: tests only below their outdirs; `~/.cache/brisbane`, `~/.vst3` untouched. `/tmp` entries seen belong to other sessions.

## Doc mismatches, fixed
- `vst3-modern/README.md` had no P4.4 section (teardown option, ASan build, BitOne state): added.
- `check-brighton-teardown.sh` header suggested a Debug build; Debug JUCE stops on assertions and leaves `_artefacts/Debug`, which
  the mini-daw scripts pick: now RelWithDebInfo, as in the README.

## Gaps
- G21 (new, part B): the 40 identical `bjDestroy()` comments still say Brighton teardown "heap-overflows"; true reason now: teardown
  leaks 0.7–4.3 MB per close (panel init data never freed) and panels keep static state. Update with the real teardown.
- G22 (new): `tmp/v3c` and `tmp/v3w` are built without the P4.4 fixes (libbrighton, BitOne/Hammond panels, BitOne state). Rebuild
  before giving plugins to the user (v3c for Ubuntu 24.04, v3w for Windows).
- G18 (phase-wrap loops) not done in P4.4: stays open (P4.4 part B or Phase 7).
- `tmp/v3asan` uses 23 GB; keep for part B (teardown reopen cycles under ASan), delete after.
- Open from before: G11, G12/G13, G15, G16, G17, G20, Minimoog mouse notes (P4.5).

# Crosscheck after P4.4 part B (2026-12-17)

## Checked
- S-V10 (Spec 0.13: real teardown, reopen equals first open, shared window) ↔ T-V23 (part B: `bjDestroy`, framebuffer per cycle,
  `CYCLES=4` 40/40, `LEAKS=1 CYCLES=3` 0 bytes) ↔ code: 40 `bjDestroy`/`bjCreate` (refcount `bj_refs`), 40 `bjFreeSynth`,
  `brighton/bj_template.c` (in `brisbane_brighton`), libbrighton/libbvg fixes, 27 panel resets.
- S-V10 ↔ T-V24 rerun and T-V26 (new, same synth twice): PASS under ASan, 0 reports; logs: 4 opens → 2 creates, 2 removes.
- Regression on v3p3 (normal build): T-V8..T-V11, T-V25 39/39 + SKIP; T-V15 39/39 + SKIP; T-V12 42/42.
- Native Bristol: gcc 0 errors / 156 warnings, smoke 38/43 (same 5). The panel resets run once natively (init runs once).
- S-N4: `modnotice.py --check` 0 of 605. clang-format clean on the touched Bristol files.
- G21 fixed (40 backend comments, 40 editor comments).

## Doc mismatches, fixed
- Findings "Risks for Linux" 1 still said the window is kept: updated.
- `check-brighton-teardown.sh` header (bjDestroy, framebuffer check, BJ_FBDUMP), `vst3-modern/README.md` P4.4 part B: updated.

## Gaps
- G22 (wider now): `tmp/v3c` and `tmp/v3w` lack all of P4.4 (part A and B). Rebuild; the Windows build also compiles
  `bj_template.c` and the libbrighton changes for the first time (v3w + T-V20 + Wine load).
- G23 (new, small): plugin build shows 4 new gcc `-Wformat-overflow` warnings in brightonOBXa.c (lines ~447, ~1396:
  `name` printed with `%s`, NULL-checked only after use). Pre-existing code; gcc sees it after the reset block changed inlining.
  Phase 7 (Findings).
- G24 (new, Windows risk): libbrighton caches `getenv("BRIGHTON")` in `brightonhome`; `bjCreate` sets the variable again on each
  open. glibc keeps old strings, so Linux is safe; on Windows `_putenv_s` may free the old string (dangling pointer). Fix with the open
  decision "setenv(BRIGHTON) → setter in libbrighton", or set it only once per process. Before giving v3w to the user.
- G18 (phase-wrap loops): still open (decide: now or Phase 7).
- `tmp/v3asan` (23 GB) no longer needed for part B; delete on user OK (rebuild ~4 h if ASan is needed again; incremental 6 min).
- Open from before: G11, G12/G13, G15, G16, G17, G20, Minimoog mouse notes (P4.5).

# Crosscheck after G24 + G22 (2026-12-18)

## Spec ↔ tests ↔ code
- No Spec change needed (Spec 0.13 stays). S-N2 (`BRIGHTON` env var kept) ↔ native Bristol: `brightonReadImage()` still falls
  back to `$BRIGHTON` (copied once via `brightonSetHome()`); native `tmp/bm` rebuilt, 0 errors.
- S-V10 ↔ T-V23 rerun on teardown-only ASan build (`tmp/g24td`): `CYCLES=4` 40/40, `LEAKS=1 CYCLES=3` 0 leaks ↔ code:
  `brightonSetHome()` (libbrighton/brightonBitmaps.c, brighton.h), 40 `bjCreate()` call it; no `setenv`/`_putenv_s` in vst3-modern.
- S-V12 ↔ T-V13, T-V18, T-V19, T-V5 on rebuilt v3c: 40/40, 40/40 (max GLIBC_2.39), 40/40 ×4, 6/6.
- S-V7, S-V6 ↔ T-V20 on rebuilt v3w: 9/9, Wine load 40/40.
- Regression v3p3: T-V8..T-V11, T-V25 39/39 + SKIP; T-V15 39/39 + SKIP.
- S-N4: `modnotice.py --check` 0 of 605.

## Doc/code mismatches, fixed
- Porter's comments still said the bitmap root is "exported as $BRIGHTON": 37 `BrightonBridge.h` + 40 `PluginEditor.cpp`
  reworded (comment-only diff, verified; headers pass `gcc -fsyntax-only`).
- Tests.md results for T-V5, T-V13, T-V18, T-V19, T-V20, T-V23 lacked the 2026-12-17 reruns: added.
- `vst3-modern/README.md` P4.4 section: G24 paragraph added (setter, teardown-only ASan recipe).

## Notes
- v3w full rebuild: 625 warnings (595 at the last full rebuild 2026-12-16, 53 on incremental ones). The extra ones come from the
  porter's synth sources recompiled (BrightonBackend.c changed in all 40), plus 2 Bristol `#warning`s and a porter `/*` in a
  Granular shim comment; none in G24/P4.4 code. v3c 375 (437 before), v3p3 49 (incremental).

## Gaps
- G25 (new): G24's Windows benefit is untested: T-V20 only loads modules under Wine, never opens an editor twice. Covered by the
  user's FL Studio test (P4.5, G12); optional: a Wine editor test via the mini-daw Windows build (does not exist).
- Open from before: G11, G12/G13, G15, G16, G17, G20, G23 (Phase 7), G18 (Phase 7, P7.10), Minimoog mouse notes (P4.5).

# Crosscheck after P4.5 part + P4.6 (2026-12-18)

## Spec ↔ tests ↔ code
- S-V15 ↔ T-V27 ↔ `brighton/bj_keys.c` `bjReleaseKeys()`/`bjKeyPanelAt()`, called only by the Minimoog editor (only key panel).
- S-V16 ↔ T-V28 ↔ `cmake/BuildInfo.cmake`, `brisbane_build_info` linked by plugins and apps (CMakeLists.txt). v3c: 40/40 apps carry the line.
- S-V17 ↔ T-V29, T-V30 ↔ `common/BjStandaloneApp.cpp`: `preferredOutput()`, 48 kHz setup, saved device wins (JUCE uses the saved
  XML before the preferred setup), `autoOpenMidiDevices` true, no-output AlertWindow, SIGTERM/SIGINT → save + quit, per-synth
  `<product>.settings` in `~/.config/brisbane`. Install rules: `BRISBANE_APP_INSTALL_DIR`, `BRISBANE_DESKTOP_INSTALL_DIR` ↔ T-V5 7/7.
- S-V18 ↔ T-V31 ↔ `common/BjContrast.h`: presets AA/AAA/Max, custom clamped to 4.5..21, `standalone.conf`, menu Options > Contrast.
- S-V12 ↔ v3c app: NEEDED libfreetype, libasound, libstdc++, libm, libgcc_s, libc; max GLIBC_2.38, GLIBCXX_3.4.32.
- S-N4: `modnotice.py --check` 0 of 606.

## Doc/code mismatches, fixed (Spec 0.16)
- S-V17 said "system default output (PipeWire through ALSA `default`)"; code prefers the sound server's ALSA device. Spec, README,
  Plan P4.6.2 and the comment at the top of `BjStandaloneApp.cpp` reworded (comment only; the next build relinks all 40 apps).
- S-V17 lacked the install dirs and Windows plan; added.
- S-V15 said a drag "plays the key under the pointer"; true for the Minimoog key panel only, the 38 others keep the first key.
  Reworded to "at most one key sounds" (= T-V27 PASS rule).
- S-V16 said "plugin binary"; apps carry it too. S-V12 listed only the plugins' libraries; apps add libasound.
- README: build ID "every module and app"; P4.6 output choice; libasound note. Tests T-V28: apps result.

## Gaps
- G27 (new): S-V15 on the 38 editors without a key panel rests on code reading (porter's mouse-up re-press); T-V27 exits 4 (n/a)
  for them. Covered by the user's mouse test (P4.5); optional: extend keys_test.c to inject a click/release on a plain keyboard.
- G28 (new): S-V17 "saved device wins" and S-V18 menu change are not automated (T-V29 checks only that settings are written; T-V31
  menu by hand). Optional: T-V29 second start with a settings file naming another device.
- Open from before: G11, G12/G13, G15, G16, G17, G20, G23, G25, G26 (Vox300 app flake); G18 (Phase 7, P7.10).

## G16 closed (2026-12-18, after P4.6.5)
- `extractBitmaps()` in all 40 editors caches only a complete count; a short count is retried on the next editor open.
  T-V34 (new, `tools/check-bitmap-retry.sh`): PASS on MoogMinimoog + ArpAxxe; old code FAILs the same test.
- Open: G11, G12/G13, G15, G17, G20, G23, G25, G26, G27, G28; G18 (Phase 7, P7.10).

## G15 closed (2026-12-18)
- Case-only twins extract case-unique (`<name>_lc.xpm`), libbrighton `xpmread()` maps the lowercase name (VST3 builds only).
  S-V13 limit removed (Spec 0.17); T-V22 stricter; T-V35 new. Code and Spec agree.
- Open: G11, G12/G13, G17, G20, G23, G25, G26, G27, G28; G18 (Phase 7, P7.10).

## G26 closed (2026-12-19)
- Not an app bug: `check-standalone.sh` recorded JUCE's short-lived probe stream (device scan) instead of the app's real output
  stream. Reproduced 1/16 (VoxContinental, not Vox300). Script waits for the `audio` log line, takes the newest stream node
  of the PID, writes `nodes.txt`. 20/20 PASS. T-V29 text updated; S-V17 unchanged.
- Open: G11, G12/G13, G17, G20, G23, G25, G27, G28; G18 (Phase 7, P7.10).

## G27 closed (2026-12-19)
- T-V27 now covers all editors (37 PASS, 3 without keyboard n/a; `OLD=1` control FAILs all 37). The editors' keyboard areas
  live in `Source/BjKeyRegion.h` (36 editors, no behaviour change; Minimoog keeps its key panel logic). Every key of every
  keyboard panel lies inside its editor's area, except HammondB3's preset keys (no note, latching like Bristol's).
- S-V15 unchanged; code and Spec agree.
- Open: G11, G12/G13, G17, G20, G23, G25, G28; G18 (Phase 7, P7.10).

## G28 closed (2026-12-19)
- T-V36 (saved device wins; missing device → sound server) and T-V37 (contrast via the Options menu, saved, drawn, re-read)
  automated: `tools/check-standalone-settings.sh`. Found and fixed: missing saved device fell back to ALSA `default`
  (S-V17 reworded, Spec 0.18); standalone.conf CRLF → LF.
- Open: G11, G12/G13, G17, G20, G23, G25; G18 (Phase 7, P7.10).

## G23 closed (2026-12-19)
- `brightonOBXa.c` obxaLoadMemory/obxaSaveMemory: `name` printed with `%s` before its NULL check. NULL name now falls back
  to "obxa" at function entry (all callers pass the app name, so no behaviour change). 4 `-Wformat-overflow` warnings gone
  (plugin and native build). OberheimObxa GUI smoke PASS, teardown CYCLES=3 PASS (v3p3, tmp/keys).
- G11 (Ubuntu 24.04): user confirmed VST3, apps and mouse keyboard on the 5cb7f51 tarball. New G29 (later): enlarged editor
  only upscales Brighton's image.
- Open: G12/G13, G17, G20, G25, G29; G18 (Phase 7, P7.10).

## G20 closed (2026-12-19)
- HammondB3 and HammondOrgan voices drew tonewheel start phases from `std::rand()`: process-wide state advanced by the host,
  other plugins and earlier instances. Now a local `std::minstd_rand` with seed 1 per gearbox init. mini-daw T-V8..T-V11:
  r1~r2 = r1~r3 = 0.00 dB (was up to 2.7), two full runs byte-identical (20 WAVs); audit 95/95 (B3), 55/55 (Organ).
- Open: G12/G13, G17, G25, G29; G18 (Phase 7, P7.10).

## G17 closed (2026-12-19)
- Juno `test/voice_render_test.cpp` and `test/native_harness.c` now built with `BJ_BUILD_TESTS` (BristolJunoVoiceTests,
  BristolJunoHarnessTests) and run by run-audit-tests.sh (T-V12). Voice test was stale: written for the porter's early invented
  defaults; since fix round 3 the defaults are juno0.mem (pulse + sub, resonance 0.95, cutoff 0) and it measured 4710 Hz. It now
  sets a clean saw patch and checks A4 = 440 Hz, A5 = 880 Hz (±3 %). Harness: PPMs to cwd instead of fixed /tmp paths, 3
  WORKS/BROKEN checks, exit code. Juno 5/5 PASS.
- Found on the way: run-audit-tests.sh's new-in-/tmp check compared with a marker on virtiofs (host clock ~0.1 s ahead) and
  missed early /tmp writes; now uses the VM clock (`-newermt @<start>`), verified with a probe.
- Open: G12/G13, G25, G29; G18 (Phase 7, P7.10).

## G18 closed (2026-12-19)
- New `vst3-modern/common/BjWrap.h` (`bjWrap(x, n)`: [0, n) in bounded time, non-finite → 0; identical bits to the old loops
  within one period). 25 wrap loops replaced in Solina, Roadrunner, Granular, Mixer, Trilogy (voice + bit1osc), BitOne, Stratus
  (bit1osc + trilogyosc, incl. `while ((wtp -= 1024) >= 1024);`), Jupiter8. Not changed: BristolChorus.h `histOut_` (7 synths)
  and Rhodes `histout_` (range from constant presets), Hammond note loops (int, bounded).
- T-V38 PASS (tools/check-bjwrap.cpp); mini-daw renders of the 7 instruments byte-identical before/after; audit 8/8.
- Open: G12/G13, G25, G29.

# Crosscheck after P4.7 (2026-12-24, after 768dceb)

## Spec ↔ tests ↔ code
- S-V19 ↔ T-V39..T-V46, T-V53, T-V54 ↔ `common/BjSimpleView.h`, `BjModules.h`, `BjKeyboardPanel.h`, `BjUiKeys.h`,
  `BjPresets.h`, `brighton/bj_memory.c`: vertical faders, On/Off buttons, choice boxes; hover text name + range + default;
  double-click default; names 12/11/10 pt + short forms + ellipsis; LMW tints = Spec values (`BjContrast.h unitDesign`,
  gap #EEEEEE); placeholder words = Spec list incl. Reserved; state `bjView`/`bjKeys`/`bjPreset`, config `view`/`keyboard`;
  Mixer `simpleAvailable=false` (no view buttons, no keyboard); presets in 39 processors.
- S-V20 ↔ T-V47, T-V48 ↔ `BjSchematic.h`, `BjSchematicView.h`: 39 `brisbaneSchematic()` (all but Mixer); 10 Hz timer;
  squeeze to 70 %, 9 pt floor; Tab / arrows / Return; highlight 2 s in the Simple view; `bjSchLayer`; fallback to Classic.
- S-V21 ↔ T-V49..T-V52 ↔ `BjStandaloneApp.cpp`, `BjEditorHost.h`, `BjWindowHooks.h`: `_NET_WORKAREA`, retry 700 ms × 8,
  native frame under `JUCE_LINUX || JUCE_BSD`, header Options only with the native title bar (Linux), Windows
  `maximiseButtonPressed`, `bjSize` + config `size`, On/Off = range 0..1 with interval ≥ 1 or bool, not choices.
- Tests T-V38..T-V54 each defined in Tests.md with a Spec item. S-N4: `modnotice.py --check` 0 of 659.

## Doc mismatches, fixed (Spec 0.29)
- S-V19 still said sections come "from an optional per-synth layout, else by the first word": no layout code exists;
  grouping is by BjModules. Reworded (per-synth layouts: later).
- S-V19 "Not in the Simple view (yet): panel keyboard, Brighton memory buttons": the on-screen keyboard and Preset box
  replace them. Reworded. Bit One paragraph (added today) moved after the Effects sentence it had split.
- Plan: Schematic view and presets boxes still open although done (39 + 39); "later" line listed compact view,
  keyboard and memories (done). Fixed.
- vst3-modern/README.md had nothing on P4.7: section "Changes in P4.7" added (files, state keys, tests).

## Gaps
- G30 (new, small, code): S-V19 "Tab moves between controls, arrow keys change the value" fails for faders: JUCE's
  Slider defaults to `setWantsKeyboardFocus(false)` and BjSimpleView never turns it on, so Tab skips every fader and
  arrows do nothing; the focus outline in `SimpleLookAndFeel::drawLinearSlider` is never drawn. Buttons and choice boxes
  do take focus. Fix: `c->slider->setWantsKeyboardFocus(true)`; test: extend the selftest (T-V41) or an xdotool Tab +
  Up check in check-simple-view.sh. T-V41 did not catch it (it moves values through the parameters, not keys).
  FIXED 2026-12-24: `setWantsKeyboardFocus(true)` in addControl; selftest (T-V41) checks focus + Up key per control.
- G31 (new): S-V21 Windows path (`maximiseButtonPressed`, the `#if` guards, no header Options) never compiled: v3w is
  older than S-V20/S-V21. Rebuild v3w + T-V20/T-V32 (Plan Next 4).
- G32 (new, follow-up of today): Bit One Simple view shows 0..1 values for addresses whose Bristol range is 0..63 etc.
  and keeps stepped 0/1 addresses as faders (Bristol treats them as continuous); decide whether to show ranges.
  FIXED 2026-12-24 (user: ranges): text functions in the Bit One processor; 0/1 addresses stay faders. T-V55.
- Builds: v3p3 only partly rebuilt after today's `BjModules.h` change (Bit One, BassMaker, Synthi); full rebuild + 40-synth
  T-V39..T-V47 before release.
- Open from before: G12/G13, G25 (Windows editor/sound, user's FL Studio test), G29 (editor upscaling, later).
- G33 (new, 2026-12-24, flaky test or race): T-V46 Bit One once FAIL: Memory 006 loaded through the panel gives
  a_p27/a_p38 (DCO-1/DCO-2 4') = 1, through the Simple preset box 0; 3 reruns PASS. Suspect: harmonics dispatch
  (bitoneHarmonics, restricted harmonics) order against the async panel sync. Watch; investigate if it recurs.
- G34 (new, 2026-12-24, code): BristolRolandJupiter8Tests 49/52 (panel arp/poly/hold/key; memory load/full/FRE; memory
  save/recall). Deterministic, also at 3fe157f (before format round 1). Last T-V12 44/44 was 2026-12-19/20. Bisect.
- G33 update 2026-12-25: recurs (Memory 004 and 000: a_p26/a_p38 = DCO-1 8' / DCO-2 4', panel 1 vs preset box 0);
  always footage addresses 24..27 / 35..38 (bitoneHarmonics). Real race, not test noise: investigate next.
- G33 FIXED 2026-12-25: cause: the preset box sets the parameters on the message thread; the audio thread's
  pollHostParams applies them in ascending address order, so the exclusivity enable (95/96) cleared all footages but
  the first (p26, p38 → 0) some time after load(); the selftest read before or after that. Bristol's memory load keeps
  the stored footages (its exclusivity reads the scratchpad, which MEM_LOADING does not write; the 95/96 enable branch is
  dead code: c is set to 2 before `if (c == 0)`). Fix: `PresetBackend::loadPhase` hook; Bit One applies a preset
  batch and program-change loads with exclusivity off (`memLoading_`); edits keep it.
- G34 FIXED 2026-12-25: bisect: f64237d 52/52, fd05ade 49/52. No code bug in fd05ade; the test held three stale
  assumptions: Hold Upper → lower (Bristol bug fd05ade fixed); Load single then Load twice within 1 s chained two
  double clicks (full load 11, then of its link 12 into lower); save/recall read a_ while a linked full load leaves the
  upper layer shown. Test fixed. That exposed midi chan/release (rms 0.0093, just under 0.01 by luck): the port's
  BRISTOL_ALL_NOTES_OFF released the lower layer only, Bristol's engine all (allNotesOff(audiomain, -1)); port fixed.
- G35 (new, 2026-12-25, watch): RhodesBassPiano Simple view: in the full suite a Classic/Simple switch sometimes answers
  after > 30 s (round 2: no-classic-2; after G34: no-simple-2, the view line came late). Not reproduced alone (3 runs +
  CYCLES=12 ×3). Suspect host load; if it recurs: timestamps in check-simple-view.sh, stack of the app while it waits.

# Crosscheck before release (2026-12-25, after 95938f7)

Scope: changes since the P4.7 crosscheck (768dceb): G30..G35, format rounds 1+2, G31 (v3w, v3c, packages).

## Spec ↔ tests ↔ code
- S-C1..S-C5 (Bristol tree) ↔ T-C1, T-C7: `clang-format --dry-run` 0 warnings. vst3-modern: 0 warnings, but no Spec item
  covered its style → S-C6 added (Spec 0.31), test T-C8.
- S-N4 ↔ `modnotice.py --check`: 0 of 1161 modified files need a notice.
- S-V19 Tab/arrow keys (G30) ↔ T-V41 selftest focus + Up key ↔ `BjSimpleView.h addControl`. Bit One ranges (G32) ↔ T-V55.
  Preset load = Bristol load (G33: no footage exclusivity) ↔ T-V46, Bit One audit "preset load keeps footages".
- S-V11 audit ↔ T-V12 44/44 (Jupiter8 test updated, G34). S-V12 ↔ v3c ABI 40/40 (GLIBC ≤ 2.39). S-V7, S-V17 Windows ↔
  T-V20, T-V32, T-V33 PASS at 875a344. S-V5/S-V17 install ↔ tarball install.sh PASS.
- S-V8 validator ↔ T-V7: last run 2026-12-16 (P4.2), before presets, Simple view, value text, window work, and S-V8 says
  extensive mode runs per release → G36, run started (v3c default, v3w Wine default, v3p3 `-e`).

## Doc mismatches, fixed
- vst3-modern/README.md: nothing on the code style or `.clang-format`: section "Code style" added (incl. loadPhase).
- README.md goal 2 had no status: Linux + Windows VST3 and apps done, testing before the first release.
- Findings.md: G33 and G34 port fixes added.

## Gaps
- G36 (new): T-V7 validator not rerun since 2026-12-16. CLOSED 2026-12-25: v3c 40/40 (47 tests), v3w Wine 40/40,
  v3p3 extensive 40/40 (537 tests, EmsSynthiAks too).
- G37 (new, user decision): no release checklist: version number / tag name (only upstream tags exist), release notes
  or changelog, where the packages are published (GitHub release? S-L4 "GitHub publication" is still under Later), and
  the CLAUDE.md CI/release cleanup rule once releases exist.
- Open: G35 (watch), G12/G13/G25 (user's Windows/FL Studio test), G29 (later); user's last preview of the tarball
  (875a344, current: no code change since).
