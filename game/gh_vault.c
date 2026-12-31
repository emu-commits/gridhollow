// Gridhollow deep vaults: what lies under the light of every moon.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// How it works
// - From the bottom up: the stairs, six chambers on a grid, two by three, the keeper's
//   hall, and behind it the beacon under a shaft that is open to the sky. Past the
//   beacon a stair goes on down (PLACE_DEEP, GH_DeepCave in gh_cave.c).
// - The chambers make a ring. The stairs come in at one of the lower three and the hall
//   opens off one of the upper three, so there are always two ways round and no way that
//   ends in a wall. No keys. One chamber off the straight way holds a relic on a plinth.
// - Everything is cut square and laid on a grid, by the same hand on every moon; the moon
//   shows in the rock between, in its pools and in who lives there (gh_moons).
// - What the chambers look like, where the stairs are and who waits where is drawn from
//   the run's seed, the moon, and gh_run.shift: after a death it is another vault.
// - The slab before the beacon goes up when the keeper is dead (gh_keeper.c).
// - What depends on more than that is added when he first walks in, not here: who wears
//   his relic, and what the marks bring (GH_FallStock in gh_fall.c). So the level built
//   from a saved run is always the same.

#include <stdlib.h>
#include <string.h>

#include "gh_ahead.h"
#include "gh_boss.h"
#include "gh_gen.h"
#include "gh_level.h"
#include "gh_moon.h"
#include "gh_place.h"
#include "gh_rpg.h"

enum { W = 45, H = 55, MID = 22 };
enum { CH_W = 9, CH_H = 7 };                            // a chamber
enum { HALL_X = 8, HALL_Y = 28, HALL_W = 29, HALL_H = 15 };
enum { ROOM_HALL = 7, ROOM_BEACON = 8 };

static const signed char s_colx[3] = { 6, 18, 30 }, s_rowy[2] = { 8, 18 };

static char s_ch[H][W];             // '#' rock, else what stands on the floor
static signed char s_h[H][W];       // floor, in units of 8
static unsigned char s_room[H][W], s_taken[H][W];

static unsigned int s_r;
static int R(int n)
{
    s_r ^= s_r << 13; s_r ^= s_r >> 17; s_r ^= s_r << 5;
    return n > 0 ? (int)((s_r >> 7) % (unsigned)n) : 0;
}

// = floor   o pillar   ~ the moon's pool   - a step up   F a bowl of fire
// The middle three cells of every side stay free: there the ways come in.
#define KINDS 9
static const char *const s_kinds[KINDS][CH_H] = {
    { "=========", "==o===o==", "=========", "====F====", "=========", "==o===o==", "=========" },
    { "F=======F", "=========", "===~~~===", "===~~~===", "===~~~===", "=========", "F=======F" },
    { "=========", "=o=====o=", "=o=====o=", "=========", "=o=====o=", "=o=====o=", "====F====" },
    { "F=======F", "==-----==", "==-----==", "==-----==", "==-----==", "==-----==", "=========" },
    { "=========", "=F=====F=", "===ooo===", "===ooo===", "===ooo===", "=========", "=========" },
    { "o=======o", "=========", "==o======", "====F====", "======o==", "=========", "o=======o" },
    { "=========", "~~=====~~", "~~=====~~", "====F====", "~~=====~~", "~~=====~~", "=========" },
    { "oo=====oo", "o===F===o", "=========", "=========", "=========", "o=======o", "oo=====oo" },
    { "=========", "=ooo=====", "=========", "=F=====F=", "=========", "=====ooo=", "=========" },
};
// The chamber with the relic: the plinth in the middle, between two fires.
static const char *const s_niche[CH_H] = {
    "=========", "=o=====o=", "=========", "==F=P=F==", "=========", "=o=====o=", "=========",
};

static void Rect(int x, int y, int w, int h, int floor, int room)
{
    int i, j;
    for (j = y; j < y + h; j++)
        for (i = x; i < x + w; i++)
        {
            s_ch[j][i] = '=';
            s_h[j][i] = floor;
            s_room[j][i] = room;
        }
}

