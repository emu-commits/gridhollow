// Gridhollow moons: the seven of a game, and the surfaces that are drawn anew each time.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// How it works
// - gh_moons lists the seven: what each is made of, who lives there, what the chart
//   says. The first, Ochre Reach, is made by hand (gh_outdoor.c). The other six are a
//   deck: the ship offers two of those left, and a moon that was visited doesn't return.
//   Nightglass is always the last, and its ground is laid out by hand (LastPlan).
// - A surface is a graph first: fourteen places on a loose grid, and a maze through
//   them from the landing pad (Plan). The way down to the deep vault (gh_vault.c) is in
//   the last row, at least four places away. A light stands over it (gh_scene.c).
// - Each place becomes a clearing with a ragged edge and each way a winding pass. What
//   lies between is rock, pools or open ground, by the moon's own measure (Lie).
// - One cave mouth is cut into the rock behind a clearing; that cave (gh_cave.c) comes
//   out on a ledge over the vault. The cave is never needed: the open way is guarded.
// - A relic stands alone at the landmark, the furthest dead end there is.
// - Everything built is walked through before it counts (Works). If the pad, the beacon,
//   the cave or a find is cut off, the next surface is drawn, from the same seed on.
// - The pad and the flat ground round it are the same everywhere (gh_land.c), because the
//   scenes of landing and leaving are drawn for them.

#include <stdlib.h>
#include <string.h>

#include "gh_moon.h"
#include "gh_gen.h"
#include "gh_land.h"
#include "gh_place.h"
#include "gh_rpg.h"

#include "i_system.h"

#define N LAND_N

const gh_moon_t gh_moons[NUM_MOONS] = {
    [MOON_OCHRE] = { "Ochre Reach", "Sand and old iron.", "Ratmen, a witch", "", 2,
        .soil = { FL_FLAT5_5, FL_RROCK09, FL_RROCK16 }, .riser = { TX_GHSAND, TX_GHSOIL, TX_GHROUGH }, .rock = TX_ZIMMER5,
        .globe = FL_FLAT5_5, .sea = FL_RROCK09, .seas = 96, .cave = "Crater cave",
        // Its surface and its cave are drawn by hand; what follows is for its vault, and below.
        .cavewall = TX_STONE6, .cavedeep = TX_A_DROCK2, .cavefloor = FL_RROCK16, .cavedeepfloor = FL_MFLR8_4,
        .pool = FL_NUKAGE1, .poolrise = TX_GHROUGH, .burns = 1,
        .packs = { { GH_RATMAN, GH_RATMAN, 2 }, { GH_SERPENT, GH_IMP, 2 }, { GH_FIEND, GH_RATMAN, 2 }, { GH_ORC, GH_WRAITH, 2 } },
        .guard = GH_DEMON },
    [MOON_PALE] = { "Palefield", "Bone-white dust, and no wind to move it.", "The dead of older crews", "a minigun", 1,
        { FL_FLAT19, FL_AQF025, FL_MFLR8_3 }, { TX_GHPALE, TX_GHPOCK, TX_GHSTON }, TX_STONE4, FL_AQF025,
        FL_AQF025, TX_GHPOCK, 0, 1, 216, 0, 118, 5,
        TX_STONE4, TX_A_ROCK, FL_AQF025, FL_MFLR8_4, "Under Palefield",
        { 0, 0, 2 }, { 26, 27, 33 }, 90, 14, TX_STONE4, FL_FLAT19, FL_AQF025, 90, 0,
        { { 3004, 3004, 2 }, { 9, 3004, 2 }, { 9130, 9, 2 }, { 9130, 9130, 1 } }, 3003, 2002 },
    [MOON_CINDER] = { "Cinder Fall", "Black ash over fire. Mind your feet.", "Burning things", "a missile launcher", 2,
        { FL_FLOOR6_2, FL_AQF028, FL_MFLR8_4 }, { TX_GHSCORCH, TX_GHCIND, TX_GHCOAL }, TX_A_DROCK2, FL_FLOOR6_2,
        FL_LAVA1, TX_GHSCORCH, 1, 2, 208, 120, 150, 1,
        TX_A_DROCK2, TX_ASHWALL2, FL_FLOOR6_2, FL_MFLR8_4, "Under Cinder Fall",
        { 14, 4, 2 }, { 150, 52, 16 }, 25, 30, TX_ASHWALL2, FL_FLOOR6_2, FL_LAVA1, 74, 1,
        { { 3006, 3006, 2 }, { GH_IMP, 3006, 2 }, { GH_IMP, GH_IMP, 2 }, { GH_DEMON, GH_IMP, 1 } }, 3003, 2003 },
    [MOON_SALT] = { "Saltmere", "Shallow lakes on a crust of salt.", "Serpents and wraiths", "an energy weapon", 3,
        { FL_FLOOR3_3, FL_FLOOR3_3, FL_AQF008 }, { TX_GHSALT, TX_GHSALT, TX_GHSILT }, TX_TANROCK2, FL_FLOOR3_3,
        FL_FWATER1, TX_GHSALT, 0, 0, 232, 105, 165, 1,
        TX_TANROCK2, TX_TANROCK2, FL_AQF008, FL_RROCK16, "Under Saltmere",
        { 40, 44, 62 }, { 168, 140, 124 }, 20, 16, TX_TANROCK2, FL_FLOOR3_3, FL_FWATER1, 120, 0,
        { { GH_SERPENT, GH_SERPENT, 1 }, { GH_WRAITH, GH_SERPENT, 1 }, { GH_FIEND, GH_SERPENT, 2 }, { GH_DEMON, GH_WRAITH, 2 } }, GH_WITCH, 2004 },
    [MOON_FEN] = { "Verdigris", "Warm fog, and pools that eat through boots.", "Ratmen and worms", "a jagged blade", 2,
        { FL_RROCK19, FL_GRASS2, FL_RROCK20 }, { TX_GHMOSS, TX_GHFEN, TX_GHGRASS }, TX_A_MOSROK, FL_RROCK19,
        FL_NUKAGE1, TX_GHMOSS, 1, 3, 200, 125, 160, 1,
        TX_A_MOSROK, TX_A_ROCK, FL_RROCK19, FL_MFLR8_4, "Under Verdigris",
        { 20, 26, 16 }, { 92, 104, 62 }, 10, 12, TX_A_MOSROK, FL_GRASS2, FL_NUKAGE1, 96, 0,
        { { GH_RATMAN, GH_RATMAN, 2 }, { 3002, 3002, 2 }, { GH_ORC, GH_RATMAN, 2 }, { GH_FIEND, 3002, 2 } }, GH_DEMON, GH_BLADE },
    [MOON_SCRAP] = { "Shipfall", "Gorges full of ships that never left.", "Machines and scavengers", "a crossbow", 3,
        { FL_FLAT10, FL_RROCK17, FL_AQF007 }, { TX_GHEARTH, TX_GHROUGH, TX_GHRUST }, TX_A_DROCK1, FL_FLAT10,
        FL_AQF007, TX_GHRUST, 0, 0, 216, 0, 0, 7,
        TX_A_DROCK1, TX_A_DROCK2, FL_FLAT10, FL_MFLR8_4, "Under Shipfall",
        { 26, 18, 14 }, { 124, 84, 50 }, 30, 24, TX_A_DROCK1, FL_FLAT10, FL_AQF007, 128, 0,
        { { 9130, 9130, 1 }, { GH_ORC, GH_RATMAN, 2 }, { 9130, GH_ORC, 2 }, { 3005, 9130, 2 } }, GH_DEMON, GH_BOW },
    [MOON_NIGHT] = { "Nightglass", "The sun never comes up. Follow the fires.", "Things that hunt by sound", "a skull staff", 4,
        { FL_RROCK13, FL_FLAT5_8, FL_AQF028 }, { TX_GHGLASS, TX_GHGLASS, TX_GHCIND }, TX_A_ROCK, FL_FLAT5_8,
        FL_FLAT5_8, TX_GHGLASS, 0, 2, 152, 0, 0, 5,
        TX_A_ROCK, TX_ASHWALL2, FL_FLAT5_8, FL_MFLR8_4, "Under Nightglass",
        { 0, 0, 0 }, { 10, 13, 24 }, 100, 28, TX_A_ROCK, FL_FLAT5_8, FL_RROCK13, 110, 0,
        { { GH_WRAITH, GH_WRAITH, 1 }, { GH_FIEND, GH_WRAITH, 1 }, { GH_FIEND, GH_FIEND, 2 }, { GH_DEMON, GH_FIEND, 2 } }, GH_WITCH, GH_SKULLSTAFF },
};

