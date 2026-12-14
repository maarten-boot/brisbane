Bristol - Moog Voyager Blue Ice (JUCE VST3)
===========================================

The Bristol "Voyager" (Ice Blue) panel and Explorer engine
(brightonVoyager.c + the shared explorer routines in
brightonExplorer.c / bristolexplorer.c from Bristol 0.60.11)
running inside JUCE as a Windows x64 VST3 instrument. This is a
separate plugin from Bristol - Moog Voyager (the Explorer panel):
same engine and device layout, but the Blue Ice panel exactly as
in Bristol - voyager blueprint on black, voyagerpaint sides and
mods panel, blue mod wheels, voyagershade overlay. The original
Brighton panel code and bitmaps are used verbatim; only the
platform layer (X11 window, audio/MIDI plumbing) is replaced by
JUCE. The DSP follows the Bristol voice chain: 3 waveform-morph
oscillators, sync 1/2, FM 1/3, dual filters (parallel stereo
lowpass, or serial highpass -> lowpass mono), two modulation
buses, LFO, filter and amp ADSRs, and the touch surface.

Install
-------
Copy "Bristol - Moog Voyager Blue Ice.vst3" into your VST3 folder
(typically C:\Program Files\Common Files\VST3) and rescan in
your DAW. Windows x64 only. No installer, no extra files needed
at runtime; the factory memory is seeded inside the plugin.

Playing
-------
- Monophonic, last-note priority, with held-note fallback.
- The on-panel keyboard and the pitch/mod wheels work with the
  mouse. Panel keys latch in Brighton; in the plugin they are
  momentary (note sounds while held, re-press toggles off if a
  key was left latched).
- Sustain pedal, pitch bend (+/-2 semitones), mod wheel (depth
  of modulation bus 1), CC120/CC123 are supported.
- Touch surface: drag on the pad. X/Y drive assignable targets
  (default Y -> LFO rate, X -> filter cutoff). Use the PAN-X /
  PAN-Y selector buttons plus the -/+ buttons beside the display
  to reassign a target, exactly as in Bristol.
- VCF Mode button: off = dual parallel lowpass (stereo, Space
  offsets filter 1); on = serial highpass -> lowpass (mono).
- Release switch off divides both envelope releases by 10,
  Glide switch enables portamento, On/Off is the master switch.

Memory
------
1000 slots, like Bristol. Slot 0 is seeded with the only Bristol
factory memory for this synth (explorer0.mem, algo "explorer" -
the Voyager panel loads the explorer memories in Bristol too).
Type a slot number with the digit buttons, then Load or Save.
The up/down buttons step to the next/previous occupied slot.
Empty slots show FRE and loading one changes nothing. Slots are
stored in the DAW project state, so saves persist with the
project.

Known differences from Bristol
------------------------------
- No audio input bus: the Mix-EXT knob/switch and the external
  modulation source are silent in the plugin (the voice core
  still accepts external audio internally).
- Channel/poly pressure is 0 (Bristol used it to scale pitch
  and FM modulation depth).
- Output level is normalised to plugin scale; Bristol's internal
  gain staging is absorbed, keeping the relative balance.
- LFO-Multi has no audible difference in a monophonic voice
  (single LFO instance either way).
- Negative oscillator frequency steps (extreme modulation)
  clamp to a small positive rate instead of running backwards.

Source
------
The full source of this plugin is in the "source" folder next to
this file. Bristol/Brighton code is GPL; see the licence notes
in the source tree.

Not yet verified in FL Studio by the builder; audited natively
(mouse probes on every panel device + measured DSP) and with the
Steinberg VST3 validator under Wine.

Bitmap extraction fix (2026-12-12)
----------------------------------
Fixed JUCE BinaryData symbol names in Source/BitmapManifest.h
(0_xpm->_0_xpm x1, 1_xpm->_1_xpm x1, 2_xpm->_2_xpm x1, 3_xpm->_3_xpm x1, 4_xpm->_4_xpm x1, 5_xpm->_5_xpm x1, 6_xpm->_6_xpm x1, 7_xpm->_7_xpm x1, 8_xpm->_8_xpm x1, 9_xpm->_9_xpm x1): JUCE removes '-' from resource names and prefixes
digit-leading names with '_', so the old names were not found by
BinaryData::getNamedResource() and panel bitmaps failed to extract
(grey screen). Verified against generated BinaryData.h /
namedResourceList: extraction 134/134 manifest entries resolve.
Rebuilt Windows x64 VST3 (incremental). Native audit re-run:
AUDIT SUMMARY 134/134 passed. Steinberg validator (Wine): Result: 46 tests passed, 1 tests failed.
