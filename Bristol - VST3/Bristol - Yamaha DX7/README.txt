Bristol - Yamaha DX7
====================

A JUCE VST3 port of the Bristol 0.60.11 DX emulation
(Brighton GUI "dx", engine bristolDXInit in bristoldx.c:
6 DX FM operators, all 24 DXalgoN algorithms). The
original Bristol/Brighton code is compiled verbatim; only
the platform layer (X11 window/events, engine socket) is
replaced by JUCE. Full source is included in this zip
(GPLv3, like Bristol itself; JUCE splash screen disabled).

Install
-------
Copy the "Bristol - Yamaha DX7.vst3" folder into your
VST3 plugin folder, e.g. C:\Program Files\Common Files\VST3\
on Windows, then rescan plugins in your DAW.

The panel
---------
The window is the real Brighton DX panel (820x300): six
operator panels on top, the algorithm panel bottom left,
the memory panel bottom right, a 6-octave keyboard below
(transpose 36, so the leftmost key is MIDI note 36) and
mod wheel / pitch bend on the left.

Each operator panel has: input gain, tune, transpose
(0.25x..8x in octaves), output gain, LFO button (operator
runs at a low fixed rate set by the mod wheel instead of
tracking the keyboard), attack / decay / sustain /
release, touch (velocity tracking), pan, IGC button
(mod wheel scales the input gain), OGC button (mod wheel
scales the output gain), and the extra envelope stage
L1 / attack2 / L2 (L1 at zero = plain ADSR, as in
Bristol).

The algorithm panel has 24 algorithm buttons (the
algorithm diagram picture updates), pitch-range, glide
and volume knobs, and a tune button that recentres all
six tune knobs. Pitch wheel range is the pitch-range
knob x 24 semitones; it is zero in most factory
programmes, so the wheel does nothing until you turn it
up, exactly as in Bristol. The mod wheel (panel or host
CC1) drives the IGC/OGC operators and the LFO rate.

Memories
--------
1000 panel slots (149 devices each), persisted in the DAW
project state. The 41 Bristol factory programmes
(memory/dx/dx<N>.mem) are seeded at their shipped
locations (0-5, 10-12, 40-46, 50-52, 60, 70, 90, 100,
110, 123, 130, 160, 161, 170, 180, 220-222, 230, 231,
240, 241, 500-503); your saved memories are never
overwritten. The plugin starts on dx0 (algorithm 22) and
sounds straight away. Type a location with the memory
digits, then Load or Save; the up/down buttons seek the
next occupied slot. Empty slots show FRE and change
nothing, as in Bristol. Host MIDI program change also
recalls a slot. Bristol DX has no .syx loading; panel
memories only.

Playing
-------
32-voice polyphonic, stereo (carriers panned per
operator), velocity tracking per operator, sustain
pedal, CC123/CC120 and panic on editor close. The panel
keyboard is momentary (release stops the note).

Faithful Bristol quirks (not bugs of the port):
  - Algorithm 13 merges a buffer no operator writes in
    that routing, so it is silent from a fresh start, as
    in Bristol. Algorithm 14 sends its carriers to the
    right channel only (left merges the same unwritten
    buffer).
  - The release and pan knobs of each operator overlap
    the next panel, and the volume knob overlaps the
    panel edge, as drawn by Bristol; drag their visible
    part.
  - Spare/picture device values in the factory memories
    are junk floats as shipped; they are stored verbatim
    and never dispatched.
  - Values above 1.0 in memories (button 1.01) clamp the
    same way Bristol's adjusted-value clamp does.

Source layout
-------------
brighton/   verbatim Bristol 0.60.11 libbrighton + libbvg +
            brightonDX.c panel + headers
bitmaps/    verbatim Brighton XPM bitmaps (139)
voice/      bristoldx.c DX / dxop.c port + decoded
            dx<N>.mem factory programmes
Source/     JUCE processor/editor + Brighton platform layer
            (BrightonBackend.c replaces libbrightonX11,
            BrightonShim.c replaces the brighton.c app layer)
test/       native audit test (every panel device probed by
            mouse, all algorithms and factory programmes
            measured in the DSP)
CMakeLists.txt, toolchain-mingw64.cmake
            build: cmake -B build -DBJ_BUILD_TESTS=ON for
            the native audit; Windows x64 VST3 via the
            llvm-mingw toolchain file. JUCE 7.0.12 is
            expected at ../JUCE (not included in the zip).

One Brighton window per process (Brighton globals): a second
instance's editor reuses the same panel.
