Bristol - Crumar Roadrunner (JUCE VST3)
=======================================

The Crumar Roadrunner electric piano from Bristol 0.60.11,
ported to a VST3 plugin for FL Studio / any VST3 host on
Windows x64. The panel is the real Brighton GUI
(brightonRoadRunner.c + libbrighton, compiled verbatim; only
the X11 platform layer is replaced by JUCE). The sound is the
Bristol Roadrunner engine (bristolroadrunner.c): three ARP
oscillators (Mid at pitch, Treble one octave up, Bass one
octave down) with Bass/Mid/Treble waveform-pair switches,
piano-style decay envelope (sustain zero in Bristol),
TouchSense velocity response, LFO pulse-width modulation,
vibrato and tremelo (single or multi LFO), then Bristol's
reverb into the stereo Dimension chorus, as in Bristol.

Install
-------
Copy the "Bristol - Crumar Roadrunner.vst3" folder into your
VST3 folder (usually C:\Program Files\Common Files\VST3) and
rescan plugins in your DAW.

Playing
-------
- Fully polyphonic (64 voices), like an electric piano. All
  three oscillators play at every note (Bristol configures no
  split point).
- Waveform switches come in pairs (Bass 1/2, Mid 1/2,
  Treble 1/2): first on = ramp, second on = pulse, both on =
  ramp+pulse, both off = sine for Bass/Treble and silence for
  Mid, exactly as Bristol's roadrunnerMidiWF.
- The Bass and Treble knobs on the Memory Panel are the Bass
  and Treble oscillator gains.
- The panel keyboard plays with the mouse, momentary (note
  stops when you release). The four sliders under the
  keyboard are Tune, LFO Frequency, Vibrato and Volume.
- Sustain pedal, pitch wheel (+-2 semitones), CC120/CC123
  and panic on editor close all work. TouchSense switches
  velocity response on/off.
- The red button on the Memory Panel toggles the cover over
  the top Options knobs (detune, pulse width, waveforms,
  decay/release, tremelo, chorus, reverb, LFO Multi), exactly
  as in Brighton.
- Factory sound (slot 0, roadrunner0.mem) loads at startup.

Memory
------
1000 slots, persisted in your DAW project state.
- The six buttons on the Memory Panel load slots 0-5. Slots
  0-5 are the Bristol factory memories (roadrunner0..5.mem;
  3 and 4 are identical in Bristol).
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
- Bristol's chorus/reverb panel labels are shifted in the
  original (Choris Wet drives chorus speed, ChorusSpeed
  drives chorus gain, Reberb Wet drives reverb delay length,
  Reverg Length drives reverb wet, and Reverb Cross is not
  connected at all in Bristol); kept faithful.
- The "tri" waveform is Bristol's sine output, as wired in
  the original engine.
- Output level is normalised to plugin scale (Bristol's
  internal mix gains 1/12/12 and env peak ~11 scaled by a
  fixed 0.015 trim before the reverb/Dimension FX);
  relative balances are Bristol's.

Source
------
Full source is in the source/ folder (GPLv3, like Bristol).
Brighton panel/libbrighton code is Bristol 0.60.11 verbatim;
only the platform layer (Source/BrightonBackend.c,
Source/BrightonShim.c) and the JUCE processor/editor/voice
are new. Build with CMake + JUCE 7.0.12 (see CMakeLists.txt;
the Windows build uses the llvm-mingw toolchain file).
