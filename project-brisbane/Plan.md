# Bristol modernisation — Plan (open work)

Status: [ ] todo, [~] in progress. Spec refs in brackets. Finished phases 0-4 and goals G1-G41 with their history:
`archive/Plan-2026-12.md` (search by id). An item that is done moves there; results go in Tests.md.

## Now
- [ ] G42 SID readable: done for SID (Tests.md); open: the other 39 built and tested (common/ changed: BjModules,
  BjSchematic, BjSchematicView), only when the user allows; Windows build; user check [S-V25]
- [ ] G43 shared part of the SID look for the other 39 (user 2026-12-28: "Shared part, all 39"; all-40 builds
  allowed). Labels in bitmaps and textured panels stay. Design, to check against the code first:
  - Shared code, not 39 copies: a generic `bjControls()` in `vst3-modern/brighton/` walking every live panel
    (`win->app->resources`, `devlocn[].dev`, image names from `brightonBitmap->name`); device types 0 rotary,
    1 scale, 2 button, 9 hbutton, 10 lever, 11 modwheel, key panels (`BRIGHTON_KEY_PANEL`); others (7 drawbars,
    touch, LED, display, pic) stay bitmaps at first. Drawing in `common/BjControls.h` (from SID's SidLabels.h).
  - No shadows: one switch in `brightonRenderShadow()`; no device bitmaps drawn: a switch in the button / rotary /
    scale / modwheel display routines (modernised tree, Brisbane comments) instead of empty bitmaps per synth.
  - Each editor's paint: one call; SID moves to the shared code.
  - On/Off: buttons that are 0..1 continuous host parameters become stepped 0/1 (per synth, as SID; find them from
    the device tables) or a generic rule in the Simple view; keep ids and ranges (saved states).
  - Knob colour from the bitmap name; scale/lever caps by their bitmap's size; keys: black/white from the name.
  - Tests: new T-V63 (controls drawn = devices of those types, by eye on 3 synths); prove on 3 synths, then
    `make linux` + check-full on all 40; Windows build at the end. [S-V26 to write]
- [ ] Next release, only when the user asks: `make dist`, checks as archive G38, CHANGELOG, tag; then the CI cleanup check

## Waiting or later
- [ ] P4.5 / G12 / G13 / G25: user on real Windows (FL Studio): editor and sound [S-V7, S-V12]
- [ ] G29: HiDPI scale on Windows / macOS (user) [S-V22]
- [ ] G35: watch the RhodesBassPiano Simple-view switch delay (> 30 s once per full suite, not reproduced alone)
- [ ] G40 extras LMW has: multi-select, keyboard moves of Simple modules, undo, explicit row breaks [S-V24]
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
