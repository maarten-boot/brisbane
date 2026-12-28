# vst3-modern: Brisbane VST3 build (Linux, Windows cross)

Work tree for the VST3 plugins (Plan Phase 3, Spec S-V1..S-V7).
The sources come from the Windows VST3 port by **Retromelon's TOYZ** (JUCE 7.0.12, GPLv3),
which builds on **Bristol/Brighton 0.60.11** by Nick Copeland (GPLv3+). See `../CREDITS`.
The delivered port stays untouched in `../Bristol - VST3/` as the reference.

## Build

Shortest: `make windows`, `make linux`, `make host` in the top folder (`make` lists all; `-vst` / `-bin` = only the
plugins / the apps). It calls the `build-vst3*.sh` scripts below (env `WHAT=all|vst|bin`, `JOBS`). By hand:

```sh
# from the repository top level
cmake -S vst3-modern -B tmp/v3 -G Ninja
cmake --build tmp/v3
```

- JUCE 7.0.12 is fetched by CMake FetchContent, pinned to commit `4f43011b` (tag 7.0.12).
  To use a local copy and skip the download, add
  `-DFETCHCONTENT_SOURCE_DIR_JUCE=$PWD/tmp/juce-7.0.12`. `project-brisbane/tools/build-vst3.sh` does that.
- Build a subset: `-DBRISBANE_SYNTHS="MoogMinimoog;SID"` (folder names below).
- Output: `tmp/v3/synths/<Folder>/<Target>_artefacts/Release/VST3/<name>.vst3/Contents/x86_64-linux/<name>.so`.
- Install (P3.5, Spec S-V6): `cmake --install tmp/v3 [--strip]` copies every bundle to `~/.vst3`.
  Other place: `-DBRISBANE_VST3_INSTALL_DIR=<dir>` (relative = under `--prefix`, e.g. `lib/vst3` with `--prefix /usr/local`);
  staging: `DESTDIR=<stage> cmake --install tmp/v3`. Check: `project-brisbane/tools/check-vst3-install.sh <builddir> <outdir>`.
- Linux build deps: X11, Xext, Xinerama, Xrandr, Xcursor, Xcomposite, freetype2, fontconfig, ALSA dev packages
  (Ubuntu names: `project-brisbane/tools/containers/build-u2404.Containerfile`).
- Linux runtime: libfreetype6 and libstdc++ to load; for the editor JUCE opens libX11, libXext, libXinerama, libXrandr,
  libXcursor, libXrender (and libXss if present) itself. All are on any X11 desktop.
- Plugins to give to others: build with `project-brisbane/tools/build-vst3-compat.sh <builddir>` (Ubuntu 24.04 container, rootless podman).
  They then run on Ubuntu 24.04+, Debian 13+ and Fedora 44/45 (Spec S-V12). A build on a newer system needs that system's glibc
  (26.04: glibc 2.43). Checks: `check-vst3-abi.sh <builddir>`, `check-vst3-distros.sh <builddir> <outdir>`.
- Diagnostic variants per synth: `-D<Target>_PRODUCT_NAME=... -D<Target>_PLUGIN_CODE=...` plus the
  global `-DBJ_NO_GUI=ON` or `-DBJ_ENABLE_LOG=ON` (these apply to every synth in the build: combine with `BRISBANE_SYNTHS`).
- Changed original files carry a dated notice (`project-brisbane/tools/modnotice.py`, GPLv3 §5a).
- Native tests: `-DBJ_BUILD_TESTS=ON` (Phase 4). Brighton teardown test: `-DBRISBANE_TEARDOWN_TEST=ON` (P4.4, see below).

## Layout

- `CMakeLists.txt`: top level; provides JUCE, adds `brighton/` and `synths/*`.
- `brighton/`: the one Brighton GUI library for all plugins (P3.2, Spec S-V3), built from
  `../bristol-0.60.11-modern/` (libbrighton + libbvg; panels per synth). `brighton/shim/`: the porter's
  platform shim (`brighton_compat.h`, `config.h`, `sys/wait.h`), one copy for all.
  `brisbane_add_brighton()` builds a synth's panel(s) and platform layer.
