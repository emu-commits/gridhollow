#!/usr/bin/env python3
# Last step of the web build: icons, and the service worker with the list and
# hash of the files it keeps. Copyright (C) 2026 Gridhollow contributors.
# GPL-2.0-or-later, see LICENSE.   Usage: finish_web.py dist
import hashlib
import struct
import sys
import zlib
from pathlib import Path

out = Path(sys.argv[1])
web = Path(__file__).resolve().parent.parent / "web"

# The icon: a corridor of grid cells leading to a lit doorway, on 16x16 pixels.
ART = """
................
.aaaaaaaaaaaaaa.
.abbbbbbbbbbbba.
.abaaaaaaaaaaba.
.abacccccccabba.
.abacddddddcaba.
.abacdeeeedcaba.
.abacdeffedcaba.
.abacdeffedcaba.
.abacdeffedcaba.
.abacdeffedcaba.
.abacgggggggaba.
.abaggghhgggaba.
.abgggghhggggba.
.agggghhhhgggga.
................
""".split()
COLORS = {".": (8, 8, 10), "a": (52, 52, 58), "b": (38, 38, 43), "c": (30, 30, 34), "d": (92, 66, 34),
          "e": (201, 162, 39), "f": (255, 236, 160), "g": (66, 62, 58), "h": (150, 122, 60)}


def png(size):
    rows = b""
    for y in range(size):
        line = ART[min(15, y * 16 // size)]
        rows += b"\0" + b"".join(bytes(COLORS[line[min(15, x * 16 // size)]]) for x in range(size))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


for size in (180, 192, 512):
    (out / f"icon-{size}.png").write_bytes(png(size))
cells = "".join(f'<rect x="{x}" y="{y}" width="1.02" height="1.02" fill="#%02x%02x%02x"/>' % COLORS[c]
                for y, line in enumerate(ART) for x, c in enumerate(line) if c != ".")
(out / "icon.svg").write_text('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 16 16"><rect width="16" height="16" fill="#08080a"/>' + cells + "</svg>\n")
(out / "manifest.webmanifest").write_bytes((web / "manifest.webmanifest").read_bytes())
(out / ".nojekyll").touch()

files = ["index.html", "index.js", "index.wasm", "index.data", "manifest.webmanifest", "icon.svg",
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
