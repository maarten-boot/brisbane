#!/bin/sh
# Brisbane P4.6: Linux tarball for testers and beginners, from a build-vst3*.sh build
# (use a build-vst3-compat.sh build for others: runs on Ubuntu 24.04+, Debian 13+, Fedora 44/45, S-V12).
# usage: pack-linux.sh <builddir> <out.tar.gz>
# The tarball holds vst3/ (bundles), bin/ (standalone apps, when built), install.sh, README.txt, BUILD-ID.txt.
# Its install.sh: plugins to ~/.vst3, apps to ~/.local/bin, a menu entry per app, old bitmap cache removed;
# "./install.sh --uninstall" removes what it installed.
# Part of Brisbane (GPLv3); see ../../CREDITS.
set -eu
B=${1:?builddir}
OUT=${2:?out.tar.gz}
B=$(cd "$B" && pwd)
case $OUT in /*) ;; *) OUT=$PWD/$OUT ;; esac
TOP=$(cd "$(dirname "$0")/../.." && pwd)
W=$TOP/tmp/pack.$$
trap 'rm -rf "$W"' EXIT
rm -rf "$W"
mkdir -p "$W/stage" "$W/brisbane/vst3" "$W/brisbane/bin"
DESTDIR=$W/stage cmake --install "$B" --strip > "$W/install.log"

# bundles and apps, wherever the configured install dirs put them in the stage
find "$W/stage" -type d -name '*.vst3' ! -name '.*' -prune -exec cp -a {} "$W/brisbane/vst3/" \;
find "$W/stage" -type f -perm -u+x -path '*/bin/*' ! -path '*.vst3/*' -exec cp -a {} "$W/brisbane/bin/" \;
nv=$(ls "$W/brisbane/vst3" | wc -l)
na=$(ls "$W/brisbane/bin" | wc -l)
[ "$nv" -gt 0 ] || { echo "no .vst3 bundles in the install of $B"; exit 2; }
[ "$na" -gt 0 ] || rmdir "$W/brisbane/bin"

so=$(find "$W/brisbane/vst3" -name '*.so' | head -1)
id=$(strings "$so" | grep -m1 '^BRISBANE_BUILD ' || echo "BRISBANE_BUILD unknown (build before P4.5)")
echo "$id" > "$W/brisbane/BUILD-ID.txt"

cat > "$W/brisbane/install.sh" <<'EOF'
#!/bin/sh
# Brisbane: install the plugins (~/.vst3) and standalone apps (~/.local/bin, with menu entries) for this user.
# ./install.sh            install (replaces an earlier Brisbane install)
# ./install.sh --uninstall
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
V=$HOME/.vst3
A=$HOME/.local/bin
D=${XDG_DATA_HOME:-$HOME/.local/share}/applications
C=${XDG_CACHE_HOME:-$HOME/.cache}/brisbane
remove() {
	for b in "$HERE"/vst3/*.vst3; do rm -rf "$V/$(basename "$b")"; done
	if [ -d "$HERE/bin" ]; then
		for a in "$HERE"/bin/*; do
			n=$(basename "$a")
			rm -f "$A/$n" "$D/brisbane-$(echo "$n" | tr -c 'A-Za-z0-9\n' '-').desktop"
		done
	fi
	rm -rf "$C" # extracted bitmaps: made again from the new plugins
}
remove
if [ "${1:-}" = "--uninstall" ]; then
	echo "Brisbane removed."
	exit 0
fi
mkdir -p "$V"
cp -a "$HERE"/vst3/*.vst3 "$V/"
n=0
if [ -d "$HERE/bin" ]; then
	mkdir -p "$A" "$D"
	for a in "$HERE"/bin/*; do
		name=$(basename "$a")
		cp -a "$a" "$A/"
		f="$D/brisbane-$(echo "$name" | tr -c 'A-Za-z0-9\n' '-').desktop"
		{
			echo "[Desktop Entry]"
			echo "Type=Application"
			echo "Name=${name#Bristol - }"
			echo "GenericName=Synthesizer"
			echo "Comment=$name: Bristol synth emulation (Brisbane), plays with the default sound output and any MIDI keyboard"
			echo "Exec=\"$A/$name\""
			echo "Icon=audio-x-generic"
			echo "Terminal=false"
			echo "Categories=AudioVideo;Audio;Music;"
		} > "$f"
		n=$((n + 1))
	done
	command -v update-desktop-database >/dev/null && update-desktop-database "$D" 2>/dev/null || true
fi
echo "Installed $(ls "$HERE"/vst3 | wc -l) plugins in $V and $n apps in $A (menu: Sound & Video)."
if [ "$n" -gt 0 ] && ! /sbin/ldconfig -p 2>/dev/null | grep -q 'libasound\.so\.2 '; then
	echo "Note: the apps need ALSA's libasound.so.2 (every desktop has it). Install it with:"
	echo "  Ubuntu/Debian: sudo apt install libasound2t64 (Debian 12/older Ubuntu: libasound2)   Fedora: sudo dnf install alsa-lib"
fi
echo "Build: $(cat "$HERE/BUILD-ID.txt")"
EOF
chmod +x "$W/brisbane/install.sh"

cat > "$W/brisbane/README.txt" <<EOF
Brisbane: the Bristol synth emulations (Nick Copeland, GPLv3) as VST3 plugins and standalone apps,
from the Windows VST3 port by Retromelon's TOYZ. Source: https://github.com/maarten-boot/brisbane

Install:    ./install.sh            (this user only, no root)
Uninstall:  ./install.sh --uninstall
Plugins:    ~/.vst3 (rescan in your DAW)
Apps:       menu "Sound & Video", or ~/.local/bin; they play at once on the default sound output,
            with every MIDI keyboard that is plugged in (also later). Options > Audio/MIDI Settings
            to choose another device; Options > Contrast for the window colours.
            They need ALSA's libasound.so.2 (on every desktop; minimal systems: libasound2t64 / alsa-lib).
Which build: $(cat "$W/brisbane/BUILD-ID.txt")
             check an installed plugin: strings ~/.vst3/*Minimoog*.vst3/Contents/*/*.so | grep BRISBANE_BUILD
EOF

tar -C "$W" -czf "$OUT" brisbane
echo "$OUT: $nv plugins, $na apps; $id"