int gh_moon_tries, gh_moon_why[8];
#define BAD(n) return gh_moon_why[n]++, 0

// ---------------------------------------------------------------------------
// The deck

static unsigned int s_r;
static int R(int n)
{
    s_r ^= s_r << 13; s_r ^= s_r >> 17; s_r ^= s_r << 5;
    return n > 0 ? (int)((s_r >> 7) % (unsigned)n) : 0;
}
static void Seed(unsigned int s) { s_r = s ? s : 1; R(2); R(2); }

int GH_MoonOffer(int which)
{
    // The order of the deck is the game's own; the two on offer are the first two that
    // are left, so the one he didn't take is still there next time.
    int order[NUM_MOONS - 1], i, k;
    Seed(gh_run.seed * 2246822519u ^ 0x51ed270bu);
    for (i = 0; i < NUM_MOONS - 1; i++)
        order[i] = i + 1;
    for (i = NUM_MOONS - 2; i > 0; i--)
    {
        int j = R(i + 1), t = order[i];
        order[i] = order[j];
        order[j] = t;
    }
    // Nightglass is where it ends: always the last of them, and never beside another.
    for (i = 0; i < NUM_MOONS - 2; i++)
        if (order[i] == MOON_NIGHT)
        {
            order[i] = order[NUM_MOONS - 2];
            order[NUM_MOONS - 2] = MOON_NIGHT;
        }
    for (i = k = 0; i < NUM_MOONS - 1; i++)
        if (!(gh_run.been >> order[i] & 1) && (order[i] != MOON_NIGHT || k == 0) && k++ == which)
            return order[i];
    return -1;
}

int GH_MoonDanger(int look, int n)
{
    int d = gh_moons[look].danger + (n > 0 ? (n - 1) / 2 : 0);
    return d > 5 ? 5 : d;
}

// ---------------------------------------------------------------------------
// The plan: places and the ways between them

enum { COLS = 4, ROWS = 3, SIDE_W = COLS * ROWS, SIDE_E, START, PLACES };
static struct { int x, y, r, h, depth, from, ways; } s_at[PLACES];
static unsigned char s_way[PLACES][PLACES];
static int s_end;               // where the vault is

static int MayJoin(int a, int b)
{
    int t;
    if (a > b) { t = a; a = b; b = t; }
    if (b == START)
        return a == 1 || a == 2 || a == SIDE_W || a == SIDE_E;
    if (b == SIDE_W) return a == 0;
    if (b == SIDE_E) return a == COLS - 1;
    if (a >= SIDE_W) return 0;
    return (b == a + 1 && b % COLS) || b == a + COLS;
}

static void Depths(void)
{
    int q[PLACES], h = 0, t = 0, i;
    for (i = 0; i < PLACES; i++)
        s_at[i].depth = -1;
    s_at[START].depth = 0;
    s_at[START].from = -1;
    q[t++] = START;
    while (h < t)
    {
        int a = q[h++];
        for (i = 0; i < PLACES; i++)
            if (s_way[a][i] && s_at[i].depth < 0)
            {
                s_at[i].depth = s_at[a].depth + 1;
                s_at[i].from = a;
                q[t++] = i;
            }
    }
}

static void Join(int a, int b) { s_way[a][b] = s_way[b][a] = 1; s_at[a].ways++; s_at[b].ways++; }

// The last moon is laid out by hand: one long road in the dark, past a few quiet places,
// and at its end a straight one, between fires, to the stairs (Avenue).
enum { AVENUE_X = 46, AVENUE_Y0 = 27, AVENUE_Y1 = 40 };
static int s_byhand;
#define HAND_GROUND 17       // the drawing that suits the plan (tests/check.c, moon6)

static int LastPlan(void)
{
    static const signed char at[PLACES][3] = {      // x, y, how high
        { 8, 32, 2 }, { 18, 26, 1 }, { 36, 27, 1 }, { 38, 41, 3 }, { 11, 43, 3 }, { 23, 43, 3 }, { 29, 34, 2 }, { 46, 25, 0 },
        { 20, 34, 2 }, { 17, 49, 3 }, { 32, 48, 3 }, { 46, 43, 0 }, { 10, 12, 1 }, { 46, 12, 1 }, { 28, 20, 0 },
    };
    static const signed char ways[][2] = {
        { START, 1 }, { 1, 0 }, { 0, 4 }, { 4, 5 }, { 5, 6 }, { 6, 2 }, { 2, 7 }, { 7, 11 },     // the road
        { START, SIDE_W }, { 7, SIDE_E }, { 1, 8 }, { 4, 9 }, { 5, 10 }, { 6, 3 },
    };
    int i;
    memset(s_way, 0, sizeof(s_way));
    memset(s_at, 0, sizeof(s_at));
    for (i = 0; i < PLACES; i++)
    {
        s_at[i].x = at[i][0];
        s_at[i].y = at[i][1];
        s_at[i].h = at[i][2];
        s_at[i].r = i == START ? 40 : i == 11 ? 62 : 34 + i % 3 * 5;
    }
    for (i = 0; i < (int)(sizeof(ways) / sizeof(ways[0])); i++)
        Join(ways[i][0], ways[i][1]);
    s_end = 11;
    Depths();
    return 1;
}

static int Plan(const gh_moon_t *m)
{
    static const signed char col[COLS] = { 9, 22, 35, 47 }, row[ROWS] = { 26, 36, 46 };
    int stack[PLACES], n = 0, i, k, best = -1;
    unsigned char in[PLACES] = { 0 };

    if (s_byhand)
        return LastPlan();

    memset(s_way, 0, sizeof(s_way));
    memset(s_at, 0, sizeof(s_at));
    for (i = 0; i < COLS * ROWS; i++)
    {
        s_at[i].x = col[i % COLS] + R(5) - 2;
        s_at[i].y = row[i / COLS] + R(4) - 1 - (i >= COLS * 2);
        s_at[i].r = 34 + R(16);
        s_at[i].h = R(m->hills + 1);
    }
    s_at[SIDE_W].x = 9 + R(3); s_at[SIDE_W].y = 11 + R(4) - 1; s_at[SIDE_W].r = 34 + R(12);
    s_at[SIDE_E].x = 46 - R(3); s_at[SIDE_E].y = 11 + R(4) - 1; s_at[SIDE_E].r = 34 + R(12);
    s_at[START].x = 28; s_at[START].y = 20; s_at[START].r = 40;

    // A maze through all of them.
    stack[n++] = START;
    in[START] = 1;
    while (n)
    {
        int a = stack[n - 1], next[PLACES], c = 0;
        for (i = 0; i < PLACES; i++)
            if (!in[i] && MayJoin(a, i))
                next[c++] = i;
        // From the pad there are two or three ways to begin with, not all of them.
        if (c == 0 || (a == START && s_at[START].ways >= 2 && R(3)))
        {
            n--;
            continue;
        }
        i = next[R(c)];
        Join(a, i);
        in[i] = 1;
        stack[n++] = i;
    }
    for (i = 0; i < PLACES; i++)
        if (!in[i])
            return 0;
    Depths();
    for (i = COLS * (ROWS - 1); i < COLS * ROWS; i++)
        if (best < 0 || s_at[i].depth > s_at[best].depth)
            best = i;
    s_end = best;
    // A few loops, none that makes the way much shorter.
    for (k = 0; k < 30 && n < 3; k++)
    {
        int a = R(PLACES), b = R(PLACES);
        if (a == b || a == s_end || b == s_end || s_way[a][b] || !MayJoin(a, b) || abs(s_at[a].depth - s_at[b].depth) > 3)
            continue;
        Join(a, b);
        n++;
    }
    Depths();
    s_at[s_end].r = 62;
    if (s_at[s_end].x < 11) s_at[s_end].x = 11;
    if (s_at[s_end].x > 45) s_at[s_end].x = 45;
    s_at[s_end].y = 42;
    return s_at[s_end].depth >= 4;
}

