Bristol - Rhodes Bass Piano
===========================

A JUCE VST3 port of the Bristol 0.60.11 Rhodes Bass Piano
emulation (Brighton GUI "rhodesbass", brightonRhodesBass.c).
The original Bristol/Brighton code is compiled verbatim; only
the platform layer (X11 window/events, engine socket) is
replaced by JUCE. Full source is included in this zip
(GPLv3, like Bristol itself; JUCE splash screen disabled).

Install
-------
Copy the "Bristol - Rhodes Bass Piano.vst3" folder into your
VST3 plugin folder, e.g. C:\Program Files\Common Files\VST3\
on Windows, then rescan plugins in your DAW.

The engine (important Bristol quirk)
-----------------------------------
brightonRhodesBass.c rBassInit() sets synth->synthtype = 3
(BRISTOL_DX) before connecting, so the Bass Piano does NOT
run the Rhodes engine (bristolRhodesInit, synthtype 8) - it
runs the plain DX engine (bristolDXInit in bristoldx.c):
6 DX operators, no dimensionD chorus effect. That is exactly
what this port does: same DX operator core, same 8 factory
programmes, no chorus. Programme load also sends no pitch
(126/99) or glide (126/100) values, unlike the Stage 73, so
the engine defaults stand (pitch wheel +/-2 semitones).

The panel
---------
The window is the real Brighton Rhodes Bass panel (290x200):
Rhodes picture on top, Bass / Volume knobs under it, 2-octave
keyboard below (transpose 48, so the leftmost key is MIDI
note 48).

Faithful Bristol quirk: the panel-switch rocker is commented
out in brightonRhodesBass.c, so the Opts panel (8 programme
buttons) and the Mem panel stay withdrawn forever - there is
no way to reveal them from the panel, in Bristol or here.
The 8 programmes (the Bristol factory DX programmes
rhodes1000..1007.mem, all algorithm 3: two 3-operator FM
stacks) are selected through the host parameters
"Programme 1".."Programme 8" (DAW automation / generic
editor) or by recalling a memory slot that has one selected.
dispatch[10] (rBassPanelSwitch) is likewise unreachable.

Knobs on the main panel:
  - Bass is Bristol's CC1 sender (rBassBoost): it drives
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
    Volume is device 9,
    outside ACTIVE_DEVS=9, so it is NOT stored in memory
    slots (Bristol quirk, same shape as the Stage 73 Chorus
    knob).

Memories
--------
1000 panel slots (9 devices each: 8 programme buttons +
Bass), persisted in the DAW project state. Bristol ships no
panel memories for Rhodes Bass, so slot 0 is seeded with the
sounding startup panel (programme 1, Bass 0.5) and the rest
start empty; your saved memories are never overwritten. The
plugin starts on programme 1 and sounds straight away. Host
MIDI program change recalls a slot (empty slot = nothing
changes, FREE in Bristol terms).

Playing
-------
32-voice polyphonic, stereo output (carrier pans from the
programme; no chorus), velocity tracking per operator,
sustain pedal, pitch wheel +/-2 semitones, CC123/CC120 and
panic on editor close. The panel keyboard is momentary
(release stops the note).

Faithful Bristol quirks (not bugs of the port):
  - Opts/Mem panels withdrawn, no panel switch (see above).
  - bitmaps/blueprints/rhodes.xpm (Mods blueprint labels)
    does not exist in Bristol 0.60.11; that overlay is
    absent exactly as in Bristol. The Rhodes picture
    (bitmaps/images/rhodes.xpm) is shipped.
  - Programme memories are DX memories (algo "dx") loaded
    with BRISTOL_FORCE; values above 1.0 in them clamp
    to 1.0, as Bristol's adjusted-value clamp does. The
    algorithm selector loop in rBassProgramme has no break
    (last nonzero wins); all 8 programmes select algo 3.
  - Most programmes set carrier transpose 1 (0.5x), so
    e.g. programme 1 sounds an octave below the played
    note, as in Bristol.
  - rBassProgramme has no MEM_LOADING early return (the
    Stage 73 does), so a memory load that selects a
    programme button also loads that DX programme.

Source layout
-------------
brighton/   verbatim Bristol 0.60.11 libbrighton + libbvg +
            brightonRhodesBass.c panel + headers
bitmaps/    verbatim Brighton XPM bitmaps (95)
voice/      bristoldx.c DX port (dxop.c operators, no chorus)
            + decoded rhodes1000..1007.mem programmes
Source/     JUCE processor/editor + Brighton platform layer
            (BrightonBackend.c replaces libbrightonX11,
            BrightonShim.c replaces the brighton.c app layer,
            including the generic 17-device memory panel
            brightonRhodesBass.c externs, verbatim from
            brightonVox.c)
test/       native audit test (every panel device probed by
            mouse and measured in the DSP; Opts/Mem are
            exposed in the audit only, via the same
            BRIGHTON_EXPOSE event rBassPanelSwitch sends,
            then withdrawn again)
CMakeLists.txt, toolchain-mingw64.cmake
            build: cmake -B build -DBJ_BUILD_TESTS=ON for
            the native audit; Windows x64 VST3 via the
            llvm-mingw toolchain file. JUCE 7.0.12 is
            expected at ../JUCE (not included in the zip).

One Brighton window per process (Brighton globals): a second
instance's editor reuses the same panel.
