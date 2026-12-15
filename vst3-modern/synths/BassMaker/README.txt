Bristol - BassMaker (JUCE VST3)
================================

Bristol's BassMaker step sequencer, finished as a plugin:
the real Brighton panel (820x410), an internal mono bass
voice so it sounds on its own, and MIDI out of the
sequence like the original.

Install
-------
Copy "Bristol - BassMaker.vst3" into your VST3 folder
(usually C:\Program Files\Common Files\VST3) and rescan
in FL Studio. Windows x64.

How it works
------------
- It starts playing factory pattern 0 as soon as it loads.
  Press STOP on the panel to stop, START to run/pause.
- 4 pages (A/B/C/D) x 16 steps. Each step: NOTE knob
  (0-12), octave switch (down/mid/up), VELOCITY knob,
  CONT knob, and the button under the LED cycles the
  trigger mode: 0 = normal note on/off, 1 = tie (glide
  into the step, no retrigger), 2 = off only (rest),
  3 = sustain through.
- SPEED knob: step time 10 ms to 1 s (Bristol law
  10 + speed^2 x 990 ms). DUTY knob: gate length.
- Direction buttons: up, down, up-down, random.
  A/B/C/D upper buttons: which pages play. Lower A/B/C/D
  buttons: which page you are editing.
- CONT knob function is set in the menu (FN / RET /
  up / down arrows, display): CC, NOTE (second note on
  the second MIDI channel), TUNE (+/-1 semitone), Glide,
  MOD (mod wheel). Menu also has Memory find, Copy page,
  First/Second MIDI channel, Clear, Transpose (+/-12).
- Memories: type a number with the 0-9 buttons, LD loads,
  double-click S saves. 1000 slots, empty = FREE. Slot 0
  and 1 are Bristol's factory patterns. Memories are
  saved inside your DAW project.
- MIDI in: playing a note transposes the pattern
  (note 36 = as written). While stopped, MIDI notes play
  the bass voice directly. Pitch bend +/-2, mod wheel,
  sustain pedal, CC120 stops everything.
- MIDI out: the sequence is sent out on the First MIDI
  channel, so you can drive another synth with it.
- The internal bass voice is a fixed patch because the
  BassMaker panel has no synth knobs (finished values:
  saw 0.55 + square 0.30 + sub square 0.45 one octave
  down, Chamberlain SVF lowpass base 160 Hz, filter env
  ~2.6 octaves, resonance 0.55, amp ADSR 3 ms / 0.22 s /
  0.55 / 0.09 s, filter env decay 0.16 s; accent from
  step velocity, CONT opens the filter in CC/operator
  modes).
- Closing the editor does NOT stop the sequencer (it runs
  on the audio thread); press STOP on the panel, or send
  CC120, to stop it. CC123 silences notes.

Completed vs original Bristol 0.60.11
-------------------------------------
Original (verbatim / exact):
- brighton/brightonBassMaker.c panel and libbrighton,
  compiled verbatim, with ONE documented one-line fix:
  bmCallback read devlocn[index] after index was already
  offset by panel, an out-of-bounds read for pages B/C/D
  and the Mods panel (crash risk). It now reads
  devlocn[index - panel*TOTAL_DEVS].
- All 572 devices, ACTIVE_DEVS 532, .mem layout
  (72-byte header + 532 floats), factory memories
  bassmaker0.mem / bassmaker1.mem seeded verbatim in
  slots 0/1 (slot 1 is damaged in Bristol - velocity 3.0,
  cont 18.0, mostly empty - seeded as-is, clamped in
  the DSP). Empty slot = FREE.
- Sequencer laws from the panel code: tick
  10 + speed^2*990 ms, duty fraction, direction/page
  inclusion order (up, down, up-down with repeated end
  pages, random 4x15), trigger modes 0-3 as in
  bmCallLed, note = knob + transpose + octave*12 with
  transpose = control.transpose - 12 (bmMemShim load
  path), velocity x 127, CONT modes from bmSendControl.
- Bitmaps are the real Brighton XPMs; extraction is
  verified complete before Brighton starts (host
  protection), manifest symbols verified against the
  generated BinaryData.h.

Finished here (Bristol shipped it unfinished):
- bristol/bristolbassmaker.c is an empty stub (operate()
  only sets KEYDONE, controller returns 0, algo 17 never
  driven). The sound engine is finished from Bristol's
  own operators in the style of the finished Bristol
  monosynths: DCO saw/square/sub (dco.c family),
  Chamberlain state-variable lowpass (filter.c),
  exponential envelopes (envelope.c laws), fixed bass
  patch since the panel has no synth knobs.
- Sequencer clock: Bristol drove steps from the GUI
  fast-timer (brightonFastTimer). Here the sequencer
  runs sample-accurately on the audio thread (works
  with the editor closed, renders in the DAW); the
  panel fast-timer list is still built verbatim but
  never clocked, so notes are not doubled. Step LEDs
  are animated from the audio sequencer.
- It sounds on startup: factory slot 0 pattern with the
  sequencer running (Bristol waited for START and had
  no engine to hear anyway).
- CONT menu bugs finished: menu CC stored ctype 11 but
  bmSendControl only handled 0 (both honoured now);
  menu Glide stored -2 (tune) instead of -3 (glide
  honoured when a memory contains -3; the menu entry
  still selects tune, verbatim panel).
- Memory load: bmCallback ignores MEM_LOADING, so
  dispatching stored LED/button devices would fire
  preview notes and cycle trigger modes. The platform
  layer loads values with dispatch suppressed, then
  restores direction/page LEDs; panel code unchanged.
- MIDI in root transpose + audition voice, MIDI out
  channel from the menu, host-state persistence of
  parameters + 1000 memory slots + running state.
- Known limits: one Brighton window per process (second
  instance reuses the panel), free-running clock (not
  host-tempo synced, like Bristol), program change does
  not load memories (use the panel LD button).

Licence
-------
GPLv3. Bristol/Brighton code is GPL; JUCE splash screen
is off and the full source of this plugin is included
in the zip (source/ folder). Build: JUCE 7.0.12,
llvm-mingw, Windows x64 VST3, static runtime.

Verification
------------
Native audit (test/bassmaker_audit_test.cpp): 34 checks,
failures=0 - defaults = bassmaker0.mem (532 devices),
startup sounding + MIDI out, step note/octave/velocity/
duty/speed laws, directions/pages, trigger modes, all CONT
ctypes, MIDI root transpose/audition, sustain, CC120 panic,
host-state persistence, Brighton mouse probes (speed/note/
trigger/page B/direction/start-stop) and memory load/save/FRE.
Steinberg vstvalidator under Wine: 46/47 tests passed (the one
failure is JUCE's unnamed factory program, as in the other
Bristol ports). Windows binary is PE32+ x86-64, exports
GetPluginFactory/InitDll/ExitDll, only Windows system DLLs.