// ---------------------------------------------------------------------------
// The lie of the land

static unsigned char s_pool[N][N];
static short s_far[N][N];       // steps from the ship; -1: no way there
static short s_near[N][N];      // the place a cell belongs to
static int s_salt;

static void Clear(int x, int y)
{
    if (x >= 3 && y >= 3 && x < N - 3 && y < N - 3)
        land_kind[y][x] = K_GROUND;
}

static void Lie(const gh_moon_t *m)
{
    static short h[N][N];
    static unsigned char fixed[N][N];
    int x, y, i, k, pass;

    memset(s_pool, 0, sizeof(s_pool));
    memset(fixed, 0, sizeof(fixed));
    for (y = 0; y < N; y++)
        for (x = 0; x < N; x++)
        {
            int edge = x < N - 1 - x ? x : N - 1 - x, n = LandNoise(x, y, 8, s_salt + 1), best = 9999;
            if (y < edge) edge = y;
            if (N - 1 - y < edge) edge = N - 1 - y;
            land_kind[y][x] = K_CRAG;
            h[y][x] = 0;
            if (edge >= 4 + LandNoise(x, y, 5, s_salt + 3) * 3 / 256 && n < m->crags)
            {
                land_kind[y][x] = K_GROUND;
                s_pool[y][x] = n < m->pools;
            }
            for (i = 0; i < PLACES; i++)
            {
                int d = LandDist(x, y, s_at[i].x, s_at[i].y);
                if (d < best) { best = d; s_near[y][x] = i; }
            }
        }
    // Clearings, ragged at the edge.
    for (i = 0; i < PLACES; i++)
        for (y = s_at[i].y - 9; y <= s_at[i].y + 9; y++)
            for (x = s_at[i].x - 9; x <= s_at[i].x + 9; x++)
            {
                int d = LandDist(x, y, s_at[i].x, s_at[i].y);
                if (x < 3 || y < 3 || x >= N - 3 || y >= N - 3 || d >= s_at[i].r + (LandNoise(x, y, 4, s_salt + 5) - 128) / 9)
                    continue;
                Clear(x, y);
                s_pool[y][x] = 0;
                if (d < s_at[i].r * 2 / 3)
                {
                    fixed[y][x] = 1;
                    h[y][x] = s_at[i].h * 64;
                }
            }
    // Passes: from one to the next, with a bend in the middle.
    for (i = 0; i < PLACES; i++)
        for (k = 0; k < i; k++)
        {
            int bx, by, t, wide;
            if (!s_way[i][k])
                continue;
            bx = (s_at[i].x + s_at[k].x) / 2 + R(9) - 4;
            by = (s_at[i].y + s_at[k].y) / 2 + R(9) - 4;
            wide = 15 + R(8);
            for (t = 0; t <= 64; t++)
            {
                int u = 64 - t, cx = (u * u * s_at[i].x + 2 * u * t * bx + t * t * s_at[k].x) * 10 / 4096;
                int cy = (u * u * s_at[i].y + 2 * u * t * by + t * t * s_at[k].y) * 10 / 4096;
                for (y = cy / 10 - 3; y <= cy / 10 + 3; y++)
                    for (x = cx / 10 - 3; x <= cx / 10 + 3; x++)
                        if ((x * 10 - cx) * (x * 10 - cx) + (y * 10 - cy) * (y * 10 - cy) <= wide * wide)
                        {
                            Clear(x, y);
                            if (y >= 0 && x >= 0 && x < N && y < N) s_pool[y][x] = 0;
                        }
            }
        }
    if (s_byhand)
        for (y = AVENUE_Y0; y <= AVENUE_Y1; y++)
            for (x = AVENUE_X - 3; x <= AVENUE_X + 3; x++)
            {
                land_kind[y][x] = K_GROUND;
                fixed[y][x] = 1;
                h[y][x] = 0;
            }
    // The ship's own ground.
    for (y = 2; y < 19; y++)
        for (x = 20; x <= 36; x++)
            if (LandInside(x, y, 21, 3, 35, 17) || land_kind[y][x] == K_GROUND)
            {
                land_kind[y][x] = K_GROUND;
                s_pool[y][x] = 0;
                fixed[y][x] = 1;
                h[y][x] = 0;
            }
    // Between the clearings the ground slopes from one to the next.
    for (pass = 0; pass < 120; pass++)
        for (y = 1; y < N - 1; y++)
            for (x = 1; x < N - 1; x++)
            {
                int sum = 0, n = 0;
                if (land_kind[y][x] != K_GROUND || fixed[y][x])
                    continue;
                if (land_kind[y][x - 1] == K_GROUND) sum += h[y][x - 1], n++;
                if (land_kind[y][x + 1] == K_GROUND) sum += h[y][x + 1], n++;
                if (land_kind[y - 1][x] == K_GROUND) sum += h[y - 1][x], n++;
                if (land_kind[y + 1][x] == K_GROUND) sum += h[y + 1][x], n++;
                if (n)
                    h[y][x] = sum / n;
            }
    for (y = 0; y < N; y++)
        for (x = 0; x < N; x++)
        {
            int bump = fixed[y][x] || m->pools ? 0 : LandNoise(x, y, 5, s_salt + 7) / 110;
            land_h[y][x] = m->pools ? (s_pool[y][x] ? 0 : 1) : (h[y][x] + 32) / 64 + bump;
            if (LandInside(x, y, 20, 2, 36, 18))
                land_h[y][x] = 0;
        }
    LandSmooth();
    LandCrags(NULL);
}

static void Rock(const gh_moon_t *m, gh_cell_t *c)
{
    c->land = LAND_CRAG;
    c->side = c->riser = m->rock;
    c->ff = m->rocktop;
}

static void Cells(const gh_moon_t *m)
{
    int x, y;
    for (y = 1; y < N - 1; y++)
        for (x = 1; x < N - 1; x++)
        {
            gh_cell_t *c = LandAt(x, y);
            int n = LandNoise(x, y, 6, s_salt + 9), k = n > 160 ? 1 : n < 72 ? 2 : 0;
            c->solid = 0;
            c->floor = land_h[y][x] * 8;
            c->ceil = LAND_SKYTOP;
            c->cf = FL_F_SKY1;
            c->light = m->light;
            c->wall = m->rock;
            c->land = LAND_GROUND;
            c->ff = m->soil[k];
            c->side = c->riser = m->riser[k];
            if (land_kind[y][x] == K_CRAG)
                Rock(m, c);
            else if (s_pool[y][x])
            {
                c->ff = m->pool;
                c->side = c->riser = m->poolrise;
                if (m->burns)
                {
                    c->feat = FEAT_HAZARD;
                    c->light = 224;
                }
                else
                    c->light = m->light - 64;       // deep water, not a painted floor
            }
            // The rim is high enough that nobody sees over it, to where nothing is.
            if (land_kind[y][x] == K_CRAG && (x < 3 || y < 3 || x > N - 4 || y > N - 4))
            {
                int least = (x == 1 || y == 1 || x == N - 2 || y == N - 2 ? 216 : 152) + LandRnd(x, y, s_salt + 10, 4) * 8;
                if (c->floor < least)
                    c->floor = least;
            }
            if (x == 1 || y == 1 || x == N - 2 || y == N - 2)
                c->ceil = c->floor;
        }
}

// ---------------------------------------------------------------------------
// Walking it