// A way through the rock, sloping from one floor to the other. dy: along the columns.
static void Way(int x, int y, int n, int dy, int wide, int from, int to)
{
    int i, k;
    for (i = 0; i < n; i++)
        for (k = -(wide / 2); k <= wide / 2; k++)
        {
            int cx = dy ? x + k : x + i, cy = dy ? y + i : y + k;
            s_ch[cy][cx] = '=';
            s_h[cy][cx] = from + (to - from) * (i + 1) / (n + 1);
            s_room[cy][cx] = 0;
        }
}

static void Stamp(const char *const *rows, int x, int y, int flip)
{
    int i, j;
    for (j = 0; j < CH_H; j++)
        for (i = 0; i < CH_W; i++)
            s_ch[y + j][x + i] = rows[flip & 2 ? CH_H - 1 - j : j][flip & 1 ? CH_W - 1 - i : i];
}

static void Pillar(int x, int y, int n)
{
    int i, j;
    for (j = 0; j < n; j++)
        for (i = 0; i < n; i++)
            s_ch[HALL_Y + y + j][HALL_X + x + i] = 'o';
}

// The halls of the other keepers, each for the way it fights: the left half and the middle
// column, the row by the beacon first. As in the chambers, and x: a crate, too high to climb.
static const char *const s_halls[][HALL_H] = {
    [GH_IDOL - GH_IDOL] = {         // slim pillars, to stand behind when it spits all round
        "F==========F===", "===============", "====o=====o====", "===============", "=======o=====--",
        "============---", "==o=====F===---", "============---", "=======o=====--", "===============",
        "====o=====o====", "===============", "=========F=====", "===============", "F==============" },
    [GH_HULK - GH_IDOL] = {         // room to leap, and fire on both sides of it
        "F==========F===", "===============", "==oo===========", "==oo==~~~======", "======~~~======",
        "======~~===----", "F=====~====----", "======~====----", "======~~===----", "======~~~======",
        "==oo==~~~======", "==oo===========", "=========F=====", "===============", "F==============" },
    [GH_DIVER - GH_IDOL] = {        // under water
        "F==========F===", "===============", "==~~~~~~==~~~==", "==~~~~~~==~~~==", "==~~~oo~==~~~==",
        "==~~~oo~==~~~==", "===============", "F==============", "==~~~oo~==~~~==", "==~~~oo~==~~~==",
        "==~~~~~~==~~~==", "==~~~~~~==~~~==", "=========F=====", "===============", "F==============" },
    [GH_STALKER - GH_IDOL] = {      // overgrown, and hard to see through
        "F==========F===", "===============", "==o===o===o====", "===============", "====o===~~===o=",
        "========~~=====", "F=o============", "===============", "====o===~~===o=", "========~~=====",
        "==o===o===o====", "===============", "=========F=====", "===============", "F==============" },
    [GH_SIEGE - GH_IDOL] = {        // a hold full of crates
        "F==========F===", "===============", "===xxx====xx===", "===x===========", "=======xx====x=",
        "=======x=======", "F=xx===========", "==xx===========", "=======x=======", "=======xx====x=",
        "===x===========", "===xxx====xx===", "=========F=====", "===============", "F==============" },
};

// The last one: bare, but for a camp in the middle of it.
static const char *const s_lasthall[HALL_H] = {
    "F==========F===", "===============", "===============", "====oo=========", "====oo=========",
    "===============", "===============", "F==============", "===============", "===============",
    "====oo=========", "====oo=========", "===============", "===============", "F==============",
};

