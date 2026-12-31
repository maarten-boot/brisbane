#!/usr/bin/env python3
"""G47: the Jupiter 8's Classic panel pictures without the painted buttons and without their pixel texts.

jupiterflat.xpm      from jupiter.xpm: the buttons painted in the lower strip (under Bristol's jb* bitmaps, which
                     the shared G43 drawing replaces) get the strip's colour; the texts of LABELS are taken out
jupitermodsflat.xpm  from jupitermods.xpm: its texts taken out
The editor draws the texts in a real font (Source/J8Labels.h, written here from LABELS); BitmapManifest.h gives these
files Bristol's names. Lines, arrows, wave shapes, the Bristol logo and JUPITER 8b stay pictures.
usage: make-j8flat.py      reads and writes vst3-modern/synths/RolandJupiter8/bitmaps/, writes Source/J8Labels.h
Part of Brisbane (GPLv3); see ../../CREDITS.
"""
import os
import re
from collections import Counter

R = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "vst3-modern/synths/RolandJupiter8")
D = os.path.join(R, "bitmaps")
WHITE = {"#FFFFFF", "#FCFCFC"}  # the texts' colours
ORANGE = "#FF633F"              # header bars and tags

# the 44 jb* buttons (brightonJupiter.c, macros evaluated), in jupiter.xpm pixels: x, y; all 12.5 x 18.6
BUTTON_W, BUTTON_H = 12.5, 18.6
BUTTONS_X = [53.5, 290.5, 76.6, 91.8, 106.9, 122.1, 141.7, 156.8, 172.0, 187.1, 206.7, 224.5, 240.6, 256.6, 272.6, 306.5,
             329.7, 345.7, 361.7, 377.8, 393.8, 417.0, 509.7, 525.7, 541.7, 557.8, 573.8, 589.8, 605.9, 621.9, 645.1,
             661.1, 677.2, 693.2, 709.2, 725.3, 741.3, 757.4, 778.7, 798.3, 821.5, 837.5, 853.6, 869.6]
BUTTONS_Y = 186.4

