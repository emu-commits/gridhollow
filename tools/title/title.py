#!/usr/bin/env python3
# Draw the title picture, the carved lettering and the app icon.
# Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
#
# Usage: title.py freedoom1.wad          (README.md beside this file says more)
#
# Not part of the build: it needs numpy and Pillow, and its results are kept in
# art/title/. Everything is our own drawing; the grain of rock and ground is
# Freedoom's.
import math
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parent.parent.parent
OUT = ROOT / "art" / "title"
sys.path.insert(0, str(ROOT / "tools" / "spacekit"))
import wad                          # noqa: E402

W = wad.Wad(sys.argv[1])
PAL = W.palette.astype(float)
RNG = np.random.default_rng(7)
# Colours the title may use: greys, browns, tans, embers. No pure reds, greens, blues.
OK = [c for c in range(256) if c not in (0,) and (
    c in range(1, 3) or c in range(5, 9) or 13 <= c <= 15 or 56 <= c < 112 or 128 <= c < 152
    or c in (4, 52, 53, 54, 55, 160, 161, 162, 163, 164, 165, 166, 167, 212, 213, 214, 236, 237, 238, 239))]


def quantize(rgb, grain=5.0):
    """Nearest palette colours, with a little noise so that no bands show."""
    n = RNG.normal(0, grain, rgb.shape[:2])[..., None]
    v = np.clip(rgb + n * np.clip(rgb.mean(-1, keepdims=True) / 60, 0.15, 1), 0, 255)
    p = PAL[OK]
    w = np.array([0.9, 1.2, 0.9])
    d = (((v[:, :, None, :] - p[None, None]) * w) ** 2).sum(-1)
    return np.array(OK, np.uint8)[d.argmin(-1)]


def save(name, idx, left=0, top=0):
    im = Image.fromarray(idx.astype(np.uint8), "P")
    im.putpalette(PAL.astype(np.uint8).flatten().tolist())
    im.save(OUT / f"{name}_{left}_{top}.png", optimize=True)


