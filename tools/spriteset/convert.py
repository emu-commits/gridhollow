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
import wave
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
    """Picture offsets from the set's DeuTex build list, which may name another file first."""
    out = {}
    path = next(p for p in (src / "wadinfo.txt", src / "buildcfg.txt") if p.exists())
    for line in path.read_text(errors="replace").splitlines():
        m = re.match(r"([A-Z0-9]{6,8})(?:\s+([A-Z][A-Z0-9]*))?\s+(-?\d+)\s+(-?\d+)\b", re.split("[#;]", line)[0])
        # Another creature's file stands in there: the numbers are for that one, not for the
        # picture of this name. (The witch's body once lay 53 units up in the air for it.)
        # Weapons in the hand, whose numbers are negative, were placed to fit in spite of that.
        if m and not (m[2] and m[2][:4] != m[1][:4] and int(m[3]) > 0):
            out[m[1]] = (int(m[3]), int(m[4]))
    return out


OFFSETS = {**offsets(), **recipe.OFFSETS}
OTHER_SIDE = getattr(recipe, "OTHER_SIDE", ())


def feet_of(rgba):
    """The middle of what a creature stands on."""
    ys, xs = np.nonzero(rgba[..., 3] > 127)
    feet = xs[ys > ys.max() - (ys.max() - ys.min()) // 4]
    return int(feet.min() + feet.max() + 1) // 2


def picture(name):
    """(height, width, 4) and the offsets of one of the set's sprites."""
    path = next(p for p in (src / "sprites" / (name.lower() + e) for e in (".gif", ".png")) if p.exists())
    rgba = np.array(Image.open(path).convert("RGBA"))
    rgba[(rgba[..., :3] == (0, 255, 255)).all(-1)] = 0      # the other way they mark see-through
    data = path.read_bytes()
    at = data.find(b"grAb") if path.suffix == ".png" else -1
    h, w = rgba.shape[:2]
    if at > 0:
        off = struct.unpack(">ii", data[at + 4: at + 12])
    elif h > 40 and name not in OFFSETS:    # a creature with no place given stands over its feet
        off = (feet_of(rgba), int(np.nonzero(rgba[..., 3] > 127)[0].max()) - 2)
    else:
        off = (w // 2, h // 2)
    off = OFFSETS.get(name, off)
    if name[:4] in getattr(recipe, "FEET", ()):
        off = (feet_of(rgba), off[1])
    if name[:4] in getattr(recipe, "GROUND", ()) or name in getattr(recipe, "GROUND", ()):
        off = (off[0], int(np.nonzero(rgba[..., 3] > 127)[0].max()) - 2)
    if name in getattr(recipe, "RAGS", {}):
        # Dark cloth over bare skin inside a box counted from the picture's own top left.
        ys, xs = np.nonzero(rgba[..., 3] > 127)
        x0, y0, x1, y1 = recipe.RAGS[name]
        box = rgba[ys.min() + y0: ys.min() + y1, xs.min() + x0: xs.min() + x1]
        c = box[..., :3].astype(float)
        skin = c[..., 0] > c[..., 2] * 1.25
        yy, xx = np.indices(skin.shape)
        skin &= yy < y1 - y0 - (xx * 5 % 7) // 3                    # a torn hem
        dark = (c @ [0.30, 0.59, 0.11])[..., None] * (0.52, 0.30, 0.27) * (0.85 + 0.3 * ((xx + yy // 3) % 4 == 0))[..., None]
        box[..., :3] = np.where(skin[..., None], dark, c)
    if name in getattr(recipe, "SIZE", {}):     # small finds, drawn larger
        k = recipe.SIZE[name]
        rgba = np.array(Image.fromarray(rgba).resize((round(w * k), round(h * k)), Image.LANCZOS))
        off = (round(off[0] * k), round(off[1] * k))
    off = (off[0], off[1] + recipe.RAISE.get(name[:5], recipe.RAISE.get(name[:4], 0)))
    return rgba, off


def write(name, rgba, off, treat):
    bright, vivid, *cast = treat            # cast: a colour for the greys, as (red, green, blue) shares
    seen = rgba[..., 3] > 127
    ys, xs = np.nonzero(seen)
    y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
    rgba, seen = rgba[y0:y1, x0:x1], seen[y0:y1, x0:x1]
    c = rgba[..., :3].astype(float)
    grey = c @ [0.30, 0.59, 0.11]
    c = grey[..., None] * (cast[0] if cast else (1, 1, 1)) + (c - grey[..., None]) * vivid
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
            if theirs in OTHER_SIDE and r in "234":
                rgba, off = picture(f"{theirs}{f}{10 - int(r)}")
                write(ours + to + r, rgba[:, ::-1], (rgba.shape[1] - off[0], off[1]), treat)
            else:
                write(ours + to + r, *picture(name), treat)
for ours, theirs, frames, rows, treat in getattr(recipe, "TOPS", []):
    # Only the upper rows of a picture, set down on the ground: the fire without its bowl.
    for i, f in enumerate(frames):
        rgba, off = picture(theirs + f + "0")
        write(ours + "ABCDEFGH"[i] + "0", rgba[:rows], (off[0], rows + 1), treat)
for ours, theirs, rows, treat in getattr(recipe, "SUNK", []):
    # The upper rows of one picture, at the ground: something half under it. Frame and view are in `ours`.
    rgba, off = picture(theirs)
    ys = np.nonzero(rgba[..., 3] > 127)[0]
    write(ours, rgba[: ys.min() + rows], (off[0], ys.min() + rows), treat)
for ours, theirs, skip, treat in getattr(recipe, "FOOT", []):
    # And only the lower rows, where it stood: a bowl without its fire.
    rgba, off = picture(theirs)
    write(ours, rgba[skip:], (off[0], off[1] - skip), treat)
for ours, theirs, turn, wide in recipe.LYING:
    rgba, _ = picture(theirs)
    im = Image.fromarray(rgba).rotate(turn, Image.BICUBIC, expand=True)
    im = im.crop(im.getbbox())
    im = im.resize((wide, max(1, round(im.height * wide / im.width))), Image.LANCZOS)
    write(ours + "A0", np.array(im), (im.width // 2, im.height + 1), (1.0, 0.55))
for ours, theirs, glow, treat in getattr(recipe, "GLOWING", []):
    # A picture with a ragged glow round it, for a weapon whose fire was only drawn in the hand.
    rgba, off = picture(theirs)
    rgba = np.pad(rgba, ((6, 2), (3, 3), (0, 0)))
    solid = rgba[..., 3] > 127
    for y, x in zip(*np.nonzero(~solid)):
        near = solid[y: y + 6, max(0, x - 2): x + 3]        # flames lick upwards
        reach = 1 + (x * 7 + y // 3 * 5) % 5
        if near[:reach].any() and y < rgba.shape[0] * 0.68:
            rgba[y, x] = (*glow[0 if near[:2].any() else 1], 255)
    write(ours + "A0", rgba, (off[0] + 3, off[1] + 6), treat)


RATE = 8000              # small, and these are thuds and growls


def sound(ours, theirs, secs, loud):
    """One of the set's sounds at the game's 8000 Hz, cut to length with a short fade."""
    with wave.open(str(src / "sounds" / (theirs.lower() + ".wav"))) as w:
        assert (w.getnchannels(), w.getsampwidth()) == (1, 1), theirs
        rate, pcm = w.getframerate(), np.frombuffer(w.readframes(w.getnframes()), np.uint8).astype(float) - 128
    if rate != RATE:                   # average first, so nothing high folds back as a whistle
        n = max(1, round(rate / RATE))
        pcm = np.convolve(pcm, np.ones(n) / n, "same")
        pcm = np.interp(np.arange(0, len(pcm), rate / RATE), np.arange(len(pcm)), pcm)
    if len(pcm) > secs * RATE:
        pcm = pcm[:int(secs * RATE)] * np.minimum(1, np.arange(int(secs * RATE))[::-1] / 1200)
    with wave.open(str(dst / "sounds" / (ours + ".wav")), "wb") as w:
        w.setnchannels(1), w.setsampwidth(1), w.setframerate(RATE)
        w.writeframes(np.clip(np.round(pcm * loud) + 128, 0, 255).astype(np.uint8).tobytes())


for s in recipe.SOUNDS:
    if isinstance(s, tuple):
        sound(*s)
    else:
        (dst / "sounds" / (s + ".wav")).write_bytes((src / "sounds" / (s.lower() + ".wav")).read_bytes())
print(sum(1 for _ in dst.glob("*.png")), "pictures,", len(recipe.SOUNDS), "sounds")
