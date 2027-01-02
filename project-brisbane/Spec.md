# Bristol modernisation — Specification

Version 0.50 (2027-01-02: S-V28 readable texts, all synths, G48). Version 0.49 (2027-01-01: S-V19 J8 Save as keeps both layers, two slots). Version 0.48 (2026-12-31: S-V27 readable Jupiter 8). Version 0.47 (2026-12-31: S-V25/S-V26 SID on the shared controls). Version 0.46 (2026-12-30: S-V19 G44 preset names from drawbars/registers). Version 0.45 (2026-12-30: S-V26 SID exception noted, crosscheck). Version 0.44 (2026-12-30: S-V19 Preset box in all views, Save as by name, G45). Version 0.43 (2026-12-29: S-V21 panel switches from per-synth lists). Version 0.42 (2026-12-29: S-V21 radio groups as dropdowns, SID). Version 0.41 (2026-12-29: S-V26 three-way toggles drawn; AKS pins stay). Version 0.40 (2026-12-29: S-V26 levers, Jupiter `jb*` and `sw1.`/`sw2.` buttons drawn too). Version 0.39 (2026-12-29: S-V26 shared flat controls, all synths). Version 0.38 (2026-12-28: S-V25 readable SID Classic panel; S-V19 voice layers). Version 0.37 (2026-12-28: S-V23 JUCE title bar's restore size, centred). Version 0.36 (2026-12-28: S-V24 untitled layers keyed by index; crosscheck: nudge refused onto a block). Version 0.35 (2026-12-27: S-V24 movable modules in the Simple and Schematic views; S-V23 limits as fixed). Version 0.34 (2026-12-27: S-V23 Classic size remembered, first start maximised; S-V21 Classic sentence points to it). Version 0.33 (2026-12-26 crosscheck: S-V22 re-render time as measured). Version 0.32 (2026-12-26: S-V22 Classic view rendered at the window's pixel size, G29). Version 0.31 (2026-12-25 crosscheck before release: S-C6 code style of vst3-modern). Version 0.30 (2026-12-24: S-V19 Bit One values shown in Bristol's entry ranges, G32). Version 0.29 (2026-12-24 crosscheck after P4.7: S-V19 wording on sections and what the Simple view lacks). Version 0.28 (2026-12-24: S-V19 Bit One parameter names, Reserved placeholders, large module families last). Version 0.27 (2026-12-24: S-V21 maximised state asked of the window manager directly; Classic at least header width). Version 0.26 (2026-12-23: S-V21 window and view: work area, native frame, Normal/Compact, On/Off buttons). Version 0.25 (2026-12-23: S-V20 title and output-name placement; SID, Granular, BassMaker: 39 diagrams). Version 0.24 (2026-12-23: S-V20 organs, DX7 and matrix synths; lines drawn only while on; titles never cut). Version 0.23 (2026-12-23: S-V20 batch 1, layered diagrams). Version 0.22 (2026-12-23: S-V20 Schematic view; S-V19 presets on all 39 synths with memories). Version 0.21 (2026-12-21: S-V19 layers and modules with LMW tints, placeholders hidden, on-screen keyboard, presets). Version 0.20 (2026-12-20: S-V19 long names readable). Version 0.19 (2026-12-20: S-V19 Simple view, shared editor). Version 0.18 (2026-12-19: S-V17 a saved device that does not open → the sound server again, G28). Version 0.17 (2026-12-18: S-V13 case-only twins extracted case-unique, G15). Version 0.16 (2026-12-18 crosscheck: S-V12 apps, S-V15 drag wording, S-V16 apps, S-V17 output choice and install dirs). Version 0.15 (2026-12-18: S-V17, S-V18 standalone apps). Version 0.14 (2026-12-18: S-V15 momentary mouse keyboard, S-V16 build ID). Version 0.13 (2026-12-17: S-V10 real teardown on editor close). Version 0.12 (2026-12-17: S-V14 host automation). Version 0.11 (2026-12-17: S-V9 offline render vs real-time playback). Version 0.10 (2026-12-16: S-V8 validator version, platforms, extensive mode). Version 0.9 (2026-12-16: S-V13 Windows/macOS limit noted, order). Version 0.8 (2026-12-16: S-V11 detail, S-V13 editor shows the panel). Version 0.7 (2026-12-16: S-V7 made testable). Version 0.6 (2026-12-15: S-V12 supported Linux systems). Version 0.5 (2026-12-15: S-V6 install dir and staging). Version 0.4 (2026-12-15: S-V5 paths named). Version 0.3 (2026-12-15: C4 VST3 tree, S-N4 scope, S-V note). Version 0.2 (2026-12-15: S-C added). Version 0.1 (2026-12-14). Source of findings: `Findings.md`.

## Context and constraints
- C1 Licence: GPLv3 (Bristol "v3 or later"; VST3 port GPLv3). No commercial use planned.
- C2 JUCE 7.0.12 (GPLv3) for phases 3–4. JUCE 8 (AGPLv3) only as a later, separate step.
- C3 Original trees `bristol-0.60.11/` and `Bristol - VST3/` stay untouched as reference.
- C4 Work trees: `bristol-0.60.11-modern/` (original port), `vst3-modern/` (VST3 port; `synths/<Folder>/` from `Bristol - VST3/<Name>/source/`).
- C5 Reference platform: Ubuntu 26.04, gcc 15, PipeWire 1.6 + JACK2 1.9.22 headers, X11 (Xvfb for tests).
- C6 Git: `main` holds upstream imports only (tags `upstream-*`), `modernise` holds the work; `tools/mkdiff.sh` still diffs against the pristine tree.

## S-N: Name and credits
- S-N1 Project name **Brisbane** (a play on Bristol and Brighton): repository, new components (patch engine, super synth, 9P service), launcher `brisbane`.
- S-N2 Original program names stay for compatibility: `bristol`, `brighton`, `startBristol`, `BRISTOL`/`BRIGHTON` env vars, memory file formats, control protocol.
- S-N3 VST3 display names may become "Brisbane - <synth>"; PLUGIN_CODE and manufacturer code stay unchanged so saved host projects still resolve.
- S-N4 Credits in README and CREDITS: Bristol/Brighton by Nick Copeland (bristol.sf.net), VST3 port by Retromelon's TOYZ, matrix/9P ideas from LMW-Synth. Original copyright headers kept; modified files carry a dated modification notice (GPLv3 §5a), in both work trees (sources and CMakeLists.txt).

## S-B: Build of the original (phase 1)
- S-B1 `./configure && make` succeeds with gcc 15 default flags (C23), no extra CFLAGS.
- S-B2 No use of `-fcommon`, `-std=gnu17` or `-Wno-error=*` to make it compile.
- S-B3 No `-Wimplicit-int`, `-Wimplicit-function-declaration`, `-Wincompatible-pointer-types`, `-Wint-conversion`, `-Wreturn-mismatch` diagnostics.
- S-B4 Every function has a prototype; declarations in headers match definitions.
- S-B5 Global variables are defined exactly once (`extern` in headers).
- S-B6 Build also succeeds with `-std=gnu17` (older compilers keep working).
- S-B7 The total warning count does not grow and is tracked per phase.
- S-B8 `autoreconf -fi` regenerates the build system without errors.
- S-B9 Builds with JACK present and with JACK absent (ALSA-only).

## S-C: Code style and clang check (phase 2b)
- S-C1 The modern tree has a `.clang-format` matching the original majority custom; all .c/.h files are clang-format clean, except hand-laid data tables listed in `.clang-format-ignore`.
- S-C2 The reformat changes no object code: the `-g0` objects are byte-identical before and after.
- S-C3 The tree builds with clang 21 (`CC=clang`) without errors; real warnings are fixed or listed in Findings.md.
- S-C5 Every if/else/for/while/do body has braces, also one-line bodies (user preference); added without changing object code.
- S-C4 Bulk reformat commits are listed in `.git-blame-ignore-revs`; `tools/mkdiff.sh -f` gives a pristine diff without formatting noise.
- S-C6 `vst3-modern/` has its own `.clang-format` (C++: the `common/` style for all port code, user 2026-12-24; C: the Bristol
  config) and `.clang-format-ignore` (generated or hand-laid tables); all tracked .c/.h/.cpp are clang-format clean, every
  control body has braces (S-C5), string literals are not split. The reformat changes only whitespace and brace lines
  (checked on the diff, not on objects: LTO builds), is listed in `.git-blame-ignore-revs`, and is followed by a full build
  and the regression tests.

## S-R: Runtime and realtime (phase 2)
- S-R1 Builds against current alsa-lib (no `alsa/iatomic.h`).
- S-R2 JACK Session API is optional: off by default, `--enable-jack-session` turns it on; build without deprecation warnings when off.
- S-R3 Thread priority uses the portable `sched_priority` field.
- S-R4 When SCHED_FIFO is refused, bristol tries rtkit (if available) and logs one clear message stating the result; it keeps running.
- S-R5 `startBristol` keeps the caller's `LD_LIBRARY_PATH` (prepends its own paths), so `pw-jack startBristol …` uses PipeWire's libjack.
- S-R6 `startBristol` detects JACK support correctly (also for libtool wrapper scripts) and never runs `exit -1`.
- S-R7 ALSA audio default device is `default` (works under PipeWire); `-audiodev` still overrides.
- S-R8 Every emulation starts headless (Xvfb), registers its JACK ports, connects GUI to engine, and exits cleanly on SIGINT. Known exceptions (no ports, also in the original): ms20, cs80, granular, aks, mixer → Phase 7.
- S-R9 `brighton` waits (bounded) for the engine control socket instead of exiting on the first refused connect.

## S-V: Linux VST3 (phases 3–4)
- S-V1 One top-level CMake project builds all 40 plugins on Linux x86_64.
- S-V2 JUCE 7.0.12 fetched once, pinned by tag/hash. Only the source fixes in `vst3-modern/cmake/PatchJuce.cmake` change it (S-V7).
- S-V3 Brighton/libbvg code shared as one static library, not 40 copies.
- S-V4 Plugins export only VST3 entry points (hidden visibility); two Bristol plugins load in one process without symbol clashes.
- S-V5 Log and bitmap extraction paths use the platform temp/cache directory (no `%TEMP%`).
  Linux/BSD: `$XDG_CACHE_HOME/brisbane` (absolute only) or `~/.cache/brisbane`; macOS `~/Library/Caches/brisbane`;
  Windows keeps `%TEMP%`. No fixed names directly in a shared temp directory.
- S-V6 Bundle layout `<name>.vst3/Contents/x86_64-linux/<name>.so`; installable to `~/.vst3`.
  `cmake --install` puts only the bundles there (no JUCE files); `--strip`, `DESTDIR` and another dir
  (`BRISBANE_VST3_INSTALL_DIR`, relative = under the prefix, e.g. `lib/vst3`) work.
- S-V7 Windows cross build (llvm-mingw) keeps working from the same CMake project.
  One toolchain file `vst3-modern/cmake/toolchain-llvm-mingw.cmake` (llvm-mingw 20261202, UCRT, the porter's version).
  Each module `<name>.vst3/Contents/x86_64-win/<name>.vst3`: PE32+ x86-64 DLL, imports only Windows system DLLs and the UCRT
  (static C++ runtime, no llvm-mingw DLLs on the user's PC), exports exactly GetPluginFactory, InitDll, ExitDll; same product
  names and codes as Linux (S-N3). `cmake --install` puts only the bundles in `<prefix>/vst3`; `--strip` works.
  JUCE 7.0.12 source fixes needed by newer compilers are applied at configure time (`cmake/PatchJuce.cmake`), the same on every platform.
- S-V8 Every plugin passes the Steinberg VST3 validator (VST 3 SDK 3.8.1, MIT, default suite): Linux build natively, Windows build
  under Wine. Extensive mode (`-e`) is run per release and its failures are tracked, not blocking.
- S-V9 Every plugin loads, plays and renders non-silent audio in mini-daw (Linux, X11). Automated tests render offline
  (`export-audio`, no audio device); real-time playback through a device is checked by hand (P4.5).
- S-V10 Editor open/close/reopen works without crash; state save/load restores sound.
  Editor close frees the Brighton window when no other editor of that synth is open (no memory growth per open/close);
  a reopened panel looks as on its first open. Editors of one synth in one process share one window.
- S-V17 Every synth is also a standalone program (same code and product name as the plugin). Started with no settings, it plays
  at once: it opens the desktop's sound server output (Linux: the ALSA device "PipeWire", else "PulseAudio Sound Server", else
  "Default ALSA Output"; ALSA `default` can be the raw card without pipewire-alsa) and every MIDI input, and opens MIDI inputs
  plugged in later. No audio input. The device choice in its settings dialog is remembered per synth; when the saved device
  does not open (unplugged, renamed), the app takes the sound server output again, not ALSA `default`. If no
  audio output opens, the window says so. Installed with a menu entry (Linux: app in `~/.local/bin`, `.desktop` in `~/.local/share/applications`, both
  settable; Windows: `<prefix>/bin`, no menu entry, P4.6.5) (user, 2026-12-18, "like LMW").
- S-V18 The standalone window frame, menu and settings dialog are black on white with every colour pair at least WCAG AA 4.5:1;
  the user can raise contrast in the menu and in a config file: AA, AAA (7:1), Max (21:1) and a custom minimum ratio. The Brighton
  panel keeps its original look.
- S-V14 Host automation: a parameter the host sets (VST3 `setParamNormalized` and process parameter changes) is heard, also when
  set while the plugin runs no blocks and then saved and reloaded (G19).
- S-V11 Existing `*_audit_test` console tests pass on Linux (all 42: 40 synths, Juno has 3). They write only below the
  test's output dir (panel dumps, `$TMPDIR`, cache), never into the source tree, `/tmp` or `~/.cache`.
- S-V12 Linux plugins for distribution run on Ubuntu 24.04 and later, Debian 13 and later, Fedora 44 and 45 (user, 2026-12-15).
  Built on the oldest of them (Ubuntu 24.04 container): at most glibc 2.39, `GLIBCXX_3.4.32`, `CXXABI_1.3.15`; needed libraries only
  libc, libm, libgcc_s, libstdc++, libfreetype; the standalone apps (S-V17) also libasound (on every desktop). A build on the 26.04 dev VM needs glibc 2.43 (`atan2f`, `sqrtf`) and is for local use only.
- S-V13 Every instrument's editor shows its Brighton panel, not only opens: every bitmap of `Source/BitmapManifest.h` is stored
  and extracted (the editor starts Brighton only with a complete set). Stored bitmap names are unique ignoring case, so a
  Windows/macOS checkout keeps them all; stored bitmaps under their Bristol path equal Bristol 0.60.11. Extraction paths are
  unique ignoring case too (G15): Bristol's case-only twins (touchnlG/touchnlg, voxM2/voxm2) extract the lowercase one as
  `<name>_lc.xpm` on every OS, and Brighton opens that file for the all-lowercase name, so each twin draws its own image.
- S-V15 The panel keyboard in an editor plays like a momentary keyboard: a note sounds while the mouse button is down, during a drag
  at most one key sounds (Minimoog key panel: the key under the pointer; other panels: the key first pressed), and no note stays on after the button is released (on or off the keyboard).
  Native Bristol keeps its own behaviour (P4.5; user report 2026-12-16: Minimoog notes hang).
- S-V16 Every plugin and standalone app binary carries a build ID: `BRISBANE_BUILD git=<branch>-<count>-g<hash>[-dirty-<diff hash>] built=<UTC>
  env=<host|u2404> target=<system>`, readable with `strings`, printed to stderr at load when `BRISBANE_BUILD_INFO=1`. An unchanged
  tree builds nothing new (user, 2026-12-18: "so we are sure i am using the correct version").
- S-V19 Simple view (P4.7, user 2026-12-20: "standardise on a much simpler look (like LMW) for all synths as a first step"):
  every editor (plugin and app) has a header with the synth's name and a Classic / Simple switch. Classic = the Brighton panel
  (S-V13, S-V15 unchanged). Simple = one shared editor built at run time from the synth's host parameters, no per-synth code
  needed: continuous and integer parameters as vertical faders (no rotary knobs), switches as toggle buttons, choices as choice
  boxes; each with its name, a value box that shows the host value text and accepts typed values, double-click = default,
  hover text with name, range and default. Grouped in titled sections by the parameter names (layers and modules below;
  per-synth layouts: none yet, later); sections wrap into rows and the view scrolls. Sharp at every size (drawn, no bitmaps).
  Colours as S-V18: white background, black text, every pair at least the chosen contrast (AA default, AAA, Max, custom), read
  from the same config file. Keyboard: Tab moves between controls, arrow keys change the value. Not in the Simple view: Brighton's
  own panel keyboard and memory buttons (an on-screen keyboard and a preset box instead, below), cables. The view is saved with the plugin/app state; new instances start with the
  default from the config file (`view = classic|simple`, default classic). Switching tears the Brighton panel down as an editor
  close does (S-V10). Exception: the Mixer (1533 parameters) has only the Classic view and no view buttons (user 2026-12-20).
  Names (user 2026-12-20: "fix the long names"): never squeezed; one line at 12 pt, else two lines split at a space, after
  '-' or '/', or inside camelCase, then 11 and 10 pt; then common short forms (Frequency → Freq, semitones → semi, …); only
  a name that still does not fit is cut with an ellipsis (full name in the hover text). Section key = first word up to a
  space or '-' ("Reverb-Feedback" → section Reverb, name Feedback).
  Layers and modules (2026-12-21, user: "each layer has a separate vco/vcf/vca/lfo/adsr … module coloring as LMW"):
  `common/BjModules.h` sorts the parameters by name only. Layer = a first name part naming a layer, manual, channel or
  operator (Upper/Lower, Layer A, CH-I/CH-II, a_/b_ ids, OP1..6; "V1-" = Voice 1, SID, G42); a "layer" with one control is none. Each layer is a
  full-width box with its title; inside, modules by type VCO, NOISE, MIX, VCF, VCA, ENV, LFO (also Mod/PolyMod/WheelMod),
  FX, OUT, in that order: an envelope stage word (Attack, Decay, Sustain, Release) with a VCF/VCA/ENV word makes "ENV VCF",
  "ENV VCA", "ENV 2"; else the first word naming a unit ("PWM", "Gain", "Level" only when nothing stronger follows); a
  number or letter after a module word is its qualifier ("VCO A", "MIX 1"); a qualified module with one control joins the
  plain one. Sequencer, arpeggiator and patch-matrix names (Page, Step, Arp, Pin, Patch) and the rest group by first
  word, else "General"; such a module above 40 controls splits by the next word ("Page A Step 1"), else into pieces of 20.
  An OTHER module family of 8 or more (same first word and word count: "Page A Step 1".."Page D Step 16", "Pin Ch1"..
  "Pin Joy") comes after the other modules of its layer, so the few global controls lead (2026-12-24).
  The global modules follow the layers. Module title bars in the LMW unit tints (values only, no LMW code): VCO
  #FFB3B3, NOISE #FFCC99, VCF #FFF0A0, VCA #B8EBB8, ENV #B3D1FF, LFO #D9B3FF, MIX/OUT #F0F0F0, FX #FFF8D0; module
  bodies white; between modules a very light grey (#EEEEEE). Every tint and the grey move towards white until black text
  on them reaches the chosen contrast (at Max all white); `--contrast-report` lists them. Names written as ids
  ("a_osc1Tri") are shown with spaces and capitals ("Osc1 Tri").
  Placeholders are left out of the Simple view only (host parameters, state and Classic view keep them): names with a word
  Spare, Dummy, Unused, Reserved, Withdrawn, Picture (DX7 display devices) or Pad/Pad<n> (BassMaker memory padding).
  Effects: every effect control of the Brighton panels is a host parameter (audit 2026-12-21); the FX module makes them
  easy to find.
  Crumar Bit One (2026-12-24): its 2 × 200 data-entry addresses carry names from Bristol's README data-entry list
  ("Lower VCF Cutoff", `synths/CrumarBitOne/Source/BitOneNames.h`), not numbers; addresses the engine leaves out are
  "Unused nnn", internal and one-shot ones (extended entry, memory search, panic, 193..199) "Reserved …"; parameter ids
  (a_pN / b_pN) unchanged, so saved states and automation keep working. Its Schematic blocks open these modules.
  Values (G32, user 2026-12-24 "show Bit One values in Bristol ranges"): hosts and the Simple view show the number the
  panel's entry display shows (int(min + v·(max−min+1)) clamped to the address range, e.g. 0..63, 1..32; unused = 0);
  typed values map to that step; the parameter itself stays 0..1. Addresses with range 0..1 stay faders (Bristol
  treats them as continuous).
  On-screen keyboard (user 2026-12-21: "one or 2 keyboards … collapsable like LMW"): Simple view only, under the modules;
  61 keys C2..C7 per manual of the original, the upper on top, with name and MIDI channel: two for HammondB3 (Upper ch 1,
  Lower ch 2), VoxContinental300 (Upper ch 2, Lower ch 1), SequentialProphet10 (Upper/Lower channels follow its
  Dual/Layer mode), one (ch 1) for the rest; no pedalboards (later). Hide / Show keyboard button; the choice is saved
  with the state (`bjKeys`), default from the config file (`keyboard = shown|hidden`, default shown). Notes reach the
  synth in processBlock (`bj::UiKeys::merge`), host notes light the keys. No computer-keyboard playing (Tab still moves
  between controls). The Mixer has no keyboard (Classic only).
  Presets (user 2026-12-21: "program switchers … as presets dropdown"): in the Simple view the header has a Preset box
  listing the synth's Bristol memories (factory ones and the user's, as in the Classic panel; "Memory nnn": Bristol
  memories have no names). Choosing one sets the host parameters as the panel's Load does: memory device values back
  through the editor's device table (`common/BjPresets.h`), stepped controls through the parameter's own range; it must
  give the same parameters as Brighton's own loadMemory (T-V46). The chosen memory is saved with the state (`bjPreset`).
  Memory value → device follows Bristol's loadMemory panel walk (`brighton/bj_memory.c`), in the Classic panel's Load
  too (the port sent every value to one panel); a skipped value (text device, out of range) sets no device.
  G45 (user 2026-12-29: "dropdown in Classic plus Save as by name"): the Preset box and a "Save as..." button are in
  the header of every view. In Classic a choice runs the panel's own Load (display, lights); the box follows the
  panel's Load buttons (shims call `bjMemoryNoteLoad`, editor polls `bjMemoryLastLoad`). The panel's memory section
  stays. Save as asks a name: "Save new" (next free slot from 1) or "Overwrite <name>" when the box shows a named
  preset; unnamed slots (factory, panel-saved) are never overwritten. Saved memory = the box's memory (else slot 0)
  with every mapped parameter written over it (inverse of the load), plus what the synth's own Save sets
  (`setSaveFixup`; SID: memory 109 = 1); stored with the shim's import, so it is in the host state. Names: state
  child `BjPresetNames` (slot -> name), shown "021 My lead". Not saved: values outside the memory (globals) and the
  linked upper layer of Jupiter 8 / Bit One (the base's link stays). Host program list: later.
  G44 (user 2026-12-29/30): organs name their memories from the drawbars, upper | lower, digits grouped as the bars:
  Hammond B3 "88 8000 000 | 00 8400 000", Hammond "74 3770 007" (0..7), Vox "8008 81" (16' 8' 4' IV, sine ramp),
  Vox 300 "840 01 85 | 8027 48"; Solina from the registers that are on ("Str16 Horn8 BassHorn"). A player's name
  goes first on an exact upper-manual match with the Hammond-Leslie FAQ list (`bj::organPlayer`; list not yet in).
  Order: user name, then this name, then "Memory nnn"; not stored, Save as unchanged (`Presets::setAutoName`).
  All 39 synths with memories (2026-12-22; layered synths load as their Classic panel does, see Findings); Mixer: none.
  - J8 Save as (user 2027-01-01): a J8 memory is one layer, the upper one comes from the linked memory. Save as stores
    both: the lower layer in the new slot, the upper in a second free slot named "<name> upper", linked both ways
    (MEM_LINK/MY_MEM), plus the layer buttons and key mode. Overwrite reuses both slots.
- S-V20 Schematic view (P4.7, user 2026-12-21: "a schematic view like LMW … how the synth/organ internally routes";
  2026-12-23: live view, a click opens the module; pilot Minimoog): a third header button "Schematic" next to Classic and
  Simple, for synths that give a diagram (per synth, from its voice code / bristol<synth>.c; `common/BjSchematic.h`
  data, `common/BjSchematicView.h` drawing, own code: LMW is the model for the look only). Blocks on a grid, signal left
  to right: VCO/VCF/VCA/MIX/LFO as triangles, ENV a box with an ADSR curve, NOISE a noise trace, KEYS a small keyboard,
  OUT a circle; fills = the Simple view's unit tints (contrast setting applies), named ports. Live from the host
  parameters (10 Hz): a line is solid when its switch/level conditions hold and the block it feeds is used, else
  dashed; a block that reaches no output through solid lines is dashed. Hover text: block or line, its switch and the
  current value. Click on a block (or a line) = the Simple view on that module, scrolled to it and outlined for 2 s;
  keys: Tab/arrows move between blocks, Return opens. The on-screen keyboard and the preset box stay. Saved like the other
  views (`bjView = schematic`, config `view = schematic`; a synth without a diagram falls back to Classic). Batches:
  pilot Minimoog (2026-12-23), then the subtractive synths, organs, DX7 / matrix synths. Not editable (Bristol's routing is
  fixed; switches only choose between paths). Layered synths (Prophet-10, Jupiter-8, OB-Xa, CS-80, Bit One): one
  drawing per layer, chosen by buttons above it named as the Simple view's layers (saved as `bjSchLayer`); shared blocks
  (keys, shared LFO, master, out) show on every layer; blocks of different layers may share a place; a line into a
  layer's block may open a shared module of the same name. Where two lines share a path, the solid one is drawn on top.
  Organs with two manuals (Hammond B3, Vox Continental 300) use the same layer buttons (Upper/Lower). A shared block may
  open a Simple view layer (DX7: OP 1..OP 6). Lines whose existence is the setting (DX7 algorithm lines, Synthi AKS pins,
  ARP 2600 / MS-20 patch cords) are drawn only while their conditions hold, never dashed; an ARP 2600 / MS-20 normalled
  line is drawn while no patch cord replaces it. Titles and names are squeezed (to 70 %) or set smaller (to 9 pt),
  never cut, and break only between words; a triangle with several outputs names them outside its slanted edge (above
  the wire in the upper half, below it in the lower half); a box with port names has its title above the ports.
- S-V21 Window and view (P4.7, user 2026-12-22: "start simple view always in full screen, add an expand/collapse button
  in the window manager, like LMW add a Normal/compact view (compact default), items with only 0 or 1 still shown as
  fader → on/off button, fix the resize on xfce"; choices confirmed 2026-12-23, all recommended; LMW S6.4/S6.16 model):
  - Work area: the standalone window fills the work area of its screen (task bars / panels stay visible; Linux reads
    `_NET_WORKAREA`, JUCE has no Linux user area) in the Simple and Schematic views; Classic keeps the panel's own size
    (bitmap panel; since 0.34 see S-V23: remembered size, first start maximised). Switching views follows: to Classic the window leaves the maximised state and fits the panel (S-V23: its saved size, or maximised). Never
    below the editor's minimum. In a DAW the host owns the window: no change there. Linux: the maximised state is asked
    of the window manager directly (EWMH `_NET_WM_STATE` message; JUCE's own flag misses the frame's button), and asked
    again (every 700 ms, at most 8 times) while a fill view's window does not cover the work area (a window manager
    ignores the request before the window is mapped). Classic is at least as wide as the header's buttons (panel
    centred on white, e.g. 798 px with Preset, Schematic and Options).
  - Frame: Linux standalone uses the window manager's own frame (`setUsingNativeTitleBar`): its maximise button fills
    the work area or goes back, resizing stops on release (XFCE grey lines / freeze / resize after release came from
    JUCE's own title bar). JUCE's Options button lives in that title bar, so on Linux its items (Audio/MIDI Settings,
    Save / Load state, Reset to default state) move to an "Options" button in the editor header; Contrast stays its own
    header button and also sets the app's dialogs and menus. Windows keeps JUCE's title bar with its Options menu and
    gets a maximise button (fill the work area / back). Reset to default state makes a new editor: the window is wired
    to it again and follows its view.
  - Normal / Compact: a header button switches the Simple view between Normal (the S-V19 sizes) and Compact (narrower
    columns, shorter faders, smaller value boxes; names keep 12..10 pt, S-V19 fitting). Compact is the default. Saved
    in the processor state (`bjSize = compact|normal`), default from `standalone.conf` `size = compact|normal`. The
    Schematic view scales its drawing to the window, so Compact only gives it a smaller start size in a DAW. Hidden in
    Classic.
  - On/Off buttons: in the Simple view every parameter with only the values 0 and 1 (bool, or int/stepped 0..1) is a
    button reading "On" (filled in the text colour, background-colour text) or "Off" (background, text-colour outline),
    its name above it like a fader's. Bool switches use the same look (all switches alike). Contrast as S-V19.
  - Panel switches (user 2026-12-29: per-synth lists): a continuous 0..1 parameter on a two-state panel button is an
    On/Off button too. Each synth lists them (`bj::SwitchParams`, `common/BjRadio.h`): its preset map entries whose
    Brighton device is a button or hbutton, from 0 to 1, not three-/five-way, withdrawn or a key (`bjAppIsSwitch`);
    Bit One from its data-entry table (two-state addresses, both layers). Report: `switches=made/listed`.
  - Radio groups (user 2026-12-29): 0/1 parameters of which the panel keeps one on (Bristol's memory buttons) are
    one dropdown, in place of the first member; choosing an item sets it to 1 and the others to 0; ids, ranges and
    states unchanged. A synth lists its groups (`common/BjRadio.h`); SID: Mode (Mono/Poly1/Poly2/Arp1/Arp2) and
    LFO Wave (Noise/Tri/Ramp/Square). Narrow dropdowns: smaller arrow and font so the item fits.
- S-V22 Classic view at the window's pixel size (G29, user 2026-12-19: an enlarged editor is blurry on a large screen):
  Brighton renders the panel at the editor's physical pixel size (window size x display scale, HiDPI included) as
  Bristol does on an X11 resize, instead of the editor upscaling the native-size image. Sizes from native/2 to 3x the
  native panel (the header keeps its height); the framebuffer is capped at 4x native. A new size is rendered once it
  has been stable for ~120 ms (the old picture is stretched until then, a click applies it at once); a re-render at 3x
  takes 25..300 ms depending on the panel (2026-12-26: median 118 ms, Mixer 262 ms). Mouse positions map to the rendered size: the same gesture gives the same value at every size. A
  resize never changes a parameter. Bitmaps Bristol ships at native size (panel labels, shading) are drawn by
  Brighton's own scaling; knobs, keys and LEDs come from larger images and stay sharp. Brighton's antialiasing stays
  off (no visible gain, slower). All 40 editors (2026-12-26; step 0 was MoogVoyager). Brighton must not write outside
  its bitmaps at any size in this range (ASan, T-V56); panel code that compares mouse positions with fixed pixels
  converts them to native pixels first.
- S-V23 Classic view size remembered (G39, user 2026-12-27: "remember the size of the classic view after resize, start
  full screen"; choices: apps and plugins, first start full then the last size, full = maximised in the work area):
  - The Classic view's size after a resize (by the user, the host or the window manager) is saved in the processor
    state (`bjClassicSize` = editor width and height incl. header; `bjClassicMax` = 1 when the standalone window
    covered the work area). Standalone: the app keeps the state between runs; plugin: the host project keeps it per
    instance. The editor's own sizing and the app's maximise steps are not saved as a size.
  - Standalone: Classic opens maximised (S-V21 work area, window frame and task bars stay) when no size is saved yet or
    when it was maximised last time; otherwise at the saved size. Going back from maximised gives the saved size (no
    saved size: the window manager's restore size; with JUCE's title bar, Windows, the work area less 5 % on each
    side). The restored window is centred in the work area. The app corrects the size
    itself when the window manager restores another one (not when tiled to the full width or height). Switching to Classic follows the same rule.
  - Plugin (host owns the window, no maximise): first open at the largest size that fits 90 % x 85 % of the primary
    display's work area (aspect kept, header added, native/2..3x); then the saved size.
  - Limits: at least native/2 and the header's width (of the Classic view's own buttons); no maximum beyond the Simple
    view's (4000 x 3000), so a maximised window or a large saved size is filled: the panel inside stays at most 3x
    (S-V22) and is centred on white. The standalone opens a saved size at most the work area less its frame and 80 px
    (a size from a larger screen would otherwise open looking maximised).
  - Config `classic = native` (standalone.conf, also read by plugins) opens Classic at the panel's own size when no
    size is saved (S-V21 behaviour; T-V49, T-V57 use it).
- S-V24 Movable modules (G40, user 2026-12-27: "can we make the modules on the simple and schematic movable (like the
  LMW synth has)"; choices: Simple as LMW's rack, Schematic single block, per instance + own default, Reset in a
  right-click menu). Own code after LMW's model (LMW S6.5, S6.7 item 12c, S6.44, S6.46):
  - Simple view: a module moves by dragging its title bar (4 px before a drag starts) inside its own layer; a bar
    marks the place it goes (before or after the module under the mouse, or last below the layer's last row); Esc
    cancels; the view scrolls near its edges. Modules keep flowing into rows by the window width: only the order is
    saved (`bjSimpleOrder` = "layer|title,title;..."; an untitled layer is named "#<index>"; layers in the default
    order are left out). A saved order is applied to the modules there are: unknown titles are skipped, modules not in it keep their default place among
    the others.
  - Schematic view: a block moves by dragging it (3 px before a drag starts; a shorter press is a click and opens
    its module as before) in steps of 0.1 grid unit, not left of or above 0; an outline shows where, solid when it
    fits, dashed when it would cover a block drawn with it (same layer or shared; touching is fine), and a drop there
    is refused; the drawing does not rescale during the drag; lines follow on the drop; Esc cancels. Shift + arrow
    keys nudge the focused block by 0.5 unit, not onto another block (Tab / arrows still move the focus). Saved: `bjSchPos` =
    "id:x,y;..." (moved blocks only); a saved position that would cover a block (one added later) is not applied.
  - Right-click menu: on a Simple module title Move first / left / right / last (also the keyboard-free way); in
    both views Reset layout (to the own default when there is one, else the factory layout), Factory layout (only
    with an own default), Save layout as my default, Forget my default.
  - Kept per instance in the processor state (standalone between runs, DAW project per plugin instance); own default
    for new instances in standalone.conf "simple layout <synth> = ..." / "schematic layout <synth> = ..." (one line;
    text fields escape separators as %XX). After Factory layout with an own default the state holds "factory".
  - Test hook: with BRISBANE_SIMPLE_REPORT=1 stderr "BRISBANE_LAYOUT simple order=<text> at= <layer>.<module>=x,y
    ..." (title-bar screen points, on each layout) and "BRISBANE_LAYOUT schematic pos=<text>" (on each change).
- S-V25 SID, readable (G42, user 2026-12-28):
  - Classic panel: no shadows on the controls of the synth and mods panels (the keyboard keeps its own); the grey body
    and each coloured panel have one even colour, the areas behind MODULATION and VOLUME / MIDI even grey; no relief on the
    edges or around the wheel and keys; plain panel corners. White text on every panel colour and black on the body at least 4.5:1.
  - All texts, arrows and wave shapes, and the memory display's text, are drawn by the editor in a real font
    (`Source/SidLabels.h`), sharp at every size; a text too wide for its place gets narrower letters (down to 70 %).
    "ARPEG1/2" reads "ARP 1/2".
  - Knobs, faders, buttons, piano keys and the mod wheel are drawn as shapes at every size, in Bristol's places, colours and
    turning range (user 2026-12-28); since 2026-12-31 the shared G43 drawing (S-V26): Brighton keeps their values and
    the mouse, libbrighton leaves out Bristol's own knob, fader and button bitmaps, which give the colours; SID's lit
    `sidb*` lamps are red (green for `sidbongreen`). The piano keys and the mod wheel too; under the keys the body grey.
  - Our bitmaps (`tools/make-sidflat.py`) get Bristol's names in `BitmapManifest.h`;
    Bristol's panel tables and stored bitmaps stay as they are.
  - The panel's 61 buttons are 0/1 parameters (were continuous 0..1; ids and range unchanged): On/Off buttons (S-V21).
  - Simple view: one box per voice (Voice 1..3), as the Schematic; clicks on its voice blocks and lines open that box.
- S-V26 Shared flat controls, all synths (G43, user 2026-12-28 "shared part, all 39"):
  - Classic view of every synth: no shadows; knobs, faders (not drawbars), levers (benders, a stick to the cap), the
    known button families (press, touch, klunk, rocker, sidb, plain green/blue, Jupiter `jb*`, `sw1.`/`sw2.`) and the
    piano keys (`newkeys/White*`, `Black*`), mod wheels and three-way toggles (slot and bat, 3 positions) are drawn by
    the editor as shapes, sharp at every size, in Brighton's places; Brighton keeps values and the mouse (user
    2026-12-29: levers, Jupiter buttons and three-way toggles too).
  - Other devices keep Bristol's bitmaps: patch jacks, digits, pictures, displays, drawbars, touch, LEDs,
    five-way switches (Synthi AKS pins, user 2026-12-29), other button families (e.g. Sonic Six rockers), reversed
    keys (`keys/`). Panel bitmaps, their labels and textures stay.
  - Colours from Bristol's own bitmaps (average of the knob cap, fader cap, lit button; `jb*`: body from the button,
    lamp red when on); dark knobs and caps get a grey edge so they show on dark panels.
  - One shared walk (`vst3-modern/brighton/bj_controls.c`), one drawing (`common/BjControls.h`), one call per
    editor's paint; libbrighton skips the bitmaps (switch `bjFlat`), native Bristol builds unchanged. SID too
    (2026-12-31; its faders' caps are `buttons/polywhiteV`); `SidLabels.h` keeps only its texts (S-V25).
  - On/Off of buttons that are 0..1 host parameters: one rule in the Simple view; ids, ranges and saved states
    unchanged (user 2026-12-28).
- S-V27 Jupiter 8, readable (G47, user 2026-12-31):
  - Classic panel: the buttons painted in Bristol's panel picture (under its `jb*` bitmaps) are gone; only the drawn
    buttons (S-V26) show.
  - The panel's texts (labels, header bars, orange tags, the patch display's, the Mods panel's) are drawn by the editor
    in a real font, sharp at every size, in Bristol's places (`Source/J8Labels.h`, written by `tools/make-j8flat.py`);
    their pixels are out of our pictures, which get Bristol's names in `BitmapManifest.h`. Tags: orange box, black
    text (7:1); other texts white, black where that has more contrast (patch display). A text too wide for its place
    gets narrower letters (down to 60 %).
  - Lines, arrows, wave shapes, flat/sharp signs, the Bristol logo and "JUPITER 8b" stay pictures.
- S-V28 Readable texts, all synths (G48, user 2027-01-02):
  - Per synth, as S-V27: the Classic panel's texts are drawn by the editor in a real font, sharp at every size, in
    Bristol's places, from a per-synth text table written by a shared tool; their pixels are out of our pictures.
  - Texts meet WCAG AA (4.5:1) against their background; a text too wide for its place gets narrower letters (down to 60 %).
  - Lines, arrows, wave shapes and logos stay pictures. Order: CS-80 first, then one synth at a time when the user asks.
- Note: S-B1/S-B2 (no gnu17) apply to the VST3 C code once P3.2 builds it from the modernised tree; until then the pristine brighton copies need gnu17.

## S-L: Later (phase 5, separate decisions)
- S-L1 JUCE 8 migration. S-L2 macOS build. S-L3 Optional libbristol engine wrap. S-L4 GitHub publication with COPYING in each source folder, no binaries in history.

## S-X: Module reference and super synth (phase 6)
- S-X1 Every palette operator is documented from its own spec (generated, not hand-written).
- S-X2 Each emulation's routing is documented as a patch (normalled patch).
- S-X3 A text patch format describes operators, cables (output → input, level) and parameters by dotted path.
- S-X4 One engine runs any patch; a patch-file emulation renders within tolerance of the hard-coded original.
- S-X5 Patches can be loaded at start and changed at runtime without audio dropouts (no locks/allocation in the audio thread).
- S-X6 Parameters and cables are reachable over 9P2000 as files; changes applied off the audio thread.
- S-X7 New GUI follows the global colour rule: white background, black text, WCAG AA minimum, presets AA/AAA/Max + custom, config file.
- Licence note: LMW-Synth is AGPL-3.0-or-later only because it uses JUCE 9 (AGPL option); VST3 SDK is MIT (2025).
  The user owns LMW-Synth's own code and may reuse it here under GPLv3. Keep the patch engine, 9P server and matrix
  model in plain C/C++ (no JUCE dependency) so Bristol stays GPLv3; only JUCE >= 8 code would bring AGPL.

## Out of scope
- Restyling Brighton panels (photo-realistic bitmaps are kept; exception on user request: SID, S-V25). The global white-background/contrast rule applies to new UI we add, not to the emulated panels.
