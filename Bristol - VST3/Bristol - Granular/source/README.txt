Bristol - Granular (JUCE VST3)
================================

Bristol's granular synthesiser, finished as a plugin: the
real Brighton panel (740x400) and Bristol's own granular
operator (algorithm 29) with its 3 envelopes, LFO and noise
source. It is an internal wavetable grain synth (8 Bristol
wave tables), NOT an audio-input granular effect - Bristol's
design has no audio input, so no input is needed or used.
It sounds at startup: factory slot 0 "Startup Cloud" is the
default panel (Env1 routed to the grain gain bus).

Install
-------
Copy "Bristol - Granular.vst3" into your VST3 folder
(usually C:\Program Files\Common Files\VST3) and rescan
in FL Studio. Windows x64.

How it works
------------
- Play notes: 16-voice polyphonic, stereo grain pairs
  (up to 16 grain threads), grain length 2-100 ms.
- Grain section: GAIN, TUNE, DELAY, DURATION knobs, plus
  SCATTER knobs for gain / frequency / delay / duration
  (random spread per grain), TRANSPOSE (octaves) and
  THREADS (grain pairs). Glide knob, pitch bend +/-2.
- Waveform buttons 1-8 + Random pick the grain wavetable.
- Modulation: Env1, Env2, Env3, LFO and Noise each have a
  row of routing buttons to 9 buses: 1 gain, 2 gain
  scatter, 3 frequency, 4 frequency scatter, 5 delay,
  6 delay scatter, 7 duration, 8 duration scatter,
  9 output gain. The last button in each row is withdrawn
  on Bristol's panel (see below); bus 9 is reachable from
  host automation / memory slots. LFO depth is the mod
  wheel (Bristol design); the panel knob is LFO rate.
  Noise knob is noise level. Env1/Env3 follow velocity,
  Env2 does not (Bristol granularInit).
- Memories: 1000 slots, empty = FREE, saved inside your
  DAW project. On the panel, double-click a bank/location
  button to load slots 0-99 and double-click the orange
  button to save; a host MIDI program change also sets
  the location and recalls that slot (empty slot = FRE,
  nothing changes). Bristol shipped no factory memories for
  Granular, so slots 0-7 are completed factory presets:
  0 Startup Cloud, 1 Sparse Sine Rain, 2 Square Swarm,
  3 Pulse Rain, 4 PD Sine Pad, 5 Triangle Cloud,
  6 Jagged Strings, 7 Random Waves.
- Sustain pedal, CC120/CC123 panic, panel keyboard is
  momentary. One Brighton window per process (a second
  instance reuses the panel), like the other Bristol
  JUCE plugins.

Completed vs original Bristol 0.60.11
------------------------------------
Original (verbatim / exact):
- brighton/brightonGranular.c panel compiled verbatim,
  libbrighton verbatim except the one documented guard
  below; only the platform layer is new
  (BrightonBackend.c replaces libbrightonX11,
  BrightonShim.c replaces the brighton.c app layer).
- Voice wiring from bristol/bristolgranular.c: granular
  operator 29 (granulardco.c), 3x ADSR (algo 1), LFO
  (algo 16, triangle, 0.1 + v^3*20 Hz), noise (algo 4),
  9 modulation buses, key tracking merging the note step
  into bus 3, LFO depth = mod wheel, stereo output.
- Grain core from granulardco.c/.h: 8 fillWave tables
  (1024 samples), quantumgain Hann window and quantumrand
  table verbatim, sympathetic stereo grain pairs,
  MAX_GRAIN_THREAD 16, duration 2-100 ms, delay, gain /
  frequency / delay / duration value+scatter, transpose.
- 129 active devices (ACTIVE_DEVS), .mem layout (72-byte
  header + 129 floats in panel order), empty slot = FREE.
- Bitmaps are the real Brighton XPMs; extraction is
  verified complete before Brighton starts (host
  protection), manifest symbols verified against the
  generated BinaryData.h.

Finished here (Bristol shipped it unfinished):
- quantuminit() shadowed the global samplerate
  ("samplerate = samplerate"), so grain delay was always
  0 and duration clamped; the real sample rate is used.
- granulardco param() GDCO_THREADS fell through into
  GDCO_TRANSPOSE, so the Threads knob also transposed;
  fixed (each knob does its own job).
- Bus 2 (gain scatter) was wired but never read in
  regrain(); gain scatter is now gainScatter*(1+bus2).
  Delay/duration scatter multiplied scatter*scatterBus,
  so those knobs were dead unless a source was routed;
  they are now scatter*(1+bus), matching Bristol's
  additive frequency-scatter design.
- Bus 9 was wired (io[11]) but never read, and its
  routing button is withdrawn on the panel; completed
  as output-gain modulation (1+bus9, clamped >= 0),
  reachable via host automation / memory slots.
- Env2 velocity-off sent raw 1, which envelope.c reads
  as tracking on (gain knob inert); completed as
  intended: no velocity tracking, gain knob works.
- Grain pairs all seeded with the same delay at note-on
  (synchronised bursts); initial delays are staggered
  evenly across pairs, later regrains keep Bristol
  timing.
- Bristol shipped no memory/granular/*.mem (empty
  directory) and its reset defaults are silent (nothing
  routed to the gain bus); 8 completed factory presets
  are seeded in slots 0-7, slot 0 = startup sounding.
- libbrighton brightonDevice.c: one-line guard so the
  panel expose event (index -1, granularConfigure) does
  not dereference devlocn[-1] (heap out-of-bounds read
  in the original order of checks).
- brightonGranular.c declares 4 panels but only defines
  3 (Mods, Keyboard, memory); the zeroed 4th resource
  segfaults brightonInterface. The panel file stays
  verbatim; the platform layer sets the real count (3)
  before creating the window.
- Devices 82-128 are withdrawn panel dummies in Bristol
  ("Dummies for later implementation"); kept withdrawn
  and inert, stored in memories like Bristol.
- Effects: bristolgranular.c's flanger/reverb init is
  commented out in Bristol and operators 98/99 would
  dereference null effects; no effects are added (the
  panel has no effect controls).
- Polyphony 16 voices, oldest-releasing stealing
  (Bristol voice pool, no Granular-specific cap).

Licence
-------
GPLv3. Bristol/Brighton code is GPL; JUCE splash screen
is off and the full source of this plugin is included
in the zip (source/ folder). Build: JUCE 7.0.12,
llvm-mingw, Windows x64 VST3, static runtime.

Verification
------------
Native audit (test/granular_audit_test.cpp): 185/185 checks
passed - every knob/button matrix route to all 9 buses,
waveforms, LFO/mod wheel, noise, withdrawn dummies inert,
polyphony, sustain, CC120/CC123 panic, pitch bend, memory
and host-state persistence, bitmap manifest 92/92.
Steinberg vstvalidator under Wine: 46/47 tests passed (the one
failure is JUCE's unnamed factory program, as in the other
Bristol ports). Windows binary is PE32+ x86-64, exports
GetPluginFactory/InitDll/ExitDll, only Windows system DLLs.