static void Hall(void)
{
    static const signed char big[6][2] = { { 5, 4 }, { 5, 9 }, { 22, 4 }, { 22, 9 }, { 13, 1 }, { 13, 1 } };
    int i, x, y, plan = R(3), whose = GH_KeeperOf(gh_run.look) - GH_IDOL;
    if (GH_LastMoon() || (whose >= 0 && whose < (int)(sizeof(s_halls) / sizeof(s_halls[0]))))
    {
        const char *const *rows = GH_LastMoon() ? s_lasthall : s_halls[whose];
        for (y = 0; y < HALL_H; y++)
            for (x = 0; x < HALL_W; x++)
                s_ch[HALL_Y + y][HALL_X + x] = rows[HALL_H - 1 - y][x < HALL_W / 2 ? x : HALL_W - 1 - x];
        return;
    }
    switch (plan)
    {
        case 0:                             // four great pillars
            for (i = 0; i < 4; i++)
                Pillar(big[i][0], big[i][1], 2);
            break;
        case 1:                             // two rows of slim ones
            for (i = 0; i < 6; i++)
                Pillar(4 + i * 4, 4, 1), Pillar(4 + i * 4, 10, 1);
            break;
        default:                            // pools to either side, and a pillar at each corner of them
            for (y = 5; y <= 9; y++)
                for (x = 3; x <= 7; x++)
                    s_ch[HALL_Y + y][HALL_X + x] = s_ch[HALL_Y + y][HALL_X + HALL_W - 1 - x] = '~';
            for (i = 0; i < 2; i++)
                Pillar(i ? 19 : 9, 4, 1), Pillar(i ? 19 : 9, 10, 1);
            break;
    }
    for (y = 6; y <= 9; y++)                // where the keeper stands
        for (x = 11; x <= 17; x++)
            s_ch[HALL_Y + y][HALL_X + x] = '-';
    for (i = 0; i < 2; i++)
        for (x = 0; x < 2; x++)
            s_ch[HALL_Y + i * (HALL_H - 1)][HALL_X + x * (HALL_W - 1)] = 'F';
    s_ch[HALL_Y + HALL_H - 1][MID - 3] = s_ch[HALL_Y + HALL_H - 1][MID + 3] = 'F';
    for (i = 0; i < 2; i++)
        s_ch[HALL_Y + 2][HALL_X + 9 + i * 10] = s_ch[HALL_Y + 12][HALL_X + 9 + i * 10] = 'F';
}

static int Free(int x, int y) { return (s_ch[y][x] == '=' || s_ch[y][x] == '-') && !s_taken[y][x]; }

static void PutAt(int x, int y, int type, int angle)
{
    GH_MapAddThing(x, y, type, angle);
    s_taken[y][x] = 1;
}

static void Put(int x0, int y0, int w, int h, int type)
{
    int t;
    for (t = 0; t < 80; t++)
    {
        int x = x0 + R(w), y = y0 + R(h);
        if (!Free(x, y))
            continue;
        PutAt(x, y, type, GH_GenPickup(type) ? 0 : 270);
        return;
    }
}

// Steps from the nearest fire, round corners.
static void Light(short d[H][W])
{
    int x, y, again = 1;
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++)
            d[y][x] = s_ch[y][x] == 'F' && !(GH_LastMoon() && s_room[y][x] >= ROOM_HALL && s_room[y][x] <= ROOM_BEACON) ? 0 : s_ch[y][x] == '~' ? 3 : 99;
    while (again)
        for (again = 0, y = 1; y < H - 1; y++)
            for (x = 1; x < W - 1; x++)
            {
                static const signed char dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
                int i;
                if (s_ch[y][x] == '#' || s_ch[y][x] == 'o')
                    continue;
                for (i = 0; i < 4; i++)
                    if (d[y + dy[i]][x + dx[i]] + 1 < d[y][x])
                    {
                        d[y][x] = d[y + dy[i]][x + dx[i]] + 1;
                        again = 1;
                    }
            }
}

