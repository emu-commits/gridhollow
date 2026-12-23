# The pieces of the kit the game uses, and how each one is dressed.
# Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
#
# paint: (kit colour, colour in the game). The nearest kit colour listed wins.
# clean: numbers of paints that stay free of dirt (glass, solar cells).
# skin:  (Freedoom picture, dots per unit, strength) for the grain.
# high:  height in the game, in units (the player's eyes are at 41, a door is 72).
# rots:  1 to 5 are the views from the front round to the back; the game mirrors
#        2 to 4 for the other side. Without it, one picture serves every side.
# cut:   bones whose parts are left out. fix: functions that change the shape.
import numpy as np

HULL = [((200, 200, 200), (150, 143, 130)), ((120, 120, 120), (96, 92, 86)), ((60, 60, 60), (48, 46, 44)),
        ((25, 25, 25), (20, 22, 26)), ((230, 120, 30), (116, 66, 34))]
ROCK = [((150, 80, 40), (116, 92, 66))]
METAL = [("SILVER2", 1.0, 0.55), ("AQMETL13", 0.5, 0.25)]
STONE = [("ZIMMER5", 1.0, 0.8)]
CANYON = [("STONE6", 1.0, 0.8)]
TURNS = (1, 2, 3, 4, 5)


def ball(centre, r, squash=(1, 1, 1), color=(25, 25, 25), bone="Add", rows=14, cols=22):
    """A round shape of our own to add to a piece."""
    v = [[np.array([np.sin(np.pi * i / rows) * np.sin(2 * np.pi * k / cols), np.cos(np.pi * i / rows),
                    np.sin(np.pi * i / rows) * np.cos(2 * np.pi * k / cols)]) for k in range(cols + 1)] for i in range(rows + 1)]
    n = []
    for i in range(rows):
        for k in range(cols):
            a, b, c, d = v[i][k], v[i + 1][k], v[i + 1][k + 1], v[i][k + 1]
            n += [[a, b, c], [a, c, d]]
    n = np.array(n)
    p = n * np.array(squash) * r + np.array(centre)
    return p, n, np.tile(np.array(color) / 255.0, (len(p), 1)), np.full(len(p), bone, object)


def joined(a, b):
    return tuple(np.concatenate(k) for k in zip(a, b))


def helmet(m, pose, P, N, C, B):
    """The kit's astronauts wear animal heads. Ours wear a helmet."""
    w = m.pose(*(pose or (None, 0)))[m.names["Head"]]
    up = w[:3, 1] / np.linalg.norm(w[:3, 1])
    fwd = w[:3, 2] / np.linalg.norm(w[:3, 2])
    c = w[:3, 3] + up * 0.42
    out = joined((P, N, C, B), ball(c, 0.52, (1, 1.05, 1), (200, 200, 200)))
    return joined(out, ball(c + fwd * 0.17 + up * 0.02, 0.42, (0.95, 0.72, 1), (25, 25, 25)))


def eye(m, pose, P, N, C, B):
    """The kit's walkers carry an animal pilot. In ours a sensor sits in its place."""
    w = m.pose(*(pose or (None, 0)))[m.names["Head"]]
    up = w[:3, 1] / np.linalg.norm(w[:3, 1])
    fwd = w[:3, 2] / np.linalg.norm(w[:3, 2])
    c = w[:3, 3] - up * 0.12
    out = joined((P, N, C, B), ball(c, 0.46, (1.0, 0.5, 1.0), (60, 60, 60)))
    lens = (25, 25, 25) if pose and pose[0] == "Death" and pose[1] > 0.4 else (255, 0, 0)
    return joined(out, ball(c + fwd * 0.42 + up * 0.02, 0.10, (1, 1, 1), lens))


SUIT = [((200, 200, 200), (104, 97, 84)), ((120, 120, 120), (78, 73, 64)), ((60, 60, 60), (52, 50, 47)),
        ((25, 25, 25), (24, 26, 30)), ((230, 120, 30), (110, 62, 34)), ((60, 120, 30), (70, 74, 48))]
