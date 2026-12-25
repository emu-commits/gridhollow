// Gridhollow: the crater cave, under the mesa of Ochre Reach.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// How it works
// - Five rooms, bottom to top: the mouth, where the way splits; the sump in the west
//   (open, things that throw) and the squeeze in the east (tight, things that bite);
//   the hall where both ways meet; and the vault with its three relics. No keys, no
//   dead ends: every step leads on, and the far door comes out on the mesa.
// - The drawing below says what is open. Rooms have a height each and the ground
//   between them slopes from one to the next (Slopes). The roof is higher the further
//   a cell is from the rock, and light falls off with the walk from each fire.
// - gh_level.c spreads the slopes over small steps and takes the edges off the rock
//   (gh_map.rough). The vault is cut, not grown: square, level, and its floor a grid.

#include <string.h>

#include "gh_gen.h"
#include "gh_level.h"
#include "gh_place.h"
#include "gh_relic.h"

#include "i_system.h"

#define W 44
#define H 48

// # rock   . rough ground   , rubble   ~ burning slime   = cut floor   o cut pillar
// 1 2 3 plinths   S sealed slab   X the way out   E the way in   F brazier   i j dripstone
static const char *const s_rows[H] = {
    "############################################",  // 47
    "############################################",
    "##################1##2##3###################",  // 45
    "################F=========F#################",
    "################===========#################",  // 43
    "################===========S====X###########",
    "################==o=====o==#################",
    "################===========#################",
    "################===========#################",  // 39
    "################F=o=====o=F#################",
    "####################===#####################",  // 37
    "####################===#####################",
    "############.,..###F...F###..,..############",  // 35
    "##########........................##########",
    "#########...i......................#########",  // 33
    "########......##..........##........########",
    "########......##..F....F..##...i....########",  // 31
    "#########..........................#########",
    "#########....j.....,,.........#....#########",  // 29
    "########......##..........##........########",
    "########......##.....i....##.......#########",  // 27
    "########.....................,....##########",
    "#######....#####...####...######...#########",  // 25
    "#######...########################...#######",
    "######...##########################..#######",  // 23
    "####.....F,...####################...#######",
    "###...j........###########F...####..########",  // 21
    "###...~~~~~.....########........#...########",
    "###..~~~~~~~~...#######..,..##......########",  // 19
    "####.~~..,~~~~..#######....####.....########",
    "####.~~....~~~..########..######...#########",  // 17
    "###..~~~...~~~F.########..########.#########",
    "###...~~~~~~~..#########...#######..########",  // 15
    "####F..~~~~~...##########...####...F########",
    "######.........###########..........########",  // 13
    "#####........,.############...j....#########",
    "########......##############......##########",  // 11
    "##########.....#############.....###########",
    "###########.....###..#####.....#############",  // 9
    "############.....#......#.....##############",
    "#############..................#############",  // 7
    "################.......,...j################",
    "#################.........##################",  // 5
    "##################F....,.###################",
    "###################.....####################",  // 3
    "#####################.######################",
    "#####################E######################",  // 1
    "############################################",
};

static signed char s_lie[H][W];     // height / 8, 99 = not settled yet
static unsigned char s_fixed[H][W];

static char Drawn(int x, int y) { return s_rows[H - 1 - y][x]; }
static int Open(int x, int y) { return x > 0 && y > 0 && x < W - 1 && y < H - 1 && Drawn(x, y) != '#' && Drawn(x, y) != 'o'; }

static int Rnd(int x, int y, int salt, int n)
{
    unsigned int h = x * 374761393u + y * 668265263u + salt * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (int)((h ^ (h >> 16)) % (unsigned)n);
}

// Steps from the nearest of the given cells, over open ground; 99 where none leads.
static void Walk(short d[H][W])
{
    int x, y, again = 1;
    while (again)
        for (again = 0, y = 1; y < H - 1; y++)
            for (x = 1; x < W - 1; x++)
            {
                int best = d[y][x];
                if (!Open(x, y))
                    continue;
                if (d[y][x - 1] + 1 < best) best = d[y][x - 1] + 1;
                if (d[y][x + 1] + 1 < best) best = d[y][x + 1] + 1;
                if (d[y - 1][x] + 1 < best) best = d[y - 1][x] + 1;
                if (d[y + 1][x] + 1 < best) best = d[y + 1][x] + 1;
                if (best < d[y][x])
                {
                    d[y][x] = best;
                    again = 1;
                }
            }
}