static void Cells(const gh_moon_t *m)
{
    static short fire[H][W];
    int x, y, night = gh_run.look == MOON_NIGHT ? 24 : 0, last = GH_LastMoon();
    Light(fire);
    for (y = 1; y < H - 1; y++)
        for (x = 1; x < W - 1; x++)
        {
            gh_cell_t *c = &gh_map.c[y][x];
            char ch = s_ch[y][x];
            int room = s_room[y][x], light = 240 - 9 * fire[y][x], least = (last && room >= ROOM_HALL && room <= ROOM_BEACON ? 172 : room == ROOM_HALL ? 160 : room ? 144 : 128) - night;
            if (ch == '#')
                continue;
            if (ch == 'o')
            {
                c->wall = room == ROOM_HALL ? TX_STONE3 : m->cavedeep;
                continue;
            }
            c->solid = 0;
            c->land = LAND_BUILT;
            c->room = room;
            c->floor = s_h[y][x] * 8;
            c->ceil = c->floor + (room == ROOM_HALL ? 208 : room == ROOM_BEACON ? 144 : room ? 128 : 96);
            c->wall = room ? TX_STONE2 : m->cavewall;       // cut rooms, and the moon's own rock between them
            c->side = c->riser = TX_STONE2;
            c->ff = room ? FL_FLOOR4_8 : m->cavefloor;
            c->cf = room ? FL_CEIL5_1 : m->cavedeepfloor;
            c->light = light < least ? least : light;
            switch (ch)
            {
                case '-':
                    c->floor += 16;
                    c->ceil += 16;
                    c->ff = FL_AQF057;
                    break;
                case '~':
                    c->floor -= 8;
                    c->ff = m->pool;
                    c->side = c->riser = TX_STONE2;
                    if (m->burns)
                    {
                        c->feat = FEAT_HAZARD;
                        c->light = 208;
                    }
                    break;
                case 'x':
                    c->floor += 64;
                    c->ff = FL_CRATOP2;
                    c->side = c->riser = TX_CRATE2;
                    break;
                case 'P':
                    c->floor += 16;
                    c->ff = FL_AQF057;
                    c->light = 255;
                    break;
                case 'F':
                    GH_MapAddThing(x, y, last && room >= ROOM_HALL && room <= ROOM_BEACON ? GH_DARKBOWL : GH_BRAZIER, 0);
                    s_taken[y][x] = 1;
                    break;
            }
        }
}

// What stands in the last hall: somebody's fire, or wood that nobody ever lit.
static void LastCamp(void)
{
    static const struct { signed char dx, dy; short type; } fire[] = {
        { 0, 0, GH_RING }, { 0, 0, GH_CAMPFIRE }, { -1, 1, GH_BED }, { 1, -1, GH_CUPS }, { 2, 1, 9107 },
    }, cold[] = { { 0, 0, GH_PYRE }, { -1, 1, GH_BED }, { 1, -1, GH_CUPS } };
    int i, x, y, cx = MID, cy = HALL_Y + 6, warm = GH_Ahead();
    for (i = 0; i < (warm ? 5 : 3); i++)
        PutAt(cx + (warm ? fire[i].dx : cold[i].dx), cy + (warm ? fire[i].dy : cold[i].dy), warm ? fire[i].type : cold[i].type, 0);
    for (y = HALL_Y; y < HALL_Y + HALL_H; y++)
        for (x = HALL_X; x < HALL_X + HALL_W; x++)
        {
            gh_cell_t *c = &gh_map.c[y][x];
            int far = abs(x - cx) > abs(y - cy) ? abs(x - cx) : abs(y - cy), light = 255 - 8 * far;
            if (far <= 4)
                c->feat = FEAT_CAMP;
            if (warm && c->light < light)
                c->light = light;
        }
}

// Past the last beacon two ways lead on, each behind a slab: to the left down into the
// dark, to the right up to the ship. They open when it burns (GH_AheadLight).
static void TwoDoors(const gh_moon_t *m, int hall)
{
    int i, side;
    for (side = 0; side < 2; side++)
        for (i = 0; i < 9; i++)
        {
            int x = side ? MID + 6 + i : MID - 6 - i;
            gh_cell_t *c = &gh_map.c[48][x];
            *c = gh_map.c[46][MID];
            c->feat = FEAT_NONE;
            c->ff = FL_FLOOR4_8;
            c->cf = m->cavedeepfloor;
            c->wall = i ? m->cavewall : TX_STONE2;
            c->room = 0;
            c->floor = hall * 8 + (i > 1 ? (side ? 16 : -16) * (i - 1) : 0);
            c->ceil = c->floor + 112;
            c->light = side ? 144 + 12 * i : 176 - 20 * i;
            if (i == 8)
                c->feat = side ? FEAT_HOME : FEAT_ON;
        }
    gh_map.c[48][MID - 6].door = gh_map.c[48][MID + 6].door = DOOR_SEALED;
    for (i = 47; i <= 49; i++)
    {
        gh_map.c[i][MID - 5].feat = FEAT_SIGNON;
        gh_map.c[i][MID + 5].feat = FEAT_SIGNHOME;
    }
}

int gh_vault_last;              // the chamber before the hall, for gh_fall.c

