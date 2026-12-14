Bristol - Yamaha CS-80
======================

A JUCE VST3 port of the Bristol 0.60.11 CS-80 emulation
(Brighton GUI "cs80", engine bristolCs80Init in
bristolcs80.c: two complete synth layers, CH-I and CH-II,
8 voices). The original Bristol/Brighton code is compiled
verbatim; only the platform layer (X11 window/events,
engine socket) is replaced by JUCE. Full source is
included in this zip (GPLv3, like Bristol itself; JUCE
splash screen disabled).

IMPORTANT: the CS-80 was UNFINISHED in Bristol. This port
finishes it using Bristol's own operators, specs and
conventions, as if Nick had completed it. Everything that
was completed vs original is listed at the end of this
file. Nothing was invented from outside Bristol: every
completed section uses an operator Bristol already
allocated (ringmod, LFO, ADSR, dimensionD chorus) or a
function Nick reserved in his own comments.

Install
-------
Copy the "Bristol - Yamaha CS-80.vst3" folder into your
VST3 plugin folder, e.g. C:\Program Files\Common Files\VST3\
on Windows, then rescan plugins in your DAW.

The panel
---------
The window is the real Brighton CS-80 panel (940x435):
two rows of layer sliders (CH-I top, CH-II below), the
global levers along the bottom (ring modulator and
sub-oscillator on the left, channel mix / brilliance /
resonance, touch response and keyboard scaling on the
right), tune and
volume knobs, the memory buttons, the ribbon controller
above the keyboard, and a 61-key keyboard (transpose 24).
The switch on the far right at keyboard level toggles the
hidden Opts panel (extra per-layer sliders: waveform
levels, brilliance, pan, and the completed controls)
over the main panel. The Mods panel at bottom left has
the performance controls (release/attack scales,
tremolo/chorus speed + depth knobs, sustain / layer /
glide / portamento rockers, TREM/CHOR/ON switches).

Each layer row: PWM LFO speed/depth, pulse width,
square/ramp switches, noise, HPF cutoff/resonance, LPF
cutoff/resonance, filter envelope (IL/AL/attack/decay/
release), filter level, sine level, amp ADSR + gain, and
the touch controls (brilliance/level from velocity =
"initial", from aftertouch = "after"). The sine voices
bypass the filters and mix at the VCA, as in Bristol.

Memories
--------
1000 panel slots (145 devices each), persisted in the DAW
project state. Only four Bristol factory memories exist
(memory/cs80/cs800.mem, cs801, cs8011, cs8012), seeded at
locations 0, 1, 11, 12 exactly as shipped; your saved
memories are never overwritten. The panel buttons work
as Nick wrote them: upper/lower bank buttons (4) select
the bank, patch buttons (10) select the patch, Load
loads that layer, double-click Load loads everything,
double-click Save saves. Empty slots change nothing
(FRE), as in Bristol. Host MIDI program change also
recalls a slot.

The plugin does NOT start on a factory memory: all four
are silent as shipped (amp envelopes, sine and filter
levels at zero - part of the unfinished state), so the
startup patch is a completed sounding patch with both
layers on. Loading a factory slot will mostly silence
the synth, exactly as the shipped files dictate; that is
faithful, not a bug. cs800/cs801 also carry NaN values at
devices 132-134 as shipped; they are seeded as 0 so a
damaged slot cannot poison host parameters.

Playing
-------
8 voices x 2 layers, stereo (per-layer pan, channel mix),
velocity + channel aftertouch brilliance/level, sustain
pedal, CC123/CC120, panic on editor close. Pitch wheel
and the panel ribbon bend by the bend-range control
(device 66, 1-12 semitones). Mod wheel (CC1) deepens the
sub-oscillator vibrato. The panel keyboard is momentary
(release stops the note).

What was finished (vs Bristol 0.60.11 original)
----------------------------------------------
Original and verbatim: the Brighton panel
(brightonCS80.c, all panels, dispatch table, wave-level /
resonance / release shims, memory button logic), the
dual-layer voice chain order and brilliance/level/key
scaling formulas (bristolcs80.c operateOneCs80Channel),
cs80Controller scalings for devices 126/0..31, the CS-80
oscillator (cs80osc.c, 9 wavetable voices, sine bypass),
the CS-80 filter envelope (cs80env.c), filters, LFOs,
noise, ringmod and dimensionD chorus operators, and the
four factory memories.

