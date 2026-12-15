Bristol - ARP Solina String Ensemble (JUCE VST3)
==================================================

The ARP Solina String Ensemble from Bristol 0.60.11, ported
to a VST3 plugin for FL Studio / any VST3 host on Windows
x64. The panel is the real Brighton GUI (brightonSolina.c +
libbrighton, compiled verbatim; only the X11 platform layer
is replaced by JUCE). The sound is the Bristol Solina engine
(bristolsolina.c): three ARP oscillators (16' / 8' upper,
bass below the split), string/horn waveform switches, ADSR
crescendo/sustain envelope, LFO pulse-width modulation,
vibrato and tremelo, then Bristol's reverb into the stereo
Dimension chorus, as in Bristol.

Install
-------
Copy the "Bristol - ARP Solina String Ensemble.vst3" folder
into your VST3 folder (usually
C:\Program Files\Common Files\VST3) and rescan plugins in
your DAW.

Playing
-------
- Fully polyphonic (64 voices), like a divide-down string
  ensemble. The bass oscillator only sounds for notes up to
  47 and the upper oscillators from note 35 up (Bristol's
  split points), so low notes are bass, high notes are
  strings/horns, and the middle gets both.
- String = sawtooth-ish ramp, Horn = pulse wave, at 16'
  and 8' (plus Bass String/Horn for the bass oscillator).
- The panel keyboard (bottom, notes 36-84) plays with the
  mouse, momentary (note stops when you release).
- Sustain pedal, pitch wheel (+-2 semitones), CC120/CC123
  and panic on editor close all work. Velocity is ignored,
  as in Bristol (envelope velocity tracking is off).
- The red button at the bottom right of the Memory Panel
  toggles the cover over the top "Opts" sliders (chorus,
  detune, pulse width, envelope decay/sustain, PWM, LFO,
  reverb, vibrato, tremelo), exactly as in Brighton.
- FX on/off switch (right side): selects the On or Off
  Wet/Dry slider for the chorus + reverb mix.
- Factory sound (slot 0, solina0.mem) loads at startup.

Memory
------
1000 slots, persisted in your DAW project state.
- The ten buttons on the Memory Panel (bottom left) load
  slots 0-9. Slots 0-9 are the Bristol factory memories
  (solina0..9.mem; 5-9 are identical in Bristol).
- Double-click the orange button to save the current panel
  to the last selected Memory Panel slot (Bristol
  behaviour).
- The green buttons change the MIDI channel (display only
  in the plugin; the host channel is used).
- Send a MIDI program change to choose a location (0-127)
  and recall it. Empty locations are FRE: recalling one
  changes nothing.
- Saving over factory slots is allowed; they are only
  re-seeded when no slot is occupied.

Known limits
------------
- One Brighton panel window per DAW process (Brighton
  globals): a second instance shares the same panel.
- Devices 11-15 are withdrawn in the Bristol panel and are
  inert parameters, kept so the memory layout matches
  Bristol exactly.
- The LFO is one global phase (Bristol re-operates it per
  voice); modulation depth laws are Bristol's.
- Output level is normalised to plugin scale (Bristol's
  internal mix gain 12 / env peak 11 chain scaled by a fixed
  0.22 trim before the reverb/Dimension FX); relative
  balances are Bristol's.
- Bristol's reverb panel labels are shifted in the original
  (Feedback slider drives delay length, Crossover drives
  feedback, Depth drives crossover); kept faithful, the
  host parameter names say what they actually do.

Source
------
Full source is in the source/ folder (GPLv3, like Bristol).
Brighton panel/libbrighton code is Bristol 0.60.11 verbatim;
only the platform layer (Source/BrightonBackend.c,
Source/BrightonShim.c) and the JUCE processor/editor/voice
are new. Build with CMake + JUCE 7.0.12 (see CMakeLists.txt;
the Windows build uses the llvm-mingw toolchain file).
