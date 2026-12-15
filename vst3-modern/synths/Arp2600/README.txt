Bristol - ARP 2600 (JUCE VST3)
==============================

A port of the Bristol ARP 2600 synthesizer (Bristol 0.60.11,
Nick Copeland, GPLv3) to a VST3 plugin. The panel is the real
Brighton GUI code (brightonArp2600.c + libbrighton) compiled
verbatim inside JUCE; only the platform layer (X11 -> JUCE
framebuffer/mouse) is new. The voice engine follows
bristolarp2600.c: monophonic, 3 VCOs (saw/square/sine/triangle
patch outputs), ring modulator, noise, LFO with sample & hold,
electronic switch, voltage processors + lag, 24 dB filter,
ADSR + AR envelopes, VCA, mixer, dimension chorus and the
Bristol reverb.

Install
-------
Copy "Bristol - ARP 2600.vst3" into your VST3 folder
(usually C:\Program Files\Common Files\VST3) and rescan in
your DAW. Windows x64. One editor window at a time (Brighton
uses global state, as in the original).

Playing
-------
- Monophonic, last-note priority. Glide slider = portamento.
- Semi-modular: every input is normalled to a default source
  (the classic 2600 routing), so it plays with no patch cords.
  To patch: click an output jack (it lights), then click an
  input jack - a cable is drawn and that input now takes the
  patched source instead of its normalled one. Click a
  connected output (or its input) again to remove the cable.
  One cable per output and per input, as in Bristol.
- The sliders above/below each jack row set the level of that
  input (FM Mod, VCF Mix, VCA Mod, etc.).
- VCO tracking switches: down = keyboard tracking, middle =
  fixed pitch, up = LFO-rate (for modulation duties).
- AR Gate switch: lit = keyboard gate, unlit = the AR
  envelope retriggers from its gate input (normalled to the
  LFO clock) for repeating envelopes.
- Manual Start button plays a fixed low note while held
  (momentary in the plugin).
- VCA Initial Vol opens the VCA without a key (drone).
- Chorus (4 sliders) and reverb (4 sliders + FX Return
  Left/Right) are always in the chain, as in Bristol; turn
  Chorus gain / FX returns down for dry.
- There is no audio input in the plugin, so the preamp /
  envelope follower input is silent (patch other sources into
  those inputs instead). Sustain pedal, pitch bend (+/-2
  semitones), mod wheel, CC120/CC123 panic work as usual.

Memory
------
The number buttons work like Bristol: type a location
(0-999), the display shows PRG if occupied or FRE if empty,
then Load (L) or Save (S). Down/Up scan to the next occupied
memory and load it, including its patch cables. Factory
memories 0-9 and 17-23 are seeded from the original Bristol
arp2600*.mem files. Your saved memories are stored inside
the DAW project state.

Source
------
Full source is in the source/ folder (GPLv3, like Bristol and
JUCE in this build). Build with CMake + JUCE 7.0.12; see
CMakeLists.txt. Native audit test: test/arp2600_audit_test.cpp
(build with -DBJ_BUILD_TESTS=ON, run from the source folder).

Bitmap extraction fix (2026-12-12)
----------------------------------
Fixed JUCE BinaryData symbol names in Source/BitmapManifest.h
(0_xpm->_0_xpm x1, 1_xpm->_1_xpm x1, 2_xpm->_2_xpm x1, 3_xpm->_3_xpm x1, 4_xpm->_4_xpm x1, 5_xpm->_5_xpm x1, 6_xpm->_6_xpm x1, 7_xpm->_7_xpm x1, 8_xpm->_8_xpm x1, 9_xpm->_9_xpm x1): JUCE removes '-' from resource names and prefixes
digit-leading names with '_', so the old names were not found by
BinaryData::getNamedResource() and panel bitmaps failed to extract
(grey screen). Verified against generated BinaryData.h /
namedResourceList: extraction 118/118 manifest entries resolve (revision G removed one duplicate hbuttons/rockerred alias entry; 119 entries / 118 unique paths before).
Rebuilt Windows x64 VST3 (incremental). Native audit re-run:
AUDIT SUMMARY 160/160 passed, 0 failures. Steinberg validator (Wine): Result: 46 tests passed, 1 tests failed.
