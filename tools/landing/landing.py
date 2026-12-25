#!/usr/bin/env python3
# Draw the ship of the landing and leaving scenes, and write down the ways it flies.
# Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
#
# Usage: landing.py freedoom1.wad [SHIP] [LIFT]   (README.md beside this file says more)
#
# Not part of the build: it needs numpy and Pillow, and its results are kept.
#   art/landing/SHIPnn_left_top.png   the ship, as the scene's camera sees it
#   art/landing/LIFTnn_left_top.png   the same for leaving
#   game/gh_landing.def, game/gh_leaving.def   camera and ship for every tic of each flight
#
# The ship is the lander that stands on the pad in the level: its shape and its
# pictures are read from game/gh_land.c, so what flies in is what stands there
# afterwards. Only what the pad hides is added here: the belly and the engines.
# Each picture is drawn through the engine's own camera at one moment of the flight,
# one dot for one dot on the screen, so it is as sharp as a view can be, and the
# game only has to stretch it a little until the next one.
import math
import re
import sys
from multiprocessing import Pool
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tools" / "spacekit"))
from model import raster            # noqa: E402
from render import Shade, fbm, lin  # noqa: E402
import wad                          # noqa: E402

SS = 4                              # dots drawn for each one kept, each way
PAD = 40                            # height of the landing pad
HOME = np.array([1824.0, 608.0, PAD])   # the middle of the lander, on the pad
SUN = np.array([-22.0, -11.0, 13.0])    # as in LightGround, game/gh_level.c
SUN /= np.linalg.norm(SUN)

# ---------------------------------------------------------------------------
# The flight. T: tics from the first picture to touchdown (35 a second).
T = 122


def smooth(v, a, b):
    t = min(1.0, max(0.0, (v - a) / (b - a)))
    return t * t * (3 - 2 * t)


def moment(t):
    """Camera and ship at tic t: x, y, z, angle, horizon; x, y, z, yaw, pitch, roll."""
    r = max(0.0, T - t)
    up = 0.034 * r * r * (1 + (r / 46) ** 2)            # falling fast, then feeling for the pad
    u = max(0.0, r - 16)
    out = 0.055 * u * u * (1 + (u / 34) ** 2)
    way = math.radians(47 - 4 * smooth(r, 20, 90))      # it comes in from the north-east
    ship = HOME + [out * math.cos(way), out * math.sin(way), up]
    turn = smooth(r, 26, 92)
    yaw = 90 + 128 * turn                               # nose first, then round to face north
    pitch = 9 * smooth(r, 8, 40) * (1 - smooth(r, 70, 110)) - 6 * smooth(r, 80, 118)
    roll = -13 * math.sin(math.pi * turn)
    rise = smooth(r, 0, T)
    cam = np.array([1412 - 60 * rise, 300 - 45 * rise, 118 + 34 * rise])
    # The camera follows, a little late.
    angle = 43 + 3 * smooth(r, 10, 100)
    rows = 6 + 50 * smooth(r, 14, 100)
    return np.round(cam), angle, round(rows), np.round(ship), yaw, pitch, roll


# Leaving. L: tics from the first movement to the last picture on the ground.
L = 104


def leaving(t):
    """The same for the way up: it lifts, turns its nose away and climbs out of sight."""
    f = float(t)
    up = 0.022 * f * f * (1 + (f / 47) ** 2)
    u = max(0.0, f - 22)
    out = 0.042 * u * u * (1 + (u / 30) ** 2)
    way = math.radians(118)
    ship = HOME + [out * math.cos(way), out * math.sin(way), up]
    turn = smooth(f, 14, 70)
    yaw = 90 + 34 * turn
    pitch = 15 * smooth(f, 16, 52)
    roll = 11 * math.sin(math.pi * smooth(f, 14, 84))
    cam = np.array([2168.0, 236.0, 96.0])
    to = ship - cam
    bearing = math.degrees(math.atan2(to[1], to[0]))
    angle = 133 + 0.8 * (bearing - math.degrees(math.atan2(HOME[1] - cam[1], HOME[0] - cam[0])))
    high = 160 * (to[2] + 60) / math.hypot(to[0], to[1])
    rows = min(84, max(8, 8 + 0.86 * high))
    return np.round(cam), angle, round(rows), np.round(ship), yaw, pitch, roll


FLIGHTS = {"SHIP": (moment, T), "LIFT": (leaving, L)}

# ---------------------------------------------------------------------------
# The shape

