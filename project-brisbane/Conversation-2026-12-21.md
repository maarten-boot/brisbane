# Conversation 2026-12-21

## 1. P4.7 follow-ups (user: "continue" → chose "P4.7 follow-ups")
- `common/BjSimpleView.h`:
  - Placeholders hidden in the Simple view only (host params, state, Classic keep them): a name word Spare, Dummy, Unused,
    Picture or Pad/Pad<n>. Report `hidden=`.
  - Sections above 40 controls split by the next word, repeated while needed; names that cannot split stay in the parent.
    Report `largest=`. First-word grouping now needs two names that each leave a label (a lone "Volume" + "Volume Fine" no
    longer forms a section "Volume"); placeholders no longer count.
- `common/BjEditorHost.h`: BRISBANE_SIMPLE line + `hidden=… largest=…`; `tools/check-simple-view.sh` lists them.
- `tmp/mm` BassMaker: PASS, params=402 hidden=130 sections=71 largest=6 (64 "Page X Step n" sections of 6 faders).
  Note: BassMaker's global controls (Speed, Duty, Transpose, Page Active/Select, Direction) come after the 64 step sections
  (parameter order kept).
- Spec 0.21 (S-V19), Tests T-V43.

## 2. Layers, modules, keyboard (user: effects missing; CS80 layers in one block; modules per layer with LMW colours, light
##    grey gap; 1 or 2 keyboards, collapsible) — confirmed: "vcu" = VCO; audit all 40 for effects; keyboard Simple only;
##    manuals only (no pedals)
- Cause CS80: names "CH-I …"/"CH-II …" split at '-' → one section "CH".
- Effects audit (subagent, read-only): every Brighton effect control is already a host param; none hidden by the filter
  (Vox300 "Reverb Dummy 31..33" are inert stubs, engine reverb commented out); Solina "Withdrawn11..15" → filter now
  also hides "Withdrawn". Engine-only effects (no panel control): BitOne, Bme700, DX7, Granular, Jupiter-8, SID.
- Parameter names of all synths dumped via mini-daw `params` (tmp/pnames).
- New `common/BjModules.h` (std-only classifier + group()), `tools/check-bjmodules.cpp` (T-V44 PASS).
- `BjSimpleView.h`: layer boxes, modules with tinted title bars (LMW unit colours, values only), grey gap; Palette.ratio,
  Palette::tint/gap, contrast pairs added.
- Keyboard: `common/BjUiKeys.h` (per processor `uiKeys`, merged first in processBlock; 39 processors, Mixer none),
  `common/BjKeyboardPanel.h` (61 keys C2..C7 per manual, Hide/Show, state `bjKeys`, config `keyboard`). Two manuals:
  HammondB3 (Upper ch1, Lower ch2), Vox300 (Upper ch2, Lower ch1), Prophet-10 (follows Dual/Layer). EditorHost gets
  `&uiKeys` as 5th ctor arg. Selftest T-V45 (`BRISBANE_KEYS`).
- tmp/mm (CS80, Minimoog, BassMaker): check-simple-view PASS incl. keys; CS80 layers CH-I/CH-II.

## 3. Presets (user: "program switchers not in the simple view … presets dropdown")
- Typo noted: "probabaly" → probably.
- Findings: programs live in the shim's 1000 memory slots (37 synths; Jupiter-8/BitOne own factory tables, Mixer
  separate), seeded at panel init; Bristol .mem files have no names. Loading in the Simple view needs a device → param
  map per synth. Planned as the next step (Plan P4.7).

## 4. Tests of modules + keyboard on v3p3; presets (user: "wait for the build, run the tests, then start presets")
- v3p3 build rc 0 (40 bundles, no warnings from the new headers). IDs 40/40, exports 40/40, Simple view 39/40 (Bme700
  "Opts Filter Tracking Amount" cut → leading "Opts" dropped from labels, then PASS), GUI smoke 39 + Mixer SKIP,
  standalone 39 + SKIP, audit 44/44, contrast report all ok.
