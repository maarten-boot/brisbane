Bristol - Realistic MG-1 Concertmate (JUCE VST3)
================================================

The Realistic MG-1 Concertmate (Moog MG-1) from Bristol
0.60.11, ported to a VST3 plugin for FL Studio / any VST3
host on Windows x64. The panel is the real Brighton GUI
(brightonRealistic.c + libbrighton, compiled verbatim; only
the X11 platform layer is replaced by JUCE). The sound is
the Bristol MG-1 engine (bristolrealistic.c): a monophonic
synth section (2 oscillators with sync, noise, ringmod
"bell", filter, contour envelope, LFO) plus a polyphonic
organ section (32 voices) mixed into the same filter, as in
Bristol.

Install
-------
Copy the "Bristol - Realistic MG-1 Concertmate.vst3" folder
into your VST3 folder (usually
C:\Program Files\Common Files\VST3) and rescan plugins in
your DAW.

Playing
-------
- MIDI notes play both sections: the synth section is
  monophonic (last note wins, falls back to held notes),
  the Poly section is polyphonic. Mix-Poly sets its level.
- The panel keyboard (bottom) plays with the mouse, momentary
  (note stops when you release). Panel range is notes 41-72
  (Brighton transpose 41).
- Sustain pedal, pitch wheel (+-2 semitones), CC120/CC123
  and panic on editor close all work.
- Env-Trigger switch (3 positions, Bristol verbatim):
  envelope = normal contour; gate = sound only while a key
  is held, envelope bypassed; continuous = mono section
  ignores note-off and drones until CC123/panic/next note.
- Mod-EnvTrig: in its Bristol "on" position the LFO square
  retriggers the contour envelope.
- Osc1-Sync syncs oscillator 2 to oscillator 1 (Bristol
  wiring). Waveform switches choose square / triangle.
  Transpose switches: Osc1 x1 / x1/2 / x1/4, Osc2 x2 / x1 /
  x1/2 (Bristol values).
- Factory sound (slot 0, realistic0.mem) loads at startup.
  Its filter cutoff is fully closed; the filter envelope
  opens it per note. Raise VCF-Cutoff for a brighter start.

Memory
------
1000 slots, persisted in your DAW project state.
- The green save button on the panel (right side) saves the
  current panel to the current memory location.
- Send a MIDI program change to choose a location (0-127)
  and recall it. Empty locations are FRE: recalling one
  changes nothing, but the location is selected, so the
  save button then writes there.
- Slot 0 is the Bristol factory memory. Saving over it is
  allowed; it is only re-seeded when no slot is occupied.

Known limits
------------
- One Brighton panel window per DAW process (Brighton
  globals): a second instance shares the same panel.
- Levels are normalized to plugin scale; Bristol internal
  gain staging (mix x64 etc.) is absorbed, panel gain laws
  kept.
- Not yet field-tested in FL Studio.

Source / licence
----------------
Full source for this plugin is in the source/ folder of the
zip. Bristol/Brighton code is GPLv3 (Nick Copeland,
1996-2012); this port is GPLv3. JUCE 7.0.12, splash screen
off. Real brand/model names are used for this personal build.
