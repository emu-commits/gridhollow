#!/usr/bin/env python3
# Build gridhollow.wad: the game's own IWAD, holding only the Freedoom graphics
# and sounds the game uses, plus empty map markers (levels are built at run time).
# Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
#
# Usage: build_wad.py freedoom1.wad gridhollow.wad   (standard library only)
import re
import struct
import sys
from pathlib import Path

src, dst = sys.argv[1:3]
root = Path(__file__).resolve().parent.parent
data = Path(src).read_bytes()
magic, count, diroff = struct.unpack("<4sii", data[:12])
assert magic == b"IWAD", "not an IWAD"

lumps, index = [], {}
for i in range(count):
    off, size, name = struct.unpack("<ii8s", data[diroff + 16 * i: diroff + 16 * i + 16])
    name = name.rstrip(b"\0").decode("ascii").upper()
    lumps.append((name, data[off: off + size]))
    index[name] = i


def between(a, b):
    return [l for l in lumps[index[a] + 1: index[b]] if l[1]]


def get(name):
    return lumps[index[name]][1]


defs = (root / "game" / "gh_assets.def").read_text()
walls = [re.sub(r"^A_", "A-", n) for n in re.findall(r"^[^/\n]*?GH_WALL\((\w+)\)|GH_WALL\((\w+)\)", defs, re.M) for n in n if n]
flats = re.findall(r"GH_FLAT\((\w+)\)", "\n".join(l for l in defs.splitlines() if not l.startswith("//")))
walls = [w for w in walls if w != "name"]
walls += ["SKY1", "SKY2", "SKY3"]

# Animated flats and textures the engine cycles through need the whole run.
RUNS = {"NUKAGE1": 3, "FWATER1": 4, "BLOOD1": 3, "LAVA1": 4, "RROCK05": 4}
for first, n in RUNS.items():
    if first in flats:
        stem, num = re.match(r"(.*?)(\d+)$", first).groups()
        flats += [f"{stem}{int(num) + k:0{len(num)}d}" for k in range(1, n)]

# Sprites by four-letter prefix: monsters, shots, effects, pickups, weapons, decor.
SPRITES = """POSS SPOS TROO SARG SKUL HEAD BOSS CYBR PLAY
 BAL1 BAL2 BAL7 MISL PLSS PLSE PUFF BLUD TFOG IFOG BEXP BAR1
 STIM MEDI BON1 BON2 SOUL PSTR PINS PINV SUIT PVIS PMAP RSKU BSKU YSKU BPAK
 BKEY YKEY RKEY CLIP AMMO SHEL SBOX ROCK BROK CELL CELP ARM1 ARM2
 SHOT MGUN LAUN PLAS CSAW PUNG PISG PISF SHTG SHTF CHGG CHGF MISG MISF PLSG PLSF SAWG
 CAND CBRA COL1 COL2 COL3 COL4 COL5 COL6 TRED TGRN TBLU SMRT SMGT SMBT FCAN CEYE FSKU
 TRE1 TRE2 SMIT GOR1 GOR2 GOR3 GOR4 GOR5 POL1 POL2 POL4 POL5 POL6 COLU ELEC""".split()

# Sounds. Doom looks each one up by name when it first plays.
SOUNDS = """PISTOL SHOTGN SAWUP SAWIDL SAWFUL SAWHIT RLAUNC RXPLOD FIRSHT FIRXPL PLASMA
 PSTOP DOROPN DORCLS BDOPN BDCLS STNMOV SWTCHN SWTCHX PLPAIN DMPAIN POPAIN SLOP ITEMUP WPNUP
 OOF NOWAY TELEPT GETPOW PUNCH TINK CLAW BAREXP PLDETH PDIEHI
 POSIT1 POSIT2 POSIT3 BGSIT1 BGSIT2 SGTSIT CACSIT BRSSIT CYBSIT SKLATK SGTATK
 PODTH1 PODTH2 PODTH3 BGDTH1 BGDTH2 SGTDTH CACDTH SKLDTH BRSDTH CYBDTH
 POSACT BGACT DMACT HOOF METAL""".split()

tex = {}
pn = get("PNAMES")
npn = struct.unpack("<i", pn[:4])[0]
pnames = [pn[4 + 8 * i: 12 + 8 * i].split(b"\0")[0].decode().upper() for i in range(npn)]
for lump in ("TEXTURE1", "TEXTURE2"):
    if lump not in index:
        continue
    d = get(lump)
    for i in range(struct.unpack("<i", d[:4])[0]):
        o = struct.unpack("<i", d[4 + 4 * i: 8 + 4 * i])[0]
        name, _, w, h, _, npatch = struct.unpack("<8sihhih", d[o: o + 22])
        patches = [struct.unpack("<hhhhh", d[o + 22 + 10 * j: o + 32 + 10 * j]) for j in range(npatch)]
        tex.setdefault(name.split(b"\0")[0].decode().upper(), (w, h, [(x, y, pnames[p]) for x, y, p, _, _ in patches]))

