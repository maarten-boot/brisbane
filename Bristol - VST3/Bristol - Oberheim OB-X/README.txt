Bristol - Oberheim OB-X — JUCE VST3
====================================

The real Brighton OB-X panel (Bristol 0.60.11) running inside a
JUCE VST3 plugin for FL Studio on Windows x64. This is Brighton
itself, not a redrawn lookalike: the panel definitions, device
rendering, bitmaps and keyboard are Brighton's own code, and the
voice follows Bristol's OB-X engine (bristolobx.c).

INSTALL
-------
1. Copy the "Bristol - Oberheim OB-X.vst3" folder to
   C:\Program Files\Common Files\VST3\
   (Windows will ask for admin permission — that's normal.)
2. In FL Studio: Options > Manage plugins > "Find installed
   plugins" (rescan). "Bristol - Oberheim OB-X" appears as a
   synth/instrument.
3. Add it to a channel and play. The Brighton keyboard, knobs and
   bend/mod sliders work with the mouse; MIDI notes from FL Studio
   play it too.

THE SYNTH
---------
5-voice polyphonic (Bristol's OB-X voice count). The Unison
switch sends every note to all 5 voices at once (Bristol
behaviour, no added detune). Glide is polyphonic portamento.
Pitch bend from MIDI is +/-2 semitones.

Two oscillators: Osc1 transpose knob (octaves), Osc2 tune knob
(0-47 semitones up) plus detune knob, saw/pulse buttons per osc
(both off = triangle, as in Bristol), cross-modulation and sync
(Osc2 syncs to Osc1). One PW knob serves both oscillators: it
edits the oscillator whose pulse button you touched last, exactly
like Bristol.

LFO (sine / square / sample-and-hold buttons, summed like
Bristol) modulates oscillator frequency (FM depth + Osc1/Osc2/
Filt switches) and pulse width (PWM depth + Osc1/Osc2 switches).
Mixer is switches, not knobs: Osc1 on/off, Osc2 half/full (both
on = loudest), noise half/full (both on = loudest), with
Bristol's own levels. VCF KBD switch makes the filter track the
keyboard (in Bristol the cutoff knob then drops out of the base
cutoff and the envelope/LFO move it from there — kept as-is).
Mod Level scales how much the filter envelope (and LFO, with
FM-Filt on) moves the cutoff.

Reset button forces both envelope releases to minimum while on
(release knobs come back when you switch it off). Auto button
resets Osc2 detune and master tune to centre. Hold button holds
notes like a sustain pedal. The left sliders are pitch bend
(spring-centred, +/-12 semitones in the oscillators; Narrow
button shrinks the range, Osc2 button bends Osc2 only) and mod
(which Bristol wires to LFO frequency). Transpose button shifts
the panel keyboard up an octave.

MEMORY
------
The programmer buttons work like Bristol: the first row of 8
buttons selects the bank, the second row selects the location,
the left button loads and the right button saves (bank 1,
location 1 = slot 11, the startup sound). Empty slots load
nothing (FRE in Bristol). 21 Bristol factory presets are seeded
at their shipped slots (0-6, 8-17, 22, 23, 36, 41); the ones the
panel can reach are 11-17, 22, 23, 36 and 41. Your saved slots
are stored inside your FL Studio project. The two MIDI channel
buttons at the right are inert (the host owns the MIDI channel).

WHAT IS REAL BRIGHTON / BRISTOL CODE
------------------------------------
- brighton/panel/brightonOBX.c — OB-X panel, dispatch, programmer
  buttons, Hold/Auto/Reset, mods panel, verbatim.
- brighton/libbrighton/*.c, brighton/libbvg/bvg.c — Brighton
  device rendering, verbatim.
- bitmaps/ — 102 real Brighton XPM bitmaps, embedded and extracted
  to a temp folder when the editor opens. (One file is renamed in
  the source tree to avoid an embedded-resource name collision:
  hbuttons/rockerred-hbutton.xpm extracts as
  hbuttons/rockerred.xpm.)
- voice/ — OB-X voice port aligned to bristolobx.c (2x Prophet
  DCO, LFO with S/H, noise, crossmod/sync, switch mixer,
  filter2 type 4 with pole remix, 2x ADSR), defaults from
  Bristol factory memory obx11.mem.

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
(rockerred_hbutton_xpm->rockerredhbutton_xpm x1): JUCE removes '-' from resource names and prefixes
digit-leading names with '_', so the old names were not found by
BinaryData::getNamedResource() and panel bitmaps failed to extract
(grey screen). Verified against generated BinaryData.h /
namedResourceList: extraction 102/102 manifest entries resolve.
Rebuilt Windows x64 VST3 (incremental). Native audit re-run:
AUDIT RESULT: ALL PASS (0 failures). Steinberg validator (Wine): Result: 46 tests passed, 1 tests failed.

Revision F (2026-12-13)
-----------------------
Bitmap extraction path fixed: hbuttons/rockerred-hbutton.xpm now
extracts as bitmaps/hbuttons/rockerred.xpm (the path libbrighton
reads), matching this README; symbol rockerredhbutton_xpm
unchanged, extraction 102/102. Rebuilt Windows x64 VST3, native
audit re-run ALL PASS (103 checks), validator 46/47.
