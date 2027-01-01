// Gridhollow open ground: what every surface is built with (gh_outdoor.c, gh_moon.c).
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// How it works
// - A surface is worked out in three small maps first: how high each cell lies
//   (land_h, in units of 8), what it is (land_kind) and whether something stands on
//   it (land_prop). The functions here fill, smooth and furnish them.
// - The landing pad is the same on every moon and in the same place: the scenes of
//   landing and leaving (gh_scene.c) are drawn for it.
// - Everything uses whole numbers and its own noise, so a level is the same on every
//   machine. Ochre Reach's saves depend on that: `make check` compares its fingerprint.

#include "gh_land.h"

signed char land_h[LAND_N][LAND_N];
unsigned char land_kind[LAND_N][LAND_N];
unsigned char land_prop[LAND_N][LAND_N];

unsigned int LandHash(int x, int y, int salt)
{
    unsigned int h = x * 374761393u + y * 668265263u + salt * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

int LandRnd(int x, int y, int salt, int n) { return (int)(LandHash(x, y, salt) % (unsigned)n); }

// Smooth noise, 0..255, with bumps about `size` cells wide.
int LandNoise(int x, int y, int size, int salt)
{
    int cx = x / size, cy = y / size, fx = x % size * 256 / size, fy = y % size * 256 / size;
    int a = LandHash(cx, cy, salt) & 255, b = LandHash(cx + 1, cy, salt) & 255;
    int c = LandHash(cx, cy + 1, salt) & 255, d = LandHash(cx + 1, cy + 1, salt) & 255;
    int s = a + (b - a) * fx / 256, t = c + (d - c) * fx / 256;
    return s + (t - s) * fy / 256;
}

// Distance in tenths of a cell.
int LandDist(int x0, int y0, int x1, int y1)
{
    int d = 100 * ((x0 - x1) * (x0 - x1) + (y0 - y1) * (y0 - y1)), r = 0;
    while ((r + 1) * (r + 1) <= d)
        r++;
    return r;
}

int LandInside(int x, int y, int x0, int y0, int x1, int y1) { return x >= x0 && x <= x1 && y >= y0 && y <= y1; }
gh_cell_t *LandAt(int x, int y) { return &gh_map.c[y][x]; }

// ---------------------------------------------------------------------------
// The lie of the land

void LandSmooth(void)
{
    int x, y, i, pass;
    // No step of more than 24 units between two cells of ground.
    for (pass = 0; pass < 40; pass++)
        for (y = 1; y < LAND_N - 1; y++)
            for (x = 1; x < LAND_N - 1; x++)
                if (land_kind[y][x] == K_GROUND)
                {
                    static const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
                    for (i = 0; i < 4; i++)
                        if (land_kind[y + dy[i]][x + dx[i]] == K_GROUND && land_h[y][x] > land_h[y + dy[i]][x + dx[i]] + 3)
                            land_h[y][x] = land_h[y + dy[i]][x + dx[i]] + 3;
                }
}

void LandCrags(unsigned char (*high)[LAND_N])
{
    int x, y, i, pass;
    // Crags rise away from the ground they stand on, in broken terraces.
    {
        static unsigned char far[LAND_N][LAND_N];
        for (y = 0; y < LAND_N; y++)
            for (x = 0; x < LAND_N; x++)
                far[y][x] = land_kind[y][x] == K_CRAG ? 99 : 0;
        for (pass = 1; pass < 8; pass++)
            for (y = 0; y < LAND_N; y++)
                for (x = 0; x < LAND_N; x++)
                    if (far[y][x] == 99)
                        for (i = 0; i < 4; i++)
                        {
                            int nx = x + (i == 0) - (i == 1), ny = y + (i == 2) - (i == 3);
                            if (nx >= 0 && ny >= 0 && nx < LAND_N && ny < LAND_N && far[ny][nx] == pass - 1)
                                far[y][x] = pass;
                        }
        for (y = 0; y < LAND_N; y++)
            for (x = 0; x < LAND_N; x++)
                if (land_kind[y][x] == K_CRAG)
                {
                    static const unsigned char rise[8] = { 0, 6, 10, 13, 15, 17, 18, 19 };
                    int f = far[y][x] > 7 ? 7 : far[y][x];
                    land_h[y][x] = rise[f] + LandNoise(x, y, 3, 6) * 6 / 256 - 1 + (high && high[y][x] ? 5 : 0);
                }
    }
}

// Rock must stay out of a step's reach of any ground beside it.
void LandSteepen(void)
{
    int x, y, i, pass;
    for (pass = 0; pass < 4; pass++)    // raising it past one neighbour can bring it level with another
    for (y = 2; y < LAND_N - 2; y++)
        for (x = 2; x < LAND_N - 2; x++)
        {
            gh_cell_t *c = LandAt(x, y);
            if (c->land != LAND_CRAG || c->cf != FL_F_SKY1)
                continue;
            for (i = 0; i < 4; i++)
            {
                const gh_cell_t *o = LandAt(x + (i == 0) - (i == 1), y + (i == 2) - (i == 3));
                if (o->rail && o->floor >= 120 && c->floor > o->floor - 32)
                    c->floor = o->floor - 32;   // keep the view from the lookout clear
                else if (o->land != LAND_CRAG && c->floor < o->floor + 32 && c->floor > o->floor - 32)
                    c->floor = o->floor + 32;
            }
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

void LandBlock(int x, int y, char ch)
{
    gh_cell_t *c = LandAt(x, y);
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
            land_kind[y][x] = K_KEEP;
        }
}

void LandStamp(const char *const *rows, int nrows, int x0, int top)
{
    int x, y;
    for (y = 0; y < nrows; y++)
        for (x = 0; rows[y][x]; x++)
            if (rows[y][x] != ' ')
                LandBlock(x0 + x, top - y, rows[y][x]);
}

// Something of our own standing on a cell, with its shadow.
void LandProp(int x, int y, int type, int angle)
{
    static const struct { short type; unsigned char high; } tall[] = {
        { 9100, 44 }, { 9101, 44 }, { 9102, 60 }, { 9104, 30 }, { 9105, 96 }, { 9106, 90 }, { 9107, 24 },
        { 9110, 48 }, { 9112, 62 }, { 9114, 80 }, { 9115, 44 },
    };
    unsigned i;
    GH_MapAddThing(x, y, type, angle);
    land_prop[y][x] = 1;
    for (i = 0; i < sizeof(tall) / sizeof(tall[0]); i++)
        if (tall[i].type == type)
            LandAt(x, y)->stands = tall[i].high;
}

void LandPlate(int x, int y, int floor, int flat)
{
    gh_cell_t *c = LandAt(x, y);
    c->floor = floor;
    c->ff = flat;
    c->side = TX_AQPIPE10;
    c->riser = TX_STEP4;
    c->land = LAND_BUILT;
    land_kind[y][x] = K_KEEP;
}

// A big round thing on a slab of three by three cells, too high to step on from
// any side.
void LandOnSlab(int cx, int cy, int type)
{
    int x, y, top = 0;
    for (y = cy - 2; y <= cy + 2; y++)
        for (x = cx - 2; x <= cx + 2; x++)
            if (land_kind[y][x] == K_GROUND && LandAt(x, y)->floor > top)
                top = LandAt(x, y)->floor;
    for (y = cy - 1; y <= cy + 1; y++)
        for (x = cx - 1; x <= cx + 1; x++)
        {
            LandPlate(x, y, top + 32, FL_FLOOR0_5);
            LandAt(x, y)->side = LandAt(x, y)->riser = TX_AQPANL05;
        }
    LandProp(cx, cy, type, 0);
}

void LandPadAt(int ox, int oy, int up)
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
            LandPlate(x + ox, y + oy, up + 40, rim ? FL_AQF018 : (x + y) & 1 ? FL_FLOOR0_5 : FL_AQF068);
            LandAt(x + ox, y + oy)->rail = TX_AQMETL22;
        }
    for (x = 27; x <= 29; x++)
    {
        LandPlate(x + ox, 15 + oy, up + 32, FL_STEP2);
        LandPlate(x + ox, 16 + oy, up + 16, FL_STEP2);
    }
    LandStamp(lander, 7, 26 + ox, 12 + oy);
}

void LandPad(void) { LandPadAt(0, 0, 0); }

void LandRoofed(int x, int y, int floor, int ceil, int ff, int cf, int wall, int light)
{
    gh_cell_t *c = LandAt(x, y);
    c->floor = floor;
    c->ceil = ceil;
    c->ff = ff;
    c->cf = cf;
    c->wall = c->side = wall;
    c->riser = TX_STEP4;
    c->light = light;
    c->land = LAND_BUILT;
    c->room = 1;
    land_kind[y][x] = K_KEEP;
}
