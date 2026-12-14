Bristol - Crumar Stratus (JUCE VST3)
====================================

The Crumar Stratus from Bristol 0.60.11, ported to a VST3
plugin for FL Studio / any VST3 host on Windows x64. The panel
is the real Brighton GUI (brightonStratus.c + libbrighton,
compiled verbatim; only the X11 platform layer is replaced by
JUCE). The sound is Bristol's two-engine Stratus design
(bristoltrilogy.c): a 6-voice synth section (two Bit One
oscillators with sync, trill, alternate/legato selection and
A/B/C/D glide, filter, ADSR, routing LFO) plus a 32-voice
organ/string divider section (trilogyosc organ 16'/8'/4'/2'
sliders and string section with harmonics, subharmonic and
its own envelope), each with pan and spatialisation, as in
Bristol.

Install
-------
Copy the "Bristol - Crumar Stratus.vst3" folder into your VST3
folder (usually C:\Program Files\Common Files\VST3) and rescan
plugins in your DAW.

Playing
-------
- Synth, Organ and String sections mix with the MIXER knobs
  (Synth, Organ; the string mix and string controls are host
  parameters, withdrawn on the Bristol panel exactly as in
  Brighton). Master volume and the organ/synth/string option
  knobs (pan, waveform, space, modulation, harmonics, tuning,
  filter type/tracking, env touch, organ click) are on the
  Options panel: click the red switch under the joystick to
  lift the cover, click again to close it. The Options panel
  is the circuit-board view from Bristol.
- The joystick (MOD panel) bends pitch left/right and sends
  modwheel up/down. Like Bristol, the modwheel works through
  the LFO buffer, so it needs LFO Depth up to bite.
- The panel keyboard plays with the mouse, momentary
  (note stops when you release). Sustain pedal, pitch
  wheel (+-2 semitones), CC1 modwheel, CC120/CC123 and
  panic on editor close all work.
- Factory sound stratus11.mem (slot 11) loads at startup,
  as in Bristol. It is a quiet, dark synth preset in the
  original data; slots 12-14 are the other factory sounds.

Memory
------
1000 slots, persisted in your DAW project state.
- Programmer buttons 1-8 select a location in the current
  bank; double-click LOAD to recall it, double-click SAVE to
  store the current panel there. BANK + a digit selects the
  bank (factory sounds are bank 1, locations 1-4 = slots
  11-14). MEM search up/down finds occupied locations, FIND
  finds a free one.
- Send a MIDI program change to choose a location (0-127)
  and recall it. Empty locations are FRE: recalling one
  changes nothing.
- Saving over factory slots is allowed; they are only
  re-seeded when no slot is occupied.
- The MIDI buttons change the displayed MIDI channel
  (display only in the plugin; the host channel is used).

Known Bristol quirks (kept faithful)
-----------------------------------
- One Brighton panel window per DAW process (Brighton
  globals): a second instance shares the same panel.
- The VCF Pedal knob and expression (CC11) do nothing: in
  bristoltrilogy.c the pedal value is added to a buffer that
  is immediately overwritten by the LFO merge.
- String Waveform does nothing: the string oscillator uses
  the BLO ramp (selector 1), so the waveform knob rebuilds a
  table that is never played.
- Organ/string phase separation needs Bristol's detune NRP,
  which the Stratus panel never sends, so the Space knobs
  only act together with Organ/String Mod.
- Glide Speed works backwards in Bristol (higher knob =
  longer glide); kept as written.
- Bristol 0.60.11 references a stratuslogo.xpm blueprint
  that it does not ship; the panel renders without it,
  exactly as standalone Bristol. No bitmap was invented.
- Twelve withdrawn dummy devices (35-46) exist in the
  Bristol memory map and are inert host parameters.
- Output level is normalised to plugin scale (Bristol's
  master volume value*128 is taken as a 0..1 gain at the
  output merges); relative synth/organ/string balance is
  Bristol's.

Source
------
Full source is in the source/ folder (GPLv3, like Bristol).
Brighton panel/libbrighton code is Bristol 0.60.11 verbatim;
only the platform layer (Source/BrightonBackend.c,
Source/BrightonShim.c) and the JUCE processor/editor/voice
are new. Build with CMake + JUCE (see CMakeLists.txt; the
Windows build uses the llvm-mingw toolchain file). The
device-by-device native audit is test/stratus_audit_test.cpp
(145 checks, all passing at packaging time).
