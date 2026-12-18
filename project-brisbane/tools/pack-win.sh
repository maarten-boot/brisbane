#!/bin/sh
# Brisbane P4.6.5: Windows zip for testers, from a build-vst3-win.sh build (llvm-mingw, x86_64, Windows 10+).
# usage: pack-win.sh <builddir> <out.zip>
# The zip holds brisbane\ with vst3\ (bundles), bin\ (standalone apps, when built), install.cmd, README.txt, BUILD-ID.txt.
# Its install.cmd (asks for administrator rights): plugins to %CommonProgramFiles%\VST3\Brisbane (the standard VST3 folder,
# scanned by FL Studio and other hosts), apps to %ProgramFiles%\Brisbane with Start menu entries, old bitmap cache
# (%TEMP%\bristol-*-brighton) removed; "install.cmd /uninstall" removes what it installed.
# Text files get CRLF line ends.
# Part of Brisbane (GPLv3); see ../../CREDITS.
set -eu
B=${1:?builddir}
OUT=${2:?out.zip}
B=$(cd "$B" && pwd)
case $OUT in /*) ;; *) OUT=$PWD/$OUT ;; esac
TOP=$(cd "$(dirname "$0")/../.." && pwd)
grep -q 'CMAKE_SYSTEM_NAME:.*=Windows\|toolchain-llvm-mingw' "$B/CMakeCache.txt" || { echo "$B is not a Windows build"; exit 2; }
command -v zip > /dev/null || { echo "missing zip"; exit 2; }
W=$TOP/tmp/packwin.$$
trap 'rm -rf "$W"' EXIT
rm -rf "$W"
mkdir -p "$W/stage" "$W/brisbane/vst3" "$W/brisbane/bin"
cmake --install "$B" --prefix "$W/stage" --strip > "$W/install.log"

find "$W/stage" -type d -name '*.vst3' ! -name '.*' -prune -exec cp -a {} "$W/brisbane/vst3/" \;
find "$W/stage" -type f -name '*.exe' ! -path '*.vst3/*' -exec cp -a {} "$W/brisbane/bin/" \;
nv=$(ls "$W/brisbane/vst3" | wc -l)
na=$(ls "$W/brisbane/bin" | wc -l)
[ "$nv" -gt 0 ] || { echo "no .vst3 bundles in the install of $B"; exit 2; }
[ "$na" -gt 0 ] || rmdir "$W/brisbane/bin"

extra=$(find "$W/brisbane/vst3" -type f ! -path '*/Contents/x86_64-win/*.vst3')
[ -z "$extra" ] || { echo "bundles hold more than the module (install.cmd copies only that): $extra"; exit 2; }
m=$(find "$W/brisbane/vst3" -path '*/x86_64-win/*.vst3' -type f | head -1)
id=$(strings "$m" | grep -m1 '^BRISBANE_BUILD ' || echo "BRISBANE_BUILD unknown (build before P4.5)")
echo "$id" > "$W/brisbane/BUILD-ID.txt"

crlf() { sed 's/$/\r/' > "$1"; }

crlf "$W/brisbane/install.cmd" <<'EOF'
@echo off
rem Brisbane: install the VST3 plugins and the standalone apps for all users of this PC.
rem   install.cmd              install (replaces an earlier Brisbane install)
rem   install.cmd /uninstall   remove
setlocal EnableExtensions
set "HERE=%~dp0"
set "V=%CommonProgramFiles%\VST3\Brisbane"
set "A=%ProgramFiles%\Brisbane"
set "M=%ProgramData%\Microsoft\Windows\Start Menu\Programs\Brisbane"

net session >nul 2>&1
if errorlevel 1 (
  echo Brisbane needs administrator rights to write to "%CommonProgramFiles%\VST3". Asking for them...
  powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -ArgumentList '%* /pause' -Verb RunAs"
  exit /b
)

rem remove an earlier install (also bundles of the same name directly in VST3, from a manual copy)
if exist "%V%" rmdir /s /q "%V%"
rem wildcards only relative to pushd: Wine's for does not expand a quoted absolute pattern
set rc=0
pushd "%HERE%vst3"
for /d %%b in (*.vst3) do if exist "%CommonProgramFiles%\VST3\%%~nxb" rmdir /s /q "%CommonProgramFiles%\VST3\%%~nxb"
popd
if exist "%A%" rmdir /s /q "%A%"
if exist "%M%" rmdir /s /q "%M%"
pushd "%TEMP%"
for /d %%c in (bristol-*-brighton) do rmdir /s /q "%%~fc"
popd

if /i "%~1"=="/uninstall" (
  echo Brisbane removed.
  goto :end
)

rem a bundle is <name>.vst3\Contents\x86_64-win\<name>.vst3 and nothing else (copy, not xcopy: also works under Wine)
mkdir "%V%"
set /a nv=0
pushd "%HERE%vst3"
for /d %%b in (*.vst3) do (
  mkdir "%V%\%%~nxb\Contents\x86_64-win"
  copy /y "%%~fb\Contents\x86_64-win\%%~nxb" "%V%\%%~nxb\Contents\x86_64-win\" >nul || (popd & goto :fail)
  set /a nv+=1
)
popd
set /a na=0
if exist "%HERE%bin" (
  mkdir "%A%"
  mkdir "%M%"
  copy /y "%HERE%bin\*.exe" "%A%\" >nul || goto :fail
  copy /y "%HERE%README.txt" "%A%" >nul
  copy /y "%HERE%BUILD-ID.txt" "%A%" >nul
  pushd "%A%"
  for %%a in (*.exe) do (
    set /a na+=1
    powershell -NoProfile -Command "$s=(New-Object -ComObject WScript.Shell).CreateShortcut('%M%\%%~na.lnk'); $s.TargetPath='%%~fa'; $s.WorkingDirectory='%A%'; $s.Save()" >nul 2>&1
  )
  popd
)
echo Installed %nv% plugins in "%V%"
echo and %na% apps in "%A%" (Start menu: Brisbane).
echo Rescan plugins in your DAW. Build:
type "%HERE%BUILD-ID.txt"
goto :end

:fail
echo Install FAILED.
set rc=1
:end
rem exit code: 0 done, 1 failed (not the find below)
echo %* | find /i "/pause" >nul && pause
endlocal & exit /b %rc%
EOF

crlf "$W/brisbane/README.txt" <<EOF
Brisbane: the Bristol synth emulations (Nick Copeland, GPLv3) as VST3 plugins and standalone apps,
from the Windows VST3 port by Retromelon's TOYZ. Source: https://github.com/maarten-boot/brisbane
Windows 10 or 11, 64-bit. Test build: not signed.

Before:     right-click the zip > Properties > tick "Unblock" > OK, then extract it
            (otherwise Windows SmartScreen asks before each app: "More info" > "Run anyway").
Install:    double-click install.cmd (asks for administrator rights)
Uninstall:  install.cmd /uninstall   (from a command prompt in this folder)
Plugins:    (C:\\Program Files\\Common Files\\VST3\\Brisbane);
            FL Studio: Options > Manage plugins > Find more plugins (or "Start scan").
Apps:       Start menu "Brisbane", or C:\\Program Files\\Brisbane; they play at once on the default sound output,
            with every MIDI keyboard that is plugged in. Options > Audio/MIDI Settings to choose another device
            (ASIO is not built in: Windows Audio / DirectSound); Options > Contrast for the window colours.
            Settings: %APPDATA%\\brisbane. Panel bitmaps are unpacked to %TEMP%\\bristol-*-brighton.
No install: the apps also run straight from the bin folder; a plugin folder can be copied by hand into
            C:\\Program Files\\Common Files\\VST3.
Which build: $id
EOF
cp "$W/brisbane/BUILD-ID.txt" "$W/id.tmp"
sed 's/$/\r/' "$W/id.tmp" > "$W/brisbane/BUILD-ID.txt"

rm -f "$OUT"
(cd "$W" && zip -qr -9 "$OUT" brisbane)
echo "$OUT: $nv plugins, $na apps; $id"
