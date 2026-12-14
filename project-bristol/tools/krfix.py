#!/usr/bin/env python3
"""Convert old-style (K&R) function definitions to prototype form.

Uses gcc -aux-info output (lines flagged OF = old-style definition) to get the
full parameter list, then rewrites `name(a, b) int a; char *b; {` into
`name(int a, char *b) {`. Empty lists `name()` become `name(void)`.

usage: krfix.py <srctree> <auxdir> [--apply]
"""
import os
import re
import sys

SRC = os.path.realpath(sys.argv[1])
AUX = sys.argv[2]
APPLY = "--apply" in sys.argv

AUX_RE = re.compile(r"^/\* (?P<path>.+?):(?P<line>\d+):OF \*/ (?:extern|static) "
                    r"(?P<proto>.*?\));")

defs = {}
for f in os.listdir(AUX):
    for line in open(os.path.join(AUX, f), errors="replace"):
        m = AUX_RE.match(line)
        if m:
            path = os.path.realpath(m["path"])
            if path.startswith(SRC + "/"):
                defs[(path, int(m["line"]))] = m["proto"]

by_file = {}
for (path, line), proto in defs.items():
    by_file.setdefault(path, []).append((line, proto))

ok = fail = 0
for path, items in sorted(by_file.items()):
    text = open(path, errors="replace").read()
    lines = text.split("\n")
    # work bottom-up so offsets stay valid
    for line, proto in sorted(items, reverse=True):
        name = re.match(r".*?([A-Za-z_]\w*)\s*\(", proto).group(1)
        params = proto[proto.index("(", proto.index(name)) + 1:-1].strip()
        if params == "":
            params = "void"
        params = re.sub(r"\bregister\s+", "", params)
        start = sum(len(l) + 1 for l in lines[:line - 1])
        m = re.compile(r"\b" + re.escape(name) + r"\s*\(").search(text, start)
        if not m or m.start() - start > 400:
            print(f"FAIL {path}:{line}: {name} not found"); fail += 1; continue
        # find matching ')' of identifier list
        i, depth = m.end(), 1
        while depth:
            depth += {"(": 1, ")": -1}.get(text[i], 0); i += 1
        brace = text.index("{", i)
        decls = text[i:brace]
        # the K&R declaration list must only hold declarations/comments
        if re.search(r"[=(]", re.sub(r"/\*.*?\*/", "", decls, flags=re.S).replace("(*", "")):
            print(f"FAIL {path}:{line}: {name}: unexpected text {decls!r}"); fail += 1; continue
        text = text[:m.start()] + f"{name}({params})\n" + text[brace:]
        lines = text.split("\n")
        ok += 1
        print(f"ok   {path.replace(SRC + '/', '')}:{line}: {name}({params})")
    if APPLY:
        open(path, "w").write(text)
print(f"converted {ok}, failed {fail}")
