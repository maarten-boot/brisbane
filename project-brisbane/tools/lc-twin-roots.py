#!/usr/bin/env python3
"""G15 helper for check-lc-twins.sh (T-V35): build four Brighton bitmap roots for one synth from its manifest
(vst3-modern/synths/<synth>/Source/BitmapManifest.h) and its stored bitmaps (symbol -> file as check-vst3-bitmaps.py).
  <out>/new/bitmaps/...   as the plugin now extracts it: lowercase twins as <name>_lc.xpm
  <out>/orig/bitmaps/...  Bristol's own layout: every twin under its real name (case-sensitive file system)
  <out>/mergedL, mergedU  the old extraction on a case-insensitive file system (the G15 bug): one image under both
                          twin names, the lowercase twin's (L, last in manifest order) or the other's (U)
usage: lc-twin-roots.py <synth> <out>       prints the number of twin pairs
"""
import importlib.util
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("cvb", os.path.join(HERE, "check-vst3-bitmaps.py"))
cvb = importlib.util.module_from_spec(spec)
spec.loader.exec_module(cvb)


def stored(s):
    root = os.path.join(cvb.SYN, s)
    paths = sorted(os.path.relpath(os.path.join(d, fn), root)
                   for d, _, fs in os.walk(os.path.join(root, "bitmaps")) for fn in fs if fn.endswith(".xpm"))
    files = {}
    for p in paths:
        base = cvb.juce_symbol(os.path.basename(p))
        name, n = base, 2
        while name in files:
            name, n = base + str(n), n + 1
        files[name] = os.path.join(root, p)
    return files


def put(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data)


def main():
    s, out = sys.argv[1], sys.argv[2]
    with open(os.path.join(cvb.SYN, s, "Source", "BitmapManifest.h")) as f:
        ents = cvb.ENTRY.findall(f.read())
    files = stored(s)
    merged = {"L": {}, "U": {}}  # lower-case path -> image written last; L: manifest order, U: reversed
    pairs = 0
    for rel, sym in ents:
        with open(files[sym], "rb") as f:
            data = f.read()
        put(os.path.join(out, "new", rel), data)
        real = re.sub(r"_lc\.xpm$", ".xpm", rel)
        pairs += real != rel
        put(os.path.join(out, "orig", real), data)
        merged["L"][real.lower()] = data
        merged["U"].setdefault(real.lower(), data)
    names = {}
    for rel, _ in ents:
        real = re.sub(r"_lc\.xpm$", ".xpm", rel)
        names.setdefault(real.lower(), set()).add(real)
    for m, imgs in merged.items():
        for k, data in imgs.items():
            for real in names[k]:
                put(os.path.join(out, "merged" + m, real), data)
    print(pairs)


main()