static void Walk(int hazards)
{
    static short qx[N * N], qy[N * N];
    int h = 0, t = 0, x, y, d;
    for (y = 0; y < N; y++)
        for (x = 0; x < N; x++)
            s_far[y][x] = -1;
    s_far[14][28] = 0;
    qx[t] = 28; qy[t++] = 14;
    while (h < t)
    {
        x = qx[h]; y = qy[h++];
        for (d = 0; d < 4; d++)
        {
            int nx = x + (d == 0) - (d == 1), ny = y + (d == 2) - (d == 3), s;
            const gh_cell_t *a = LandAt(x, y), *b;
            if (nx < 2 || ny < 2 || nx >= N - 2 || ny >= N - 2 || s_far[ny][nx] >= 0)
                continue;
            b = LandAt(nx, ny);
            s = b->floor - a->floor;
            if (s > 24 || s < -24 || b->land == LAND_CRAG || b->peak || (b->feat == FEAT_HAZARD && !hazards)
             || (b->stands && land_prop[ny][nx]))
                continue;
            s_far[ny][nx] = s_far[y][x] + 1;
            qx[t] = nx; qy[t++] = ny;
        }
    }
}

// Ground that no way leads to is rock.
static void CloseOff(const gh_moon_t *m)
{
    int x, y;
    Walk(1);
    for (y = 2; y < N - 2; y++)
        for (x = 2; x < N - 2; x++)
            if (land_kind[y][x] == K_GROUND && s_far[y][x] < 0)
            {
                gh_cell_t *c = LandAt(x, y);
                land_kind[y][x] = K_CRAG;
                c->feat = 0;
                c->floor += 64 + LandRnd(x, y, s_salt + 11, 4) * 8;
                c->light = m->light;
                Rock(m, c);
            }
}

// ---------------------------------------------------------------------------
// What stands on it

static int Ground(int x, int y)
{
    return x >= 3 && y >= 3 && x < N - 3 && y < N - 3 && land_kind[y][x] == K_GROUND && LandAt(x, y)->land == LAND_GROUND
        && !s_pool[y][x] && !LandAt(x, y)->peak;
}

// The way down: a level platform with a stair cut into it, a mast and two fires.
static void Stairs(const gh_moon_t *m)
{
    int cx = s_at[s_end].x, cy = s_at[s_end].y, x, y, g = LandAt(cx, cy)->floor;
    for (y = cy - 3; y <= cy + 3; y++)
        for (x = cx - 3; x <= cx + 3; x++)
        {
            gh_cell_t *c = LandAt(x, y);
            int in = abs(x - cx) <= 2 && abs(y - cy) <= 2;
            if (land_kind[y][x] == K_CRAG && !in)
                continue;
            if (!in)
            {
                c->floor = g;           // level ground round it
                land_h[y][x] = g / 8;
                continue;
            }
            LandPlate(x, y, g + 16, (x + y) & 1 ? FL_FLOOR4_8 : FL_AQF057);
            c = LandAt(x, y);
            c->side = c->riser = TX_STEP4;
            c->feat = 0;
            s_pool[y][x] = 0;
        }
    for (y = 1; y <= 3; y++)
    {
        gh_cell_t *c = LandAt(cx, cy - 2 + y);
        c->floor -= 24 * y;
        c->ff = FL_FLOOR4_8;
        c->side = c->riser = TX_STONE2;
        c->light = (m->light > 200 ? 200 : m->light) - 40 * y;
    }
    LandAt(cx, cy + 1)->feat = FEAT_GATE;
    gh_map.gates[3] = (gh_gate_t){ cx, cy + 1, PLACE_VAULT, 0, cx, cy - 2, 270, 0 };
    gh_map.exitx = cx;
    gh_map.exity = cy + 1;
    LandBlock(cx, cy + 2, 'm');
    GH_MapAddThing(cx, cy + 2, 48, 0);
    land_prop[cy + 2][cx] = 1;
    for (x = -2; x <= 2 && !s_byhand; x += 4)
    {
        GH_MapAddThing(cx + x, cy - 2, GH_BRAZIER, 0);
        LandAt(cx + x, cy - 2)->stands = 40;
        land_prop[cy - 2][cx + x] = 1;
    }
}

// The ledge over the vault where the cave comes out: a hatch, room to look about,
// and a step down. In the rock at the edge of the clearing, on a side that has some.
static void Harden(const gh_moon_t *m, int x, int y, int floor)
{
    gh_cell_t *c = LandAt(x, y);
    if (land_kind[y][x] == K_CRAG)
        return;
    land_kind[y][x] = K_CRAG;
    s_pool[y][x] = 0;
    c->feat = 0;
    c->light = m->light;
    c->floor = floor + LandRnd(x, y, s_salt + 12, 4) * 8;
    Rock(m, c);
}

static int Ledge(const gh_moon_t *m)
{
    static const signed char across[] = { 0, 2, -2, 3, -3 };
    int first = R(4), k, i, j, d;
    for (k = 0; k < 4 * 5 * 3; k++)
    {
        int dir = (first + k) & 3, dx = (dir == 0) - (dir == 2), dy = (dir == 1) - (dir == 3), sx = dy != 0, sy = dx != 0;
        int cx = s_at[s_end].x + sx * across[k / 4 % 5], cy = s_at[s_end].y + sy * across[k / 4 % 5], g, ok = 1;
        d = 6 + (k / 20 == 1) - (k / 20 == 2);
        // (hx, hy): the hatch, four cells into the rock, or what becomes rock now.
        {
            int hx = cx + dx * (d + 3), hy = cy + dy * (d + 3);
            if (hx < 5 || hy < 5 || hx >= N - 5 || hy >= N - 5)
                continue;
            for (i = -1; i <= 3 && ok; i++)         // along, from behind the hatch to the edge
                for (j = -2; j <= 2 && ok; j++)     // and across
                    if (land_kind[hy - dy * i + sy * j][hx - dx * i + sx * j] == K_KEEP)
                        ok = 0;
            // The foot of it: the clearing's own ground.
            if (!ok || !Ground(hx - dx * 4, hy - dy * 4) || !Ground(hx - dx * 5, hy - dy * 5))
                continue;
            g = LandAt(hx - dx * 4, hy - dy * 4)->floor;
            if (abs(LandAt(hx - dx * 5, hy - dy * 5)->floor - g) > 16)
                continue;
            for (i = -1; i <= 2; i++)
                for (j = -2; j <= 2; j++)
                    Harden(m, hx - dx * i + sx * j, hy - dy * i + sy * j, g + 104);
            for (i = 0; i <= 2; i++)
                for (j = -1; j <= 1; j++)
                {
                    int x = hx - dx * i + sx * j, y = hy - dy * i + sy * j;
                    LandPlate(x, y, g + 48, i == 0 && j == 0 ? FL_AQF068 : FL_AQF026);
                    LandAt(x, y)->side = m->rock;
                    LandAt(x, y)->riser = TX_STEP4;
                    LandAt(x, y)->feat = 0;
                    s_pool[y][x] = 0;
                }
            for (j = -1; j <= 1; j++)
            {
                int x = hx - dx * 3 + sx * j, y = hy - dy * 3 + sy * j;
                if (j == 0)
                {
                    LandPlate(x, y, g + 24, FL_STEP2);
                    LandAt(x, y)->feat = 0;
                }
            }
            // Rock at its back, high enough to belong there.
            for (i = -1; i <= 2; i++)
                for (j = -2; j <= 2; j++)
                {
                    int x = hx - dx * i + sx * j, y = hy - dy * i + sy * j;
                    if ((i == -1 || abs(j) == 2) && land_kind[y][x] == K_CRAG && LandAt(x, y)->floor < g + 104)
                        LandAt(x, y)->floor = g + 104 + LandRnd(x, y, s_salt + 13, 4) * 8;
                }
            LandAt(hx, hy)->feat = FEAT_GATE;
            LandAt(hx, hy)->riser = TX_AQPIPE10;
            gh_map.gates[1] = (gh_gate_t){ hx, hy, PLACE_MOON_CAVE, 1, hx - dx * 2, hy - dy * 2, ((dir + 2) & 3) * 90, 1 };
            return 1;
        }
    }
    return 0;
}

