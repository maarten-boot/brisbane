Bristol - Moog Sonic Six (JUCE VST3)
====================================

The Bristol/Brighton Sonic Six emulation (Nick Copeland's
bristol 0.60.11, GPL) running inside a JUCE VST3 plugin for
Windows x64. The Brighton panel, bitmaps and engine behaviour
are the original Bristol code; only the platform layer
(X11/JACK/ALSA) is replaced by JUCE.

INSTALL
-------
Copy "Bristol - Moog Sonic Six.vst3" into your VST3 folder,
e.g. C:\Program Files\Common Files\VST3\, then rescan plugins
in your DAW.

PLAYING
-------
- Monophonic, exactly as Bristol implements it (the hardware
  was duophonic; Bristol's sonic6App runs one voice). Last-note
  priority with held-note fallback, sustain pedal, pitch bend
  +/-2 semitones, mod wheel (CC1) supported. CC120/CC123 and
  closing the editor silence everything.
- Two Prophet-style DCOs. OscA has a mode rocker: HIGH (fixed
  high drone), KBD (keyboard tracking), LFO (fixed low drone).
  OscB always tracks and is the only oscillator that glides.
- Two LFOs (X and Y) with waveform rockers (Y's 4th position
  is random/S&H), a destination rocker each (ADSR-tempered /
  mod-wheel-tempered / master) and the LFO-MIX (genXY) knob
  blending them; MIX fully right routes LFO X to OscA and
  LFO Y to OscB separately. LFOs can retrigger the envelope
  (Trigger LFO-X / LFO-Y rockers).
- Ring modulator with source rockers, noise (white/pink),
  a mixer (OscA/B crossfade, RM, Ext, Noise), a Huovilainen
  ladder filter with ADSR/keyboard/XY modulation, direct
  outputs (OscA/OscB/RM bypass filter and envelope), a Bypass
  rocker that replaces the amp envelope with full level, and
  the Bristol reverb (FX 1-4: delay, feedback, crossover, wet).
- Envelope type rocker: AR / ASR / ADSD / ADSR. Inactive
  knobs for the chosen type do nothing, as in Bristol.
  "Trigger KBD" is the envelope rezero switch.
- The panel keyboard is momentary: press to play, release to
  stop. Glide, Volume, Bend and Mod are on the left strip.
- No audio input in the plugin, so Mix-Ext and the ringmod
  external source are silent.

MEMORY
------
Factory memories are seeded exactly as Bristol ships them:
62 slots. Honest note: the shipped sonic6 .mem files are
actually Minimoog memories ("mini" algo, 42 values) copied
into the Sonic Six folder; Bristol loads them anyway because
every Sonic Six load path uses BRISTOL_FORCE, which bypasses
the algo check. The plugin does the same: 42 values load,
devices 42-59 start at 0. Startup program is slot 16
(bank 1, location 6), a sounding factory slot. Deviation
from Bristol standalone, which starts on slot 11: slot 11
is silent (VCF cutoff 0, direct outputs 0), so a fresh
plugin instance made no sound. Bristol's own -load option
starts on another slot the same way; no patch values were
invented, slot 16 is verbatim factory data. Slot 11 is
still in memory and still loads dark, exactly as shipped -
raise the cutoff if you load it. Note: a DAW project saved
with the old silent defaults will restore those saved
values; use a fresh instance for the new startup sound.
Reachable slots from the panel are bank x10 + location 1-8
(11-18, 21-28, ... 61-62). Pick a location with the digit
buttons, Load/Save with the buttons at the right, Bank then
digits for other banks, Prev/Next step through occupied
slots. Empty slot shows FRE and loads nothing. Your saved
slots and all knob positions persist in the host project.

QUIRKS KEPT FROM BRISTOL
------------------------
- The OscB FM knobs are swapped in the engine: panel
  "OscB-FM-XY" actually feeds OscA audio FM, panel
  "OscB-FM-OscA" actually feeds LFO (XY) FM. Kept verbatim.
- Dummy/withdrawn panel devices (12, 13, 21, 22, 54, 59) and
  the MIDI channel buttons do nothing, as in Bristol.
- LFO Multi rockers: mono here, so no audible difference.

SOURCE
------
Full source is in the source/ folder (GPL, like Bristol).
Field report: panel rendered in FL Studio but the old
slot-11 startup was silent; fixed by starting on slot 16
(see MEMORY). Re-test in FL Studio pending.
