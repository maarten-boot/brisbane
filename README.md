# Brisbane

Brisbane is a continuation of **Bristol/Brighton** 0.60.11, the synthesizer
emulation package by Nick Copeland, and of the **VST3 port** of its emulations by
Retromelon's TOYZ. The name is a play on Bristol and Brighton.

Status: test release 0.2.0 (Linux and Windows packages); see [CHANGELOG.md](CHANGELOG.md).

## Goals
1. The original Bristol builds and runs on a current Linux (gcc 15 / C23, PipeWire, JACK). **Done** (phases 1–2; phase 2b: clang-format style, clang build).
2. VST3 builds of the 40 synths, plus a standalone app for each (phases 3–4). **Done** for Linux (Ubuntu 24.04+, Debian 13+,
   Fedora 44+) and Windows x86_64, see `vst3-modern/README.md`; testing before the first release.
3. macOS, later.
4. A "super synth": documented modules and one dynamically configured engine holding all synths (phase 6).
5. Finish the emulations Bristol left unfinished (phase 7).

## Layout
| Path | Content |
|---|---|
| `bristol-0.60.11/` | Bristol 0.60.11 as released, untouched reference |
| `bristol-0.60.11-modern/` | the working tree: Bristol, modernised |
| `Bristol - VST3/` | the VST3 port by Retromelon's TOYZ, as delivered |
| `vst3-modern/` | the VST3 work tree: all 40 plugins in one CMake build (Linux; see its README.md) |
| `project-brisbane/` | plan, specification, tests, logs and helper tools |

Branch `main` holds the upstream imports only (tags `upstream-bristol-0.60.11`,
`upstream-vst3-2026-12-13`); work happens on `modernise`.

## Build plugins and apps
From the top folder (`make` alone lists everything):
```sh
make windows        # Windows plugins + apps (windows-vst, windows-bin: only one of them)
make linux          # Linux plugins + apps for Ubuntu 24.04+, Debian 13+, Fedora 44+ (linux-vst, linux-bin)
make dist           # both, packed into tmp/dist/
make windows-bin SYNTHS="MoogMinimoog SID"    # a subset; JOBS=4 for more parallel jobs
```
Windows needs llvm-mingw in `tmp/toolchains/`, Linux needs podman; details: [vst3-modern/README.md](vst3-modern/README.md).

## Build the original Bristol (Linux)
```sh
cd bristol-0.60.11-modern
./configure --prefix=$HOME/.local
make && make install
startBristol -mini -jack          # under PipeWire: pw-jack startBristol -mini -jack
```
Optional: `--enable-jack-session` (deprecated JACK API), `--without-rtkit`.

Program names, environment variables, file formats and the VST3 plugin IDs of
the originals are kept, so existing setups and host projects keep working.

## Credits
See [CREDITS](CREDITS).
- Bristol and Brighton: Nick Copeland, https://bristol.sourceforge.net/
- VST3 port: Retromelon's TOYZ, https://payhip.com/RetromelonsTOYZ
- Ideas for the module matrix and remote control: LMW-Synth, https://github.com/maarten-boot/software-synth-LMW

Brisbane is not associated with any manufacturer of the emulated instruments.
All names and trademarks belong to their owners.

## License
GNU General Public License version 3 or later, see [COPYING](COPYING), as for
Bristol and the VST3 port. Original copyright headers are kept; files changed by
Brisbane carry a dated modification notice, and the full history is in git.