// The way into the cave: a cut in the rock north of a clearing, roofed over.
static int Mouth(const gh_moon_t *m)
{
    int tries, k, x, y, i;
    for (tries = 0; tries < 60; tries++)
    {
        int p = R(PLACES), mx, top, g, ok = 1;
        if (p == START || p == s_end || s_at[p].depth < (tries < 40 ? 2 : 1) || s_at[p].depth > s_at[s_end].depth)
            continue;
        mx = s_at[p].x + R(5) - 2;
        for (y = s_at[p].y; y < N - 9 && Ground(mx, y) && Ground(mx + 1, y); y++) {}
        if (y - s_at[p].y < 2 || y >= N - 9 || mx < 6 || mx > N - 8)
            continue;
        g = LandAt(mx, y - 1)->floor;
        for (k = y - 2; k < y + 6 && ok; k++)
            for (x = mx - 2; x <= mx + 3 && ok; x++)
            {
                int way = x == mx || x == mx + 1;
                if (land_kind[k][x] == K_KEEP || (k < y && way && (!Ground(x, k) || abs(LandAt(x, k)->floor - g) > 8)))
                    ok = 0;
            }
        // Nothing that anyone walks on becomes rock, but for a stray cell.
        for (k = y, i = 0; k < y + 5 && ok; k++)
            for (x = mx - 2; x <= mx + 3; x++)
                i += land_kind[k][x] == K_GROUND;
        if (!ok || i > 9)
            continue;
        for (k = y; k < y + 5; k++)
            for (x = mx - 2; x <= mx + 3; x++)
                Harden(m, x, k, g + 72);
        for (k = y - 2; k < y; k++)
            LandAt(mx, k)->floor = LandAt(mx + 1, k)->floor = g;
        top = g + 208;
        for (k = y; k < y + 3; k++)
            for (x = mx; x <= mx + 1; x++)
            {
                int in = k - y + 1;
                LandRoofed(x, k, g, g + 104 - in * 8, m->soil[0], m->cavefloor, m->rock, (m->light > 176 ? 176 : m->light) - in * 24);
                LandAt(x, k)->riser = m->riser[0];
                if (k == y + 2)
                    LandAt(x, k)->feat = FEAT_GATE;
            }
        // The rock round it is as high as its roof and touches the sky there; so does the
        // sky over the ground before it (see Roofs in gh_outdoor.c).
        for (k = y - 1; k < y + 4; k++)
            for (x = mx - 1; x <= mx + 2; x++)
            {
                gh_cell_t *c = LandAt(x, k);
                int beside = (x == mx || x == mx + 1) || (k >= y && k < y + 3);
                if (c->cf != FL_F_SKY1)
                    continue;
                if (land_kind[k][x] == K_CRAG)
                    c->floor = top;
                if (c->floor >= top || beside)
                    c->ceil = top;
            }
        gh_map.gates[0] = (gh_gate_t){ mx, y + 2, PLACE_MOON_CAVE, 0, mx, y - 1, 270, 0 };
        gh_map.gates[2] = gh_map.gates[0];
        gh_map.gates[2].x++;
        for (i = 1; i <= 2; i++)            // a fire on either side says that somebody has been here
            if (Ground(mx - 1, y - i) && !land_prop[y - i][mx - 1])
            {
                GH_MapAddThing(mx - 1, y - i, GH_BRAZIER, 0);
                LandAt(mx - 1, y - i)->stands = 40;
                land_prop[y - i][mx - 1] = 1;
                break;
            }
        return 1;
    }
    return 0;
}

// Something big in a dead end, and the survey's weapon by it.
static const char *const s_wreck[] = { " xx ", "xyx ", " yxy", "  y " };
static const char *const s_stores[] = { "21 ", "221", " 1 " };
static const char *const s_hull[] = { "x  x", "xyyx", "x  x" };

static int Free(int p, int reach, int *fx, int *fy)
{
    int t;
    for (t = 0; t < 60; t++)
    {
        int x = s_at[p].x + R(2 * reach + 1) - reach, y = s_at[p].y + R(2 * reach + 1) - reach;
        if (!Ground(x, y) || land_prop[y][x] || s_far[y][x] < 0 || s_near[y][x] != p || LandInside(x, y, 21, 3, 35, 18))
            continue;
        *fx = x; *fy = y;
        land_prop[y][x] = 1;
        return 1;
    }
    return 0;
}

static int Put(int p, int reach, int type, int angle)
{
    int x, y;
    if (!Free(p, reach, &x, &y))
        return 0;
    GH_MapAddThing(x, y, type, angle);
    return 1;
}

static int s_landmark, s_camp;

// Something that lies or stands just there, if there is room for it.
static int Bare(int x, int y)
{
    return LandInside(x, y, 2, 2, N - 3, N - 3) && Ground(x, y) && !land_prop[y][x] && LandAt(x, y)->feat == FEAT_NONE && LandAt(x, y)->ceil >= LAND_SKYTOP;
}

static int Lay(int x, int y, int type)
{
    if (!Bare(x, y))
        return 0;
    LandProp(x, y, type, 0);
    land_prop[y][x] = 1;
    return 1;
}

static void Landmark(void)
{
    int p, best = -1, x, y;
    for (p = 0; p < START; p++)
        if (p != s_end && s_at[p].ways == 1 && (best < 0 || s_at[p].depth > s_at[best].depth) && s_at[p].depth <= s_at[s_end].depth + 1)
            best = p;
    if (best < 0)
        best = s_at[SIDE_W].depth > s_at[SIDE_E].depth ? SIDE_W : SIDE_E;
    s_landmark = best;
    x = s_at[best].x; y = s_at[best].y;
    if (!LandInside(x, y, 7, 7, N - 8, N - 8))
        return;
    switch (gh_run.look)
    {
        case MOON_PALE: LandOnSlab(x, y, 9106); break;
        case MOON_SALT: LandOnSlab(x, y, 9105); break;
        case MOON_FEN: LandStamp(s_stores, 3, x - 1, y + 1); break;
        case MOON_SCRAP: LandStamp(s_hull, 3, x - 2, y + 1); break;
        default: LandStamp(s_wreck, 4, x - 2, y + 1); break;
    }
    // And round it what tells what it was: a garden, a tower that fell silent, a pump house,
    // a store that drowned, a breaker's yard, the survey's furthest mast.
    {
        static const struct { signed char look, dx, dy; short type; } round[] = {
            { MOON_PALE, 3, 1, 9104 }, { MOON_PALE, 3, -1, 9104 }, { MOON_PALE, -3, 0, 9120 }, { MOON_PALE, -2, -2, 9120 },
            { MOON_CINDER, 3, 2, 9103 }, { MOON_CINDER, 3, -1, 9107 }, { MOON_CINDER, -3, 2, 9102 },
            { MOON_SALT, 3, 0, 9100 }, { MOON_SALT, -3, 1, 9102 }, { MOON_SALT, -3, -1, 9107 }, { MOON_SALT, 2, -3, 9107 },
            { MOON_FEN, 3, 2, 9101 }, { MOON_FEN, -3, 1, 9107 }, { MOON_FEN, 3, -1, 9107 },
            { MOON_SCRAP, 3, 1, 9101 }, { MOON_SCRAP, -3, 2, 9100 }, { MOON_SCRAP, 3, -2, 9107 }, { MOON_SCRAP, -3, -1, 9107 }, { MOON_SCRAP, 0, -3, 9102 },
            { MOON_NIGHT, 3, 1, 9103 }, { MOON_NIGHT, -3, 1, 9102 }, { MOON_NIGHT, 2, -2, 9107 },
        };
        int i;
        for (i = 0; i < (int)(sizeof(round) / sizeof(round[0])); i++)
            if (round[i].look == gh_run.look)
                Lay(x + round[i].dx, y + round[i].dy, round[i].type);
    }
}