- `synths/<Folder>/`: copy of `Bristol - VST3/<Original>/source/` without its `brighton/` and `shim/`
  copies, with Brisbane changes marked `Brisbane:` in the files.
  Folder = plugin target without the `Bristol` prefix.

## Changes from the delivered port (P3.1)

- One top-level project instead of 40 standalone ones; `../JUCE` is no longer needed per synth.
- Targets `brighton`, `BrightonBitmaps` and `sidchip` renamed to `<Target>_brighton` etc. (names must be unique in one build).
- `BJ_PRODUCT_NAME` and `BJ_PLUGIN_CODE` are plain variables, not CACHE: as cache entries the first synth's name
  and code would be used for all 40.
- `shim/sys/wait.h`: empty only on Windows; elsewhere `#include_next` the system header.
- `CMAKE_POSITION_INDEPENDENT_CODE ON` (static helpers linked into the plugin `.so`).
- (P3.1 had C at gnu17 for the pristine brighton copies; gone in P3.2, C uses the compiler default, gnu23 on gcc 15.)
- PLUGIN_CODE and manufacturer code `RtTo` are unchanged, so hosts' saved projects still find the plugins (Spec S-N3).

## Changes in P3.2: one shared Brighton library

- The 40 copies of `brighton/` (libbrighton, libbvg, include, panel) and `shim/` are removed. Libbrighton and
  libbvg are built once (`brisbane_brighton`); each synth builds only its panel file(s) from
  `../bristol-0.60.11-modern/brighton/` plus `Source/BrightonBackend.c` and `Source/BrightonShim.c`.
