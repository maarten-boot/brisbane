Bristol - SID
=============

A JUCE VST3 port of the Bristol 0.60.11 SID emulation
(Brighton GUI "sidney", engine bristolSidInit in
bristolsid1.c driving two emulated SID chips from
libbristolic/sid.c: one audio chip with 3 voices, one
modulation chip for the LFO and mod envelope). The
original Bristol/Brighton code is compiled verbatim
(panel, libbrighton, and the SID chip emulator itself);
only the platform layer (X11 window/events, engine
socket) is replaced by JUCE. Full source is included in
this zip (GPLv3, like Bristol itself; JUCE splash screen
disabled).

Install
-------
Copy the "Bristol - SID.vst3" folder into your VST3
plugin folder, e.g. C:\Program Files\Common Files\VST3\
on Windows, then rescan plugins in your DAW.

The panel
---------
The window is the real Brighton SID panel (1000x330):
three voice sections and the filter on top, key mode /
LFO / mod envelope / arpeggiator / memories below, a
5-octave keyboard at the bottom (transpose 24, so the
leftmost key is MIDI note 24) and the mod wheel with its
select buttons on the left.

Each voice has noise/triangle/ramp/square waveform
buttons (they combine, as on the chip; VCF-Multi mixes
them instead of AND-ing), PW, tune (+-1 semitone),
transpose (0..24 semitones), glide, ring mod, sync, mute
and filter routing, plus attack/decay/sustain/release
sliders (0..15 chip rates). Voice 1 ring-modulates and
syncs from voice 3, voice 2 from voice 1, voice 3 from
voice 2, as on the SID. V1/V2 Mute is the chip TEST bit;
V3 Mute is the 3-OFF bit.

The filter is the SID multimode filter: HP/BP/LP buttons
(combinable), cutoff, resonance (0..15), Mix (Oberheim
feedforward amount), LPF24 (steeper lowpass) and Multi.
Only voices with their Filt button lit go through it.
MasterVolume is the chip volume register (0..15).

Key modes: Mono (all 3 voices on the last note), Poly1
(3 notes, all voices ganged to the same settings),
Poly2 (3 notes, each voice its own sound), Arpeg1
(notes from 52 up arpeggiate on voice 2 while lower
notes play duophonically on voices 1+3) and Arpeg2
(the mirror image). Arpeg-Rate/Trig/Scan control the
arpeggiator (retrig and waveform scanning).

The LFO is the mod chip's voice 3: rate (0.1..10 Hz),
depth, waveform buttons (noise = sample & hold,
triangle, ramp, square - the four buttons the panel
labels ???1..4) and routing buttons to PW, FM (pitch)
per voice and to the filter. The mod envelope is the
mod chip's voice-3 ADSR with its own routing buttons
and gain. Touch buttons make velocity scale the LFO
rate, LFO depth or mod-env depth. The mod wheel select
buttons (left of the keyboard) make the wheel (panel or
host CC1) scale LFO depth, mod-env depth, or bend pitch
- the pitch wheel only works while Pitch select is lit,
exactly as in Bristol, and then the mod wheel bends
pitch too.

Memories
--------
1000 panel slots (118 devices each), persisted in the
DAW project state. The 9 Bristol factory programmes
(memory/sidney/sidney<N>.mem) are seeded at their
shipped locations (11-18 and 21); your saved memories
are never overwritten. The plugin starts on sidney11
(Arpeg1) and sounds straight away. Pick a digit 1-8,
then Load; Save needs a double-click, as in Bristol.
The bank button starts bank entry, up/down seek the
next occupied slot, find seeks a free slot, and the two
right-hand buttons change the MIDI channel display.
Empty slots show FREE MEM and change nothing. Host MIDI
program change also recalls a slot.

Playing
-------
Mono output (the SID is a mono chip) on both channels,
velocity (touch routing), sustain pedal, CC123/CC120
and panic on editor close. The panel keyboard is
momentary (release stops the note).

Faithful Bristol quirks (not bugs of the port):
  - The ModEnv Sustain and Decay sliders are swapped in
    Bristol's dispatch: the Sustain slider sets the
    decay rate and the Decay slider sets the sustain
    level. Kept verbatim.
  - Old factory memories predate the Arpeg2 mode button;
    Bristol's loadMemoryShim shifts their mode buttons
    on load (sidney13-18 load as Mono, sidney21 as Poly1
    with voices ganged; sidney11/12 are new-format and
    load as Arpeg1 / Poly1-ganged). Same here.
  - Pitch wheel does nothing unless Pitch select is lit.
  - Spare/shadow device values in the factory memories
    are stored verbatim and never dispatched.
  - The arpeggiator table holds 16 notes; extra held
    notes beyond that are ignored (Bristol would write
    past the table).

Source layout
-------------
brighton/   verbatim Bristol 0.60.11 libbrighton + libbvg +
            brightonSID.c panel + headers
bitmaps/    verbatim Brighton XPM bitmaps (96)
voice/chip/ verbatim libbristolic/sid.c chip emulator +
            bristolsid.h (+ bristolsid1.c/.h reference
            copies the voice core was transcribed from)
voice/      bristolsid1.c controller/operate transcription
            + decoded sidney<N>.mem factory programmes
Source/     JUCE processor/editor + Brighton platform layer
            (BrightonBackend.c replaces libbrightonX11,
            BrightonShim.c replaces the brighton.c app layer)
test/       native audit test (every panel device probed by
            mouse, all modes/routing/factory programmes
            measured in the DSP)
CMakeLists.txt, toolchain-mingw64.cmake
            build: cmake -B build -DBJ_BUILD_TESTS=ON for
            the native audit; Windows x64 VST3 via the
            llvm-mingw toolchain file. JUCE 7.0.12 is
            expected at ../JUCE (not included in the zip).

One Brighton window per process (Brighton globals): a second
instance's editor reuses the same panel.