- Schematic view (user: "a schematic view like LMW … how the synth/organ internally routes"): decided per-synth routing
  from bristol<synth>.c, after presets (Plan P4.7).
- Presets: `common/BjPresets.h` (list, load without panel, selftest vs panel loadMemory), EditorHost 6th arg + Preset
  box (Simple view) with a full-contrast "Preset" label (JUCE draws the empty-box text faded), shim
  bjMemoryEnsureSeeded/bjMemoryLoadViaPanel, editor brisbanePresetMap() (tools/add-presets.py, 34 synths),
  tools/check-presets.sh (T-V46). Minimoog pilot: stepped controls store positions → convert via parameter range;
  62/62 memories equal. Full v3p3 build started.

## 5. Test chain, commit (user: "wait for the tests, commit, then do the fix")
- v3p3 (presets build): T-V46 14/34; IDs/exports 40/40, Simple view 40/40, GUI smoke 39 + SKIP, standalone 39 + SKIP,
  settings 40/40, audit 44/44, mini-daw 3/3 (CS80 r4/r5 silent: known since 2026-12-17), T-V44 PASS, contrast all ok.
- Cause of most T-V46 failures: the porter's shims send memory value i to one panel; Bristol walks the panels
  (Findings). User chose "fix both" and "commit now with presets only where T-V46 passes".
- Presets off for 21 synths (20 FAIL + Poly800 with 0 mapped; check-presets.sh now fails on 0 mapped); relinked.
- Commit after relink: T-V46 13/13 on, switched-off synths show no box; Simple view CS80 + Poly800 PASS. tmp cleaned (user OK): old gs-/smoke-/p*/t-* output, stage-v3c, old logs; packages kept.

## 6. Memory loads on multi-panel synths (after /clear; user: "continue")
- New `vst3-modern/brighton/bj_memory.c` (+ `shim/bj_memory.h`, in brisbane_brighton): `bjMemoryTarget(app, defaultPanel,
  index, value, &panel, &device)` = Bristol loadMemory's panel walk; `bjMemoryParamChange(win, app, ...)`.
  Deviation (documented in the file): on a skip (text device, value out of from..to) Bristol goes on to the next panel
  with the same index (could set an unrelated device, e.g. a keyboard key); here a skip sets nothing.
- 37 shims (all but Mixer, BassMaker, CrumarBitOne): `bj_synth.resources = &<x>App` in bjInitSynth (as brighton.c),
  loadMemory loop → `bjMemoryParamChange(synth->win, synth->resources, synth->panel, i, &event)` (26 direct + 10 inline
  walks replaced; KorgMs20 keeps its own loader), export `bjMemoryDeviceOf()`; Bridge.h declares it. Script tmp/memwalk.py.
