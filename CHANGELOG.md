# Changelog

All notable changes of Brisbane, against its two origins: Bristol/Brighton 0.60.11 (Nick Copeland) and the VST3 port
of its emulations by Retromelon's TOYZ. Details: `project-brisbane/` (Plan.md, Spec.md, Tests.md, Findings.md, daily
logs).

## Unreleased (next release)

### VST3 plugins and apps
- Classic view size remembered (G39): the standalone apps start maximised (window frame and task bar stay), then
  open at the last size, or maximised again when left maximised. Plugins open at the largest size that fits the
  screen the first time, then at the size saved in the host project. A small panel fills a large window (at most
  3x, centred). `classic = native` in `~/.config/brisbane/standalone.conf` keeps the old start at the panel's size.
- Movable modules (G40, after LMW's rack): in the Simple view drag a module by its title bar to another place in
  its layer; in the Schematic view drag a block (a drop onto another block is refused; Shift + arrows nudge).
  Right-click menu: Move first / left / right / last, Reset layout, Factory layout, Save layout as my default,
  Forget my default. Layouts are kept per instance (app between runs, DAW project per plugin); the own default
  goes in `standalone.conf`.
- Windows apps: the title bar's maximise button also restores the window when no size was saved yet; the restored
  Classic window is centred.
- Linux apps: Classic goes back from maximised to its saved size, also after a start in the Simple view.
- SID (G42): Classic panel without control shadows and metal look, with even colours, and all its texts and the
  memory display in a real font and its knobs, faders, buttons, keys and wheel as shapes, sharp at every size; its
  buttons are On/Off in the Simple view (0/1 for the host too, automation in between now snaps); one box per voice
  in the Simple view, as in the Schematic.
- SID Simple view: Mode and LFO Wave are one dropdown each instead of rows of On/Off buttons (radio groups).
- Preset box in every view (G45), also Classic (the panel's own Load runs, the box follows the panel's buttons), and
  "Save as..." to store the current sound as a named preset (new slot, or overwrite one of your named presets).
- Organ presets named by their drawbars (G44): Hammond B3 "88 8000 000 | 00 8400 000" (upper | lower), Hammond,
  Vox Continental, Vox 300; Solina presets by their registers ("Str16 Horn8 BassHorn"). Your own names still come first.
- Simple view: panel buttons that were faders are On/Off buttons now (Memorymoog, Bit One, Voyager, CS-80, Sonic
  Six, ARP 2600, DX7).
- All synths (G43): the Classic view has no shadows, and knobs, faders, levers, the common buttons (Jupiter's
  coloured ones too), piano keys, mod wheels and three-way toggles are drawn as shapes in Bristol's places and colours,
  sharp at every size. Panel pictures, their labels, patch jacks, drawbars, the Synthi AKS matrix pins and displays
  stay as they were. The SID uses the same drawing now (looks as before).
- Jupiter 8 (G47): its panel texts are drawn in a real font, sharp at every size, and the buttons painted in the
  panel picture no longer show beside the drawn ones.
- Jupiter 8: Save as stores the function key settings, as Bristol's own Save does (it kept those of the memory it
  started from).
- Jupiter 8: the Preset box stays on the memory you load; it jumped to the memory linked to it (011 showed 012).
- Jupiter 8: Save as keeps both layers: the upper one goes into a second preset, "<name> upper", linked to the first;
  edits of the upper layer were lost.
- Drawn buttons show a bright red lamp when on (Bristol's press buttons, 27 synths): the lamp was a dark red that
  looked off, so the Jupiter 8 VCO range and wave buttons seemed dead.

### Build
- Top-level `Makefile`: `make windows`, `make linux`, each also `-vst` (plugins) or `-bin` (apps), `make dist`; `make check` tests the built apps.

## 0.2.0 (2026-12-27): sharp Classic view at any size

### Packages
- `brisbane-u2404.tar.gz` (Linux x86_64) and `brisbane-win64.zip` (Windows x86_64), as in 0.1.0: 40 VST3 plugins +
  40 standalone apps each, same installers. Build ID: `BRISBANE_BUILD` string in every plugin and app.

### VST3 plugins and apps
- Classic view at the window's pixel size (G29): Brighton draws the panel again at the editor's real size, HiDPI
  included, as Bristol does when its X11 window is resized, instead of the editor stretching a small image. Knobs,
  keys and LEDs stay sharp; panel labels come from Bristol's bitmaps (Brighton-scaled). Window sizes from half to 3x
  the panel; a new size is drawn ~120 ms after the resize stops (at once on a click); the same mouse gesture sets the
  same value at every size; a resize changes no parameter.
- Linux: a JUCE 7.0.12 fix (patched at configure time): after a shrink the window could keep its old picture until
  the mouse moved (X events already read by Xlib were not dispatched).
- Hammond Organ: the editor now follows the desktop's HiDPI scale like the others (JUCE's XRandR display code was
  off for this plugin only).
- Korg MS-20: the programmer-display buttons work at every size.

