Bristol - Prophet-52 — JUCE VST3
================================

The real Brighton Prophet-52 panel (Bristol 0.60.11) running
inside a JUCE VST3 plugin for FL Studio on Windows x64. This is
Brighton itself, not a redrawn lookalike: the panel definitions,
device rendering, bitmaps and keyboard are Brighton's own code.

The Prophet-52 is Bristol's own hybrid synth: the Prophet voice
(bristolprophet.c, the same engine as Bristol's Prophet-5) plus a
stereo chorus/flanger effect (dimensionD.c) driven by the four
CHORUS knobs on the panel. It is not a Sequential product; the
name is Bristol's.

INSTALL
-------
1. Copy the "Bristol - Prophet-52.vst3" folder to
   C:\Program Files\Common Files\VST3\
   (Windows will ask for admin permission — that's normal.)
2. In FL Studio: Options > Manage plugins > "Find installed
   plugins" (rescan). "Bristol - Prophet-52" appears as a
   synth/instrument.
3. Add it to a channel and play. The Brighton keyboard, knobs and
   pitch/mod wheels work with the mouse; MIDI notes from FL
   Studio play it too.

THE SYNTH
---------
5-voice polyphonic Prophet voice. The Unison switch sends every
note to all 5 voices at once (Bristol behaviour, no added
detune). Glide is polyphonic portamento. Pitch bend is
+/-2 semitones; the mod wheel drives the Wheel-Mod section
(Freq A/B, PW A/B, Filter switches, Mix knob blends LFO vs
noise).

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

CHORUS
------
The stereo dimensionD chorus is always in the chain, exactly as
in Bristol (there is no bypass switch). Gain at zero is the dry
signal (a little louder, Bristol's own 1.5x dry coefficient).
Bristol's knob wiring is kept verbatim, including its label
quirk: the Speed knob controls the stereo cross-ramp rate
(left/right wet balance movement; at zero the output is mono),
the Phase knob controls the chorus scan speed (0.1 Hz up to
about 20 Hz), Depth is how far into the delay history it scans,
and Gain is the wet amount.

MEMORY
------
The green buttons work like Bristol: buttons 1-8 select that
location in the current bank (display shows PRG, or FRE for an
empty slot), L loads the selected slot, S saves to it, and the
orange Bank button starts bank select (then press digits, e.g.
Bank-8-8-6 then L loads slot 886). Empty slots show FRE and load
nothing. Slot 11 is the startup sound. Your saved slots are
stored inside your FL Studio project. The two MIDI channel
buttons are inert (the host owns the MIDI channel).

Factory presets: Bristol ships 64 memory files for the
Prophet-52, but only 10 of them actually load in Bristol itself
(slots 11, 12, 13, 14, 55, 881, 882, 884, 885, 886). The other
54 are Prophet-5 memories copied into the folder; Bristol's own
loader rejects them because their header says "prophet" instead
of "prophet52", so those slots show FRE — here too, exactly as
in Bristol. You can save your own sounds into them. Slot 14 is
missing its last two chorus values in Bristol's file; they load
as zero.

WHAT IS REAL BRIGHTON / BRISTOL CODE
------------------------------------
- brighton/panel/brightonProphet52.c — Prophet-52 panel,
  dispatch, memory buttons, Tune/Release/A-440, verbatim.
- brighton/libbrighton/*.c, brighton/libbvg/bvg.c — Brighton
  device rendering, verbatim.
- bitmaps/ — 97 real Brighton XPM bitmaps, embedded and
  extracted to a temp folder when the editor opens. (One file is
  renamed in the source tree to avoid an embedded-resource name
  collision: hbuttons/rockerred-hbutton.xpm — Bristol ships no
  hbuttons/ folder, so it is the buttons/rockerred.xpm copy —
  extracts as hbuttons/rockerred.xpm.)
- voice/ — Prophet voice port aligned to bristolprophet.c
  (2x Prophet DCO, LFO, noise, PolyMod/WheelMod buses, filter,
  2x ADSR), defaults from Bristol factory memory
  prophet5211.mem.
- Source/BristolChorus.h — dimensionD.c stereo chorus operate
  math with prophetController cases 30-33 scalings.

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

License: GPLv3 (Bristol/Brighton are GPL; full source in this
zip).

Bitmap extraction fix (2026-12-12)
----------------------------------
Fixed JUCE BinaryData symbol names in Source/BitmapManifest.h
(rockerred_hbutton_xpm->rockerredhbutton_xpm x1): JUCE removes '-' from resource names and prefixes
digit-leading names with '_', so the old names were not found by
BinaryData::getNamedResource() and panel bitmaps failed to extract
(grey screen). Verified against generated BinaryData.h /
namedResourceList: extraction 97/97 manifest entries resolve.
Rebuilt Windows x64 VST3 (incremental). Native audit re-run:
AUDIT RESULT: ALL PASS (0 failures). Steinberg validator (Wine): Result: 46 tests passed, 1 tests failed.
