#!/usr/bin/env python3
# T-V55 [S-V21, G32]: Bit One address parameters show the panel's entry display value
# (Bristol bitoneEntryPot: int(min + raw*(max-min+1)), clamped to min..max; B1_INACTIVE shows 0).
# usage: check-bitone-text.py <mini-daw report.txt with "params 1" output>   (e.g. minidaw-vst3.sh run2.report.txt)
# Reads the range table from vst3-modern/synths/CrumarBitOne/Source/BitOneRange.h and BitOneNames.h.
# Part of Brisbane (GPLv3).
import os, re, struct, sys

top = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
src = os.path.join(top, "vst3-modern", "synths", "CrumarBitOne", "Source")
rng = [tuple(float(x) for x in m.groups()) for m in
       re.finditer(r"\{ *(\d+), *([\d.]+)f, *([\d.]+)f, *(\d+), *(\d+), *(\d+) *\}", open(os.path.join(src, "BitOneRange.h")).read())]
body = open(os.path.join(src, "BitOneNames.h")).read()
body = body[body.index("kBitOneName[200]"):]
names = re.findall(r'"([^"]*)"', re.sub(r"//[^\n]*", "", body))
assert len(rng) == 200 and len(names) == 200, (len(rng), len(names))
addr = {n: i for i, n in enumerate(names)}

def f32(x):
    return struct.unpack("f", struct.pack("f", x))[0]

def expect(a, raw):
    t, lo, hi, _, _, fl = rng[a]
    if int(fl) & 1:
        return 0
    r = f32(min(1.0, max(0.0, f32(raw))))
    return int(max(lo, min(hi, int(f32(lo + f32(r * f32(hi - lo + 1)))))))  # float32, as the plugin

seen = bad = 0
for line in open(sys.argv[1], errors="replace"):
    m = re.match(r'\s*param \d+\s+"(Lower|Upper) (.*)"\s+([\d.eE+-]+)\s+"(.*)"\s*$', line)
    if not m or m.group(2) not in addr:
        continue
    seen += 1
    a, raw, text = addr[m.group(2)], float(m.group(3)), m.group(4)
    e = expect(a, raw)
    if text != str(e):
        bad += 1
        print(f"BAD {m.group(1)} {a:03d} {m.group(2)!r} raw={raw} text={text!r} expected={e}")
ok = seen == 400 and bad == 0
print(f"{'PASS' if ok else 'FAIL'} bitone-text seen={seen} bad={bad}")
sys.exit(0 if ok else 1)
