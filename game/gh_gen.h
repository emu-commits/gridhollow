// Gridhollow levels: the hand-made gatehouse and the floor generator.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.

#ifndef GH_GEN_H
#define GH_GEN_H

typedef struct
{
    const char *name;
    unsigned char wall, pillar, face, wall2;  // TX_*: walls, pillars, a carved face or panel
    unsigned char floor, floor2, ceil, lamp, liquid; // FL_*
    unsigned char burns;               // the liquid hurts
    unsigned char door, frame, step;   // TX_*
    unsigned char light, sky;
    short torch, column;               // Doom editor numbers of the decor
} gh_theme_t;

extern const gh_theme_t gh_themes[];

// Fill gh_map for one floor. The same arguments always give the same floor.
int GH_GenPickup(int ednum); // something the player picks up
extern int GH_GenTries; // floors tried for the last one built

void GH_MakeFloor(int mode, int depth, unsigned int seed);

// Editor numbers of Blasphemer's and Laestermaul's things (gh_things.def).
enum
{
    GH_IMP = 9140, GH_SERPENT, GH_FIEND, GH_DEMON, GH_ORC, GH_RATMAN, GH_WRAITH, GH_WITCH, GH_KEEPER, GH_HUNTER,
    GH_IDOL = 9131, GH_HULK, GH_DIVER, GH_STALKER, GH_SIEGE, GH_AHEAD,       // the other keepers (gh_boss.c)
    GH_STAFF = 9150, GH_WAND, GH_BOW, GH_SCEPTER, GH_BLADE, GH_BRAND, GH_SKULLSTAFF, GH_EYESTAFF,
    GH_BOLTS = 9160, GH_CRYSTAL,
    // A cave's own: a bowl of fire, two sizes of dripstone.
    GH_BRAZIER = 9170, GH_DRIPSTONE, GH_DRIPSTONE2,
    // At a camp: bedroll, survey sheets, recorder, cups, a cold ring of stones, one with embers,
    // a fire, stacked wood. A bowl gone out, somebody lying there.
    GH_BED = 9200, GH_SHEETS, GH_RECORDER, GH_CUPS, GH_ASH, GH_RING, GH_CAMPFIRE, GH_PYRE, GH_DARKBOWL, GH_LYING,
    GH_RELICS = 9180            // + 3 * RL_* + EL_* - 1 (gh_relic.h)
};

#endif
