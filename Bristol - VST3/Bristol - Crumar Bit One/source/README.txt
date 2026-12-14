Bristol - Crumar Bit One (JUCE VST3)
=====================================

The real Bristol Bit One: the original Brighton panel code
(brightonBitOne.c from Bristol 0.60.11) and its real bitmaps,
running in a JUCE VST3 wrapper, with the Bristol Bit One voice
engine (bristolbitone.c / bit1osc.c, two layers) ported from the
original source. Only the platform layer (X11 window, socket to
the Bristol daemon) is replaced. GPLv3; full source is in the
source/ folder.

Install: copy "Bristol - Crumar Bit One.vst3" into your VST3
folder (usually C:\Program Files\Common Files\VST3), then rescan
plugins in your DAW. Windows x64.

Data-entry panel (this is not a knob-per-function panel)
---------------------------------------------------------
The Bit One is edited by ADDRESS, like the hardware:
- Click a numbered membrane button (1-99) to select that
  address. The red display shows the address and its value.
- Turn the big ENTRY pot (left) to change the value, or use the
  inc/dec buttons under it (229 = up, 228 = down).
- The digit buttons type an address directly when ADDRESS is
  selected in the Address/Lower/Upper row.
- Address 00 enters EXTENDED entry (addresses 100-199: layer
  edit enable, LFO sync, envelope rezero, channel gains/pans,
  detune, glide time, arpeggiator/sequencer/chord, save-other).
  Address 100 leaves extended entry.
- Tune pot, lower/upper volume sliders, bend and mod sliders
  are direct controls. The panel keyboard is momentary.

Key modes (Split / Double buttons)
----------------------------------
- Neither lit (single): the lower layer plays with all 6
  voices; the upper layer is silent from the keyboard.
- Split: lower layer 3 voices below the split point, upper
  layer 3 voices above it. Split point is address 64; if it is
  zero when you press Split, the next panel key sets it.
- Double (layer): both layers play every note, 3 voices each.
The Address/Lower/Upper row chooses what the digits and entry
pot edit: an address, the lower memory location, or the upper
memory location. In split/double, editing the upper layer
needs extended address 102 (layer edit enable) set, exactly
like Bristol. Stereo button switches the layer panning scheme
(extended addresses 110-117). Transpose is address 65
(12 = no transpose; the factory startup slot uses 1, i.e.
-11 semitones, as shipped by Bristol).

Memory (Load / Save / Park / Compare)
-------------------------------------
Select a location with the digits in Lower (or Upper) entry,
then:
- Single-click Load: loads that layer's sound from the slot.
- Double-click Load: also loads the linked peer slot into the
  other layer and restores mode/stereo, when the slot carries
  that information.
- Double-click Save: writes the current layer into the slot.
- Park stores your edits; Compare toggles between your edits
  and the loaded memory.
Empty slots show FRE and change nothing. Saved slots live in
your DAW project. Program change loads the lower layer
(bank select CC0 picks the hundred); address 71 can disable
program change acceptance.

Factory memories shipped (Bristol memory/bitone): slots
0-7, 12, 18, 24 and 99, seeded exactly as shipped (Bristol
loads them with FORCE, so the empty algorithm strings in some
files are accepted). Startup loads slot 0. Slots 12, 18 and 24
are damaged/shifted in the original Bristol files and are
silent; they are seeded as-is. The slot 5 sequencer pattern
is included (it is all zeros as shipped).

Arpeggiator / sequencer / chord (extended entry)
------------------------------------------------
Addresses 150-156 arpeggiator, 157-158 chord memory,
159-165 sequencer. Relearn (158 chord / 165 sequencer) turns
the feature off while learning: play the notes, then switch
the enable address (157 / 159) back on.

Bristol quirks kept on purpose
------------------------------
- The tri/ramp wavetable plays an octave above the pulse
  harmonics for the same footage marking (Bristol's
  buildBitoneSound sweep), so 16' ramp sounds at the written
  pitch and 8' ramp an octave up. This is Bristol verbatim.
- LFO waveform selection always drives the LOWER layer's LFO,
  even when editing the upper layer (Bristol dispatch bug).
- Turning the last DCO harmonic off is refused by the panel
  routine, so one harmonic always stays in the engine.
- Address 12's button is withdrawn in the Bit One panel
  (Bit99 feature); the wheel amount is still in the memories.
- Emulation gain (extended 139) is stored but inaudible,
  as in Bristol's Bit One post-ops.

Known deviations from Bristol standalone
----------------------------------------
- The bend/mod sliders' Bristol double-scaling is compensated
  in the platform layer so the sliders behave normally.
- Mod-wheel depth does not accumulate block to block
  (Bristol multiplies in place every block).
- Filter type edits remap the existing cutoff/resonance
  immediately; Bristol maps them by the type at send time.
- Arp/seq stepping is quantized to the audio block.
- Sequencer/chord patterns are saved in the DAW project, not
  as Bristol .seq files.
- Output level is normalised to plugin scale (ported engines
  are Bristol/24 etc.; noise mix uses the measured 0.117
  approximation of Bristol's 48*50/2048 chain, and a fixed
  0.45 layer trim is applied); relative balances are
  Bristol's.
- One Brighton window per plugin process: several instances
  share the panel window state, last-opened editor wins.
- Host state is large because all 1000 memory slots and their
  sequencer patterns are stored, like Bristol's slot space.

Not FL-verified: this build has not been tested in FL Studio
by the builder. It passed a native device-by-device audit
(98/98: mouse probes on the panel + measured DSP, modes,
memory, pedal/panic/panel keyboard) and the Steinberg VST3
validator under Wine (46/47, the one failure being the unnamed
factory program, as with the other Bristol ports).
