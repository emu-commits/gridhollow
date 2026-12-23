#!/usr/bin/env python3
# Turn models of Quaternius's Ultimate Space Kit into Doom-style sprites.
# Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
#
# Usage: render.py KITDIR freedoom1.wad OUTDIR [piece ...]
#
# Not part of the build: it needs numpy, Pillow and the kit, and its results are
# kept in art/spacekit/. README.md beside this file says how to run it.
#
# The kit is clean, flat-coloured and toy-like. What takes that away:
# - every colour is swapped for a muted one (see pieces.py),
# - Freedoom's own rock and metal pictures are wrapped round the shapes, so they
#   share the grain of the walls and ground they stand among,
# - dirt, scratches, chipped edges, rain streaks, and dust that climbs from the ground,
# - one hard light from the upper left with cast shadows, and dark in every crease,
# - the game's palette, at one dot per unit like all its art.
import sys
from multiprocessing import Pool
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
from model import Model, raster
import pieces
import wad

SS = 4              # dots drawn for each one kept, each way
KEY = np.array([-0.62, 0.66, 0.42])     # towards the light, as the camera sees it
KEY /= np.linalg.norm(KEY)


def lin(c):
    return np.asarray(c, float) ** 2.2


def hash3(ix, iy, iz):
    h = (ix * 374761393 + iy * 668265263 + iz * 2147483647) & 0xffffffff
    h = ((h ^ (h >> 13)) * 1274126177) & 0xffffffff
    return ((h ^ (h >> 16)) & 0xffff) / 65535.0


def noise(p, size):
    q = p / size + 1000
    i = np.floor(q).astype(np.int64)
    f = q - i
    f = f * f * (3 - 2 * f)
    out = 0
    for k in range(8):
        d = np.array([k & 1, k >> 1 & 1, k >> 2])
        w = np.prod(np.where(d, f, 1 - f), -1)
        j = i + d
        out = out + w * hash3(j[..., 0], j[..., 1], j[..., 2])
    return out


def fbm(p, size, n=4):
    out, amp, tot = 0, 1.0, 0
    for k in range(n):
        out = out + amp * noise(p + 31.7 * k, size / 2 ** k)
        tot += amp
        amp *= 0.55
    return out / tot


def around(p, n, img, scale):
    """Wrap a picture round a shape: seen from the side it faces most."""
    h, w = img.shape[:2]
    a = np.abs(n) ** 4
    a = a / np.maximum(a.sum(-1, keepdims=True), 1e-9)
    out = 0
    for k, (u, v) in enumerate(((2, 1), (0, 2), (0, 1))):
        x = np.floor(p[..., u] * scale).astype(int) % w
        y = np.floor(-p[..., v] * scale).astype(int) % h
        out = out + a[..., k:k + 1] * img[y, x]
    return out


def frame(d):
    """A camera looking along -d: rows are its right, up and towards axes."""
    d = d / np.linalg.norm(d)
    r = np.cross([0, 1, 0] if abs(d[1]) < 0.95 else [1, 0, 0], d)
    r /= np.linalg.norm(r)
    return np.stack([r, np.cross(d, r), d])


class Shade:
    """What light reaches a point: depth pictures of the model from many sides."""

    def __init__(self, P, res=170, n=40):
        self.P, self.res = P, res
        r = np.abs(P.reshape(-1, 3)).max() * 1.75
        self.s = res / 2 / r
        i = np.arange(n) + 0.5
        y = 1 - 1.15 * i / n                # the sky, and a little light off the ground
        a = i * 2.399963
        rad = np.sqrt(np.maximum(0, 1 - y * y))
        self.dirs = np.stack([rad * np.cos(a), y, rad * np.sin(a)], -1)
        self.maps = [self.look(d, res) for d in self.dirs]

    def look(self, d, res):
        F = frame(d)
        s = self.s * res / self.res
        q = self.P @ F.T * s
        return F, s, raster(np.concatenate([q[..., :2] + res / 2, q[..., 2:]], -1), res, res, False)[1]

    @staticmethod
    def lit(m, p, n, off):
        F, s, depth = m
        q = (p + n * off) @ F.T * s
        r = depth.shape[0]
        x = np.clip((q[..., 0] + r / 2).astype(int), 0, r - 1)
        y = np.clip((q[..., 1] + r / 2).astype(int), 0, r - 1)
        return q[..., 2] > depth[y, x] - 1.2

    def sky(self, p, n):
        got, full = 0, 0
        for d, m in zip(self.dirs, self.maps):
            c = np.clip(n @ d, 0, None)
            got = got + c * self.lit(m, p, n, 1.3)
            full += max(0, d[1])
        return got / full