Completed (Bristol left these partial):
1. Operator forwarding. cs80Controller returned 0 for
   every operator except 126, so ALL per-layer sliders
   (oscillator, filters, envelopes) never reached the
   sound in Bristol. They are forwarded to their operators
   now, exactly as in the finished Bristol synths.
2. Ring modulator. Operators sound[12..14] (LFO + ADSR +
   ringmod) were allocated but never operated, and its
   levers dispatched to a dummy. Wired to the panel
   labels ATT/DEC/DEPTH/SPEED/MOD, levers 53-57,
   on/off device 120.
3. Tremolo. sound[18] LFO was allocated, never operated.
   Wired to the Mods-panel SPEED/DEPTH knobs (136/137,
   shared with chorus as the panel labels say) and the
   TREM/ON rockers (142/144).
4. Chorus. Nick listed "VibraChorus" in the init comments
   but allocated no chorus operator. Added Bristol's
   dimensionD chorus operator, same SPEED/DEPTH knobs,
   CHOR/ON rockers (143/144).
   Touch response levers 72-75 (PITCH/SPEED/VCO/VCF,
   aftertouch into pitch and the sub-oscillator) were
   likewise dummies and are wired now.
5. Dummy devices. About 50 visible controls dispatched
   to the dummy 126/101. Completed with the functions
   Nick reserved in the brightonCS80.c header comment
   (per-layer env gain, nudge, env2-to-LPF, glide rate;
   global detune, LFO key sync, noise multi, LFO multi,
   nudge + depth) and the CS-80's own panel functions
   (ring/tremolo/chorus/touch above; mods-panel attack
   scale and sustain/layer/glide/portamento switches;
   bend range, mod-wheel depth, aftertouch amount;
   layer on/off, stereo width, master trim, curves,
   HPF/LPF link, env retrigger, legato/mono options).
   The full device
   map is in voice/voices/cs80_voice.h.
6. High-pass filter. Nick set filter param 6 (HP=2) but
   the default filter type ignores it (his "dummy filter"
   comment). The HPF is the Chamberlain HP mode of the
   same Bristol filter operator; the LPF stays
   Huovilainen, as in the Voyager port.
7. Glide. cs80Controller had glide (126/0) with no panel
   device. Wired to devices 65/89/105 + mods glide /
   portamento rockers (140/141).
8. Startup patch. Factory memories are silent (above);
   startup defaults are a completed sounding patch.
9. CS-80 envelope attack. cs80env.c adds the gain-table
   rate (a multiplier, ~1.0) instead of multiplying, so
   the attack knob did nothing; the port multiplies, as
   the sister envelope operator does. Flagged in
   voice/engines/cs80_envelope_engine.h.

Faithful Bristol quirks (not bugs of the port):
  - Transpose sliders step through the sweeps table
    (16'/8'/5-1/3'/4'/2-2/3'/2'), so each step is a
    large jump, as written in cs80osc.c.
  - The sub-oscillator waveform slider steps
    tri/ramp/saw/square/S&H/sine (cs80Controller case 20).
  - Resonance is scaled by the resonance-scale lever
    (device 71) through Nick's resonance shim, and
    releases by the mods-panel release scale (134),
    exactly as the panel code computes them.
  - BVG section-title letter garbling is verbatim
    Bristol font behaviour, also in the field-validated
    Juno port.

Source layout
-------------
brighton/   verbatim Bristol 0.60.11 libbrighton + libbvg +
            brightonCS80.c panel + headers
bitmaps/    verbatim Brighton XPM bitmaps (121; the
            texture cs80opts.xpm is stored as
            cs80opts_tex.xpm to avoid a BinaryData symbol
            collision and extracted to its real path)
voice/      bristolcs80.c dual-layer port + operators
            (cs80osc/cs80env/filter/lfo/noise/ringmod/
            dimensionD) + decoded cs80<N>.mem factory
Source/     JUCE processor/editor + Brighton platform
            layer (BrightonBackend.c replaces
            libbrightonX11, BrightonShim.c replaces the
            brighton.c app layer)
test/       native audit test (every device measured in
            the DSP, visible devices probed by real
            Brighton mouse, factory slots, memory,
            pedal/panic, panel keyboard, ribbon)
CMakeLists.txt, toolchain-mingw64.cmake
            build: cmake -B build -DBJ_BUILD_TESTS=ON for
            the native audit; Windows x64 VST3 via the
            llvm-mingw toolchain file. JUCE 7.0.12 is
            expected at ../JUCE (not included in the zip).

One Brighton window per process (Brighton globals): a
second instance's editor reuses the same panel.
