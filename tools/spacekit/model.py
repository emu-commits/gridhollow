# Read a plain (uncompressed) .glb, pose it, and rasterise it with numpy.
# Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
import io
import json
import struct

import numpy as np
from PIL import Image

TYPES = {5120: "i1", 5121: "u1", 5122: "<i2", 5123: "<u2", 5125: "<u4", 5126: "<f4"}
SIZES = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def quat(q):
    x, y, z, w = q / np.linalg.norm(q)
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


class Model:
    def __init__(self, path):
        b = open(path, "rb").read()
        n = struct.unpack("<I", b[12:16])[0]
        self.j = json.loads(b[20:20 + n])
        self.bin = b[28 + n:]
        self.names = {nd.get("name"): i for i, nd in enumerate(self.j["nodes"])}
        self.clips = {a.get("name", str(i)): a for i, a in enumerate(self.j.get("animations", []))}

    def acc(self, i):
        a = self.j["accessors"][i]
        dt, nc = np.dtype(TYPES[a["componentType"]]), SIZES[a["type"]]
        if "bufferView" not in a:
            return np.zeros((a["count"], nc), "f4")
        v = self.j["bufferViews"][a["bufferView"]]
        o = v.get("byteOffset", 0) + a.get("byteOffset", 0)
        stride = v.get("byteStride", 0) or dt.itemsize * nc
        raw = np.frombuffer(self.bin, "u1", stride * (a["count"] - 1) + dt.itemsize * nc, o)
        idx = np.arange(a["count"])[:, None] * stride + np.arange(dt.itemsize * nc)[None]
        out = raw[idx].copy().view(dt).reshape(a["count"], nc)
        if a.get("normalized"):
            out = out.astype("f4") / np.iinfo(dt).max
        return out

    def pose(self, clip=None, t=0.0):
        """World matrix of every node, at a time in a clip."""
        trs = []
        for nd in self.j["nodes"]:
            trs.append([np.array(nd.get("translation", [0, 0, 0]), float), np.array(nd.get("rotation", [0, 0, 0, 1]), float),
                        np.array(nd.get("scale", [1, 1, 1]), float), nd.get("matrix")])
        if clip:
            a = self.clips[clip]
            for ch in a["channels"]:
                s = a["samplers"][ch["sampler"]]
                times, vals = self.acc(s["input"])[:, 0], self.acc(s["output"]).astype(float)
                if s.get("interpolation") == "CUBICSPLINE":
                    vals = vals[1::3]
                k = int(np.clip(np.searchsorted(times, t) - 1, 0, max(0, len(times) - 2)))
                k2 = min(k + 1, len(times) - 1)
                f = 0 if k2 == k else np.clip((t - times[k]) / (times[k2] - times[k]), 0, 1)
                p, q = vals[k], vals[k2]
                slot = {"translation": 0, "rotation": 1, "scale": 2}.get(ch["target"]["path"])
                if slot is None:
                    continue
                if slot == 1 and np.dot(p, q) < 0:
                    q = -q
                trs[ch["target"]["node"]][slot] = p * (1 - f) + q * f
        world = [None] * len(trs)

        def walk(i, parent):
            tr, ro, sc, mat = trs[i]
            if mat is not None:
                m = np.array(mat, float).reshape(4, 4).T
            else:
                m = np.eye(4)
                m[:3, :3] = quat(ro) * sc
                m[:3, 3] = tr
            world[i] = parent @ m
            for c in self.j["nodes"][i].get("children", []):
                walk(c, world[i])
        for r in self.j["scenes"][self.j.get("scene", 0)]["nodes"]:
            walk(r, np.eye(4))
        return world

    def image(self, mat):
        t = mat.get("pbrMetallicRoughness", {}).get("baseColorTexture")
        if not t:
            return None
        im = self.j["images"][self.j["textures"][t["index"]]["source"]]
        v = self.j["bufferViews"][im["bufferView"]]
        o = v.get("byteOffset", 0)
        return np.asarray(Image.open(io.BytesIO(self.bin[o:o + v["byteLength"]])).convert("RGB"), float) / 255

    def mesh(self, clip=None, t=0.0, skip=()):
        """Triangles in world space: corners (n,3,3), corner normals, the colour of
        each, and the bone that moves it most."""
        world = self.pose(clip, t)
        P, N, C, B = [], [], [], []
        for i, nd in enumerate(self.j["nodes"]):
            if "mesh" not in nd or world[i] is None or nd.get("name") in skip:
                continue
            skin = self.j["skins"][nd["skin"]] if "skin" in nd else None
            if skin:
                inv = self.acc(skin["inverseBindMatrices"]).astype(float).reshape(-1, 4, 4).transpose(0, 2, 1)
                bones = np.array([world[jn] @ inv[k] for k, jn in enumerate(skin["joints"])])
            for pr in self.j["meshes"][nd["mesh"]]["primitives"]:
                at = pr["attributes"]
                v = self.acc(at["POSITION"]).astype(float)
                nm = self.acc(at["NORMAL"]).astype(float)
                if skin:
                    w = self.acc(at["WEIGHTS_0"]).astype(float)
                    w /= np.maximum(w.sum(1, keepdims=True), 1e-9)
                    jn = self.acc(at["JOINTS_0"]).astype(int)
                    m = np.einsum("vk,vkab->vab", w, bones[jn])
                    own = np.array([self.j["nodes"][k]["name"] for k in skin["joints"]])[jn[np.arange(len(w)), w.argmax(1)]]
                else:
                    m = np.broadcast_to(world[i], (len(v), 4, 4))
                    own = np.full(len(v), nd.get("name", ""))
                v = np.einsum("vab,vb->va", m[:, :3, :3], v) + m[:, :3, 3]
                nm = np.einsum("vab,vb->va", m[:, :3, :3], nm)
                nm /= np.maximum(np.linalg.norm(nm, axis=1, keepdims=True), 1e-9)
                f = self.acc(pr["indices"]).astype(int).reshape(-1, 3)
                mat = self.j["materials"][pr["material"]] if "material" in pr else {}
                base = np.array(mat.get("pbrMetallicRoughness", {}).get("baseColorFactor", [1, 1, 1, 1])[:3], float)
                img = self.image(mat)
                col = np.broadcast_to(base ** (1 / 2.2), (len(f), 3)).copy()
                if img is not None and "TEXCOORD_0" in at:
                    uv = self.acc(at["TEXCOORD_0"])[f].mean(1) % 1
                    h, wd = img.shape[:2]
                    col *= img[np.minimum((uv[:, 1] * h).astype(int), h - 1), np.minimum((uv[:, 0] * wd).astype(int), wd - 1)]
                P.append(v[f])
                N.append(nm[f])
                C.append(col)
                B.append(own[f[:, 0]].astype(object))
        return np.concatenate(P), np.concatenate(N), np.concatenate(C), np.concatenate(B)