# text, panel (0 jupiter.xpm, 2 jupitermods.xpm), x0, y0, x1, y1 (inclusive, picture pixels), kind:
#   "t" white text: its white pixels take the box's other colour; drawn white, or black where that has more contrast
#   "g" orange tag: the box is made transparent; drawn as an orange box with black text
LABELS = [
    ('LFO', 0, 140, 58, 151, 62, 't'), ('VCO MOD', 0, 215, 58, 247, 62, 't'), ('VCO 1', 0, 318, 58, 336, 62, 't'),
    ('VCO 2', 0, 418, 58, 438, 62, 't'), ('VCO 1', 0, 496, 54, 511, 57, 't'), ('VCO 2', 0, 496, 63, 512, 66, 't'),
    ('HPF', 0, 524, 58, 536, 62, 't'), ('VCF', 0, 600, 58, 612, 62, 't'), ('VCA', 0, 672, 58, 686, 62, 't'),
    ('ADSR 1', 0, 733, 58, 757, 62, 't'), ('ADSR 2', 0, 825, 58, 851, 62, 't'), ('ARPEGGIO', 0, 70, 82, 101, 86, 't'),
    ('DELAY', 0, 124, 82, 145, 86, 't'), ('CROSS', 0, 285, 82, 308, 86, 't'), ('CUT', 0, 526, 82, 535, 86, 't'),
    ('CUT', 0, 548, 82, 557, 86, 't'), ('VOLUME', 0, 6, 89, 34, 93, 't'), ('PAN', 0, 44, 89, 59, 93, 't'),
    ('RATE', 0, 70, 89, 85, 93, 't'), ('RATE', 0, 109, 89, 124, 93, 't'), ('TIME', 0, 127, 89, 141, 93, 't'),
    ('WAVEFORM', 0, 145, 89, 180, 93, 't'), ('LFO', 0, 184, 89, 195, 93, 't'), ('ENV', 0, 198, 89, 212, 93, 't'),
    ('PW', 0, 238, 89, 247, 93, 't'), ('PWM', 0, 252, 89, 267, 93, 't'), ('MOD', 0, 290, 89, 302, 93, 't'),
    ('RANGE', 0, 321, 89, 341, 93, 't'), ('WAVE', 0, 346, 89, 362, 93, 't'), ('SYNC', 0, 369, 89, 388, 93, 't'),
    ('RANGE', 0, 397, 89, 419, 93, 't'), ('TUNE', 0, 438, 89, 457, 93, 't'), ('WAVE', 0, 466, 89, 482, 93, 't'),
    ('MIX', 0, 499, 89, 511, 93, 't'), ('OFF', 0, 526, 89, 534, 93, 't'), ('OFF', 0, 548, 89, 556, 93, 't'),
    ('RES', 0, 561, 89, 573, 93, 't'), ('ENV', 0, 596, 89, 610, 93, 't'), ('LFO', 0, 632, 89, 643, 93, 't'),
    ('KEY', 0, 648, 89, 658, 93, 't'), ('ENV', 0, 666, 89, 680, 93, 't'), ('LFO', 0, 684, 89, 693, 93, 't'),
    ('A', 0, 706, 89, 710, 93, 't'), ('D', 0, 722, 89, 725, 93, 't'), ('S', 0, 736, 89, 739, 93, 't'),
    ('R', 0, 751, 89, 754, 93, 't'), ('KEY', 0, 763, 89, 773, 93, 't'), ('A', 0, 807, 89, 811, 93, 't'),
    ('D', 0, 823, 89, 826, 93, 't'), ('S', 0, 837, 89, 840, 93, 't'), ('R', 0, 852, 89, 855, 93, 't'),
    ('KEY', 0, 864, 89, 874, 93, 't'), ("2'", 0, 334, 103, 339, 107, 't'), ("2'", 0, 423, 103, 428, 107, 't'),
    ("4'", 0, 334, 119, 339, 123, 't'), ("4'", 0, 423, 119, 428, 123, 't'), ("8'", 0, 334, 134, 339, 138, 't'),
    ("8'", 0, 423, 134, 428, 138, 't'), ("16'", 0, 333, 149, 339, 153, 't'), ("16'", 0, 422, 149, 428, 153, 't'),
    ('INT', 0, 90, 111, 102, 115, 't'), ('VCO 1', 0, 213, 108, 228, 112, 't'), ('ENV1', 0, 271, 108, 285, 112, 't'),
    ('HPF', 0, 578, 108, 590, 112, 't'), ('BP', 0, 585, 125, 593, 129, 't'), ('LPF', 0, 578, 143, 590, 147, 't'),
    ('VCO', 0, 225, 122, 234, 126, 't'), ('1+2', 0, 225, 128, 234, 132, 't'), ('VCO 2', 0, 213, 143, 230, 147, 't'),
    ('LFO', 0, 273, 143, 284, 147, 't'), ('LOW', 0, 392, 143, 405, 147, 't'), ('BALANCE', 0, 19, 154, 53, 158, 't'),
    ('MASTER', 0, 10, 179, 37, 183, 't'), ('TUNE', 0, 50, 179, 67, 183, 't'), ('1', 0, 81, 179, 82, 183, 't'),
    ('2', 0, 95, 179, 98, 183, 't'), ('3', 0, 112, 179, 114, 183, 't'), ('4', 0, 127, 179, 130, 183, 't'),
    ('UP', 0, 143, 179, 151, 183, 't'), ('DN', 0, 158, 179, 165, 183, 't'), ('U/D', 0, 171, 179, 182, 183, 't'),
    ('RND', 0, 187, 179, 199, 183, 't'), ('MODE', 0, 245, 179, 263, 183, 't'), ('HOLD', 0, 296, 179, 313, 183, 't'),
    ('POLY', 0, 344, 179, 360, 183, 't'), ('MOD', 0, 384, 179, 398, 183, 't'), ('LAYER', 0, 414, 179, 430, 183, 't'),
    ('PATCH', 0, 558, 179, 582, 183, 't'), ('BANK', 0, 698, 179, 718, 183, 't'), ('LOAD', 0, 774, 179, 790, 183, 't'),
    ('SAVE', 0, 794, 179, 812, 183, 't'), ('MIDI', 0, 833, 179, 846, 183, 't'), ('PATCH', 0, 459, 180, 479, 184, 't'),
    ('RANGE', 0, 90, 209, 114, 213, 't'), ('ARPEGGIO', 0, 122, 209, 153, 213, 't'),
    ('MODE', 0, 164, 209, 182, 213, 't'), ('SEQ', 0, 206, 209, 217, 213, 't'), ('SOLO', 0, 224, 209, 237, 213, 't'),
    ('UNI', 0, 241, 209, 251, 213, 't'), ('POLY', 0, 264, 209, 280, 213, 't'), ('LOWER', 0, 287, 209, 302, 213, 't'),
    ('UPPER', 0, 305, 209, 320, 213, 't'), ('ALL', 0, 364, 209, 372, 213, 't'), ('LOWER', 0, 376, 209, 391, 213, 't'),
    ('UPPER', 0, 394, 209, 409, 213, 't'), ('UPPER', 0, 414, 209, 431, 213, 't'),
    ('LOWER', 0, 447, 210, 463, 214, 't'), ('UPPER', 0, 475, 210, 491, 214, 't'), ('DOWN', 0, 818, 208, 835, 212, 't'),
    ('UP', 0, 840, 208, 847, 212, 't'), ('REL', 0, 854, 208, 865, 212, 't'), ('f(n)', 0, 870, 208, 880, 214, 't'),
    ('1', 0, 513, 208, 514, 213, 't'), ('2', 0, 529, 209, 532, 213, 't'), ('3', 0, 544, 209, 547, 213, 't'),
    ('4', 0, 560, 209, 564, 213, 't'), ('5', 0, 578, 209, 580, 213, 't'), ('6', 0, 594, 209, 597, 213, 't'),
    ('7', 0, 609, 209, 612, 213, 't'), ('8', 0, 625, 209, 628, 213, 't'), ('1', 0, 648, 208, 649, 213, 't'),
    ('2', 0, 664, 209, 667, 213, 't'), ('3', 0, 679, 209, 682, 213, 't'), ('4', 0, 695, 209, 699, 213, 't'),
    ('5', 0, 713, 209, 715, 213, 't'), ('6', 0, 729, 209, 732, 213, 't'), ('7', 0, 744, 209, 747, 213, 't'),
    ('8', 0, 760, 209, 763, 213, 't'), ('DUAL', 0, 329, 209, 343, 213, 't'), ('SPLIT', 0, 344, 209, 360, 213, 't'),
    ('VCO1', 0, 370, 98, 387, 104, 'g'), ('ENV1', 0, 613, 98, 629, 104, 'g'), ('VCO2', 0, 369, 149, 387, 155, 'g'),
    ('ENV2', 0, 613, 149, 630, 155, 'g'), ('LFO', 0, 181, 165, 195, 171, 'g'), ('ENV1', 0, 197, 165, 214, 171, 'g'),
    ('VCO2', 0, 285, 165, 302, 171, 'g'), ('ENV1', 0, 304, 165, 321, 171, 'g'), ('VCO1', 0, 492, 165, 505, 171, 'g'),
    ('VCO2', 0, 507, 165, 522, 171, 'g'), ('LFO', 0, 631, 165, 644, 171, 'g'), ('CV', 0, 647, 165, 659, 171, 'g'),
    ('ENV2', 0, 664, 165, 681, 171, 'g'), ('LFO', 0, 683, 165, 693, 171, 'g'), ('KBD', 0, 760, 165, 775, 171, 'g'),
    ('KBD', 0, 860, 165, 875, 171, 'g'), ('VCO', 2, 10, 1, 23, 5, 't'), ('1', 2, 11, 7, 11, 11, 't'),
    ('2', 2, 20, 7, 23, 11, 't'), ('VCF', 2, 27, 7, 39, 11, 't'), ('VCO', 2, 43, 7, 56, 11, 't'),
    ('VCF', 2, 59, 7, 71, 11, 't'), ('DELAY', 2, 89, 7, 111, 11, 't'), ('GLIDE', 2, 122, 7, 140, 11, 't'),
    ('+1', 2, 97, 42, 102, 47, 't'), ('0', 2, 100, 50, 103, 54, 't'), ('-1', 2, 97, 57, 102, 62, 't'),
    ('UPR', 2, 141, 42, 154, 46, 't'), ('ON', 2, 141, 49, 150, 53, 't'), ('LWR', 2, 141, 56, 154, 60, 't'),
    ('VCO', 2, 10, 90, 23, 94, 't'), ('VCF', 2, 26, 90, 38, 94, 't'), ('VCO', 2, 43, 90, 56, 94, 't'),
    ('VCF', 2, 59, 90, 71, 94, 't'), ('BENDER', 2, 101, 90, 128, 94, 't'), ('BEND', 2, 16, 99, 34, 103, 't'),
    ('LFO', 2, 51, 99, 62, 103, 't'),
]


