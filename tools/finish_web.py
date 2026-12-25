#!/usr/bin/env python3
# Last step of the web build: the game's name, the icons, and the service worker
# with the list and hash of the files it keeps. Copyright (C) 2026 Gridhollow contributors.
# GPL-2.0-or-later, see LICENSE.   Usage: finish_web.py dist
import hashlib
import re
import struct
import sys
import zlib
from pathlib import Path

out = Path(sys.argv[1])
web = Path(__file__).resolve().parent.parent / "web"

name = re.search(r'#define GH_NAME "([A-Za-z ]+)"', (web.parent / "game" / "gh_name.h").read_text()).group(1)
page = out / "index.html"
page.write_text(page.read_text().replace("@NAME@", name))


def chunks(data):
    at = 8
    while at < len(data):
        n, kind = struct.unpack(">I4s", data[at: at + 8])
        yield kind, data[at + 8: at + 8 + n]
        at += n + 12


def pixels(path):
    """Rows of RGB bytes from web/icon.png (tools/title/title.py draws it)."""
    parts = list(chunks(path.read_bytes()))
    w, h, bits, colour = struct.unpack(">IIBB", parts[0][1][:10])
    assert (bits, colour) == (8, 2), f"{path}: not an 8-bit RGB PNG"
    raw = zlib.decompress(b"".join(d for k, d in parts if k == b"IDAT"))
    rows, up, n = [], bytes(w * 3), w * 3
    for y in range(h):
        f, line = raw[y * (n + 1)], bytearray(raw[y * (n + 1) + 1: (y + 1) * (n + 1)])
        for x in range(n):
            a, b, c = (line[x - 3], up[x], up[x - 3]) if x > 2 else (0, up[x], 0)
            p = a + b - c
            near = min((abs(p - a), 0, a), (abs(p - b), 1, b), (abs(p - c), 2, c))[2]
            line[x] = (line[x] + (0, a, b, (a + b) // 2, near)[f]) & 255
        rows.append(bytes(line))
        up = line
    return rows


ICON = pixels(web / "icon.png")


def png(size):
    """The icon at another size, dot by dot."""
    n, rows = len(ICON), b""
    for y in range(size):
        line = ICON[y * n // size]
        rows += b"\0" + b"".join(line[x * n // size * 3: x * n // size * 3 + 3] for x in range(size))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


for size in (180, 192, 512):
    (out / f"icon-{size}.png").write_bytes(png(size))
(out / "manifest.webmanifest").write_text((web / "manifest.webmanifest").read_text().replace("@NAME@", name))
(out / ".nojekyll").touch()

files = ["index.html", "index.js", "index.wasm", "index.data", "manifest.webmanifest",
         "icon-180.png", "icon-192.png", "icon-512.png"]
digest = hashlib.sha256()
for f in files:
    digest.update(f.encode() + (out / f).read_bytes())
sw = (web / "sw.js").read_text()
digest.update(sw.encode())
listed = ["./"] + files[1:]     # index.html is kept under the folder's own address
sw = sw.replace("@VERSION@", digest.hexdigest()[:12]).replace("'@FILES@'", ", ".join(f"'{f}'" for f in listed))
(out / "sw.js").write_text(sw)
total = sum((out / f).stat().st_size for f in files)
print(f"{out}: version {digest.hexdigest()[:12]}, {total / 1e6:.2f} MB in {len(files)} files")