// The relic that stands alone, on a cut stone by the landmark.
static int Lone(void)
{
    int t, i, x, y;
    for (t = 0; t < 40; t++)
    {
        int ok = 1;
        if (!Free(s_landmark, 4, &x, &y))
            return 0;
        for (i = 0; i < 9; i++)
            if (!Ground(x + i % 3 - 1, y + i / 3 - 1) || abs(LandAt(x + i % 3 - 1, y + i / 3 - 1)->floor - LandAt(x, y)->floor) > 8)
                ok = 0;
        if (!ok)
            continue;
        LandPlate(x, y, LandAt(x, y)->floor + 16, FL_AQF057);
        LandAt(x, y)->side = LandAt(x, y)->riser = TX_STONE2;
        LandAt(x, y)->feat = FEAT_NONE;
        LandAt(x, y)->light = 255;
        GH_MapAddThing(x, y, GH_RELICS + (gh_run.lone & 15) - 1, 270);
        return 1;
    }
    return 0;
}

// Halfway to the vault somebody has stopped before him. What is left there follows how far
// he has come, not which moon it is (AtCamp in gh_rpg.c has the words).
static void Camp(void)
{
    static const struct { signed char moon, dx, dy; short type; } left[] = {
        { 1, 1, 1, GH_SHEETS }, { 1, -1, 0, GH_BED }, { 1, 2, 0, 9107 }, { 1, -2, -2, 9122 }, { 1, 2, -2, 9122 },
        { 2, 1, 1, GH_RECORDER }, { 2, -1, 0, GH_BED }, { 2, 1, -1, GH_CUPS }, { 2, -2, 2, 9122 },
        { 3, 1, 1, 9122 }, { 3, 2, 0, 9107 }, { 3, -1, 1, GH_SHEETS }, { 3, -2, 0, 9103 },
        { 4, -1, 0, GH_BED }, { 4, 1, -1, GH_CUPS }, { 4, 2, 1, 9107 },
        { 5, -1, 0, GH_BED }, { 5, 2, 0, GH_BED }, { 5, 0, -1, GH_CUPS }, { 5, 2, 2, 9107 },
    };
    int p = s_end, k, x, y, cx = 0, cy = 0, most = 0;
    for (k = s_at[s_end].depth / 2; k > 0 && s_at[p].from >= 0; k--)
        p = s_at[p].from;
    s_camp = p;
    if (gh_run.moon >= GH_GAME_MOONS - 1)
        return;                     // the last one is under the ground
    // Where the most of it finds room, as near the middle of the clearing as may be.
    for (y = s_at[p].y - 4; y <= s_at[p].y + 4; y++)
        for (x = s_at[p].x - 4; x <= s_at[p].x + 4; x++)
        {
            int room = Bare(x, y) ? 100 - LandDist(x, y, s_at[p].x, s_at[p].y) / 32 : 0;
            for (k = 0; room && k < (int)(sizeof(left) / sizeof(left[0])); k++)
                if (left[k].moon == gh_run.moon && Bare(x + left[k].dx, y + left[k].dy)
                 && abs(LandAt(x + left[k].dx, y + left[k].dy)->floor - LandAt(x, y)->floor) <= 8)
                    room += 20;
            if (room > most)
                most = room, cx = x, cy = y;
        }
    if (!most)
        return;
    Lay(cx, cy, gh_run.moon == 3 ? GH_ASH : GH_RING);
    if (gh_run.moon != 3)
        GH_MapAddThing(cx, cy, GH_CAMPFIRE, 0);
    for (k = 0; k < (int)(sizeof(left) / sizeof(left[0])); k++)
        if (left[k].moon == gh_run.moon)
            Lay(cx + left[k].dx, cy + left[k].dy, left[k].type);
    for (y = cy - 3; y <= cy + 3; y++)              // near enough to see what it is
        for (x = cx - 3; x <= cx + 3; x++)
            if (LandInside(x, y, 1, 1, N - 2, N - 2) && Ground(x, y) && LandAt(x, y)->feat == FEAT_NONE)
                LandAt(x, y)->feat = FEAT_CAMP;
}

static void Boulders(const gh_moon_t *m)
{
    int x, y, i;
    for (y = 4; y < N - 4; y++)
        for (x = 4; x < N - 4; x++)
        {
            gh_cell_t *c = LandAt(x, y);
            int ok = Ground(x, y) && LandRnd(x, y, s_salt + 15, 100) < (gh_run.look == MOON_PALE ? 14 : 7) && !LandInside(x, y, 18, 2, 38, 20);
            for (i = 0; i < 25 && ok; i++)
            {
                int nx = x + i % 5 - 2, ny = y + i / 5 - 2, close = abs(nx - x) < 2 && abs(ny - y) < 2;
                if (land_kind[ny][nx] == K_KEEP || (close && (!Ground(nx, ny) || land_prop[ny][nx])))
                    ok = 0;
            }
            if (!ok)
                continue;
            Rock(m, c);
            c->floor += 32 + LandRnd(x, y, s_salt + 16, 3) * 8;
            c->peak = 8 + LandRnd(x, y, s_salt + 17, 3) * 8;
        }
}

// Who and what is there, place by place.
static void Settle(const gh_moon_t *m, int n)
{
    static const short ammo[] = { 2007, 2007, 2008, 2008, 2048, GH_BOLTS, GH_BOLTS, GH_CRYSTAL, GH_CRYSTAL, GH_CRYSTAL };
    static const short best[] = { 2013, 2019, 2018, 2023, 2022, 2024, 38, 39, 2049, 2045 };
    int p, i, far = 1, gift = R(10);
    for (p = 0; p < START; p++)
        if (s_at[p].depth > far)
            far = s_at[p].depth;
    for (p = 0; p < START; p++)
    {
        int k = (s_at[p].depth - 1) * 4 / far + R(2) - (n < 3 && R(2)), more = n / 3;
        if (k > 3) k = 3;
        if (k < 0) k = 0;
        if (p != s_camp && p != s_end)
        {
            Put(p, 4, m->packs[k].lead, R(4) * 90);
            for (i = 0; i < m->packs[k].n + more; i++)
                Put(p, 5, m->packs[k].pack, R(4) * 90);
        }
        for (i = 0; i < 2; i++)
            Put(p, 5, ammo[R(sizeof(ammo) / sizeof(ammo[0]))], 0);
        Put(p, 5, R(3) ? 2014 : 2011, 0);
        if (s_at[p].ways == 1 && p != s_end)        // a dead end is worth the walk
            Put(p, 5, best[gift++ % 10], 0);
        else if (R(3) == 0)
            Put(p, 5, 2012, 0);
        if (p == s_landmark)
            Put(p, 4, m->weapon, 0);
        if (p == s_camp)
        {
            Put(p, 4, 2012, 0);
            Put(p, 4, 2048, 0);
        }
    }
    // Round the way down.
    Put(s_end, 6, m->guard, 270);
    for (i = 0; i < 3 + n / 2; i++)
        Put(s_end, 7, i & 1 ? m->packs[2].lead : m->packs[2].pack, 270);
    Put(s_end, 7, m->packs[3].lead, 270);
}

