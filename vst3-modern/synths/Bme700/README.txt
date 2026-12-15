Bristol - BME-700 (JUCE VST3)
=============================

The BME-700 from Bristol 0.60.11, ported to a VST3 plugin
for FL Studio / any VST3 host on Windows x64. The panel is
the real Brighton GUI (brightonBME700.c + libbrighton,
compiled verbatim; only the X11 platform layer is replaced
by JUCE). The sound is the Bristol BME-700 engine
(bristolbme700.c): dual LFOs (single or multi, tri/square)
modulating vibrato, pulse width, filter and tremolo, an
NRO oscillator with 16'/8'/4' footage strands, noise mix,
a switch-tuned resonator in parallel with the main
filter, dual ADSR envelopes with env mixes, and glide.

Install
-------
Copy the "Bristol - BME-700.vst3" folder into your VST3
folder (usually C:\Program Files\Common Files\VST3) and
rescan plugins in your DAW.

Playing
-------
- Fully polyphonic (64 voices).
- The panel keyboard plays with the mouse, momentary
  (note stops when you release). The 8 numbered buttons
  on the left panel select memories 1-8; Load recalls
  (single click: main panel only, double click: main +
  opts, exactly as in Brighton), double-click Save
  stores, Up cycles to the next memory, and the last
  button toggles the hidden opts panel (LFO multi/sync,
  footage detune/multi, noise pink/filter, resonator
  resonance/mix for # and b, envelope velocity/rezero/
  gain, filter tracking amount and remix, noise multi).
- Tuning and Volume knobs are on the main panel and are
  not part of memories, as in Bristol.
- Sustain pedal, pitch wheel (+-2 semitones), CC120/CC123
  and panic on editor close all work.
- Factory sound (memory 1, BME7001.mem) loads at startup.

Memory
------
1000 slots, persisted in your DAW project state.
- Slots 1-8 are the Bristol factory memories
  (BME7001..8.mem).
- Send a MIDI program change to choose a location
  (0-127) and recall it. Empty locations are FRE:
  recalling one changes nothing.
- Saving over factory slots is allowed; they are only
  re-seeded when no slot is occupied.

Known limits
------------
- One Brighton panel window per DAW process (Brighton
  globals): a second instance shares the same panel.
- The opts panel has no labels in Bristol; the extra
  controls sit over the main panel positions they
  modify. Ten withdrawn opts devices (65-74) and the
  envelope rezero switches (inert in polyphony in
  Bristol) do nothing, as in the original.

Source
------
Full source is in the source/ folder (GPLv3, like
Bristol). Brighton panel/libbrighton code is Bristol
0.60.11 verbatim; only the platform layer
(Source/BrightonBackend.c, Source/BrightonShim.c) and
the JUCE processor/editor/voice are new. Build with
CMake + JUCE 7.0.12 (see CMakeLists.txt; the Windows
build uses the llvm-mingw toolchain file).
