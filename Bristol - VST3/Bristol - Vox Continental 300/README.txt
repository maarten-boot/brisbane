Bristol - Vox Continental 300
==============================

A JUCE VST3 port of the Bristol 0.60.11 Vox Continental
dual-manual emulation (Brighton GUI "voxM2", engines
bristolVoxInit lower + bristolVoxM2Init upper in
bristolvox.c). The original Bristol/Brighton code is
compiled verbatim; only the platform layer (X11
window/events, engine socket) is replaced by JUCE. Full
source is included in this zip (GPLv3, like Bristol
itself; JUCE splash screen disabled).

Install
-------
Copy the "Bristol - Vox Continental 300.vst3" folder into
your VST3 plugin folder, e.g.
C:\Program Files\Common Files\VST3\ on Windows, then
rescan plugins in your DAW.

Playing: two manuals, two MIDI channels
---------------------------------------
Like Bristol, the manuals are two engines on consecutive
MIDI channels:
  - Channel 1: lower manual. Notes below 36 play the bass
    oscillator (Bass Flute/Reed drawbars, bass harmonics
    rocker); notes 36 and up play the lower drawbars.
  - Channel 2: upper manual with the percussive section.
Other channels do not play notes (program change recalls
a memory on any channel). In FL Studio, set the channel's
MIDI channel / use two MIDI Out channels to play both
manuals. 32 voices per manual, sustain pedal and pitch
wheel (+/-2 semitones) per manual, CC123/CC120, panic on
editor close. Panel keyboards and pedalboard are momentary
(release stops the note): lower keyboard starts at MIDI
36, upper at 48, pedalboard plays 24..35.

The panel
---------
The window is the real Brighton VoxM2 panel (520x310).
Drawbars row (left to right): 6 memory preset buttons +
save button, Bass Flute/Reed, Lower 8'/4'/2'/IV/Flute/
Reed, Upper 16'/8'/4'/II/III/Flute/Reed, Perc-I, Perc-II,
Perc-L (long), Perc-S (soft). Faithful Bristol pitch: the
first drawbar of each manual (Lower 8', Upper 16') sounds
at concert pitch, the next one octave up, etc.

Left of the upper keyboard: bass harmonics rocker, bass
sustain knob, vibrato rocker, and the panel-switch rocker
that shows/hides the Variables row under the leather top:
Volume, vibrato Speed/Depth, vibra-chorus rocker, and the
four percussive knobs (decay short/long, gain soft/loud).
In Bristol those knobs dispatch to the DCA and do nothing
by themselves; toggling Perc-L/Perc-S loads the selected
decay/4 / gain into the percussive envelope.

Perc-I routes the Upper 4' group through the percussive
envelope, Perc-II the Upper II group; while either is on,
Bristol forces that group to full level 8. The percussive
envelope is global: it triggers on the first upper note
and does not retrigger while upper notes are held.

Memories
--------
1000 slots, persisted in the DAW project state. Factory
slots 0-5 are Bristol's voxM20.mem to voxM25.mem, seeded
only when no slot is occupied (your saved memories are
never overwritten). The plugin starts on slot 0, which
sounds on both manuals straight away. Panel preset buttons
load slots 0-5; double-click the save button to save the
current panel into the selected slot. Host MIDI program
change also recalls a slot (empty slot = nothing changes).

Faithful Bristol quirks (not bugs of the port):
  - Manual velocity does not affect loudness; bass notes
    do respond to velocity through the bass envelope.
  - Lower key-off cuts at the quietest sample instead of a
    release envelope, so the bass sustain knob's release
    is effectively not heard (Bristol: "not quite
    implemented"). Upper key-off cuts immediately.
  - Percussive decay/gain addressing in Bristol is
    order-dependent and reproduced statefully: Perc-L
    toggle writes decay = selected/4, Perc-S toggle writes
    gain = selected, the Variables perc knobs write to the
    DCA (ignored), and moving Volume overwrites the perc
    decay register with the volume value. A memory load
    therefore ends with decay = volume.
  - The three withdrawn reverb knobs and three dummy
    devices in Bristol's memory layout have no engine
    function (no reverb is created); kept as parameters
    for memory compatibility, they change nothing.
  - bitmaps/hbuttons/rockerred.xpm is referenced by
    libbrighton as a default but does not exist in Bristol
    0.60.11; the VoxM2 panel has no such device, so it is
    never loaded and was not invented.

Source layout
-------------
brighton/   verbatim Bristol 0.60.11 libbrighton + libbvg +
            brightonVoxM2.c panel + headers
bitmaps/    verbatim Brighton XPM bitmaps (97)
voice/      bristolvox.c / vox.c / envelope.c /
            vibrachorus.c port
Source/     JUCE processor/editor + Brighton platform layer
            (BrightonBackend.c replaces libbrightonX11,
            BrightonShim.c replaces the brighton.c app layer)
test/       native audit test (every panel device)
