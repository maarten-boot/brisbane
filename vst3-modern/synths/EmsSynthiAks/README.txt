Bristol - EMS Synthi AKS (JUCE VST3)
====================================

A port of the Bristol EMS Synthi AKS synthesizer (Bristol
0.60.11, Nick Copeland, GPLv3) to a VST3 plugin. The panel is
the real Brighton GUI code (brightonSAks.c + libbrighton)
compiled verbatim inside JUCE; only the platform layer
(X11 -> JUCE framebuffer/mouse) is new.

The AKS was PARTIAL in Bristol itself. Its engine header
(bristol/bristolaks.c) says: "Revermix to reverb (Needs another
reverb). Need another filter. Ramp signal is noisy. Input
streams broken. VU Meter does not operate... Frequency range
too small and biased to low end." This build ports everything
that exists verbatim in structure and scalings, and finishes
the missing pieces with existing Bristol operators and the
panel's own dispatch, in the style of the finished Bristol
synths. See "Original vs finished" below for the exact split.

Install
-------
Copy "Bristol - EMS Synthi AKS.vst3" into your VST3 folder
(usually C:\Program Files\Common Files\VST3) and rescan in
your DAW. Windows x64. One editor window at a time (Brighton
uses global state, as in the original).

Playing
-------
- The AKS drones: the 3 oscillators and the trapezoid
  envelope (attack / on / decay / off) run continuously, as in
  Bristol. It makes sound as soon as it loads (factory memory
  1; memory 0 has no pin to either output channel and is
  silent - that is Bristol's own factory data, not a bug).
- A MIDI note sets the keyboard base frequency the oscillators
  tune around and triggers the envelope. Note-off does not
  stop the trapezoid. Last-note priority, pitch bend +/-2
  semitones, sustain pedal, CC120/CC123 panic as usual.
- Patch pins: the 16x16 matrix in the middle. Rows are
  outputs (Ch1, Ch2, Osc1, Osc2, Osc3 square, Osc3 triangle,
  Noise, Input 1, Input 2, Filter, Trapezoid, Envelope,
  Ring Mod, Reverb, Joystick H, Joystick V), columns are
  inputs (Ch1, Meter, Ch2, Envelope, RingMod 1/2, Reverb,
  Filter, Osc1/2/3 frequency, Decay, Reverb Mix, Filter CV,
  Ch1 Level, Ch2 Level). Click a pin to cycle its value:
  4 (0.9 gain) -> 3 (0.25, -12 dB-ish) -> 2 (0.931) ->
  1 (invert, -1) -> 0 (off) -> 4... exactly Bristol's fiveway
  button and sAksPatchPanel scaling. Nothing is normalled:
  no pin, no sound. To hear Osc1, pin Osc1 -> Ch1 (or Ch2)
  and raise Channel 1 Level.
- Envelope: pin a source into Envelope and Envelope into
  Ch1/Ch2 for the classic VCA path; Signal Level scales it.
  Trapezoid is the raw envelope output (level knob x4) for
  modulation pins. Decay pin modulates decay time. Off knob
  at maximum = manual trigger only; below maximum the
  trapezoid retriggers itself after the off time.
- Trigger button (bottom right) fires the envelope once
  (momentary in the plugin).
- Joystick: drag the sphere. H/V Range knobs scale the
  Joystick H/V matrix outputs. (Bristol wiring: the panel
  sends vertical drag to the "H" output and horizontal to
  "V" - kept verbatim.)
- Monitor switches: 0 = channel panned to outputs (normal),
  1 = mute, 2 = special: switch 1 routes the Meter pin input
  to the left output; switch 2 feeds Channel 2 back into the
  envelope trigger.
- Audio input: the plugin has an optional stereo input.
  Route audio into it and pin Input 1 / Input 2 into the
  matrix; Input 1/2 Gain knobs scale them (x8). This finishes
  Bristol's "input streams broken".
- Reverb knob is Bristol's compound control (delay, feedback
  and crossover together); Reverb Level is the return level.
  The Reverb Mix pin scales feedback/crossover per sample,
  as Bristol's aksreverb operator does.

