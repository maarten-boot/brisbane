#!/usr/bin/env python3
"""G42 (S-V25): make the SID's Classic panel bitmaps with even colours and without texts, from Bristol's.

sidflat.xpm     from sid.xpm: one colour per panel, grey areas under MODULATION and VOLUME / MIDI
sidnotext.xpm   instead of sidshade.xpm (relief on the edges, around the wheel and keys, PITCH .. CENTRE): empty
sidbody.xpm     instead of metal1.xpm: the even grey body
sidknob.xpm, sidbutton.xpm, sidcap.xpm    empty, in the size of Bristol's knobs, buttons and fader caps
sidclear.xpm    empty, for the piano keys and the wheel; sidkeybed.xpm  even grey bed under the keys
The controls, texts, arrows and wave shapes are drawn by the editor (Source/SidLabels.h); BitmapManifest.h gives these
files Bristol's names. White on every panel colour and black on the body are at least 4.5:1 (checked here).
usage: make-sidflat.py      reads and writes vst3-modern/synths/SID/bitmaps/
Part of Brisbane (GPLv3); see ../../CREDITS.
"""
import os
import re
import sys

D = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "vst3-modern/synths/SID/bitmaps")
RED, GREEN, BLUE, YELLOW, GREY, BODY = "#965252", "#3F7A33", "#4F5D89", "#7A6C14", "#5F5F5F", "#C8C8C8"
CLEAR = "None"  # Brighton takes its transparent colour from "None"
# x0, y0, x1, y1 (inclusive) in sid.xpm; later ones on top
PANELS = [(11, 4, 259, 108, RED), (281, 4, 529, 108, RED), (550, 4, 798, 108, RED), (819, 4, 939, 108, RED),
          (11, 116, 76, 199, BLUE), (84, 116, 544, 199, GREEN), (559, 116, 641, 199, BLUE),
          (651, 116, 939, 199, YELLOW), (239, 130, 423, 188, GREY), (898, 120, 934, 194, GREY)]


def lum(c):
    v = [int(c[i:i + 2], 16) / 255 for i in (1, 3, 5)]
    v = [x / 12.92 if x <= 0.03928 else ((x + 0.055) / 1.055) ** 2.4 for x in v]
    return 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2]


def load(name):
    with open(os.path.join(D, name)) as f:
        q = re.findall(r'"([^"]*)"', f.read())
    w, h, n, c = map(int, q[0].split()[:4])
    pal = {x[:c]: x[c:].split("c ", 1)[1].strip() for x in q[1:n + 1]}
    return [[pal[r[i:i + c]].replace("#0000FF", CLEAR) for i in range(0, w * c, c)] for r in q[n + 1:n + 1 + h]]


def save(name, g, src):
    cols = sorted({v for r in g for v in r}, key=lambda v: (v != CLEAR, v))
    # GIMP's scheme, which Brighton's reader counts on: 92 characters, the first one changes fastest
    abc = " .+@#$%&*=-;>,')!~{]^/(_:<[}|1234567890abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ`"
    key = {v: abc[i % 92] + abc[i // 92] for i, v in enumerate(cols)}
    sym = os.path.basename(name)[:-4]
    with open(os.path.join(D, name), "w") as f:
        f.write(f"/* XPM */\n/* Brisbane: from Bristol's {src}, made by project-brisbane/tools/make-sidflat.py */\n")
        f.write(f'static char * {sym}_xpm[] = {{\n"{len(g[0])} {len(g)} {len(cols)} 2",\n')
        f.writelines(f'"{key[v]}\tc {v}",\n' for v in cols)
        f.write(",\n".join('"' + "".join(key[v] for v in r) + '"' for r in g) + "};\n")


sid = load("blueprints/sid.xpm")
flat = [[CLEAR] * len(r) for r in sid]
for x0, y0, x1, y1, col in PANELS:
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            # only above/beside the red panels' cut corner is Bristol's transparent area kept
            corner = col == RED and y < 14 and x > x1 - 16 and sid[y][x] == CLEAR and x1 < 900
            flat[y][x] = CLEAR if corner else col
save("blueprints/sidflat.xpm", flat, "sid.xpm")

shade = [[CLEAR] * 1000 for _ in range(330)]
save("blueprints/sidnotext.xpm", shade, "sidshade.xpm")
save("textures/sidbody.xpm", [[BODY] * 32 for _ in range(32)], "metal1.xpm")
save("knobs/sidknob.xpm", [[CLEAR] * 128 for _ in range(128)], "knobred.xpm")
save("buttons/sidbutton.xpm", [[CLEAR] * 28 for _ in range(12)], "sidb.xpm")
save("buttons/sidcap.xpm", [[CLEAR] * 16 for _ in range(40)], "polywhiteV.xpm")
save("newkeys/sidclear.xpm", [[CLEAR] * 4 for _ in range(4)], "newkeys/*.xpm")
save("newkeys/sidkeybed.xpm", [[BODY] * 4 for _ in range(4)], "nkbg.xpm")

ratios = {c: 1.05 / (lum(c) + 0.05) for c in (RED, GREEN, BLUE, YELLOW, GREY)}
ratios[BODY] = (lum(BODY) + 0.05) / 0.05
print(", ".join(f"{c} {r:.2f}" for c, r in ratios.items()))
sys.exit(0 if min(ratios.values()) >= 4.5 else "text contrast below 4.5:1")