### Bristol (native and shared Brighton library)
- Heap overflows fixed that appear when a panel is drawn at a size other than its template's: `brightonStretch`
  (panel edge one row outside the canvas) and `brightonRenderShadow` (shadow loops of narrow sliders, shadows past the
  window edge). Also affects native Bristol when its window is resized.

### Tests
- New: Brighton at other sizes for all 40 synths (sizes, timing, same value for the same gesture, no value changed by
  a resize; also under AddressSanitizer at 10 sizes 0.5x..4x), the standalone Classic view following window resizes
  (1x and HiDPI). All earlier tests and the Windows and Ubuntu 24.04 container builds pass again. See
  `project-brisbane/Tests.md` (T-V56, T-V57).

### Known limitations
- As 0.1.0, except the item on larger editors: not yet tested by users in a Windows host (G12, G13, G25); Mixer
  Classic only; Bristol's unfinished emulations stay unfinished; no macOS build.
- At 3x a panel takes 25..300 ms to draw again; the stretched picture shows until then.

## 0.1.0 (2026-12-25): first test release

### Packages
- `brisbane-u2404.tar.gz`: Linux x86_64, 40 VST3 plugins + 40 standalone apps; runs on Ubuntu 24.04+, Debian 13+,
  Fedora 44+ (glibc 2.39 or newer). `./install.sh` installs to `~/.vst3`, `~/.local/bin` and the app menu;
  `./install.sh --uninstall` removes it again.
- `brisbane-win64.zip`: Windows x86_64, 40 VST3 plugins + 40 standalone apps; `install.cmd` (as administrator)
  installs to `Common Files\VST3\Brisbane` and `Program Files\Brisbane`; `install.cmd /uninstall`.
- Build ID in every plugin and app: `modernise-188-g875a344` (`strings <file> | grep BRISBANE_BUILD`).

### Bristol (native, `bristol-0.60.11-modern/`)
- Builds on current Linux: gcc 15 / C23 (prototypes, typed K&R parameters, single definitions of globals,
  `-fno-common`), autoconf 2.72 / automake 1.18; also with clang 21 and without JACK.
- Runtime: PipeWire and JACK2; JACK session support optional (`--enable-jack-session`); realtime priority with rtkit
  fallback; ALSA default device; `startBristol` fixes (library path, JACK detection, exit code); the GUI waits for the
  engine.
- Bristol bugs fixed where Brisbane needed it (Findings.md), e.g. Jupiter-8 Hold Upper and linked memory loads, OB-Xa
  Transpose Down on both layers.
- One code style (clang-format) with braces on every control body; the reformat proven to change no object code.
- Program names, environment variables, file formats and memories are those of Bristol.

### VST3 plugins (`vst3-modern/`)
- All 40 plugins of the VST3 port in one CMake build, JUCE 7.0.12 (GPLv3) pinned; one shared Brighton library.
- Linux builds (new), and the Windows build kept working (llvm-mingw cross build).
- Plugin names, VST3 IDs and parameters are those of the VST3 port, so existing host projects keep working.
- Fixes: Brighton teardown heap overflow (editor close/reopen), empty editors (BassMaker, Bme700, Vox Continental 300,
  CS-80), Minimoog mouse-keyboard hanging notes, case-only twin bitmaps on Windows, bitmap extraction retried after a
  failure, bounded phase wrap in 8 synths, host automation of all parameters, per-user cache dir instead of fixed
  names in /tmp, a build ID in every module.
- Standalone app for every synth: plays at once through the sound server and every MIDI input (hot-plug), black on
  white window, contrast presets AA / AAA / Max / custom (`~/.config/brisbane/standalone.conf`).
- Every editor gets a header: Preset box, Compact/Normal, three views and Contrast:
  - Classic: the original Brighton panel.
  - Simple: every parameter as fader, On/Off button or choice box, grouped by layer and module, readable names,
    on-screen keyboard, keyboard control (Tab, arrows).
  - Schematic: a signal-flow diagram per synth with live lines; a click opens the module in the Simple view.
- Presets from Bristol's factory memories on the 39 synths that have them, loaded as Bristol's own Load does.
- Crumar Bit One: its data-entry addresses carry Bristol's names and show values in Bristol's ranges.
- Code style: one clang-format style for the port's C++ and C, braces on every control body.

### Tests
- Steinberg VST3 validator 40/40 (Linux, Windows under Wine; extensive suite on Linux), the port's native audit tests
  44/44, mini-daw render/state/automation tests, GUI tests of all views and windows on Xvfb, install tests of both
  packages. See `project-brisbane/Tests.md`.

### Known limitations
- Not yet tested by users in a Windows host (FL Studio): editor and sound there are open (G12, G13, G25).
- Mixer: no Simple or Schematic view (Classic only), no sound of its own.
- Bristol's unfinished emulations stay unfinished (MS-20, CS-80, Granular, Synthi AKS and Mixer in native Bristol).
- A larger editor only scales Brighton's image up (G29). No macOS build.
