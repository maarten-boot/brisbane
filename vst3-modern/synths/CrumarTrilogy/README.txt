Bristol - Crumar Trilogy (JUCE VST3)
====================================

The Crumar Trilogy (organ + strings + synthesizer) from
Bristol 0.60.11, ported to a VST3 plugin for FL Studio / any
VST3 host on Windows x64. The panel is the real Brighton GUI
(brightonTrilogy.c panel + brightonStratus.c shared
init/dispatch + libbrighton, compiled verbatim; only the X11
platform layer is replaced by JUCE). The sound is the Bristol
Trilogy engine (bristoltrilogy.c): a 6-voice synth section
(two bit1osc oscillators with sync/trill/alternate modes,
glide with direction and legato options, filter with envelope
/LFO/pedal modulation, ADSR, single or multi LFO with
attack/delay and osc/filter/amp routing) plus the organ and
string divider sections (trilogyosc harmonic oscillators with
grooming envelopes and pan/space stereo merges), mixed by the
Mix-Synth / Mix-Organ / Mix-String knobs.

Install
-------
Copy the "Bristol - Crumar Trilogy.vst3" folder into your
VST3 folder (usually C:\Program Files\Common Files\VST3) and
rescan plugins in your DAW.

Playing
-------
- Synth section is 6 voices, organ/string sections are
  fully polyphonic, as in Bristol.
- Organ drawbar sliders are 2' / 4' / 8' / 15'. String
  footage/timbre and the envelope sliders (Mods panel, under
  the keyboard) shape the string section. The joystick on
  the Mods panel is pitch bend (X) and mod wheel (Y); the
  button beside it toggles the Options cover (master volume,
  pans, spaces, harmonics, tuning, filter type/tracking,
  organ/string waveform and mod), exactly as in Brighton.
- The panel keyboard plays with the mouse, momentary (note
  stops when you release).
- Sustain pedal, pitch wheel (+-2 semitones), mod wheel
  (CC1: lower half bends oscillator pitch via the LFO route,
  upper half opens the filter, as in Bristol), expression
  (CC11, filter pedal when Filter-Pedal is on), CC120/CC123
  and panic on editor close all work.
- Factory sound (slot 11, trilogy11.mem) loads at startup.

Memory
------
1000 slots, persisted in your DAW project state.
- The eight numbered buttons select bank*10+location (bank 1
  at startup: slots 11-18); press the green LOAD button to
  load the selected slot (Bristol programmer behaviour). Factory slots 11, 15, 16, 17, 18
  are the Bristol memories. Slots 12, 13, 14 read FRE: in
  Bristol those files carry the "stratus" algorithm name and
  the Trilogy panel rejects them, kept faithful here.
- Double-click the orange button to save the current panel
  to the last selected location (Bristol behaviour). The
  green load button reloads it; bank/search/free buttons
  work as in Brighton. The MIDI channel buttons are display
  only in the plugin; the host channel is used.
- Send a MIDI program change to recall a slot directly
  (0-127). Empty locations are FRE: recalling one changes
  nothing.
- Saving over factory slots is allowed; they are only
  re-seeded when no slot is occupied.

Known limits
------------
- One Brighton panel window per DAW process (Brighton
  globals): a second instance shares the same panel.
- The Logo blueprint bitmap (trilogylogo.xpm) does not exist
  in Bristol 0.60.11 itself, so that strip renders blank, as
  in the original.
- Devices 35-46 are withdrawn dummies in the Bristol panel
  (no controls, no sound), kept for memory compatibility.
- String footage and string harmonics both write the string
  oscillator's first harmonic in Bristol; the harmonics knob
  (Options, dispatched after) wins at load, as in Bristol.
- Voice detune spread is fixed at the Bristol nominal value
  instead of per-voice random detune.
- Output level is normalised to plugin scale (Bristol's
  internal merge gains and mastervolume=value*128 are kept,
  then one fixed 1/64 master trim into plugin range);
  relative synth/organ/string balance is Bristol's.

Source
------
Full source is in the source/ folder (GPLv3, like Bristol).
Brighton panel/libbrighton code is Bristol 0.60.11 verbatim;
only the platform layer (Source/BrightonBackend.c,
Source/BrightonShim.c) and the JUCE processor/editor/voice
are new. Build with CMake + JUCE 7.0.12 (see CMakeLists.txt;
the Windows build uses the llvm-mingw toolchain file).
