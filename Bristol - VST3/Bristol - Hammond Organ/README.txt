Bristol - Hammond Organ
=======================

A JUCE VST3 port of the Bristol 0.60.11 Hammond organ
emulation (Brighton GUI "hammond", engine
bristolhammond.c). The original Bristol/Brighton code is
compiled verbatim; only the platform layer (X11
window/events, engine socket) is replaced by JUCE. Full
source is included in this zip (GPLv3, like Bristol
itself; JUCE splash screen disabled).

Install
-------
Copy the "Bristol - Hammond Organ.vst3" folder into your
VST3 plugin folder, e.g. C:\Program Files\Common Files\VST3\
on Windows, then rescan plugins in your DAW.

The panel
---------
The window is the real Brighton Hammond panel (808x259):
drawbars on the left, Modulations top-right, Memories
bottom-right, Volume knob at the far right. There is no
panel keyboard in Bristol's Hammond - play it from your
MIDI keyboard / piano roll.

Drawbars (levels 0-7, as in Bristol): 16', 5 1/3', 8', 4',
2 2/3', 2', 1 3/5', 1 1/3', 1'.

Modulations rockers: Leslie on, Leslie fast/slow, vibrato
selector knob (V1/V2/V3 depths), vibrato on, vibrato/
chorus, percussion 4' and 2 2/3', grooming (attack
slow/normal), percussion decay slow/fast, reverb I/II
(combined levels), key click, bright, overdrive.

The OPTS button in the Memories panel swaps the drawbars
for the Options panel: Leslie type (SEPARATE / SYNC /
NO BASS) and rotor BREAK, crossover, inertia, fast
(H-FREQ/H-DEPTH/H-PHASE) and slow (L-FREQ/L-DEPTH/
L-PHASE) Leslie knobs, overdrive level, vibrato depth
knobs, percussion decay and grooming attack values,
PREACHER and COMPRESS switches, bright form selector,
click level and reverb level knobs.

PREACHER switches the oscillator to Bristol's tonewheel
generator model (thesermon.c: 91 tonewheels, foldback,
crosstalk, bus contact delays and click pulses, profile
from Bristol's memory/profiles/tonewheel). COMPRESS
rebuilds the tonewheel templates with Bristol's cubic
compression. BRIGHT selects the bright sine forms /
bright tonewheel set.

Memories
--------
1000 slots, persisted in the DAW project state. Factory
slots 1-2 are Bristol's hammond1.mem and hammond2.mem,
seeded only when no slot is occupied (your saved memories
are never overwritten). Bristol ships no hammond0.mem, so
slot 0 is empty (FRE) exactly as in Bristol, and the
plugin starts on slot 1 so it sounds straight away. Use
the Memories digits + Load/Save, memory up/down search,
or host MIDI program change to recall a slot (empty slot
= nothing changes).

Playing
-------
32-voice polyphonic organ, stereo out (Leslie + reverb
always in the chain, as in Bristol: Leslie "off" is a
stopped/slowly turning rotor, not a bypass). Sustain
pedal, pitch wheel +/-2 semitones (wavetable mode; the
preacher tonewheels are fixed-pitch, as in Bristol),
modwheel CC1 offsets the Leslie speed, foot pedal CC4 is
the organ gain (defaults fully open so the organ sounds
at startup; Bristol leaves it at zero until a pedal
moves). CC123/CC120 and panic on editor close.

Faithful Bristol quirks (not bugs of the port):
  - Drawbar encoding: the panel sends cont*8+value but
    the engine decodes parm/9 (the B3 panel uses cont*9),
    so drawbar levels land on shifted buses and all-zero
    sliders still sound. Kept verbatim.
  - The "reverb" rockers/knobs drive the Leslie feedback,
    not the reverb operator, which always runs at its
    Bristol reset defaults. Kept verbatim.
  - Vibrato chorus depth, once engaged, stays engaged
    when the rocker is switched back (hammondchorus.c has
    no depth-0 case). Before first engagement the vibrato
    passes dry.
  - Leslie type is the last Options type button that is
    on; with none on the rotor stays stopped even with
    the Leslie rocker on (factory slot 1 is like this).
  - Preacher volume stealing: the damp parameter is never
    sent by the panel and stays 0, so a tonewheel tap is
    zeroed after its first use in each block.
  - One Brighton window per process: a second instance's
    editor reuses the same panel (Brighton globals).
  - bitmaps/hbuttons/rockerred.xpm is referenced by
    libbrighton as a default but does not exist in
    Bristol 0.60.11; the Hammond panel has no such
    device, so it is not invented here.

Audit: test/hammond_audit_test.cpp, 55/55 checks
(startup, factory memories, every device group measured
in the DSP, Brighton mouse probes, memory persistence,
pedal/panic). Windows x64 VST3, static runtime.