missing = [w for w in walls if w not in tex] + [f for f in flats if f not in index]
if missing:
    sys.exit("not in Freedoom: " + " ".join(missing))

out = []
out.append(("GRIDHOLL", b"Gridhollow game data. Graphics and sounds: Freedoom (BSD-3-Clause), see COPYING.\n"))
out.append(("COPYING", (Path(src).parent / "FREEDOOM-COPYING.txt").read_bytes()))
for n in ("PLAYPAL", "COLORMAP", "GENMIDI", "DMXGUS"):
    if n in index and n in ("PLAYPAL", "COLORMAP"):
        out.append((n, get(n)))
out.append(("ENDOOM", get("ENDOOM")))

# Map markers. The game points the lumps after each one at a level in memory.
# E3M1 tells the engine this is a full game, so every weapon is allowed.
MAPLUMPS = "THINGS LINEDEFS SIDEDEFS VERTEXES SEGS SSECTORS NODES SECTORS REJECT BLOCKMAP".split()
for m in ["E1M%d" % n for n in range(1, 10)] + ["E3M1"]:
    out.append((m, b""))
    out += [(l, b"") for l in MAPLUMPS]

# Textures, with a fresh patch list.
order, used = [], {}
defsout = []
for t in dict.fromkeys(["STONE2"] + walls):   # texture 0 is never drawn by Doom
    w, h, patches = tex[t]
    body = struct.pack("<8sihhih", t.encode(), 0, w, h, 0, len(patches))
    for x, y, p in patches:
        if p not in used:
            used[p] = len(order)
            order.append(p)
        body += struct.pack("<hhhhh", x, y, used[p], 1, 0)
    defsout.append(body)
# Texture number 0 means "no texture" to the engine, so put a spare one there.
defsout.insert(0, struct.pack("<8sihhih", b"AASPARE", 0, 64, 128, 0, 1)
               + struct.pack("<hhhhh", 0, 0, used[tex["STONE2"][2][0][2]], 1, 0))
offs, blob, at = [], b"", 4 + 4 * len(defsout)
for b in defsout:
    offs.append(at)
    blob += b
    at += len(b)
out.append(("TEXTURE1", struct.pack("<i", len(defsout)) + b"".join(struct.pack("<i", o) for o in offs) + blob))
out.append(("PNAMES", struct.pack("<i", len(order)) + b"".join(struct.pack("<8s", p.encode()) for p in order)))

for s in SOUNDS:
    if "DS" + s in index:
        out.append(("DS" + s, get("DS" + s)))
    else:
        print("no sound DS" + s)

# User interface graphics: small font, status bar, menu bits the engine loads at start.
for name, body in lumps:
    if re.match(r"(STCFN\d+|STT|STY|STG|STKEYS|STARMS|STBAR|STDISK|STCDROM|STF|STPB|M_PAUSE|M_SKULL|AMMNUM)", name) and body:
        out.append((name, body))
out.append(("TITLEPIC", get("INTERPIC")))

sprites = [(n, b) for n, b in between("S_START", "S_END") if n[:4] in SPRITES]
gone = sorted(set(SPRITES) - {n[:4] for n, _ in sprites})
if gone:
    print("no sprites for", *gone)
out.append(("S_START", b""))
out += sprites
out.append(("S_END", b""))
out.append(("P_START", b""))
out += [(p, get(p)) for p in order]
out.append(("P_END", b""))
out.append(("F_START", b""))
seen = set()
for name, body in between("F_START", "F_END"):
    if name in flats and name not in seen:
        seen.add(name)
        out.append((name, body))
out.append(("F_END", b""))

blob, directory, where = b"", b"", {}
for name, body in out:
    if body in where and body:
        off = where[body]
    else:
        off = 12 + len(blob)
        where[body] = off
        blob += body + b"\0" * (-len(body) % 4)
    directory += struct.pack("<ii8s", off if body else 0, len(body), name.encode())
Path(dst).write_bytes(struct.pack("<4sii", b"IWAD", len(out), 12 + len(blob)) + blob + directory)
print(f"{dst}: {len(out)} lumps, {Path(dst).stat().st_size / 1e6:.2f} MB, {len(defsout)} textures, {len(order)} patches, {len(seen)} flats, {len(sprites)} sprites")
