# Conversation 2026-12-15

## 1. P2.5 pushed, memory check, P2.6
- User pushed P2.5 (e228043). Asked whether memory knows the crosscheck rule and the /clear + handover advice.
  - Crosscheck rule: in global CLAUDE.md, no memory needed.
  - /clear + handover: was missing; saved as feedback memory (suggest /clear with updated Handover.md at break points to cut cost).
- P2.6: brighton retries the engine connection up to BRIGHTON_CONNECT_TIMEOUT (default 10 s). T-R9 PASS via new tools/connect-wait.sh.
- Found and fixed my P2.5 regression in smoke-all.sh (unset ENGARGS under set -u stopped the engine start). Smoke 5/5 after fix.
- P2.6 pushed. P2.7: full smoke on final Phase 2 build: 38/43, identical to Phase 1. Phase 2 done except T-R3b (user, local session).

## 2. Crosscheck end of Phase 2
- Report in Crosscheck-2026-12-15.md. Doc mismatches fixed (S-R2, S-R8, C6, Tests paths, Plan tool list). T-B3 run: PASS.
- Open gaps: G1 modification notices (129 files), G2 top-level README/CREDITS/COPYING (repo public), G3 `brisbane` launcher unplanned.
- User: add a no-functional-change phase to normalise code style ("k&k" read as K&R, line length 120, clang-format) and a clang check build. Drafted as Phase 2b, pending confirmation.
- User: standardise on braces on their own line (the majority), keep tabs. Measured: own-line braces ~84%, else own line majority, return type own line. Phase 2b confirmed, P2b.1 updated. G1–G3 still open.
- User: do G1 and G2, park the launcher in Phase 6. Done: modnotice.py (126 files), ChangeLog entry, README.md/CREDITS/COPYING, P6.8. T-N1, T-N2 PASS.

## 3. Phase 2b (new session after /clear)
- Handover read. modernise already pushed (ef4b6b0). No CI or releases yet.
- User: start Phase 2b.
- Baseline `-g0 -O2` build: 222 objects. A second identical build gives the same hashes, so the build is deterministic.
- Least-churn clang-format trial on 28 files. The 120-column limit re-joins wrapped lines, which is most of the churn; kept because the user chose 120.
- First reformat used C++ mode: objects were identical, but `*operator = x` became `*operator= x` (2271 sites) and `new ++` appeared.
  Reset the 13 unpushed commits and redid everything with `Language: C`.
- Final: 12 per-directory reformat commits, all 222 objects byte-identical, clang-format clean, idempotent. gcc warnings went from 225 to 156.
  The 65 misleading-indentation warnings vanished; the pre-format list is saved in logs/.
- clang 21 build: 0 errors. Safe fixes in P2b.2; 4 unclear suspects plus the argv pattern added to Findings.md for Phase 7.
- mkdiff.sh -f, .git-blame-ignore-revs, and modnotice re-run (190 more files).
- Spec S-C1..S-C4; Tests T-C1..T-C6, all PASS. Smoke on the final build: 38/43, identical to P2.7. Phase 2b done.

## 4. Crosscheck end of Phase 2b
- Report appended to Crosscheck-2026-12-15.md. Re-ran T-B3, T-B5 and T-B8 after the reformat: all PASS.
- Fixed: Findings line numbers (off by one after the notice commit), T-N1 count, Handover warning count and tmp/bm note, Spec version, ChangeLog and README entries.
- Gap: gcc's own suspect warnings (sequence-point, array overrun, overread, nonnull, restrict) were not in Findings; added.
- User: prefers braces on every if/for/while body, even one-line ones; apply later where unambiguous.
  Trial with clang-format InsertBraces: only brace lines added, about 7150 pairs in 197 files. Planned as P2b.7, guarded by identical -g0 objects.

## 5. P2b.7 braces
- User: do P2b.7 now; the suspect bugs wait for Phase 7 (added as P7.9).
- InsertBraces: 14305 brace lines in 198 files, 11 commits, added to .git-blame-ignore-revs.
- Objects identical in 4 configs: default, jack-session, no-JACK, and debug macros on. Debug mode does not compile in 3 files, before and after alike:
  original debug-only bugs, added to Findings. No files had to be left out.

