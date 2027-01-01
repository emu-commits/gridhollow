// Gridhollow caves: the crater cave under Ochre Reach, one for every other moon, and what
// lies under the deep vaults.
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
// - The crater cave is drawn by hand. For the other moons the game makes such a drawing
//   itself (Dig): the same five rooms, one way wide and one narrow, every time with
//   other walls, pools, pillars and beasts. It is walked through before it counts.
// - After a death in one that he has not been through, it is another one: the crater cave
//   the other way round, the others dug anew (gh_run.dug). If he had its relic already,
//   the plinths are bare then and the slab is up (gh_run.bare).
// - Under a deep vault there is one more, darker and worse, with three relics and a beacon
//   of its own at the end, and no way back (GH_DeepCave).

#include <stdlib.h>
#include <string.h>

#include "gh_gen.h"
#include "gh_level.h"
#include "gh_moon.h"
#include "gh_place.h"
#include "gh_relic.h"
#include "gh_rpg.h"

#include "i_system.h"

#define W 44
#define H 48

// # rock   . rough ground   , rubble   ~ burning slime   = cut floor   o cut pillar
// 1 2 3 plinths   S sealed slab   X the way out   E the way in   F brazier   i j dripstone
static const char *const s_crater[H] = {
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

static char s_drawn[H][W];          // from the bottom row up

static char Drawn(int x, int y) { return s_drawn[y][x]; }
static int s_plinths = 1;            // 0: he has had what lay there
static int s_deep;                   // under a vault: the way out is a beacon

static int Open(int x, int y) { return x > 0 && y > 0 && x < W - 1 && y < H - 1 && Drawn(x, y) != '#' && Drawn(x, y) != 'o'; }

static int Rnd(int x, int y, int salt, int n)
{
    unsigned int h = x * 374761393u + y * 668265263u + salt * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (int)((h ^ (h >> 16)) % (unsigned)n);
}

// Something solid stands there.
static int Stands(int x, int y) { return Drawn(x, y) == 'F' || Drawn(x, y) == 'i' || Drawn(x, y) == 'j'; }

// Steps from the nearest of the given cells, over open ground; 99 where none leads.
// feet: 1 = round what stands in the way, not through it; 2 = and round the pools too.
static void Walk(short d[H][W], int feet)
{
    int x, y, again = 1;
    while (again)
        for (again = 0, y = 1; y < H - 1; y++)
            for (x = 1; x < W - 1; x++)
            {
                int best = d[y][x];
                if (!Open(x, y) || (feet && Stands(x, y)) || (feet == 2 && Drawn(x, y) == '~'))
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
typedef struct { unsigned char x0, y0, x1, y1; signed char h; } room_t;
static const room_t s_craterrooms[] = {
    { 18, 1, 24, 4, 0 },                                        // the mouth
    { 3, 13, 15, 21, -9 },                                      // the sump
    { 23, 18, 31, 21, -4 }, { 28, 10, 34, 12, -5 },             // the squeeze
    { 8, 27, 35, 34, -16 },                                     // the hall
    { 1, 36, 42, 46, -19 },                                     // the vault
};

static void Slopes(const room_t *rooms, int nrooms)
{
    static short h[H][W];           // 64ths of a height, to creep towards the middle
    int x, y, pass;
    int i;
    memset(s_fixed, 0, sizeof(s_fixed));
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++)
        {
            h[y][x] = -8 * 64;
            for (i = 0; i < nrooms; i++)
                if (x >= rooms[i].x0 && x <= rooms[i].x1 && y >= rooms[i].y0 && y <= rooms[i].y1)
                {
                    h[y][x] = rooms[i].h * 64;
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

// What a cave is made of, near the way in and deep down.
typedef struct
{
    unsigned char wall[2], floor[2], roof[2], step[2], side[2];   // side: where the roof comes down
    unsigned char rubble, pool, burns;
    unsigned char dim;              // darkest it gets
} stuff_t;

static void Build(const stuff_t *m, const room_t *rooms, int nrooms)
{
    static short fire[H][W], rock[H][W];
    int x, y;

    GH_MapClear(W, H);
    gh_map.rough = 1;
    gh_map.sky = 1;
    gh_map.door_tex = TX_MARBFAC4;
    gh_map.frame_tex = TX_STONE2;
    gh_map.step_tex = m->step[0];
    Slopes(rooms, nrooms);

    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++)
        {
            char ch = Drawn(x, y);
            fire[y][x] = ch == 'F' || ch == 'E' ? 0 : ch == '~' ? 4 : ch == 'X' ? 1 : ch >= '1' && ch <= '3' ? 2 : 99;
            rock[y][x] = Open(x, y) ? 99 : 0;
        }
    Walk(fire, 0);
    Walk(rock, 0);

    for (y = 1; y < H - 1; y++)
        for (x = 1; x < W - 1; x++)
        {
            gh_cell_t *c = &gh_map.c[y][x];
            char ch = Drawn(x, y);
            int cut = y >= 36, up = rock[y][x] > 3 ? 3 : rock[y][x];
            int light = 240 - 10 * fire[y][x], least = cut ? 144 : m->dim;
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
                if (ch == 'X' || ch == 'S' || x < 16 || x > 27)     // the way out: a passage somebody dug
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
                c->wall = m->wall[deep];
                c->ff = m->floor[deep];
                c->cf = m->roof[deep];
                c->side = m->side[deep];
                c->riser = m->step[deep];
                if (ch == ',')
                    c->ff = m->rubble;
            }
            switch (ch)
            {
                case '~':
                    c->ff = m->pool;
                    c->floor -= 8;
                    c->land = LAND_BUILT;
                    if (m->burns)
                    {
                        c->feat = FEAT_HAZARD;
                        c->light = c->light < 208 ? 208 : c->light;
                    }
                    break;
                case '1': case '2': case '3':
                    c->floor += 16;
                    c->ff = FL_AQF057;
                    c->light = 255;
                    if (s_plinths)
                        GH_MapAddThing(x, y, GH_RELICS + GH_RelicOffered(ch - '1'), 270);
                    break;
                case 'S': c->door = s_plinths ? DOOR_SEALED : DOOR_NONE; break;
                case 'X':
                    c->feat = FEAT_GATE;
                    c->ff = s_deep ? FL_GATE1 : FL_STEP2;
                    c->light = s_deep ? 255 : 240;
                    c->special = s_deep ? 8 : 0;
                    break;
                case 'E': c->feat = s_deep ? FEAT_NONE : FEAT_GATE; c->light = 224; break;
                case 'F': GH_MapAddThing(x, y, GH_BRAZIER, 0); break;
                case 'i': GH_MapAddThing(x, y, GH_DRIPSTONE, 0); break;
                case 'j': GH_MapAddThing(x, y, GH_DRIPSTONE2, 0); break;
            }
        }
}

void GH_CraterCave(void)
{
    static const stuff_t stuff = {
        { TX_STONE6, TX_A_DROCK2 }, { FL_RROCK16, FL_MFLR8_4 }, { FL_RROCK17, FL_RROCK03 }, { TX_GHROUGH, TX_ASHWALL2 },
        { TX_GHROUGH, TX_ASHWALL2 },
        FL_RROCK17, FL_NUKAGE1, 1, 168,
    };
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
    room_t rooms[sizeof(s_craterrooms) / sizeof(s_craterrooms[0])];
    const int nrooms = sizeof(rooms) / sizeof(rooms[0]);
    int x, y, i, turned = gh_run.dug & 1;       // the other way round

#define AT(x) (turned ? W - 1 - (x) : (x))
    s_plinths = !(gh_run.bare & BARE_CAVE);
    s_deep = 0;
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++)
            s_drawn[y][AT(x)] = s_crater[H - 1 - y][x];
    for (i = 0; i < nrooms; i++)
    {
        rooms[i] = s_craterrooms[i];
        if (turned)
        {
            rooms[i].x0 = AT(s_craterrooms[i].x1);
            rooms[i].x1 = AT(s_craterrooms[i].x0);
        }
    }
    Build(&stuff, rooms, nrooms);

    gh_map.gates[0] = (gh_gate_t){ AT(21), 1, PLACE_SURFACE, 0, AT(21), 3, 90, 0 };
    gh_map.gates[1] = (gh_gate_t){ AT(32), 42, PLACE_SURFACE, 1, AT(29), 42, turned ? 0 : 180, 0 };
    gh_map.ngates = 2;
    gh_map.startx = AT(21);
    gh_map.starty = 3;
    gh_map.exitx = AT(32);
    gh_map.exity = 42;
    GH_MapAddThing(AT(21), 3, 1, 90);
    for (i = 0; i < (int)(sizeof(beasts) / sizeof(beasts[0])); i++)
        GH_MapAddThing(AT(beasts[i][0]), beasts[i][1], beasts[i][2], beasts[i][3]);
    for (i = 0; i < (int)(sizeof(finds) / sizeof(finds[0])); i++)
        GH_MapAddThing(AT(finds[i][0]), finds[i][1], finds[i][2], 0);
    for (i = 0; i < (int)(sizeof(decor) / sizeof(decor[0])); i++)
        GH_MapAddThing(AT(decor[i][0]), decor[i][1], decor[i][2], 0);
#undef AT
    for (i = 0; i < gh_map.nthings; i++)
        if (!Open(gh_map.things[i].x, gh_map.things[i].y))
            I_Error("GH_CraterCave: thing %d is in the rock (%d,%d)", i, gh_map.things[i].x, gh_map.things[i].y);
}

// ---------------------------------------------------------------------------
// The other moons

static unsigned int s_r;
static int R(int n)
{
    s_r ^= s_r << 13; s_r ^= s_r >> 17; s_r ^= s_r << 5;
    return n > 0 ? (int)((s_r >> 7) % (unsigned)n) : 0;
}

#define VAULT 36                    // the vault and the way to it begin in this row
#define MID 21

// The vault is cut to one of a few plans, always by the same hand. From the top.
static const char *const s_vaults[3][11] = {
    {
        "##################1##2##3###################",
        "################F=========F#################",
        "################===========#################",
        "################===========S====X###########",
        "################==o=====o==#################",
        "################===========#################",
        "################===========#################",
        "################F=o=====o=F#################",
        "####################===#####################",
        "####################===#####################",
        "",
    }, {
        "##################1##2##3###################",
        "################===========#################",
        "################=o==F=F==o=#################",
        "################===========S====X###########",
        "################=o=======o=#################",
        "################===========#################",
        "################=o=======o=#################",
        "################F=========F#################",
        "################===========#################",
        "####################===#####################",
        "",
    }, {
        "##################1##2##3###################",
        "#################=========##################",
        "################F=========F#################",
        "################===========S====X###########",
        "################===#===#===#################",
        "################===#===#===#################",
        "################===========#################",
        "#################F=======F##################",
        "###################=====####################",
        "####################===#####################",
        "",
    },
};

static void Hole(float cx, float cy, float r)
{
    int x, y;
    for (y = 1; y < VAULT; y++)
        for (x = 2; x < W - 3; x++)
        {
            float dx = x - cx, dy = y - cy, ragged = r + (Rnd(x, y, s_r & 1023, 100) - 50) * 0.010f;
            if (dx * dx + dy * dy <= ragged * ragged)
                s_drawn[y][x] = '.';
        }
}

// A winding way from one spot to another, a few cells wide.
static void Tunnel(float x, float y, float tx, float ty, float r)
{
    int n = 0;
    while ((tx - x) * (tx - x) + (ty - y) * (ty - y) > 1 && n++ < 80)
    {
        float dx = tx - x, dy = ty - y, d = dx > 0 ? dx : -dx, e = dy > 0 ? dy : -dy;
        float most = d > e ? d : e;
        x += dx / most * 0.8f + (R(100) - 50) * 0.012f;
        y += dy / most * 0.8f + (R(100) - 50) * 0.012f;
        Hole(x, y, r);
    }
}

static int s_wide[2], s_tight[5][2];        // the middle of the wide room; the bends of the narrow way
static int s_all;                           // the hall is this far to either side of the middle

static void Dig(const gh_moon_t *m)
{
    static short rock[H][W];
    static const signed char bend[5] = { 9, 13, 17, 21, 25 };
    int x, y, i, k, side = R(2) ? 1 : -1, plan = R(3), pillars = 3 + R(4);
    memset(s_drawn, '#', sizeof(s_drawn));

    Hole(MID, 4, 3.2f);                     // the mouth
    Tunnel(MID, 5, MID, 8, 1.5f);
    // One way is wide: a room of three or four holes, with a pool in it if this moon has any.
    s_wide[0] = MID - side * (11 + R(3));
    s_wide[1] = 16 + R(3);
    Tunnel(MID, 7, s_wide[0] + side * 2, s_wide[1] - 6, 1.6f);
    Hole(s_wide[0], s_wide[1], 4.6f);
    for (i = 0; i < 3; i++)
    {
        int hx = s_wide[0] + R(7) - 3;      // one roll at a time: compilers differ on which of a call's arguments comes first
        int hy = s_wide[1] + R(9) - 4;
        Hole(hx, hy, 3 + R(16) * 0.1f);
    }
    Tunnel(s_wide[0], s_wide[1] + 3, s_wide[0] + side * (R(4) - 1), 28, 1.7f);
    // The other is narrow and full of bends.
    for (i = 0; i < 5; i++)
    {
        s_tight[i][0] = MID + side * (9 + (i & 1 ? 4 : -1) + R(4));
        s_tight[i][1] = bend[i] + R(2);
        Tunnel(i ? s_tight[i - 1][0] : MID, i ? s_tight[i - 1][1] : 7, s_tight[i][0], s_tight[i][1], 1.15f);
        Hole(s_tight[i][0], s_tight[i][1], 1.6f + R(8) * 0.1f);
    }
    Tunnel(s_tight[4][0], s_tight[4][1], MID + side * 9, 30, 1.4f);
    // They meet in the hall.
    s_all = 9 + R(4);
    for (x = MID - s_all; x <= MID + s_all; x += 3)
    {
        float hy = 30.5f + (R(20) - 10) * 0.1f;
        Hole(x, hy, 3 + R(10) * 0.1f);
    }
    Hole(MID, 32, 3.4f);

    // The rock takes some of it back: pillars where there is room to walk round them.
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++)
            rock[y][x] = Open(x, y) ? 99 : 0;
    Walk(rock, 0);
    for (k = 0; k < 200 && pillars > 0; k++)
    {
        int px = 6 + R(W - 13), py = 12 + R(20), pw = 1 + R(2), ph = 1 + R(2), ok = 1;
        for (y = py - 2; y <= py + ph + 1; y++)
            for (x = px - 2; x <= px + pw + 1; x++)
                if (!Open(x, y) || (x >= MID - 2 && x <= MID + 2 && y >= 30))
                    ok = 0;
        if (!ok)
            continue;
        for (y = py; y < py + ph; y++)
            for (x = px; x < px + pw; x++)
                s_drawn[y][x] = '#';
        pillars--;
    }
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++)
            rock[y][x] = Open(x, y) ? 99 : 0;
    Walk(rock, 0);
    for (y = 2; y < VAULT; y++)
        for (x = 2; x < W - 2; x++)
        {
            int dx = x - s_wide[0], dy = y - s_wide[1];
            if (s_drawn[y][x] != '.')
                continue;
            if (Rnd(x, y, 5, 14) == 0)
                s_drawn[y][x] = ',';
            // The pool keeps clear of the walls, so there is always a dry way round it.
            if ((m->pools || gh_run.look == MOON_SCRAP) && rock[y][x] >= 3 && dx * dx + dy * dy < 40)
                s_drawn[y][x] = '~';
        }

    // Fires: by the rock, and never near another.
    for (k = 0, i = 0; k < 900 && i < 9; k++)
    {
        int ok = 1;
        x = 3 + R(W - 7);
        y = k < 60 ? 3 + R(3) : 9 + R(26);
        if (s_drawn[y][x] != '.' || rock[y][x] != 1 || Open(x - 1, y) + Open(x + 1, y) + Open(x, y - 1) + Open(x, y + 1) != 3)
            continue;
        // Nor in a neck: all round it, but for the rock at its back, is free.
        for (int j = 0, n = 0; j < 9; j++)
        {
            n += Open(x + j % 3 - 1, y + j / 3 - 1);
            if (j == 8 && n < 6)
                ok = 0;
        }
        for (int yy = 0; yy < VAULT && ok; yy++)
            for (int xx = 0; xx < W; xx++)
                if (s_drawn[yy][xx] == 'F' && (xx - x) * (xx - x) + (yy - y) * (yy - y) < 49)
                    ok = 0;
        if (ok)
        {
            s_drawn[y][x] = 'F';
            i++;
        }
    }
    for (k = 0, i = 0; k < 300 && i < 6; k++)
    {
        x = 4 + R(W - 9);
        y = 9 + R(25);
        if (s_drawn[y][x] == '.' && rock[y][x] >= 2 && Open(x - 1, y - 1) && Open(x + 1, y - 1) && Open(x - 1, y + 1) && Open(x + 1, y + 1)
         && (x < MID - 2 || x > MID + 2))
        {
            s_drawn[y][x] = R(2) ? 'i' : 'j';
            i++;
        }
    }

    // The vault, and the way in.
    for (y = 0; y < 10; y++)
        memcpy(s_drawn[VAULT + y], s_vaults[plan][9 - y], W);
    for (x = 0; x < W; x++)
        s_drawn[0][x] = s_drawn[1][x] = s_drawn[46][x] = s_drawn[47][x] = '#';
    s_drawn[1][MID] = 'E';
    s_drawn[2][MID] = '.';
}

