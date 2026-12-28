# Conversation 2026-12-22

## 1. Packages at adbc66c (user: "freeze edits and rebuild both packages from adbc66c"; started 2026-12-21 23:25)
- Earlier package runs were mixed or dirty (the tree changed during the "meanwhile" preset fixes); the dirty third v3c
  run was stopped (container), outputs written in its last 6 minutes deleted, then built again with the tree frozen.
- v3c rc 0 (ID modernise-142-gadbc66c): ABI 40/40 (max GLIBC 2.39), IDs 40/40, exports 40/40; tarball
  `tmp/brisbane-u2404.tar.gz` (40 plugins + 40 apps): install.sh in a fake HOME 40 + 40 + 40 menu entries, uninstall
  leaves only mimeinfo.cache.
- v3w rc 0 (same ID): T-V20 9/9, T-V32 41/41 (40 apps + install); zip `tmp/brisbane-win64.zip`: T-V33 in a fresh Wine
  prefix PASS (40 modules + 40 apps byte-identical, uninstall removes both folders).
- Packages contain: Simple view modules/keyboard, presets on 32 synths, Bristol memory walk, Odyssey VCF Mod 1 fix,
  deterministic SID loads.

## 2. Formatting before the release (user, 2026-12-21)
- "one full round of clang-format fixing deviating styles, and a second round fixing all if/for/while/switch without
  { }"; brace style: follow the current style; switch/case labels need no { }. Plan.md "Release preparation".

## 3. For later (user): window and view
- "start simple view always in full screen, add an expand/collapse button in the window manager, like LMW add a
  Normal/compact view for brisbane (compact default), items with only 0 or 1 still shown as fader → on/off button, the
  resize has issues (like earlier in LMW), fix the resize on xfce". Plan P4.7 "Window and view"; reading asked to confirm.

## 4. YamahaCS80 presets (user: "continue", Handover next 1)
- Diffs were a layout shift: CS80's Load (cs80MemoryLoad) loads with NOCALLS and dispatches itself (cs80MemoryShim:
  memory 0..79 → main panel 1, 80..127 → opts panel 0, 133..144 → mods panel 3); the generic walk sent 0..47 to the
  opts panel (first panel). Shim `bjCs80Target` for bjMemoryDeviceOf and the shim's loadMemory (MIDI program change
  now uses the Load layout; deviation from Bristol, as Roadrunner). T-V46 PASS (4 memories, 147 parameters), mini-daw
  PASS (r4/r5 silent as before, Tests.md). Box on: 33 of 34; off: OberheimObxa.

## 5. OberheimObxa presets (user: "yes, standalone only; continue with the OB-Xa loader")
- Window/view reading confirmed, standalone only (Plan updated).
- Panel side: shim bjMemoryLoadViaPanel presses the Load button (dispatch[MEM_START 50], c 16 → obxaLoadMemory at
  bank*10+location). List side: bjMemoryDeviceOf slot [0..44] → main panel (a_), [45..89] → pseudo panel 10 (b_),
  [90..103] → mods panel 2 (wheels 4/5 skipped); brisbanePresetExtra: buttons on for any value other than 0 (Brighton
  buttons), osc 2 tune through Brighton's rotary rounding (value/to, round, ×to, int), the four raw PWs (/16383),
  mode from slot 104..106, transpose: Up = slot 101, Down never kept (see below).
- Processor fix: Reset on (obxaDecay, dreset shared by both layers) sends no release knob, so the host kept an older
  release; on the Reset-on message the processor takes the release from the layer's memory.
- Bristol quirk (not changed, asked): transpose radio pair in the mods panel: Down (10) on, then Up (11) off in the
  same load sends layer B the default transpose, so after a load layer A is down, B is not; the processor's single
  transposeDown ends false. Factory memories 21 and 88 have Down set.
- T-V46 PASS (13 memories, 106 mapped + extras), mini-daw PASS. Box on: 34 of 34.
- User: "load as Down on both layers, fix the Classic panel too". brightonOBXa.c mods 10/11 (Transpose Down/Up radio):
  "off" sends the lower layer (sid2) the default transpose only when the other button is off too, as it already did
  for the upper layer. A load with Down now shifts both layers; clicks unchanged. List: Down = slot 100, Up = slot 101
  only without Down. T-V46 PASS, mini-daw PASS, native Bristol build (tmp/bm) compiles clean, clang-format clean.

## 6. RolandJupiter8 presets (user: "full load into lower, linked into upper, fix Classic too")
- One Jupiter memory = one layer (101 floats; 90 = link). Bristol's Load: single click = 65 voice devices into the
  layer shown; double click = full load into the layer shown, then the linked memory into the other layer.
- brightonJupiter.c (Classic, also native Bristol):
  - double click → `brisbaneJupiterFullLoad` (new, callable by the shim): memory into lower always, link only if
    > 0 and not empty (Bristol took link 0 = memory 0 and loaded nothing) → upper, else key mode All + Poly-1;
  - the first click of a double click loaded the voice into the layer shown: when that was upper, it is put back
    (undo copy) before the full load;
  - Hold Upper (device 93) reached the lower layer (jupiterChord tests c == 81, c was the arpeggiator controller):
    dispatch[93].controller = 81;
  - jupiterFilter sent the upper panel's filter mode to the lower layer in key mode All, unlike all other controls.
- Port: the processor kept the Mods panel only as engine depths (host params stale): shim bjModsPoll (event pump and
  after the test load) → message 0x1003 → host params from memory 65..79 (first poll only snapshots).
