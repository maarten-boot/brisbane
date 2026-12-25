# Changelog

All notable changes of Brisbane, against its two origins: Bristol/Brighton 0.60.11 (Nick Copeland) and the VST3 port
of its emulations by Retromelon's TOYZ. Details: `project-brisbane/` (Plan.md, Spec.md, Tests.md, Findings.md, daily
logs).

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
