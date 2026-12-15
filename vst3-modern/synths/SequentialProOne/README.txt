Bristol - Sequential Pro-One — JUCE VST3
========================================

The real Brighton Pro-One panel (Bristol 0.60.11) running inside a
JUCE VST3 plugin for FL Studio on Windows x64. This is Brighton
itself, not a redrawn lookalike: the panel definitions, device
rendering, bitmaps, keyboard and mod wheels are Brighton's own
code, and the voice follows Bristol's Pro-One engine
(bristolprophet1.c).

INSTALL
-------
1. Copy the "Bristol - Sequential Pro-One.vst3" folder to
   C:\Program Files\Common Files\VST3\
   (Windows will ask for admin permission — that's normal.)
2. In FL Studio: Options > Manage plugins > "Find installed
   plugins" (rescan). "Bristol - Sequential Pro-One" appears as a
   synth/instrument.
3. Add it to a channel and play. The Brighton keyboard and knobs
   work with the mouse; MIDI notes from FL Studio play it too.

THE SYNTH
---------
Monophonic, like the real thing: last note wins, glide between
notes (Glide knob; Auto = no glide on the first note), Metro
retriggers the envelopes on legato note changes. Pitch bend is
+/-2 semitones. The mod section works like Bristol: filter env,
osc B and LFO sources go to the direct bus or the mod-wheel bus
(the small wheel switches), and the five destination sliders pick
direct / off / wheel for osc A/B frequency, osc A/B pulse width
and filter. Env Amt only reaches the filter through the Mod
Filter destination slider.

Sequencer / arpeggiator (Bristol behaviour):
- Rec/Play on: play notes (panel keyboard or MIDI) to record a
  sequence (up to 256 notes). Rec/Play off, then SEQ 1/2 on:
  the sequence plays, rate from the LFO Rate knob.
- Up/Down slider: centre = arpeggiator off, up = arpeggiate up,
  down = up/down, over 3 octaves, rate from the LFO Rate knob.
- Repeat retriggers the amp envelope from the LFO. Drone holds
  the gate open on the last note.

Bristol quirks kept as-is:
- Metro also switches Drone on (a missing break in Bristol's
  pro1Controller — Metro falls through to Drone).
- Osc B Keyboard off fixes osc B at a very low pitch (it becomes
  a modulation source); Osc B LFO drops it two octaves.
- With no LFO wave switch on, the LFO is a sine; switches sum
  the triangle/square/ramp tables, as in Bristol.
- Tune is +/-1 semitone, osc Fine knobs are +/-7 semitones.

MEMORY
------
The bottom row works like Bristol: the 8 numbered buttons pick a
location in the current bank, Load loads it, Save saves it, Bank
lets you type a two-digit bank (Bank, then two location buttons),
and the arrow buttons walk through occupied slots / find a free
one. The display shows PROGRAM or FREE MEM. Bristol's factory
presets are already in there (slots 11-18 and 21-27 as shipped
in Bristol; slot 11 is the startup sound). A sequence recorded
with Rec/Play is saved with the slot when you press Save. Your
saved slots and sequences are stored inside your FL Studio
project.

WHAT IS REAL BRIGHTON / BRISTOL CODE
------------------------------------
- brighton/panel/brightonProOne.c — Pro-One panel + dispatch,
  verbatim.
- brighton/libbrighton/*.c, brighton/libbvg/bvg.c — Brighton
  device rendering, verbatim.
- bitmaps/ — 99 real Brighton XPM bitmaps, embedded and extracted
  to a temp folder when the editor opens. (images/pro1.xpm is
  stored as pro1logo.xpm in the source so it does not collide
  with blueprints/pro1.xpm in the embedded data; it is extracted
  back to its real path.)
- voice/ — Pro-One voice port aligned to bristolprophet1.c,
  defaults from Bristol factory memory pro111.mem.

WHAT IS NEW (platform layer only)
---------------------------------
- Source/BrightonBackend.c — replaces libbrightonX11, draws into a
  framebuffer the JUCE editor paints, injects mouse events.
- Source/BrightonShim.c — replaces the brighton.c app layer;
  memory slots persisted in host state; panel messages forwarded
  to the processor; sequencer state lives in the processor (the
  in-process engine).
- Source/PluginProcessor.* / PluginEditor.* — JUCE plugin shell,
  mono voice allocation, sequencer/arpeggiator, parameter mapping
  from Brighton's own dispatch table.

Known limitation: one Brighton window per process (Brighton
globals), so a second instance's editor reuses the same panel.

License: GPLv3 (Bristol/Brighton are GPL; full source in this zip).