def smooth(v, a, b):
    t = np.clip((v - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def flat(name):
    return PAL[W.picture(name)]


def light(tex):
    """The grain of a texture: brightness round 1."""
    g = tex.mean(-1)
    return g / g.mean()


# ---------------------------------------------------------------------------
# The picture: you stand on the first moon. The next one hangs ahead, its vaults cut
# in rows, one of them lit. Five more wait behind it.
WIDE, HIGH, HORIZON = 320, 200, 151
MOONS = [(236, 97, 47.0), (164, 71, 9.5), (135, 64, 6.6), (112, 61, 4.7), (94, 60, 3.4), (80, 60.5, 2.4)]
SUN = np.array([0.80, -0.36, 0.30])
SUN = SUN / np.linalg.norm(SUN)
LAMP = np.array([255.0, 178.0, 74.0])


def moon(img, cx, cy, r, tint, tex, seed, dim=1.0):
    n = 4                           # dots drawn for each one kept, each way
    x0, x1 = int(cx - r - 3), int(cx + r + 4)
    y0, y1 = int(cy - r - 3), int(cy + r + 4)
    ys, xs = np.mgrid[y0 * n: y1 * n, x0 * n: x1 * n]
    dx, dy = ((xs + 0.5) / n - cx) / r, ((ys + 0.5) / n - cy) / r
    d2 = dx * dx + dy * dy
    on = d2 <= 1
    dz = np.sqrt(np.clip(1 - d2, 0, 1))
    lon, lat = np.arctan2(dx, dz + 1e-9), np.arcsin(np.clip(dy, -1, 1))
    k = max(24.0, 1.1 * r)
    u, v = (lon * k + seed * 13).astype(int) % 64, (lat * k + seed * 7).astype(int) % 64
    g = 1 + 0.75 * (light(tex)[v, u] - 1)
    bx, by = np.zeros_like(dx), np.zeros_like(dx)
    pick = np.random.default_rng(seed)
    for _ in range(46 if r > 20 else 10 if r > 5 else 0):          # craters: bowls that catch the light
        a, b, size = pick.uniform(-1.4, 1.4), pick.uniform(-1.2, 1.2), 0.045 + 0.17 * pick.random() ** 3
        ex, ey = dx - math.sin(a) * math.cos(b), dy - math.sin(b)
        far = np.sqrt((ex / max(0.35, math.cos(a))) ** 2 + (ey / max(0.35, math.cos(b))) ** 2) / size
        k_ = np.where(far < 1, far ** 3, 0) - 0.8 * np.where((far >= 1) & (far < 1.5), (1.5 - far) * 2, 0)
        bx -= k_ * ex / size * 0.55
        by -= k_ * ey / size * 0.55
    sun = SUN[0] * (dx + bx) + SUN[1] * (dy + by) + SUN[2] * dz
    sun = np.where(SUN[0] * dx + SUN[1] * dy + SUN[2] * dz > -0.08, sun, 0)
    day = np.clip(sun + 0.02, 0, 1) ** 0.8
    c = (tint * (g * day)[..., None]) + np.array([9.0, 9.0, 10.0]) * g[..., None]
    c = c * dim
    ps = c.reshape(y1 - y0, n, x1 - x0, n, 3)
    a = on.reshape(y1 - y0, n, x1 - x0, n)
    cover = a.mean((1, 3))
    col = (ps * a[..., None]).sum((1, 3)) / np.maximum(a.sum((1, 3)), 1)[..., None]
    img[y0:y1, x0:x1] = img[y0:y1, x0:x1] * (1 - cover[..., None]) + col * cover[..., None]


def vaults(img, cx, cy, r):
    """The square mouths of the vaults, evenly over the globe like squares on a grid."""
    step, half, n = 0.40, 0.050, 6
    ys, xs = np.mgrid[int(cy - r) * n: int(cy + r + 1) * n, int(cx - r) * n: int(cx + r + 1) * n]
    dx, dy = ((xs + 0.5) / n - cx) / r, ((ys + 0.5) / n - cy) / r
    d2 = dx * dx + dy * dy
    dz = np.sqrt(np.clip(1 - d2, 0, 1))
    # The globe is tipped a little.
    t = math.radians(-17)
    ax, ay = dx * math.cos(t) - dy * math.sin(t), dx * math.sin(t) + dy * math.cos(t)
    lon, lat = np.arctan2(ax, dz + 1e-9), np.arcsin(np.clip(ay, -1, 1))
    i, j = np.round(lon / step), np.round(lat / step)
    inside = (np.abs(lon - i * step) < half) & (np.abs(lat - j * step) < half) & (d2 < 0.93)
    edge = (np.abs(lon - i * step) < half * 1.7) & (np.abs(lat - j * step) < half * 1.7) & (d2 < 0.93) & ~inside
    sun = SUN[0] * dx + SUN[1] * dy + SUN[2] * dz
    shape = (int(cy + r + 1) - int(cy - r), n, int(cx + r + 1) - int(cx - r), n)
    hole = inside.reshape(shape).mean((1, 3))[..., None]
    rim = (edge * np.clip(0.25 + sun, 0.10, 0.6)).reshape(shape).mean((1, 3))[..., None]
    part = img[int(cy - r): int(cy + r + 1), int(cx - r): int(cx + r + 1)]
    part *= 1 - 0.9 * hole
    part += rim * np.array([46.0, 42.0, 38.0])
    # The lit one, on the night side.
    a, b = -1 * step, 0 * step
    px, py = math.sin(a) * math.cos(b), math.sin(b)
    x, y = px * math.cos(-t) - py * math.sin(-t), px * math.sin(-t) + py * math.cos(-t)
    return cx + x * r, cy + y * r


def title():
    img = np.zeros((HIGH, WIDE, 3))
    ys, xs = np.mgrid[0:HIGH, 0:WIDE].astype(float)
    # Night: a few stars over almost nothing, a breath of dust along the moons.
    img += sky()
    band = np.exp(-((ys - (64 + 0.13 * (xs - 80))) / 26) ** 2) * smooth(xs, -80, 200)
    img += band[..., None] * np.array([13.0, 10.0, 8.5]) * (0.7 + 0.3 * light(flat("F_SKY1"))[(ys.astype(int) // 2) % 64, (xs.astype(int) // 3) % 64])[..., None]
    rock, dust, scorch = flat("RROCK09"), flat("FLAT5_5"), flat("RROCK16")
    tints = [np.array(c, float) for c in ((186, 176, 162), (176, 150, 118), (150, 150, 152), (182, 132, 92), (160, 156, 146), (150, 132, 112))]
    for k in range(len(MOONS) - 1, -1, -1):
        cx, cy, r = MOONS[k]
        moon(img, cx, cy, r, tints[k], (scorch, rock, scorch, dust, rock, dust)[k], k + 3, 1.0 if k == 0 else 1.05 - 0.05 * k)
    cx, cy, r = MOONS[0]
    lx, ly = vaults(img, cx, cy, r)

    # Its light: the mouth itself, a glow, and a faint thread straight up.
    out = np.array([0.0, -1.0])
    ax, ay = xs + 0.5 - lx, ys + 0.5 - ly
    along, side = ax * out[0] + ay * out[1], -ax * out[1] + ay * out[0]
    d = np.hypot(ax, ay)
    beam = np.exp(-(side / (0.75 + np.clip(along, 0, 999) * 0.010)) ** 2) * (along > 0) * np.exp(-np.clip(along, 0, 999) / 13)
    img += LAMP * (1.05 * np.exp(-(d / 1.7) ** 2) + 0.36 * np.exp(-d / 5.0) + 0.10 * np.exp(-d / 17) + 0.42 * beam)[..., None]

    # The ground: long dunes of the first moon, low sun from the right.
    top = HORIZON - 3.2 * np.sin(xs[0] / 47 + 0.6) - 1.6 * np.sin(xs[0] / 17 + 2) - 9 * smooth(xs[0], 90, -30) - 5 * smooth(xs[0], 270, 340)
    far = top - 3 - 3.5 * np.abs(np.sin(xs[0] / 31 + 1.1)) ** 2 * smooth(xs[0], 30, 120)
    g9, g5 = light(rock), light(dust)
    n1, n2 = noise(700, 700, (46, 46), 3), noise(700, 700, (9, 9), 4)
    for x in range(WIDE):
        for y in range(int(far[x]), HIGH):
            if y < top[x]:                              # a ridge far off
                img[y, x] = np.array([40.0, 29.0, 21.0]) * (0.55 + 0.5 * g9[(y * 3) % 64, (x * 2) % 64]) * (0.75 + 0.25 * (y - far[x] < 1.2))
                continue
            z = 640 / (y - top[x] + 5.5)
            u, v = (x - 236) * z / 60, z * 1.9
            hill = n1[int(v * 2.2) % 700, int(u * 0.8 + 350) % 700]
            lump = n2[int(v * 2.6) % 700, int(u * 1.1 + 350) % 700]
            g = 0.6 * g9[int(v * 2.4) % 64, int(u * 2) % 64] + 0.4 * g5[int(v) % 64, int(u) % 64]
            near = (y - top[x]) / (HIGH - top[x])
            lit = (1.02 - 0.80 * near) * (0.20 + 0.80 * smooth(x, 20, 250)) * (0.55 + 0.45 * hill + 0.35 * lump)
            edge = 1.3 if y - top[x] < 1.2 else 1.0
            img[y, x] = np.array([146.0, 97.0, 58.0]) * g * lit * edge
    for _ in range(60):                                 # stones, each with a lit side and a shadow
        x, y = RNG.integers(2, WIDE - 4), int(HORIZON + 4 + 46 * RNG.random() ** 1.3)
        near = (y - HORIZON) / 49
        w = 0.7 + 3.4 * near * RNG.random() ** 2
        e = np.clip(1.4 - np.hypot((xs + 0.5 - x) / w, (ys + 0.5 - y) / (0.62 * w)), 0, 1)
        d = np.exp(-(((xs + 0.5 - x + 1.7 * w) / (1.5 * w)) ** 2 + ((ys + 0.5 - y - 0.45 * w) / (0.4 * w)) ** 2))
        img *= (1 - 0.6 * d)[..., None]
        col = np.array([104.0, 74.0, 50.0]) * (0.5 + 0.5 * smooth(x, 0, 250)) * (1 - 0.6 * near)
        side = 0.45 + 0.75 * np.clip((xs + 0.5 - x) / w * 0.7 - (ys + 0.5 - y) / w * 0.6 + 0.3, 0, 1)
        img = img * (1 - e[..., None]) + (col * side[..., None]) * e[..., None]

    # Tracks: from the figure's feet on over the rise.
    fx, fy = 214, 181
    for k in range(17):
        t = k / 16
        y = fy - 1 - (fy - 1 - (HORIZON + 3.5)) * (1 - (1 - t) ** 2.0)
        x = fx + 5 + 21 * t + 7 * math.sin(t * 4) + (1 if k % 2 else -1) * (3.0 * (1 - t) + 0.4)
        s = 1.55 * (1 - t) + 0.35
        e = np.exp(-(((xs + 0.5 - x) / (1.25 * s)) ** 2 + ((ys + 0.5 - y) / (0.62 * s)) ** 2))
        l = np.exp(-(((xs + 0.5 - x + 1.2 * s) / (1.1 * s)) ** 2 + ((ys + 0.5 - y - 0.5 * s) / (0.6 * s)) ** 2))
        img *= (1 - 0.85 * e)[..., None]
        img += (l * 34 * (1 - 0.4 * t))[..., None] * np.array([1.0, 0.72, 0.45])

    # The figure, from behind: a heavy suit, a pack, a round helmet, a bladed staff.
    m, tn = figure()
    h, w = m.shape
    right = np.pad(m, ((0, 0), (0, 1)))[:, 1:]
    up = np.pad(m, ((1, 0), (0, 0)))[:-1]
    rim = np.clip(m - right, 0, 1) + 0.3 * np.clip(m - up, 0, 1)
    x0, y0 = fx - 14, fy - h + 1
    # its shadow, long, away from the sun
    for k in range(h):
        yy = fy + int(k * 0.10)
        xx = x0 - int(k * 1.15) - 1
        for i in range(w):
            if 0 <= xx + i < WIDE and yy < HIGH:
                img[yy, xx + i] *= 1 - 0.55 * m[h - 1 - k, i] * (1 - 0.75 * k / h)
    part = img[y0: y0 + h, x0: x0 + w]
    body = np.array([10.0, 9.0, 9.0]) + tn[..., None] * np.array([62.0, 55.0, 48.0])
    body += rim[..., None] * np.array([176.0, 132.0, 88.0])
    part *= 1 - m[..., None]
    part += body * m[..., None]

    # Darker toward the edges and behind the rows of the menu.
    img *= (1 - 0.35 * smooth(np.hypot((xs - 175) / 190, (ys - 95) / 125), 0.75, 1.35))[..., None]
    return img


def figure():
    """Shape and light and dark of the figure, 30 by 47 dots, feet at the bottom."""
    n, w, h = 16, 34, 47
    shape = Image.new("L", (w * n, h * n))
    tone = Image.new("L", (w * n, h * n))
    a, b = ImageDraw.Draw(shape), ImageDraw.Draw(tone)

    def poly(pts, t):
        p = [(x * n, y * n) for x, y in pts]
        a.polygon(p, fill=255)
        b.polygon(p, fill=int(t * 255))

    def ball(x, y, rx, ry, t):
        p = ((x - rx) * n, (y - ry) * n, (x + rx) * n, (y + ry) * n)
        a.ellipse(p, fill=255)
        b.ellipse(p, fill=int(t * 255))

    poly([(9.0, 27), (13.6, 27), (13.2, 37), (13.0, 46), (8.2, 46), (8.6, 38)], 0.20)       # legs
    poly([(14.4, 27), (19.4, 27), (20.2, 37), (20.8, 46), (15.8, 46), (15.2, 37)], 0.30)
    poly([(7.6, 44), (13.2, 44), (13.2, 47), (7.2, 47)], 0.12)                              # boots
    poly([(15.6, 44), (21.0, 44), (21.8, 47), (15.6, 47)], 0.16)
    poly([(8.4, 13), (19.8, 13), (20.6, 21), (19.6, 29), (8.8, 29), (7.8, 21)], 0.26)       # body
    poly([(8.6, 13.2), (6.0, 15), (4.4, 22), (4.2, 29), (7.0, 29.4), (7.6, 23), (9.4, 18)], 0.20)     # left arm hangs
    poly([(19.6, 13.2), (22.4, 15), (24.8, 20.4), (27.0, 23.0), (25.6, 25.6), (22.2, 23.6), (19.4, 18.6)], 0.34)  # right one on the staff
    ball(14.1, 7.6, 4.5, 5.0, 0.34)                                                         # helmet
    poly([(10.8, 11.6), (17.4, 11.6), (18.2, 14.2), (10.0, 14.2)], 0.18)
    poly([(9.8, 14.4), (18.4, 14.4), (18.8, 25.6), (9.4, 25.6)], 0.46)                      # pack
    b.rectangle((10.9 * n, 16.2 * n, 17.2 * n, 17.0 * n), fill=30)
    b.rectangle((10.9 * n, 21.4 * n, 17.2 * n, 22.2 * n), fill=30)
    b.rectangle((13.7 * n, 14.4 * n, 14.4 * n, 25.6 * n), fill=50)
    b.rectangle((8.8 * n, 27.4 * n, 19.6 * n, 28.6 * n), fill=20)
    poly([(26.0, 1.5), (27.2, 1.5), (27.2, 46.6), (26.0, 46.6)], 0.30)                      # staff and blade
    poly([(26.0, 1.0), (27.4, -1), (30.6, 3.2), (31.2, 7.6), (29.0, 5.6), (27.2, 5.4)], 0.62)
    ball(26.4, 24.2, 1.6, 1.5, 0.30)
    return (np.array(i.resize((w, h), Image.BOX), float) / 255 for i in (shape, tone))


def sky():
    """A few stars, most of them faint."""
    a = np.zeros((HIGH, WIDE, 3))
    for _ in range(620):
        x, y = RNG.integers(0, WIDE), RNG.integers(0, HIGH)
        warm = RNG.random()
        a[y, x] = np.array([1.0, 0.93 + 0.07 * warm, 0.84 + 0.2 * warm]) * (22 + 190 * RNG.random() ** 5)
    return a


def noise(w, h, step, seed):
    """Smooth random hills, 0 to 1."""
    r = np.random.default_rng(seed)
    g = Image.fromarray((r.random((h // step[1] + 3, w // step[0] + 3)) * 255).astype(np.uint8), "L")
    return np.array(g.resize((g.width * step[0], g.height * step[1]), Image.BICUBIC), float)[:h, :w] / 255


# ---------------------------------------------------------------------------
# The lettering: capitals drawn with a broad pen held level, as in old inscriptions,
# so uprights come out heavy and bars thin. Coordinates: 0..100 up from the line.
def arc(cx, cy, rx, ry, a, b, n=60):
    return [(cx + rx * math.cos(math.radians(a + (b - a) * i / n)), cy + ry * math.sin(math.radians(a + (b - a) * i / n))) for i in range(n + 1)]


def bez(p0, p1, p2, p3, n=40):
    return [tuple((1 - t) ** 3 * a + 3 * (1 - t) ** 2 * t * b + 3 * (1 - t) * t * t * c + t ** 3 * d
                  for a, b, c, d in zip(p0, p1, p2, p3)) for t in (i / n for i in range(n + 1))]


# Each letter: width, strokes (points; a leading number thins the pen), feet (x, y, up?).
S1 = bez((49, 84), (40, 106), (4, 104), (7, 74)) + bez((7, 74), (10, 50), (52, 54), (52, 26)) + bez((52, 26), (52, -8), (12, -6), (3, 18))
GLYPHS = {
    "A": (70, [[0.45, (6, 0), (35, 100)], [(35, 100), (63, 0)], [(17, 34), (52, 34)]], [(6, 0), (63, 0)]),
    "B": (58, [[(12, 0), (12, 100)], [(12, 98), (26, 98)] + arc(26, 76, 20, 22, 90, -90) + [(12, 54)], [(12, 54), (28, 54)] + arc(28, 28, 24, 26, 90, -90) + [(12, 2)]], [(12, 0), (12, 100)]),
    "C": (66, [arc(42, 50, 34, 49, 48, 312)], [(65, 86, 0.7), (65, 14, 0.7)]),
    "D": (72, [[(12, 0), (12, 100)], [(12, 98), (24, 98)] + arc(26, 50, 38, 48, 90, -90) + [(12, 2)]], [(12, 0), (12, 100)]),
    "E": (54, [[(12, 0), (12, 100)], [(12, 98), (47, 98)], [(12, 52), (39, 52)], [(12, 2), (49, 2)]], [(12, 0), (12, 100), (47, 94, 0.8), (49, 7, 0.8), (39, 52, 0.7)]),
    "F": (50, [[(12, 0), (12, 100)], [(12, 98), (46, 98)], [(12, 52), (38, 52)]], [(12, 0), (12, 100), (46, 94, 0.8), (38, 52, 0.7)]),
    "G": (70, [arc(42, 50, 34, 49, 48, 292), [(62, 40), (62, 4)], [(48, 42), (62, 42)]], [(65, 86, 0.7), (62, 42)]),
    "H": (72, [[(12, 0), (12, 100)], [(60, 0), (60, 100)], [(12, 51), (60, 51)]], [(12, 0), (12, 100), (60, 0), (60, 100)]),
    "I": (24, [[(12, 0), (12, 100)]], [(12, 0), (12, 100)]),
    "J": (36, [[(24, 100), (24, 16)] + arc(8, 14, 16, 16, 0, -110)], [(24, 100)]),
    "K": (66, [[(12, 0), (12, 100)], [0.45, (56, 100), (13, 46)], [(24, 58), (60, 0)]], [(12, 0), (12, 100), (56, 100), (60, 0)]),
    "L": (54, [[(12, 0), (12, 100)], [(12, 2), (50, 2)]], [(12, 0), (12, 100), (50, 8, 0.8)]),
    "M": (86, [[0.5, (13, 0), (13, 100)], [(13, 100), (43, 8)], [0.5, (43, 8), (73, 100)], [(73, 100), (73, 0)]], [(13, 0), (13, 100), (73, 0), (73, 100)]),
    "N": (74, [[0.5, (13, 0), (13, 100)], [(13, 100), (62, 0)], [0.5, (62, 0), (62, 100)]], [(13, 0), (13, 100), (62, 100)]),
    "O": (80, [arc(40, 50, 33, 49, 0, 360)], []),
    "P": (56, [[(12, 0), (12, 100)], [(12, 98), (26, 98)] + arc(28, 73, 22, 25, 90, -90) + [(12, 48)]], [(12, 0), (12, 100)]),
    "Q": (80, [arc(40, 50, 33, 49, 0, 360), [(42, 18), (74, -14)]], []),
    "R": (64, [[(12, 0), (12, 100)], [(12, 98), (26, 98)] + arc(28, 75, 21, 23, 90, -90) + [(12, 52)], [(30, 52), (58, 0)]], [(12, 0), (12, 100), (58, 0)]),
    "S": (58, [S1], [(50, 86, 0.7), (5, 15, 0.7)]),
    "T": (64, [[(32, 0), (32, 100)], [(5, 98), (59, 98)]], [(32, 0), (5, 94, 0.8), (59, 94, 0.8)]),
    "U": (70, [[(12, 100), (12, 32)] + bez((12, 32), (12, -10), (58, -10), (58, 32)) + [], [0.55, (58, 32), (58, 100)]], [(12, 100), (58, 100)]),
    "V": (68, [[(6, 100), (34, 0)], [0.45, (34, 0), (62, 100)]], [(6, 100), (62, 100)]),
    "W": (98, [[(6, 100), (30, 0)], [0.45, (30, 0), (49, 92)], [(49, 92), (70, 0)], [0.45, (70, 0), (92, 100)]], [(6, 100), (92, 100)]),
    "X": (66, [[(7, 100), (59, 0)], [0.45, (59, 100), (7, 0)]], [(7, 0), (7, 100), (59, 0), (59, 100)]),
    "Y": (66, [[(6, 100), (33, 46), (33, 0)], [0.45, (60, 100), (33, 46)]], [(6, 100), (60, 100), (33, 0)]),
    "Z": (60, [[(8, 98), (53, 98)], [(52, 98), (7, 2)], [(7, 2), (54, 2)]], [(8, 94, 0.8), (54, 7, 0.8)]),
}


def mask(ch, cap, heavy, wide):
    """How much of each dot a letter covers, cap dots tall; and its width in dots."""
    n = 12
    w, strokes, feet = GLYPHS[ch]
    s = cap * n / 100
    pad = 3 * n
    W_ = int(math.ceil(w * wide * s / n)) + 6
    H_ = cap + 8
    im = Image.new("L", (W_ * n, H_ * n))
    dr = ImageDraw.Draw(im)
    at = lambda p: (pad + p[0] * wide * s, 4 * n + (100 - p[1]) * s)
    nx, ny = heavy * n / 2, 0.42 * heavy * n / 2
    ny = max(ny, 0.52 * n)
    for st in strokes:
        thin = 1.0
        if not isinstance(st[0], tuple):
            thin, st = st[0], st[1:]
        pts = [at(p) for p in st]
        for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
            m = max(1, int(math.hypot(x1 - x0, y1 - y0) / (n / 6)))
            for k in range(m + 1):
                x, y = x0 + (x1 - x0) * k / m, y0 + (y1 - y0) * k / m
                a = max(nx * thin, 0.5 * n)
                dr.ellipse((x - a, y - ny, x + a, y + ny), fill=255)
    for f in feet:                  # small wedges where a chisel would finish the stroke
        x, y = at(f)
        k = f[2] if len(f) > 2 else 1.0
        if k == 1.0:
            sign = -1 if f[1] < 50 else 1
            h, sp = 0.09 * cap * n, nx + 0.085 * cap * n
            dr.polygon([(x - sp, y - ny * sign * 0.2), (x + sp, y - ny * sign * 0.2), (x + nx * 0.9, y + sign * h), (x - nx * 0.9, y + sign * h)], fill=255)
        else:
            h = 0.085 * cap * n * k
            dr.ellipse((x - ny, y - h, x + ny, y + h), fill=255)
    a = np.array(im.resize((W_, H_), Image.BOX), float) / 255
    return a


def letters(prefix, cap, heavy, wide, bright):
    """Every capital as a picture in worn bone, lit from the upper right."""
    for ch in GLYPHS:
        a = mask(ch, cap, heavy, wide)
        used = np.where(a.max(0) > 0.3)[0]
        a = a[:, used[0]: used[-1] + 1]
        h, w = a.shape
        big = cap > 20
        y = np.arange(h)[:, None]
        down = np.clip((y - 4) / cap, 0, 1)
        col = np.array([233.0, 219.0, 192.0]) * (1 - down)[..., None] + np.array([128.0, 100.0, 70.0]) * down[..., None]
        col = np.broadcast_to(col, (h, w, 3)).copy() * bright
        if big:
            soft = np.array(Image.fromarray((a * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.1)), float) / 255
            gx = np.gradient(np.pad(soft, 1, mode="edge"), axis=1)[1:-1, 1:-1]
            gy = np.gradient(np.pad(soft, 1, mode="edge"), axis=0)[1:-1, 1:-1]
            col *= (1 + np.clip(-0.9 * gx + 0.9 * gy, -0.5, 0.35))[..., None]
            g = light(flat("RROCK09"))
            sx = ord(ch) * 11
            wear = np.array([[g[(yy * 2) % 64, (xx * 2 + sx) % 64] for xx in range(w)] for yy in range(h)])
            col *= (1 + 0.42 * (wear - 1))[..., None]
            if ch == "O":           # the hollow: a ring lit like a moon with the sun behind it
                yy, xx = np.mgrid[0:h, 0:w]
                ang = np.arctan2(-(yy - (h - 1) / 2), (xx - (w - 1) / 2))
                l = 0.5 + 0.5 * np.cos(ang - math.radians(38))
                col = (np.array([96.0, 72.0, 48.0]) * (1 - l ** 1.3)[..., None] + np.array([255.0, 214.0, 140.0]) * (l ** 1.3)[..., None])
                col *= (1 + 0.3 * (wear - 1))[..., None]
        cut = 0.34
        col = col * np.clip(0.30 + 0.75 * a, 0, 1)[..., None]
        idx = quantize(col, 3 if big else 0)
        idx[a < cut] = 255
        rows = np.where((idx != 255).any(1))[0]
        idx = idx[rows[0]: rows[-1] + 1]
        # The top offset puts the line the letters stand on at the point they are drawn at.
        save(f"{prefix}{ch}", idx, 0, 4 + cap - rows[0])


# ---------------------------------------------------------------------------
def icon():
    """64x64: the next moon, close, with its lit vault."""
    global MOONS
    n = 64
    img = np.zeros((n, n, 3)) + np.array([7.0, 7.0, 9.0])
    moon(img, 32, 32, 25.5, np.array([196.0, 178.0, 150.0]), flat("RROCK16"), 4)
    ys, xs = np.mgrid[0:n, 0:n].astype(float)
    k = 5                           # a grid of square mouths, big enough to read at any size
    for j in range(-2, 3):
        for i in range(-2, 3):
            x, y, s = 32 + i * 8.4 * math.cos(i * 0.16), 32 + j * 8.4 * math.cos(j * 0.16), k - 0.55 * (abs(i) + abs(j))
            if math.hypot(x - 32, y - 32) > 22:
                continue
            x0, y0 = int(round(x - s / 2)), int(round(y - s / 2))
            s = int(round(s))
            if (i, j) == (0, 0):
                continue
            img[y0: y0 + s, x0: x0 + s] *= 0.16
    d = np.hypot(xs + 0.5 - 32, ys + 0.5 - 32)
    img[29:35, 29:35] = LAMP
    img[30:34, 30:34] = (255, 236, 176)
    img += LAMP * (0.55 * np.exp(-np.clip(d - 3, 0, 99) / 3.2))[..., None]
    up = np.exp(-((xs + 0.5 - 32) / (1.6 + np.clip(32 - ys, 0, 99) * 0.03)) ** 2) * (ys < 29) * np.exp(-np.clip(29 - ys, 0, 99) / 24)
    img += LAMP * (0.9 * up)[..., None]
    Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)).save(ROOT / "web" / "icon.png", optimize=True)


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    for f in OUT.glob("*.png"):
        f.unlink()
    save("GHTITLE", quantize(title()))
    letters("GHBIG", 31, 5.0, 0.98, 1.0)
    letters("GHCAP", 13, 2.3, 1.02, 1.12)
    icon()
