Bristol - Korg MS-20 (JUCE VST3)
================================

A port of the Bristol Korg MS-20 (Bristol 0.60.11, Nick
Copeland, GPLv3) to a VST3 plugin. The panel is the real
Brighton GUI code (brightonMS20.c + libbrighton) compiled
verbatim inside JUCE; only the platform layer (X11 -> JUCE
framebuffer/mouse) is new.

IMPORTANT: the MS-20 was UNFINISHED in Bristol itself. Bristol
0.60.11 ships the panel only -- there is no MS-20 engine file,
the knob dispatch is never assigned, and there are no factory
memory files. This build keeps everything Bristol defines
(panel, device order, patch-jack model, memory model) and
finishes the missing engine with Bristol's own operators and
scalings, in the style of the finished Bristol synths. See
"Original vs finished" below for the exact split.

Install
-------
Copy "Bristol - Korg MS-20.vst3" into your VST3 folder
(usually C:\Program Files\Common Files\VST3) and rescan in
your DAW. Windows x64. One editor window at a time (Brighton
uses global state, as in the original).

Playing
-------
- It sounds as soon as it loads (finished preset 0). Mono,
  last-note priority, pitch bend +/-2 semitones, sustain
  pedal, CC120/CC123 panic. Panel keyboard and pitch/mod
  wheels work with the mouse (keys are momentary).
