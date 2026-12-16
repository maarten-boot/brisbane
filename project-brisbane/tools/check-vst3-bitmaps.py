#!/usr/bin/env python3
"""T-V22 [S-V11, S-V7]: static check of each synth's bitmap manifest (vst3-modern/synths/*/Source/BitmapManifest.h).

Per synth:
  1. every manifest symbol is the JUCE BinaryData name of a file under bitmaps/ (juceaide: names by basename,
     ' ' and '.' -> '_', other non-identifier characters dropped, a leading digit gets '_'; files in CMake
     GLOB_RECURSE order, i.e. sorted; a repeated name gets 2, 3, ... appended, case-sensitive);
  2. no two files under bitmaps/ differ only in case (a Windows/macOS checkout would lose one);
  3. a stored file whose path equals its extraction path matches Bristol 0.60.11 (bitmaps/*.xpm.gz) byte for byte.
WARN (not a failure): two extraction paths differ only in case. Bristol itself has such twins (touchnlG/touchnlg);
fine on Linux, but on a case-insensitive file system (Windows, macOS default) one overwrites the other at run time.
An empty editor follows from a failed check 1: the editor only starts Brighton with a complete set.
usage: check-vst3-bitmaps.py [synth ...]      exit 1 on any failure
"""
import gzip
import os
import re
import sys

TOP = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SYN = os.path.join(TOP, "vst3-modern", "synths")
PRISTINE = os.path.join(TOP, "bristol-0.60.11")
ENTRY = re.compile(r'\{\s*"(bitmaps/[^"]+)"\s*,\s*"([^"]+)"\s*\}')


def juce_symbol(basename):
    s = "".join(c if (c.isalnum() or c == "_") else ("_" if c == "." else "") for c in basename)
    return "_" + s if s[:1].isdigit() else s


def pristine(rel):
    for cand, gz in ((rel + ".gz", True), (rel, False)):
        p = os.path.join(PRISTINE, cand)
        if os.path.exists(p):
            with open(p, "rb") as f:
                d = f.read()
            return gzip.decompress(d) if gz else d
    return None


def check(s):
    errs = []
    man = os.path.join(SYN, s, "Source", "BitmapManifest.h")
    if not os.path.exists(man):
        return ["no Source/BitmapManifest.h"], []
    with open(man) as f:
        ents = ENTRY.findall(f.read())
    if not ents:
        return ["no manifest entries found"], []
    root = os.path.join(SYN, s)
    paths = sorted(os.path.relpath(os.path.join(d, fn), root)
                   for d, _, fs in os.walk(os.path.join(root, "bitmaps")) for fn in fs if fn.endswith(".xpm"))
    files = {}  # JUCE symbol -> stored path
    for p in paths:
        base = juce_symbol(os.path.basename(p))
        name, n = base, 2
        while name in files:
            name, n = base + str(n), n + 1
        files[name] = p
    lower = {}
    for p in paths:
        lower.setdefault(p.lower(), []).append(p)
    errs += ["case-only twins on disk: " + " ".join(v) for v in lower.values() if len(v) > 1]
    seen = {}
    for rel, _ in ents:
        seen.setdefault(rel.lower(), set()).add(rel)
    warns = ["WARN case-only twin extraction paths (Windows/macOS): " + " ".join(sorted(v))
             for v in seen.values() if len(v) > 1]
    for rel, sym in ents:
        src = files.get(sym)
        if src is None:
            errs.append(f"symbol {sym} ({rel}): no stored file gets this name")
            continue
        if src == rel:
            pr = pristine(rel)
            if pr is not None:
                with open(os.path.join(root, rel), "rb") as f:
                    if f.read() != pr:
                        errs.append(f"{rel}: differs from Bristol 0.60.11")
    return errs, warns


def main():
    synths = sys.argv[1:] or sorted(d for d in os.listdir(SYN) if os.path.isdir(os.path.join(SYN, d)))
    bad = nwarn = 0
    for s in synths:
        errs, warns = check(s)
        print(f"{'FAIL' if errs else 'PASS'} {s}")
        for e in errs + warns:
            print("     " + e)
        bad += bool(errs)
        nwarn += bool(warns)
    print(f"TOTAL {len(synths) - bad}/{len(synths)} PASS, {nwarn} with warnings")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
