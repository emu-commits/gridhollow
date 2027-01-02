# What Gridhollow takes from Laestermaul (https://github.com/GeorgePieVG/lastermaul),
# for convert.py. Checked against its buildcfg.txt: every piece here has a named author
# there and none is marked PLACE HOLDER. (Its GOD1 only means that its own build shows a
# stand-in where the picture is still being placed; the burning blade is drawn and credited.)
# Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.

# As in blasphemer.py: ours, theirs, their frames in our order, (brightness, colourfulness).
TAKE = [
    # In the hand.
    ("GBLD", "FAXE", "ABCDE", (1.0, 0.75)),         # jagged blade
    ("GBRN", "FSRD", "ABCDEFGHI", (1.0, 0.75)),     # burning blade
    ("GSKS", "MSTF", "ADGIJ", (1.0, 0.8)),          # black skull staff (H is one white flash: left out)
    ("GEYE", "CSSF", "ABCJK", (1.0, 0.8)),          # bone and eye staff
    # On the floor.
    ("WBLD", "WFAX", "A", (1.3, 0.75)),
    ("WEYE", "WCSS", "A", (1.1, 0.8)),
    # Shots.
    ("GFLM", "DRFX", "AB", (1.0, 0.9)),             # burning blade, witch
    ("GORB", "MSP2", "ABEFGH", (1.0, 0.85)),        # skull staff
    ("GDRN", "CSSF", "DEFGHI", (1.1, 0.85)),        # eye staff
    ("GSPR", "CTFX", "ABCDEF", (1.0, 0.9)),         # orc
    ("GCLV", "ETTB", "MNOPQRS", (1.0, 0.8)),        # ratman's cleaver
    # Creatures.
    ("GORC", "CENT", "ABCDEFGHIJKLMNOP", (1.12, 0.75)),
    ("GRAT", "ETTN", "ABCDEFGHIJKLMN", (1.0, 0.8)),
    ("GWRT", "WRTH", "ABEGHIJKLMNOPQR", (1.35, 0.9)),
    ("GWCH", "SORC", "ABCDEFGH", (1.0, 0.75)),
    # Two more keepers (gh_boss.c): the horned serpent, and the stalker (walk, arms out twice,
    # a lunge, its fall).
    ("GDIV", "ICEY", "ABCD", (1.25, 0.6, (0.90, 1.0, 1.10))),
    ("GSTK", "DEMN", "ABCEFGHJLMO", (1.2, 0.85)),
    # The crater cave: dripstone, and the stone and the horned skull that are relics.
    ("GDRA", "ICM1", "A", (0.9, 0.35)),
    ("GDRB", "ICM2", "A", (0.9, 0.35)),
    ("GRLI", "AGG2", "A", (0.95, 1.0, (0.74, 0.92, 1.12))),
    ("GRLB", "ASK2", "A", (1.15, 0.6, (1.05, 0.42, 0.34))),
    # Relics for killing: black candle, glass skull.
    ("GRKF", "TST5", "A", (1.0, 0.9)),
    ("GRKI", "ASKU", "A", (0.95, 0.1, (0.66, 0.92, 1.24))),
]
SIZE = {"AGG2A0": 2.0, "ASK2A0": 1.25, "TST5A0": 1.8, "ASKUA0": 1.45}
# The serpent going under: ours, theirs, the rows still to be seen.
SUNK = [("GDIVE0", "ICEYA1", 48, (1.25, 0.6, (0.90, 1.0, 1.10))), ("GDIVF0", "ICEYA1", 29, (1.25, 0.6, (0.90, 1.0, 1.10))),
        ("GDIVG0", "ICEYA1", 12, (1.25, 0.6, (0.90, 1.0, 1.10)))]
LYING = [("WSKS", "MSTFA0", 24, 26)]
# The burning blade on the floor is the jagged one with fire round it: ours, theirs, the
# fire's two colours, treatment.
GLOWING = [("WBRN", "WFAXA0", ((255, 120, 30), (200, 20, 10)), (1.3, 0.8))]

# Creatures drawn from all sides whose other side says more: the orc's shield arm.
OTHER_SIDE = {"CENT"}