def lander():
    """The lander's cells and what they are made of, from the level's source."""
    src = (ROOT / "game" / "gh_land.c").read_text()
    rows = re.findall(r'"([^"]*)"', re.search(r"lander\[\] = \{(.*?)\};", src, re.S).group(1))
    x0, top = map(int, re.search(r"LandStamp\(lander, \d+, (\d+), (\d+)\)", src).groups())
    kinds = {}
    for ch, up, side, flat, land in re.findall(r"\{ '(\w)', (\d+),\s*TX_(\w+),\s*FL_(\w+),\s*LAND_(\w+),", src):
        kinds[ch] = (int(up), side, flat, land == "ROUND")
    cells = {(x0 + i, top - j): kinds[ch] for j, row in enumerate(rows) for i, ch in enumerate(row) if ch != " "}
    return cells


class Mesh:
    def __init__(self):
        self.P, self.UV, self.M, self.mats = [], [], [], []

    def poly(self, pts, uvs, mat):
        """A flat, convex piece. uvs in dots of the picture; mat: (picture, kind)."""
        if mat not in self.mats:
            self.mats.append(mat)
        for k in range(1, len(pts) - 1):
            self.P.append([pts[0], pts[k], pts[k + 1]])
            self.UV.append([uvs[0], uvs[k], uvs[k + 1]])
            self.M.append(self.mats.index(mat))

    def wall(self, a, b, z0, z1, off, mat):
        n = math.hypot(b[0] - a[0], b[1] - a[1])
        self.poly([(*a, z0), (*b, z0), (*b, z1), (*a, z1)],
                  [(off, z1 - z0), (off + n, z1 - z0), (off + n, 0), (off, 0)], mat)

    def tube(self, x, y, r0, r1, z0, z1, mat, inside, n=14, axis=2):
        """A bell, open at the low end; axis 2 points down, 1 to the tail."""
        def at(k, r, z):
            a = 2 * math.pi * k / n
            return (x + r * math.cos(a), y + r * math.sin(a), z) if axis == 2 else (x + r * math.cos(a), z, y + r * math.sin(a))
        for k in range(n):
            u0, u1 = 48 * k / n, 48 * (k + 1) / n
            self.poly([at(k, r1, z0), at(k + 1, r1, z0), at(k + 1, r0, z1), at(k, r0, z1)],
                      [(u0, 20), (u1, 20), (u1, 0), (u0, 0)], mat)
            up = z0 + (z1 - z0) * 0.7
            self.poly([at(k, r1 * 0.98, z0), at(k + 1, r1 * 0.98, z0), at(k + 1, r0 * 0.6, up), at(k, r0 * 0.6, up)],
                      [(0, 0)] * 4, inside)
        self.poly([at(k, r0 * 0.6, z0 + (z1 - z0) * 0.7) for k in range(n)], [(0, 0)] * n, inside)


# Where the engines are, from the middle of the ship: right, ahead. Game code too
# (s_jets in game/gh_scene.c).
JETS = ((-104, 74), (104, 74), (-104, -106), (104, -106))


def build():
    cells = lander()
    m = Mesh()

    def high(x, y):
        return cells[x, y][0] if (x, y) in cells else 0

    for (x, y), (up, side, flat, rnd) in cells.items():
        X, Y = x * 64, y * 64
        skin, deck = (side, "hull"), (flat, "deck")

        def cut(dx, dy):
            a, b, d = cells.get((x + dx, y)), cells.get((x, y + dy)), cells.get((x + dx, y + dy))
            return 24 if rnd and a == b == d and (a[0] if a else 0) < up else 0
        sw, se, nw, ne = cut(-1, -1), cut(1, -1), cut(-1, 1), cut(1, 1)
        ring = [(X + sw, Y), (X + 64 - se, Y), (X + 64, Y + se), (X + 64, Y + 64 - ne),
                (X + 64 - ne, Y + 64), (X + nw, Y + 64), (X, Y + 64 - nw), (X, Y + sw)]
        ring = [p for i, p in enumerate(ring) if p != ring[i - 1]]
        m.poly([(*p, up) for p in ring], [(p[0], -p[1]) for p in ring], deck)
        m.poly([(*p, 0) for p in ring[::-1]], [(p[0], -p[1]) for p in ring[::-1]], ("FLOOR6_2", "belly"))
        # Walls, with the pictures lined up as the engine lines them up.
        for a, b in zip(ring, ring[1:] + ring[:1]):
            dx, dy = b[0] - a[0], b[1] - a[1]
            if dx and dy:
                low = high(x + (1 if a[0] > X + 32 or b[0] > X + 32 else -1), y)
                off = (a[0] + a[1]) & 63
            elif dx:
                low = high(x, y - 1 if dx > 0 else y + 1)
                off = a[0] if dx > 0 else -a[0]
            else:
                low = high(x + 1 if dy > 0 else x - 1, y)
                off = a[1] if dy > 0 else -a[1]
            if low < up:
                m.wall(a, b, low, up, off, skin)
    for x, y in JETS:
        m.tube(HOME[0] + x, HOME[1] + y, 13, 21, -15, 0, ("AQMETL13", "metal"), ("AQMETL13", "hot"))
    for x in (-17, 17):             # the two bells between the radiators
        m.tube(HOME[0] + x, 40, 9, 15, 406, 452, ("AQMETL13", "metal"), ("AQMETL13", "hot"), axis=1)
    P = np.array(m.P, float) - [HOME[0], HOME[1], 0]
    return P, np.array(m.UV, float), np.array(m.M), m.mats


