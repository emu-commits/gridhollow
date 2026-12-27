#!/usr/bin/env python3
# Build gridhollow.wad: the game's own IWAD, holding only the Freedoom graphics
# and sounds the game uses, our own sprites and sounds from art/, and empty map
# markers (levels are built at run time).
# Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
#
# Usage: build_wad.py freedoom1.wad gridhollow.wad   (standard library only)
import math
import random
import re
import struct
import sys
import wave
import zlib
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

# Walls made here from Freedoom's floor art, so a slope's little steps match the
# ground they rise from. The game knows them by the name on the left.
FROM_FLAT = {"GHSAND": "FLAT5_5", "GHSOIL": "RROCK09", "GHROUGH": "RROCK16",
             "GHSCORCH": "FLOOR6_2", "GHGRASS": "GRASS1", "GHPALE": "FLAT19",
             "GHPOCK": "AQF025", "GHSTON": "MFLR8_3", "GHCIND": "AQF028", "GHCOAL": "MFLR8_4", "GHSALT": "FLOOR3_3",
             "GHSILT": "AQF008", "GHMOSS": "RROCK19", "GHFEN": "GRASS2", "GHEARTH": "FLAT10", "GHRUST": "AQF007",
             "GHGLASS": "RROCK13"}
made = [w for w in walls if w in FROM_FLAT]
walls = [w for w in walls if w not in FROM_FLAT]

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
 PIST SHOT MGUN LAUN PLAS CSAW PUNG PISG PISF SHTG SHTF CHGG CHGF MISG MISF PLSG PLSF SAWG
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


# Pictures made from Freedoom's. A picture here is a list of columns of palette
# numbers, -1 where it is see-through.
def picture(patch):
    w, h = struct.unpack("<hh", patch[:4])
    cols = []
    for x in range(w):
        col, o = [-1] * h, struct.unpack("<i", patch[8 + 4 * x: 12 + 4 * x])[0]
        while patch[o] != 255:
            col[patch[o]: patch[o] + patch[o + 1]] = patch[o + 3: o + 3 + patch[o + 1]]
            o += patch[o + 1] + 4
        cols.append(col[:h])
    return cols


def solid_patch(cols):
    """A Doom patch with every pixel filled."""
    h, body, at = len(cols[0]), b"", 8 + 4 * len(cols)
    offs = []
    for c in cols:
        offs.append(at + len(body))
        body += bytes([0, h, c[0]]) + bytes(c) + bytes([c[-1], 255])
    return struct.pack("<hhhh", len(cols), h, 0, 0) + b"".join(struct.pack("<i", o) for o in offs) + body


SKY_ABOVE = 64                  # rows over the usual 128; GH_PrepareLevel in game/gh_level.c finds the horizon


