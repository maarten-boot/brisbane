# Bristol Juno — JUCE VST3 (fix round 2)

The real Brighton Juno panel (Bristol 0.60.11) running inside a JUCE
VST3 plugin for FL Studio on Windows x64. This is Brighton itself, not
a redrawn lookalike: the panel definitions, device rendering, bitmaps,
keyboard and mod wheels are Brighton's own code.

## Install

1. Copy the `Bristol Juno.vst3` folder to
   `C:\Program Files\Common Files\VST3\`
   (Windows will ask for admin permission — that's normal.)
2. In FL Studio: Options > Manage plugins > "Find installed plugins"
   (rescan). "Bristol Juno" appears as a synth/instrument.
3. Add it to a channel and play. The Brighton keyboard and sliders
   work with the mouse; MIDI notes from FL Studio play it too.

## What is real Brighton / Bristol code (compiled verbatim)

- `brighton/panel/brightonJuno.c` — the Juno panel definition and
  dispatch table, unchanged.
- `brighton/libbrighton/*.c` (32 files) — Brighton's device rendering
  (sliders, buttons, keyboard, displays, shadows), unchanged.
- `brighton/libbvg/bvg.c` — Brighton vector graphics, unchanged.
- `brighton/panel/brightonKeyboards.h`, `brightonVImages.h`,
  `brightonKeys.h`, `brightonMini.h` — keyboard/mod tables, unchanged.
- `brighton/include/brighton/*.h`, `brighton/include/bristol/*.h` —
  headers, unchanged.
- `bitmaps/` — 101 real Brighton XPM bitmaps (decompressed from the
  Bristol tree's `.xpm.gz`), embedded in the plugin and extracted to a
  temp folder at editor creation; Brighton finds them via `$BRIGHTON`
  exactly as in the standalone GUI.
- `voice/` — the JunoVoice core (Bristol Juno voice port). Fix round 2
  extended it with DCO-LFO pitch mod, LFO manual/auto gating, filter
  env polarity, amp env/gate and wheel-to-VCF; the per-voice mono
  chorus was removed (see below).

## What is new (platform layer only)

- `Source/BrightonBackend.c` — replaces `libbrightonX11`: implements
  the same `B*` backend functions libbrighton calls, drawing into an
  ARGB framebuffer the JUCE editor paints, and injecting mouse events
  as the same Brighton events the X11 backend produced.
- `Source/BrightonShim.c` — replaces the `brighton.c` app layer:
  one `guiSynth`, `findSynth`/`displayText` with the same semantics,
  memory load/save backed by in-process slots (1000 locations x 39
  devices, Bristol memory layout) persisted in host state — the
  panel Memory buttons work, empty slots show FRE like Bristol — and
  `bristolMidiSendMsg()` forwarded to the JUCE processor instead of a
  socket to the Bristol engine. ASCII-keyboard playing and MIDI-CC
  learn registration (`brightonControllers.c`) are no-ops — host MIDI
  covers both.
- `Source/PluginProcessor.*` — JUCE AudioProcessor: 6 voices
  (Juno-106 polyphony), MIDI in, stereo out, APVTS parameters.
  Brighton device changes map through brightonJuno.c's own dispatch
  table (controller/operator/value) to the parameters. All panel
  devices are wired: power, DCO Mod (pitch-bend range, value x 24
  semitones as in Bristol), VCF Mod (wheel to filter), glide
  (value^2 x 5 s), LFO manual/auto, DCO-LFO mod, env +/-, amp
  env/gate, transpose, hold, chorus I/II/III bit combinations
  (Bristol modes 0-7), and the arpeggiator (on/off, down/up-down/up,
  1-3 octave range, Bristol rate law 2000 + (1-value) x samplerate).
- `Source/BristolChorus.h` — one global stereo Dimension chorus after
  the voice mix, dimensionD.c operate math (internal sine scan,
  cross-ramped L/R wet gains, history feedback) with the exact
  bristoljuno.c mode presets for button bits 0-7.
- `Source/BristolArpeggiator.h` — arpeggiator sequence/rate laws.
- `Source/PluginEditor.*` — paints the Brighton framebuffer, injects
  mouse, syncs host parameters back into Brighton devices through
  Brighton's own `brightonParamChange()`. No JUCE widgets.
- `shim/` — minimal platform headers (config.h, POSIX compat macros)
  so the verbatim Brighton C compiles under MinGW.

## Fix round 2 (2026-12-11 field bugs)

- Note bug fixed: note-off used to erase the voice's note, so the
  release tail rendered at the fallback pitch A4 and idle voices were
  rendered every block. Voices now keep their pitch through release
  and idle voices are not rendered. Native test measures C4/E4/G4
  pitch in attack, sustain and release.
- Bluish UI fixed: the editor swapped red/blue channels painting the
  Brighton framebuffer into the JUCE image; it now copies ARGB
  straight through (red headers are red).
- Dead knobs wired (see above), arpeggiator implemented, chorus is
  the real global stereo Bristol Dimension effect, memory buttons
  save/recall through host state.
- No JUCE splash/logo: built with `JUCE_DISPLAY_SPLASH_SCREEN=0`
  under the GPLv3 licence option (Bristol/Brighton are GPL and the
  full source ships in this zip).

## Known limitations

- One Brighton window per process (Brighton uses globals): opening the
  editor on a second plugin instance reuses the same panel, and panel
  changes go to the most recently opened instance. Brighton teardown
  corrupts the heap (verified with ASan), so the window is kept alive
  and reused instead of destroyed on editor close.
- Arpeggiator rate is free-running (Bristol rate law), not host-tempo
  synced, as in Bristol.
- Pulse Width, DCO Gain and DCO Transpose are host-only parameters
  (no panel knob in Brighton).
- Mod wheel (panel or MIDI CC1) drives LFO rate, as in Bristol.

## Build

JUCE 7.0.12, CMake, llvm-mingw (clang) cross-compile from Linux.
Two JUCE-side compat fixes were needed with clang 23 (JUCE is a
downloaded dependency, not Brighton): force-include `<type_traits>`
(JUCE 7 relied on it arriving transitively) and delete one unused
legacy `AudioPluginInstance` constructor in the local JUCE tree that
clang 23 rejects. The VST3 manifest step is disabled
(`VST3_AUTO_MANIFEST FALSE`, moduleinfotool doesn't cross-compile);
FL Studio does not need it. Runtime is statically linked — the .vst3
depends only on Windows system DLLs.

    cmake -B build-win -DCMAKE_TOOLCHAIN_FILE=toolchain-mingw64.cmake
    cmake --build build-win -j2

Licence: GPLv3 (Bristol/Brighton GPL; JUCE used under its GPLv3 option, splash screen disabled accordingly).