// How deep each room lies, in units of 8. What is in none of them slopes between.
static const struct { unsigned char x0, y0, x1, y1; signed char h; } s_rooms[] = {
    { 18, 1, 24, 4, 0 },                                        // the mouth
    { 3, 13, 15, 21, -9 },                                      // the sump
    { 23, 18, 31, 21, -4 }, { 28, 10, 34, 12, -5 },             // the squeeze
    { 8, 27, 35, 34, -16 },                                     // the hall
    { 1, 36, 42, 46, -19 },                                     // the vault
};

static void Slopes(void)
{
    static short h[H][W];           // 64ths of a height, to creep towards the middle
    int x, y, pass;
    unsigned i;
    memset(s_fixed, 0, sizeof(s_fixed));
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++)
        {
            h[y][x] = -8 * 64;
            for (i = 0; i < sizeof(s_rooms) / sizeof(s_rooms[0]); i++)
                if (x >= s_rooms[i].x0 && x <= s_rooms[i].x1 && y >= s_rooms[i].y0 && y <= s_rooms[i].y1)
                {
                    h[y][x] = s_rooms[i].h * 64;
                    s_fixed[y][x] = 1;
                }
        }
    for (pass = 0; pass < 400; pass++)
        for (y = 1; y < H - 1; y++)
            for (x = 1; x < W - 1; x++)
            {
                int sum = 0, n = 0;
                if (!Open(x, y) || s_fixed[y][x])
                    continue;
                if (Open(x - 1, y)) sum += h[y][x - 1], n++;
                if (Open(x + 1, y)) sum += h[y][x + 1], n++;
                if (Open(x, y - 1)) sum += h[y - 1][x], n++;
                if (Open(x, y + 1)) sum += h[y + 1][x], n++;
                if (n)
                    h[y][x] = sum / n;
            }
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++)
        {
            int v = h[y][x] - 32;   // whole heights, rounded down below zero too
            s_lie[y][x] = (v >= 0 ? v : v - 63) / 64 + 1;
        }
}