- The porter's changes to the copies are carried into the modernised Bristol tree:
  - `libbrighton/brightonDevice.c`: no `devlocn[-1]` read for the panel configure event (index -1); was in the
    HammondB3, KorgPoly800 and Granular copies, now for all.
  - `brighton/brightonBassMaker.c`: page offset removed before `devlocn[]` (out-of-bounds read for pages 1..4).
  - CrumarBitOne keeps its own `Source/BrightonC.c` (allocator slack for the panel's `dispatch[239]` write):
    `brightonC.c` is the separate library `brisbane_brighton_alloc`, which CrumarBitOne leaves out (`NO_ALLOC`).
- `BRISTOL_VOICECOUNT=32` for all (was in 5 `config.h`, 3 CMakeLists and 10 `brighton_compat.h` copies).
- Brighton is compiled at `-O1` as before (the porter's choice), now with the compiler's default warnings (was `-w`).
- The synth library and the shared ones call each other (libbrighton calls the backend), so they are linked as
  one group: `$<LINK_GROUP:RESCAN,...>` (CMake 3.24), in `<Target>_BRIGHTON_LIBS`.
- GUI smoke test: `project-brisbane/tools/gui-smoke-vst3.sh <builddir> <outdir>` (mini-daw on Xvfb with xfwm4).

## Changes in P3.3: exports

- Each Linux module exports only `GetPluginFactory`, `ModuleEntry` and `ModuleExit`: linker version script
  `cmake/vst3-linux-exports.map` on every `<Target>_VST3` (set in the top-level CMakeLists, not on Windows/macOS).
  Before: about 533 symbols per module (Brighton C globals, voice code, libstdc++ instantiations).
- The Brighton libraries and SID's sidchip also compile with hidden visibility.
- Why: with a host that loads plugins `RTLD_GLOBAL`, a second Bristol plugin bound 462 of its own symbols
  to the first one (Minimoog then SID); now 0. Checks: `project-brisbane/tools/check-vst3-exports.sh <builddir>`,
  `check-vst3-coload.sh <builddir> <A> <B>`, `gui-smoke-vst3.sh <builddir> <outdir> A+B`.

## Changes in P3.5: install

- JUCE already writes the Linux bundle layout; JUCE's `COPY_PLUGIN_AFTER_BUILD` stays off.
- JUCE is fetched `EXCLUDE_FROM_ALL` (needs CMake 3.28), so `cmake --install` does not also install JUCE's SDK files and tools.
- `install(TARGETS <Target>_VST3 ...)` per synth into `<dir>/<name>.vst3/Contents/<arch>/`, component `vst3`,
  so `--strip` works (40 bundles: 248 MiB, stripped 215 MiB).
- Default dir: `~/.vst3` on Linux/BSD, `<prefix>/vst3` on Windows (copy to `%CommonProgramFiles%\VST3` there).

## Changes in P3.6: Windows cross build

```sh
# llvm-mingw 20261202 (UCRT) from github.com/mstorsjo/llvm-mingw, unpacked anywhere
LLVM_MINGW_DIR=/path/to/llvm-mingw-20261202-ucrt-ubuntu-22.04-x86_64 \
  project-brisbane/tools/build-vst3-win.sh $PWD/tmp/v3w            # or: cmake ... -DCMAKE_TOOLCHAIN_FILE=vst3-modern/cmake/toolchain-llvm-mingw.cmake
DESTDIR=$PWD/tmp/stage-win cmake --install tmp/v3w --prefix /x --strip   # bundles in tmp/stage-win/x/vst3
project-brisbane/tools/check-vst3-win.sh tmp/v3w tmp/t-v20         # T-V20, uses Wine
```
- One toolchain file for the project: `cmake/toolchain-llvm-mingw.cmake` (`LLVM_MINGW_DIR` from env or `-D`). The porter's
  per-synth `synths/*/toolchain-mingw64.cmake` (hard-coded path) were removed (user, 2026-12-16); the porter's
  READMEs in the synth folders still mention them.
- `cmake/PatchJuce.cmake`: removes a dead `AudioPluginInstance` template constructor from JUCE 7.0.12 at configure time
  (clang 23 rejects it; the porter did the same by hand). Idempotent, applied to whatever JUCE tree is used, all platforms.
- Modules: PE32+ DLL `<name>.vst3/Contents/x86_64-win/<name>.vst3`, static C++ runtime, imports only system DLLs and the UCRT,
  exports GetPluginFactory, InitDll, ExitDll. Copy the bundles to `%CommonProgramFiles%\VST3` on the PC.
- Build scripts use 2 parallel jobs by default (`JOBS=n` to change).

## Changes in P4.4: ASan, teardown, host automation

```sh
# ASan build (all 40, ~4 h at -j2): plugins and the native teardown tests
cmake -S vst3-modern -B tmp/v3asan -G Ninja -DFETCHCONTENT_SOURCE_DIR_JUCE=$PWD/tmp/juce-7.0.12 -DBRISBANE_TEARDOWN_TEST=ON \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo "-DCMAKE_C_FLAGS=-fsanitize=address -fno-omit-frame-pointer" \
  "-DCMAKE_CXX_FLAGS=-fsanitize=address -fno-omit-frame-pointer" -DCMAKE_EXE_LINKER_FLAGS=-fsanitize=address \
  -DCMAKE_SHARED_LINKER_FLAGS=-fsanitize=address -DCMAKE_MODULE_LINKER_FLAGS=-fsanitize=address
cmake --build tmp/v3asan -j2
project-brisbane/tools/check-brighton-teardown.sh tmp/v3asan tmp/t-v23                       # T-V23
ASAN_LOG_DIR=$PWD/tmp/t-v24/asan MINIDAW=$PWD/project-brisbane/tools/asan-minidaw.sh \
  project-brisbane/tools/minidaw-vst3.sh $PWD/tmp/v3asan $PWD/tmp/t-v24/md                    # T-V24 (also gui-smoke-vst3.sh)
```
- `brighton/teardown_test.c`: `Bristol<synth>_teardown <bitmap root> [cycles]`, native: `bjInitSynth`, `bjCreate`,
  `bjDestroy`, per cycle; each reopened framebuffer must equal the first (`BJ_FBDUMP=<dir>` writes them as PPM). Use
  RelWithDebInfo for the plugins: a Debug JUCE build stops on assertions, and a stale `_artefacts/Debug` folder is picked
  up by the test scripts. Leak per close: `LEAKS=1`, compare `CYCLES=1` with `CYCLES=3`.
- Fixed in the Bristol tree: libbrighton teardown use-after-free and double destroy; BitOne scratchpad overflow; Hammond
  callback overflow.
- Part B: editor close really closes the Brighton window. `bjDestroy()` counts the editors of the synth in the process
  (they share one window) and on the last close calls `brightonRemoveInterface()` and `bjFreeSynth()` (shim: frees the
  guiSynth's mem/seq/dispatch blocks, also the second manual's). To make a second window in one process work like the
  first: libbvg and the colour cache no longer keep the old window/palette; double-click timers, bitmaps, devices and the
  palette are freed with the window; `brighton/bj_template.c` restores the panel's static app template and the pot
  "wobble" angle before each new window; 27 panels reset their static variables at the top of their init (a no-op in
  native Bristol, where init runs once). Leak per close: 0 (was 0.7–4.3 MB).
- CrumarBitOne state also stores the parameter values its engine applied (`engineSnap`, `globalSnap`), so host
  changes made while no block ran survive save/reload (G19, Spec S-V14, T-V25).
- Bitmap root (G24): `bjCreate()` passes it to libbrighton with `brightonSetHome()`, which keeps its own copy. The
  plugins no longer call `setenv`/`_putenv_s("BRIGHTON")`: the host environment stays unchanged, and on Windows no
  cached `getenv()` pointer can dangle. Native Bristol still reads `$BRIGHTON`. Teardown-only ASan build (~10 min):
  the recipe in `project-brisbane/tools/check-brighton-teardown.sh` (only the `_teardown` targets).

## Changes in P4.5: mouse keyboard, build ID

- **Momentary mouse keyboard** (S-V15): Brighton keys latch, and the Minimoog keyboard (the only `BRIGHTON_KEY_PANEL` the port
  uses) presses every key a drag crosses. Its editor now calls `bjReleaseKeys()` (`brighton/bj_keys.c`): all keys off on mouse-up, all but
  the current one during a drag. Test: `-DBRISBANE_TEARDOWN_TEST=ON` builds `Bristol<synth>_keys` (T-V27):
  `tmp/mm/synths/MoogMinimoog/BristolMoogMinimoog_keys vst3-modern/synths/MoogMinimoog` (`OLD=1`: the porter's logic, fails).
- **Build ID** (S-V16): `cmake/BuildInfo.cmake` writes `brisbane_build_info.c` at configure time; every module and app links it.
  Which build is installed:

      strings ~/.vst3/"Bristol - Moog Minimoog.vst3"/Contents/x86_64-linux/*.so | grep BRISBANE_BUILD
      BRISBANE_BUILD_INFO=1 <host>      # prints the line to stderr when a plugin loads

  `build-vst3*.sh` configure on each run; a commit or checkout reconfigures on the next `cmake --build` by itself.
- **No-op builds**: `CMAKE_LINK_DEPENDS_USE_LINKER OFF`; the linker's dependency file split the spaced
  `libBristol - <synth>_SharedCode.a` name and every module relinked on every build.

## Changes in P4.6: standalone apps

- Every synth is also a program (`BRISBANE_STANDALONE`, default ON): `<builddir>/synths/<synth>/Bristol<synth>_artefacts/Release/Standalone/`.
  `common/BjStandaloneApp.cpp` (JUCE 7's default app plus): opens the sound server's ALSA device ("PipeWire" > "PulseAudio Sound Server" > "Default ALSA Output";
  a device saved in the settings wins; when it does not open, the sound server again, not JUCE's ALSA "default" fallback) and every MIDI input, also ones plugged in later; settings per synth in `~/.config/brisbane/<product>.settings`; a message if no output opens;
  SIGTERM/SIGINT quit cleanly; stderr reports the device and each MIDI input (`brisbane standalone: ...`).
- Contrast (`common/BjContrast.h`): frame, Options menu and settings dialog black on white; Options > Contrast or
  `~/.config/brisbane/standalone.conf` (`contrast = AA|AAA|Max|<ratio>`, LF line ends); `<app> --contrast-report` lists every pair.
- Install: apps to `~/.local/bin`, menu entries to `~/.local/share/applications` (`BRISBANE_APP_INSTALL_DIR`,
  `BRISBANE_DESKTOP_INSTALL_DIR`). Apps need libasound.so.2 besides the plugins' libraries (S-V12). `project-brisbane/tools/pack-linux.sh <builddir> <out.tar.gz>`: tarball with `install.sh`.
- Tests: `project-brisbane/tools/check-standalone.sh` (T-V29, T-V30), `--contrast-report` (T-V31).
- Windows (P4.6.5, `build-vst3-win.sh`): `<product>.exe`, linked `-static` (only system DLLs + UCRT, Windows 10+); `cmake --install
  --component app` puts them in `<prefix>/bin`. JUCE 7.0.12's `juce_AudioSampleBuffer.h` needs `<type_traits>`, which llvm-mingw's libc++
  does not pull in for the app sources: forced `-include type_traits` on MinGW app targets only. Test: `check-standalone-win.sh` (T-V32, Wine).
  `project-brisbane/tools/pack-win.sh <builddir> <out.zip>`: zip with `install.cmd` (plugins to `%CommonProgramFiles%\VST3\Brisbane`,
  apps to `%ProgramFiles%\Brisbane` + Start menu; `/uninstall`).

## Changes in P4.7: Simple, Schematic and window views

- Every editor is a `common/BjEditorHost.h` header (name, Preset, Compact/Normal, Classic | Simple | Schematic, Contrast,
  Options on Linux apps) around one of three views. Classic = the Brighton panel. Mixer: Classic only.
- Simple (`common/BjSimpleView.h`, Spec S-V19): built from the host parameters; layers and modules from the names
  (`common/BjModules.h`, LMW unit tints, placeholders hidden), faders, On/Off buttons, choice boxes; on-screen keyboard
  (`BjKeyboardPanel.h`, notes through `BjUiKeys.h`); Preset box from Bristol memories (`BjPresets.h`, `brighton/bj_memory.c`).
- Schematic (`common/BjSchematic.h` data, `BjSchematicView.h` drawing, S-V20): per-synth `brisbaneSchematic()` in each
  `PluginEditor.cpp` (39 synths, not Mixer); live lines from the parameters; a click opens the module in the Simple view.
- Window (S-V21, standalone): fills the work area in Simple / Schematic, Classic fits the panel; Linux uses the window
  manager's frame (EWMH maximise via dlopen'd libX11); hooks between window and editor in `common/BjWindowHooks.h`.
- State properties: `bjView`, `bjSize`, `bjKeys`, `bjPreset`, `bjSchLayer`; `standalone.conf` keys `view`, `size`, `keyboard`.
- Tests: `project-brisbane/tools/check-simple-view.sh`, `check-presets.sh`, `check-schematic-view.sh`,
  `check-window-view.sh`, `check-bjmodules.cpp`, `check-schematic.cpp` (T-V39..T-V54).

## Code style (release preparation, 2026-12-24/25)

- `.clang-format`: C++ files in the `common/` style (Allman, 4 spaces, 120 columns, `float* p`, `(float) x`), C files in
  the Bristol tree's style; braces on every control body; long string literals are not split. `.clang-format-ignore`
  lists the generated or hand-laid tables (BitmapManifest.h, blo_tables.h, Hammond tables).
- Run `clang-format -i` on the files you touch. The bulk reformat commits are in `../.git-blame-ignore-revs`
  (`git config blame.ignoreRevsFile .git-blame-ignore-revs`).
- `common/BjPresets.h`: a synth may set `PresetBackend::loadPhase` to know when a preset load sets its parameters
  (Bit One: no footage exclusivity during a load, as Bristol's memory load).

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
