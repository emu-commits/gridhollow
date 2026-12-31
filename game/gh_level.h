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

enum { DOOR_NONE, DOOR_PLAIN, DOOR_BLUE, DOOR_YELLOW, DOOR_RED,
       DOOR_SEALED };      // a slab nobody can open: the game does (GH_OpenSeal)

// What a cell is for in the game (not geometry).
enum { FEAT_NONE, FEAT_START, FEAT_EXIT, FEAT_HAZARD, FEAT_BOSS,
       FEAT_GATE,          // leads to another place, see gh_gate_t
       FEAT_CAMP,          // by a fire that somebody lit (GH_CheckExit)
       FEAT_BRINK,         // before the way down past the beacon
       FEAT_LAMP,          // the last beacon: he lights it by hand
       FEAT_SIGNON, FEAT_ON, FEAT_SIGNHOME, FEAT_HOME };   // and the two ways from there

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
    // Open-air levels only (gh_map.outdoor); zero everywhere else.
    unsigned char side;      // TX_*: this cell's own faces, where it stands above a neighbour
    unsigned char riser;     // TX_*: the same for steps of 24 units or less
    unsigned char rail;      // TX_*: see-through railing where the ground drops away; stops a fall
    unsigned char land;      // LAND_*
    unsigned char peak;      // a boulder: this much higher in the middle
    unsigned char stands;    // something this high stands here (a sprite): it casts a shadow
} gh_cell_t;

// How an open-air cell is shaped.
enum
{
    LAND_BUILT,              // square and level: floors, walls, hulls
    LAND_GROUND,             // walkable ground: slopes in small steps, rounded corners
    LAND_CRAG,               // rock nobody walks on: rounded corners at any height
    LAND_ROUND               // built, with its corners cut off: tanks, domes
};

typedef struct
{
    unsigned char x, y;      // cell
    short angle;             // degrees
    short type;              // Doom editor number
} gh_thing_t;

// A way from this place to another one (gh_place.c). Gate n of a place always leads to
// the same gate of the other: walk into (x, y) and you stand at that gate's (ax, ay).
typedef struct
{
    unsigned char x, y;      // the cell that takes you
    unsigned char place;     // PLACE_* it leads to
    unsigned char gate;      // which of that place's gates
    unsigned char ax, ay;    // where you come out here
    short angle;             // and which way you face then
    unsigned char hatch;     // 1: shut from this side until someone has come out of it
} gh_gate_t;
#define GH_MAX_GATES 8

#define SKY_OUTDOOR 4
#define SKY_MADE 5          // worked out when the level is built (gh_sky.c)
#define SKY_SPACE 6         // the same, from the ship

typedef struct
{
    int w, h;
    gh_cell_t c[GH_MAP_MAX][GH_MAP_MAX];   // [y][x], y grows north
    gh_thing_t things[GH_MAX_THINGS];
    int nthings;
    int door_tex, frame_tex, step_tex;     // TX_* used for doors, frames and steps
    int startx, starty, exitx, exity;
    int sky;                               // 1..3, SKY_*
    int outdoor;                           // shape and light the ground (see gh_level.c)
    int rough;                             // a cave: sloping ground, and corners of rock cut off
    gh_gate_t gates[GH_MAX_GATES];
    int ngates;
} gh_map_t;

extern gh_map_t gh_map;      // the level being played (static part)

void GH_MapClear(int w, int h);
int GH_MapAddThing(int x, int y, int type, int angle);

// Build geometry, BSP, blockmap and things from gh_map. Returns 0 on failure.
int GH_BuildLumps(void);
const char *GH_FlatName(int id);  // FL_*
const char *GH_WallName(int id);  // TX_*, as the engine knows it
unsigned int GH_LumpsHash(void);   // fingerprint of the built level, for saves
int GH_LumpCounts(int what);       // 0 lines, 1 sectors, 2 segs, 3 subsectors, 4 nodes

// Engine hook (engine/p_setup.c): point the ten map lumps after the marker at
// the built level.
void GH_PrepareLevel(int markerlump);

#endif