Memory
------
The number buttons work like Bristol: type a location
(0-999), the display shows PRG if occupied or FRE if empty,
then Load or Save. Down/Up scan to the next occupied memory
and load it, pins included. Factory memories 0, 1, 2 and 999
are seeded from the original Bristol aks*.mem files (all pass
Bristol's algo check; 2 and 999 are older short files - see
below). Your saved memories are stored inside the DAW
project state. Joystick and monitor switches are host
parameters but are not part of Bristol memories.

Original vs finished
--------------------
Original Bristol (ported verbatim in structure/scalings):
- Panel brightonSAks.c and libbrighton, unedited. 700x500,
  337 devices, 315 active (59 knobs/dummies + 256 pins).
- Engine chain order of operateOneAks(): joystick, osc1/2/3,
  envelope+VCA, noise, ring mod, filter, reverb, meter,
  channel 1, channel 2, pan/monitor routing.
- Operators: aksdco (algo 24, coarse 80-semitone span + fine,
  sine/pulse/triangle wavetables; osc1 sine+tri folded, osc2
  pulse+tri folded, osc3 square/triangle separate), aksfilter
  (algo 27, gainTable cutoff + fine/512, emphasis network),
  aksenv (algo 25 trapezoid, decay + trigger inputs),
  aksreverb (algo 26, two delay lines 28/25 ms ratio,
  revermix modulation), dca amplifier (algo 2), noise
  (algo 4, pink), ringmod (algo 20).
- Pin matrix gains from sAksPatchPanel + aksController:
  0, -1 (invert), 0.931, 0.25, 0.9. All controller scalings
  (input gains x8, channel gains x8, pan x16, trapezoid x4,
  joystick ranges x8, reverb compound knob, output tof
  filters, monitor switch routing).
- Factory memories aks0/1/2/999.mem decoded as-is. aks2 and
  aks999 are short (305 of 315 floats, header active 305);
  Bristol's loadMemory reads 315 floats regardless, leaving
  the last 10 pins at their previous values - here the
  missing 10 are padded to 0 and documented in the source.

Finished here (Bristol left these missing/broken):
- Input streams: host stereo audio input feeds the Input 1/2
  matrix outputs through the existing input gain knobs.
  Bristol never wrote those buffers (always silence).
- Startup defaults are aks1.mem instead of aks0.mem, because
  aks0.mem has no pin to either output channel (silent on
  load). Slot 0 still loads from the panel exactly as Bristol.
- Pin gains are the nominal Bristol values; Bristol added a
  rand() jitter to pins 2 and 4 on every click, which cannot
  be reproduced from host state.
- Envelope trigger feed is sample-accurate; Bristol read only
  the first sample of each audio block. Matrix feedback has a
  one-sample delay instead of Bristol's one-block delay.
- Output normalization 1/128 (Bristol's x16 pan stage fed an
  engine master mix the plugin does not have) and safety
  clamps (filter emphasis state to Bristol's own E_LIM,
  final output to +/-2) so pin-feedback patches cannot
  explode the host mix.
- Not finished, kept as Bristol: the VU meter (no panel
  device exists for it; the Meter pin + monitor switch 1
  routing works), "needs another filter/reverb" (the single
  Bristol filter and reverb are the instrument), oscillator
  frequency range (Bristol's coarse/fine law, unchanged).

Source
------
Full source is in the source/ folder (GPLv3, like Bristol and
JUCE in this build; JUCE splash screen off). Build with
CMake + JUCE 7.0.12; see CMakeLists.txt. Native audit test:
test/aks_audit_test.cpp (build with -DBJ_BUILD_TESTS=ON, run
from the source folder).

Verification
------------
Native audit (test/aks_audit_test.cpp): 130/130 checks passed -
every knob/pin/switch/joystick/trigger/memory button probed by
real Brighton mouse events, measured DSP for every module and
pin route, all 256 pin matrix gains, factory memories
0/1/2/999, save/recall and host-state persistence.
Steinberg vstvalidator under Wine: 46/47 tests passed (the one
failure is JUCE's unnamed factory program, as in the other
Bristol ports).