def load(name):
    with open(os.path.join(D, name)) as f:
        q = re.findall(r'"([^"]*)"', f.read())
    w, h, n, c = map(int, q[0].split()[:4])
    pal = {x[:c]: x[c:].split("c ", 1)[1].strip().upper() for x in q[1:n + 1]}
    return [[pal[r[i:i + c]] for i in range(0, w * c, c)] for r in q[n + 1:n + 1 + h]]


def save(name, g, src):
    cols = sorted({v for r in g for v in r}, key=lambda v: (v != "NONE", v))
    # GIMP's scheme, which Brighton's reader counts on: 92 characters, the first one changes fastest
    abc = " .+@#$%&*=-;>,')!~{]^/(_:<[}|1234567890abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ`"
    key = {v: abc[i % 92] + abc[i // 92] for i, v in enumerate(cols)}
    sym = os.path.basename(name)[:-4]
    with open(os.path.join(D, name), "w") as f:
        f.write(f"/* XPM */\n/* Brisbane: from Bristol's {src}, made by project-brisbane/tools/make-j8flat.py */\n")
        f.write(f'static char * {sym}_xpm[] = {{\n"{len(g[0])} {len(g)} {len(cols)} 2",\n')
        f.writelines(f'"{key[v]}\tc {"None" if v == "NONE" else v}",\n' for v in cols)
        f.write(",\n".join('"' + "".join(key[v] for v in r) + '"' for r in g) + "};\n")


def ring(g, x0, y0, x1, y1):
    """the most common colour just outside a box"""
    c = Counter()
    for x in range(x0 - 1, x1 + 2):
        for y in (y0 - 1, y1 + 1):
            c[g[y][x]] += 1
    for y in range(y0, y1 + 1):
        for x in (x0 - 1, x1 + 1):
            c[g[y][x]] += 1
    return c.most_common(1)[0][0]


def lum(c):
    v = [int(c[i:i + 2], 16) / 255 for i in (1, 3, 5)]
    v = [x / 12.92 if x <= 0.03928 else ((x + 0.055) / 1.055) ** 2.4 for x in v]
    return 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2]


def dark_grey(c):
    return c.startswith("#") and c[1:3] == c[3:5] == c[5:7] and int(c[1:3], 16) <= 0x30


def clean(g, panel, ink):
    """takes the texts of panel out of g; ink[label index] = the text colour (0xAARRGGBB) on what is left"""
    clear = g[0][0]  # Brighton's transparent blue
    for i, (text, p, x0, y0, x1, y1, kind) in enumerate(LABELS):
        if p != panel:
            continue
        box = [(x, y) for y in range(y0, y1 + 1) for x in range(x0, x1 + 1)]
        if kind == "g":
            for x, y in box:
                g[y][x] = clear
            ink[i] = 0xFF000000  # black on the orange: 7:1
            continue
        inside = y0 >= 2 and x0 >= 2 and y1 + 2 < len(g) and x1 + 2 < len(g[0])
        fill = ring(g, x0 - 1, y0 - 1, x1 + 1, y1 + 1) if inside else clear
        other = Counter(g[y][x] for x, y in box if g[y][x] not in WHITE).most_common(1)
        if other and other[0][0] != clear and fill != clear and fill not in WHITE and lum(fill) < 0.03:
            # the dark lower strip: its letters have a dark grey halo; box and margin get the strip's colour
            for y in range(y0 - 1, y1 + 2):
                for x in range(x0 - 1, x1 + 2):
                    if g[y][x] in WHITE or dark_grey(g[y][x]):
                        g[y][x] = fill
        else:
            fill = other[0][0] if other else clear
            dark = fill != clear and dark_grey(fill)  # a dark box: its halo goes too
            for x, y in box:
                if g[y][x] in WHITE or (dark and dark_grey(g[y][x])):
                    g[y][x] = fill
        # on the transparent blue the dark metal texture shows: white; else the better of white and black
        white = fill == clear or 1.05 / (lum(fill) + 0.05) >= (lum(fill) + 0.05) / 0.05
        ink[i] = 0xFFFFFFFF if white else 0xFF000000


def buttons(g):
    for bx in BUTTONS_X:
        x0, y0 = int(bx) - 1, int(BUTTONS_Y) - 1
        x1, y1 = int(bx + BUTTON_W) + 1, int(BUTTONS_Y + BUTTON_H) + 1
        fill = ring(g, x0, y0, x1, y1)
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                g[y][x] = fill


def header(sizes, ink):
    out = ["// J8Labels.h - Brisbane G47, GPLv3+: written by project-brisbane/tools/make-j8flat.py; do not edit.",
           "// The Jupiter 8's panel texts: picture pixels of panel 0 (jupiter.xpm) or 2 (jupitermods.xpm).",
           "#pragma once", "", "namespace bj::j8 {", "",
           "struct Label", "{", "    const char* text;", "    int panel;", "    float x0, y0, x1, y1;",
           "    bool tag;            // an orange box (Bristol's #FF633F) behind the text",
           "    unsigned int colour; // the text's, 0xAARRGGBB", "};", "",
           "constexpr float kPictureW[3] = {%d.0f, 0.0f, %d.0f};" % (sizes[0][0], sizes[2][0]),
           "constexpr float kPictureH[3] = {%d.0f, 0.0f, %d.0f};" % (sizes[0][1], sizes[2][1]), "",
           "inline const Label kLabels[] = {"]
    for i, (text, p, x0, y0, x1, y1, kind) in enumerate(LABELS):
        out.append('    {"%s", %d, %d.0f, %d.0f, %d.0f, %d.0f, %s, 0x%08x},' % (
            text, p, x0, y0, x1 + 1, y1 + 1, "true" if kind == "g" else "false", ink[i]))
    out += ["};", "", "} // namespace bj::j8", ""]
    with open(os.path.join(R, "Source", "J8Labels.h"), "w") as f:
        f.write("\n".join(out))


if __name__ == "__main__":
    ink = {}
    j = load("blueprints/jupiter.xpm")
    buttons(j)
    clean(j, 0, ink)
    save("blueprints/jupiterflat.xpm", j, "jupiter.xpm")
    m = load("blueprints/jupitermods.xpm")
    clean(m, 2, ink)
    save("blueprints/jupitermodsflat.xpm", m, "jupitermods.xpm")
    header({0: (len(j[0]), len(j)), 2: (len(m[0]), len(m))}, ink)
    print(f"{len(BUTTONS_X)} buttons, {len(LABELS)} labels")