- `BjPresets.h`: PresetMapEntry.panel (table's panel, else 0), presetMap() keeps all panels, PresetBackend.deviceOf;
  load() walks memory indexes 0..active and sets entries matching (panel, device); NaN values skipped.
- 34 processors pass bjMemoryDeviceOf; `add-presets.py` updated (no MAIN_PANEL). The 21 off synths switched on for the
  T-V46 run (list tmp/presets-was-off.txt); full v3p3 build started.
- v3p3 build rc 0. T-V46 all 34 (user: "run check-presets on all 34, switch off the failing ones, commit, update
  Handover.md, suggest /clear"): 14 PASS (+KorgPoly800), 20 FAIL. Failing 20 switched off again (tmp/presets-off.txt),
  relink. Samples in Findings (Roadrunner list shifted by 4 devices vs panel; Obx only oscPWPanel).
- Relink rc 0; T-V46 14/14 with the boxes on (tmp/t-v46on). Commit.

## 7. CrumarRoadrunner presets (user: "meanwhile fix the CrumarRoadrunner preset diffs"; v3c/v3w package rebuild runs)
- Cause 1: brightonRoadRunner.c's Load button (memCallback) loads with BRISTOL_NOCALLS and dispatches itself:
  memory 0..3 → Mods panel 4, 4..25 → Options panel 0, 26..27 → Memory panel 3 devices 0..1. Bristol's generic walk
  (MIDI program change, our selftest) sends 0..21 to the Options panel: 4 devices off. Shim: `bjRoadrunnerTarget()`
  with the button's layout, used by loadMemory and bjMemoryDeviceOf.
- Cause 2 (generic): host parameters follow the panel through `bjPollMemParams()` (memory diff forward, in the event
  pump); `bjMemoryLoadViaPanel` did not pump, so the selftest read stale values. 22 shims with that poll now call it
  after the load (as the pump after a Load click does).
- Roadrunner app rebuilt alone (ninja -j1, v3c build uses 2): T-V46 PASS (6 memories, 28 parameters); box on.

## 8. OberheimObx presets (user: "meanwhile fix the OberheimObx preset diffs")
- Cause: brightonOBX.c obxLoadMemory (Load button) loads with MEM_LOADING (PW knob routine silent), then sends
  (0,0,(int)param[15]) and (1,0,(int)param[42]) raw to the engine and resets Auto (device 42). The selftest's panel
  load was the bare loadMemory, so oscPWPanel stayed stale. Factory files hold either an engine value at 15 (obx0:
  5342) or a knob position (obx1: 0.71 → (int) 0, as in Bristol).
- Shim bjMemoryLoadViaPanel = the button's sequence. BjPresets.h: optional PresetBackend.extra (after the map) +
  extraParams (compared by the selftest). Obx editor `brisbanePresetExtra`: osc1PW/oscPWPanel = (int)v[15]/16383,
  osc2PW = (int)v[42]/16383. T-V46 PASS (21 memories, 47 parameters); box on. Committed before the first v3c run
  ended, so the second run builds it (BjPresets.h change recompiles the 34 processors there).

## 9. OberheimObxa presets (user: "meanwhile fix the OberheimObxa preset diffs")
- seqRate (device 79) differed: Bristol's OB-Xa memory holds devices 0..44 (ACTIVE_DEVS); its Load never sets 79; the
  list read slot value 79 (other data). Map now drops devices >= 45.
- Then a hollow PASS: the OB-Xa table's 4th field is `layer` (a_/b_ prefix), not a scale; names like "glide" are no
  parameters, both sides read 0. Only the OB-Xa table has a layer field. Selftest now fails on such ids
  (BRISBANE_PRESET_MISSING); Roadrunner still PASS with it.
- OB-Xa needs a layered loader (obxaLoadMemory: layer A v[0..44], layer B v[45+i] = mem.param[80+i], mods v[90+i],
  mode flags and PWs v[104+j]; panel side via the app's midiCallback MIDI_PROGRAM → obxaLoadMemory). Box stays off;
  grouped with Jupiter-8 / Prophet-10 (layered).

## 10. KorgPolysix presets (user: "meanwhile fix the KorgPolysix preset diffs")
- Only modeMono/modePoly differed. brightonPoly6.c's Load button (poly6Memory case 17): loadMemory, then fixModes
  (mono if memory 18 != 0, else poly; mode buttons silent while loading) and poly6Hold (hold = memory 17 != 0).
- Shim bjMemoryLoadViaPanel = that sequence; editor brisbanePresetExtra sets modeMono/modePoly/hold the same way.
  T-V46 PASS (14 memories, 33 parameters, no MISSING); box on.

## 11. MoogMemorymoog presets (user: "meanwhile fix the MoogMemorymoog preset diffs")
- Diffs were stale panel-side values; the bjPollMemParams-after-load fix (§7) already covers it: T-V46 PASS
  (9 memories, 94 parameters) with no code change; box on. Other "poll" synths may pass the same way.

## 12. The 14 poll synths (user: "test those 14 and switch failing ones off", then "finish, commit, rebuild the package")
- Box on, apps rebuilt one by one (-j1), T-V46 each (tmp/t-poll14): 11 PASS (Bme700, CrumarStratus, Granular,
  HammondB3, HammondOrgan, KorgMs20, MoogSonicSix, VoxContinental, VoxContinental300, YamahaDX7, Arp2600 — Arp2600
  now lists 17 memories), no MISSING. 3 FAIL, box off again: ArpSolinaStringEnsemble (panel d18..31 still stale/1.0),
  SID, YamahaCS80 (CS80's own Load dispatch, cs80MemoryShim). Boxes on: 29 of 34.
- Mistake: the second v3c run configured at 22:21 while the 14 boxes were switched on uncommitted (build ID dirty).
  Package: after this commit, v3c is built again (incremental) before packing.

## 13. ArpOdyssey presets (user: "meanwhile fix the ArpOdyssey preset diffs")
- Only vcfMod1 (VCF Mod 1 slider, device 32; routed KBD/SH by toggle 43) differed. Porter's processor bug: it routed
  the slider's (126,23)/(3,3) messages by its own toggle state. (a) The toggle routine (126,31) sends a 0 and the slider
  value on the opposite routes: the processor kept the 0, so every toggle message (memory load, Classic click) set
  vcfMod1 = 0 and the host sync moved the slider to 0. (b) In a load the slider (32) comes before the toggle (43); its
  routine already routes by the new memory 43, the processor by the old state: dropped.
- Fix (PluginProcessor): both routes set vcfMod1; after a toggle message the next two are skipped (filtToggleSkip_).
  T-V46 PASS (8 memories, 60 parameters); mini-daw ArpOdyssey PASS (render, editor, state, automation). Box on.

## 14. ArpSolinaStringEnsemble presets (user: "meanwhile fix the ArpSolinaStringEnsemble preset diffs")
- Same pattern as Roadrunner: brightonSolina.c's Load button loads with NOCALLS and dispatches 0..15 → panel 0,
  16 → Effects switch (panel 4), 17..32 → panel 1; the generic walk was one device off from 16 on. Shim
  `bjSolinaTarget()` for loadMemory and bjMemoryDeviceOf. T-V46 PASS (10 memories, 33 parameters); box on.

## 15. SID presets (user: "meanwhile fix the SID preset diffs") — partly
- Test panel load now uses the panel's own routine (synth->loadMemory = loadMemoryKeyShim: loadMemory +
  loadMemoryShim) and forwards every polled value after it (the stale snapshot cascaded one diff into later memories).
- PresetBackend.extra for SID: (a) Poly-1 (memory 70) gangs voice controls 0..15/20..35/40..55 in the load; the walk
  reads each value when it gets there, so voice 1 reaches voices 2, 3; (b) old key-mode layout (memory 109 = 0): first
  set button k of 70..73 moves to 69+k; (c) with Poly-1 still set, voice 1 (0..19) copied to voices 2, 3; (d) device
  110 (withdrawn scale 0..15) rounds as brightonScale.c considercallback (float, fraction > 0.5 up).
- Now 3 of 9 memories equal; 13..18 (old format, Poly-1) differ only in the ADSR scales 12..15/32..35/52..55: a ganged
  write reaches a device only if its value changes, so the result depends on the panel state before the load (history).
  Box stays off; decision asked from the user.
- User: "fix it in the Classic panel too, make SID loads deterministic". SID shim loadMemory: in Poly-1 the memory is
  ganged first (voices 2, 3 = voice 1 for 0..15) before the walk, so the ganged writes all carry the same value (no
  dependence on the panel before the load). T-V46 PASS (9 memories, 118 parameters); mini-daw SID PASS. Box on.