static int Spot(int cx, int cy, int reach, int *fx, int *fy)
{
    int t, i;
    for (t = 0; t < 80; t++)
    {
        int x = cx + R(2 * reach + 1) - reach, y = cy + R(2 * reach + 1) - reach, ok = 1;
        if (!Open(x, y) || y >= VAULT || y < 7 || (s_drawn[y][x] != '.' && s_drawn[y][x] != ','))
            continue;
        for (i = 0; i < gh_map.nthings; i++)
            if (gh_map.things[i].x == x && gh_map.things[i].y == y)
                ok = 0;
        if (!ok)
            continue;
        *fx = x; *fy = y;
        return 1;
    }
    return 0;
}

static void Put(int cx, int cy, int reach, int type)
{
    int x, y;
    if (Spot(cx, cy, reach, &x, &y))
        GH_MapAddThing(x, y, type, type < 3100 || type >= 9000 ? 270 : 0);
}

// Every open cell can be walked to, without a burn, and nothing is too steep.
static int Whole(int burns)
{
    static short d[H][W];
    int x, y;
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++)
            d[y][x] = 9999;
    d[2][MID] = 0;
    Walk(d, burns ? 2 : 1);
    for (y = 1; y < H - 1; y++)
        for (x = 1; x < W - 1; x++)
        {
            if (!Open(x, y) || Stands(x, y) || (burns && Drawn(x, y) == '~'))
                continue;
            if (d[y][x] >= 9999)
                return 0;
            if (y < VAULT + 6 && ((Open(x + 1, y) && abs(gh_map.c[y][x].floor - gh_map.c[y][x + 1].floor) > 24)
                               || (Open(x, y + 1) && abs(gh_map.c[y][x].floor - gh_map.c[y + 1][x].floor) > 24)))
                return 0;
        }
    return d[VAULT][MID] < 9999;
}