WALKER = [((200, 200, 200), (128, 122, 112)), ((120, 120, 120), (86, 82, 78)), ((60, 60, 60), (46, 44, 43)), ((25, 25, 25), (20, 20, 23)),
          ((230, 100, 30), (100, 88, 66)), ((60, 110, 40), (84, 82, 62)), ((255, 0, 0), (200, 30, 20))]
CELLS = HULL[:3] + [((25, 25, 25), (20, 25, 38))]

ROCKS = dict(paint=ROCK, soft=0.1, rough=0.55, lump=13, wear=0.15, gain=0.66, crisp=0.35, dirt=0.35)
MACHINE = dict(paint=HULL, clean=(3,), skin=METAL)
DRY = dict(rough=0.6, lump=4, dust=0.1)

PIECES = {
    # Machines
    "GKRV": dict(MACHINE, file="Rover_1", high=66, rots=TURNS, rust=0.6, wear=0.7, dust=0.45),
    "GKHR": dict(MACHINE, file="Rover_2", high=68, rots=TURNS, rust=0.8, wear=0.7, dust=0.5),
    "GKDS": dict(MACHINE, file="Roof_Radar", high=88, rots=TURNS, rust=0.5),
    "GKAN": dict(MACHINE, file="Roof_Antenna", high=112, rust=0.6),
    "GKSO": dict(MACHINE, file="SolarPanel_Ground", high=46, paint=CELLS, rots=TURNS, rust=0.4),
    "GKTK": dict(MACHINE, file="House_Cylinder", high=104, rust=0.6, dust=0.15, yaw=20),
    "GKDO": dict(MACHINE, file="GeodesicDome", high=104, rust=0.5, dust=0.2, yaw=20),
    "GKCR": dict(MACHINE, file="Pickup_Crate", high=28, paint=HULL[:4] + [((230, 160, 30), (92, 84, 60)), ((230, 120, 30), (92, 84, 60))], rust=0.3, yaw=30, wear=0.8),
    # Rock
    "GKKA": dict(ROCKS, file="Rock_1", high=58, skin=STONE, yaw=20),
    "GKKB": dict(ROCKS, file="Rock_2", high=40, skin=STONE, yaw=20),
    "GKKC": dict(ROCKS, file="Rock_4", high=78, skin=STONE, yaw=10),
    "GKKD": dict(ROCKS, file="Rock_Large_1", high=22, skin=STONE, dust=0.4, yaw=10),
    "GKKE": dict(ROCKS, file="Rock_Large_3", high=96, skin=CANYON, yaw=10),
    "GKCO": dict(file="Grass_2", high=60, paint=[((60, 110, 40), (92, 88, 86))], skin=[("STONE6", 1.5, 0.7)], soft=0, rough=0.5, lump=5, dust=0.25),
    # Things that grow
    "GKTW": dict(DRY, file="Grass_3", high=58, paint=[((60, 55, 45), (92, 74, 54))], skin=[("ZIMMER5", 1.5, 0.6)]),
    "GKGR": dict(DRY, file="Grass_1", high=28, paint=[((230, 130, 40), (124, 106, 62))], skin=[("ZIMMER5", 1.5, 0.5)], rough=0.4, dust=0.3),
    # People and what hunts them
    "GKBO": dict(file="Astronaut_FinnTheFrog", high=18, poses=[("Death", 0.77)], cut=["Head", "Neck"], fix=[helmet], paint=SUIT, clean=(3,),
                 skin=[("SILVER2", 1, 0.3)], rough=0.4, lump=4, yaw=70, dust=0.8, dirt=0.8, rust=0.25),
    "GKWK": dict(file="Mech_FinnTheFrog", scale=23, cut=["Head", "Neck"], fix=[eye], paint=WALKER, glow={6: (255, 60, 40)}, skin=METAL,
                 rust=0.6, wear=0.8, dust=0.3, rots=TURNS,
                 poses=[("Walk", 0.07), ("Walk", 0.25), ("Walk", 0.49), ("Walk", 0.66), ("Idle", 0), ("Shoot_Big", 0.1), ("HitRecieve_1", 0.2),
                        ("Death", 0.15), ("Death", 0.3), ("Death", 0.57)], flat=(7, 8, 9)),
}