// Loose rock and dry growth. What blocks the way stands only where all round it is free.
static void Litter(const gh_moon_t *m)
{
    int x, y, i, pass, green = gh_run.look == MOON_FEN, bare = gh_run.look == MOON_PALE || gh_run.look == MOON_CINDER || gh_run.look == MOON_NIGHT;
    (void)m;
    for (pass = 0; pass < 2; pass++)
        for (y = 3; y < N - 3; y++)
            for (x = 3; x < N - 3; x++)
            {
                int n = LandRnd(x, y, s_salt + 21 + pass, 1000), clear = 1;
                if (gh_map.nthings > 280 || !Ground(x, y) || land_prop[y][x] || LandAt(x, y)->cf != FL_F_SKY1 || LandAt(x, y)->feat != FEAT_NONE
                 || LandInside(x, y, 20, 2, 36, 18) || LandAt(x, y)->ceil < LAND_SKYTOP)
                    continue;
                if (pass)       // small things, stepped over
                {
                    if (n < 40 && gh_run.look != MOON_PALE)     // the stones are brown
                        LandProp(x, y, n & 1 ? 9111 : 9113, 0);
                    else if (n < (green ? 120 : bare ? 0 : 90))
                        LandProp(x, y, n % 3 ? 9121 : 9120, 0);
                    continue;
                }
                for (i = 0; i < 9; i++)
                {
                    int nx = x + i % 3 - 1, ny = y + i / 3 - 1;
                    if (!Ground(nx, ny) || land_prop[ny][nx] || abs(LandAt(nx, ny)->floor - LandAt(x, y)->floor) > 24)
                        clear = 0;
                }
                if (n < 34 && clear && gh_run.look != MOON_PALE)
                {
                    static const short rocks[] = { 9110, 9112, 9114, 9115 };
                    LandProp(x, y, rocks[n % 4], 0);
                }
            }
}

static int Alone(int x, int y)
{
    int i;
    for (i = 0; i < 9; i++)
        if (!Ground(x + i % 3 - 1, y + i / 3 - 1) || land_prop[y + i / 3 - 1][x + i % 3 - 1]
         || abs(LandAt(x + i % 3 - 1, y + i / 3 - 1)->floor - LandAt(x, y)->floor) > 24)
            return 0;
    return 1;
}

// To either side of the last stretch: seven bowls, and one of them is out.
static void Avenue(void)
{
    int i;
    for (i = 0; i < 7; i++)
    {
        int x = AVENUE_X + (i & 1 ? 2 : -2), y = AVENUE_Y0 + 2 + i / 2 * 3;
        // The stairs take some of the room: the last one stands where one can walk all round it.
        for (; i == 6 && y > AVENUE_Y0 + 8 && !Alone(x, y); y -= x > AVENUE_X, x = 2 * AVENUE_X - x) {}
        if (!Ground(x, y) || land_prop[y][x])
            continue;
        GH_MapAddThing(x, y, i == 6 ? GH_DARKBOWL : GH_BRAZIER, 0);
        LandAt(x, y)->stands = 40;
        land_prop[y][x] = 1;
    }
}

// Where the sun never comes up, the way to the vault is lit: a fire in every clearing
// on it, and light on the ground round every fire there is.
static void Fires(void)
{
    int p, i, x, y, t;
    if (s_byhand)
        Avenue();
    for (p = s_at[s_end].from; p >= 0 && p != START; p = s_at[p].from)
        for (t = 0; t < 40 && p != s_camp; t++)
        {
            x = s_at[p].x + R(5) - 2;
            y = s_at[p].y + R(5) - 2;
            if (!Ground(x, y) || land_prop[y][x])
                continue;
            GH_MapAddThing(x, y, GH_BRAZIER, 0);
            LandAt(x, y)->stands = 40;
            land_prop[y][x] = 1;
            break;
        }
    for (i = 0; i < gh_map.nthings; i++)
        for (y = gh_map.things[i].y - 4; y <= gh_map.things[i].y + 4; y++)
            for (x = gh_map.things[i].x - 4; x <= gh_map.things[i].x + 4; x++)
            {
                int light = 248 - LandDist(x, y, gh_map.things[i].x, gh_map.things[i].y) * 5 / 2;
                if ((gh_map.things[i].type != GH_BRAZIER && gh_map.things[i].type != GH_CAMPFIRE) || x < 1 || y < 1 || x >= N - 1 || y >= N - 1)
                    continue;
                light = light / 16 * 16;            // rings, so that the ground stays in few pieces
                if (LandAt(x, y)->light < light)
                    LandAt(x, y)->light = light;
            }
}

// Can it be played? From the ship to the vault without a burn, to the cave, down from
// the ledge, and to everything that lies about; the vault is a walk away; and nowhere
// can he drop to a spot he can't walk out of.
static int Works(const gh_moon_t *m)
{
    const gh_gate_t *mouth = &gh_map.gates[0], *hatch = &gh_map.gates[1];
    int i, x, y, d;
    Walk(0);
    if (s_far[gh_map.exity][gh_map.exitx] < 0) BAD(3);
    if (s_far[gh_map.exity][gh_map.exitx] < (m->crags ? 34 : 44)) BAD(4);
    if (s_far[mouth->ay][mouth->ax] < 0 || s_far[mouth->y][mouth->x] < 0) BAD(5);
    if (s_far[hatch->ay][hatch->ax] < 0) BAD(6);
    for (i = 0; i < gh_map.nthings; i++)
        if ((GH_GenPickup(gh_map.things[i].type) || (gh_map.things[i].type >= GH_RELICS && gh_map.things[i].type < GH_BED)) && s_far[gh_map.things[i].y][gh_map.things[i].x] < 0)
            BAD(7);
    for (y = 2; y < N - 2; y++)
        for (x = 2; x < N - 2; x++)
            for (d = 0; d < 4 && s_far[y][x] >= 0; d++)
            {
                int nx = x + (d == 0) - (d == 1), ny = y + (d == 2) - (d == 3);
                const gh_cell_t *a = LandAt(x, y), *b = LandAt(nx, ny);
                if (!b->solid && !a->rail && b->floor < a->floor - 24 && s_far[ny][nx] < 0 && b->feat != FEAT_HAZARD)
                    BAD(7);
            }
    Walk(1);
    for (y = 2; y < N - 2; y++)
        for (x = 2; x < N - 2; x++)
            if (land_kind[y][x] == K_GROUND && s_far[y][x] < 0 && !LandAt(x, y)->peak && !land_prop[y][x])
                BAD(7);
    return 1;
}

static int Draw(const gh_moon_t *m, int n)
{
    int i;
    GH_MapClear(N, N);
    memset(land_prop, 0, sizeof(land_prop));
    gh_map.outdoor = 1;
    gh_map.sky = SKY_MADE;
    gh_map.door_tex = TX_DOOR3;
    gh_map.frame_tex = TX_METAL2;
    gh_map.step_tex = TX_STEP4;
    if (!Plan(m)) BAD(0);
    Lie(m);
    Cells(m);
    LandPad();
    CloseOff(m);
    Stairs(m);
    if (!Ledge(m)) BAD(1);
    if (!Mouth(m)) BAD(2);
    CloseOff(m);        // what those have cut off, too: a pocket between rocks is a trap at full speed
    gh_map.ngates = 4;
    Landmark();
    Camp();
    Boulders(m);
    if (gh_run.look == MOON_NIGHT || gh_run.moon >= GH_GAME_MOONS - 1)
        Fires();
    if (s_byhand)
        Seed(gh_run.seed * 3266489917u ^ (unsigned)gh_moon_tries);      // who and what is there is each game's own
    LandSteepen();
    Walk(0);
    GH_MapAddThing(28, 14, 1, 90);
    gh_map.startx = 28;
    gh_map.starty = 14;
    if (!Lone()) BAD(7);
    Settle(m, n);
    for (i = 0; i < gh_map.nthings; i++)
        land_prop[gh_map.things[i].y][gh_map.things[i].x] = 1;
    Litter(m);
    return Works(m);
}

void GH_MoonSurface(void)
{
    const gh_moon_t *m = &gh_moons[gh_run.look];
    unsigned int seed = gh_run.seed * 2654435761u ^ (unsigned)gh_run.look * 40503u ^ 0x2545f491u;
    s_byhand = gh_run.look == MOON_NIGHT && gh_run.moon >= GH_GAME_MOONS - 1;
    if (s_byhand)
        seed = 0x51ed2705u;         // the same ground in every game
    for (gh_moon_tries = 1; gh_moon_tries < 400; gh_moon_tries++)
    {
        Seed(seed + (s_byhand ? HAND_GROUND : gh_moon_tries) * 7919u);
        s_salt = 100 + R(30000);
        if (Draw(m, gh_run.moon))
            return;
    }
    I_Error("GH_MoonSurface: no surface for seed %u, moon %d", gh_run.seed, gh_run.look);
}