void GH_CraterCave(void)
{
    static short fire[H][W], rock[H][W];
    static const short beasts[][4] = {      // x, y, editor number, angle
        // The mouth: two that were asleep by the split.
        { 14, 8, GH_RATMAN, 0 }, { 28, 8, GH_RATMAN, 180 },
        // The sump: they throw, over slime that burns.
        { 13, 19, GH_SERPENT, 270 }, { 4, 20, GH_SERPENT, 270 }, { 9, 17, GH_IMP, 270 }, { 10, 22, GH_IMP, 270 },
        // The squeeze: a pack in the bends, and the one behind it.
        { 29, 12, GH_RATMAN, 270 }, { 26, 14, GH_RATMAN, 270 }, { 34, 15, GH_RATMAN, 270 }, { 28, 20, GH_FIEND, 270 }, { 33, 19, GH_RATMAN, 180 },
        // The hall.
        { 13, 31, GH_ORC, 270 }, { 30, 32, GH_ORC, 270 }, { 21, 33, GH_DEMON, 270 }, { 17, 34, GH_WRAITH, 270 }, { 26, 34, GH_WRAITH, 270 },
    };
    static const short finds[][3] = {
        { 23, 5, 2011 }, { 18, 7, GH_CRYSTAL }, { 26, 7, 2007 },
        { 7, 12, 2011 }, { 9, 18, GH_SKULLSTAFF }, { 4, 16, GH_CRYSTAL }, { 14, 21, GH_BOLTS }, { 7, 24, 2012 }, { 8, 17, 2014 },
        { 32, 13, 2008 }, { 25, 20, 2018 }, { 24, 18, GH_CRYSTAL }, { 35, 21, 2007 }, { 35, 24, 2012 }, { 31, 11, 2014 },
        { 10, 28, GH_CRYSTAL }, { 32, 28, GH_BOLTS }, { 21, 28, 2048 }, { 33, 33, 2014 }, { 11, 33, 2014 },
        { 21, 40, 5 },                      // the outpost's key, in the middle of the vault
        { 19, 39, 2012 }, { 23, 39, GH_CRYSTAL }, { 30, 42, 2014 },
    };
    static const short decor[][3] = {
        { 24, 4, 9122 }, { 7, 22, 9122 }, { 20, 36, 9122 }, { 12, 21, 9111 }, { 33, 17, 9111 }, { 29, 27, 9111 },
    };
    int x, y, i;

    GH_MapClear(W, H);
    gh_map.rough = 1;
    gh_map.sky = 1;
    gh_map.door_tex = TX_MARBFAC4;
    gh_map.frame_tex = TX_STONE2;
    gh_map.step_tex = TX_GHROUGH;
    Slopes();

    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++)
        {
            char ch = Drawn(x, y);
            fire[y][x] = ch == 'F' || ch == 'E' ? 0 : ch == '~' ? 4 : ch == 'X' ? 1 : ch >= '1' && ch <= '3' ? 2 : 99;
            rock[y][x] = Open(x, y) ? 99 : 0;
        }
    Walk(fire);
    Walk(rock);

    for (y = 1; y < H - 1; y++)
        for (x = 1; x < W - 1; x++)
        {
            gh_cell_t *c = &gh_map.c[y][x];
            char ch = Drawn(x, y);
            int cut = y >= 36, up = rock[y][x] > 3 ? 3 : rock[y][x];
            int light = 240 - 10 * fire[y][x], least = cut ? 144 : 168;
            if (!Open(x, y))
            {
                if (ch == 'o')
                    c->wall = TX_STONE3;
                continue;
            }
            c->solid = 0;
            c->land = cut ? LAND_BUILT : LAND_GROUND;
            c->floor = s_lie[y][x] * 8;
            c->ceil = c->floor + (cut ? 128 : 88 + up * 16 + Rnd(x, y, 1, 3) * 8);
            c->light = light < least ? least : light;
            c->room = cut ? 5 : y < 10 ? 1 : y > 25 ? 4 : x < 22 ? 2 : 3;
            if (cut)
            {
                c->wall = TX_STONE2;
                c->ff = FL_FLOOR4_8;
                c->cf = FL_CEIL5_1;
                c->side = c->riser = TX_STONE2;
                if (x < 16 || x > 26)       // the way out: a passage somebody dug
                {
                    c->wall = TX_A_DROCK2;
                    c->ff = FL_RROCK17;
                    c->cf = FL_RROCK03;
                    c->ceil = c->floor + 88;
                }
            }
            else
            {
                int deep = c->floor < -60 + Rnd(x, y, 2, 3) * 8;
                c->wall = deep ? TX_A_DROCK2 : TX_STONE6;
                c->ff = deep ? FL_MFLR8_4 : FL_RROCK16;
                c->cf = deep ? FL_RROCK03 : FL_RROCK17;
                c->side = c->riser = deep ? TX_ASHWALL2 : TX_GHROUGH;
                if (ch == ',')
                    c->ff = FL_RROCK17;
            }
            switch (ch)
            {
                case '~':
                    c->ff = FL_NUKAGE1;
                    c->floor -= 8;
                    c->land = LAND_BUILT;
                    c->feat = FEAT_HAZARD;
                    c->light = c->light < 208 ? 208 : c->light;
                    break;
                case '1': case '2': case '3':
                    c->floor += 16;
                    c->ff = FL_AQF057;
                    c->light = 255;
                    GH_MapAddThing(x, y, GH_RELICS + 3 * RL_MOVE + (ch - '1'), 270);
                    break;
                case 'S': c->door = DOOR_SEALED; break;
                case 'X': c->feat = FEAT_GATE; c->ff = FL_STEP2; c->light = 240; break;
                case 'E': c->feat = FEAT_GATE; c->light = 224; break;
                case 'F': GH_MapAddThing(x, y, GH_BRAZIER, 0); break;
                case 'i': GH_MapAddThing(x, y, GH_DRIPSTONE, 0); break;
                case 'j': GH_MapAddThing(x, y, GH_DRIPSTONE2, 0); break;
            }
        }

    gh_map.gates[0] = (gh_gate_t){ 21, 1, PLACE_SURFACE, 0, 21, 3, 90, 0 };
    gh_map.gates[1] = (gh_gate_t){ 32, 42, PLACE_SURFACE, 1, 29, 42, 180, 0 };
    gh_map.ngates = 2;
    gh_map.startx = 21;
    gh_map.starty = 3;
    gh_map.exitx = 32;
    gh_map.exity = 42;
    GH_MapAddThing(21, 3, 1, 90);
    for (i = 0; i < (int)(sizeof(beasts) / sizeof(beasts[0])); i++)
        GH_MapAddThing(beasts[i][0], beasts[i][1], beasts[i][2], beasts[i][3]);
    for (i = 0; i < (int)(sizeof(finds) / sizeof(finds[0])); i++)
        GH_MapAddThing(finds[i][0], finds[i][1], finds[i][2], 0);
    for (i = 0; i < (int)(sizeof(decor) / sizeof(decor[0])); i++)
        GH_MapAddThing(decor[i][0], decor[i][1], decor[i][2], 0);
    for (i = 0; i < gh_map.nthings; i++)
        if (!Open(gh_map.things[i].x, gh_map.things[i].y))
            I_Error("GH_CraterCave: thing %d is in the rock (%d,%d)", i, gh_map.things[i].x, gh_map.things[i].y);
}