- List (editor): lower layer, mods, hold/modEn/arp globals via bjMemoryDeviceOf + map; extra: radio groups (last set
  button wins), key mode, linked memory (shim bjMemoryPeek) into b_, or All + Poly-1.
- T-V46 PASS (8 memories, 134 mapped + extras), mini-daw PASS, native build: no new warnings. Double-click undo in the
  Classic panel: by hand only (the test calls the full load directly).

## 7. SequentialProphet10 presets (user: "upper plus mode Poly, Classic unchanged")
- Prophet-10 memories hold one manual (48 devices, no link, no mode). Classic: upper Load → upper manual, lower Load
  → lower manual. Options asked: upper only / upper + Poly / both manuals. Chosen: upper + Poly.
- Shim: `bjMemoryLoadViaPanel` = panel to Upper, loadMemory into the upper manual (as pro10Memory case 1), then the
  Poly button (53); `bjMemoryDeviceOf` 0..47 → panel 0; `bjMemoryEnsureSeeded`. Editor: map u_ + kLayerSync, extra
  mode = Poly. Classic Load buttons unchanged.
- Port bug found: the mode parameter only changed the routing (lower channel, lowkey) via the Classic panel; the
  Simple view drops the panel, so its mode control and a preset's Poly did nothing. processBlock applies a changed
  mode (notes off, applyGuiMode).
- T-V46 PASS (64 memories, 49 params), mini-daw PASS, unit tests rc 0.

## 8. BassMaker presets (user: "continue with the BassMaker presets")
- 532 host parameters d0..d531 = memory floats = panel devices (pages 0..3 x 128, controls on panel 4); 2 factory
  memories (slot 1 damaged in Bristol, clamped the same way both paths).
- Shim: `bjMemoryLoadViaPanel` = Load button replay (dispatch[512+42], bmMemory c 10: notes off, loadMemory,
  bmStuffCallbacks, bmMemShim), then `bjPollMemParams` (0x1002 diffs → d<i>); `bjMemoryEnsureSeeded`.
  Editor: map d<i> → device i, no deviceOf, no extra.
- T-V46 PASS (2 memories, 532 params), mini-daw PASS, unit tests rc 0.

## 9. CrumarBitOne presets (user: "Lower, peer if dual")
- A memory = one layer (200 addresses) + saved mode (196: 1 split, 2 double) + peer (198). Classic: Load click =
  layer being entered (lower 189..0 / upper 99..0 through the entry pot); double click = peer into the other layer +
  mode, if dual. All 12 factory memories are Single without peer. Asked; chosen: lower, peer if dual, else Single.
- Shim: `bjMemoryLoadViaPanel` = enter Lower (220), `synth->loadMemory` (bitoneMemoryKey); dual: mode button
  (200/201), enter Upper (221), peer through bitoneMemoryKey; else Single (200/201 off). `bjMemoryPeek`,
  `bjMemoryEnsureSeeded`.
- Port bug: a_p/b_p were set only by the processor's reverse map of engine messages: values a load set but sent no
  distinct message kept the previous load's; stepped 1.0 came back as 0.5. New `bjAddrPoll` (each pump): diff of both
  layers' memories, all addresses after any memory load → processor 0x1004 mirrors the addresses a load dispatches.
- Editor: map a_p0..199 (deviceOf: 0..189 not inactive/no-load), extra keyMode + upper peer with the inherit rules
  (INHERIT_PRI/USE_PRI, INHERIT_120/121/122 while that lower DE is 0).
- T-V46 PASS (12 memories, 301 params); with a temporary dual patch (memories 5, 7, 12 dual, 12 with DE 122) PASS too,
  patch reverted. Mini-daw PASS. Unit tests 97/98: "brighton panel paint" BROKEN, same at HEAD (pre-existing).

## 10. EmsSynthiAks presets (user: "continue with the EmsSynthiAks presets")
- 315 memory floats = devices 0..314 = parameters d0..d314 (knobs, dummies, 256 pins); joystick and monitor switches
  (d315..318) are not in a memory. 4 factory memories (0, 1, 2, 999; 2 and 999 short, padded 0, same on both paths).
- Shim: `bjMemoryLoadViaPanel` = Load button replay (dispatch[MEM_START + 0], sAksMemory c 1: loadMemory), then
  `bjPollMemParams` (0x1002 diffs → d<i>); `bjMemoryEnsureSeeded`. Editor: map d<i> → device i, deviceOf
  `bjMemoryDeviceOf`. No Classic change.
- T-V46 PASS (4 memories, 315 params), mini-daw PASS, unit tests rc 0.

## 11. Packages at 2b6d5ce (user: "rebuild tarball and zip with the new preset synths")
- v3c rc 0 (ID modernise-153-g2b6d5ce): ABI 40/40 (max GLIBC 2.39), IDs 40/40, exports 40/40; tarball
  `tmp/brisbane-u2404.tar.gz`: install.sh in a fake HOME 40 + 40 + 40 menu entries, uninstall leaves only mimeinfo.cache.
- v3w rc 0 (same ID): T-V20 9/9, T-V32 41/41; zip `tmp/brisbane-win64.zip`: T-V33 in a fresh Wine prefix PASS (40
  modules + 40 apps byte-identical, uninstall removes both folders).
- Packages contain presets on all 39 synths with memories (new: CS80, OB-Xa, Jupiter-8, Prophet-10, BassMaker, BitOne,
  EmsSynthiAks).
