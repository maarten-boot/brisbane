Bristol - Vox Continental
=========================

A JUCE VST3 port of the Bristol 0.60.11 Vox Continental
emulation (Brighton GUI "vox", engine bristolvox.c). The
original Bristol/Brighton code is compiled verbatim; only the
platform layer (X11 window/events, engine socket) is replaced
by JUCE. Full source is included in this zip (GPLv3, like
Bristol itself; JUCE splash screen disabled).

Install
-------
Copy the "Bristol - Vox Continental.vst3" folder into your
VST3 plugin folder, e.g. C:\Program Files\Common Files\VST3\
on Windows, then rescan plugins in your DAW.

The panel
---------
The window is the real Brighton Vox panel (550x250): red
leather top, drawbars bottom-left, 48-key keyboard
(transpose 36, so the leftmost key is MIDI note 36).

Drawbars (bottom-left, levels 0-8): 16', 8', 4', IV
(composite), Sine (flute level) and Ramp (reed level), as in
Bristol's vox.c wavetable. Faithful Bristol pitch: the 16'
drawbar sounds at concert pitch, 8' one octave up, 4' two
octaves up.

Two rockers sit under the drawbars:
  - OPT (left) shows/hides the Opts and Mem panels under
    the leather top;
  - VIB (right) switches the vibrato (vibrachorus) on/off.
Flip OPT to reach:
  - Opts panel: VOL, SPEED and DEPTH knobs (volume,
    vibrato speed/depth), plus a rocker labelled VIBRA
    that Bristol's dispatch actually routes to the
    oscillator waveform form (phase-distortion sine flute
    / triangle flute, vox.c param 5) - kept verbatim;
  - Mem panel: memory digits, Load, Save, memory up/down
    search, MIDI channel up/down, and the PROG/FRE display.
    Empty slots show FRE and change nothing, as in Bristol.

Memories
--------
1000 slots, persisted in the DAW project state. Factory
slots 0-3 are Bristol's vox0.mem to vox3.mem, seeded only
when no slot is occupied (your saved memories are never
overwritten). The plugin starts on slot 0, which sounds
straight away. Host MIDI program change also recalls a slot
(empty slot = nothing changes).

Playing
-------
32-voice polyphonic organ, mono output to both channels
(Bristol leftbuf), sustain pedal, pitch wheel +/-2
semitones, CC123/CC120 and panic on editor close. The panel
keyboard is momentary (release stops the note).

Faithful Bristol quirks (not bugs of the port):
  - Notes below MIDI 36 are silent: Bristol routes them to
    a bass oscillator that no panel control ever feeds, so
    its wavetable stays empty.
  - Velocity does not affect loudness (Bristol's vox
    operate ignores it); use the Volume knob.
  - Key-off cuts at the quietest sample instead of a
    release envelope, as in Bristol.
  - bitmaps/hbuttons/rockerred.xpm is referenced by
    libbrighton as a default but does not exist in Bristol
    0.60.11; the Vox panel has no such device, so it is
    never loaded and was not invented.

Source layout
-------------
brighton/   verbatim Bristol 0.60.11 libbrighton + libbvg +
            brightonVox.c panel + headers
bitmaps/    verbatim Brighton XPM bitmaps (97)
voice/      bristolvox.c / vox.c / vibrachorus.c port
Source/     JUCE processor/editor + Brighton platform layer
            (BrightonBackend.c replaces libbrightonX11,
            BrightonShim.c replaces the brighton.c app layer)
test/       native audit test (every panel device probed by
            mouse and measured in the DSP)
CMakeLists.txt, toolchain-mingw64.cmake
            build: cmake -B build -DBJ_BUILD_TESTS=ON for
            the native audit; Windows x64 VST3 via the
            llvm-mingw toolchain file. JUCE 7.0.12 is
            expected at ../JUCE (not included in the zip).

One Brighton window per process (Brighton globals): a second
instance's editor reuses the same panel.
