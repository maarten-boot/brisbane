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

## 3. Package at a8fec73 (user: "yes, rebuild tarball , skip the zip for now")
- v3c build rc=0, ABI pass=40 fail=0 (max GLIBC_2.39 GLIBCXX_3.4.32 CXXABI_1.3.15), pack rc=0:
  tmp/brisbane-u2404.tar.gz, 40 plugins, 40 apps, git=modernise-155-ga8fec73 (clean).
- Install test in a fake HOME: 40 vst3, 40 apps, 40 launchers; `install.sh --uninstall` leaves only mimeinfo.cache.
- Known: one -Wswitch-enum warning from BjSchematicView.h (drawBlock switch), harmless; fixed in batch 1.
- Zip skipped (user).

## 4. Schematic batch 1 (user: "meanwhile continue with schematic batch 1")
- Work in worktree tmp/wt-b1 (branch schematic-b1) while the package compiled from the main tree.
- 21 diagrams: SequentialProOne, SequentialProphet5, Prophet52, ArpAxxe, ArpOdyssey, Juno, KorgMonoPoly, KorgPoly800,
  KorgPolysix, MoogSonicSix, MoogVoyager, MoogVoyagerBlueIce, MoogMemorymoog, OberheimObx, RealisticMg1Concertmate,
  Bme700, and layered: SequentialProphet10, RolandJupiter8, OberheimObxa, YamahaCS80 (CH-I/CH-II), CrumarBitOne.
  Static check (diagram vs parameter ids and Simple view modules): problems=0 for all.
- View: layer buttons (Simple view layer names, saved bjSchLayer), shared blocks on every layer; solid lines drawn on
  top of dashed; a layer's line may open a shared module (Jupiter-8 LFO 2). Selftest probes 0, 1 and the condition's
  own value (3-way switches). drawBlock switch lists every shape (-Wswitch-enum fixed).
- T-V47 script layer aware; T-V48 layer cases: 25/25 PASS. Spec 0.23.
- Left without a diagram (18): organs (HammondB3, HammondOrgan, VoxContinental, VoxContinental300, RhodesStage73,
  RhodesBassPiano, CrumarRoadrunner, CrumarStratus, CrumarTrilogy, ArpSolinaStringEnsemble), Arp2600, KorgMs20,
  EmsSynthiAks, YamahaDX7, SID, Granular, Mixer, BassMaker.

## 5. Schematic organs batch (user: "meanwhile continue with the organs schematic batch")
- Worktree tmp/wt-b1, commit bb4ba1d on schematic-b1 (main tree builds batch 1 in v3p3 meanwhile).
- 10 diagrams, static check problems=0: HammondB3 (layers Upper/Lower: tonewheels, 9 drawbars; percussion on Upper,
  pedal bass on Lower; vibrato/chorus, reverb, Leslie shared), HammondOrgan (percussion buses 3/4), VoxContinental,
  VoxContinental300 (layers: lower with bass below C2, upper with percussion), RhodesStage73 and RhodesBassPiano (two FM
  stacks, Bass = mod wheel), ArpSolinaStringEnsemble, CrumarRoadrunner, CrumarStratus, CrumarTrilogy (synth, organ and
  string sections).
- BjSchematic.h: a layer's block may also name a shared module (check() accepts it, the click falls back already).
- tmp/pnames/CrumarStratus.names was empty: rebuilt from kDevs.
- Left without a diagram (8): Arp2600, KorgMs20, EmsSynthiAks, YamahaDX7, SID, Granular, Mixer, BassMaker.

## 6. Schematic DX7 and matrix synths (user: "meanwhile continue with the DX7 and matrix synths schematic batch")
- Worktree commits d8dfe65, ac1b3cb on schematic-b1. Static check problems=0; T-V48 28/28 PASS.
- Model: Block.openLayer (a shared block opens a Simple view layer: DX7 OP1..OP6), Edge.onlyWhenOn (drawn only while
  its conditions hold: algorithm lines, pins, patch cords).
- YamahaDX7: 6 operators; per algorithm (24) the modulator/carrier lines generated from renderVoice's buffer flow
  (181 lines); Algorithm 13 has no carrier (Bristol mixes an unused buffer).
- EmsSynthiAks: one line per pin (256, d59 + 16 row + column), 262 lines.
- Arp2600: 35 engine outputs, 55 inputs; normalled line per input (off when any patch output names it), every patch
  cord in a loop (1404 lines). MS-20: normalled paths plus 16 outputs x 24 destinations (392 lines).
- Left without a diagram (4): SID, Granular, Mixer, BassMaker.

## 7. Organs + DX7/matrix applied, tested (v3p3 rebuild)
- Applied to the main tree; build rc=0, no warnings on new lines.
- T-V47 first run 38/40: CrumarStratus/Trilogy "lfo->vcf: d18 changes nothing" — the window > 0 and < 1 was never
  probed (probes 0, 1, own value). EditorHost selftest also probes 0.5. ARP 2600 (1404 lines) PASS, no timeout.