def outdoor_sky():
    """The sky of the open-air level, 1024 wide so each way you can face has its own
    view (Doom's skies are 256 wide and repeat every 90 degrees). Freedoom's star
    field (SKY4), the ridge from its canyon sky (SKY2) in front of it, and a ringed
    planet and a moon wearing its cloud floor (F_SKY1). Column 0 is due east, 256
    north, 512 west, 768 south; the view's middle row is row 100. SKY_ABOVE rows of
    plain stars go on top, seen only when the player looks up."""
    pal, maps = get("PLAYPAL"), get("COLORMAP")
    dark = lambda c, level: maps[max(0, min(31, int(level))) * 256 + c]
    whole = lambda name: picture(get(tex[name][2][0][2]))
    stars, ridge, clouds = whole("SKY4"), whole("SKY2"), get("F_SKY1")
    sky = []
    for x in range(1024):
        # Five times round, so the four views differ; darker near the ground.
        u = x * 5 // 4 % 256
        # The nebula glows in the north-west and south only; stars shine everywhere.
        haze = 15 * (1 - max(math.cos((x - 420) * math.pi / 512), 0.8 * math.cos((x - 860) * math.pi / 256), 0))
        col = []
        for y in range(128):
            c = stars[u][y]
            star = min(pal[3 * c: 3 * c + 3]) > 90
            col.append(dark(c, 2 + max(0, y - 40) / 4 if star else 5 + haze + max(0, y - 40) / 4))
        sky.append(col)

    def ball(cx, cy, r, shift, ring):
        for x in range(int(cx - 2.1 * r), int(cx + 2.1 * r) + 1):
            for y in range(int(cy - 1.4 * r), int(cy + 1.4 * r) + 1):
                if not 0 <= y < 128:
                    continue
                dx, dy = (x - cx) / r, (y - cy) / r
                d2 = dx * dx + dy * dy
                # The ring: a tilted, flattened circle, in front below the middle.
                ty = dy - 0.28 * dx
                rr = math.sqrt(dx * dx + (ty / 0.22) ** 2)
                on = ring and 1.35 < rr < 2.0 and not 1.62 < rr < 1.70
                if d2 <= 1 and not (on and ty > 0):
                    dz = math.sqrt(1 - d2)
                    lon, lat = math.atan2(dx, dz + 1e-9), math.asin(max(-1, min(1, dy)))
                    c = clouds[(int((lat / math.pi + 0.5) * 63) % 64) * 64 + int((lon / math.pi + 0.5) * 60 + shift) % 64]
                    sun = 0.75 * dx - 0.35 * dy + 0.55 * dz
                    sky[x % 1024][y] = dark(c, 27 * max(0, min(1, 0.7 - sun)))
                elif on:
                    c = clouds[(int(rr * 40) % 64) * 64 + 9]
                    sky[x % 1024][y] = dark(c, 4 if rr < 1.62 else 9)

    ball(226, 52, 23, 0, True)      # north, a little to the right
    ball(812, 40, 7, 20, False)     # south
    ball(560, 34, 4, 40, False)     # west

    red = lambda c: pal[3 * c + 1] * 10 < pal[3 * c] * 4 or pal[3 * c] < 24
    tops = []
    for col in ridge:
        t = next((y for y in range(20, 100) if not any(red(c) for c in col[y: y + 5])), 100)
        tops.append(t)
    for x in range(1024):
        a = x * math.pi / 512
        # Far ridge: low and dark. Near ridge: taller, lit; low in the north,
        # where the planet stands, high in the east and west.
        for step, base, tall, shade in (
                (0.75, 104, 13 + 4 * math.sin(3 * a) + 3 * math.sin(7 * a + 1), 17),
                (0.50, 106, 17 + 7 * math.cos(2 * a) + 4 * math.sin(5 * a + 2) + 2 * math.sin(11 * a), 6)):
            u = int(x * step) % 512
            u = u if u < 256 else 511 - u
            top = tops[u]
            rise = max(3, tall * (100 - top) / 55)
            y0 = int(base - rise)
            for y in range(max(0, y0), 128):
                if y > 103:                 # below the horizon, seen from high ground only
                    sky[x][y] = dark(get("RROCK09")[(y % 64) * 64 + x % 64], 14 + (y - 103) / 3)
                    continue
                v = top + int((y - y0) * (112 - top) / max(8, base - y0))
                c = ridge[u][min(116, v)]
                if red(c):
                    c = ridge[u][min(116, v + 7)]
                sky[x][y] = dark(c, shade + max(0, y - 92) * 0.5)

    # Overhead: the star field mirrored at first, so there is no seam, then star by
    # star another part of it, so nothing repeats. The nebula fades out on the way.
    pick = random.Random(4)
    for x in range(1024):
        u = x * 5 // 4 % 256
        haze = 15 * (1 - max(math.cos((x - 420) * math.pi / 512), 0.8 * math.cos((x - 860) * math.pi / 256), 0))
        above = []
        for k in range(SKY_ABOVE):
            c = stars[u][k] if pick.random() > (k - 3) / 16 else stars[(u + 101) % 256][127 - k]
            star = min(pal[3 * c: 3 * c + 3]) > 90
            above.append(dark(c, 2 if star else 5 + haze + k * 0.6))
        sky[x] = above[::-1] + sky[x]
    return sky


