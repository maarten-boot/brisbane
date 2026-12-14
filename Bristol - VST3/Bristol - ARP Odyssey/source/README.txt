Bristol - ARP Odyssey — JUCE VST3
=================================

The real Brighton ARP Odyssey panel (Bristol 0.60.11) running inside
a JUCE VST3 plugin for FL Studio on Windows x64. This is Brighton
itself, not a redrawn lookalike: the panel definitions, device
rendering, bitmaps and keyboard are Brighton's own code, and the
voice follows Bristol's Odyssey engine (bristolodyssey.c).

INSTALL
-------
1. Copy the "Bristol - ARP Odyssey.vst3" folder to
   C:\Program Files\Common Files\VST3\
   (Windows will ask for admin permission — that's normal.)
2. In FL Studio: Options > Manage plugins > "Find installed
   plugins" (rescan). "Bristol - ARP Odyssey" appears as a
   synth/instrument.
3. Add it to a channel and play. The Brighton keyboard and sliders
   work with the mouse; MIDI notes from FL Studio play it too.

THE SYNTH
---------
Monophonic, with Bristol's duophonic VCO2 mode: last note wins,
glide between notes (Glide slider). With the VCO2 Dual switch on
(panel switch down position), VCO2 takes the other held note —
play two notes and VCO1 plays the last one, VCO2 the other
extreme, like the real Odyssey. Pitch bend is +/-2 semitones.
The PPC pads (Flat / Trill / Sharp) bend pitch like the original:
Flat -1 semitone, Sharp +1 semitone, Trill vibrato from the LFO.

Two panels: the leftmost button on the memory strip switches
between the two Brighton skins (odyssey.xpm / odyssey2.xpm).
Following Bristol, the alternate skin uses the Huovilainen
(Moog-style) filter and the main skin the Chamberlain filter —
switching skin switches filter type, exactly as in Bristol.

ADSR and AR envelopes with KBD/REPEAT switches (REPEAT retriggers
from the LFO), multitrig switch for legato retriggering, S/H
mixer with KBD/LFO trigger, ring modulator, noise, high-pass
filter after the VCF, and the S/H signal can be fed straight to
the output with the S/H Gain slider (Bristol behaviour).

Bristol quirks kept as-is:
- Pink noise is silent. Bristol's noise reset writes the pink
  coefficient through an int field, so it ends up 0, and the
  Odyssey panel never sets it. White noise works; Pink = silence,
  as in Bristol itself.
- Factory presets have the PPC Sharp pad on (device 59 = 1 in
  the .mem files), so factory sounds play a semitone sharp until
  you switch Sharp off. That is how Bristol ships them.
- Factory device 54 (multitrig) is -6.0 in the .mem files and
  slot 88 is a damaged memory (all values about -1); both are
  seeded exactly as shipped.
- The VCO2 Dual switch is not in the factory .mem files (60
  values for 61 devices); it seeds as dual off.
- VCF Mod 1 slider is key tracking with its switch in KBD
  position and S/H modulation in SH position (Brighton's
  odysseyFiltOpt).

MEMORY
------
The strip above the keyboard works like Bristol: 8 bank buttons
(10-80) and 8 location buttons (1-8) pick a slot, Load loads it,
Save saves it. Empty slots show FRE and load nothing. Bristol's
factory presets are already in there: slots 1, 11, 12, 13, 14,
15, 21 and 88 as shipped in Bristol; slot 11 is the startup
sound. Your saved slots are stored inside your FL Studio project.
The two MIDI channel buttons are inert (the host owns the MIDI
channel).

WHAT IS REAL BRIGHTON / BRISTOL CODE
------------------------------------
- brighton/panel/brightonOdyssey.c — Odyssey panel (both skins),
  dispatch, memory strip and panel switch, verbatim.
- brighton/libbrighton/*.c, brighton/libbvg/bvg.c — Brighton
  device rendering, verbatim.
- bitmaps/ — 103 real Brighton XPM bitmaps, embedded and
  extracted to a temp folder when the editor opens.
- voice/ — Odyssey voice port aligned to bristolodyssey.c
  (ARP DCO, LFO+S/H, ringmod, filter, HPF, envelopes), defaults
  from Bristol factory memory odyssey11.mem.

WHAT IS NEW (platform layer only)
---------------------------------
- Source/BrightonBackend.c — replaces libbrightonX11, draws into
  a framebuffer the JUCE editor paints, injects mouse events.
- Source/BrightonShim.c — replaces the brighton.c app layer;
  memory slots persisted in host state; panel messages forwarded
  to the processor.
- Source/PluginProcessor.* / PluginEditor.* — JUCE plugin shell,
  mono/duophonic voice allocation, parameter mapping from
  Brighton's own dispatch table.

Known limitation: one Brighton window per process (Brighton
globals), so a second instance's editor reuses the same panel.

License: GPLv3 (Bristol/Brighton are GPL; full source in this zip).
