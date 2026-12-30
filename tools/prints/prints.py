#!/usr/bin/env python3
# Draws the boot prints that a run finds on the ground (sprite GPRT, frames A left and
# B right) in the game's own colours. Our own work; the game's build never runs this.
# Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
#
# Usage: prints.py build/freedoom1.wad      -> art/prints/
# A print is a flat mark seen from a man's height, so it is drawn wide and low: a sole
# with two bars across it, and a heel. ':' is its edge, where the ground is only pressed.
import struct
import sys
from pathlib import Path

from PIL import Image

LEFT = [
    "  :###:   ",
    " :#::##:  ",
    " :#####:  ",
    "  :##:    ",
    "  :##:    ",
    "   ::     ",
]
d = Path(sys.argv[1]).read_bytes()
n, at = struct.unpack("<ii", d[4:12])
for i in range(n):
    off, size, name = struct.unpack("<ii8s", d[at + 16 * i: at + 16 * i + 16])
    if name.rstrip(b"\0") == b"PLAYPAL":
        pal = d[off: off + 768]
        break


def near(rgb):
    return min(range(255), key=lambda c: sum((pal[c * 3 + k] - rgb[k]) ** 2 for k in range(3)))


ink = {"#": near((26, 21, 17)), ":": near((62, 52, 43)), " ": 255}
out = Path(__file__).resolve().parent.parent.parent / "art" / "prints"
out.mkdir(parents=True, exist_ok=True)
for frame, rows in (("A", LEFT), ("B", [r[::-1] for r in LEFT])):
    im = Image.new("P", (len(rows[0]), len(rows)))
    im.putpalette(list(pal))
    im.putdata([ink[c] for r in rows for c in r])
    im.save(out / f"GPRT{frame}0_{len(rows[0]) // 2}_{len(rows) - 1}.png", bits=8)
