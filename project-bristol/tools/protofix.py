#!/usr/bin/env python3
"""Replace unprototyped function declarations `T name();` with real prototypes.

Prototypes come from gcc -aux-info output of a permissive build (one .aux per
source file). Definitions are lines flagged NF/OF.

usage: protofix.py <srctree> <auxdir> [--apply]
Without --apply only a report is printed.
"""
import os
import re
import sys
from collections import defaultdict

SRC, AUX = sys.argv[1], sys.argv[2]
APPLY = "--apply" in sys.argv
SRC = os.path.realpath(SRC)

AUX_RE = re.compile(r"^/\* (?P<path>.+?):(?P<line>\d+):(?P<kind>[NO])F \*/ "
                    r"(?P<storage>extern|static) (?P<proto>.*?\));")
# return type + name + () + ;   (no '=' and no keyword statement)
DECL_RE = re.compile(r"^(?P<indent>\s*)(?P<head>(?:(?:extern|static|const|unsigned|signed|"
                     r"struct|register|volatile|inline)\s+)*[A-Za-z_]\w*(?:\s+[A-Za-z_]\w*)*"
                     r"[\s\*]+?)(?P<name>[A-Za-z_]\w*)\s*\(\s*\)\s*;(?P<tail>.*)$")
KEYWORDS = {"return", "else", "do", "case", "goto", "sizeof", "default"}


def norm(p):
    return os.path.realpath(p)


extern_def = defaultdict(set)       # name -> {proto}
static_def = {}                     # (file, name) -> proto
for f in os.listdir(AUX):
    with open(os.path.join(AUX, f), errors="replace") as fh:
        for line in fh:
            m = AUX_RE.match(line)
            if not m:
                continue
            path = norm(m["path"])
            proto = m["proto"].replace("/* ??? */", "")
            name = re.match(r".*?([A-Za-z_]\w*)\s*\(", proto).group(1)
            if m["storage"] == "static":
                static_def[(path, name)] = proto
            else:
                extern_def[name].add(proto)

changed_files = 0
report = defaultdict(list)
for root, _, files in os.walk(SRC):
    for fn in files:
        if not fn.endswith((".c", ".h")):
            continue
        path = os.path.join(root, fn)
        with open(path, errors="replace") as fh:
            lines = fh.readlines()
        out, dirty = [], False
        for i, line in enumerate(lines, 1):
            m = DECL_RE.match(line.rstrip("\n"))
            if not m or m["head"].split()[0] in KEYWORDS:
                out.append(line)
                continue
            name = m["name"]
            proto = static_def.get((norm(path), name))
            if proto is None:
                protos = extern_def.get(name, set())
                if len(protos) == 1:
                    proto = next(iter(protos))
                elif len(protos) > 1:
                    report["ambiguous"].append(f"{path}:{i}: {name}: {sorted(protos)}")
                    out.append(line)
                    continue
            if proto is None:
                report["nodef"].append(f"{path}:{i}: {line.strip()}")
                out.append(line)
                continue
            # keep the storage class written in the source (extern/static or none)
            storage = ""
            first = m["head"].split()[0]
            if first in ("extern", "static"):
                storage = first + " "
            if proto.endswith("()"):
                proto = proto[:-2] + "(void)"
            new = f"{m['indent']}{storage}{proto};{m['tail']}\n"
            report["fixed"].append(f"{path}:{i}: {line.strip()}  ->  {new.strip()}")
            out.append(new)
            dirty = True
        if dirty and APPLY:
            with open(path, "w") as fh:
                fh.writelines(out)
            changed_files += 1

for k in ("fixed", "ambiguous", "nodef"):
    print(f"== {k}: {len(report[k])}")
    for r in report[k]:
        print("  " + r.replace(SRC + "/", ""))
print(f"files written: {changed_files}")
