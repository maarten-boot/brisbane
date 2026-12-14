Bristol - Hammond B3
====================

A JUCE VST3 port of the Bristol 0.60.11 Hammond B3
emulation (Brighton GUI "hammondB3", dual-manual engine
bristolhammond.c: upper Hammond + lower/pedal B3). The
original Bristol/Brighton code is compiled verbatim; only
the platform layer (X11 window/events, engine socket) is
replaced by JUCE. Full source is included in this zip
(GPLv3, like Bristol itself; JUCE splash screen disabled).

Install
-------
Copy the "Bristol - Hammond B3.vst3" folder into your
VST3 plugin folder, e.g. C:\Program Files\Common Files\VST3\
on Windows, then rescan plugins in your DAW.

The panel
---------
The window is the real Brighton Hammond B3 panel
(765x400): lower drawbars left, upper drawbars right,
bass drawbars, Leslie/Reverb/VibraChorus/Bright and
Percussion rockers, volume knob and Leslie switches on
the left, upper and lower keyboards and the pedalboard
below. The upper left switch (above the Leslie fast/slow
switch) toggles between the keyboards and the Opts +
Memory panels, exactly as in Bristol.

Drawbars run 0-8. The VibraChorus rotary is V1 V2 V3
off C1 C2 C3 (0-6). Perc Soft selects the grooming
attack, Perc Slow the percussion decay. The Leslie
switch under the volume selects the high (up) or low
(down) speed/depth/phase knob set from the Opts panel.

Memories
--------
1000 slots, persisted in the DAW project state. Factory
slots 0-22 are Bristol's hammondB30.mem to
hammondB322.mem, seeded only when no slot is occupied
(your saved memories are never overwritten). The plugin
starts on slot 0, which sounds straight away. The first
12 keys of the upper manual load memories 0-11 and of
the lower manual 12-23 (drawbars only, as in Bristol);
the Memory panel digits + Load/Save cover all 1000
slots. Empty slots show FRE and change nothing. Host
MIDI program change also recalls a slot.

Playing
-------
MIDI channel 1 plays the upper manual, channel 2 the
lower manual and pedalboard (notes below 36 are pedals);
other channels play the upper manual. 32 voices per
manual, sustain pedal per manual, pitch wheel +/-2
semitones, modwheel offsets the Leslie speed, CC4 foot
pedal is organ gain (starts fully open), CC123/CC120
and panic on editor close. Panel keyboards are
momentary (release stops the note).

Faithful Bristol quirks (not bugs of the port):
  - The Opts dummy knobs and the extra bass drawbar
    positions are withdrawn/passthrough in Bristol and
    do nothing. They are NaN in Bristol's factory .mem
    files; they are seeded as 0 here (a NaN host
    parameter is not representable) - inaudible either
    way.
  - hammondB312.mem is short (70 of 77 values). Bristol
    leaves the missing tail at its previous values;
    here it is seeded 0, so slot 12 loads silent
    (volume 0) until you raise the volume.
  - The reverb rocker and the Reverb Feedback knob both
    write the same engine wet parameter; a memory load
    dispatches the rocker first, so the knob wins, as
    in Bristol.
  - Pedal drawbar 8' drives the second hammond bus
    (the 5 1/3 harmonic), as Bristol's pedal oscillator
    is wired; pedal sineform/click/damping are never
    sent by the panel and stay at their defaults.
  - bitmaps/hbuttons/rockerred.xpm is referenced by
    libbrighton as a default but does not exist in
    Bristol 0.60.11; the B3 panel has no such device,
    so it is never loaded and was not invented.

Source layout
-------------
brighton/   verbatim Bristol 0.60.11 libbrighton + libbvg +
            brightonHammondB3.c panel + headers
bitmaps/    verbatim Brighton XPM bitmaps (108)
voice/      bristolhammond.c dual-manual port (hammond.c,
            thesermon.c, hammondchorus.c, reverb.c,
            rotary.c)
Source/     JUCE processor/editor + Brighton platform layer
            (BrightonBackend.c replaces libbrightonX11,
            BrightonShim.c replaces the brighton.c app layer)
test/       native audit test (panel devices probed by
            mouse and measured in the DSP)
CMakeLists.txt, toolchain-mingw64.cmake
            build: cmake -B build -DBJ_BUILD_TESTS=ON for
            the native audit; Windows x64 VST3 via the
            llvm-mingw toolchain file. JUCE 7.0.12 is
            expected at ../JUCE (not included in the zip).

One Brighton window per process (Brighton globals): a
second instance's editor reuses the same panel.

One documented deviation from verbatim libbrighton:
brightonParamChange read devlocn[-1] for panel expose
events (undefined behaviour, heap-dependent - the Opts
panel intermittently never exposed). A one-line index
guard in brighton/libbrighton/brightonDevice.c fixes
that read; no Bristol logic changes.
