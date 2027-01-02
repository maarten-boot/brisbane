# Bristol modernisation — Plan (open work)

Status: [ ] todo, [~] in progress. Spec refs in brackets. Finished phases 0-4 and goals G1-G41 with their history:
`archive/Plan-2026-12.md` (search by id). An item that is done moves there; results go in Tests.md.

## Now
- [ ] G42 SID readable [S-V25]: done (Tests.md). Open:
  - SID onto the shared G43 code: done 2026-12-31 (Tests.md); other 39 not rebuilt (change hits only SID's bitmaps).
  - Windows build: done 2027-01-02 (Tests.md); user check.
- [ ] G43 shared flat controls [S-V26]: done for all 40 (Tests.md 2026-12-29: check-full, audit, T-V63), incl. levers,
  `jb*`, `sw1.`/`sw2.` buttons, three-way toggles (AKS five-way pins stay), Simple view On/Off (T-V65), SID radio
  groups (T-V64). Windows build + T-V61/standalone-win: green 2027-01-02 (Tests.md). Open: user check of a few synths.
- [ ] G45 follow-ups (G45 itself done 2026-12-30, archive): Save as dialog: user OK 2026-12-31; Findings "Presets
  found with G45" (both fixed 2026-12-31; J8 masks: user check by hand); host program list; rename/delete of user presets.
- [~] G44 drawbar names (2026-12-30: done, all 40 check-full green, Tests.md; open: player list from the FAQ
  (fetch failed; user to paste); user check by eye) (user 2026-12-29): Hammond B3, Hammond, Vox, Vox 300
  drawbar strings ("88 8000 000"), player names on exact matches with the Hammond Leslie FAQ list, Solina from its
  registers; name function per synth in `BjPresets.h` (shown via `Presets::label`), default "Memory nnn".
- [x] Crosscheck 2026-12-30 (G42, G43, G45, switches, radio): docs match code; Spec 0.45, CHANGELOG G45 label.
- [ ] G48 readable texts, all synths [S-V28] (user 2027-01-02): panel texts in a real font as G47 did for J8, one synth
  at a time, CS-80 first (with G46 there). Step 1: generalise `tools/make-j8flat.py` (per-synth text table: text, box,
  colours) + a shared label drawer in `common/`. Step 2: CS-80 table, picture without text pixels, T-V69 on CS-80.
  Then the next synth only when the user asks. Overlaps the open GUI direction decision (b) (see Open points).
- [ ] Next release, only when the user asks: `make dist`, checks as archive G38, CHANGELOG, tag; then the CI cleanup check

## Waiting or later
- [ ] P4.5 / G12 / G13 / G25: user on real Windows (FL Studio): editor and sound [S-V7, S-V12]
- [ ] G29: HiDPI scale on Windows / macOS (user) [S-V22]
- [ ] G35: watch the RhodesBassPiano Simple-view switch delay (> 30 s once per full suite, not reproduced alone)
- [ ] G40 extras LMW has: multi-select, keyboard moves of Simple modules, undo, explicit row breaks [S-V24]
- [x] G47 Jupiter 8 readable [S-V27] (user 2026-12-31): painted buttons out, texts in a real font (Tests.md
  2026-12-31). Open: user check by eye; same for other synths only when asked.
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