def grade(col, cfg):
    """Swap the kit's colours for the piece's own: nearest listed colour wins."""
    src = np.array([k for k, _ in cfg["paint"]], float) / 255
    dst = np.array([v for _, v in cfg["paint"]], float) / 255
    d = ((col[:, None] - src[None]) ** 2).sum(-1)
    return dst[d.argmin(1)], d.argmin(1)


def stand(m, cfg, pose):
    """The piece's triangles in game units, standing on the ground at 0."""
    P, N, C, B = m.mesh(*(pose or (None, 0)))
    if "cut" in cfg:                    # parts left out, by the bone they hang on
        keep = ~np.isin(B, cfg["cut"])
        P, N, C, B = P[keep], N[keep], C[keep], B[keep]
    for fix in cfg.get("fix", ()):      # shapes added, see pieces.py
        P, N, C, B = fix(m, pose, P, N, C, B)
    lo, hi = P.reshape(-1, 3).min(0), P.reshape(-1, 3).max(0)
    if "scale" in cfg:                  # creatures: the same size and spot in every pose
        P = P * cfg["scale"] - [0, lo[1] * cfg["scale"], 0]
    else:
        P = (P - [(lo[0] + hi[0]) / 2, lo[1], (lo[2] + hi[2]) / 2]) * cfg["high"] / (hi[1] - lo[1])
    if cfg.get("turn"):
        a = np.radians(cfg["turn"])
        T = np.array([[np.cos(a), 0, np.sin(a)], [0, 1, 0], [-np.sin(a), 0, np.cos(a)]])
        P, N = P @ T.T, N @ T.T
    return P, N, C


