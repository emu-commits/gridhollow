# What Gridhollow takes from Blasphemer (https://github.com/Blasphemer/blasphemer),
# for convert.py. Checked against its wadinfo.txt: every piece here has a named
# author there, and none is marked PLACE HOLDER.
# Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.

# What to take: our sprite name, their sprite name, their frames in our order
# (Blasphemer's stand-in frames are passed over), and how to treat the colours:
# (brightness, colourfulness).
TAKE = [
    # In the hand.
    ("STFF", "STFF", "ABC", (1.0, 0.8)),
    ("GWND", "GWND", "ABCD", (1.0, 0.6)),
    ("CRBW", "CRBW", "ABCDEFGH", (1.0, 0.45)),
    ("BLSR", "BLSR", "ABCD", (0.95, 0.75)),
    # On the floor.
    ("WBOW", "WBOW", "A", (1.0, 0.45)),
    ("WBLS", "WBLS", "A", (1.0, 0.85)),
    ("AMC1", "AMC1", "A", (1.0, 0.45)),
    ("AMB1", "AMB1", "A", (1.0, 0.85)),
    # Shots.
    ("FX01", "FX01", "ABCDEFGH", (1.1, 1.0)),       # fire wand
    ("GBLT", "FX03", "AHIJ", (1.1, 0.6)),           # crossbow, the heavy bolt
    ("GBLS", "FX03", "BCDE", (1.1, 0.6)),           # and the light ones beside it
    ("GCRY", "FX17", "ABFGHIJKL", (1.9, 1.0)),      # crystal scepter
    ("RAXE", "RAXE", "ABCDE", (1.0, 0.8)),          # serpent
    ("FX15", "FX15", "ABCDEFG", (1.0, 0.9)),        # horned demon
    ("FX10", "FX10", "ABCDEFG", (1.3, 0.9)),        # imp
    # Creatures. (The engine takes a file with IMPXA1 in it for Heretic's, hence GIMP.)
    ("KNIG", "KNIG", "ABCDEFGHIJKLMN", (1.28, 1.0)),
    ("SNKE", "SNKE", "ABCDEFGHIJK", (1.0, 0.9)),
    ("CLNK", "CLNK", "ABCDEFGHIJKLMN", (1.0, 0.85)),
    ("GIMP", "IMPX", "ABCDEFGHIJKL", (1.3, 0.9)),
    # The keeper of a deep vault: walk, club up, club down, run, fall. Its own green is
    # taken back to stone; the game gives it the colour of each moon (GH_RelicTint).
    ("KEEP", "MNTR", "ABCDVXUFHJLNP", (0.98, 0.62)),
    # Two more keepers (gh_boss.c). The idol hangs in the air: two pictures and its fall. The
    # hulk: walk, mouth opening and open, fall.
    ("GIDL", "HEAD", "ABCDEFGHI", (1.02, 0.45, (1.05, 1.0, 0.90))),
    ("GHLK", "BEAS", "ABDEHIRTUWZ", (0.84, 0.62)),
    # The crater cave: the bowl of fire, and the lamp that is a relic.
    ("GBRZ", "KFR1", "ACEG", (1.0, 0.85)),
    ("GRLF", "TRCH", "ABC", (1.05, 0.9)),
    # Relics for striking: furnace mask, winter star, red chalice.
    ("GRSF", "FBMB", "A", (1.05, 0.85)),
    ("GRSI", "ATLP", "A", (1.1, 0.9)),
    ("GRSB", "SPHL", "A", (0.95, 0.75)),
    # For killing: the grave bag. For being hit: coal shield, hoar plate, book of grudges.
    ("GRKB", "BAGH", "A", (1.15, 0.7, (1.12, 0.88, 0.80))),
    ("GRHF", "INVU", "A", (0.95, 0.9, (1.08, 0.96, 0.88))),
    ("GRHI", "SHLD", "A", (0.9, 1.0, (0.66, 0.92, 1.24))),
    ("GRHB", "PWBK", "A", (1.05, 0.9)),
]
SIZE = {"FBMBA0": 1.25, "ATLPA0": 1.3, "SPHLA0": 1.45, "BAGHA0": 1.35, "INVUA0": 1.3, "PWBKA0": 1.25, "SHLDA0": 1.1}
# The bowl's fire by itself is what the lamp leaves on the ground: ours, theirs, frames,
# rows of it, treatment.
TOPS = [("GFIR", "KFR1", "ACEG", 36, (1.0, 0.9))]
FOOT = [("GBRCA0", "KFR1A0", 36, (0.8, 0.5))]       # the bowl, gone out
# Blasphemer has no picture of these two lying on the floor (there the player owns
# them from the start), so they are made from the ones in the hand: ours, theirs,
# degrees to turn, width.
LYING = [("WSTF", "STFFA0", 18, 46), ("WGWN", "GWNDA0", 62, 34)]

SOUNDS = "BOWSHT BLSSHT BLSHIT STFHIT CLKSIT CLKATK CLKPAI CLKDTH IMPSIT IMPAT1 IMPDTH BSTSIT BSTDTH SNKATK MUMDTH WIZSIT HEDSIT HEDDTH".split()

# Lines missing or damaged in the set's own list of picture offsets.
OFFSETS = {"SNKEE1": (31, 60)}
# Pictures to set down on the ground whatever the list says: the fiend bounced as it died.
GROUND = {"CLNKJ0", "CLNKL0"}

# Rows to lift a weapon in the hand: this view ends higher up than Heretic's.
RAISE = {"STFF": 22, "STFFC": 14, "GWND": 5, "BLSR": 3}
