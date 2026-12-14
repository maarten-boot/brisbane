Bristol - Roland Jupiter-8 (JUCE VST3)
======================================

The real Bristol Jupiter-8: the original Brighton panel code
(brightonJupiter.c from Bristol 0.60.11) and its real bitmaps,
running in a JUCE VST3 wrapper, with the Bristol Jupiter voice
engine (bristoljupiter.c, two complete layers) ported from the
original source. Only the platform layer (X11 window, socket to
the Bristol daemon) is replaced. GPLv3; full source is in the
source/ folder.

Install: copy "Bristol - Roland Jupiter-8.vst3" into your VST3
folder (usually C:\Program Files\Common Files\VST3), then
rescan plugins in your DAW. Windows x64.

Two layers
----------
The Jupiter-8 is two complete synth layers. The panel edits ONE
layer at a time: the LayerSelect button (middle of the lower
button row) switches the panel between the lower and upper
layer. Every slider and button in the main section belongs to
the layer you selected. In your DAW, both layers have their own
automatable parameters.

Key modes (Dual / Split / All buttons)
--------------------------------------
- Dual: both layers play every note together, 4 voices each.
  This is the mode the factory startup patch uses.
- Split: the lower layer plays the low keys, the upper layer
  the high keys, 4 voices each. To set the split point,
  double-click Split, then press a key on the panel keyboard:
  that key becomes the top of the lower layer.
- All: the lower layer plays with all 8 voices; the upper
  layer is silent from the keyboard.
MIDI on the next channel up (base + 1) always plays the upper
layer directly, exactly as Bristol's two engines are wired.
The MIDI channel up/down buttons move the base channel.

Voice modes (Solo / Uni / Poly1 / Poly2 buttons)
------------------------------------------------
Solo = 1 voice, Uni = unison stack, Poly1 = normal polyphony,
Poly2 = Bristol's second poly mode (its own comment says it is
not fully operational; here it allocates like Poly1 with the
Bristol poly-2 flag set).

Memory (bank / patch / Load / Save)
-----------------------------------
Bank buttons 1-8 and patch buttons 1-8 select a slot
(bank x 10 + patch, so 11-18, 21-28, ... 88).
- Single-click Load: loads just the selected layer's sound.
- Double-click Load: full load - both layers (the linked slot
  loads into the other layer), key mode, Mods panel, function
  settings and sequencer pattern.
- Double-click Save: writes the current sound into the slot.
Empty slots show FRE and change nothing. Saved slots live in
your DAW project.

Factory memories shipped (Bristol memory/jupiter8): slots
11-18 (bank 1, patches 1-8), all accepted by Bristol's own
algorithm check. Startup double-loads slot 11 with slot 12
linked into the upper layer, exactly like Bristol. Sequencer
patterns for slots 12 and 15 are included as shipped.

Arpeggiator / sequencer / chord (Hold)
--------------------------------------
Arp range (1-4 octaves) and arp mode (Up / Down / Up-Down /
Random) buttons act on the selected layer; clicking the lit
mode again turns the arp off. The Arpeg Rate slider sets the
rate for both layers. The Seq button runs the sequencer on the
selected layer. Hold is NOT sustain (use your pedal for that):
Hold turns on the chord memory - one key plays the stored
chord. Function + Hold learns a new chord from the next keys
you play; Function + Seq learns a sequencer pattern.
Bristol quirks kept on purpose: the Hold Upper button drives
the LOWER layer's chord, because Bristol's own dispatch table
sends both Hold buttons to the same place; the sequencer
pattern load always goes to the second sequencer. These are
Bristol's bugs, preserved.

Function button
---------------
With Function lit, the patch and bank buttons toggle Bristol's
function settings instead of selecting memory: envelope
rezero / condition / attack tracking, noise per layer,
white/pink noise, LFO unison, LFO velocity tracking,
arpeggiator retrigger, LFO touch sense. Function settings are
saved in memory slots and in your DAW project.

Mods panel (bottom left)
------------------------
Bend and second-LFO (LFO2) depths to VCO and VCF, with enable
switches per destination, LFO2 delay, glide amount and glide
mode (lower / both / upper), lower/upper transpose switches,
and the bend slider (spring-return to centre, like the real
panel; it drives the same control as MIDI CC1). The Mod Layer
1 / Mod Layer 2 buttons enable the Mods section per layer.

Known deviations from Bristol standalone
----------------------------------------
- The mixed tri/ramp/square wavetable in Bristol's bit1osc
  oscillator plays an octave above the pulse harmonics and the
  footage markings (8' ramp sounds at 16' pitch). Here the
  table sweep is corrected so every waveform sounds at the
  marked footage; pulse, sub and sync behaviour are unchanged.
- A few factory files are short (slots 13-18 have 99 of 101
  values). Bristol would leave whatever was in memory before;
  here the missing tail is seeded as zeros.
- Arp/seq stepping is quantized to the audio block, and the
  Random arp direction uses a fixed-seed shuffle instead of
  Bristol's per-step random pick.
- Sequencer/chord patterns are saved in the DAW project, not
  as Bristol .seq files.
- One Brighton window per plugin process: if your DAW loads
  several instances, they share the panel window state (Bristol
  GUI globals), the last-opened editor wins.
- Host state is about 2 MB because all 1000 memory slots and
  their sequencer patterns are stored, like Bristol's slot
  space.

Field-tested good in FL Studio by Jonathan (half-bundle test,
2026-12-12). It also passed a native device-by-device audit
(mouse probes on every panel device + measured DSP, modes,
memory, pedal/panic/panel keyboard) and the Steinberg VST3
validator under Wine (46/47, the one failure being the unnamed
factory program, as with the other Bristol ports).

Bitmap extraction fix (2026-12-12)
----------------------------------
Fixed JUCE BinaryData symbol names in Source/BitmapManifest.h
(rockerred_hbutton_xpm->rockerredhbutton_xpm x1): JUCE removes '-' from resource names and prefixes
digit-leading names with '_', so the old names were not found by
BinaryData::getNamedResource() and panel bitmaps failed to extract
(grey screen). Verified against generated BinaryData.h /
namedResourceList: extraction 110/110 manifest entries resolve.
Rebuilt Windows x64 VST3 (incremental). Native audit re-run:
AUDIT SUMMARY 52/52 passed. Steinberg validator (Wine): Result: 46 tests passed, 1 tests failed.