static int SoilOf(const gh_moon_t *m, int flat)
{
    int i;
    for (i = 0; i < 3; i++)
        if (m->soil[i] == flat)
            return m->riser[i];
    return flat == FL_MFLR8_4 ? TX_GHCOAL : flat == FL_RROCK16 ? TX_GHROUGH : m->riser[0];
}

int gh_cave_tries;

static void DigUntil(const gh_moon_t *m, const stuff_t *stuff, unsigned int seed)
{
    for (gh_cave_tries = 1; gh_cave_tries < 200; gh_cave_tries++)
    {
        room_t rooms[4] = {
            { 18, 1, 24, 6, 0 }, { 0, 0, 0, 0, 0 }, { 6, 28, 36, 34, 0 }, { 1, VAULT, 42, 46, 0 },
        };
        s_r = seed + gh_cave_tries * 7919u;
        if (s_r == 0)
            s_r = 1;
        R(2); R(2);
        Dig(m);
        rooms[1] = (room_t){ s_wide[0] - 4, s_wide[1] - 4, s_wide[0] + 4, s_wide[1] + 4, -7 - R(3) };
        rooms[2].h = -14 - R(4);
        rooms[3].h = rooms[2].h - 3;
        Build(stuff, rooms, 4);
        if (Whole(m->burns))
            break;
    }
    if (gh_cave_tries >= 200)
        I_Error("DigUntil: no cave for seed %u, moon %d, place %d", gh_run.seed, gh_run.look, gh_run.place);
    gh_map.startx = MID;
    gh_map.starty = 3;
    gh_map.exitx = 32;
    gh_map.exity = 42;
    GH_MapAddThing(MID, 3, 1, 90);
}

