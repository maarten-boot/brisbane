# Bristol modernisation — Plan (open work)

Status: [ ] todo, [~] in progress. Spec refs in brackets. Finished phases 0-4 and goals G1-G41 with their history:
`archive/Plan-2026-12.md` (search by id). An item that is done moves there; results go in Tests.md.

## Now
- [ ] G42 SID readable: done (Tests.md; the other 39 rebuilt and green with G43); open: Windows build; user check [S-V25]
- [ ] G43 shared flat controls [S-V26]: done for all 40 (Tests.md 2026-12-29: check-full, audit, T-V63). Open:
  - On/Off rule in the Simple view: done, per-synth lists, all 39 (T-V65). SID radio groups: done (T-V64).
- [x] G45 Preset dropdown in Classic + "Save as" by name (2026-12-30 done, Tests.md; Findings: Odyssey load, J8
  masks; open: host program list, rename/delete, user check of the dialog). Box also in Classic (load via the
  panel when open), follows panel loads; "Save as..." with a name: to the chosen user preset (asks before overwrite)
  or the next free slot, factory slots never; values = loaded slot overlaid with the current params (inverse of
  `Presets::load` through `brisbanePresetMap`), stored with `bjMemoryImport` (Jupiter 8, Bit One: own code); names
  in the state (`BjPresetNames`), shown "123 My lead". Tests: T-V46 round trip + name; T-V66 Classic box. Proof
  Minimoog, Jupiter 8, MS-20, then 39, check-full once. Docs S-V19.
- [ ] G44 drawbar names for the organ presets (after On/Off; user 2026-12-29): Hammond B3, Hammond, Vox, Vox 300
  drawbar strings ("88 8000 000"), player names on exact matches with the Hammond Leslie FAQ list, Solina from its
  registers; name function per synth in `BjPresets.h`, default "Memory nnn".
  - SID onto the shared code (drop its own `bjControls()`/`drawControls()`, keep `SidLabels.h` texts); SID 12/12 again.
  - Levers, `jb*`, `sw1.`/`sw2.` buttons and three-way toggles drawn too (user 2026-12-29); AKS five-way pins stay.
  - Windows build (`make windows`) + T-V61/standalone-win on it; user check of a few synths.
- [ ] Next release, only when the user asks: `make dist`, checks as archive G38, CHANGELOG, tag; then the CI cleanup check

## Waiting or later
- [ ] P4.5 / G12 / G13 / G25: user on real Windows (FL Studio): editor and sound [S-V7, S-V12]
- [ ] G29: HiDPI scale on Windows / macOS (user) [S-V22]
- [ ] G35: watch the RhodesBassPiano Simple-view switch delay (> 30 s once per full suite, not reproduced alone)
- [ ] G40 extras LMW has: multi-select, keyboard moves of Simple modules, undo, explicit row breaks [S-V24]
- [ ] G46 later (user 2026-12-30, OK for now): G43 drawn fader slot runs through panel labels (CS-80: box ~25 px
  below its track, "CU|OFF", "F/ST"; Arp 2600 too). Idea: more abstract faders, 50 % smaller where they cover text;
  small circle cap instead of a rectangle (seen on other synths, saves space). `common/BjControls.h` BJ_CTL_FADER.
- [ ] P4.6 later: per-synth layouts (section order and titles) [S-V19]
- [ ] T-R3b, T-R4: realtime checks on a local desktop / bare metal (user) [S-R4]

## Phase 5 — Later (separate decisions)
- [ ] JUCE 8 [S-L1]; macOS [S-L2]; libbristol wrap [S-L3]; GitHub publication [S-L4]

## Phase 6 — Module reference and "super synth" (after phase 2)
Inspiration: LMW-Synth (github.com/maarten-boot/software-synth-LMW): normalled patch + cables, pin matrix, dotted parameter paths = 9P files, lock-free cable queue, MCP over 9P.
- [ ] P6.1 Dump tool: instantiate every palette operator, print bristolOPSpec (name, description, params, IO) → generated `docs/modules.md` [S-X1]
- [ ] P6.2 Wiring reference per emulation: extract the hard-coded routing of each `bristol<synth>.c` into a patch description (normalled patch) [S-X2]
- [ ] P6.3 Patch format: operators + cables + levels; dotted parameter paths (`dco1.wave`) [S-X3]
- [ ] P6.4 Generic patch engine: runs any patch file; validate by rendering original vs patch-file version of an emulation [S-X4]
- [ ] P6.5 Runtime re-patching: cable/operator changes via lock-free queue, audio thread without locks/alloc [S-X5]
- [ ] P6.6 Remote control: 9P server exposing patch + parameters as files (alongside Bristol's own TCP control protocol); optional MCP bridge [S-X6]
- [ ] P6.7 Generic matrix / schematic GUI (new UI: white background, WCAG contrast presets) [S-X7]
- [ ] P6.8 `brisbane` launcher for the new components (parked here 2026-12-15) [S-N1]

## Phase 7 — Unfinished emulations (todo list, decide later what to finish)
Marked unfinished in Bristol's own help text; smoke test 2026-12-14: engine+GUI start, but the five marked * register no JACK audio ports (same in the original build, not a regression).
The VST3 port claims to have completed MS-20, BassMaker, Mixer, Granular, Synthi AKS and CS-80 in its C++ voices: useful reference.
- [ ] P7.1 `-ms20` Korg MS-20 * ("unfinished: -libtest only")
- [ ] P7.2 `-cs80` Yamaha CS-80 *
- [ ] P7.3 `-granular` granular synthesiser *
- [ ] P7.4 `-aks` EMS Synthi-A / AKS *
- [ ] P7.5 `-mixer` 16-track mixer * ("unfinished: -libtest only")
- [ ] P7.6 `-melbourne` C64 SID polyphonic (runs, ports OK, marked unfinished)
- [ ] P7.7 `-bm` BassMaker sequencer (runs; VST3 port lists it as completed by them)
- [ ] P7.8 `-osc` OSC control interface (marked unfinished)
- [ ] P7.9 Suspect bugs listed in Findings.md ("Suspect code found in Phase 2b"): fix each with a test (user decision 2026-12-15)

## Open points
- VST3 packaging (user question 2026-12-14): one binary per synth vs one binary self-configuring by its file name vs one module exposing all synths.
  Decision for Phase 3: shared static core + thin per-synth targets (40 bundles, keeps existing CIDs/PLUGIN_CODEs).
  Name-based self-configuration: possible on Linux (symlink/hardlink, dladdr), awkward on macOS (each bundle needs its own Info.plist + signature) and Windows (no practical symlinks; copies).
  Multi-class factory (one .vst3, 40 entries) is the VST3-native way, but JUCE 7 wraps one plugin per module. Revisit together with Phase 6 (the super synth is itself a single plugin).
- VST3 sound: keep C++ re-implementations for now (assumed yes).
- Realtime tests: VM now; bare metal later.
- GUI direction (user idea 2026-12-20, not decided): (a) Brighton bitmap panels → vector panels; (b) drop the look-alike
  panels and give all synths one simpler, standard look (like LMW) as a first step. Related: G29 (editor upscales a fixed
  framebuffer, max 2x), P6.7 (generic matrix GUI, WCAG presets). User: zoom/resize "looks much better" on the a00650b build.
