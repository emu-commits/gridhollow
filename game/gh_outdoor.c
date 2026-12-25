// Gridhollow open-air level: Ochre Reach, a landing site on a desert moon.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// How it works
// - The ground is a height for every cell, in units of 8: soft noise, then a
//   crater, a mesa, a canyon and a ring of hills set into it. Neighbouring
//   ground cells never differ by more than one step (24 units).
// - Rock that nobody climbs, boulders, hulls and tanks are ordinary cells whose
//   floor is out of reach, not solid ones, so the sky shows above them and
//   taller things stand up behind them.
// - Doom has no roofs seen from above. A place with a ceiling (the hab, the
//   cave) is ringed by cells whose floor meets a low sky at the height of the
//   roof, which looks right from the ground (see Roofs).
// - gh_level.c rounds the ground, spreads the slopes and casts the shadows.
// - Rovers, dishes, solar panels, loose rocks, dry plants and the walkers are
//   sprites (gh_things.def). What nobody could walk round in one cell, like the
//   round hab, stands on a slab too high to step on.
// - Everything uses whole numbers and its own noise, so the level is the same on
//   every machine, and a save fits it.

#include <stdlib.h>
#include <string.h>

#include "gh_gen.h"
#include "gh_level.h"
#include "gh_outdoor.h"
#include "gh_place.h"

#define N 56
#define SKYTOP 640
#define SUNLIT 224

enum { K_GROUND, K_CRAG, K_KEEP };      // K_KEEP: placed by hand, noise stays out

static signed char s_h[N][N];           // height / 8
static unsigned char s_kind[N][N];
static unsigned char s_canyon[N][N];
static unsigned char s_prop[N][N];      // cells that hold a thing