def spin(yaw, pitch, roll):
    a, b, c = map(math.radians, (yaw - 90, pitch, roll))
    Z = np.array([[math.cos(a), -math.sin(a), 0], [math.sin(a), math.cos(a), 0], [0, 0, 1]])
    X = np.array([[1, 0, 0], [0, math.cos(b), -math.sin(b)], [0, math.sin(b), math.cos(b)]])
    Y = np.array([[math.cos(c), 0, math.sin(c)], [0, 1, 0], [-math.sin(c), 0, math.cos(c)]])
    return Z @ X @ Y


UP = np.array([[1, 0, 0], [0, 0, 1], [0, -1, 0]])   # to the space kit's axes: y is up there


def see(points, cam, angle):
    """Doom's camera: across, down from the horizon, and distance."""
    a = math.radians(angle)
    d = points - cam
    far = d[..., 0] * math.cos(a) + d[..., 1] * math.sin(a)
    side = d[..., 0] * math.sin(a) - d[..., 1] * math.cos(a)
    return 160 * side / far, -160 * d[..., 2] / far, far


def job(arg):
    fwad, stem, num, t = arg
    flight, end = FLIGHTS[stem]
    parked = t >= end - 1 if stem == "SHIP" else t <= 1     # the engines are in the pad
    W = wad.Wad(fwad)
    P0, UV, M, mats = build()
    if parked:
        on = np.array([m[1] not in ("metal", "hot") for m in mats])[M]
        P0, UV, M = P0[on], UV[on], M[on]
    cam, angle, _, ship, yaw, pitch, roll = flight(t)
    R = spin(yaw, pitch, roll)
    P = P0 @ R.T + ship
    if parked:
        P[..., 2] = np.maximum(P[..., 2], PAD)
    N = np.cross(P0[:, 1] - P0[:, 0], P0[:, 2] - P0[:, 0])
    N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
    ax, ay, _ = see(ship, cam, angle)
    x, y, far = see(P, cam, angle)
    x, y = x - ax, y - ay
    x0, x1 = math.floor(x.min()) - 2, math.ceil(x.max()) + 2
    y0, y1 = math.floor(y.min()) - 2, math.ceil(y.max()) + 2
    w, h = x1 - x0, y1 - y0
    tri, _, wt = raster(np.stack([(x - x0) * SS, (y - y0) * SS, 1e6 / far], -1), w * SS, h * SS)
    on = tri >= 0
    k = tri[on]
    q = wt[on] / far[k]
    q /= q.sum(1, keepdims=True)
    p = np.einsum("ij,ijk->ik", q, P0[k])
    uv = np.einsum("ij,ijk->ik", q, UV[k])
    n = N[k].copy()
    eye = (cam - ship) @ R                          # as the ship sees it
    n[((eye - p) * n).sum(1) < 0] *= -1
    shade = Shade(P0 @ UP.T, res=220, n=48)
    s = SUN @ R
    pu, nu = p @ UP.T, n @ UP.T
    lit = shade.lit(shade.look(s @ UP.T, 900), pu, nu, 1.5)
    face = np.clip(n @ s, 0, 1)
    sun = np.clip(face * 2.4, 0, 1) * lit
    sky = np.clip(shade.sky(pu, nu), 0, 1.2)
    # As bright in the sun as the walls of the level, which have no shading at all.
    light = 0.33 + 0.17 * sky + 0.64 * sun
    col = np.zeros((len(k), 3))
    kind = np.array([m[1] for m in mats])[M[k]]
    for i, (pic, what) in enumerate(mats):
        here = M[k] == i
        img = lin(W.palette[W.picture(pic)] / 255.0)
        hh, ww = img.shape[:2]
        u, v = np.floor(uv[here]).astype(int).T
        col[here] = img[v % hh, u % ww]
    hot = kind == "hot"
    col[hot] = lin(np.array((255, 214, 150)) / 255)
    light[hot] = 1
    belly = kind == "belly"
    col[belly] *= 0.85
    glow = np.array([M_ == "AQLITE11" for M_, _ in mats])[M[k]] & (col[:, 0] > col[:, 2] * 4)
    light[glow] = np.maximum(light[glow], 0.8)
    # Old paint: soot from the engines, streaks, dust in the corners.
    worn = 1 - 0.28 * np.clip((fbm(p, 46) - 0.45) * 3, 0, 1) - 0.18 * np.clip((fbm(p * [1, 1, 0.12], 7, 2) - 0.55) * 4, 0, 1)
    soot = np.clip(1 - p[:, 2] / 26 + (fbm(p, 18) - 0.5) * 1.2, 0, 1) * 0.45
    worn[hot | glow] = 1
    soot[hot | glow] = 0
    rgb = col * (light * worn * (1 - soot))[:, None]
    img = np.zeros(on.shape + (4,))
    img[on, :3] = rgb
    img[on, 3] = 1
    img = img.reshape(h, SS, w, SS, 4).mean((1, 3))
    a = img[..., 3]
    rgb = np.clip(img[..., :3] / np.maximum(a, 1e-6)[..., None], 0, 1) ** (1 / 2.2)
    keep = a >= 0.45
    ys, xs = np.nonzero(keep)
    top, bot, left, right = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
    idx = W.nearest(rgb)
    idx[~keep] = 255
    return f"{stem}{num:02d}", idx[top:bot, left:right], int(-x0 - left), int(-y0 - top)


