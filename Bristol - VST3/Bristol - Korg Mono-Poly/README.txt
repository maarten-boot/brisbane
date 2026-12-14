Bristol - Korg Mono-Poly (JUCE VST3)
====================================

The Bristol/Brighton emulation of the Korg Mono/Poly, wrapped as a
Windows x64 VST3 plugin. The panel is the real Brighton panel
(brightonPoly.c, verbatim) with its original bitmaps; the sound
engine follows Bristol's bristolpoly.c: four oscillators through
one filter and two envelopes, with Mono / Poly / Share key
assignment, Hold chord loading and the oscillator arpeggiator.

Note on the name: the real synth is "Mono/Poly", but a slash in
the plugin/bundle name would break the .vst3 folder path, so the
plugin is named "Bristol - Korg Mono-Poly".

Install
-------
Copy the "Bristol - Korg Mono-Poly.vst3" folder into your VST3
folder, e.g. C:\Program Files\Common Files\VST3\, then rescan
plugins in your DAW. It appears as "Bristol - Korg Mono-Poly"
by RetromelonToyz. No other files are needed; the runtime is
static.

Playing it
----------
- MONO: all four oscillators play the note in unison (Detune
  spreads them). POLY: one oscillator per note, up to 4 notes.
  SHARE: 1 note = unison, 2 notes = oscillator pairs,
  3-4 notes = one oscillator each.
- HOLD: the first four notes load the four oscillators as a
  chord. In Poly/Share the arpeggiator then steps through the
  oscillators (Arpeggiator switch: Down / Up-Down / Up, rate =
  MG2 knob). Extra notes transpose the chord (Mono/Share) or
  rotate one oscillator (Poly). Turning Hold off clears the
  chord.
- EFFECTS (X-Mod / Sync): turning Effects on forces Mono mode,
  exactly like Bristol. Single: Osc1 modulates Osc2/3/4.
  Double: Osc1->Osc2 and Osc3->Osc4. Mod source switch chooses
  envelope-to-frequency or not; Freq-Mod is the amount.
- DAMP switch is inverted in Bristol and kept that way: switch
  OFF = damp active (a released Poly oscillator keeps sounding),
  switch ON = oscillator freed on note-off.
- TRIGGER: Multi retriggers the envelopes on every note/arp
  step; Single only on the first.
- Wheels: Bend and MG1 wheels with destination switches
  (VCF / Pitch / VCO). The bend wheel springs back to centre
  when released, like the real panel.
- The on-screen keyboard is momentary: click a key to play it,
  release to stop. The Octave switch transposes the panel
  keyboard only, not MIDI input.
- Sustain pedal, pitch wheel and mod wheel (CC1) work from
  MIDI. CC123 = all notes off (release), CC120 = all sound off.

Memory
------
Bank buttons 1-7 and location buttons 1-7 address slots
11-17, 21-27, ... 77. Select bank + location, then click the
load button (bottom left of the Memory section) to recall, or
the save button (top left) to store the current panel. Empty
slots show "FRE" and change nothing, as in Bristol.
Bristol ships exactly one loadable factory memory for this
panel, slot 11, and the plugin starts on it. (The old
memory/poly/*.mem files carry a different algorithm tag and
Bristol itself rejects them for this panel, so they are not
seeded.) Saved slots persist in the DAW project state.

Known deviations from Bristol
-----------------------------
- Plugin/bundle name uses "Mono-Poly" instead of "Mono/Poly"
  (filesystem path safety, see above).
- MG2 velocity sensitivity (a Bristol init constant) is not
  ported; the ported LFO has no velocity input.
- Arpeggiator timing counts 512-sample segments (Bristol's
  default segment; the original is driver-dependent).
- Output level normalization: Bristol's internal x192 filter
  drive is absorbed into the port scaling; relative oscillator
  levels are preserved.
- One Brighton window per process (inherited Bristol/JUCE
  limitation): opening a second instance shares the panel
  window machinery.
- Field-tested good in FL Studio by Jonathan (half-bundle
  test, 2026-12-12).

Source
------
Full source is in the source/ folder (GPL, like Bristol).
Brighton panel and library code are verbatim from
bristol-0.60.11; only the platform layer (X11 -> JUCE) and the
voice glue are new. 96 Brighton XPM bitmaps are embedded and
extracted when the editor opens (one file is renamed in the
source tree to avoid an embedded-resource name collision:
hbuttons/rockerred-hbutton.xpm extracts as
hbuttons/rockerred.xpm; Bristol ships no hbuttons/ folder, so
it is the buttons/rockerred.xpm copy).

Revision F (2026-12-13)
-----------------------
Added the missing hbuttons rocker bitmap (96 total, extraction
96/96): embedded as hbuttons/rockerred-hbutton.xpm (symbol
rockerredhbutton_xpm), extracts as bitmaps/hbuttons/rockerred.xpm,
the path libbrighton's createHButton default reads. Rebuilt
Windows x64 VST3, native audit re-run ALL PASS (125 checks),
validator 46/47.