## 6. New session after /clear (Phase 3 start)
- Handover read. Local modernise at 9b40e97 (handover commit), origin at 31562fc: one commit unpushed. No CI, no releases.
- User agreed: tree `vst3-modern/`, JUCE by FetchContent (local copy in tmp), porter's C++ style kept for now. Start P3.1.
- Import commit: 40 `source/` dirs copied verbatim to `vst3-modern/synths/<Folder>/`.
- Top-level CMake, scripted per-synth edits (unique helper target names, no `../JUCE`).
- Found: BJ_PRODUCT_NAME/BJ_PLUGIN_CODE as CACHE vars gave every synth the first one's name and code; fixed. Empty MinGW sys/wait.h shim hid the system header; fixed.
- Pristine brighton C needs gnu17 under gcc 15: temporary until P3.2.
- Full build 40/40, 0 errors; T-V1, T-V13, T-V14 PASS. FetchContent network path checked.

## 7. Crosscheck after P3.1
- User pushed (07dbd13). Crosscheck appended to Crosscheck-2026-12-15.md.
- Fixed: S-N4 notices missing in 80 changed VST3 files (modnotice.py extended), stale override comments, Spec C4/version, tool lists, CREDITS (vst3-modern, JUCE), Findings (P3.1 notes, stale path).
- Gaps G8 (COPYING in vst3-modern, at S-L4) and G9 (per-synth project() leftovers, P3.2).

## 8. New session after /clear: P3.2
- Handover read; start P3.2.
- Survey: of the brighton copies only `brightonDevice.c` (index -1 guard in HammondB3, Poly800, Granular) and the BassMaker panel
  differ from pristine; CrumarBitOne has its own `BrightonC.c` (malloc slack); shim variants only move `BRISTOL_VOICECOUNT`.
- Porter's two fixes moved into the modern Bristol tree. Shared library in `vst3-modern/brighton`, `brisbane_add_brighton()` per synth,
  LINK_GROUP RESCAN. 40 copies removed. gnu17 gone. G9 done.
- First full build: SID (pristine sid.c copy, K&R) and Mixer (lost `functionOp` rename) failed; fixed: modern sid.c, property on new path.
  Rebuild: 40/40, 0 errors, IDs 40/40.
- New `gui-smoke-vst3.sh`: mini-daw needs a window manager on Xvfb (JUCE BadAtom otherwise) and an audio device to play (left out).
  P3.1 and P3.2 builds both 39 PASS + Mixer SKIP.
- Native Bristol rebuilt: 0 errors, 156 warnings; smoke of affected emulations PASS (granular as before).

## 9. P3.3 exports
- User pushed (712105d), deleted tmp/v3 on request. Start P3.3.
- Version script on every VST3 module + hidden C visibility. Exports 533 → 3.
- mini-daw (RTLD_LOCAL) showed no clash even before; LD_DEBUG co-load test (RTLD_GLOBAL) showed 462 cross-bindings before, 0 after.
- Full build 40/40, 0 errors, 868 warnings. Exports, IDs, GUI smoke, multi-plugin groups, same-plugin pairs, co-load ring: all PASS.

## 10. P3.4 paths
- User pushed P3.3, deleted tmp/v3p2 on request. Start P3.4.
- Found: all 40 plugins extract bitmaps to fixed `/tmp/bristol-*` names on Linux; my GUI smoke runs had left 40 dirs in /tmp: removed.
- `common/BjPaths.h` `bjCacheRoot()` (XDG cache / macOS Caches / Windows %TEMP%), used for bitmaps, DiagLog and OB-Xa memories; editor text names the real dir.
- Build 40/40, 0 errors. Smoke now also checks T-V4 (cache dir, no /tmp leak): 39 + Mixer SKIP. XDG run and DiagLog build PASS.
- Noted for later: plugins `setenv("BRIGHTON")` in the host process.

## 11. P3.5 install
- New session after /clear; Handover read. User: start P3.5.
- JUCE already writes the bundle layout. Added install rule per synth (`BRISBANE_VST3_INSTALL_DIR`, default `~/.vst3`).
- First test: `cmake --install` also installed JUCE's SDK files and juceaide (to /usr/local, only in a DESTDIR stage), and a relative
  dir became `<repo>/lib/vst3` (PATH cache type; removed). Fixed: JUCE `EXCLUDE_FROM_ALL` (CMake 3.28), STRING cache type.
- `check-vst3-install.sh` (T-V5) 6/6. Exports and IDs 40/40; GUI smoke 39 + Mixer SKIP; `VST3DIR=` smoke from the stripped install PASS (5 runs).
- Real `~/.vst3` not touched.
