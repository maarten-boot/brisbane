Bristol - Korg Polysix (JUCE VST3)
==================================

The Bristol/Brighton emulation of the Korg Polysix, wrapped as a
Windows x64 VST3 plugin. The panel is the real Brighton panel
(brightonPoly6.c, verbatim) with its original bitmaps; the sound
engine follows Bristol's bristolpoly6.c: 6 polyphonic voices,
each one oscillator plus sub-oscillator through a filter and two
envelopes, a global MG (LFO) with delay, and the stereo
vibrachorus effect (Bristol's dimensionD).

Install
-------
Copy the "Bristol - Korg Polysix.vst3" folder into your VST3
folder, e.g. C:\Program Files\Common Files\VST3\, then rescan
plugins in your DAW. It appears as "Bristol - Korg Polysix"
by RetromelonToyz. No other files are needed; the runtime is
static.

Playing it
----------
- MODE: Poly = 6-voice polyphonic. Mono = unison, all 6 voices
  on the same note. Hold = key hold: notes keep sounding after
  you release them until you switch Hold off (Bristol KEYHOLD).
  The three Mode buttons are a radio set, as on the panel.
- Oscillator waveform switch: triangle / saw / pulse /
  pulse with PWM. The PWM knob sets both the pulse width and
  the PWM depth. The "Osc Tuning" knob is wired in Bristol to
  the PWM LFO rate (not to oscillator tuning) and is kept that
  way, exactly like the original Bristol panel.
- Sub oscillator switch: -2 octaves / -1 octave / off.
- MG (modulation generator): Frequency, Delay and Level knobs,
  destination switch VCA / VCF / VCO. The MG amount also scales
  with the mod wheel (Bristol default wheel position is half),
  so pushing the mod wheel up deepens the modulation.
- Amp Env/Gate switch: Gate replaces the amp envelope with a
  fast gate (full sustain while the key is held).
- Chorus: the Mode knob (4 steps) sets the chorus speed/depth
  and the Depth knob is the chorus amount (stereo). At Depth 0
  the chorus is dry. Names and wiring are Bristol's.
- Glide is polyphonic portamento. Master Tuning is +/-1
  semitone. Bend Depth scales the pitch wheel (max +/-2
  semitones at full depth).
- The on-screen keyboard is momentary: click a key to play it,
  release to stop. The bend wheel springs back to centre.
- Sustain pedal, pitch wheel and mod wheel (CC1) work from
  MIDI. CC123 = all notes off (release), CC120 = all sound off.
- There is no arpeggiator on the Bristol Polysix panel, so
  none is added here.

Memory
------
Bank buttons 1-8 and location buttons 1-8 address slots
11-18, 21-28, ... 88. Select bank + location, then click the
load button (top left of the Memory section) to recall, or the
save button (bottom left) to store the current panel. Empty
slots show "FRE" and change nothing, as in Bristol.
Bristol's factory memories for this panel (memory/poly/*.mem,
algorithm tag "poly") are seeded at slots 0, 11-14, 21-28 and
88, and the plugin starts on slot 11. Two files are odd and are
seeded exactly as Bristol would load them: poly0.mem is all
zeros (32 values, padded), and poly88.mem comes from a wider
panel layout (56 values; the first 33 are read). Saved slots
persist in the DAW project state.

Known deviations from Bristol
-----------------------------
- Output level normalization: Bristol's internal levels (x96
  oscillator merge, x48 noise merge) are absorbed into the
  port scaling; relative levels are preserved. The chorus dry
  factor (x1.5 at zero depth, dimensionD verbatim) is kept.
- The amp envelope knobs also set the MG envelope release in
  Bristol (a wiring quirk); kept.
- One Brighton window per process (inherited Bristol/JUCE
  limitation): opening a second instance shares the panel
  window machinery.
- Not yet field-verified in FL Studio.

Source
------
Full source is in the source/ folder (GPL, like Bristol).
Brighton panel and library code are verbatim from
bristol-0.60.11; only the platform layer (X11 -> JUCE) and the
voice glue are new.
