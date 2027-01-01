// Gridhollow moons: the seven of a game, and the surfaces that are drawn anew each time.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.

#ifndef GH_MOON_H
#define GH_MOON_H

#include "gh_level.h"

// Saved (gh_run.look, a bit each in gh_run.been): new ones go at the end.
enum { MOON_OCHRE, MOON_PALE, MOON_CINDER, MOON_SALT, MOON_FEN, MOON_SCRAP, MOON_NIGHT, NUM_MOONS };

typedef struct
{
    // What the chart says of it.
    const char *name, *land, *lives, *known;
    int danger;                     // out of five, before the later moons add to it
    // Ground: three kinds of soil with the walls that match them, and rock.
    unsigned char soil[3], riser[3], rock, rocktop;
    unsigned char pool, poolrise, burns;    // FL_* of what lies in the hollows, its bank, and whether it hurts
    unsigned char dust;             // how a ship stirs it up: GH_SceneDust
    unsigned char light;            // of open ground in the sun
    // Between the clearings, by noise 0..255: below `pools` a pool, above `crags` rock, else ground.
    unsigned char pools, crags;
    unsigned char hills;            // how much the clearings differ in height, in units of 8
    // Under it.
    unsigned char cavewall, cavedeep, cavefloor, cavedeepfloor;
    const char *cave;               // its name
    // The sky: overhead and at the horizon, stars out of 100, the far ridge.
    unsigned char zenith[3], haze[3], stars, ridge, ridgetex;
    // From space: land, seas and how much of them (0..255); seas that glow.
    unsigned char globe, sea, seas, glows;
    // Who lives there: four packs of a leader and followers (editor numbers), from
    // the easy to the hard, and what guards the way down. And the survey's weapon.
    struct { short lead, pack; unsigned char n; } packs[4];
    short guard, weapon;
} gh_moon_t;

extern const gh_moon_t gh_moons[NUM_MOONS];

int GH_MoonOffer(int which);        // of the two moons the chart shows: MOON_*, or -1
int GH_MoonDanger(int look, int n); // 1..5 for the n-th moon of a game
void GH_MoonSurface(void);          // fills gh_map from gh_run
void GH_MoonExit(void);             // the same: where the ship stands that he leaves in (PLACE_EXIT)
// On the last moon, from the landing pad to that one: cells east and north, and how much higher.
enum { EXIT_OX = 13, EXIT_OY = 1, EXIT_UP = 48 };
extern int gh_moon_tries;           // surfaces drawn for the last one built, for tests
extern int gh_moon_why[8];          // and what was wrong with those thrown away (Draw, Works)

#endif
