# Conversation 2026-12-23

## 1. Schematic view, pilot Minimoog (user: "continue with the schematic view")
- Asked; chosen: live view, a click opens the module in the Simple view (no editing in the schematic); pilot MoogMinimoog.
- Model `vst3-modern/common/BjSchematic.h` (no JUCE): blocks on a grid with ports, edges with conditions on host
  parameters (= < > !), live state: edge on = its conditions hold; block used = output, or an on edge into a used block
  (fixed point); line solid = on and target used. `check()` against parameter ids and Simple view modules (also overlap,
  ports, output block). Builders `block()` / `edge()` (aggregate init warned about fields left out).
- View `common/BjSchematicView.h`, own drawing (LMW as model only): triangles, ENV box with ADSR, NOISE trace, KEYS
  keyboard, OUT circle; Simple view unit tints; solid/dashed; legend and notes line; hover texts (block, line with its
  switch and value); click and Tab/arrows/Return open the module; 10 Hz refresh.
- EditorHost: 7th argument (diagram factory), Schematic button only when given, views Classic | Simple | Schematic
  (`bjView`, config `view = schematic`, falls back to Classic without a diagram); keyboard and preset box in Schematic
  too; T-V47 env output BRISBANE_SCHEMATIC / _PROBLEM / _AT (block centres, after the window is shown) / _OPEN.
  SimpleView `showSection(layer, title)`: scroll, outline 2 s.
- Minimoog diagram (PluginEditor.cpp `brisbaneSchematic`) from mini_voice.cpp: osc 3 keys or wheel-rate LFO, mod bus =
  osc 3 / S&H noise (Mod knob) x wheel, Osc Mod 1/2 and Filter Mod, Mix switches + levels (osc 3's level also scales
  its mod bus part), contour, key tracking ("Filter Velocity"), velocity on loudness ("Filter KBD"), On/Off + Master.
- First run: selftest flipped one parameter at a time: noise -> mixer "changes nothing" (Noise Mix 0 by default) ->
  per edge, the other conditions are made to hold first. Layout: envelopes moved left of the blocks they feed; titles
  wrap instead of squeezing; port names below box titles. Block centres were printed before the window was placed ->
  printed with the delayed BRISBANE_EDITOR line.
- T-V48 23/23 PASS; T-V47 MoogMinimoog PASS (12 blocks, 23 edges, 21 conditions, opened 12/12, reopen schematic),
  MoogSonicSix (no diagram) PASS. Full v3p3 rebuild for the EditorHost change, then T-V39..T-V45 regression.

## 2. Regression after full v3p3 rebuild (EditorHost change)
- ninja v3p3 -j2: rc=0, 0 warnings from BjSchematic/BjSchematicView/BjEditorHost/BjSimpleView.
- T-V39..T-V45 (check-simple-view.sh, all synths): pass=40 fail=0.
- T-V47 (check-schematic-view.sh, all synths): pass=40 fail=0 (Minimoog opens 12/12 blocks, reopen schematic;
  39 others no diagram -> Classic).
- Handover.md updated; next: schematic batch 1 (subtractive synths).
