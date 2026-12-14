Bristol - ARP Axxe — JUCE VST3
==============================

The real Brighton ARP Axxe panel (Bristol 0.60.11) running inside
a JUCE VST3 plugin for FL Studio on Windows x64. This is Brighton
itself, not a redrawn lookalike: the panel definitions, device
rendering, bitmaps and keyboard are Brighton's own code, and the
voice follows Bristol's Axxe engine (bristolaxxe.c).

INSTALL
-------
1. Copy the "Bristol - ARP Axxe.vst3" folder to
   C:\Program Files\Common Files\VST3\
   (Windows will ask for admin permission — that's normal.)
2. In FL Studio: Options > Manage plugins > "Find installed
   plugins" (rescan). "Bristol - ARP Axxe" appears as a
   synth/instrument.
3. Add it to a channel and play. The Brighton keyboard and sliders
   work with the mouse; MIDI notes from FL Studio play it too.

THE SYNTH
---------
Monophonic, last note wins, glide between notes (Glide slider).
One VCO with ramp and pulse waveforms mixed separately (Mix VCO
Ramp / Mix VCO Pulse), pulse width with LFO and ADSR modulation,
noise, LFO sine/square/S&H modulation of the VCO, a single ADSR
modulating VCO, VCF and VCA, and the PPC pads (Flat / Trill /
Sharp): Flat -2 semitones, Sharp +2 semitones, Trill vibrato
from the LFO. Pitch bend is +/-2 semitones.

The LFO S/M switch is Bristol's multitrig switch (envelopes
retrig on legato notes when it is on). The LFO Trig switch:
in one position the envelope auto-repeats at a rate set by the
LFO Freq slider (Bristol's axxeAutoTrig, device value 0); in
the other it is normal gate triggering (the factory setting). The Transpose switch shifts the
panel keyboard by octaves.

Bristol quirks kept as-is:
- Pink noise is silent. Bristol's noise reset writes the pink
  coefficient through an int field, so it ends up 0, and the
  Axxe panel never sets it. White noise works; Pink = silence,
  as in Bristol itself.
- Factory preset 11 (the startup sound) has VCF Cutoff at 0
  with VCF ADSR at full, exactly as Bristol ships it: the
  envelope opens the filter.
- The alternate "phat" Brighton skin (axxePhatApp) is not used;
  Bristol itself selects the standard axxeApp panel.

MEMORY
------
The strip above the keyboard works like Bristol: 8 bank buttons
(10-80) and 8 location buttons (1-8) pick a slot, Load loads it,
Save saves it. Empty slots show FRE and load nothing. Bristol's
factory presets are already in there: slots 11 and 12 as shipped
in Bristol; slot 11 is the startup sound. Your saved slots are
stored inside your FL Studio project. The two MIDI channel
buttons are inert (the host owns the MIDI channel).

WHAT IS REAL BRIGHTON / BRISTOL CODE
-----------------------------------
- brighton/panel/brightonAxxe.c — Axxe panel, dispatch and
  memory strip, verbatim.
- brighton/libbrighton/*.c, brighton/libbvg/bvg.c — Brighton
  device rendering, verbatim.
- bitmaps/ — 96 real Brighton XPM bitmaps, embedded and
  extracted to a temp folder when the editor opens.
- voice/ — Axxe voice port aligned to bristolaxxe.c (Prophet
  DCO ramp/pulse, LFO+S/H, filter, ADSR + grooming envelope),
  defaults from Bristol factory memory axxe11.mem.

WHAT IS NEW (platform layer only)
---------------------------------
- Source/BrightonBackend.c — replaces libbrightonX11, draws into
  a framebuffer the JUCE editor paints, injects mouse events.
- Source/BrightonShim.c — replaces the brighton.c app layer;
  memory slots persisted in host state; panel messages forwarded
  to the processor.
- Source/PluginProcessor.* / PluginEditor.* — JUCE plugin shell,
  monophonic voice allocation, parameter mapping from
  Brighton's own dispatch table.

Known limitation: one Brighton window per process (Brighton
globals), so a second instance's editor reuses the same panel.

License: GPLv3 (Bristol/Brighton are GPL; full source in this zip).