- Screenshots: output names inside narrow triangles ran into input names (ARP 2600 VCOs, mixer, AKS OSC 3, B3
  tonewheels) → drawn outside the slanted edge, above the wire; box/keys titles cut ("LOWER KE", "DRAW...") →
  drawTitle(): squeeze to 55 %, then a smaller font. Spec 0.24.

## 8. SID, Granular, BassMaker schematics (user: "meanwhile continue with SID, Granular, Mixer and BassMaker schematics")
- SID: 3 voices (4 waveform lines each into the voice envelope), sync/ring from the neighbour voice, Filt switch to
  the filter or direct (V1/V2 Mute cuts both, V3 Mute only the direct path), filter LP/BP/HP outputs, LFO and Mod Env
  routes to PW/pitch/filter (14 blocks, 51 lines).
- Granular: 3 envelopes, LFO (depth = mod wheel), noise; the 5 x 9 route switches to grain gain/frequency/delay/duration,
  their scatter, and output gain (10 blocks, 53 lines).
- BassMaker: pages A-D (Active) into the sequencer, the fixed bass voice, MIDI OUT (second output block), CONT by Cont
  Type (CC, Note, Tune, Glide, Mod, Operator) (12 blocks, 21 lines).
- Mixer: no Simple view (2026-12-20), Schematic needs one → user: skip Mixer (Classic only).
- Static check problems=0 for all three. Not yet built/tested (the test run of the batch before uses the binaries).

## 9. Labels and titles fixed (user: "fix ARP 2600 and B3 labels first")
- T-V47 b3 (organs + DX7/matrix build): 40/40 PASS. Screenshots: ARP 2600 "VOLTA / GE PROC" broken inside the word,
  VCO output names on the wires, "s&h" in the CLOCK title; B3 footage names over the edge and lines, "TONEWHEELS" tiny,
  PEDAL GEN names over its title.
- BjSchematicView.h: triangle output names above the wire in the upper half, below it in the lower half (outside the
  edge), font no taller than the gap between wires; titles break only between words (drawTitleFit: largest size
  first, 1 line before 2, squeeze to 70 %, floor 9 pt squeezed to 50 %), a triangle title as wide as the triangle is
  tall enough. B3 TONEWHEELS / PEDAL GEN and ARP CLOCK / S&H 2.8 units wide (in the editors, not in the generators).
- Box titles (SID KEY ASSIGN, BassMaker SEQUENCER over their port names): a box with port names has its title in the
  band above the ports. Spec 0.25.
- v3p3 full rebuild (incl. SID, Granular, BassMaker): T-V47 40/40 (one earlier run: Memorymoog flaky, the switch back to
  Schematic missed after the window moved; rerun 15/15 PASS), T-V39..T-V45 40/40, T-V48 28/28.
- Committed ef25999 (organs, DX7/matrix, placement), then SID/Granular/BassMaker (39 diagrams, Mixer none).

## 10. Window and view (user: "read the handover document and continue")
- Pushed already (origin/modernise = 2eaf3b6). Next item: Plan P4.7 "Window and view". Model: LMW StandaloneApp.cpp
  (workArea via _NET_WORKAREA, native frame on Linux, maximise = fill / back, Options items into the editor's menu).
- Choices asked; user took all recommended: fill the work area in Simple + Schematic (Classic keeps panel size);
  Compact = Simple view sizes (Schematic scales anyway: smaller start size in a DAW); Options button in the header
  (Linux native frame); On/Off push buttons for 0/1 parameters, bools in the same look. Spec S-V21 (0.26), Tests
  T-V49..T-V52 planned.
- Code: `common/BjWindowHooks.h` (new: hooks between window and editor); `BjStandaloneApp.cpp` (workArea via
  _NET_WORKAREA, Linux native frame, JUCE Options hidden, maximise = work area then WM maximise, Classic = leave the
  maximised state then the panel's size, Windows maximise button, wiring again after Reset); `BjEditorHost.h` (Compact /
  Normal button, Options button, natural size, hooks; announce waits for the window to hold still); `BjSimpleView.h`
  (Metrics normal/compact, OnOffButton for bools and 0/1 parameters, names above every control); `BjContrast.h` (On
  button pair in the contrast report).
- Found: JUCE does not track the window manager's maximised state (its flag drops on any setBounds, the frame's own
  button never sets it) → to leave it, a window covering the work area is maximised through JUCE and let go.
- Found: xdotool getwindowgeometry is off by the frame's title under a reparenting WM: screenshots now use xwininfo
  (check-simple-view.sh, check-schematic-view.sh). First EDITOR line came before the maximise settled → announce waits
  until the window's bounds hold still.
- T-V37 moved to the header Contrast menu (JUCE's Options button is gone on Linux). New tool check-window-view.sh +
  strutwin.c (T-V49..T-V52). Minimoog: T-V39..T-V45, T-V47, T-V37, T-V49..T-V52 PASS. Full v3p3 build started.