static const short s_ammo[] = { 2007, 2008, 2048, GH_BOLTS, GH_CRYSTAL, GH_CRYSTAL };
static const short s_prize[] = { 2018, 2013, 2023, 2022, 2019, 2024 };

void GH_MoonCave(void)
{
    const gh_moon_t *m = &gh_moons[gh_run.look];
    stuff_t stuff = {
        { m->cavewall, m->cavedeep }, { m->cavefloor, m->cavedeepfloor }, { m->cavedeepfloor, FL_RROCK03 },
        { SoilOf(m, m->cavefloor), SoilOf(m, m->cavedeepfloor) }, { m->cavewall, m->cavedeep },
        m->cavedeepfloor, m->pool, m->burns, gh_run.look == MOON_NIGHT ? 124 : 160,
    };
    int i, k, more = gh_run.moon / 3;

    s_plinths = !(gh_run.bare & BARE_CAVE);
    s_deep = 0;
    DigUntil(m, &stuff, gh_run.seed * 3266489917u ^ (unsigned)gh_run.look * 668265263u ^ (unsigned)gh_run.dug * 2246822519u ^ 0x7ed55d16u);
    gh_map.gates[0] = (gh_gate_t){ MID, 1, PLACE_SURFACE, 0, MID, 3, 90, 0 };
    gh_map.gates[1] = (gh_gate_t){ 32, 42, PLACE_SURFACE, 1, 29, 42, 180, 0 };
    gh_map.ngates = 2;

    // By the split; in the wide room, what throws or flies; in the bends a pack that
    // bites; and in the hall the ones that keep the vault.
    Put(MID, 9, 3, m->packs[0].pack);
    for (i = 0; i < 3 + more; i++)
        Put(s_wide[0], s_wide[1] + 1, 5, m->packs[i & 1].lead);
    Put(s_wide[0], s_wide[1] + 4, 4, m->packs[2].lead);
    for (i = 0; i < 4 + more; i++)
        Put(s_tight[1 + i % 4][0], s_tight[1 + i % 4][1], 2, m->packs[i % 3 == 2].pack);
    Put(s_tight[3][0], s_tight[3][1], 3, m->packs[2].lead);
    for (i = 0; i < 2 + more; i++)
        Put(i & 1 ? MID - s_all + 2 : MID + s_all - 2, 31, 4, m->packs[2].pack);
    Put(MID, 32, 4, m->packs[3].lead);
    Put(MID, 31, 6, m->packs[3].pack);

    k = R(6);
    Put(MID, 9, 3, 2007);
    for (i = 0; i < 4; i++)
        Put(s_wide[0], s_wide[1], 6, s_ammo[R(6)]);
    Put(s_wide[0], s_wide[1], 6, 2012);
    Put(s_wide[0], s_wide[1], 6, s_prize[k]);
    for (i = 0; i < 3; i++)
        Put(s_tight[i + 1][0], s_tight[i + 1][1], 3, s_ammo[R(6)]);
    Put(s_tight[2][0], s_tight[2][1], 3, s_prize[(k + 1 + R(5)) % 6]);
    Put(s_tight[3][0], s_tight[3][1], 3, 2012);
    for (i = 0; i < 4; i++)
        Put(i & 1 ? MID - s_all + 2 : MID + s_all - 2, 30, 5, i < 2 ? GH_CRYSTAL : 2014);
    GH_MapAddThing(MID - 2, 39, 2012, 0);
    GH_MapAddThing(MID + 2, 39, 2048, 0);
    for (i = 0; i < 3; i++)
        Put(i == 0 ? s_wide[0] : i == 1 ? s_tight[3][0] : MID, i == 0 ? s_wide[1] : i == 1 ? 20 : 30, 6, 9111);
}

