Bristol - Moog Memorymoog (JUCE VST3)
=====================================

A port of the Bristol MemoryMoog synthesizer (Bristol 0.60.11,
Nick Copeland, GPLv3) to a VST3 plugin. The panel is the real
Brighton GUI code (brightonMemoryMoog.c + libbrighton) compiled
verbatim inside JUCE; only the platform layer (X11 -> JUCE
framebuffer/mouse) is new. The voice engine follows
bristolmemorymoog.c: 6 polyphonic voices, 3 oscillators per
voice (Osc2 hard-syncs to Osc1 with Osc1-Sync), PolyMod
(Osc3 + filter envelope), LFO with Tri/Saw/Ramp/Square/S&H,
Moog-style filter with two ADSR envelopes, noise, and the
Bristol dimensionD vibrachorus as a stereo effect.

Install
-------
Copy "Bristol - Moog Memorymoog.vst3" into your VST3 folder
(usually C:\Program Files\Common Files\VST3) and rescan in
your DAW. Windows x64. One editor window at a time (Brighton
uses global state, as in the original).

Playing
-------
- 6-voice polyphonic. G-Mono = unison (all 6 voices on one
  note), G-Hold = key hold (notes keep sounding until Hold is
  switched off), G-Multi = each voice gets its own LFO phase.
- Glide only works while Glide-On is lit; the Glide knob sets
  the portamento time.
- Osc3-KBD is wired exactly as in Bristol, which is inverted
  versus its label: lit = Osc3 at a fixed low frequency
  (good for PolyMod), unlit = Osc3 tracks the keyboard.
- Osc3-LFO drops Osc3 to LFO rate for PolyMod and blocks the
  Osc3 octave buttons while lit.
- Env-Release lit = fast fixed amp release; unlit = the
  VCA-Release knob.
- Chorus-Depth (right side) sets chorus speed/depth;
  the unlabelled knob below it is chorus gain (0 by default,
  as in Bristol - turn it up to hear the chorus). The
  unlabelled knob above it is master volume. The unlabelled
  knob top-left is fine tune; the button next to it is
  autotune (resets Osc2/Osc3/fine tune to centre).
- Tuning knob = pitch-bend range (up to 12 semitones);
  ModDepth = how much the mod wheel (CC1) drives the LFO
  routing buttons. Pedal1 = CC7, Pedal2 = CC11, with the
  Pedal amount knobs and routing buttons. Sustain pedal,
  CC120/CC123 panic work as usual.
- Transpose buttons only transpose the on-screen keyboard.
  The on-screen keyboard is momentary (release = note off).

Memory
------
The number buttons work like Bristol: type a location
(0-999), the display shows PRG if occupied or FRE if empty,
then Load or Save. Factory memories 0-8 are seeded from the
original Bristol memoryMoog0-8.mem files. Your saved memories
are stored inside the DAW project state.

Source
------
Full source is in the source/ folder (GPLv3, like Bristol and
JUCE in this build). Build with CMake + JUCE 7.0.12; see
CMakeLists.txt. Native audit test: test/memorymoog_audit_test.cpp
(build with -DBJ_BUILD_TESTS=ON, run from the source folder).
