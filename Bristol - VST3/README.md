# Bristol VST3 — Classic Synthesizer Emulations for Every DAW

**40 classic synthesizers, organs and electric pianos as VST3 plugins for Windows.**
Works in **every DAW** that supports VST3 — FL Studio, Ableton Live, Cubase, Studio One, REAPER, Bitwig, Cakewalk, and more.

## About

[Bristol](https://bristol.sourceforge.net/) is a legendary open-source synthesizer emulation package created by **Nick Copeland**. For over two decades it has recreated classic instruments — Minimoog, Juno-106, Prophet-5, Jupiter-8, DX7, Hammond B3 and many more — with photo-realistic panels drawn by its companion graphics engine, **Brighton**.

Bristol was written for Linux and was never available on Windows or as a plugin. This project converts the **original Bristol and Brighton code** into native **VST3 plugins**: the real panels, the real bitmaps, the real synth engines and the real factory presets, wrapped for modern DAWs. Nothing was redrawn or reinvented — only the platform layer was replaced so Bristol can finally live inside your DAW.

The conversion was made by **Retromelon's TOYZ** with **[Muse](https://muse.ai)**.

## The Synths (40)

| | | | |
|---|---|---|---|
| ARP 2600 | ARP Axxe | ARP Odyssey | ARP Solina String Ensemble |
| BME-700 | BassMaker | Crumar Bit One | Crumar Roadrunner |
| Crumar Stratus | Crumar Trilogy | EMS Synthi AKS | Granular |
| Hammond B3 | Hammond Organ | Korg MS-20 | Korg Mono-Poly |
| Korg Poly-800 | Korg Polysix | Mixer | Moog Memorymoog |
| Moog Minimoog | Moog Sonic Six | Moog Voyager | Moog Voyager Blue Ice |
| Oberheim OB-X | Oberheim OB-Xa | Sequential Prophet-52 | Realistic MG-1 Concertmate |
| Rhodes Bass Piano | Rhodes Stage 73 | Roland Juno-106 | Roland Jupiter-8 |
| SID | Sequential Pro-One | Sequential Prophet-10 | Sequential Prophet-5 |
| Vox Continental | Vox Continental 300 | Yamaha CS-80 | Yamaha DX7 |

Each synth ships in its own folder (`Bristol - <Brand> <Name>`) with the `.vst3` plugin, its README, and its complete source code.

A few instruments were unfinished in the original Bristol (MS-20, BassMaker, Mixer, Granular, Synthi AKS, CS-80). They were completed using Bristol's own operators, specifications and code conventions, and are documented as such in their READMEs.

## Installation

1. Copy the `.vst3` folders you want into:
   `C:\Program Files\Common Files\VST3\`
2. Rescan plugins in your DAW.
3. Load them as instruments — they play from your MIDI keyboard or piano roll like any other synth.

Windows 64-bit. No installer, no account, no dongle. Free.

## Notes

- Presets are Bristol's original factory memories.
- One Brighton panel window per DAW process: if a panel looks blank, close the other Bristol editor and reopen it.
- Every plugin was audited control-by-control against the original Bristol source.

## Credits

- **Bristol & Brighton** — created by **Nick Copeland**
  - Website: https://bristol.sourceforge.net/
  - SourceForge project: https://sourceforge.net/projects/bristol/
  - Contact: nickycopeland@hotmail.com
- **VST3 conversion** — **Retromelon's TOYZ**, made with [Muse](https://muse.ai)
  - Free plugins for producers, by a producer: https://payhip.com/RetromelonsTOYZ

All synthesizer names are trademarks of their respective owners. This is an independent emulation project, not affiliated with or endorsed by the original manufacturers.

## License

Bristol is free software under the **GNU General Public License**. This conversion is distributed under the same license, with full source code included for every plugin. See the license files in each synth's source folder.