def raster(xyz, w, h, want=True):
    """xyz: (n,3,3) corners in pixels, z towards the viewer. Returns the triangle
    number per pixel (-1 = none), its depth, and the weights of its corners."""
    tri = np.full((h, w), -1, int)
    depth = np.full((h, w), -1e30)
    wts = np.zeros((h, w, 3)) if want else None
    lo = np.floor(xyz[:, :, :2].min(1)).astype(int)
    hi = np.ceil(xyz[:, :, :2].max(1)).astype(int)
    a, b, c = xyz[:, 0], xyz[:, 1], xyz[:, 2]
    area = (b[:, 0] - a[:, 0]) * (c[:, 1] - a[:, 1]) - (b[:, 1] - a[:, 1]) * (c[:, 0] - a[:, 0])
    for i in np.nonzero(np.abs(area) > 1e-9)[0]:
        x0, y0 = max(lo[i, 0], 0), max(lo[i, 1], 0)
        x1, y1 = min(hi[i, 0] + 1, w), min(hi[i, 1] + 1, h)
        if x0 >= x1 or y0 >= y1:
            continue
        X = np.arange(x0, x1) + 0.5
        Y = (np.arange(y0, y1) + 0.5)[:, None]
        k = 1 / area[i]
        w1 = ((X - a[i, 0]) * (c[i, 1] - a[i, 1]) - (Y - a[i, 1]) * (c[i, 0] - a[i, 0])) * k
        w2 = ((b[i, 0] - a[i, 0]) * (Y - a[i, 1]) - (b[i, 1] - a[i, 1]) * (X - a[i, 0])) * k
        w0 = 1 - w1 - w2
        z = w0 * a[i, 2] + w1 * b[i, 2] + w2 * c[i, 2]
        d = depth[y0:y1, x0:x1]
        m = (w0 >= -1e-6) & (w1 >= -1e-6) & (w2 >= -1e-6) & (z > d)
        if m.any():
            d[m] = z[m]
            tri[y0:y1, x0:x1][m] = i
            if want:
                wts[y0:y1, x0:x1][m] = np.stack([w0[m], w1[m], w2[m]], -1)
    return tri, depth, wts
