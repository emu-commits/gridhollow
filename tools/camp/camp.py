#!/usr/bin/env python3
# Draws what lies about at a camp (bedroll, survey sheets, a recorder, a kettle with cups,
# a ring of stones with ash or a fire in it, stacked wood), and two marks on the ground
# that keepers of the vaults leave (a pool of spit, a ripple), in the game's own colours.
# Our own work; the game's build never runs this.
# Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
#
# Usage: camp.py build/freedoom1.wad      -> art/camp/      (numpy and Pillow)
# Everything is drawn eight times too large, from a man's height, so that flat things are
# wide and low; light falls from the upper left, as on the rocks. Then it is made smaller,
# roughened with grain and put into the palette.
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

K = 8
d = Path(sys.argv[1]).read_bytes()
n, at = struct.unpack("<ii", d[4:12])
for i in range(n):
    off, size, name = struct.unpack("<ii8s", d[at + 16 * i: at + 16 * i + 16])
    if name.rstrip(b"\0") == b"PLAYPAL":
        PAL = np.frombuffer(d[off: off + 768], np.uint8).reshape(256, 3)
        break
OUT = Path(__file__).resolve().parent.parent.parent / "art" / "camp"
OUT.mkdir(parents=True, exist_ok=True)
for old in OUT.glob("*.png"):
    old.unlink()
rng = np.random.default_rng(7)


class Sheet:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.im = Image.new("RGBA", (w * K, h * K))
        self.d = ImageDraw.Draw(self.im)

    def poly(self, pts, c):
        self.d.polygon([(x * K, y * K) for x, y in pts], fill=(*c, 255))

    def ell(self, x0, y0, x1, y1, c):
        self.d.ellipse([x0 * K, y0 * K, x1 * K, y1 * K], fill=(*c, 255))

    def line(self, pts, c, w=1.0):
        self.d.line([(x * K, y * K) for x, y in pts], fill=(*c, 255), width=max(1, round(w * K)))

    def save(self, name, left, top, grain=9, soft=0.0, holes=None):
        im = self.im.filter(ImageFilter.GaussianBlur(soft * K)) if soft else self.im
        a = np.asarray(im, float).reshape(self.h, K, self.w, K, 4)
        alpha = a[..., 3].mean((1, 3))
        rgb = (a[..., :3] * a[..., 3:]).sum((1, 3)) / np.maximum(a[..., 3:].sum((1, 3)), 1)
        rgb += rng.normal(0, grain, (self.h, self.w))[..., None]
        seen = alpha > 120
        if holes is not None:
            seen &= holes(np.indices((self.h, self.w)))
        dist = ((rgb[:, :, None] - PAL[None, None, :255].astype(float)) ** 2 * (3, 4, 2)).sum(-1)
        idx = np.where(seen, dist.argmin(-1), 255).astype(np.uint8)
        ys, xs = np.nonzero(seen)
        y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
        p = Image.fromarray(idx[y0:y1, x0:x1])
        p.putpalette(PAL.reshape(-1).tolist())
        p.save(OUT / f"{name}_{left - x0}_{top - y0}.png", optimize=True, bits=8)


# Bedroll: a padded mat, one corner turned back, a rolled blanket for a pillow.
s = Sheet(46, 18)
s.poly([(3, 12), (13, 6), (42, 7), (43, 12), (34, 16), (6, 16)], (52, 46, 38))
s.poly([(4, 11), (13, 5), (41, 6), (33, 14), (6, 14)], (98, 88, 70))
for k in range(5):
    x = 11 + k * 6
    s.line([(x - 5, 14), (x + 3, 5.4)], (74, 66, 52), 0.7)
s.poly([(27, 14), (33, 14), (41, 6), (36, 6)], (120, 66, 46))
s.ell(4, 6, 14, 12.5, (112, 104, 88))
s.ell(5, 6.6, 12, 10.4, (138, 130, 110))
s.save("GBEDA0", 23, 15)

# Survey sheets, held down by a stone: squares on them, and no two the same.
s = Sheet(44, 14)
for (x, y, dx), c in (((3, 6, 3), (150, 142, 118)), ((17, 3, -2), (166, 158, 132)), ((25, 7, 4), (142, 132, 108)), ((10, 8, 2), (174, 166, 142))):
    s.poly([(x + dx, y), (x + 14 + dx, y), (x + 15, y + 5), (x, y + 5)], (52, 46, 38))
    s.poly([(x + dx, y - .5), (x + 14 + dx, y - .5), (x + 15, y + 4.3), (x, y + 4.3)], c)
    for k in range(3):
        s.line([(x + dx + 2 + k * 4, y), (x + 2 + k * 4.4, y + 4)], (84, 58, 44), 0.5)
    s.line([(x + dx, y + 1.6), (x + 14, y + 1.6 + (dx & 1))], (84, 58, 44), 0.5)
s.ell(20, 6, 26, 10, (70, 64, 58))
s.save("GMAPA0", 22, 12, 7)

