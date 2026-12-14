Bristol - Mixer (JUCE VST3)
============================

Bristol's Mixer, finished as a stereo audio effect plugin:
the real Brighton panel (965x720, 16 channel strips, 8 FX
busses, 4 stereo busses, function/menu panel) with a mixing
engine built from what the panel, blueprints and memory
structure define. Bristol 0.60.11 shipped the panel only --
bristol/bristolmixer.c is an empty stub (every controller
case breaks, operate returns 0), so there was no mixer
engine at all. See "Original vs finished" for the exact
split.

Install
-------
Copy "Bristol - Mixer.vst3" into your VST3 folder (usually
C:\Program Files\Common Files\VST3) and rescan in your DAW.
Windows x64. One editor window at a time (Brighton uses
global state, as in the original). It is an effect: put it
on a mixer track, audio goes in and out in stereo.

How it works
------------
It passes stereo clean when it loads: strip 1 takes the
left input panned left, strip 2 takes the right input
panned right, both faders up, master gain centred = unity.
The other 14 strips are parked (faders down). Assign any
strip to input 1 (left) or 2 (right) with the input-select
buttons at the top of the strip and raise its fader for
parallel processing (parallel EQ, compression, FX...).
Input buttons 3-16 are Bristol's extra input channels;
a stereo plugin has no source for them, so they are silent.

Each strip, top to bottom (blueprint labels):
- Input select (16 buttons, radio).
- GAIN knob (centre = unity, up to x2).
- SEND knob + 4 buttons: pre-send to FX busses PRE1-4
  (tapped before dynamics/EQ/FX).
- Dynamics select (3 buttons): compressor / gate / limiter,
  with SNS (sensitivity/threshold), ATT, DEC, SUST, REL
  knobs. No button lit = dynamics off (click the lit
  button again to switch off, Bristol radio behaviour).
- EQ: TREB + FREQ, MID, BASS + FREQ (centre = flat,
  +/-15 dB shelves/peak).
- Filter select (4 buttons): off / lowpass / highpass /
  bandpass (cutoff follows the FREQ knobs).
- Post SEND knob + 4 buttons: post-send to POST1-4
  (tapped after EQ/FX).
- FX insert select (7 buttons): reverb, echo, chorus,
  flanger, tremolo, vibrato, delay (Bristol's own list),
  with AMT (wet mix; 0 = off), SPD, DPT knobs.
- PAN knob, mute / solo / boost (+6 dB) buttons.
- Output select (16 buttons): 1 = left, 2 = right,
  3-16 reserved (no output in a stereo plugin).
- Stereo bus select (4 buttons): also route the strip
  into stereo bus 1-4 (bottom right, pan knob + left/
  right faders; faders start down).
- Volume fader, track name display at the bottom.

FX busses (right side, PRE1-4 and POST1-4 rows): input
gain knob, SPD / DPT / M (wet mix) / PAN / GAIN knobs,
8 FX select buttons (first = off, then the same 7
algorithms), and the output button grid (first two
columns = left/right). Sends from strips feed them;
their output returns to the master.

Function panel (top right): master gain knob (centre =
unity), VU meter, menu displays and buttons. The menus
are Bristol's (Main / Effects / Bus / Track / VU / Audio /
Mem / Stats / Midi). In the Mem menu you can name, load,
save and undo memories; the two orange buttons at the
bottom right step to the previous/next memory in the
current song, the leftmost orange button reverts to the
memory before the last load. Memories are Bristol's
named song/name model: the factory songs (default,
testsong1-4) and their memories are seeded exactly as
shipped, and anything you save is kept inside your DAW
project. Note the factory memories are Bristol test data
with almost every knob at zero -- loading one will
mostly silence the mixer; that is the original data, not
a bug. The startup preset is the finished clean one
described above.

Original vs finished
--------------------
Original (verbatim / exact):
- brighton/brightonMixer.c panel and brightonMixerMenu.c
  menus, plus libbrighton/libbvg, compiled verbatim. The
  only build-level change is renaming the menu file's
  functionOp symbol so the shim wrapper can forward the
  master gain (see below); no panel code is edited.
- All 1565 panel devices in Bristol order: function 33,
  bussing 252 (8 FX busses x30 + 4 stereo busses x3),
  16 channels x80. Parameter names from brightonMixer-
  Memory.h (cClear/bClear/vbClear) and the m1chan/m1bus
  blueprints. Dispatch exactly as mixCallback sends it
  (controller = track / 64+bus / 80, operator = device).
- Named memories: mixerMem structure, setMixerMemory and
  doLoadMixerMemory logic from brightonMixerMemory.c,
  factory memory/mixer/<song>/*.mem files (27) decoded
  and seeded with their stored values, including track
  names ("asdf" and all) and 1.01 button values (kept in
  sparse panel-device form: only the 8 FX busses, 4
  stereo busses and 16 channels the panel shows).
- Bitmaps are the real Brighton XPMs; extraction is
  verified complete before Brighton starts (host
  protection), manifest symbols verified against the
  generated BinaryData.h. bitmaps/hbuttons/rockerred.xpm
  is dropped (duplicate basename, no hbutton devices).

Finished here (Bristol shipped it unfinished):
- The whole mixing engine (voice/voices/mixer_voice.cpp):
  strip chain, dynamics (compressor/gate/limiter -- the
  3 select buttons are unnamed in Bristol), 3-band EQ,
  filter select (off/LP/HP/BP -- also unnamed), FX insert
  and bus FX (the 7 algorithms named in brightonMixer.c;
  the 8th bus button is off), pre/post sends, stereo
  busses, master gain. Bristol-style operators: feedback
  delay lines, modulated delay, Schroeder reverb combs.
- Stereo mapping of the 16 input/output channels (1/2 =
  left/right, rest reserved), finished startup preset
  (factory memories are near-empty), VU meter feed
  (Bristol's doAlarm was a stub). Finished DSP scalings:
  EQ +/-15 dB (mid peak fixed at 1 kHz, Q 1), compressor
  SUST = ratio 1:1..12:1, boost +6 dB, gain centre unity
  up to x2. MIDI in is only CC120, which resets the FX
  tails (panic); closing the editor does the same.
- Two Bristol bugs fixed in the shim, documented in
  BrightonShim.c: bus/stereo-bus values were never stored
  in memories (mixerMemory MM_GET case commented out),
  and the master gain knob was dropped by functionOp.
  Memory filesystem replaced by in-process named slots
  persisted in host state; Quit/Print menu items inert.

Source
------
Full source is in the source/ folder (GPLv3, like Bristol
and JUCE in this build; JUCE splash screen off). Build
with CMake + JUCE 7.0.12; see CMakeLists.txt. Native
audit test: test/mixer_audit_test.cpp (build with
-DBJ_BUILD_TESTS=ON, run from the source folder).

Verification
------------
Native audit (test/mixer_audit_test.cpp): 98/98 checks passed -
every strip audible and gain/mute measured, EQ/filter/
dynamics/FX insert (all 7 algorithms, AMT/SPD/DPT), pre/post
sends to all 8 busses, bus FX (all 7 + SPD/DPT/M), stereo
busses, master, Brighton mouse probes (master/strip/bus
knobs, fader, mute, input select, menu), factory memory
load via panel buttons, save/recall, unknown-name rejection
and host-state persistence.
Steinberg vstvalidator under Wine: 46/47 tests passed (the one
failure is JUCE's unnamed factory program, as in the other
Bristol ports). Windows binary is PE32+ x86-64, exports
GetPluginFactory/InitDll/ExitDll, only Windows system DLLs.
