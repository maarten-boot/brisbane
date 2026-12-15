#!/usr/bin/env python3
"""Add a dated modification notice (GPLv3 section 5a, Spec S-N4) to every
original file that differs from its unchanged import:
  - bristol-0.60.11-modern: Bristol .c/.h, base eb77ca4 (or base-rev)
  - vst3-modern/synths: VST3 port C/C++ sources and CMakeLists.txt, base 55c1c47

usage: modnotice.py [--check] [base-rev]     (run from the repo top level)
  base-rev overrides the Bristol tree's base only.
  Idempotent: files already carrying the marker are skipped. Files added by
  Brisbane (not in base-rev) are skipped; they carry their own copyright.
  --check: only list files that still need a notice, exit 1 if any.
"""
import os
import subprocess
import sys

MARKER = "Brisbane project"
YEAR = "2026"
LINE = " *  Modified %s by the Brisbane project (modernisation); see git history.\n" % YEAR

args = [a for a in sys.argv[1:] if not a.startswith("--")]
check = "--check" in sys.argv

# (tree, base, file filter, one-line notice when no copyright line is found)
TREES = [
    ("bristol-0.60.11-modern", args[0] if args else "eb77ca4",
     lambda f: f.endswith((".c", ".h")),
     "/* Bristol (c) Nick Copeland, GPLv3+. Modified %s by the Brisbane project; see git history. */\n" % YEAR),
    ("vst3-modern/synths", "55c1c47",
     lambda f: f.endswith((".c", ".h", ".cpp", ".hpp", "CMakeLists.txt")),
     "/* Bristol VST3 port (c) Retromelon's TOYZ, GPLv3. Modified %s by the Brisbane project; see git history. */\n" % YEAR),
]


def changed(tree, base, keep):
    out = subprocess.run(["git", "diff", "--name-only", "--diff-filter=M", base, "HEAD", "--", tree],
                         check=True, capture_output=True, text=True).stdout.split()
    # include uncommitted changes too
    out += subprocess.run(["git", "diff", "--name-only", "--diff-filter=M", "--", tree],
                          check=True, capture_output=True, text=True).stdout.split()
    # os.path.exists: files deleted in the work tree (e.g. P3.2's removed copies) need no notice
    return sorted({f for f in out if keep(f) and os.path.exists(f)
                   and subprocess.run(["git", "cat-file", "-e", "%s:%s" % (base, f)],
                                      capture_output=True).returncode == 0})


todo = []
nfiles = 0
for tree, base, keep, oneline in TREES:
    files = changed(tree, base, keep)
    nfiles += len(files)
    for f in files:
        with open(f, encoding="latin-1") as fh:
            lines = fh.readlines()
        if any(MARKER in l for l in lines[:60]):
            continue
        todo.append(f)
        if check:
            continue
        if f.endswith("CMakeLists.txt"):
            lines.insert(0, "# " + oneline[3:-4].rstrip() + "\n")
        else:
            for i, l in enumerate(lines[:40]):
                if "Copyright" in l or "copyright" in l:
                    lines.insert(i + 1, LINE)
                    break
            else:
                lines.insert(0, oneline)
        with open(f, "w", encoding="latin-1") as fh:
            fh.writelines(lines)

for f in todo:
    print(("needs notice: " if check else "noticed: ") + f)
print("%d of %d modified files %s" % (len(todo), nfiles, "need a notice" if check else "updated"))
sys.exit(1 if (check and todo) else 0)