static unsigned int Hash(int x, int y, int salt)
{
    unsigned int h = x * 374761393u + y * 668265263u + salt * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static int Rnd(int x, int y, int salt, int n) { return (int)(Hash(x, y, salt) % (unsigned)n); }

// Smooth noise, 0..255, with bumps about `size` cells wide.
static int Noise(int x, int y, int size, int salt)
{
    int cx = x / size, cy = y / size, fx = x % size * 256 / size, fy = y % size * 256 / size;
    int a = Hash(cx, cy, salt) & 255, b = Hash(cx + 1, cy, salt) & 255;
    int c = Hash(cx, cy + 1, salt) & 255, d = Hash(cx + 1, cy + 1, salt) & 255;
    int s = a + (b - a) * fx / 256, t = c + (d - c) * fx / 256;
    return s + (t - s) * fy / 256;
}

// Distance in tenths of a cell.
static int Dist(int x0, int y0, int x1, int y1)
{
    int d = 100 * ((x0 - x1) * (x0 - x1) + (y0 - y1) * (y0 - y1)), r = 0;
    while ((r + 1) * (r + 1) <= d)
        r++;
    return r;
}

static int Inside(int x, int y, int x0, int y0, int x1, int y1) { return x >= x0 && x <= x1 && y >= y0 && y <= y1; }
static gh_cell_t *At(int x, int y) { return &gh_map.c[y][x]; }

// ---------------------------------------------------------------------------
// The lie of the land

// The canyon in the east: open floor cells, bottom to top.
static const char *const s_ravine[] = {     // x 38..53, top row y 36
    "......  ........",
    ".......   ......",
    "........  ......",
    ".......   ......",
    ".....    .......",
    ".....  .........",
    "...    .........",
    "      ..........",
    "    .   ........",
    "......    ......",
    "........   .....",
    ".........  .....",
    "........   .....",
    ".......   ......",
    "........  ......",
};
#define RAVINE_X 38
#define RAVINE_TOP 36

enum { CAVE_X0 = 43, CAVE_Y0 = 15, CAVE_X1 = 50, CAVE_Y1 = 21, CAVE_MOUTH_X = 46, CAVE_ROOF = 15 };
static const char *const s_cave[] = {       // top row y CAVE_Y1
    "...  ...",
    "..    ..",
    ".      .",
    "    .   ",
    "        ",
    ".      .",
    "...  ...",
};

// The way into the mesa's cave (gh_cave.c): a cut in the crater's north wall, and a dark
// mouth at its end, in a crag that leans against the mesa.
enum { MOUTH_X = 11, MOUTH_Y0 = 30, MOUTH_Y1 = 33, MOUTH_END = 36, MOUTH_DOWN = -7, MOUTH_ROOF = 19 };
// The hatch on the mesa, where the cave comes out.
enum { HATCH_X = 9, HATCH_Y = 43 };

static void Lie(void)
{
    int x, y, i, pass;

    for (y = 0; y < N; y++)
        for (x = 0; x < N; x++)
        {
            int edge = x < N - 1 - x ? x : N - 1 - x, d;
            if (y < edge) edge = y;
            if (N - 1 - y < edge) edge = N - 1 - y;
            s_kind[y][x] = K_GROUND;
            s_canyon[y][x] = 0;
            s_h[y][x] = (Noise(x, y, 12, 1) * 3 + Noise(x, y, 7, 2)) / 230;

            // Hills around the edge, thicker in the corners.
            if (edge < 3 + Noise(x, y, 5, 3) * 4 / 256)
                s_kind[y][x] = K_CRAG;

            // The crater: a raised lip, then three steps down to a flat floor.
            d = Dist(x, y, 13, 27);
            if (d < 105)
                s_h[y][x] = d < 35 ? -7 : d < 75 ? -7 + (d - 35) * 11 / 40 : d < 85 ? 4 : 4 - (d - 85) * 2 / 10;
        }

    // The canyon and the high ground it cuts through.
    for (y = 12; y <= 38; y++)
        for (x = 37; x < N; x++)
        {
            int in = Inside(x, y, RAVINE_X, RAVINE_TOP - 14, RAVINE_X + 15, RAVINE_TOP);
            if (in && s_ravine[RAVINE_TOP - y][x - RAVINE_X] == ' ')
            {
                s_kind[y][x] = K_GROUND;
                s_h[y][x] = y < 28 ? (y < 24 ? -4 : -2) : 0;
            }
            else if (in || Noise(x, y, 5, 4) > 70 || x > 42)
                s_kind[y][x] = K_CRAG;
            s_canyon[y][x] = 1;
            if (x == 37 && (y == 28 || y == 29))    // the way in
            {
                s_kind[y][x] = K_GROUND;
                s_h[y][x] = 0;
            }
        }

    // The mesa in the north-west, with a way up from the east.
    for (y = 34; y < 52; y++)
        for (x = 3; x < 20; x++)
        {
            int d = Dist(x, y, 10, 43) + Noise(x, y, 3, 5) / 40;
            if (d < 36) { s_h[y][x] = 18; s_kind[y][x] = K_KEEP; }
            else if (d < 72) { s_kind[y][x] = K_KEEP; At(x, y)->land = LAND_CRAG; s_h[y][x] = d < 47 ? 14 : d < 58 ? 10 : 6; }
        }
    for (i = 0; i < 6; i++)
        for (y = 42; y <= 43; y++)
        {
            x = 18 - i;
            At(x, y)->land = LAND_BUILT;
            s_kind[y][x] = K_KEEP;
            s_h[y][x] = 3 + i * 3;
        }

    for (y = MOUTH_Y0; y <= MOUTH_END + 1; y++)
        for (x = MOUTH_X - 2; x <= MOUTH_X + 3; x++)
        {
            int way = x == MOUTH_X || x == MOUTH_X + 1;
            if (way && y <= MOUTH_Y1)
                s_h[y][x] = MOUTH_DOWN;
            else if (y >= MOUTH_Y1)
            {
                s_kind[y][x] = K_CRAG;
                At(x, y)->land = 0;
            }
        }

    // Level ground where people built.
    for (y = 2; y < 19; y++)
        for (x = 20; x <= 36; x++)
            if (s_kind[y][x] == K_GROUND || Inside(x, y, 21, 3, 35, 17))
            {
                s_h[y][x] = 0;
                s_kind[y][x] = K_GROUND;
            }
    for (y = 36; y < 53; y++)
        for (x = 21; x <= 42; x++)
            if (Inside(x, y, 23, 38, 41, 51) || s_kind[y][x] == K_GROUND)
            {
                s_h[y][x] = 0;
                s_kind[y][x] = K_GROUND;
            }

    // No step of more than 24 units between two cells of ground.
    for (pass = 0; pass < 40; pass++)
        for (y = 1; y < N - 1; y++)
            for (x = 1; x < N - 1; x++)
                if (s_kind[y][x] == K_GROUND)
                {
                    static const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
                    for (i = 0; i < 4; i++)
                        if (s_kind[y + dy[i]][x + dx[i]] == K_GROUND && s_h[y][x] > s_h[y + dy[i]][x + dx[i]] + 3)
                            s_h[y][x] = s_h[y + dy[i]][x + dx[i]] + 3;
                }

    // Crags rise away from the ground they stand on, in broken terraces.
    {
        static unsigned char far[N][N];
        for (y = 0; y < N; y++)
            for (x = 0; x < N; x++)
                far[y][x] = s_kind[y][x] == K_CRAG ? 99 : 0;
        for (pass = 1; pass < 8; pass++)
            for (y = 0; y < N; y++)
                for (x = 0; x < N; x++)
                    if (far[y][x] == 99)
                        for (i = 0; i < 4; i++)
                        {
                            int nx = x + (i == 0) - (i == 1), ny = y + (i == 2) - (i == 3);
                            if (nx >= 0 && ny >= 0 && nx < N && ny < N && far[ny][nx] == pass - 1)
                                far[y][x] = pass;
                        }
        for (y = 0; y < N; y++)
            for (x = 0; x < N; x++)
                if (s_kind[y][x] == K_CRAG)
                {
                    static const unsigned char rise[8] = { 0, 6, 10, 13, 15, 17, 18, 19 };
                    int f = far[y][x] > 7 ? 7 : far[y][x];
                    s_h[y][x] = rise[f] + Noise(x, y, 3, 6) * 6 / 256 - 1 + (s_canyon[y][x] ? 5 : 0);
                }
    }
}

// Rock must stay out of a step's reach of any ground beside it.
static void Steepen(void)
{
    int x, y, i, pass;
    for (pass = 0; pass < 4; pass++)    // raising it past one neighbour can bring it level with another
    for (y = 2; y < N - 2; y++)
        for (x = 2; x < N - 2; x++)
        {
            gh_cell_t *c = At(x, y);
            if (c->land != LAND_CRAG || c->cf != FL_F_SKY1)
                continue;
            for (i = 0; i < 4; i++)
            {
                const gh_cell_t *o = At(x + (i == 0) - (i == 1), y + (i == 2) - (i == 3));
                if (o->rail && o->floor >= 120 && c->floor > o->floor - 32)
                    c->floor = o->floor - 32;   // keep the view from the lookout clear
                else if (o->land != LAND_CRAG && c->floor < o->floor + 32 && c->floor > o->floor - 32)
                    c->floor = o->floor + 32;
            }
        }
}

// ---------------------------------------------------------------------------
// Turning the land into cells

static void Rock(gh_cell_t *c, int x, int y)
{
    int canyon = s_canyon[y][x];
    c->land = LAND_CRAG;
    c->side = canyon ? TX_STONE6 : TX_ZIMMER5;
    c->riser = c->side;
    c->ff = canyon ? FL_RROCK09 : FL_RROCK16;
}

static void Soil(gh_cell_t *c, int x, int y)
{
    int n = Noise(x, y, 6, 7), d = Dist(x, y, 13, 27);
    c->land = LAND_GROUND;
    c->ff = FL_FLAT5_5;
    c->riser = TX_GHSAND;
    if (s_canyon[y][x] || n > 165)
    {
        c->ff = FL_RROCK09;
        c->riser = TX_GHSOIL;
    }
    else if (n < 62)
    {
        c->ff = FL_RROCK16;
        c->riser = TX_GHROUGH;
    }
    if (d < 45 + Noise(x, y, 3, 8) / 16)
    {
        c->ff = FL_FLOOR6_2;    // scorched
        c->riser = TX_GHSCORCH;
    }
    c->side = c->riser;
}

static void Cells(void)
{
    int x, y;
    for (y = 1; y < N - 1; y++)
        for (x = 1; x < N - 1; x++)
        {
            gh_cell_t *c = At(x, y);
            int land = c->land;
            c->solid = 0;
            c->floor = s_h[y][x] * 8;
            c->ceil = SKYTOP;
            c->cf = FL_F_SKY1;
            c->light = SUNLIT;
            c->wall = TX_ZIMMER5;
            if (s_kind[y][x] == K_CRAG || (s_kind[y][x] == K_KEEP && land == LAND_CRAG))
                Rock(c, x, y);
            else
                Soil(c, x, y);
            if (s_kind[y][x] == K_KEEP && land != LAND_CRAG)
            {
                // The way up the mesa and the lookout on top.
                c->side = TX_ZIMMER5;
                c->ff = s_h[y][x] < 18 ? FL_RROCK16 : FL_AQF026;
                c->riser = TX_GHROUGH;
                c->rail = TX_AQMETL22;
                c->land = s_h[y][x] < 18 ? LAND_GROUND : LAND_BUILT;
            }
            // The outermost ring ends in the sky, not in a wall.
            if (x == 1 || y == 1 || x == N - 2 || y == N - 2)
                c->ceil = c->floor;
        }
}

// ---------------------------------------------------------------------------
// Things people brought

typedef struct
{
    char ch;
    short up;                   // above the ground it stands on
    unsigned char side, top, land, rail;
} block_t;

static const block_t s_blocks[] = {
    // The lander, on its pad.
    { 'n', 48,  TX_SHAWN02,  FL_FLAT23,   LAND_ROUND, 0 },
    { 'h', 72,  TX_SHAWN02,  FL_FLAT23,   LAND_ROUND, 0 },
    { 'c', 96,  TX_SILVER2,  FL_FLAT23,   LAND_ROUND, 0 },
    { 't', 112, TX_SHAWN01,  FL_AQF017,   LAND_BUILT, 0 },
    { 'w', 32,  TX_AQTRIM07, FL_FLOOR0_5, LAND_ROUND, 0 },
    { 'e', 88,  TX_AQLITE11, FL_AQF026,   LAND_BUILT, 0 },
    // The outpost.
    { '1', 64,  TX_CRATE1,   FL_CRATOP2,  LAND_BUILT, 0 },
    { '2', 128, TX_CRATE2,   FL_CRATOP1,  LAND_BUILT, 0 },
    { 'o', 96,  TX_AQPANL08, FL_FLAT23,   LAND_ROUND, 0 },
    { 'm', 64,  TX_AQPIPE10, FL_AQF026,   LAND_ROUND, 0 },
    { 'k', 40,  TX_COMPTALL, FL_CONS1_1,  LAND_BUILT, 0 },
    // Pieces of something that came down hard.
    { 'x', 64,  TX_CEMENT3,  FL_AQF026,   LAND_ROUND, 0 },
    { 'y', 36,  TX_CEMENT6,  FL_AQF026,   LAND_ROUND, 0 },
};

static void Block(int x, int y, char ch)
{
    gh_cell_t *c = At(x, y);
    unsigned i;
    for (i = 0; i < sizeof(s_blocks) / sizeof(s_blocks[0]); i++)
        if (s_blocks[i].ch == ch)
        {
            const block_t *b = &s_blocks[i];
            c->floor += b->up;
            c->side = c->riser = b->side;
            c->ff = b->top;
            c->land = b->land;
            c->rail = b->rail;
            s_kind[y][x] = K_KEEP;
        }
}

static void Stamp(const char *const *rows, int nrows, int x0, int top)
{
    int x, y;
    for (y = 0; y < nrows; y++)
        for (x = 0; rows[y][x]; x++)
            if (rows[y][x] != ' ')
                Block(x0 + x, top - y, rows[y][x]);
}

// Something of our own standing on a cell, with its shadow.
static void Prop(int x, int y, int type, int angle)
{
    static const struct { short type; unsigned char high; } tall[] = {
        { 9100, 44 }, { 9101, 44 }, { 9102, 60 }, { 9104, 30 }, { 9105, 96 }, { 9106, 90 }, { 9107, 24 },
        { 9110, 48 }, { 9112, 62 }, { 9114, 80 }, { 9115, 44 },
    };
    unsigned i;
    GH_MapAddThing(x, y, type, angle);
    s_prop[y][x] = 1;
    for (i = 0; i < sizeof(tall) / sizeof(tall[0]); i++)
        if (tall[i].type == type)
            At(x, y)->stands = tall[i].high;
}

static void Plate(int x, int y, int floor, int flat)
{
    gh_cell_t *c = At(x, y);
    c->floor = floor;
    c->ff = flat;
    c->side = TX_AQPIPE10;
    c->riser = TX_STEP4;
    c->land = LAND_BUILT;
    s_kind[y][x] = K_KEEP;
}

// A big round thing on a slab of three by three cells, too high to step on from
// any side.
static void OnSlab(int cx, int cy, int type)
{
    int x, y, top = 0;
    for (y = cy - 2; y <= cy + 2; y++)
        for (x = cx - 2; x <= cx + 2; x++)
            if (s_kind[y][x] == K_GROUND && At(x, y)->floor > top)
                top = At(x, y)->floor;
    for (y = cy - 1; y <= cy + 1; y++)
        for (x = cx - 1; x <= cx + 1; x++)
        {
            Plate(x, y, top + 32, FL_FLOOR0_5);
            At(x, y)->side = At(x, y)->riser = TX_AQPANL05;
        }
    Prop(cx, cy, type, 0);
}

static void LandingPad(void)
{
    static const char *const lander[] = {
        "  n  ",
        " hch ",
        " hhh ",
        "whthw",
        "whthw",
        " hth ",
        " e e ",
    };
    int x, y;
    for (y = 5; y <= 15; y++)
        for (x = 23; x <= 33; x++)
        {
            int rim = x == 23 || x == 33 || y == 5 || y == 15;
            Plate(x, y, 40, rim ? FL_AQF018 : (x + y) & 1 ? FL_FLOOR0_5 : FL_AQF068);
            At(x, y)->rail = TX_AQMETL22;
        }
    for (x = 27; x <= 29; x++)
    {
        Plate(x, 15, 32, FL_STEP2);
        Plate(x, 16, 16, FL_STEP2);
    }
    Stamp(lander, 7, 26, 12);
}

static void Roofed(int x, int y, int floor, int ceil, int ff, int cf, int wall, int light)
{
    gh_cell_t *c = At(x, y);
    c->floor = floor;
    c->ceil = ceil;
    c->ff = ff;
    c->cf = cf;
    c->wall = c->side = wall;
    c->riser = TX_STEP4;
    c->light = light;
    c->land = LAND_BUILT;
    c->room = 1;
    s_kind[y][x] = K_KEEP;
}

static void Outpost(void)
{
    static const char *const yard[] = {     // x 23.., top row y 43
        "                 o ",
        "                 o ",
        "                   ",
        "                   ",
        "                   ",
        "21                 ",
        "22                 ",
    };
    int x, y;

    // The hab: a wall one cell thick all round, 128 high.
    for (y = 43; y <= 50; y++)
        for (x = 25; x <= 35; x++)
        {
            if (Inside(x, y, 26, 44, 34, 49))
            {
                int lamp = (x == 28 || x == 32) && (y == 45 || y == 48);
                Roofed(x, y, 0, 104, (x + y) & 1 ? FL_FLOOR0_7 : FL_FLOOR0_5, lamp ? FL_TLITE6_6 : FL_CEIL5_1,
                       TX_STARGR2, lamp ? 240 : 192);
            }
            else
            {
                Plate(x, y, 128, FL_AQF017);
                At(x, y)->side = y == 43 && (x == 27 || x == 33) ? TX_LITEMET : TX_ICKWALL2;
                At(x, y)->riser = At(x, y)->side;
            }
        }
    Roofed(30, 43, 0, 72, FL_FLOOR0_5, FL_CEIL5_1, TX_ICKWALL2, 208);
    At(30, 43)->door = DOOR_BLUE;
    Block(26, 49, 'k');
    Block(27, 49, 'k');
    Block(33, 49, 'k');
    Block(34, 49, 'k');
    {
        gh_cell_t *c = At(30, 48);
        c->feat = FEAT_EXIT;
        c->ff = FL_GATE1;
        c->light = 255;
        c->special = 8;
        gh_map.exitx = 30;
        gh_map.exity = 48;
    }
    Stamp(yard, 7, 23, 43);
    // A glass dome in the east and a round hab in the west, on their slabs.
    OnSlab(39, 47, 9106);
    OnSlab(22, 49, 9105);
    for (y = 38; y <= 40; y += 2)
        for (x = 36; x <= 40; x += 2)
            if (s_kind[y][x] == K_GROUND)
                Prop(x, y, 9104, 270);
    // The mast: a tall light on a drum.
    Block(24, 46, 'm');
    GH_MapAddThing(24, 46, 48, 0);
}

static void Cave(void)
{
    int x, y;
    for (y = CAVE_Y0; y <= CAVE_Y1; y++)
        for (x = CAVE_X0; x <= CAVE_X1; x++)
            if (s_cave[CAVE_Y1 - y][x - CAVE_X0] == ' ')
            {
                int deep = CAVE_Y1 - y;
                Roofed(x, y, -32 - (deep > 2 ? 16 : deep * 8), 72 + (deep > 1) * 16, FL_FLOOR6_2, FL_RROCK03, TX_ASHWALL2,
                       deep < 2 ? 176 : 144);
                At(x, y)->riser = TX_GHSCORCH;
            }
    for (y = CAVE_Y0 + 2; y <= CAVE_Y0 + 3; y++)
        for (x = 48; x <= 49; x++)
        {
            gh_cell_t *c = At(x, y);        // something glows down here
            c->ff = FL_NUKAGE1;
            c->floor -= 8;
            c->feat = FEAT_HAZARD;
            c->light = 224;
        }
}

static void Mouth(void)
{
    int x, y;
    for (y = MOUTH_Y1 + 1; y <= MOUTH_END; y++)
        for (x = MOUTH_X; x <= MOUTH_X + 1; x++)
        {
            int in = y - MOUTH_Y1;
            Roofed(x, y, MOUTH_DOWN * 8, MOUTH_DOWN * 8 + 104 - in * 8, FL_RROCK16, FL_RROCK03, TX_STONE6, 176 - in * 32);
            At(x, y)->riser = TX_GHROUGH;
            if (y == MOUTH_END)
                At(x, y)->feat = FEAT_GATE;
        }
    gh_map.gates[0] = (gh_gate_t){ MOUTH_X, MOUTH_END, PLACE_CRATER_CAVE, 0, MOUTH_X, MOUTH_Y1, 270, 0 };
    gh_map.gates[1] = (gh_gate_t){ HATCH_X, HATCH_Y, PLACE_CRATER_CAVE, 1, HATCH_X + 2, HATCH_Y, 0, 1 };
    gh_map.gates[2] = gh_map.gates[0];          // the mouth is two cells wide
    gh_map.gates[2].x++;
    gh_map.ngates = 3;
    At(HATCH_X, HATCH_Y)->feat = FEAT_GATE;
    At(HATCH_X, HATCH_Y)->ff = FL_AQF068;
    At(HATCH_X, HATCH_Y)->riser = TX_AQPIPE10;
}

// Whatever stands around a place with a ceiling is as high as its roof and
// touches the sky there; so does the sky over the ground outside its way in.
static void Roofs(void)
{
    int x, y, i;
    for (y = 1; y < N - 1; y++)
        for (x = 1; x < N - 1; x++)
        {
            gh_cell_t *c = At(x, y);
            int near = 0, top = c->floor;
            if (c->cf != FL_F_SKY1)
                continue;
            for (i = 0; i < 9; i++)
            {
                const gh_cell_t *o = At(x + i % 3 - 1, y + i / 3 - 1);
                int side = i & 1;                       // shares an edge
                if (o->solid || o->cf == FL_F_SKY1)
                    continue;
                near |= side ? 2 : 1;
            }
            if (!near)
                continue;
            if (Inside(x, y, 24, 42, 36, 51))
                top = 128;
            else
            {
                top = (x < 20 ? MOUTH_ROOF : CAVE_ROOF) * 8;
                if (s_kind[y][x] == K_CRAG)
                    c->floor = top;
            }
            if (c->floor >= top || near & 2)
                c->ceil = top;
        }
}

// The one green place: water, grass and trees in a fold of the south-west hills.
static void Oasis(void)
{
    int x, y;
    for (y = 6; y < 17; y++)
        for (x = 5; x < 19; x++)
        {
            int d = Dist(x, y, 11, 11) + Noise(x, y, 3, 9) / 12;
            gh_cell_t *c = At(x, y);
            if (s_kind[y][x] != K_GROUND || d >= 60)
                continue;
            if (d < 50)
                c->floor = 0;       // a level bank, so the water lies flat
            if (d < 36)
            {
                c->ff = FL_FWATER1;
                c->floor = -8;
                c->riser = c->side = TX_GHGRASS;
                s_kind[y][x] = K_KEEP;
            }
            else
            {
                c->ff = d < 48 ? FL_RROCK20 : FL_GRASS1;
                c->riser = c->side = TX_GHGRASS;
            }
        }
}

// Boulders, away from everything that matters.
static void Boulders(void)
{
    int x, y, i;
    for (y = 4; y < N - 4; y++)
        for (x = 4; x < N - 4; x++)
        {
            gh_cell_t *c = At(x, y);
            int ok = s_kind[y][x] == K_GROUND && !s_canyon[y][x] && Rnd(x, y, 11, 100) < 9;
            for (i = 0; i < 25 && ok; i++)
            {
                int nx = x + i % 5 - 2, ny = y + i / 5 - 2;
                if (s_kind[ny][nx] == K_KEEP || (i % 5 > 0 && i % 5 < 4 && i / 5 > 0 && i / 5 < 4
                    && (nx != x || ny != y) && At(nx, ny)->peak))
                    ok = 0;
            }
            if (!ok || Inside(x, y, 27, 16, 31, 42))
                continue;
            Rock(c, x, y);
            c->floor += 32 + Rnd(x, y, 12, 3) * 8;
            c->peak = 8 + Rnd(x, y, 13, 3) * 8;
            c->side = c->riser = Rnd(x, y, 14, 3) ? TX_ZIMMER5 : TX_STONE6;
        }
}

static void Trail(void)
{
    // Boot prints and wheel tracks: from the pad to the hab's door.
    static const signed char wander[] = { 0, 0, 0, -1, -1, -1, 0, 0, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2 };
    int i, k;
    for (i = 0; i < 26; i++)
        for (k = 0; k < 2; k++)
        {
            int x = 28 + wander[i] + k, y = 17 + i;
            gh_cell_t *c = At(x, y);
            if (s_kind[y][x] != K_GROUND)
                continue;
            c->ff = FL_RROCK09;
            c->riser = TX_GHSOIL;
        }
    for (i = 0; i < 5; i++)
    {
        int y = 18 + i * 5, x = 28 + wander[y - 17];
        GH_MapAddThing(x + (i & 1 ? 3 : -2), y, 2028, 0);
    }
}

static void Things(void)
{
    static const short list[][4] = {        // x, y, editor number, angle
        // The way to the outpost.
        { 27, 24, 2007, 0 }, { 33, 29, GH_IMP, 180 },
        { 36, 25, 9130, 180 }, { 22, 24, 2014, 0 },
        { 30, 19, GH_STAFF, 0 }, { 30, 22, GH_WAND, 0 }, { 27, 21, GH_BLADE, 0 }, { 29, 31, GH_CRYSTAL, 0 },
        // Crater. The way into the cave is in its north wall.
        { 11, 25, GH_SERPENT, 90 }, { 16, 29, 9130, 0 }, { 10, 29, GH_WRAITH, 0 }, { 15, 24, GH_IMP, 0 },
        { 14, 25, 2035, 0 }, { 12, 24, 2008, 0 }, { 11, 27, 2012, 0 }, { 20, 27, 2001, 0 },
        { 16, 26, GH_BOW, 0 }, { 13, 30, GH_BOLTS, 0 },
        // Mesa: nobody, and something to go on with.
        { 9, 41, GH_CRYSTAL, 0 }, { 11, 45, GH_CRYSTAL, 0 }, { 10, 40, 2045, 0 },
        // Canyon and cave.
        { 40, 29, 2007, 0 }, { 45, 33, GH_FIEND, 270 }, { 47, 27, GH_WRAITH, 90 }, { 47, 17, GH_ORC, 90 }, { 44, 17, GH_FIEND, 0 },
        { 45, 16, 2019, 0 }, { 46, 15, 38, 0 }, { 49, 19, 2012, 0 }, { 44, 28, 2008, 0 },
        { 48, 18, GH_SCEPTER, 0 }, { 41, 30, GH_CRYSTAL, 0 }, { 41, 29, GH_EYESTAFF, 0 },
        // Oasis: the witch, and the burning blade behind her.
        { 12, 15, GH_WITCH, 0 }, { 7, 13, GH_BRAND, 0 }, { 17, 14, GH_CRYSTAL, 0 }, { 7, 11, 2013, 0 }, { 15, 9, 2024, 0 }, { 8, 14, 43, 0 }, { 14, 15, 47, 0 },
        { 7, 9, 47, 0 }, { 16, 12, 54, 0 }, { 15, 6, 47, 0 },
        // Outpost: the guards in its yard, seen from the mesa, then what is inside.
        { 24, 41, GH_RATMAN, 180 }, { 26, 42, GH_RATMAN, 180 }, { 25, 39, GH_RATMAN, 180 }, { 28, 40, GH_RATMAN, 180 }, { 27, 37, GH_RATMAN, 180 },
        { 27, 41, GH_FIEND, 180 }, { 29, 38, GH_FIEND, 180 }, { 33, 41, GH_FIEND, 180 }, { 29, 42, GH_ORC, 180 }, { 31, 39, GH_ORC, 180 },
        { 30, 36, GH_SERPENT, 180 }, { 32, 42, GH_SERPENT, 180 }, { 34, 40, GH_DEMON, 180 },
        { 26, 38, 2008, 0 }, { 25, 41, 2011, 0 }, { 36, 44, 2014, 0 }, { 36, 46, 2007, 0 }, { 39, 44, GH_ORC, 180 },
        { 41, 42, 9130, 180 }, { 27, 46, GH_RATMAN, 270 }, { 28, 47, GH_RATMAN, 270 }, { 33, 46, GH_DEMON, 270 }, { 34, 44, 2014, 0 }, { 26, 44, 2014, 0 },
        { 26, 39, GH_BOLTS, 0 }, { 34, 45, GH_CRYSTAL, 0 },
    };
    unsigned i;
    GH_MapAddThing(28, 14, 1, 90);
    gh_map.startx = 28;
    gh_map.starty = 14;
    for (i = 0; i < sizeof(list) / sizeof(list[0]); i++)
        GH_MapAddThing(list[i][0], list[i][1], list[i][2], list[i][3]);
}

// What the crew left, where it tells what happened.
static void Leavings(void)
{
    static const short list[][4] = {
        { 32, 21, 9100, 225 }, { 31, 19, 9107, 0 },                         // the rover by the pad
        { 34, 39, 9101, 225 }, { 33, 38, 9122, 0 }, { 35, 41, 9107, 0 },    // the hauler that nearly got home
        { 37, 43, 9102, 225 }, { 21, 43, 9107, 0 },                         // the outpost's dish
        { 8, 42, 9103, 0 },                                                 // a mast on the lookout
        { 12, 26, 9122, 0 }, { 42, 30, 9122, 0 }, { 46, 18, 9122, 0 },
    };
    unsigned i;
    for (i = 0; i < sizeof(list) / sizeof(list[0]); i++)
        Prop(list[i][0], list[i][1], list[i][2], list[i][3]);
}

// Loose rock and dry plants over the open ground. What blocks the way only stands
// where every cell round it is free, so it never closes a path.
static void Litter(void)
{
    static const short rocks[] = { 9110, 9110, 9112, 9114, 9110, 9112 };
    int x, y, i, pass;
    for (i = 0; i < gh_map.nthings; i++)
        s_prop[gh_map.things[i].y][gh_map.things[i].x] = 1;
    for (pass = 0; pass < 2; pass++)
        for (y = 3; y < N - 3; y++)
            for (x = 3; x < N - 3; x++)
            {
                const gh_cell_t *c = At(x, y);
                int n = Rnd(x, y, 21 + pass, 1000), clear = 1;
                int green = Inside(x, y, 4, 5, 19, 18), pit = Dist(x, y, 13, 27) < 75, canyon = s_canyon[y][x];
                if (s_kind[y][x] != K_GROUND || c->land != LAND_GROUND || s_prop[y][x] || c->cf != FL_F_SKY1
                 || c->ff == FL_FWATER1 || Inside(x, y, 27, 16, 32, 42)
                 || Inside(x, y, MOUTH_X - 1, MOUTH_Y0 - 3, MOUTH_X + 2, MOUTH_Y1))
                    continue;
                if (pass)       // small things, stepped over
                {
                    if (n < 36)
                        Prop(x, y, n & 1 ? 9111 : 9113, 0);
                    else if (n < (green ? 270 : canyon ? 100 : 62) && !pit)
                        Prop(x, y, n % 3 ? 9121 : 9120, 0);
                    continue;
                }
                for (i = 0; i < 9; i++)
                {
                    const gh_cell_t *o = At(x + i % 3 - 1, y + i / 3 - 1);
                    if (o->land != LAND_GROUND || o->peak || s_prop[y + i / 3 - 1][x + i % 3 - 1]
                     || o->ff == FL_FWATER1 || o->floor > c->floor + 24 || o->floor < c->floor - 24)
                        clear = 0;
                }
                if (n < 45 && clear)
                    Prop(x, y, pit || (canyon && n < 30) ? 9115 : rocks[n % 6], 0);
            }
}

void GH_OutdoorLevel(void)
{
    static const char *const wreck[] = { "x ", "xy", " y" };

    GH_MapClear(N, N);
    memset(s_prop, 0, sizeof(s_prop));
    gh_map.outdoor = 1;
    gh_map.sky = SKY_OUTDOOR;
    gh_map.door_tex = TX_DOOR3;
    gh_map.frame_tex = TX_METAL2;
    gh_map.step_tex = TX_STEP4;
    Lie();
    Cells();
    LandingPad();
    Outpost();
    Cave();
    Mouth();
    Stamp(wreck, 3, 14, 28);
    Oasis();
    Boulders();
    Trail();
    Steepen();
    Roofs();
    Things();
    Leavings();
    Litter();
}