void GH_Vault(void)
{
    static const short ammo[] = { 2007, 2008, 2048, GH_BOLTS, GH_CRYSTAL, GH_CRYSTAL };
    static const short prize[] = { 2018, 2013, 2023, 2022, 2019, 2024 };
    const gh_moon_t *m = &gh_moons[gh_run.look];
    int in, out, i, k, x, y, kinds[KINDS], lift[2][3], niche, base = -5;
    int more = gh_run.moon / 3 - gh_run.shift;      // the more often he has fallen here, the fewer are left
    const int hall = -15;

    s_r = gh_run.seed * 1103515245u ^ (unsigned)(gh_run.look + 1) * 2654435769u ^ (unsigned)gh_run.shift * 40503u ^ 0x6c078965u;
    if (s_r == 0)
        s_r = 1;
    R(2); R(2); R(2);
    memset(s_ch, '#', sizeof(s_ch));
    memset(s_h, 0, sizeof(s_h));
    memset(s_room, 0, sizeof(s_room));
    memset(s_taken, 0, sizeof(s_taken));
    GH_MapClear(W, H);
    gh_map.sky = gh_run.look == MOON_OCHRE ? SKY_OUTDOOR : SKY_MADE;    // seen up the shaft over the beacon
    gh_map.door_tex = TX_MARBFAC4;
    gh_map.frame_tex = TX_STONE2;
    gh_map.step_tex = TX_STONE2;

    in = R(3);
    out = R(3);
    gh_vault_last = 4 + out;
    for (i = 0; i < KINDS; i++)
        kinds[i] = i;
    for (i = KINDS - 1; i > 0; i--)
    {
        int t = kinds[i];
        k = R(i + 1);
        kinds[i] = kinds[k];
        kinds[k] = t;
    }
    // The chamber with the relic is neither the first nor the last.
    do
        niche = R(6);
    while (niche == in || niche == 3 + out);

    for (i = 0; i < 6; i++)
    {
        int row = i / 3, col = i % 3, flip = R(4);
        lift[row][col] = base - row * 4 + (R(3) - 1) * 2;
        Rect(s_colx[col], s_rowy[row], CH_W, CH_H, lift[row][col], 1 + i);
        Stamp(i == niche ? s_niche : s_kinds[kinds[i]], s_colx[col], s_rowy[row], flip);
    }
    for (i = 0; i < 6; i++)                 // the ring, and now and then a way through its middle
    {
        int row = i / 3, col = i % 3;
        if (col < 2)
            Way(s_colx[col] + CH_W, s_rowy[row] + 3, 3, 0, 3, lift[row][col], lift[row][col + 1]);
        if (row == 0 && (col != 1 || R(2)))
            Way(s_colx[col] + 4, s_rowy[0] + CH_H, 3, 1, 3, lift[0][col], lift[1][col]);
    }
    x = s_colx[in] + 4;
    Rect(x - 2, 2, 5, 4, 0, 9);
    s_ch[2][x - 2] = s_ch[2][x + 2] = 'F';
    Way(x, 6, 2, 1, 3, 0, lift[0][in]);
    Way(s_colx[out] + 4, s_rowy[1] + CH_H, 3, 1, 3, lift[1][out], hall);
    Rect(HALL_X, HALL_Y, HALL_W, HALL_H, hall, ROOM_HALL);
    Hall();
    Way(MID, HALL_Y + HALL_H, 2, 1, 1, hall, hall);
    Rect(MID - 5, 45, 11, 7, hall, ROOM_BEACON);
    s_ch[45][MID - 5] = s_ch[45][MID + 5] = 'F';
    if (!GH_LastMoon())
        Way(MID, 52, 2, 1, 1, hall, hall - 6);
    Cells(m);

    // Up to the surface, by the stairs.
    {
        gh_cell_t *c = &gh_map.c[1][x];
        *c = gh_map.c[2][x];
        c->light = 232;
        c->ff = FL_STEP2;
        c->feat = FEAT_GATE;
        gh_map.gates[0] = (gh_gate_t){ x, 1, PLACE_SURFACE, 3, x, 3, 90, 0 };
        gh_map.startx = x;
        gh_map.starty = 3;
        GH_MapAddThing(x, 3, 1, 90);
        s_taken[3][x] = 1;
    }
    if (!GH_LastMoon() || GH_Ahead())
        gh_map.c[HALL_Y + HALL_H][MID].door = DOOR_SEALED;
    // The beacon: a red pad under open sky, a mast to either side. Behind it the way on, down.
    for (y = 47; y <= 49; y++)
        for (k = MID - 1; k <= MID + 1; k++)
        {
            gh_cell_t *c = &gh_map.c[y][k];
            c->floor += 8;
            c->ceil = c->floor + 400;
            c->cf = FL_F_SKY1;
            c->ff = FL_AQF057;
            c->light = 240;
            c->wall = TX_STONE3;
        }
    {
        gh_cell_t *c = &gh_map.c[48][MID];
        c->feat = FEAT_EXIT;
        c->ff = FL_GATE1;
        c->light = 255;
        c->special = 8;
        gh_map.exitx = MID;
        gh_map.exity = 48;
    }
    GH_MapAddThing(MID - 3, GH_LastMoon() ? 50 : 48, 48, 0);        // there, out of the way of the two doors
    GH_MapAddThing(MID + 3, GH_LastMoon() ? 50 : 48, 48, 0);
    gh_map.ngates = 1;
    if (GH_LastMoon())
    {
        gh_cell_t *c = &gh_map.c[48][MID];
        c->feat = FEAT_LAMP;            // dark until he lights it
        c->ff = FL_AQF057;
        c->special = 0;
        for (y = 46; y <= 50; y++)
            for (k = MID - 4; k <= MID + 4; k++)
                gh_map.c[y][k].light = 144;
        TwoDoors(m, hall);
    }
    else
    {
        for (k = MID - 1; k <= MID + 1; k++)
            gh_map.c[51][k].feat = FEAT_BRINK;
        for (y = 52; y <= 53; y++)
        {
            gh_cell_t *c = &gh_map.c[y][MID];
            c->light = y == 52 ? 112 : 64;
            c->wall = m->cavedeep;
            c->feat = y == 52 ? FEAT_BRINK : FEAT_GATE;
        }
        gh_map.gates[1] = (gh_gate_t){ MID, 53, PLACE_DEEP, 0, MID, 51, 270, 0 };
        gh_map.ngates = 2;
    }

    // Who lives here, harder towards the hall.
    for (i = 0; i < 6; i++)
    {
        int row = i / 3, col = i % 3, cx = s_colx[col], cy = s_rowy[row], tier = i == in ? 0 : row ? 2 + (i == 3 + out) : 1;
        if (i == niche)
        {
            if (!(gh_run.bare & BARE_VAULT))
                PutAt(cx + 4, cy + 3, GH_RELICS + (gh_run.lone >> 4 & 15) - 1, 270);
            tier = 3;
        }
        Put(cx, cy, CH_W, CH_H, m->packs[tier].lead);
        for (k = 0; k < (tier == 3 ? 1 : 2) + (more > -1 ? more : -1); k++)
            Put(cx, cy, CH_W, CH_H, m->packs[tier].pack);
        Put(cx, cy, CH_W, CH_H, ammo[R(6)]);
        if (row || R(2))
            Put(cx, cy, CH_W, CH_H, ammo[R(6)]);
        Put(cx, cy, CH_W, CH_H, i == 3 + out ? 2012 : R(3) ? 2014 : 2011);
        if (i == niche)
            Put(cx, cy, CH_W, CH_H, prize[R(6)]);
    }
    if (GH_LastMoon())
        LastCamp();
    if (GH_KeeperOf(gh_run.look))
        PutAt(MID, HALL_Y + 8, GH_KeeperOf(gh_run.look), 270);
    for (i = 0; i < 4; i++)
        PutAt(HALL_X + (i & 1 ? HALL_W - 3 : 2), HALL_Y + (i & 2 ? HALL_H - 2 : 1), i == 0 ? 2012 : i == 3 ? 2011 : ammo[R(6)], 0);
    Put(HALL_X, HALL_Y, HALL_W, HALL_H, ammo[R(6)]);
    Put(HALL_X, HALL_Y, HALL_W, HALL_H, 2014);
    Put(HALL_X, HALL_Y, HALL_W, HALL_H, 2014);
}