out = []
out.append(("GRIDHOLL", b"Gridhollow game data. Graphics and sounds: Freedoom (BSD-3-Clause), see COPYING.\n"
            b"Rover, dome, rocks, plants, walker and the like: made from models by Quaternius (Ultimate Space Kit, CC0).\n"
            b"Staff, wand, crossbow, scepter, horned demon, serpent, fiend, imp and their shots and sounds: Blasphemer\n"
            b"(BSD-3-Clause), see COPYBLAS.\n"
            b"Blades, skull and eye staffs, orc, ratman, wraith, witch and their shots and sounds: Laestermaul\n"
            b"(BSD-3-Clause), see COPYLAST.\n"))
out.append(("COPYLAST", (root / "art" / "lastermaul" / "COPYING").read_bytes()))
out.append(("COPYBLAS", (root / "art" / "blasphemer" / "COPYING").read_bytes()))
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
own = {}                            # patches made here
def add_texture(name, w, h, names):
    global defsout
    body = struct.pack("<8sihhih", name.encode(), 0, w, h, 0, len(names))
    for i, p in enumerate(names):
        used[p] = len(order)
        order.append(p)
        body += struct.pack("<hhhhh", i * 256, 0, used[p], 1, 0)
    defsout.append(body)


for t in made:
    f = get(FROM_FLAT[t])
    own[t + "P" if len(t) < 8 else t] = solid_patch([[f[y * 64 + x] for y in range(64)] for x in range(64)])
    add_texture(t, 64, 64, [t + "P" if len(t) < 8 else t])
sky = outdoor_sky()
for i in range(4):
    own["GHSKY%d" % (i + 1)] = solid_patch(sky[i * 256: i * 256 + 256])
add_texture("GHSKY", 1024, 128 + SKY_ABOVE, ["GHSKY%d" % (i + 1) for i in range(4)])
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


def dmx(path):
    """A sound for the engine from an 8-bit mono WAV, without the silence at its end."""
    with wave.open(str(path)) as w:
        assert (w.getnchannels(), w.getsampwidth()) == (1, 1), f"{path}: not 8-bit mono"
        rate, pcm = w.getframerate(), w.readframes(w.getnframes())
    end = len(pcm)
    while end > 100 and abs(pcm[end - 1] - 128) < 3:
        end -= 1
    pcm = pcm[:end]
    return struct.pack("<HHI", 3, rate, len(pcm) + 32) + pcm[:1] * 16 + pcm + pcm[-1:] * 16


for f in sorted((root / "art").glob("*/sounds/*.wav")):
    out.append(("DS" + f.stem, dmx(f)))