- VCO1 waveform: triangle / saw / pulse / PWM (PW knob; PWM
  is swept by the MG). VCO2 waveform: ring mod / saw / square
  / pulse. Scale: 32' / 16' / 8' / 4' (8' = concert pitch).
  VCO2 Pitch is +/-12 semitones, Master Tune +/-1 semitone,
  Portamento glides between legato notes.
- Signal path (normalled): VCO mixer + EXT IN -> VC HPF ->
  VC LPF -> VCA (EG2) -> Volume. Peak knobs are resonance;
  both filters scream with drive, MS-20 style.
- FM section: MG/TEXT amount (MG, or the signal patched into
  TOTAL), EG1/EXT amount (EG1). FcM sections: MG/TEXT and
  EG2/EXT amounts into each filter cutoff.
- MG = modulation generator (LFO): waveform knob morphs
  triangle -> pulse, freq knob is the rate.
- EG1: delay / attack / decay-release (decays to zero even
  while held). EG2: hold / attack / decay / sustain /
  release, drives the VCA.
- External Signal Processor: route audio into the plugin's
  stereo input; it is normalled to ESP SIG IN. Sig Level,
  Low/High Cut bandpass, CV Adj (F-V pitch CV out), Threshold
  (trigger out). Patch ESP CV OUT -> KBD CV IN to make the
  synth track the external signal, ESP TRIG OUT -> KBD TRIG
  IN / AUX TRIG to gate it.

Patch bay
---------
Click an output jack, then an input jack, to patch a cable
(Bristol's own ms20IOSelect model). Click a connected output
again, or click a connected input, to unpatch. One cable per
output and per input. Nothing needs patching for the normal
sound; patching adds/replaces as labelled:

Outputs: MG OUT (shaped), MG OUT pulse, ENV1 OUT, ENV1 REV
OUT (inverted), ENV2 REV OUT, KBD CV OUT (1.0 = 1 octave
above A440), KBD TRIG OUT (gate), S&H OUT, VCA OUT (audio
tap, can feed back into EXT IN), PINK, WHITE, ESP OUT,
ESP BANDPASS OUT, ESP CV OUT, ESP ENV OUT, ESP TRIG OUT.

Inputs: TOTAL (replaces MG as the FM MG/TEXT source), VCO2
FREQ (CV, 1.0 = octave), EXT IN (audio into the mixer), HPF
CUTOFF / LPF CUTOFF (CV added to cutoff), VCA GAIN (added to
EG2), EG1 CTRL IN (EG1 gate), EG2 TRIG IN (EG2 gate), KBD CV
IN (replaces keyboard pitch), KBD TRIG IN (replaces keyboard
gate), VCO1+2 CV IN (pitch CV both VCOs), S&H CLOCK (sample
on rising edge; normalled to MG pulse), S&H IN (normalled to
white noise), VCA IN (audio replacing the LPF output), AUX
TRIG IN and AUX CV IN (the blueprint's two extra unlabelled
jacks under KBD TRIG IN/OUT: aux gate OR, aux pitch CV),
ESP SIG IN (replaces host audio input).

Memory
------
The PROGRAMMER buttons work like Bristol: type a location
(0-999) with the digit buttons, the display shows PRG if
occupied or FRE if empty, then LOAD or SAVE. Clicking the
upper display scans up to the next occupied memory, the lower
display scans down (Bristol's dispatch). Patches are stored
and recalled with the knobs. Bristol has no MS-20 factory
memories, so slots 0-4 are seeded with finished presets:
0 startup default, 1 bass, 2 PWM lead, 3 S&H -> LPF cutoff
patch, 4 white noise -> EXT IN patch. Every other slot is
FRE. Your saved memories are stored inside the DAW project
state.

Original vs finished
--------------------
Original Bristol (kept verbatim):
- Panel brightonMS20.c and libbrighton, unedited. 865x440,
  98 devices, ACTIVE_DEVS 79 (36 knobs + 4 withdrawn dummies
  + 16 patch outputs + 4 dummy outputs + dummy input + 17
  patch inputs + dummy), keyboard/mods/side panels.
- Patch model of ms20IOSelect: output-then-input click,
  engine seam 100 = link (output, input operator), 101 =
  unlink, stored memory value = linked input operator,
  0 = unpatched, one link per output/input.
- Memory model: 1000 slots x 79 floats, digit entry,
  LOAD/SAVE, FRE/PRG, up/down scan, location 0 loaded at
  startup (ms20Configure).
- Blueprint labels define every knob/jack function.

Finished here (Bristol left these missing):
- The whole engine, built from Bristol operators/specs:
  DCO waveform family (polyBLEP) with VCO1 tri/saw/pulse/PWM
  and VCO2 ring/saw/square/pulse, 32'/16'/8'/4' scales;
  filter.c state-variable operator (stable TPT form; the
  Chamberlain recurrence explodes above ~6 kHz cutoff) for both VC
  HPF and VC LPF with Peak resonance and tanh drive, cutoff law
  30 Hz x 2^(9*knob) (finished scaling, no Bristol law exists);
  envelope.c exponential time laws for EG1 (delay/attack/
  decay) and EG2 (hold/attack/decay/sustain/release);
  lfo.c rate law for the MG (0.1 + rate^3 x 20 Hz); noise.c xor generator for
  pink/white; S&H; ring modulator; ESP (bandpass, F-V
  converter, envelope follower -- Bristol follower.c never
  adds the signal, here it works -- and threshold trigger)
  fed by the host audio input.
- Knob values are read from Brighton mem.param (Bristol
  never assigns knob dispatch), patch state from the
  100/101 seam -- platform layer only, panel code verbatim.
- Memory load rebuilds patch cables by simulating the
  verbatim click sequence (Bristol's load would dispatch
  stored jack values as random clicks).
- Seeded presets 0-4 (no Bristol factory files exist);
  startup preset 0 sounds immediately.
- The two extra unlabelled input jacks are finished as
  AUX TRIG IN / AUX CV IN (documented above).
- CV scaling 1.0 = 1 octave, output safety clamp +/-2,
  one-sample patch delay so feedback patches are stable.

Source
------
Full source is in the source/ folder (GPLv3, like Bristol and
JUCE in this build; JUCE splash screen off). Build with
CMake + JUCE 7.0.12; see CMakeLists.txt. Native audit test:
test/ms20_audit_test.cpp (build with -DBJ_BUILD_TESTS=ON, run
from the source folder).

Verification
------------
Native audit (test/ms20_audit_test.cpp): 119/119 checks passed -
every knob, patch output/input (mouse patch/unpatch included),
ESP, memory save/recall/scan, sustain/CC120 panic, panel
keyboard and wheels, host-state persistence.
Steinberg vstvalidator under Wine: 46/47 tests passed (the one
failure is JUCE's unnamed factory program, as in the other
Bristol ports). Windows binary is PE32+ x86-64, exports
GetPluginFactory/InitDll/ExitDll, only Windows system DLLs.
