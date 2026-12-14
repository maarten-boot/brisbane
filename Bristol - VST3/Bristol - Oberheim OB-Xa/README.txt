Bristol - Oberheim OB-Xa (JUCE VST3)
====================================

The real Bristol OB-Xa: the original Brighton panel code
(brightonOBXa.c from Bristol 0.60.11) and its real bitmaps,
running in a JUCE VST3 wrapper, with the Bristol OB-X voice
engine (bristolobx.c) ported sample-for-sample. Only the
platform layer (X11 window, socket to the Bristol daemon) is
replaced. GPLv3; full source is in the source/ folder.

Install: copy "Bristol - Oberheim OB-Xa.vst3" into your VST3
folder (usually C:\Program Files\Common Files\VST3), then
rescan plugins in your DAW. Windows x64.

Two layers
----------
The OB-Xa is two OB-X layers. The panel edits ONE layer at a
time: the LayerSelect button (right of the mode buttons)
switches the panel between layer A and layer B. Every knob and
button on the main panel belongs to the layer you selected.
In your DAW, both layers have their own automatable parameters
("Layer A ..." and "Layer B ...").

Modes (Poly / Split / Layer buttons)
------------------------------------
- Poly: layer A plays with 10 voices; layer B is silent
  (except MIDI note 127, exactly as Bristol routes it).
- Split: layer A plays the low keys, layer B the high keys.
  To set the split point, press Split, then press a key on
  the panel keyboard: that key becomes the top of layer A.
- Layer: both layers play every note together, 5 voices each.
  This is the mode the factory startup patch (slot 11) uses.

Programmer (bank / location / Load / Save)
------------------------------------------
Bank buttons 1-8 and location buttons 1-8 select a slot
(bank x 10 + location, so 11-18, 21-28, ... 88). Load reads
it, Save writes the current sound (both layers, mode, split
point and Mods panel) into it. Empty slots show FRE and change
nothing. Saved slots live in your DAW project.

Factory memories shipped (Bristol memory/obxa): slots 11, 12,
13, 14, 18, 21, 24, 31 and 88 from the panel, plus 0, 1, 2 and
10 in the slot store. Startup loads slot 11, like Bristol.
Note: slot 11 has Transpose Up on, so it sounds an octave up
until you switch it off on the Mods panel.

Hold / Function / arpeggiator / sequencer
-----------------------------------------
Hold is NOT sustain (use your pedal for that): Hold turns on
the chord memory - one key plays the stored chord. Function +
Hold learns a new chord from the next keys you play; Function
+ Sequence learns a sequencer pattern. The four buttons left
of the keyboard are Function, arp direction down / up-down /
up; below them Sequence and arp range 1/2/3 octaves. The knob
above the sequence buttons sets the arp/seq rate. Arp, seq
and chord run on layer A, as in Bristol; in Layer mode layer B
keeps sustaining normally underneath.

Mods panel (bottom left)
------------------------
Second LFO (rate + depth knobs) routed by Lower (= layer B)
and Upper (= layer A) to Osc1 / Osc2 / PWM; the left slider is
pitch bend, the right slider is the mod wheel, both honouring
Lower/Upper. The Amount button narrows the bend/mod range.
Transpose down/up shift both layers by an octave. MULTI makes
the main LFO run per voice instead of one global LFO. The
green button copies layer A onto layer B. AutoTune (top left)
resets detune and master tune on both layers.

Known deviations from Bristol standalone
----------------------------------------
- A few factory files are truncated in Bristol's own memory
  folder (slots 1, 18 have no second layer; 0, 2, 10, 12, 13,
  31 are short). Bristol would leave whatever was in memory
  before; here the missing part is seeded as zeros, and a few
  damaged raw pulse-width values in the files are clamped to
  the knob range.
- The Reset button's minimum-release is per layer here;
  Bristol shares the release-knob state between layers, so
  turning a release knob on the other layer while Reset is on
  behaves slightly differently.
- Sequencer/chord patterns are saved in the DAW project, not
  as Bristol .seq files. The factory patterns for slots 0 and
  11 are included.
- Arp/seq stepping is quantized to the audio block.
- One Brighton window per plugin instance process: if your
  DAW loads several instances, they share the panel window
  state (Bristol GUI globals), the last-opened editor wins.

Field-tested good in FL Studio by Jonathan (half-bundle test,
2026-12-12); the native audit
(device-by-device mouse probes + measured DSP) and the
Steinberg VST3 validator results are in the build log.

Bitmap extraction fix (2026-12-12)
----------------------------------
Fixed JUCE BinaryData symbol names in Source/BitmapManifest.h
(rockerred_hbutton_xpm->rockerredhbutton_xpm x1): JUCE removes '-' from resource names and prefixes
digit-leading names with '_', so the old names were not found by
BinaryData::getNamedResource() and panel bitmaps failed to extract
(grey screen). Verified against generated BinaryData.h /
namedResourceList: extraction 103/103 manifest entries resolve.
Rebuilt Windows x64 VST3 (incremental). Native audit re-run:
AUDIT RESULT: ALL PASS (0 failures). Steinberg validator (Wine): Result: 46 tests passed, 1 tests failed.

Revision F (2026-12-13)
-----------------------
Bitmap extraction path fixed: hbuttons/rockerred-hbutton.xpm now
extracts as bitmaps/hbuttons/rockerred.xpm (the path libbrighton
reads), matching this README; symbol rockerredhbutton_xpm
unchanged, extraction 103/103. Rebuilt Windows x64 VST3, native
audit re-run ALL PASS (131 checks), validator 46/47.