# A recorder: a small steel case with its lid up, a green lamp, a wire.
s = Sheet(24, 18)
s.poly([(4, 9), (18, 9), (20, 16), (3, 16)], (44, 44, 46))
s.poly([(4, 9), (18, 9), (19, 12), (3.6, 12)], (92, 92, 92))
s.poly([(5, 2), (17, 2), (18, 9), (4, 9)], (66, 66, 68))
s.poly([(6.4, 3), (15.8, 3), (16.6, 8), (5.6, 8)], (24, 30, 26))
s.line([(7, 6), (9, 4.6), (11, 6.6), (13, 4), (15.6, 6)], (78, 142, 78), 0.7)
s.ell(15.6, 12.8, 17.6, 14.8, (110, 200, 100))
s.line([(20, 15), (22, 13), (22.6, 10)], (30, 30, 30), 0.8)
s.save("GLOGA0", 12, 16, 6)

# A kettle and two cups.
s = Sheet(26, 14)
s.ell(3, 3.5, 13, 12.5, (60, 58, 56))
s.ell(4, 4, 10, 9, (112, 108, 102))
s.line([(4, 5), (8, 1), (12, 5)], (44, 42, 40), 0.9)
s.poly([(12, 7), (15.4, 5), (15.4, 6.6), (12, 9.4)], (82, 78, 74))
for x in (16, 21):
    s.poly([(x, 8), (x + 4, 8), (x + 3.6, 12.6), (x + .4, 12.6)], (126, 118, 104))
    s.ell(x, 7.2, x + 4, 9, (34, 24, 18))
s.save("GCUPA0", 13, 12, 7)


def stones(s, cx, cy, rx, ry, count, c):
    for k in sorted(range(count), key=lambda k: np.sin(k * 2 * np.pi / count)):
        a = k * 2 * np.pi / count
        x, y, r = cx + rx * np.cos(a), cy + ry * np.sin(a), 2.5 + 0.7 * ((k * 7) % 3) / 2
        s.ell(x - r, y - r * .8, x + r, y + r * .8, tuple(v // 2 for v in c))
        s.ell(x - r * .9, y - r * .8, x + r * .5, y + r * .3, c)


# A ring of stones: cold, with ash in it; and the same for a fire that burns (gh_things.def puts it in).
for name, bed in (("GASHA0", ((58, 54, 50), (96, 92, 86))), ("GRNGA0", ((74, 30, 12), (196, 92, 24)))):
    s = Sheet(34, 14)
    s.ell(5, 4, 29, 12, (30, 26, 22))
    s.ell(8, 5, 26, 11, bed[0])
    s.ell(12, 6, 22, 9.6, bed[1])
    s.line([(10, 10), (22, 6.5)], (26, 20, 16), 1.5)
    s.line([(13, 6), (25, 9.6)], (34, 26, 20), 1.4)
    stones(s, 17, 8, 13, 4.4, 11, (112, 102, 90))
    s.save(name, 17, 12)

# Wood that is stacked and was never lit.
s = Sheet(34, 20)
for k, (x0, y0, x1, y1) in enumerate(((8, 15, 24, 11), (10, 11, 26, 15), (9, 14, 18, 4), (26, 14, 16, 3), (17, 15, 17.6, 3))):
    s.line([(x0, y0 + .7), (x1, y1 + .7)], (40, 30, 22), 2.6)
    s.line([(x0, y0), (x1, y1)], (118 - k * 6, 92 - k * 5, 64 - k * 3), 1.7)
stones(s, 17, 14, 13, 4, 11, (112, 102, 90))
s.save("GPYRA0", 17, 18)

# The stalker's spit, bubbling; and what shows where the serpent swims under the floor.
for f in range(2):
    s = Sheet(52, 16)
    s.ell(3, 3, 49, 15, (22, 30, 12))
    s.ell(6, 4, 44, 13, (38, 52, 20))
    s.ell(12, 5, 34, 10, (58, 76, 30))
    for k in range(7):
        x, y = 9 + (k * 13 + f * 9) % 32, 5 + (k * 5 + f * 3) % 7
        s.ell(x, y, x + 3.4, y + 2.4, (112, 124, 62))
        s.ell(x + .8, y + .5, x + 2.2, y + 1.5, (40, 52, 22))
    s.save("GPUD" + "AB"[f] + "0", 26, 13)
    s = Sheet(60, 18)
    for k, c in ((0, (70, 78, 84)), (1, (150, 160, 164)), (2, (60, 70, 78)), (3, (128, 140, 146))):
        r = 1 - k * 0.24 - f * 0.09
        s.ell(30 - 28 * r, 9 - 8 * r, 30 + 28 * r, 9 + 8 * r, c)
        s.ell(30 - 24 * r, 9 - 6.6 * r, 30 + 24 * r, 9 + 6.6 * r, (24, 30, 36))
    s.save("GRIP" + "AB"[f] + "0", 30, 12, 12, holes=lambda yx: (yx[0] * 3 + yx[1]) % 5 != 0)
print(len(list(OUT.glob("*.png"))), "pictures")
