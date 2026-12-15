# vst3-modern: Brisbane VST3 build (Linux, Windows cross later)

Work tree for the VST3 plugins (Plan Phase 3, Spec S-V1..S-V7).
The sources come from the Windows VST3 port by **Retromelon's TOYZ** (JUCE 7.0.12, GPLv3),
which builds on **Bristol/Brighton 0.60.11** by Nick Copeland (GPLv3+). See `../CREDITS`.
The delivered port stays untouched in `../Bristol - VST3/` as the reference.

## Build

```sh
# from the repository top level
cmake -S vst3-modern -B tmp/v3 -G Ninja
cmake --build tmp/v3
```

- JUCE 7.0.12 is fetched by CMake FetchContent, pinned to commit `4f43011b` (tag 7.0.12).
  To use a local copy and skip the download, add
  `-DFETCHCONTENT_SOURCE_DIR_JUCE=$PWD/tmp/juce-7.0.12`. `project-bristol/tools/build-vst3.sh` does that.
- Build a subset: `-DBRISBANE_SYNTHS="MoogMinimoog;SID"` (folder names below).
- Output: `tmp/v3/synths/<Folder>/<Target>_artefacts/Release/VST3/<name>.vst3/Contents/x86_64-linux/<name>.so`.
- Linux build deps: X11, Xext, Xinerama, Xrandr, Xcursor, freetype2, fontconfig, ALSA dev packages.
- Diagnostic variants per synth: `-D<Target>_PRODUCT_NAME=... -D<Target>_PLUGIN_CODE=...` plus the
  global `-DBJ_NO_GUI=ON` or `-DBJ_ENABLE_LOG=ON` (these apply to every synth in the build: combine with `BRISBANE_SYNTHS`).
- Changed original files carry a dated notice (`project-bristol/tools/modnotice.py`, GPLv3 §5a).
- Native tests: `-DBJ_BUILD_TESTS=ON` (Phase 4).

## Layout

- `CMakeLists.txt`: top level; provides JUCE and adds `synths/*`.
- `synths/<Folder>/`: copy of `Bristol - VST3/<Original>/source/`, with Brisbane changes marked `Brisbane:` in the files.
  Folder = plugin target without the `Bristol` prefix.

## Changes from the delivered port (P3.1)

- One top-level project instead of 40 standalone ones; `../JUCE` is no longer needed per synth.
- Targets `brighton`, `BrightonBitmaps` and `sidchip` renamed to `<Target>_brighton` etc. (names must be unique in one build).
- `BJ_PRODUCT_NAME` and `BJ_PLUGIN_CODE` are plain variables, not CACHE: as cache entries the first synth's name
  and code would be used for all 40.
- `shim/sys/wait.h`: empty only on Windows; elsewhere `#include_next` the system header.
- `CMAKE_POSITION_INDEPENDENT_CODE ON` (static helpers linked into the plugin `.so`).
- **Temporary:** C code compiles as gnu17, because the brighton copies are pristine 0.60.11 C. P3.2 replaces
  the 40 copies with one library built from the modernised `bristol-0.60.11-modern/` code.
- PLUGIN_CODE and manufacturer code `RtTo` are unchanged, so hosts' saved projects still find the plugins (Spec S-N3).

## Synths

