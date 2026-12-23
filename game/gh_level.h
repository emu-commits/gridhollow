// Gridhollow level builder: turns a grid of cells into a Doom map in memory.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.

#ifndef GH_LEVEL_H
#define GH_LEVEL_H

#define GH_MAP_MAX 56     // cells along one side, at most
#define GH_MAX_THINGS 400

// Asset ids (see gh_assets.def).
#define GH_WALL(n) TX_##n,
#define GH_FLAT(n)
enum {
    TX_NONE,
#include "gh_assets.def"
    NUM_TX
};
#undef GH_WALL
#undef GH_FLAT
#define GH_WALL(n)
#define GH_FLAT(n) FL_##n,
enum {
#include "gh_assets.def"
    NUM_FL
};
#undef GH_WALL
#undef GH_FLAT

enum { DOOR_NONE, DOOR_PLAIN, DOOR_BLUE, DOOR_YELLOW, DOOR_RED };

// What a cell is for in the game (not geometry).
enum { FEAT_NONE, FEAT_START, FEAT_EXIT, FEAT_HAZARD, FEAT_VAULT };

typedef struct
{
    unsigned char solid;     // rock: nothing can be here
    unsigned char door;      // DOOR_*: a door across the middle of the cell
    unsigned char light;     // 0..255
    unsigned char special;   // Doom sector special (light effects, damage floors)
    unsigned char wall;      // TX_*: texture of walls that face this cell
    unsigned char ff, cf;    // FL_*: floor and ceiling flats
    unsigned char feat;      // FEAT_*
    unsigned char room;      // generator's room number, 0 = corridor
    signed short floor, ceil;
} gh_cell_t;

typedef struct
{
    unsigned char x, y;      // cell
    short angle;             // degrees
    short type;              // Doom editor number
} gh_thing_t;

typedef struct
{
    int w, h;
    gh_cell_t c[GH_MAP_MAX][GH_MAP_MAX];   // [y][x], y grows north
    gh_thing_t things[GH_MAX_THINGS];
    int nthings;
    int door_tex, frame_tex, step_tex;     // TX_* used for doors, frames and steps
    int startx, starty, exitx, exity;
    int sky;                               // 1..3
} gh_map_t;

extern gh_map_t gh_map;      // the level being played (static part)

void GH_MapClear(int w, int h);
int GH_MapAddThing(int x, int y, int type, int angle);

// Build geometry, BSP, blockmap and things from gh_map. Returns 0 on failure.
int GH_BuildLumps(void);
unsigned int GH_LumpsHash(void);   // fingerprint of the built level, for saves
int GH_LumpCounts(int what);       // 0 lines, 1 sectors, 2 segs, 3 subsectors, 4 nodes

// Engine hook (engine/p_setup.c): point the ten map lumps after the marker at
// the built level.
void GH_PrepareLevel(int markerlump);

#endif
