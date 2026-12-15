Bristol - Rhodes Stage 73
=========================

A JUCE VST3 port of the Bristol 0.60.11 Rhodes emulation
(Brighton GUI "rhodes", engine bristolRhodesInit in
bristoldx.c: 6 DX operators + dimensionD chorus). The
original Bristol/Brighton code is compiled verbatim; only
the platform layer (X11 window/events, engine socket) is
replaced by JUCE. Full source is included in this zip
(GPLv3, like Bristol itself; JUCE splash screen disabled).

Install
-------
Copy the "Bristol - Rhodes Stage 73.vst3" folder into your
VST3 plugin folder, e.g. C:\Program Files\Common Files\VST3\
on Windows, then rescan plugins in your DAW.

The panel
---------
The window is the real Brighton Rhodes panel (750x250):
Rhodes picture on top, Bass / Volume / Chorus knobs and a
panel-switch rocker under it, 73-key keyboard below
(transpose 36, so the leftmost key is MIDI note 36).

Flip the rocker (left of the knobs) to reveal:
  - Opts panel: 8 programme buttons (the Bristol factory
    DX programmes rhodes1000..1007.mem, all algorithm 3:
    two 3-operator FM stacks) and 4 chorus knobs
    (speed / depth / scan / gain, dimensionD parameters);
  - Mem panel: memory digits, Load, Save, memory up/down
    search, MIDI channel up/down, and the PROG/FREE
    display. Empty slots show FREE and change nothing,
    as in Bristol.

Knobs on the main panel:
  - Bass is Bristol's CC1 sender (rhodesBoost): it drives
    contcontroller[1], which would scale the input gain of
    operators with the IGC flag and the LFO input of
    non-key-tracking operators - but no factory programme
    sets those flags, so Bass has no audible effect with
    the factory programmes, exactly as in Bristol. Host
    MIDI CC1 writes the same state. Startup value 0.5 is
    Bristol's initial contcontroller[1].
  - Volume is the DX global volume. Selecting a programme
    sends full engine volume without moving the knob, as
    in Bristol; moving the knob writes engine volume.
  - Chorus sets chorus speed and gain together
    (rhodesChorus dispatch), same as the Opts knobs.

Memories
--------
1000 panel slots (15 devices each; the Chorus knob is not
stored - Bristol ACTIVE_DEVS quirk), persisted in the DAW
project state. Bristol ships no panel memories for Rhodes,
so slot 0 is seeded with the sounding startup panel
(programme 1) and the rest start empty; your saved
memories are never overwritten. The plugin starts on
programme 1 and sounds straight away. Host MIDI program
change also recalls a slot (empty slot = nothing changes).

Playing
-------
32-voice polyphonic, stereo chorus output (chorus input
is the left channel, as in Bristol's effect routing),
velocity tracking per operator, sustain pedal, CC123/
CC120 and panic on editor
close. The panel keyboard is momentary (release stops
the note).

Faithful Bristol quirks (not bugs of the port):
  - bitmaps/blueprints/rhodes.xpm (Mods blueprint labels)
    does not exist in Bristol 0.60.11; that overlay is
    absent exactly as in Bristol. The Rhodes picture
    (bitmaps/images/rhodes.xpm) is shipped.
  - Programme memories are DX memories (algo "dx") loaded
    with BRISTOL_FORCE; values above 1.0 in them clamp
    to 1.0, as Bristol's adjusted-value clamp does.
  - Most programmes set carrier transpose 1 (0.5x), so
    e.g. programme 1 sounds an octave below the played
    note, as in Bristol.
  - The pitch wheel does nothing: rhodesProgramme sends
    126/99 = 0 on every programme load, setting
    midi_pitch = 0 in Bristol. Glide is likewise 0.
  - A panel memory load moves the programme buttons but
    does not load a programme (rhodesProgramme returns
    early under MEM_LOADING in Bristol).
  - Chorus parameters are set directly as float values
    (DXGlobalController bypasses dimensionD param()
    conversion), so chorus speed is the raw knob value
    stepping the sine scan table.

Source layout
-------------
brighton/   verbatim Bristol 0.60.11 libbrighton + libbvg +
            brightonRhodes.c panel + headers
bitmaps/    verbatim Brighton XPM bitmaps (100)
voice/      bristoldx.c Rhodes / dxop.c / dimensionD.c port
            + decoded rhodes1000..1007.mem programmes
Source/     JUCE processor/editor + Brighton platform layer
            (BrightonBackend.c replaces libbrightonX11,
            BrightonShim.c replaces the brighton.c app layer,
            including the generic 17-device memory panel
            brightonRhodes.c externs, verbatim from
            brightonVox.c)
test/       native audit test (every panel device probed by
            mouse and measured in the DSP)
CMakeLists.txt, toolchain-mingw64.cmake
            build: cmake -B build -DBJ_BUILD_TESTS=ON for
            the native audit; Windows x64 VST3 via the
            llvm-mingw toolchain file. JUCE 7.0.12 is
            expected at ../JUCE (not included in the zip).

One Brighton window per process (Brighton globals): a second
instance's editor reuses the same panel.