def landing_sound():
    """The ship of the landing scene, made from noise: a roar that swells as it comes
    down, a thud as it lands, then the engines spool down. In step with DOWN in
    game/gh_scene.c. 8 bits, 8000 a second."""
    rate, down = 8000, len(re.findall(r"^GH_FLY", (root / "game" / "gh_landing.def").read_text(), re.M)) - 1
    land, pick = down / 35, random.Random(9)
    out, low, mid, hiss, last = [], 0.0, 0.0, 0.0, 0.0
    for i in range(int((land + 1.25) * rate)):
        t = i / rate
        left = land - t
        n = pick.uniform(-1, 1)
        low += 0.10 * (n - low)
        mid += 0.42 * (n - mid)
        hiss = 0.5 * (n - last)
        last = n
        swell = min(1, t / 0.4) * (0.10 + 0.90 * max(0, min(1, (t - 0.5) / (land - 0.9))) ** 1.6)
        fire = max(0, min(1, (t - 1.15) / 0.5))
        if left < 0:
            swell *= math.exp(left * 5.0)
            fire = math.exp(left * 3.0)
        wobble = 1 + 0.16 * math.sin(t * 61) * math.sin(t * 7.3)
        v = swell * wobble * (1.7 * low + 0.62 * (mid - low) * (0.4 + 0.6 * fire)) + 0.05 * hiss * fire * swell
        if left < 0:
            a = -left
            # Low enough to feel, with enough above it for a phone's speaker.
            turn = 2 * math.pi * (62 * a + 6 * (1 - math.exp(-a * 24)))
            v += math.exp(-a * 10) * (0.6 * math.sin(turn) + 0.35 * math.sin(2.02 * turn) + 0.2 * math.sin(3.1 * turn)) \
                + 0.8 * math.exp(-a * 22) * mid
            v += 0.05 * hiss * math.exp(-abs(a - 0.35) * 4)       # steam
        out.append(v)
    # Pressed together, so that the start is heard and the end doesn't break up.
    body = bytes(int(round(128 + 122 * math.tanh(2.6 * v))) for v in out)
    pad = bytes([128]) * 16
    return struct.pack("<HHI", 3, rate, len(body) + 32) + pad + body + pad


out.append(("DSGHLAND", landing_sound()))


def leaving_sound():
    """The same ship going up: the engines catch, roar, and are gone. In step with UP in
    game/gh_scene.c."""
    rate, up, pick = 8000, 22 / 35, random.Random(11)
    out, low, mid, last = [], 0.0, 0.0, 0.0
    for i in range(int(4.2 * rate)):
        t = i / rate
        n = pick.uniform(-1, 1)
        low += 0.10 * (n - low)
        mid += 0.42 * (n - mid)
        hiss, last = 0.5 * (n - last), n
        swell = min(1, t / up) ** 1.4 * math.exp(-max(0, t - up - 0.5) * 1.05)
        far = min(1, max(0, t - up - 0.4) / 2.2)            # the high part of it goes first
        wobble = 1 + 0.16 * math.sin(t * 57) * math.sin(t * 6.1)
        v = swell * wobble * (1.8 * low + 0.75 * (mid - low) * (1 - far)) + 0.05 * hiss * swell * (1 - far)
        v += 0.5 * math.exp(-t * 16) * math.sin(2 * math.pi * 70 * t) + 0.35 * math.exp(-t * 9) * hiss
        out.append(v)
    body = bytes(int(round(128 + 122 * math.tanh(2.6 * v))) for v in out)
    pad = bytes([128]) * 16
    return struct.pack("<HHI", 3, rate, len(body) + 32) + pad + body + pad


def call_sound():
    """A call over an old radio set: the channel opens, two soft notes, it closes."""
    rate, pick, out, low = 8000, random.Random(12), [], 0.0
    for i in range(int(0.52 * rate)):
        t = i / rate
        low += 0.5 * (pick.uniform(-1, 1) - low)
        v = 0.10 * low * (1 if 0.02 < t < 0.47 else 0)
        for at, tone in ((0.08, 622), (0.22, 466)):
            a = t - at
            if 0 <= a < 0.24:
                v += 0.34 * min(1, a / 0.006) * math.exp(-a * 15) * math.sin(2 * math.pi * tone * a)
        for at in (0.02, 0.47):
            if 0 <= t - at < 0.02:
                v += 0.3 * low * math.exp(-(t - at) * 160)
        out.append(v)
    body = bytes(int(round(128 + 110 * math.tanh(1.6 * v))) for v in out)
    pad = bytes([128]) * 16
    return struct.pack("<HHI", 3, rate, len(body) + 32) + pad + body + pad


out.append(("DSGHLIFT", leaving_sound()))
out.append(("DSGHCALL", call_sound()))