// Under a vault: the last fires are out, the rock is black, and what lives there is a
// step worse than above. Three relics, and a beacon that wakes when one is taken.
void GH_DeepCave(void)
{
    const gh_moon_t *m = &gh_moons[gh_run.look];
    stuff_t stuff = {
        { m->cavedeep, m->cavedeep }, { m->cavedeepfloor, FL_MFLR8_4 }, { FL_RROCK03, FL_RROCK03 },
        { SoilOf(m, m->cavedeepfloor), TX_GHCOAL }, { m->cavedeep, m->cavedeep },
        m->cavefloor, m->pool, m->burns, gh_run.look == MOON_NIGHT ? 104 : 120,
    };
    int i, more = 1 + gh_run.moon / 2;

    s_plinths = s_deep = 1;
    DigUntil(m, &stuff, gh_run.seed * 2246822519u ^ (unsigned)gh_run.look * 3266489917u ^ (unsigned)gh_run.shift * 668265263u ^ 0x3c6ef372u);
    // Nobody comes back up: the gate is only where he comes in.
    gh_map.gates[0] = (gh_gate_t){ 0, 0, PLACE_VAULT, 1, MID, 3, 90, 0 };
    gh_map.gates[1] = (gh_gate_t){ gh_map.exitx, gh_map.exity, PLACE_EXIT, 0, gh_map.exitx, gh_map.exity, 270, 0 };
    gh_map.ngates = 2;

    Put(MID, 9, 3, m->packs[1].pack);
    for (i = 0; i < 3 + more; i++)
        Put(s_wide[0], s_wide[1] + 1, 5, m->packs[1 + (i & 1)].lead);
    Put(s_wide[0], s_wide[1] + 4, 4, m->packs[3].lead);
    for (i = 0; i < 4 + more; i++)
        Put(s_tight[1 + i % 4][0], s_tight[1 + i % 4][1], 2, m->packs[1 + (i % 3 == 2)].pack);
    Put(s_tight[3][0], s_tight[3][1], 3, m->packs[3].lead);
    for (i = 0; i < 2 + more; i++)
        Put(i & 1 ? MID - s_all + 2 : MID + s_all - 2, 31, 4, m->packs[3].pack);
    Put(MID, 32, 4, m->guard);
    Put(MID, 31, 6, m->packs[3].lead);

    for (i = 0; i < 4; i++)
        Put(s_wide[0], s_wide[1], 6, s_ammo[R(6)]);
    Put(s_wide[0], s_wide[1], 6, 2012);
    Put(s_wide[0], s_wide[1], 6, s_prize[R(6)]);
    for (i = 0; i < 4; i++)
        Put(s_tight[i % 3 + 1][0], s_tight[i % 3 + 1][1], 3, s_ammo[R(6)]);
    Put(s_tight[2][0], s_tight[2][1], 3, 2012);
    Put(s_tight[3][0], s_tight[3][1], 3, 2012);
    for (i = 0; i < 4; i++)
        Put(i & 1 ? MID - s_all + 2 : MID + s_all - 2, 30, 5, i < 2 ? s_ammo[R(6)] : 2014);
    GH_MapAddThing(MID - 2, 39, 2012, 0);
    GH_MapAddThing(MID + 2, 39, 2048, 0);
    for (i = 0; i < 3; i++)
        Put(i == 0 ? s_wide[0] : i == 1 ? s_tight[3][0] : MID, i == 0 ? s_wide[1] : i == 1 ? 20 : 30, 6, 9111);
}