def choose(stem):
    """The tics that get a picture of their own: when it would look different by now."""
    flight, end = FLIGHTS[stem]
    picks, last = [], None
    for t in range(end + 1):
        cam, angle, _, ship, yaw, pitch, roll = flight(t)
        to = ship - cam
        far = np.linalg.norm(to)
        size = 420 * 160 / far
        now = (math.log(size), math.radians(yaw) - math.atan2(to[1], to[0]), math.asin(to[2] / far), math.radians(pitch), math.radians(roll))
        if last is None or t == end or abs(now[0] - last[0]) > 0.2 or \
                size * math.hypot(now[1] - last[1], 1.0 * (now[2] - last[2]), now[3] - last[3], now[4] - last[4]) > (7.0 if stem == "SHIP" else 9.0):
            if t == end and picks and end - picks[-1] < 2:
                picks.pop()
            picks.append(t)
            last = now
    return picks


def main():
    fwad = sys.argv[1]
    art = ROOT / "art" / "landing"
    art.mkdir(parents=True, exist_ok=True)
    pal = wad.Wad(fwad).palette.astype("u1").tobytes()
    for stem in sys.argv[2:] or FLIGHTS:
        fly(fwad, stem, art, pal)


def fly(fwad, stem, art, pal):
    flight, end = FLIGHTS[stem]
    picks = choose(stem)
    for old in art.glob(stem + "*.png"):
        old.unlink()
    with Pool() as pool:
        for name, idx, left, top in pool.imap(job, [(fwad, stem, n, t) for n, t in enumerate(picks)]):
            im = Image.fromarray(idx.astype("u1"), "P")
            im.putpalette(pal)
            im.save(art / f"{name}_{left}_{top}.png", optimize=True, transparency=255)
            print(f"{name} t={picks[int(name[4:])]} {idx.shape[1]}x{idx.shape[0]}", flush=True)
    with open(ROOT / "game" / ("gh_landing.def" if stem == "SHIP" else "gh_leaving.def"), "w") as f:
        f.write(f"// Made by tools/landing/landing.py; do not edit. One line for every tic of {'the landing' if stem == 'SHIP' else 'leaving'}.\n"
                "// Camera: x, y, height, angle, horizon. Ship: x, y, height, heading, picture. Angles: 65536 to a circle.\n"
                f"// Pictures drawn at tics {', '.join(map(str, picks))}.\n")
        for t in range(end + 1):
            cam, angle, rows, ship, yaw, _, _ = flight(t)
            pic = max(i for i, p in enumerate(picks) if p <= t)
            f.write("GH_FLY(" + ", ".join(str(int(round(v))) for v in (*cam, angle * 65536 / 360, rows, *ship, yaw * 65536 / 360)) + f", {pic})\n")
        f.write("\n#ifdef GH_PIC\n" + "".join(f"GH_PIC({p})\n" for p in picks) + "#endif\n")
    print(len(picks), "pictures", sum(p.stat().st_size for p in art.glob(stem + "*.png")), "bytes")


if __name__ == "__main__":
    main()