# User interface graphics: small font, status bar, menu bits the engine loads at start.
for name, body in lumps:
    if re.match(r"(STCFN\d+|STT|STY|STG|STKEYS|STARMS|STBAR|STDISK|STCDROM|STF|STPB|M_PAUSE|M_SKULL|AMMNUM)", name) and body:
        out.append((name, body))
out.append(("TITLEPIC", get("INTERPIC")))



def png(path):
    """Rows of palette numbers from an indexed PNG (made by tools/spacekit or tools/spriteset)."""
    d, at, body = path.read_bytes(), 8, b""
    while at < len(d):
        n, kind = struct.unpack(">I4s", d[at: at + 8])
        if kind == b"IHDR":
            w, h, bits, colour = struct.unpack(">IIBB", d[at + 8: at + 18])
        elif kind == b"IDAT":
            body += d[at + 8: at + 8 + n]
        at += n + 12
    assert (bits, colour) == (8, 3), f"{path}: not an 8-bit indexed PNG"
    raw, rows, up = zlib.decompress(body), [], bytes(w)
    for y in range(h):
        f, line = raw[y * (w + 1)], bytearray(raw[y * (w + 1) + 1: (y + 1) * (w + 1)])
        for x in range(w):
            a, b, c = (line[x - 1], up[x], up[x - 1]) if x else (0, up[x], 0)
            p = a + b - c
            near = min((abs(p - a), 0, a), (abs(p - b), 1, b), (abs(p - c), 2, c))[2]
            line[x] = (line[x] + (0, a, b, (a + b) // 2, near)[f]) & 255
        rows.append(bytes(line))
        up = line
    return rows


def patch(rows, left, top):
    """A Doom picture with see-through parts (255) and its offsets."""
    w, h, body, offs = len(rows[0]), len(rows), b"", []
    for x in range(w):
        offs.append(8 + 4 * w + len(body))
        y = 0
        while y < h:
            if rows[y][x] == 255:
                y += 1
                continue
            end = y
            while end < h and rows[end][x] != 255:
                end += 1
            run = bytes(rows[k][x] for k in range(y, end))
            body += bytes([y, len(run), run[0]]) + run + run[-1:]
            y = end
        body += b"\xff"
    return struct.pack("<hhhh", w, h, left, top) + struct.pack(f"<{w}i", *offs) + body


# Our own sprites (art/SET/): NAMEFR_left_top.png, R the rotation. Views 2 to
# 4 serve the other side too, mirrored by the engine.
own_sprites = []
for f in sorted((root / "art").glob("*/*.png")):
    if f.parent.name in ("landing", "title"):   # below
        continue
    name, left, top = f.stem.split("_")
    if name[5] in "234":
        name += name[4] + str(10 - int(name[5]))
    own_sprites.append((name, patch(png(f), int(left), int(top))))
# The ship of the landing scene (art/landing, made by tools/landing/landing.py) and the
# title picture and lettering (art/title, by tools/title/title.py). Not Doom's sprites:
# game/gh_scene.c and game/gh_title.c draw these.
for f in sorted((root / "art" / "landing").glob("*.png")) + sorted((root / "art" / "title").glob("*.png")):
    name, left, top = f.stem.split("_")
    out.append((name, patch(png(f), int(left), int(top))))
sprites = [(n, b) for n, b in between("S_START", "S_END") if n[:4] in SPRITES]
gone = sorted(set(SPRITES) - {n[:4] for n, _ in sprites})
if gone:
    print("no sprites for", *gone)
out.append(("S_START", b""))
out += sprites + own_sprites
out.append(("S_END", b""))
out.append(("P_START", b""))
out += [(p, own[p] if p in own else get(p)) for p in order]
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
print(f"{dst}: {len(out)} lumps, {Path(dst).stat().st_size / 1e6:.2f} MB, {len(defsout)} textures, {len(order)} patches, {len(seen)} flats, {len(sprites)} sprites, {len(own_sprites)} of our own ({sum(len(p) for _, p in own_sprites) / 1e3:.0f} KB)")
