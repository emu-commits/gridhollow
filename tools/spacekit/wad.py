# The little of Freedoom that render.py needs: its palette and some wall pictures.
# Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
import struct

import numpy as np


def lab(rgb):
    c = np.asarray(rgb, float)
    c = np.where(c > 0.04045, ((c + 0.055) / 1.055) ** 2.4, c / 12.92)
    xyz = c @ np.array([[0.4124, 0.2126, 0.0193], [0.3576, 0.7152, 0.1192], [0.1805, 0.0722, 0.9505]]) / [0.9505, 1, 1.089]
    f = np.where(xyz > 0.008856, np.cbrt(xyz), 7.787 * xyz + 16 / 116)
    return np.stack([116 * f[..., 1] - 16, 500 * (f[..., 0] - f[..., 1]), 200 * (f[..., 1] - f[..., 2])], -1)


class Wad:
    def __init__(self, path):
        d = open(path, "rb").read()
        n, at = struct.unpack("<ii", d[4:12])
        self.l = {}
        for i in range(n):
            o, s, nm = struct.unpack("<ii8s", d[at + 16 * i:at + 16 * i + 16])
            self.l.setdefault(nm.split(b"\0")[0].decode().upper(), d[o:o + s])
        self.palette = np.frombuffer(self.l["PLAYPAL"][:768], "u1").reshape(256, 3)
        self.lab = lab(self.palette / 255.0)

    def nearest(self, rgb):
        """Palette numbers. 255 is kept free: it marks the see-through dots."""
        q = lab(rgb)
        d = ((q[..., None, :] - self.lab[:255]) ** 2 * [1.0, 2.2, 1.8]).sum(-1)
        strong = np.hypot(self.lab[:255, 1], self.lab[:255, 2]) - np.hypot(q[..., 1], q[..., 2])[..., None]
        return (d + 4 * np.clip(strong, 0, None) ** 2).argmin(-1)       # rather too grey than too loud

    def picture(self, name):
        """A flat or a wall texture as palette numbers."""
        if name in self.l and len(self.l[name]) == 4096:
            return np.frombuffer(self.l[name], "u1").reshape(64, 64)
        pn = self.l["PNAMES"]
        names = [pn[4 + 8 * i:12 + 8 * i].split(b"\0")[0].decode().upper() for i in range(struct.unpack("<i", pn[:4])[0])]
        t = self.l["TEXTURE1"]
        for i in range(struct.unpack("<i", t[:4])[0]):
            o = struct.unpack("<i", t[4 + 4 * i:8 + 4 * i])[0]
            nm, _, w, h, _, np_ = struct.unpack("<8sihhih", t[o:o + 22])
            if nm.split(b"\0")[0].decode().upper() != name:
                continue
            out = np.zeros((h, w), int)
            for k in range(np_):
                x0, y0, p, _, _ = struct.unpack("<hhhhh", t[o + 22 + 10 * k:o + 32 + 10 * k])
                b = self.l[names[p]]
                pw, ph = struct.unpack("<hh", b[:4])
                for x in range(pw):
                    c = struct.unpack("<i", b[8 + 4 * x:12 + 4 * x])[0]
                    while b[c] != 255:
                        for r in range(b[c + 1]):
                            if 0 <= x0 + x < w and 0 <= y0 + b[c] + r < h:
                                out[y0 + b[c] + r, x0 + x] = b[c + 3 + r]
                        c += b[c + 1] + 4
            return out
        raise KeyError(name)

    def grain(self, name):
        """Light and dark of a picture, 1 = its average."""
        g = (self.palette[self.picture(name)] / 255.0) @ [0.3, 0.59, 0.11]
        g = g ** 1.6
        return np.clip(g / g.mean(), 0.1, 2.6)