// ---------------------------------------------------------------------------
// The way off. A stair comes up from the vault into a cut in the rock, and at the end of it
// stands a ship on its pad: FEAT_EXIT. The pad and what is round it are those of the landing
// place, and lie in a hollow of their own, so the scene of leaving fits here too. It looks
// out on nothing else, but for the last moon, where the rock on one side stops short: the
// pad lies higher there, on a shelf over the landing place, which is laid out as it is in
// LastPlan, with the ship on it. Nobody lives here and nothing is lost by leaving.

enum { CUT_Y0 = 20, CUT_Y1 = 28 };      // the cut, three cells wide, and the stair at its end

static void Open(int x, int y, int h)
{
    land_kind[y][x] = K_GROUND;
    land_h[y][x] = h;
    s_pool[y][x] = 0;
}

// Round whatever is open: rock, four cells of it, higher the further off. Then nothing.
static void Enclose(void)
{
    static unsigned char far[N][N];
    int x, y, i, j, d;
    for (y = 0; y < N; y++)
        for (x = 0; x < N; x++)
        {
            far[y][x] = 9;
            for (i = -5; i <= 5; i++)
                for (j = -5; j <= 5; j++)
                    if (x + i >= 0 && y + j >= 0 && x + i < N && y + j < N && land_kind[y + j][x + i] == K_GROUND)
                    {
                        d = abs(i) > abs(j) ? abs(i) : abs(j);
                        if (d < far[y][x])
                            far[y][x] = d;
                    }
        }
    for (y = 1; y < N - 1; y++)
        for (x = 1; x < N - 1; x++)
        {
            gh_cell_t *c = LandAt(x, y);
            int edge = far[y][x] == 5 || x == 1 || y == 1 || x == N - 2 || y == N - 2, least = 0;
            if (far[y][x] > 5)
            {
                c->solid = 1;
                continue;
            }
            if (!far[y][x])
                continue;
            for (i = -1; i <= 1; i++)       // no lower than what it stands beside
                for (j = -1; j <= 1; j++)
                    if (land_kind[y + j][x + i] == K_GROUND && land_h[y + j][x + i] * 8 > least)
                        least = land_h[y + j][x + i] * 8;
            if (far[y][x] > 1)
                least = s_byhand ? 96 : 0;
            c->floor = least + 112 + 24 * far[y][x] + LandRnd(x, y, s_salt + 10, 5) * 8;
            if (edge)
                c->ceil = c->floor;
        }
}

void GH_MoonExit(void)
{
    gh_moon_t own = gh_moons[gh_run.look];
    const gh_moon_t *m = &own;
    const int last = GH_LastMoon(), ox = last ? EXIT_OX : 0, oy = last ? EXIT_OY : 0, up = last ? EXIT_UP : 0;
    const int end = CUT_Y1 + oy + 8 * last;     // where the stair comes up
    int x, y, i;

    if (gh_run.look == MOON_OCHRE)      // which is laid out by hand, in gh_outdoor.c: as the ground is there
    {
        static const unsigned char soil[3] = { FL_FLAT5_5, FL_RROCK09, FL_RROCK16 }, riser[3] = { TX_GHSAND, TX_GHSOIL, TX_GHROUGH };
        memcpy(own.soil, soil, 3);
        memcpy(own.riser, riser, 3);
        own.rock = TX_ZIMMER5;
        own.rocktop = FL_RROCK16;
        own.light = 224;
    }
    s_byhand = last;
    Seed((last ? 0x51ed2705u : gh_run.seed * 2654435761u ^ (unsigned)gh_run.look * 40503u ^ 0x1b873593u) + (last ? HAND_GROUND : 1) * 7919u);
    s_salt = 100 + R(30000);
    GH_MapClear(N, N);
    memset(land_prop, 0, sizeof(land_prop));
    memset(s_pool, 0, sizeof(s_pool));
    gh_map.outdoor = 1;
    gh_map.sky = gh_run.look == MOON_OCHRE ? SKY_OUTDOOR : SKY_MADE;
    gh_map.door_tex = TX_DOOR3;
    gh_map.frame_tex = TX_METAL2;
    gh_map.step_tex = TX_STEP4;
    if (last)
    {
        LastPlan();
        Lie(m);
        for (y = 0; y < N; y++)             // of all that only the landing place
            for (x = 0; x < N; x++)
                if (x < 12 || y > 27 || x > 36)
                    land_kind[y][x] = K_CRAG;
    }
    else
        for (y = 0; y < N; y++)
            for (x = 0; x < N; x++)
                land_kind[y][x] = K_CRAG, land_h[y][x] = 0;
    for (y = 2; y < CUT_Y0; y++)            // the hollow
        for (x = 21; x <= 35; x++)
            if ((x > 26 && x < 30) || LandInside(x, y, 21, 3, 35, 17) || LandNoise(x, y, 4, s_salt + 3) > 96)
                Open(x + ox, y + oy, up / 8);
    for (y = CUT_Y0 + oy; y <= end; y++)
        for (x = 27; x <= 29; x++)
            if (y <= end - 3 || x == 28)
                Open(x + ox, y, up / 8);
    if (last)
    {
        // The open side, and a way down to the other ship.
        for (y = 17; y <= 29; y++)
            for (x = 24; x < 27 + ox; x++)
                if (land_kind[y][x] != K_GROUND || x > 33)
                    Open(x, y, x > 34 ? up / 8 : x < 28 ? 0 : (x - 27) * up / 8 / 8);
    }
    Cells(m);
    Enclose();
    LandPadAt(ox, oy, up);
    if (last)
        LandPad();
    for (i = 1; i <= 3; i++)                // up out of the ground
    {
        gh_cell_t *c = LandAt(28 + ox, end - 3 + i);
        c->floor -= 24 * i;
        c->ff = FL_FLOOR4_8;
        c->side = c->riser = TX_STONE2;
        c->light = (m->light > 200 ? 200 : m->light) - 40 * i;
        c->feat = i == 3 ? FEAT_GATE : FEAT_NONE;
    }
    gh_map.gates[0] = (gh_gate_t){ 28 + ox, end, PLACE_VAULT, last ? 1 : 2, 28 + ox, end - 4, 270, 0 };
    gh_map.ngates = 1;
    gh_map.startx = 28 + ox;
    gh_map.starty = end - 4;
    gh_map.exitx = 28 + ox;
    gh_map.exity = 13 + oy;
    GH_MapAddThing(gh_map.startx, gh_map.starty, 1, 270);
    for (i = 0; i <= last; i++)             // stepping up to a ship
    {
        int dx = i ? 0 : ox, dy = i ? 0 : oy;
        for (y = 6; y <= 16; y++)
            for (x = 25; x <= 31; x++)
                if ((y == 13) || (abs(x - 28) == 3 && y <= 12))
                    LandAt(x + dx, y + dy)->feat = i ? FEAT_HOME : last ? FEAT_ON : FEAT_EXIT;
                else if (last && y > 13 && abs(x - 28) < 2)
                    LandAt(x + dx, y + dy)->feat = i ? FEAT_SIGNHOME : FEAT_SIGNON;
    }
    if (last)
        for (i = 0; i < 4; i++)             // both with their lamps on
        {
            int lx = (i & 1 ? 32 : 24) + (i & 2 ? 0 : ox), ly = 14 + (i & 2 ? 0 : oy);
            GH_MapAddThing(lx, ly, 9107, 0);
            land_prop[ly][lx] = 1;
            for (y = ly - 11; y <= ly + 10; y++)
                for (x = lx - 11; x <= lx + 11; x++)
                {
                    int d = LandDist(x, y, lx, ly), lit = d < 45 ? 248 : d < 75 ? 212 : d < 105 ? 172 : 0;       // few steps, for few pieces
                    if (x > 0 && y > 0 && x < N - 1 && y < N - 1 && LandAt(x, y)->light < lit)
                        LandAt(x, y)->light = lit;
                }
        }
    LandSteepen();
}
