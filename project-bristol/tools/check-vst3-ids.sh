#!/bin/bash
# T-V13 [S-N3]: every built plugin keeps the product name, PLUGIN_CODE and
# manufacturer code of the delivered port (Bristol - VST3/<Name>/source/CMakeLists.txt).
# usage: check-vst3-ids.sh <builddir>
set -u
TOP=$(cd "$(dirname "$0")/../.." && pwd)
B=$1
fourcc() { printf '0x%s' "$(printf '%s' "$1" | od -An -tx1 | tr -d ' \n')"; }
pass=0 fail=0 missing=0
for orig in "$TOP/Bristol - VST3"/Bristol\ -\ */source/CMakeLists.txt; do
	t=$(grep -m1 -oP 'juce_add_plugin\(\K\w+' "$orig")
	s=${t#Bristol}
	name=$(grep -m1 -oP 'set\(BJ_PRODUCT_NAME "\K[^"]+' "$orig")
	code=$(grep -m1 -oP 'set\(BJ_PLUGIN_CODE "\K[^"]+' "$orig")
	mfr=$(grep -m1 -oP 'PLUGIN_MANUFACTURER_CODE \K\w+' "$orig")
	defs="$B/synths/$s/${t}_artefacts/JuceLibraryCode/Release/Defs.txt"
	so="$B/synths/$s/${t}_artefacts/Release/VST3/$name.vst3/Contents/x86_64-linux/$name.so"
	if [ ! -f "$defs" ]; then
		echo "MISSING $s (not configured)"
		missing=$((missing + 1))
		continue
	fi
	got_code=$(grep -oP 'JucePlugin_PluginCode=\K0x[0-9a-f]+' "$defs")
	got_mfr=$(grep -oP 'JucePlugin_ManufacturerCode=\K0x[0-9a-f]+' "$defs")
	err=""
	[ "$got_code" = "$(fourcc "$code")" ] || err="$err code=$got_code want $code"
	[ "$got_mfr" = "$(fourcc "$mfr")" ] || err="$err mfr=$got_mfr want $mfr"
	win="$B/synths/$s/${t}_artefacts/Release/VST3/$name.vst3/Contents/x86_64-win/$name.vst3" # P3.6 Windows cross build
	[ -f "$so" ] || [ -f "$win" ] || err="$err no bundle '$name.vst3'"
	if [ -z "$err" ]; then
		pass=$((pass + 1))
	else
		echo "FAIL $s:$err"
		fail=$((fail + 1))
	fi
done
echo "ids: pass=$pass fail=$fail missing=$missing"
[ "$fail" -eq 0 ] && [ "$missing" -eq 0 ]