# Creatures to centre on what they stand on, whatever their list says.
FEET = {"SORC"}

# Creatures to set down on the ground whatever their list says (single pictures, too). The
# stalker's has it jump as it strikes and dies; here it jumps when the game makes it.
GROUND = {"DEMN"}

# The witch comes bare; she gets dark rags: picture, box over the body.
RAGS = {
    "SORCA1": (27, 21, 44, 42), "SORCA2A8": (24, 23, 45, 43), "SORCA3A7": (25, 24, 38, 41),
    "SORCA4A6": (32, 22, 46, 41), "SORCA5": (26, 22, 42, 41),
    "SORCB1": (42, 22, 57, 42), "SORCB2B8": (33, 23, 50, 44), "SORCB3B7": (24, 23, 41, 46),
    "SORCB4B6": (28, 22, 45, 43), "SORCB5": (41, 22, 58, 43), "SORCC0": (26, 22, 41, 41),
}

# Ours, theirs, longest it may run in seconds, loudness.
SOUNDS = [
    ("ORCSIT", "TAUR1", 1.0, 0.8), ("ORCPAI", "TAUR4", 0.6, 0.8), ("ORCDTH", "CNTDTH1", 1.1, 1.0),
    ("RATSIT", "CENT2", 1.1, 1.5), ("RATATK", "ETHIT1", 0.5, 0.8), ("RATDTH", "CENT1", 0.7, 1.0),
    ("WRTSIT", "RAITH5A", 0.8, 1.1), ("WRTATK", "RAITH1B", 0.8, 2.2), ("WRTDTH", "RATHDTH2", 1.0, 1.0),
    ("WCHSIT", "SORBOSS1", 1.4, 1.0), ("WCHPAI", "SORBOSS3", 1.2, 1.0), ("WCHDTH", "SORDIE2", 1.5, 1.35),
    ("BLDSWG", "SWORD2", 0.25, 1.0), ("BLDHIT", "AXE5", 0.5, 0.8), ("FLMSHT", "FIRED5", 0.8, 1.4),
    ("ORBSHT", "MAGE4", 0.9, 1.0), ("ORBHIT", "IMPACT3", 0.7, 0.8), ("EYESHT", "SPELL1", 0.6, 1.0),
    ("EYEHIT", "VAMP5", 0.7, 1.2),
    ("RELIC", "PUZSLV", 2.0, 1.0), ("SEAL", "ROCKS", 1.4, 1.0), ("RAM", "FALLHIT", 0.5, 1.2),
    ("HEAVY", "ICEBRK1A", 0.7, 1.0), ("FREEZE", "ICEDTH1", 0.7, 0.9), ("READY", "FROSTY2", 0.5, 0.8),
    ("SHATTR", "SHARDS1B", 0.6, 1.0),
    # The keeper of a deep vault, and the wraith that hunts.
    ("KEPSIT", "MINSIT1", 1.4, 1.0), ("KEPDTH", "MINDTH4", 1.8, 1.0), ("KEPSLM", "HMHIT1A", 0.6, 1.2),
    ("HUNTED", "RAITH3", 1.0, 1.3),
    # The other keepers: the hulk, the serpent (and its dive), the stalker (and its spit).
    ("HLKSIT", "DRAGPN2", 1.6, 1.1), ("SERSIT", "DRAGSIT1", 1.7, 1.1), ("SERDTH", "SRPDTH1", 1.4, 1.0), ("DIVE", "SRFC3", 0.9, 1.0),
    ("STKSIT", "SBTSIT5", 1.4, 1.0), ("STKDTH", "SBTDTH3", 1.2, 1.0), ("SPIT", "SPIT6", 0.5, 1.1),
]
OFFSETS = {"AGG2A0": (6, 27), "ASK2A0": (14, 48), "ASKUA0": (9, 33)}
# The blades and the skull staff sit where this view wants them: high enough to see the
# fire, low enough to see past the horns.
RAISE = {"FSRDA": 26, "FSRDB": 26, "FSRDC": 26, "MSTF": -12}
