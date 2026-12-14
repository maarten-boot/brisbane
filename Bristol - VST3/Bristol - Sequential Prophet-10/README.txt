Bristol - Sequential Prophet-10 — JUCE VST3
===========================================

The real Brighton Prophet-10 panel (Bristol 0.60.11) running inside
a JUCE VST3 plugin for FL Studio on Windows x64. This is Brighton
itself, not a redrawn lookalike: the panel definitions, device
rendering, bitmaps and both keyboards are Brighton's own code, and
the voices follow Bristol's Prophet engine (bristolprophet.c) —
two complete Prophet-5 manuals in one instrument, exactly as
Bristol's Prophet-10 works.

INSTALL
-------
1. Copy the "Bristol - Sequential Prophet-10.vst3" folder to
   C:\Program Files\Common Files\VST3\
   (Windows will ask for admin permission — that's normal.)
2. In FL Studio: Options > Manage plugins > "Find installed
   plugins" (rescan). "Bristol - Sequential Prophet-10" appears as
   a synth/instrument.
3. Add it to a channel and play. The Brighton keyboards, knobs and
   pitch/mod wheels work with the mouse; MIDI notes from FL Studio
   play it too.

THE TWO MANUALS
---------------
One shared panel edits one manual at a time. The UPPER / LOWER
buttons (left of the programmer section) choose which manual the
knobs and switches belong to; the other manual keeps its own
complete patch. Each manual has its own Layer Tuning, Layer
Volume and Layer Panning knobs (top right of the panel).

MODE buttons (Dual / Layer / Poly), as Bristol implements them:
- DUAL: upper manual on the base MIDI channel (channel 1), lower
  manual on the next channel (channel 2), 5 voices each. In FL
  Studio, send notes on MIDI channel 2 to play the lower manual.
  The two MIDI DOWN/UP buttons shift the base channel.
- LAYER: both manuals play together from the same channel,
  5 + 5 voices. Balance knob mixes upper vs lower.
- POLY: one 10-voice manual (upper); the lower manual is parked
  (Bristol sets its low key to 127, so it stays silent except for
  the very top MIDI note — that is Bristol's own behaviour).

Master VOLUME / BALANCE / TUNE (bottom right) are global: Balance
crossfades upper (right) vs lower (left), Tune combines with each
manual's Layer Tuning (clamped, as in Bristol). A-440 gives the
tuning reference sine. RETUNE resets Osc B tuning and Layer
Tuning on both manuals. RELEASE is all-notes-off for both.

Each manual is a full Prophet voice: Poly-Mod, LFO, Wheel-Mod,
Osc A/B with sync, mixer with noise, filter, two ADSRs, glide,
unison (all of the manual's voices on one note, Bristol style).
Pitch bend is +/-2 semitones; sustain pedal, CC120/CC123 work per
manual/channel.

WHEELS AND ARPEGGIATOR PANELS
-----------------------------
Left of the upper keyboard: pitch and mod wheels, with selector
buttons choosing whether each wheel drives the UPPER manual, the
LOWER manual, or both (all on by default, as in Bristol).

Left of the lower keyboard: the arpeggiator/sequencer panel.
Separate ARP switches for lower and upper manuals, direction
(down / up-down / up), range (3/2/1 octaves), envelope-trigger
switches per manual, RATE knob, and SEQ record/play per manual:
press SEQ record, play the notes to learn, press record again,
then SEQ play and hold one note — the learned pattern steps from
that note. The CHORD record/play buttons on the main panel work
the same way for the selected manual: learn a chord, then one
note plays the whole chord. Arp notes step in the order you
pressed them (Bristol behaviour).

MEMORY
------
Two programmer rows: the top row loads/saves the UPPER manual,
the bottom row the LOWER manual (using a row also selects that
manual on the panel). Buttons 1-8 select a location in the
current bank (display shows PRG, or FRE for an empty slot), L
loads, S saves, and the orange BANK button starts bank select
(then press digits, e.g. BANK-8-8-8 then L loads slot 888).
Empty slots show FRE and load nothing.

All 66 Bristol factory presets are already in there (the same
"prophet" memories as the Prophet-5, slots 11-18, 21-28, 31-38,
41-48, 51-55, 61-68, 71, 88, 111-116, 221-223, 661, 771,
881-888 as shipped in Bristol). At startup the upper manual loads
slot 11 and the lower manual slot 12, in Dual mode, like Bristol.
Your saved slots, mode, base channel and learned arp/seq/chord
patterns are stored inside your FL Studio project.

WHAT IS REAL BRIGHTON / BRISTOL CODE
------------------------------------
- brighton/panel/brightonProphet10.c — Prophet-10 panel, dispatch,
  Dual/Layer/Poly routing, memory buttons, wheels, arp panel,
  verbatim.
- brighton/libbrighton/*.c, brighton/libbvg/bvg.c — Brighton
  device rendering, verbatim.
- bitmaps/ — 97 real Brighton XPM bitmaps, embedded and extracted
  to a temp folder when the editor opens. (One file is renamed in
  the source tree to avoid an embedded-resource name collision:
  hbuttons/rockerred-hbutton.xpm extracts as
  hbuttons/rockerred.xpm.)
- voice/ — Prophet voice port aligned to bristolprophet.c
  (2x Prophet DCO, LFO, noise, PolyMod/WheelMod buses, filter,
  2x ADSR), defaults from Bristol factory memories prophet11.mem
  (upper) and prophet12.mem (lower).

WHAT IS NEW (platform layer only)
---------------------------------
- Source/BrightonBackend.c — replaces libbrightonX11, draws into
  a framebuffer the JUCE editor paints, injects mouse events.
- Source/BrightonShim.c — replaces the brighton.c app layer;
  memory slots persisted in host state; panel messages forwarded
  to the processor.
- Source/PluginProcessor.* / PluginEditor.* — JUCE plugin shell,
  two 5-voice manuals (10 in Poly), parameter mapping from
  Brighton's own dispatch table, arp/seq/chord stepping.

Known limitation: one Brighton window per process (Brighton
globals), so a second instance's editor reuses the same panel.

Small documented deviations from Bristol: overall output level is
normalized x2 (relative balance/panning formulas are Bristol's);
changing mode releases held notes instead of leaving them hanging
on the old channel; most factory .mem files carry 47 values for
48 devices, so the missing Layer Panning value is seeded as 0
(Bristol would keep whatever the knob last held); learned
arp/seq/chord patterns persist in the host project instead of
Bristol sequence files; arp/seq stepping is quantized to the
audio block.

License: GPLv3 (Bristol/Brighton are GPL; full source in this zip).

Bitmap extraction fix (2026-12-12)
----------------------------------
Fixed JUCE BinaryData symbol names in Source/BitmapManifest.h
(rockerred_hbutton_xpm->rockerredhbutton_xpm x1): JUCE removes '-' from resource names and prefixes
digit-leading names with '_', so the old names were not found by
BinaryData::getNamedResource() and panel bitmaps failed to extract
(grey screen). Verified against generated BinaryData.h /
namedResourceList: extraction 97/97 manifest entries resolve.
Rebuilt Windows x64 VST3 (incremental). Native audit re-run:
AUDIT TOTAL 185 checks, 0 failures. Steinberg validator (Wine): Result: 46 tests passed, 1 tests failed.
