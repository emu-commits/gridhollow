#!/usr/bin/env python3
# Turn weapons, creatures and shots from a free set in Doom's own format into
# Gridhollow's sprites: the game's own colours, offsets in the file names. What to
# take from a set, and how to treat it, is in a recipe beside this file. The game's
# build never runs this; see README.md here.
# Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
#
# Usage: convert.py RECIPE CHECKOUT build/freedoom1.wad
#   convert.py blasphemer ../blasphemer build/freedoom1.wad      -> art/blasphemer/
import importlib
import re
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

recipe = importlib.import_module(sys.argv[1])
src, wad = Path(sys.argv[2]), Path(sys.argv[3])
dst = Path(__file__).resolve().parent.parent.parent / "art" / sys.argv[1]


def game_palette():
    d = wad.read_bytes()
    n, at = struct.unpack("<ii", d[4:12])
    for i in range(n):
        off, size, name = struct.unpack("<ii8s", d[at + 16 * i: at + 16 * i + 16])
        if name.rstrip(b"\0") == b"PLAYPAL":
            return np.frombuffer(d[off: off + 768], np.uint8).reshape(256, 3)
    sys.exit("no palette in " + str(wad))


def lab(rgb):
    """OKLab: distances in it are close to what the eye sees."""
    c = np.asarray(rgb, float) / 255
    c = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
    m = c @ np.array([[0.4122, 0.2119, 0.0883], [0.5363, 0.6807, 0.2817], [0.0514, 0.1074, 0.6300]])
    return np.cbrt(m) @ np.array([[0.2105, 1.9780, 0.0259], [0.7936, -2.4286, 0.7828], [-0.0041, 0.4506, -0.8087]])


PAL = game_palette()
PALLAB = lab(PAL)
PALLAB[255] = 99                        # 255 means see-through in our files


def offsets():
    """Picture offsets from the set's DeuTex build list."""
    out = {}
    for line in (src / "wadinfo.txt").read_text(errors="replace").splitlines():
        m = re.match(r"([A-Z0-9]{6,8})\s+(-?\d+)\s+(-?\d+)\b", line.split("#")[0])
        if m:
            out[m[1]] = (int(m[2]), int(m[3]))
    return out


OFFSETS = {**offsets(), **recipe.OFFSETS}


def picture(name):
    """(height, width, 4) and the offsets of one of the set's sprites."""
    path = next(p for p in (src / "sprites" / (name.lower() + e) for e in (".gif", ".png")) if p.exists())
    rgba = np.array(Image.open(path).convert("RGBA"))
    rgba[(rgba[..., :3] == (0, 255, 255)).all(-1)] = 0      # the other way they mark see-through
    data = path.read_bytes()
    at = data.find(b"grAb") if path.suffix == ".png" else -1
    h, w = rgba.shape[:2]
    off = struct.unpack(">ii", data[at + 4: at + 12]) if at > 0 else (w // 2, h // 2)
    off = OFFSETS.get(name, off)
    off = (off[0], off[1] + recipe.RAISE.get(name[:5], recipe.RAISE.get(name[:4], 0)))
    return rgba, off


def write(name, rgba, off, treat):
    bright, vivid = treat
    seen = rgba[..., 3] > 127
    ys, xs = np.nonzero(seen)
    y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
    rgba, seen = rgba[y0:y1, x0:x1], seen[y0:y1, x0:x1]
    c = rgba[..., :3].astype(float)
    grey = c @ [0.30, 0.59, 0.11]
    c = grey[..., None] + (c - grey[..., None]) * vivid
    c = 255 * (np.clip(c, 0, 255) / 255) ** (1 / bright)    # lifts the middle, keeps black and white
    l = lab(c.reshape(-1, 3))
    near = ((l[:, None] - PALLAB[None]) ** 2 * (1, 1.6, 1.6)).sum(-1).argmin(1)
    idx = np.where(seen, near.reshape(seen.shape), 255).astype(np.uint8)
    im = Image.fromarray(idx)
    im.putpalette(PAL.reshape(-1).tolist())
    im.save(dst / f"{name}_{off[0] - x0}_{off[1] - y0}.png", optimize=True, bits=8)


files = {p.stem.upper() for p in (src / "sprites").iterdir()}
dst.mkdir(parents=True, exist_ok=True)
(dst / "sounds").mkdir(exist_ok=True)
for old in dst.glob("*.png"):
    old.unlink()
for ours, theirs, frames, treat in recipe.TAKE:
    for i, f in enumerate(frames):
        to = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"[i]
        if theirs + f + "0" in files:
            views = [("0", theirs + f + "0")]
        else:                           # views 1 to 5; the engine mirrors the rest
            views = [(str(r), next(n for n in files if n.startswith(f"{theirs}{f}{r}"))) for r in range(1, 6)]
        for r, name in views:
            write(ours + to + r, *picture(name), treat)
for ours, theirs, turn, wide in recipe.LYING:
    rgba, _ = picture(theirs)
    im = Image.fromarray(rgba).rotate(turn, Image.BICUBIC, expand=True)
    im = im.crop(im.getbbox())
    im = im.resize((wide, max(1, round(im.height * wide / im.width))), Image.LANCZOS)
    write(ours + "A0", np.array(im), (im.width // 2, im.height + 1), (1.0, 0.55))
for s in recipe.SOUNDS:
    (dst / "sounds" / (s + ".wav")).write_bytes((src / "sounds" / (s.lower() + ".wav")).read_bytes())
print(sum(1 for _ in dst.glob("*.png")), "pictures,", len(recipe.SOUNDS), "sounds")