def draw(kit, texs, name, cfg, pose=None):
    """All pictures of one piece in one pose: a list of (rotation, rgba, left, top)."""
    m = Model(Path(kit) / (cfg["file"] + ".glb"))
    P, N, C = stand(m, cfg, pose)
    # Dirt and grain belong to the metal: they are laid on in the first pose and
    # move with it, or they would crawl over a walking machine.
    P0, N0 = stand(m, cfg, cfg["poses"][0])[:2] if pose else (P, N)
    face = np.cross(P[:, 1] - P[:, 0], P[:, 2] - P[:, 0])
    size = np.linalg.norm(face, axis=1, keepdims=True)
    face = face / np.maximum(size, 1e-12)
    flip = (face * N.mean(1)).sum(1) < 0
    face[flip] *= -1
    paint, which = grade(C, cfg)
    shade = Shade(P)
    skins = [(texs[t], k, w) for t, k, w in cfg["skin"]]
    out = []
    for rot in cfg.get("rots", (0,)):
        # Rotation 1 faces the viewer; 2 is seen from 45 degrees round to its left.
        a = np.radians(45 * (rot - 1)) if rot else np.radians(cfg.get("yaw", 0))
        tip = np.radians(cfg.get("tip", 6))
        view = np.array([np.sin(a) * np.cos(tip), np.sin(tip), np.cos(a) * np.cos(tip)])
        F = frame(view)
        q = P @ F.T
        x0, x1 = np.floor(q[..., 0].min()) - 2, np.ceil(q[..., 0].max()) + 2
        y0, y1 = np.floor(q[..., 1].min()) - 2, np.ceil(q[..., 1].max()) + 2
        w, h = int(x1 - x0), int(y1 - y0)
        scr = np.stack([(q[..., 0] - x0) * SS, (y1 - q[..., 1]) * SS, q[..., 2] * SS], -1)
        tri, depth, wt = raster(scr, w * SS, h * SS)
        on = tri >= 0
        t = tri[on]
        wts = wt[on]
        at = np.einsum("ij,ijk->ik", wts, P[t])
        p = np.einsum("ij,ijk->ik", wts, P0[t])
        n0 = np.einsum("ij,ijk->ik", wts, N0[t])
        n = np.einsum("ij,ijk->ik", wts, N[t])
        soft = cfg.get("soft", 0.6)
        n = n * soft + face[t] * (1 - soft)
        n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
        col = lin(paint[t])
        clean = np.isin(which[t], cfg.get("clean", ()))        # glass: no dirt, a dull shine

        # Grain: a Freedoom picture's light and dark.
        for img, k, amount in skins:
            g = around(p, n0, img[..., None], k)[:, 0]
            col = col * (1 + amount * (g - 1))[:, None]
        rough = cfg.get("rough", 0.0)
        if rough:
            e = 1.0
            sz = cfg.get("lump", 9)
            base = fbm(p, sz)
            g = np.stack([fbm(p + np.eye(3)[k] * e, sz) - base for k in range(3)], -1)
            n = n - rough * sz * (g - (g * n).sum(1, keepdims=True) * n)
            n /= np.linalg.norm(n, axis=1, keepdims=True)

        # Wear. Edges: where the shape in this picture turns away sharply.
        def across(a, fill=0.0):
            full = np.full(on.shape + a.shape[1:], fill)
            full[on] = a
            return full
        fn = across(n)
        dz = np.where(on, depth, np.nan) / SS
        crease = np.zeros(on.shape)
        for sh in ((0, SS // 2), (SS // 2, 0)):
            A, B = np.roll(fn, sh, (0, 1)), np.roll(fn, (-sh[0], -sh[1]), (0, 1))
            dA, dB = np.roll(dz, sh, (0, 1)), np.roll(dz, (-sh[0], -sh[1]), (0, 1))
            bend = np.nan_to_num(2 * dz - dA - dB)      # above 0: sticks out
            turn = 1 - np.clip((A * B).sum(-1), -1, 1)
            crease += np.where(on, np.clip(turn, 0, 1) * np.clip(bend * 1.5, -1, 1), 0)
        crease = np.clip(crease[on], -1, 1)
        spots = fbm(p, 7, 3)
        wear = cfg.get("wear", 0.5)
        edge = np.clip(crease, 0, 1) * (spots > 0.42) * wear
        col = col * (1 - edge[:, None]) + lin(np.array(cfg.get("bare", (150, 140, 125))) / 255.0) * edge[:, None]
        col = col * (1 - 0.6 * np.clip(-crease, 0, 1) * min(1, wear * 1.6))[:, None]
        dirt = cfg.get("dirt", 0.5)
        blot = np.clip((fbm(p, 26) - 0.42) * 3.2, 0, 1)
        run = noise(p * [1, 0.09, 1] + 77, 2.6) * noise(p + 9, 30)
        side = 1 - np.abs(n0[:, 1])
        col = col * (1 - dirt * 0.55 * blot - dirt * 0.8 * side * np.clip(run * 2.6 - 0.75, 0, 1))[:, None]
        if cfg.get("rust"):
            r = np.clip((fbm(p + 200, 17) - 0.56) * 7, 0, 1) * cfg["rust"]
            col = col * (1 - r[:, None]) + lin(np.array((104, 58, 30)) / 255.0) * (0.55 + 0.9 * spots[:, None]) * r[:, None]
        tall = P0[..., 1].max()
        reach = cfg.get("dust", 0.25) * tall
        settle = np.clip(1 - p[:, 1] / max(reach, 1) + (fbm(p, 12) - 0.5) * 1.3, 0, 1) * 0.8
        settle = np.maximum(settle, np.clip(n0[:, 1] - 0.45, 0, 1) * 1.1 * np.clip(fbm(p, 15) * 2 - 0.45, 0, 1) * cfg.get("top", 0.7))
        ground = lin(np.array(cfg.get("ground", (128, 103, 74))) / 255.0) * (0.7 + 0.6 * noise(p, 1.3))[:, None]
        settle[clean] *= 0.35
        col[clean] = lin(paint[t])[clean] * (0.75 + 0.5 * noise(p[clean] * [1, 0.4, 1], 9))[:, None]
        col = col * (1 - settle[:, None]) + ground * settle[:, None]

        # Light.
        key = KEY @ F
        km = shade.look(key, 800)
        sun = np.clip(n @ key, 0, 1) * shade.lit(km, at, n, 1.0)
        sky = shade.sky(at, n) ** cfg.get("crush", 1.35)
        rim = np.clip(n @ (np.array([0.9, 0.25, -0.1]) @ F), 0, 1) ** 2 * sky
        light = (1.95 * sun[:, None] * np.array([1.08, 1.0, 0.88]) + 0.40 * sky[:, None] * np.array([0.92, 0.97, 1.1])
                 + 0.22 * rim[:, None] * np.array([1.0, 0.85, 0.7]))
        if cfg.get("gloss"):
            half = KEY + [0, 0, 1]
            half = half / np.linalg.norm(half) @ F
            hot = np.clip(n @ half, 0, 1) ** 28 * (sun > 0) * cfg["gloss"]
            light = light + hot[:, None] * 1.2
        rgb = col * light * cfg.get("gain", 1.0)
        rgb = rgb / (1 + np.maximum(0, rgb.max(-1, keepdims=True) - 0.35) * 0.9)     # no burnt-out lights
        for k in cfg.get("glow", {}):
            hit = which[t] == k
            rgb[hit] = lin(np.array(cfg["glow"][k]) / 255.0)
        # Averages of what is there; a dot counts if at least half of it is covered.
        img = np.zeros(on.shape + (4,))
        img[on, :3] = rgb
        img[on, 3] = 1
        img = img.reshape(h, SS, w, SS, 4).mean((1, 3))
        a = img[..., 3]
        rgb = img[..., :3] / np.maximum(a, 1e-6)[..., None]
        rgb = np.clip(rgb, 0, 1) ** (1 / 2.2)
        keep = a >= cfg.get("cover", 0.45)
        # A touch sharper, as drawn dots are.
        blur = np.zeros_like(rgb)
        n9 = np.zeros(a.shape)
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                k = np.roll(keep, (dy, dx), (0, 1))
                blur += np.roll(rgb, (dy, dx), (0, 1)) * k[..., None]
                n9 += k
        blur /= np.maximum(n9, 1)[..., None]
        rgb = np.clip(rgb + cfg.get("crisp", 0.55) * (rgb - blur), 0, 1)
        ys, xs = np.nonzero(keep)
        top, bot, left, right = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
        out.append((rot, rgb[top:bot, left:right], keep[top:bot, left:right], int(-x0 - left), int(round(y1 - top)) + cfg.get("sink", 0)))
    return out


def job(a):
    kit, fwad, name, pose_no = a
    w = wad.Wad(fwad)
    cfg = pieces.PIECES[name]
    texs = {t: w.grain(t) for t, _, _ in cfg["skin"]}
    poses = cfg.get("poses")
    if pose_no in cfg.get("flat", ()):      # falling: one view for every side
        cfg = {k: v for k, v in cfg.items() if k != "rots"} | {"yaw": 30}
    got = draw(kit, texs, name, cfg, poses[pose_no] if poses else None)
    files = []
    for rot, rgb, keep, left, top in got:
        idx = w.nearest(rgb)
        idx[~keep] = 255
        files.append((name + "ABCDEFGHIJKLMNOPQRSTUVWXYZ"[pose_no] + str(rot), idx, left, top))
    return files


def main():
    kit, fwad, out = sys.argv[1:4]
    want = sys.argv[4:] or list(pieces.PIECES)
    jobs = [(kit, fwad, n, k) for n in want for k in range(len(pieces.PIECES[n].get("poses", [0])))]
    pal = wad.Wad(fwad).palette
    Path(out).mkdir(parents=True, exist_ok=True)
    with Pool() as pool:
        for files in pool.imap(job, jobs):
            for name, idx, left, top in files:
                im = Image.fromarray(idx.astype("u1"), "P")
                im.putpalette(pal.astype("u1").tobytes())
                # The offsets a Doom picture carries go in the file's name.
                for old in Path(out).glob(name + "_*.png"):
                    old.unlink()
                im.save(Path(out) / f"{name}_{left}_{top}.png", optimize=True, transparency=255)
            print(" ".join(f"{n}:{i.shape[1]}x{i.shape[0]}" for n, i, _, _ in files), flush=True)


if __name__ == "__main__":
    main()
