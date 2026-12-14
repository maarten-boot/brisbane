#!/usr/bin/env python3
"""Add a dated modification notice (GPLv3 section 5a, Spec S-N4) to every
original Bristol .c/.h file that differs from the unchanged import.

usage: modnotice.py [--check] [base-rev]     (run from the repo top level)
  base-rev defaults to eb77ca4 (unchanged working copy on branch modernise).
  Idempotent: files already carrying the marker are skipped. Files added by
  Brisbane (not in base-rev) are skipped; they carry their own copyright.
  --check: only list files that still need a notice, exit 1 if any.
"""
import subprocess
import sys

TREE = "bristol-0.60.11-modern"
MARKER = "Brisbane project"
YEAR = "2026"
LINE = " *  Modified %s by the Brisbane project (modernisation); see git history.\n" % YEAR
ONELINE = "/* Bristol (c) Nick Copeland, GPLv3+. Modified %s by the Brisbane project; see git history. */\n" % YEAR

args = [a for a in sys.argv[1:] if not a.startswith("--")]
check = "--check" in sys.argv
base = args[0] if args else "eb77ca4"

files = subprocess.run(
    ["git", "diff", "--name-only", "--diff-filter=M", base, "HEAD", "--", TREE],
    check=True, capture_output=True, text=True).stdout.split()
# include uncommitted changes too
files += subprocess.run(
    ["git", "diff", "--name-only", "--diff-filter=M", "--", TREE],
    check=True, capture_output=True, text=True).stdout.split()
files = sorted({f for f in files if f.endswith((".c", ".h"))
                and subprocess.run(["git", "cat-file", "-e", "%s:%s" % (base, f)],
                                   capture_output=True).returncode == 0})

todo = []
for f in files:
    with open(f, encoding="latin-1") as fh:
        lines = fh.readlines()
    if any(MARKER in l for l in lines[:60]):
        continue
    todo.append(f)
    if check:
        continue
    for i, l in enumerate(lines[:40]):
        if "Copyright" in l or "copyright" in l:
            lines.insert(i + 1, LINE)
            break
    else:
        lines.insert(0, ONELINE)
    with open(f, "w", encoding="latin-1") as fh:
        fh.writelines(lines)

for f in todo:
    print(("needs notice: " if check else "noticed: ") + f)
print("%d of %d modified files %s" % (len(todo), len(files), "need a notice" if check else "updated"))
sys.exit(1 if (check and todo) else 0)