| Folder | Plugin target | Original folder in `Bristol - VST3/` | PLUGIN_CODE |
|---|---|---|---|
| `Arp2600` | BristolArp2600 | Bristol - ARP 2600 | `Bs26` |
| `ArpAxxe` | BristolArpAxxe | Bristol - ARP Axxe | `BsAx` |
| `ArpOdyssey` | BristolArpOdyssey | Bristol - ARP Odyssey | `BsOd` |
| `ArpSolinaStringEnsemble` | BristolArpSolinaStringEnsemble | Bristol - ARP Solina String Ensemble | `BsSo` |
| `BassMaker` | BristolBassMaker | Bristol - BassMaker | `BsBM` |
| `Bme700` | BristolBme700 | Bristol - BME-700 | `BsB7` |
| `CrumarBitOne` | BristolCrumarBitOne | Bristol - Crumar Bit One | `BsB1` |
| `CrumarRoadrunner` | BristolCrumarRoadrunner | Bristol - Crumar Roadrunner | `BsRR` |
| `CrumarStratus` | BristolCrumarStratus | Bristol - Crumar Stratus | `BsSt` |
| `CrumarTrilogy` | BristolCrumarTrilogy | Bristol - Crumar Trilogy | `BsCT` |
| `EmsSynthiAks` | BristolEmsSynthiAks | Bristol - EMS Synthi AKS | `BsAk` |
| `Granular` | BristolGranular | Bristol - Granular | `BsGR` |
| `HammondB3` | BristolHammondB3 | Bristol - Hammond B3 | `BsHB` |
| `HammondOrgan` | BristolHammondOrgan | Bristol - Hammond Organ | `BsHm` |
| `Juno` | BristolJuno | Bristol - Roland Juno 106 | `BjJ1` |
| `KorgMonoPoly` | BristolKorgMonoPoly | Bristol - Korg Mono-Poly | `BsMP` |
| `KorgMs20` | BristolKorgMs20 | Bristol - Korg MS-20 | `BsM2` |
| `KorgPoly800` | BristolKorgPoly800 | Bristol - Korg Poly-800 | `BsP8` |
| `KorgPolysix` | BristolKorgPolysix | Bristol - Korg Polysix | `BsP6` |
| `Mixer` | BristolMixer | Bristol - Mixer | `BsMx` |
| `MoogMemorymoog` | BristolMoogMemorymoog | Bristol - Moog Memorymoog | `BsMm` |
| `MoogMinimoog` | BristolMoogMinimoog | Bristol - Moog Minimoog | `BmM1` |
| `MoogSonicSix` | BristolMoogSonicSix | Bristol - Moog Sonic Six | `BsS6` |
| `MoogVoyagerBlueIce` | BristolMoogVoyagerBlueIce | Bristol - Moog Voyager Blue Ice | `BsBI` |
| `MoogVoyager` | BristolMoogVoyager | Bristol - Moog Voyager | `BsVy` |
| `OberheimObxa` | BristolOberheimObxa | Bristol - Oberheim OB-Xa | `BsXA` |
| `OberheimObx` | BristolOberheimObx | Bristol - Oberheim OB-X | `BsOX` |
| `Prophet52` | BristolProphet52 | Bristol - Prophet-52 | `Bs52` |
| `RealisticMg1Concertmate` | BristolRealisticMg1Concertmate | Bristol - Realistic MG-1 Concertmate | `BsMG` |
| `RhodesBassPiano` | BristolRhodesBassPiano | Bristol - Rhodes Bass Piano | `BsRB` |
| `RhodesStage73` | BristolRhodesStage73 | Bristol - Rhodes Stage 73 | `BsR7` |
| `RolandJupiter8` | BristolRolandJupiter8 | Bristol - Roland Jupiter-8 | `BsJ8` |
| `SequentialProOne` | BristolSequentialProOne | Bristol - Sequential Pro-One | `BsP1` |
| `SequentialProphet10` | BristolSequentialProphet10 | Bristol - Sequential Prophet-10 | `Bs10` |
| `SequentialProphet5` | BristolSequentialProphet5 | Bristol - Sequential Prophet-5 | `BsP5` |
| `SID` | BristolSID | Bristol - SID | `BsSD` |
| `VoxContinental300` | BristolVoxContinental300 | Bristol - Vox Continental 300 | `BvV3` |
| `VoxContinental` | BristolVoxContinental | Bristol - Vox Continental | `BvVc` |
| `YamahaCS80` | BristolYamahaCS80 | Bristol - Yamaha CS-80 | `BsCS` |
| `YamahaDX7` | BristolYamahaDX7 | Bristol - Yamaha DX7 | `BsDX` |
