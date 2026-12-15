Bristol - Korg Poly-800 (JUCE VST3)
==================================

The Korg Poly-800 from the Bristol/Brighton softsynth project
(Nick Copeland), running its original panel and engine code in a
JUCE VST3 wrapper. Windows x64.

INSTALL
-------
Copy "Bristol - Korg Poly-800.vst3" into your VST3 folder, e.g.
  C:\Program Files\Common Files\VST3\
then rescan plugins in your DAW.

IMPORTANT: MIDI CHANNEL
-----------------------
Like the original Bristol instrument, the factory patch listens on
MIDI channel 1 only. If your DAW sends on another channel and you
hear nothing, either send on channel 1 or switch OMNI on:
press the Prog button to enter parameter mode, press digits 8 then
8 (parameter 88), and turn the Data Entry knob up. Parameter 86
sets the MIDI channel (0 = channel 1, 1 = channel 2, ...).
Parameter 87 enables MIDI program change.

HOW THE PANEL WORKS
-------------------
The Poly-800 has no knobs for its sound parameters. The membrane
buttons (or the number keys in parameter mode) SELECT a parameter;
you then change its value with the Data Entry knob or the Inc/Dec
buttons on the left panel. The LED display shows the selected
parameter number and value.

Press Prog to switch between:
- Program mode: digit keys load memory programs (bank + location,
  e.g. 1 then 1 loads program 11). Bank Hold makes one digit load
  within the current bank.
- Parameter mode: digit keys select a parameter (e.g. 4 then 1 =
  VCF cutoff).

MEMORY
------
Factory programs are at 11, 12, 13 and 15 (the original Bristol
.mem files). To save: press Write, then the two digit keys of the
destination (11-88). Empty locations show FRE and change nothing.
Your programs are stored with the DAW project.

PLAYING MODES
-------------
- Poly: normal polyphony, 8 voices with DCO1 only.
- Double mode (parameter 18): DCO1 + DCO2, 4 voices.
- Hold: notes keep sounding after key release; press Poly to
  release them.
- Chord: double-click Chord, play the chord notes, then press
  Chord once to enable; one key then plays the whole chord.
- The joystick bends pitch left/right and adds modulation
  up/down (below centre: LFO to pitch, above centre: LFO to
  filter). The small slider above it sets bend depth in
  semitones (slider + 1).
- The on-screen keyboard is momentary: click a key to play it,
  click it again to release it.

PARAMETER MAP (membrane buttons)
--------------------------------
11 DCO1 octave        41 VCF cutoff         71 DEG3 attack
12 DCO1 wave          42 VCF resonance      72 DEG3 decay
13-16 DCO1 16/8/4/2'  43 VCF kbd track      73 DEG3 break
17 DCO1 level         44 VCF env polarity   74 DEG3 slope
18 DCO mode (double)  45 VCF env amount     75 DEG3 sustain
21 DCO2 octave        46 VCF env trigger    76 DEG3 release
22 DCO2 wave          47 Chorus amount      77 DEG3 velocity
23-26 DCO2 16/8/4/2'  48 Chorus on/off      78 Chorus scan
27 DCO2 level         51-56 DEG1 (DCO1)     81 LFO freq
28 DCO2 sync          57 Env velocity       82 LFO delay
31 DCO2 interval      58 Chorus speed       83 LFO to DCO
32 DCO2 detune        61-66 DEG2 (DCO2)     84 LFO to VCF
33 Noise              67 Glide              85 LFO multi
34 DCO1 PW            68 Chorus depth       86 MIDI channel
35 DCO1 PWM           87 Prog enable
36 DCO2 PW            88 Omni
37 DCO2 PWM
38 Detune

DEG envelopes have six stages: attack, decay, break level, slope,
sustain, release. DEG1 is the DCO1 amplitude envelope, DEG2 the
DCO2 amplitude envelope, DEG3 the filter (and noise) envelope.

NOTES / DEVIATIONS FROM BRISTOL
-------------------------------
- Output level is normalized (Bristol's internal per-voice buffer
  merge compounded level x8 per voice; voices sum plainly here).
- Parameter 38 (detune) drives the oscillator tendency detune;
  Bristol's extra random detune stage is not reproduced (its
  scaling as written is unusable).
- Parameter 37 (DCO2 PWM depth) is inert, exactly as in Bristol:
  the PWM buffer is recomputed after DCO2 runs, so both DCOs use
  parameter 35.
- One Brighton window per DAW process (original Brighton design).
- One-line guard in libbrighton brightonDevice.c: upstream reads
  devlocn[-1] when the Poly-800 configure passes index -1 (panel
  expose event), a heap under-read that segfaults in a plugin host.
  The guard only skips that check for index -1; all other behaviour
  is unchanged.

SOURCE / LICENSE
----------------
Full source is in the source/ folder. Bristol/Brighton and this
port are GPLv3; JUCE is used under its GPLv3 option. The panel and
engine behaviour follow the original Bristol code verbatim; only
the platform layer (window, bitmaps, audio/MIDI host) is replaced.
