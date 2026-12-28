#!/bin/bash
# T-V34 [S-V13] (G16): a failed bitmap extraction is retried on the next editor open, in the same host process.
# usage: check-bitmap-retry.sh <builddir> <outdir> [synth...]     (default: MoogMinimoog)
# Per synth: mini-daw on Xvfb with --remote (HTTP, own port), cache dir <W>/home/.cache/brisbane; the synth's
# bitmap dir is made read-only before the first editor open (extraction fails: 0 files, the editor shows its message,
# the host lives), then writable; the second editor open must extract the full manifest (old code: 0, cached failure).
# env: MINIDAW (default ../mini-daw/build/src/mini-daw), WM (default xfwm4 --compositor=off), TMO (s per wait-for, 60)
# Output: <outdir>/<synth>/{steps.txt, mini-daw.log, stdout.log}, <outdir>/summary.txt
set -u
TOP=$(cd "$(dirname "$0")/../.." && pwd)
MINIDAW=${MINIDAW:-$TOP/../mini-daw/build/src/mini-daw}
TMO=${TMO:-60}
B=$(cd "$1" && pwd); O=$2; shift 2
[ -x "$MINIDAW" ] || { echo "no mini-daw at $MINIDAW (set MINIDAW)"; exit 2; }
mkdir -p "$O"; O=$(cd "$O" && pwd)
[ $# -eq 0 ] && set -- MoogMinimoog

DISP=:${DISP:-$((80 + RANDOM % 9))}
Xvfb $DISP -screen 0 1920x1200x24 > "$O/xvfb.log" 2>&1 & XV=$!
sleep 1
export DISPLAY=$DISP
WM=${WM:-xfwm4 --compositor=off}
$WM > "$O/wm.log" 2>&1 & WMP=$!
MD=""
trap 'kill $MD $WMP $XV 2>/dev/null' EXIT
sleep 2

# cmd <port> <line>: one mini-daw command over HTTP; rc 0 when it worked
cmd() {
	local r
	r=$(curl -s -m $((TMO + 30)) -X POST -H 'Content-Type: application/json' \
		--data "$(python3 -c 'import json,sys; print(json.dumps({"line": sys.argv[1]}))' "$2")" \
		"http://127.0.0.1:$1/api/command")
	echo "> $2  => $r" >> "$W/steps.txt"
	echo "$r" | grep -qiE '"ok" *: *true'
}
nbit() { find "$1" -path '*-brighton/bitmaps/*' -type f 2>/dev/null | wc -l; }

: > "$O/summary.txt"
for p in "$@"; do
	W="$O/$p"; rm -rf "$W"; mkdir -p "$W/home" "$W/tmp" "$W/cfg" "$W/takes" "$W/vst3"
	: > "$W/steps.txt"
	bundle=$(find "$B/synths/$p" -path '*/VST3/*.vst3' -prune -name '*.vst3' 2>/dev/null | head -1)
	[ -n "$bundle" ] || { echo "NOBUNDLE $p" | tee -a "$O/summary.txt"; continue; }
	name=$(basename "$bundle" .vst3)
	ln -sfn "$bundle" "$W/vst3/"
	want=$(grep -oE '\{ *"bitmaps/[^"]+"' "$TOP/vst3-modern/synths/$p/Source/BitmapManifest.h" | sort -u | wc -l)
	# the editor's dir name: bjCacheRoot().getChildFile("bristol-...-brighton") in its PluginEditor.cpp
	sub=$(grep -oE '"bristol-[^"]*-brighton"' "$TOP/vst3-modern/synths/$p/Source/PluginEditor.cpp" | head -1 | tr -d '"')
	cache="$W/home/.cache/brisbane"; mkdir -p "$cache/$sub"; chmod 555 "$cache/$sub"
	port=$((7900 + RANDOM % 900))
	cat > "$W/cfg/config.ini" <<-EOF
	[audio]
	input_device = (none)
	output_device = (none)
	[recording]
	folder = "$W/takes"
	[instruments]
	folder1 = "$W/vst3"
	[remote]
	enabled = true
	port = $port
	EOF
	HOME="$W/home" XDG_CONFIG_HOME= XDG_CACHE_HOME= TMPDIR="$W/tmp" "$MINIDAW" --config "$W/cfg/config.ini" --remote \
		> "$W/stdout.log" 2>&1 & MD=$!
	for _ in $(seq 1 $TMO); do curl -s -m 2 "http://127.0.0.1:$port/api/state" > /dev/null && break; sleep 1; done
	fail=""
	cmd $port "scan" || fail="$fail scan"
	cmd $port "add-track midi" || fail="$fail add-track"
	cmd $port "instrument last \"$name\"" || fail="$fail instrument"
	cmd $port "edit last" || fail="$fail edit1"; sleep 2
	cmd $port "close-edit last" || fail="$fail close1"
	n1=$(nbit "$cache")
	[ "$n1" -eq 0 ] || fail="$fail ro-dir-not-ro($n1)"
	chmod 755 "$cache/$sub"
	cmd $port "edit last" || fail="$fail edit2"; sleep 2
	n2=$(nbit "$cache")
	cmd $port "close-edit last" || fail="$fail close2"
	[ "$n2" -eq "$want" ] || fail="$fail no-retry($n2/$want)"
	kill -0 $MD 2>/dev/null || fail="$fail host-died"
	cmd $port "quit" > /dev/null
	for _ in $(seq 1 20); do kill -0 $MD 2>/dev/null || break; sleep 1; done
	kill $MD 2>/dev/null; wait $MD 2>/dev/null; MD=""
	cp "$W/cfg/mini-daw.log" "$W/mini-daw.log" 2>/dev/null
	res="first=$n1 second=$n2/$want"
	if [ -z "$fail" ]; then echo "PASS $p $res"; else echo "FAIL $p $res:$fail"; fi | tee -a "$O/summary.txt"
done
grep -q '^FAIL\|^NOBUNDLE' "$O/summary.txt" && exit 1
exit 0
