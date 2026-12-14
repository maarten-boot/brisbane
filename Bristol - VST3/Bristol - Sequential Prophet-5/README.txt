Bristol - Sequential Prophet-5 — JUCE VST3
==========================================

The real Brighton Prophet-5 panel (Bristol 0.60.11) running inside
a JUCE VST3 plugin for FL Studio on Windows x64. This is Brighton
itself, not a redrawn lookalike: the panel definitions, device
rendering, bitmaps and keyboard are Brighton's own code, and the
voice follows Bristol's Prophet engine (bristolprophet.c).

INSTALL
-------
1. Copy the "Bristol - Sequential Prophet-5.vst3" folder to
   C:\Program Files\Common Files\VST3\
   (Windows will ask for admin permission — that's normal.)
2. In FL Studio: Options > Manage plugins > "Find installed
   plugins" (rescan). "Bristol - Sequential Prophet-5" appears as
   a synth/instrument.
3. Add it to a channel and play. The Brighton keyboard, knobs and
   pitch/mod wheels work with the mouse; MIDI notes from FL Studio
   play it too.

THE SYNTH
---------
5-voice polyphonic, like the real Prophet-5. The Unison switch
sends every note to all 5 voices at once (Bristol behaviour, no
added detune). Glide is polyphonic portamento. Pitch bend is
+/-2 semitones; the mod wheel drives the Wheel-Mod section
(Freq A/B, PW A/B, Filter switches, Mix knob blends LFO vs noise).

Poly-Mod section: the filter envelope and Osc B audio modulate
Osc A frequency, Osc A pulse width and the filter, with the two
amount knobs and three destination switches, using Bristol's own
scaling. Note, as in Bristol, the VCF Envelope amount knob only
scales the Poly-Mod filter path — with the Poly-Mod Filter
switch off, the filter envelope does not move the cutoff.

Osc B: switch Keyboard off and Osc B drops to a fixed low pitch
(it becomes a modulation source, as on the original); switch LFO
on and its pitch is divided by 4. A-440 button gives the tuning
reference sine. Tune button resets master and Osc B tuning.
Release button is all-notes-off.

MEMORY
------
The green buttons work like Bristol: buttons 1-8 select that
location in the current bank (display shows PRG, or FRE for an
empty slot), L loads the selected slot, S saves to it, and the
orange Bank button starts bank select (then press digits, e.g.
Bank-8-8-8 then L loads slot 888). Empty slots show FRE and
load nothing. All 66 Bristol factory
presets are already in there (slots 11-18, 21-28, 31-38, 41-48,
51-55, 61-68, 71, 88, 111-116, 221-223, 661, 771, 881-888 as
shipped in Bristol); slot 11 is the startup sound. Your saved
slots are stored inside your FL Studio project. The two MIDI
channel buttons are inert (the host owns the MIDI channel).

WHAT IS REAL BRIGHTON / BRISTOL CODE
------------------------------------
- brighton/panel/brightonProphet.c — Prophet-5 panel, dispatch,
  memory buttons, Tune/Release/A-440, verbatim.
- brighton/libbrighton/*.c, brighton/libbvg/bvg.c — Brighton
  device rendering, verbatim.
- bitmaps/ — 97 real Brighton XPM bitmaps, embedded and extracted
  to a temp folder when the editor opens. (Two files are renamed
  in the source tree to avoid embedded-resource name collisions:
  images/prophet-logo.xpm extracts as images/prophet.xpm, and
  hbuttons/rockerred-hbutton.xpm — Bristol ships no hbuttons/
  folder, so it is the buttons/rockerred.xpm copy — extracts as
  hbuttons/rockerred.xpm.)
- voice/ — Prophet voice port aligned to bristolprophet.c
  (2x Prophet DCO, LFO, noise, PolyMod/WheelMod buses, filter,
  2x ADSR), defaults from Bristol factory memory prophet11.mem.

WHAT IS NEW (platform layer only)
---------------------------------
- Source/BrightonBackend.c — replaces libbrightonX11, draws into
  a framebuffer the JUCE editor paints, injects mouse events.
- Source/BrightonShim.c — replaces the brighton.c app layer;
  memory slots persisted in host state; panel messages forwarded
  to the processor.
- Source/PluginProcessor.* / PluginEditor.* — JUCE plugin shell,
  5-voice allocation/unison, parameter mapping from Brighton's
  own dispatch table.

Known limitation: one Brighton window per process (Brighton
globals), so a second instance's editor reuses the same panel.

License: GPLv3 (Bristol/Brighton are GPL; full source in this zip).

Bitmap extraction fix (2026-12-12)
----------------------------------
Fixed JUCE BinaryData symbol names in Source/BitmapManifest.h
(rockerred_hbutton_xpm->rockerredhbutton_xpm x1, prophet_logo_xpm->prophetlogo_xpm x1): JUCE removes '-' from resource names and prefixes
digit-leading names with '_', so the old names were not found by
BinaryData::getNamedResource() and panel bitmaps failed to extract
(grey screen). Verified against generated BinaryData.h /
namedResourceList: extraction 97/97 manifest entries resolve.
Rebuilt Windows x64 VST3 (incremental). Native audit re-run:
AUDIT RESULT: ALL PASS (0 failures). Steinberg validator (Wine): Result: 46 tests passed, 1 tests failed.
