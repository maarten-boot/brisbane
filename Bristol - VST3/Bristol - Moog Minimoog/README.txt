Bristol - Moog Minimoog — JUCE VST3
==================================

The real Brighton Mini panel (Bristol 0.60.11) running inside a JUCE
VST3 plugin for FL Studio on Windows x64. This is Brighton itself,
not a redrawn lookalike: the panel definitions, device rendering,
bitmaps, keyboard and mod wheels are Brighton's own code, and the
voice follows Bristol's Mini engine (bristolmm.c).

INSTALL
-------
1. Copy the "Bristol - Moog Minimoog.vst3" folder to
   C:\Program Files\Common Files\VST3\
   (Windows will ask for admin permission — that's normal.)
2. In FL Studio: Options > Manage plugins > "Find installed
   plugins" (rescan). "Bristol - Moog Minimoog" appears as a
   synth/instrument.
3. Add it to a channel and play. The Brighton keyboard and knobs
   work with the mouse; MIDI notes from FL Studio play it too.

THE SYNTH
---------
Monophonic, like the real thing: last note wins, glide between
legato notes (Glide knob), Multitrig switch retriggers the
envelopes on legato note changes. Pitch bend is +/-2 semitones.
Mod wheel drives the modulation bus (Osc Mod 1/2, Filter Mod),
blended between osc 3 and sample-and-hold noise by the Mod knob.
Osc 3 LFO switch puts osc 3 at a low rate (mod wheel sets the
rate) instead of tracking the keyboard.

Bristol quirks kept as-is:
- The "Release" knobs are really the sustain levels; the Release
  switch decides whether release time follows the Decay knob.
- "Filter Velocity" is filter keyboard tracking; "Filter KBD"
  is envelope velocity tracking. (Bristol's labels.)
- A-440 switch plays the reference tone.

One limitation: Mix Ext / Ext Mix have no external audio input in
the plugin, so they don't add sound. Everything else works.

MEMORY
------
The panel memory tablet works like Bristol: type a slot number
with the digit buttons, L loads, S saves, the up/down arrows walk
through occupied slots. Bristol's factory presets are already in
there (slots 0-20, 50-86, 96-99 as shipped in Bristol; slot 0 is
the startup sound). Your saved slots are stored inside your FL
Studio project.

WHAT IS REAL BRIGHTON / BRISTOL CODE
------------------------------------
- brighton/panel/brightonMini.c — Mini panel + dispatch, verbatim.
- brighton/libbrighton/*.c, brighton/libbvg/bvg.c — Brighton
  device rendering, verbatim.
- bitmaps/ — 108 real Brighton XPM bitmaps, embedded and extracted
  to a temp folder when the editor opens.
- voice/ — Minimoog voice port aligned to bristolmm.c, defaults
  from Bristol factory memory mini0.mem.

WHAT IS NEW (platform layer only)
---------------------------------
- Source/BrightonBackend.c — replaces libbrightonX11, draws into a
  framebuffer the JUCE editor paints, injects mouse events.
- Source/BrightonShim.c — replaces the brighton.c app layer;
  memory slots persisted in host state; panel messages forwarded
  to the processor.
- Source/PluginProcessor.* / PluginEditor.* — JUCE plugin shell,
  mono voice allocation, parameter mapping from Brighton's own
  dispatch table.

License: GPLv3 (Bristol/Brighton are GPL; full source in this zip).

Bitmap extraction fix (2026-12-12)
----------------------------------
Fixed JUCE BinaryData symbol names in Source/BitmapManifest.h
(0_xpm->_0_xpm x1, 1_xpm->_1_xpm x1, 2_xpm->_2_xpm x1, 3_xpm->_3_xpm x1, 4_xpm->_4_xpm x1, 5_xpm->_5_xpm x1, 6_xpm->_6_xpm x1, 7_xpm->_7_xpm x1, 8_xpm->_8_xpm x1, 9_xpm->_9_xpm x1): JUCE removes '-' from resource names and prefixes
digit-leading names with '_', so the old names were not found by
BinaryData::getNamedResource() and panel bitmaps failed to extract
(grey screen). Verified against generated BinaryData.h /
namedResourceList: extraction 108/108 manifest entries resolve.
Rebuilt Windows x64 VST3 (incremental). Native audit re-run:
RESULT ALL PASS (0 failures). Steinberg validator (Wine): Result: 46 tests passed, 1 tests failed.

Revision E fix (2026-12-13)
--------------------------
Duplicate bitmap basename: blueprints/mini.xpm and
images/mini.xpm both sanitize to the JUCE resource name
mini_xpm; JUCE names the second mini_xpm2. The manifest used
mini_xpm for both, so the blueprint image was extracted over
the logo image (extraction count still read 108/108). Fixed to
mini_xpm2, rebuilt Windows VST3, native audit ALL PASS,
validator 46/47 (unnamed factory program).
