// Gridhollow levels: the hand-made gatehouse and the floor generator.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.

#include <string.h>

#include "gh_gen.h"
#include "gh_level.h"
#include "gh_moon.h"
#include "gh_outdoor.h"
#include "gh_place.h"
#include "gh_rpg.h"
#include "gh_ship.h"

#include "i_system.h"

const gh_theme_t gh_themes[] = {
    { "gatehouse", TX_STONE2, TX_STONE3, TX_PANBOOK, TX_WOOD5,
      FL_FLOOR4_8, FL_FLAT5_4, FL_CEIL5_1, FL_TLITE6_1, FL_FWATER1, 0,
      TX_SPCDOOR4, TX_SUPPORT3, TX_STEP4, 184, 1, 46, 30 },
    { "crypt", TX_BRICK7, TX_BSTONE3, TX_BRICKLIT, TX_BSTONE1,
      FL_RROCK12, FL_FLOOR5_4, FL_FLAT5_5, FL_TLITE6_4, FL_FWATER1, 0,
      TX_WOODMET1, TX_SUPPORT3, TX_STEP1, 176, 1, 46, 32 },
    { "sewers", TX_BROWNGRN, TX_PIPEWAL1, TX_SLADSKUL, TX_SLADWALL,
      FL_FLOOR7_1, FL_FLAT1_1, FL_CEIL5_2, FL_TLITE6_6, FL_NUKAGE1, 1,
      TX_DOOR3, TX_METAL2, TX_STEP1, 184, 1, 45, 30 },
    { "caverns", TX_ROCK4, TX_ASHWALL2, TX_ZIMMER7, TX_A_ROCK,
      FL_MFLR8_4, FL_FLAT5_7, FL_RROCK03, FL_TLITE6_1, FL_FWATER1, 0,
      TX_BIGDOOR6, TX_WOODMET2, TX_STEP4, 176, 2, 44, 30 },
    { "temple", TX_GSTONE1, TX_MARBFACE, TX_SKULWALL, TX_MARBLE2,
      FL_DEM1_5, FL_FLOOR7_2, FL_FLOOR6_2, FL_TLITE6_5, FL_BLOOD1, 1,
      TX_WOODMET2, TX_GSTVINE2, TX_STEP4, 168, 3, 45, 32 },
    { "hollow", TX_CRACKLE2, TX_SKSPINE1, TX_SKULWALL, TX_SP_ROCK1,
      FL_RROCK09, FL_FLAT5_6, FL_FLOOR6_1, FL_TLITE6_5, FL_LAVA1, 1,
      TX_SPCDOOR3, TX_SUPPORT3, TX_STEP4, 176, 3, 46, 37 },
};

// One character per cell, shared by the hand-made level and the room pieces.
//   # rock        . floor       , second floor   * lamp overhead
//   o pillar      L carved face w water          ~ burning liquid
//   ^ dais (+16)  v pit (-16)   " open sky
//   + door        B blue door   Y yellow door    R red door
//   S start       E way down
//   T torch       t column      c candle         b barrel   q dead tree
//   Z zombie  G shotgunner  I serpentipede  D flesh worm  H deadflare  O trilobite
//   s stimpack  m medkit  p potion  a bullets  h shells  A vest  W shotgun
//   k blue key (on a dais)
// Room pieces also use:
//   M monster   ? supplies   ! something good   K the floor's key, if it is here
typedef struct
{
    short floor, ceil;
    unsigned char light, wall, room, sky;
} zone_t;

static void PutCell(int x, int y, char ch, const zone_t *z, const gh_theme_t *t)
{
    gh_cell_t *c;
    int thing = 0;

    if (x < 1 || y < 1 || x >= gh_map.w - 1 || y >= gh_map.h - 1)
    {
        if (ch != '#')
            I_Error("PutCell: open cell on the map edge (%d,%d)", x, y);
        return;
    }
    c = &gh_map.c[y][x];
    memset(c, 0, sizeof(*c));
    c->solid = 0;
    c->floor = z->floor;
    c->ceil = z->ceil;
    c->light = z->light;
    c->wall = z->wall ? z->wall : t->wall;
    c->ff = t->floor;
    c->cf = z->sky ? FL_F_SKY1 : t->ceil;
    c->room = z->room;

    switch (ch)
    {
        case '#': c->solid = 1; c->wall = TX_NONE; return;
        case 'o': c->solid = 1; c->wall = t->pillar; return;
        case 'L': c->solid = 1; c->wall = t->face; return;
        case '.': break;
        case ',': c->ff = t->floor2; break;
        case '*': c->cf = t->lamp; c->light = 240; break;
        case 'w': c->ff = t->liquid; c->floor -= 8; break;
        case '~':
            c->ff = t->liquid;
            c->floor -= 8;
            c->feat = t->burns ? FEAT_HAZARD : FEAT_NONE; // only water here: no harm
            c->light = c->light < 176 ? 176 : c->light;
            break;
        case '^': case 'k': c->floor += 16; c->ff = t->floor2; break;
        case 'v': c->floor -= 16; break;
        case '"': c->cf = FL_F_SKY1; break;
        case '+': c->door = DOOR_PLAIN; break;
        case 'B': c->door = DOOR_BLUE; break;
        case 'Y': c->door = DOOR_YELLOW; break;
        case 'R': c->door = DOOR_RED; break;
        case 'S': thing = 1; gh_map.startx = x; gh_map.starty = y; break;
        case 'X': c->feat = FEAT_BOSS; break;
        case 'E':
            c->feat = FEAT_EXIT;
            c->ff = FL_GATE1;
            c->light = 255;
            c->special = 8; // glows
            gh_map.exitx = x;
            gh_map.exity = y;
            break;
        case 'T': thing = t->torch; break;
        case 't': thing = t->column; break;
        case 'c': thing = 34; break;
        case 'b': thing = 2035; break;
        case 'q': thing = 43; break;
        case 'Z': thing = 3004; break;
        case 'G': thing = 9; break;
        case 'I': thing = 3001; break;
        case 'D': thing = 3002; break;
        case 'H': thing = 3006; break;
        case 'O': thing = 3005; break;
        case 's': thing = 2011; break;
        case 'm': thing = 2012; break;
        case 'p': thing = 2014; break;
        case 'a': thing = 2007; break;
        case 'h': thing = 2008; break;
        case 'A': thing = 2018; break;
        case 'W': thing = 2001; break;
        case '1': thing = GH_STAFF; break;
        case '2': thing = GH_WAND; break;
        case '3': thing = GH_BOW; break;
        case '4': thing = GH_SCEPTER; break;
        case '5': thing = GH_BOLTS; break;
        case '6': thing = GH_CRYSTAL; break;
        case 'i': thing = GH_IMP; break;
        case 'n': thing = GH_SERPENT; break;
        case 'f': thing = GH_FIEND; break;
        case 'd': thing = GH_DEMON; break;
        case 'M': case '?': case '!': case 'K': break; // filled in by the generator
        default: I_Error("PutCell: unknown tile '%c'", ch);
    }
    if (ch == 'k')
        thing = 5;
    if (thing)
        GH_MapAddThing(x, y, thing, thing == 1 ? 0 : 270);
}

// ---------------------------------------------------------------------------
// The gatehouse: one hand-made level. Top row is north.

static const char *const s_gatehouse[] = {
    "############################",
    "#########wwwwwwwww##T...T###",
    "#########w.......w##.....###",
    "#########w.o.I.o4w##..E..###",
    "#########wf..*...w##.....###",
    "#########w..*W*...B...p..###",
    "#########w6..*...w##.....###",
    "#########w.oh..o.w##d.m..###",
    "#########www...www##T.p.T###",
    "#############.##############",
    "#############+##############",
    "##########T....6.T#..L..^^##",
    "##\"q\"\"\"\"\"#...**...#..L..k^##",
    "##\"\"\"\"\"\"\"#..o..o..#..L...n##",
    "##\"\"\"\"\"1\"#........+...*...##",
    "##\"\"\"\"\"\"\"+...Z....#..L5...##",
    "##\"\"S\"\"\"\"#..o..oi.#..L..Z.##",
    "##\"\"\"\"\"2\"#...**.s.#.aL3.s.##",
    "##\"\"\"\"\"q\"#T......T#.c....c##",
    "############################",
};

static void Gatehouse(void)
{
    static const struct { int x0, y0, x1, y1; zone_t z; } rooms[] = {
        { 1, 1, 8, 8,    { 0, 160, 208, 0, 1, 1 } },
        { 9, 1, 18, 9,   { 0, 128, 184, 0, 2, 0 } },
        { 19, 1, 26, 9,  { 0, 112, 176, TX_WOOD5, 3, 0 } },
        { 9, 10, 17, 19, { 0, 144, 168, TX_STONE3, 4, 0 } },
        { 18, 10, 26, 19,{ 0, 128, 160, TX_GSTONE1, 5, 0 } },
    };
    const gh_theme_t *t = &gh_themes[0];
    int h = sizeof(s_gatehouse) / sizeof(s_gatehouse[0]), w = strlen(s_gatehouse[0]);
    int x, y, i;

    GH_MapClear(w, h);
    gh_map.door_tex = t->door;
    gh_map.frame_tex = t->frame;
    gh_map.step_tex = t->step;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
        {
            static const zone_t plain = { 0, 128, 168, 0, 0, 0 };
            const zone_t *z = &plain;
            for (i = 0; i < 5; i++)
                if (x >= rooms[i].x0 && x <= rooms[i].x1 && y >= rooms[i].y0 && y <= rooms[i].y1)
                    z = &rooms[i].z;
            PutCell(x, y, s_gatehouse[h - 1 - y][x], z, t);
        }
}

// ---------------------------------------------------------------------------
// The generator: hand-made room pieces joined at random
//
// 1. Put down a start piece, then keep attaching pieces to walls of rooms that
//    are already there, through a door or an arch and sometimes a short passage.
//    Pieces are turned and mirrored at random.
// 2. The way down goes in the room farthest from the start, behind a locked
//    door; its key goes in some other far room. From floor 2 there is often a
//    second locked room with treasure.
// 3. Extra doors join rooms that touch but are far apart on foot, never into a
//    locked room, so floors have loops.
// 4. Monsters and items are chosen by depth and put on the marked spots.
// 5. A last check walks the finished floor with the keys. A floor that can't be
//    finished is thrown away and the next one is tried; the same seed always
//    ends at the same floor.

enum { P_ANY, P_START, P_EXIT, P_VAULT, P_BOSS };
typedef struct { int kind, mindepth; const char *row[12]; } piece_t;

static const piece_t s_pieces[] = {
    { P_START, 1, { "c...c", ".....", "..S..", ".....", "c...c" } },
    { P_START, 1, { "T.....T", ".......", "..,S,..", ".......", "o.....o" } },
    { P_START, 1, { "##...##", "#.....#", "...S...", "#.....#", "##...##" } },

    { P_EXIT, 1, { "T...T", "..M..", "..E..", ".....", "T...T" } },
    { P_EXIT, 1, { "o..M..o", ".......", "...E...", ".M...M.", "o.....o" } },
    { P_EXIT, 1, { "t.....t", "..o.o..", "M..E..M", "..o.o..", "t.....t" } },
    { P_BOSS, 1, { "T.....*.....T", "...o.....o...", ".............", ".M....E....M.",
                   "*.....X.....*", ".............", "...o.....o...", "T.....*.....T" } },

    { P_VAULT, 1, { "c!c", "!.!", "..." } },
    { P_VAULT, 1, { "!c!", ".*.", "?.?" } },
    { P_VAULT, 1, { "o!o", "!M!", "..." } },

    { P_ANY, 1, { "....", ".M?.", "....", "...." } },
    { P_ANY, 1, { ".....", ".o.o.", "..K..", ".o.o.", "....." } },
    { P_ANY, 1, { "T....T", "......", "..MM..", "?.....", "......", "T....T" } },
    { P_ANY, 1, { "LLLLLLL", "...M...", "L.LLL.L", "?..*..K", "L.LLL.L", "......." } },
    { P_ANY, 1, { ".......", ".wwwww.", ".wwwww.", ".wwwwwM", ".......", "..?.c.." } },
    { P_ANY, 1, { "..,,,..", ".o,M,o.", "..,*,..", ".o,,,o.", "..,K,.." } },
    { P_ANY, 1, { "..c....", "....#..", ".M.##..", "..##..?", "..#..M.", "......." } },
    { P_ANY, 1, { "...", ".M.", "...", "...", "?*.", "...", "..." } },
    { P_ANY, 1, { "^^^^^", "^^K^^", ".....", "M...M", "..*..", "....." } },
    { P_ANY, 1, { ".......", ".vvvvv.", ".vMvvv.", ".vv?vv.", ".vvvvv.", "......." } },
    { P_ANY, 1, { "##...##", "#.....#", "..M.o..", ".....?.", "#.o...#", "##...##" } },
    { P_ANY, 1, { ".b...", "...b.", "?.M..", "....b", "b...." } },
    { P_ANY, 1, { "t.t.t.t", ".......", ".M...K.", ".......", "t.t.t.t" } },
    { P_ANY, 1, { "......", ".LL.L.", ".L?.M.", ".L.LL.", "......" } },
    { P_ANY, 2, { "~~~...~~~", "~~~.M.~~~", ".........", ".?.....K.", ".........", "~~~...~~~", "~~~...~~~" } },
    { P_ANY, 2, { ".........", ".~~~.~~~.", ".~!~.~~~.", ".~.~.~M~.", ".~.....~.", ".~~~.~~~.", "........." } },
    { P_ANY, 2, { "o.......o", ".........", "..M.*.M..", ".........", "?..o.o..K", "..M...M..", "o.......o" } },
    { P_ANY, 2, { "..M..", "wwwww", "ww.ww", "w.K.w", "ww.ww", "ww.ww", "....." } },
    { P_ANY, 2, { "#T...T#", ".......", ".o.M.o.", "...*...", ".o...o.", "...?...", "#.....#" } },
    { P_ANY, 3, { "^^.....^^", "^M.....M^", "^^..*..^^", "....K....", "^^.....^^", "^M.....?^", "^^.....^^" } },
    { P_ANY, 3, { ".....", ".~~~.", "M~!~.", ".~.~.", ".~.~M", "....." } },
    { P_ANY, 3, { "c.........c", "..o..M..o..", ".....,.....", "?...,*,...K", ".....,.....",
                  "..o..M..o..", "c.........c" } },
};
#define NPIECES ((int)(sizeof(s_pieces) / sizeof(s_pieces[0])))
#define MAXROOMS 24

typedef struct
{
    int x, y, w, h;          // bounding box of its cells
    int piece, turn;
    int parent, doorx, doory;
    int depth;               // rooms from the start
    int locked;              // DOOR_* on its door
    int kids;
    zone_t z;
} room_t;

static room_t s_room[MAXROOMS];
static int s_nrooms;
static unsigned int s_gr;    // the generator's own random stream

static int GRnd(int n)
{
    s_gr ^= s_gr << 13;
    s_gr ^= s_gr >> 17;
    s_gr ^= s_gr << 5;
    return n > 0 ? (int)((s_gr >> 8) % (unsigned)n) : 0;
}

static void PieceSize(const piece_t *p, int *w, int *h)
{
    *w = strlen(p->row[0]);
    for (*h = 0; *h < 12 && p->row[*h]; (*h)++)
        ;
}

// Tile (x, y) of a piece after turning: bit 0 swaps the axes, bits 1 and 2 mirror.
static char Tile(const piece_t *p, int turn, int x, int y)
{
    int w, h, t;
    PieceSize(p, &w, &h);
    if (turn & 1) { t = x; x = y; y = t; }
    if (turn & 2) x = w - 1 - x;
    if (turn & 4) y = h - 1 - y;
    return p->row[y][x];
}

static int Fits(int x, int y, int w, int h, int keepx, int keepy)
{
    int cx, cy;
    if (x < 2 || y < 2 || x + w > gh_map.w - 2 || y + h > gh_map.h - 2)
        return 0;
    for (cy = y - 1; cy <= y + h; cy++)
        for (cx = x - 1; cx <= x + w; cx++)
            if (!gh_map.c[cy][cx].solid && !(cx == keepx && cy == keepy))
                return 0;
    return 1;
}

static int Walkable(char c) { return c == '.' || c == ',' || c == '*' || c == '?' || c == 'M'; }

static void Carve(int id, const gh_theme_t *t)
{
    room_t *r = &s_room[id];
    int x, y;
    for (y = 0; y < r->h; y++)
        for (x = 0; x < r->w; x++)
            PutCell(r->x + x, r->y + y, Tile(&s_pieces[r->piece], r->turn, x, y), &r->z, t);
}

static void PickZone(zone_t *z, int id, const gh_theme_t *t, int area, int floor)
{
    static const short ceils[] = { 112, 128, 128, 144, 160 };
    memset(z, 0, sizeof(*z));
    z->floor = floor;
    z->ceil = floor + ceils[GRnd(area < 30 ? 3 : 5)];
    z->light = t->light - 24 + GRnd(4) * 16;
    z->wall = GRnd(3) == 0 ? t->wall2 : t->wall;
    z->room = id + 1;
    if (area >= 35 && GRnd(8) == 0)
    {
        z->sky = 1;
        z->ceil = floor + 176;
        z->light = 208;
    }
}

static int PickPiece(int kind, int depth)
{
    int i, n = 0, pick = -1;
    for (i = 0; i < NPIECES; i++)
        if (s_pieces[i].kind == kind && s_pieces[i].mindepth <= depth && GRnd(++n) == 0)
            pick = i;
    return pick;
}

// Attach a piece to room `to`. Returns the new room's number or -1.
static int Attach(int to, int kind, int depth, const gh_theme_t *t)
{
    static const int dx[4] = { 1, 0, -1, 0 }, dy[4] = { 0, 1, 0, -1 };
    room_t *a = &s_room[to], *r;
    int tries;

    if (s_nrooms >= MAXROOMS)
        return -1;
    for (tries = 0; tries < 40; tries++)
    {
        int d = GRnd(4), pi = PickPiece(kind, depth), turn = GRnd(8);
        const piece_t *p = &s_pieces[pi];
        int ax = a->x + GRnd(a->w), ay = a->y + GRnd(a->h);     // cell inside a
        int w, h, pw, ph, ex, ey, rx, ry, len, i, ok = 1, sx, sy, step, door;
        zone_t cz;

        // It must be on a's edge, with rock beyond, and plain floor.
        sx = ax + dx[d];
        sy = ay + dy[d];
        if (gh_map.c[ay][ax].solid || gh_map.c[ay][ax].feat || gh_map.c[ay][ax].floor != a->z.floor
         || (sx >= a->x && sx < a->x + a->w && sy >= a->y && sy < a->y + a->h)
         || !gh_map.c[sy][sx].solid
         || !Walkable(Tile(&s_pieces[a->piece], a->turn, ax - a->x, ay - a->y)))
            continue;
        PieceSize(p, &pw, &ph);
        w = turn & 1 ? ph : pw;
        h = turn & 1 ? pw : ph;
        // A cell on the new room's facing edge to come in by.
        ex = d == 0 ? 0 : d == 2 ? w - 1 : GRnd(w);
        ey = d == 1 ? 0 : d == 3 ? h - 1 : GRnd(h);
        if (!Walkable(Tile(p, turn, ex, ey)))
            continue;
        len = GRnd(3) == 0 ? 2 + GRnd(4) : 1;
        rx = ax + dx[d] * (len + 1) - ex;
        ry = ay + dy[d] * (len + 1) - ey;
        // The passage must run through rock with rock on both sides.
        for (i = 1; i <= len && ok; i++)
        {
            int cx = ax + dx[d] * i, cy = ay + dy[d] * i;
            if (cx < 2 || cy < 2 || cx >= gh_map.w - 2 || cy >= gh_map.h - 2
             || !gh_map.c[cy][cx].solid
             || !gh_map.c[cy + dx[d]][cx + dy[d]].solid || !gh_map.c[cy - dx[d]][cx - dy[d]].solid)
                ok = 0;
        }
        if (!ok || !Fits(rx, ry, w, h, -1, -1))
            continue;

        r = &s_room[s_nrooms];
        memset(r, 0, sizeof(*r));
        r->x = rx; r->y = ry; r->w = w; r->h = h;
        r->piece = pi;
        r->turn = turn;
        r->parent = to;
        r->depth = a->depth + 1;
        step = GRnd(3) == 0 ? (GRnd(2) ? 16 : -16) : 0;
        PickZone(&r->z, s_nrooms, t, w * h, a->z.floor + step);
        Carve(s_nrooms, t);

        // The passage, with the door in its first cell.
        cz = a->z;
        cz.ceil = cz.floor + 96;
        cz.light = t->light - 32;
        cz.sky = 0;
        cz.room = 0;
        cz.wall = 0;
        door = kind != P_ANY || GRnd(100) < 60;
        for (i = 1; i <= len; i++)
            PutCell(ax + dx[d] * i, ay + dy[d] * i, i == 1 && door ? '+' : '.', &cz, t);
        r->doorx = sx;
        r->doory = sy;
        a->kids++;
        return s_nrooms++;
    }
    return -1;
}

// ---------------------------------------------------------------------------
// Walking over the finished floor

static unsigned char s_block[GH_MAP_MAX][GH_MAP_MAX];
static short s_walk[GH_MAP_MAX][GH_MAP_MAX];

static int SolidThing(int type)
{
    switch (type)
    {
        case 30: case 31: case 32: case 33: case 35: case 36: case 37: case 41: case 42: case 43: case 44:
        case 45: case 46: case 47: case 48: case 54: case 55: case 56: case 57: case 70: case 2028: case 2035:
            return 1;
        default:
            return 0;
    }
}

static void Walk(int x0, int y0, int keys, int hazards)
{
    static const int dx[4] = { 1, 0, -1, 0 }, dy[4] = { 0, 1, 0, -1 };
    static short qx[GH_MAP_MAX * GH_MAP_MAX], qy[GH_MAP_MAX * GH_MAP_MAX];
    int head = 0, tail = 0, i;

    memset(s_block, 0, sizeof(s_block));
    memset(s_walk, -1, sizeof(s_walk));
    for (i = 0; i < gh_map.nthings; i++)
        if (SolidThing(gh_map.things[i].type))
            s_block[gh_map.things[i].y][gh_map.things[i].x] = 1;
    s_walk[y0][x0] = 0;
    qx[tail] = x0;
    qy[tail++] = y0;
    while (head < tail)
    {
        int cx = qx[head], cy = qy[head++], d;
        for (d = 0; d < 4; d++)
        {
            int nx = cx + dx[d], ny = cy + dy[d], step;
            const gh_cell_t *c = &gh_map.c[ny][nx];
            if (c->solid || s_block[ny][nx] || s_walk[ny][nx] >= 0)
                continue;
            step = c->floor - gh_map.c[cy][cx].floor;
            if (step > 24 || step < -24 || (c->door > DOOR_PLAIN && !(keys >> c->door & 1))
             || (c->feat == FEAT_HAZARD && !hazards))
                continue;
            s_walk[ny][nx] = s_walk[cy][cx] + 1;
            qx[tail] = nx;
            qy[tail++] = ny;
        }
    }
}

// ---------------------------------------------------------------------------
// Filling the floor

static int RoomAt(int x, int y) { return gh_map.c[y][x].room - 1; }

static int ThingAt(int x, int y)
{
    int i;
    for (i = 0; i < gh_map.nthings; i++)
        if (gh_map.things[i].x == x && gh_map.things[i].y == y)
            return 1;
    return 0;
}

// A free cell with the given mark in a room, or any free floor cell if mark is 0.
static int Spot(int room, char mark, int *ox, int *oy)
{
    const room_t *r = &s_room[room];
    int x, y, n = 0;
    for (y = 0; y < r->h; y++)
        for (x = 0; x < r->w; x++)
        {
            char c = Tile(&s_pieces[r->piece], r->turn, x, y);
            const gh_cell_t *g = &gh_map.c[r->y + y][r->x + x];
            if (g->solid || g->feat || ThingAt(r->x + x, r->y + y)
             || (mark ? c != mark : !Walkable(c)))
                continue;
            if (GRnd(++n) == 0)
            {
                *ox = r->x + x;
                *oy = r->y + y;
            }
        }
    return n;
}

static int PutIn(int room, char mark, int type)
{
    int x, y;
    if (!Spot(room, mark, &x, &y) && !Spot(room, 0, &x, &y))
        return 0;
    GH_MapAddThing(x, y, type, GRnd(4) * 90);
    return 1;
}

// Weighted pick from { type, weight } pairs ending in 0.
static int Weighted(const short *t)
{
    int i, total = 0, n;
    for (i = 0; t[i]; i += 2)
        total += t[i + 1];
    n = GRnd(total);
    for (i = 0; t[i]; i += 2)
        if ((n -= t[i + 1]) < 0)
            return t[i];
    return t[0];
}

// Who lives how deep: editor number and weight.
static const short s_who[GH_LAST_FLOOR + 1][28] = {
    { 0 },
    { 3004, 55, 3001, 20, 3002, 12, GH_IMP, 18, 0 },
    { 3004, 30, 9, 20, 3001, 22, 3002, 18, 3006, 6, GH_IMP, 20, GH_SERPENT, 18, 0 },
    { 3004, 12, 9, 25, 3001, 22, 3002, 20, 3006, 8, 58, 8, GH_IMP, 18, GH_SERPENT, 18, GH_FIEND, 6, 0 },
    { 9, 25, 3001, 20, 3002, 18, 58, 14, 3006, 8, 3005, 10, GH_IMP, 12, GH_SERPENT, 25, GH_FIEND, 20, GH_DEMON, 10, 0 },
    { 9, 20, 3001, 20, 3002, 14, 58, 16, 3005, 14, 3003, 8, GH_SERPENT, 25, GH_FIEND, 22, GH_DEMON, 16, 0 },
    { 9, 15, 3001, 18, 3002, 14, 58, 16, 3005, 18, 3003, 8, GH_SERPENT, 22, GH_FIEND, 22, GH_DEMON, 20, 0 },
};

// Bag items: stimpack, medkit, rage, blur, ward, suit, sight, map, fire, frost, blink
static const short s_bagitems[] = {
    2011, 20, 2012, 10, 2023, 9, 2024, 9, 2022, 6, 2025, 5, 2045, 8, 2026, 8, 38, 8, 40, 9, 39, 9, 0
};
static const short s_treasure[] = {
    2012, 14, 2022, 12, 38, 12, 40, 10, 39, 8, 2019, 12, 2013, 9, 2005, 7, 2002, 9, 2001, 8, 2023, 8,
    GH_STAFF, 6, GH_WAND, 7, GH_BOW, 8, GH_SCEPTER, 8, 0
};

static void Fill(int depth)
{
    int i, n, x, y, tries;
    int start = 0;

    // Monsters: marked spots first, never near the start.
    Walk(gh_map.startx, gh_map.starty, ~0, 1);
    n = 7 + depth * 3 - depth / 4 + GRnd(3);
    for (tries = 0; n > 0 && tries < 400; tries++)
    {
        int r = 1 + GRnd(s_nrooms - 1), angle = GRnd(4) * 90;
        if (r == start || !Spot(r, tries < 250 ? 'M' : 0, &x, &y) || s_walk[y][x] < 9)
            continue;
        if (s_pieces[s_room[r].piece].kind == P_VAULT && GRnd(3))
            continue;
        GH_MapAddThing(x, y, Weighted(s_who[depth]), angle);
        n--;
    }
    if (depth == GH_LAST_FLOOR)
        for (y = 0; y < gh_map.h; y++)
            for (x = 0; x < gh_map.w; x++)
                if (gh_map.c[y][x].feat == FEAT_BOSS)
                {
                    gh_map.c[y][x].feat = FEAT_NONE;
                    GH_MapAddThing(x, y, 16, 270);
                }

    // Treasure rooms and island treasures.
    for (i = 1; i < s_nrooms; i++)
        while (Spot(i, '!', &x, &y))
            GH_MapAddThing(x, y, Weighted(s_treasure), 0);

    // Supplies. The same amounts every time, in different places.
    {
        // The first two are always there, the last half the time.
        static const short weapon[GH_LAST_FLOOR + 1][3] = {
            { 0 }, { 2001, GH_STAFF, 0 }, { GH_WAND, 0, 2005 }, { 2002, GH_BOW, 0 }, { 2003, GH_SCEPTER, 2001 },
            { 2004, 0, 2002 }, { 0, 0, 2004 }
        };
        short list[56];
        int k = 0;
        for (i = 0; i < 4 + depth / 2; i++) list[k++] = 2007;           // clip
        if (depth >= 3) list[k++] = 2048;                               // box of bullets
        for (i = 0; i < 2 + depth / 2; i++) list[k++] = 2008;           // shells
        if (depth >= 4) { list[k++] = 2010; list[k++] = 2010; list[k++] = 2046; }
        if (depth >= 5) { list[k++] = 2047; list[k++] = 17; }
        for (i = 0; i < 3 + depth / 3; i++) list[k++] = 2014;           // potions
        for (i = 0; i < 2; i++) list[k++] = 2015;                       // armor scraps
        list[k++] = 2011;
        if (depth & 1) list[k++] = 2012;
        if (depth == 1 || depth == 3 || depth == 5) list[k++] = depth == 5 ? 2019 : 2018;
        for (i = 0; i < 2; i++) list[k++] = Weighted(s_bagitems);
        for (i = 0; i < (depth >= 3 ? 3 : depth); i++) list[k++] = GH_CRYSTAL;
        for (i = 0; i < (depth >= 3 ? 2 : 0); i++) list[k++] = GH_BOLTS;
        for (i = 0; i < 3; i++)
            if (weapon[depth][i] && (i < 2 || GRnd(2)))
                list[k++] = weapon[depth][i];
        if (depth == 2 && GRnd(2)) list[k++] = 8;                       // backpack
        for (i = 0; i < k; i++)
            for (tries = 0; tries < 60; tries++)
            {
                int r = GRnd(s_nrooms);
                if (s_pieces[s_room[r].piece].kind == P_VAULT)
                    continue;
                if (PutIn(r, tries < 30 ? '?' : 0, list[i]))
                    break;
            }
    }
}

// ---------------------------------------------------------------------------

static int Generate(int depth, unsigned int seed)
{
    const gh_theme_t *t = &gh_themes[(depth - 1) % 6];
    int size = 34 + (depth > 4 ? 4 : depth) * 3, want = 7 + depth, i, tries, exitroom = -1, vault = -1;
    int keyroom = -1, x, y, pi;
    room_t *r;

    s_gr = seed * 2654435761u ^ (unsigned)depth * 40503u ^ 0x5bd1e995u;
    if (!s_gr) s_gr = 1;
    for (i = 0; i < 8; i++) GRnd(1);
    GH_MapClear(size, size);
    gh_map.door_tex = t->door;
    gh_map.frame_tex = t->frame;
    gh_map.step_tex = t->step;
    gh_map.sky = t->sky;
    s_nrooms = 0;

    // The first room, somewhere near an edge.
    pi = PickPiece(P_START, depth);
    r = &s_room[0];
    memset(r, 0, sizeof(*r));
    r->piece = pi;
    r->turn = GRnd(8);
    PieceSize(&s_pieces[pi], &r->w, &r->h);
    if (r->turn & 1) { i = r->w; r->w = r->h; r->h = i; }
    r->x = 3 + GRnd(size - r->w - 6);
    r->y = GRnd(2) ? 3 : size - 3 - r->h;
    r->parent = -1;
    PickZone(&r->z, 0, t, r->w * r->h, 0);
    s_nrooms = 1;
    Carve(0, t);

    for (tries = 0; s_nrooms < want && tries < 300; tries++)
    {
        // Lean toward the newest rooms, so floors stretch out.
        int to = GRnd(3) ? s_nrooms - 1 - GRnd(s_nrooms < 4 ? s_nrooms : 4) : GRnd(s_nrooms);
        Attach(to, P_ANY, depth, t);
    }
    if (s_nrooms < 6)
        return 0;

    // The way down: far from the start, behind a lock.
    for (tries = 0; tries < 60 && exitroom < 0; tries++)
    {
        int to = 0, k;
        for (k = 0; k < 4; k++)
        {
            int o = 1 + GRnd(s_nrooms - 1);
            if (s_room[o].depth > s_room[to].depth)
                to = o;
        }
        exitroom = Attach(to, depth == GH_LAST_FLOOR ? P_BOSS : P_EXIT, depth, t);
    }
    if (exitroom < 0)
        return 0;
    s_room[exitroom].locked = DOOR_BLUE;
    gh_map.c[s_room[exitroom].doory][s_room[exitroom].doorx].door = DOOR_BLUE;
    if (depth >= 2 && GRnd(100) < 75)
    {
        for (tries = 0; tries < 30 && vault < 0; tries++)
            vault = Attach(1 + GRnd(s_nrooms - 1), P_VAULT, depth, t);
        if (vault >= 0 && s_room[vault].parent != exitroom)
        {
            s_room[vault].locked = DOOR_RED;
            gh_map.c[s_room[vault].doory][s_room[vault].doorx].door = DOOR_RED;
        }
    }

    // Loops: a rock cell with floor on two opposite sides joins two rooms, if
    // they are far apart on foot and neither is locked.
    for (tries = 0, i = 0; tries < 600 && i < 2 + depth / 2; tries++)
    {
        int ew = GRnd(2), ra, rb;
        zone_t z;
        x = 3 + GRnd(size - 6);
        y = 3 + GRnd(size - 6);
        if (!gh_map.c[y][x].solid)
            continue;
        if (gh_map.c[y][x - 1].solid != gh_map.c[y][x + 1].solid
         || gh_map.c[y - 1][x].solid != gh_map.c[y + 1][x].solid
         || gh_map.c[y][x - 1].solid == ew || gh_map.c[y - 1][x].solid != ew)
            continue;
        ra = ew ? RoomAt(x - 1, y) : RoomAt(x, y - 1);
        rb = ew ? RoomAt(x + 1, y) : RoomAt(x, y + 1);
        if (ra < 0 || rb < 0 || ra == rb || s_room[ra].locked || s_room[rb].locked
         || s_pieces[s_room[ra].piece].kind == P_EXIT || s_pieces[s_room[rb].piece].kind == P_EXIT)
            continue;
        {
            const gh_cell_t *a = ew ? &gh_map.c[y][x - 1] : &gh_map.c[y - 1][x];
            const gh_cell_t *b = ew ? &gh_map.c[y][x + 1] : &gh_map.c[y + 1][x];
            int step = a->floor - b->floor;
            if (step > 24 || step < -24 || a->feat || b->feat)
                continue;
            Walk(ew ? x - 1 : x, ew ? y : y - 1, 0, 0);
            if (s_walk[ew ? y : y + 1][ew ? x + 1 : x] >= 0 && s_walk[ew ? y : y + 1][ew ? x + 1 : x] < 14)
                continue;
            memset(&z, 0, sizeof(z));
            z.floor = a->floor < b->floor ? a->floor : b->floor;
            z.ceil = z.floor + 96;
            z.light = t->light - 32;
            PutCell(x, y, GRnd(3) ? '+' : '.', &z, t);
            i++;
        }
    }

    // Keys: in a far room outside the lock, on a marked spot if it has one.
    for (i = 0; i < 2; i++)
    {
        int best = -1, bestd = -1, k;
        if (i == 1 && (vault < 0 || !s_room[vault].locked))
            break;
        Walk(gh_map.startx, gh_map.starty, 0, 0);
        for (k = 0; k < 10; k++)
        {
            int o = 1 + GRnd(s_nrooms - 1), d;
            if (o == exitroom || o == vault || o == keyroom || !Spot(o, 'K', &x, &y))
                if (o == exitroom || o == vault || o == keyroom || !Spot(o, 0, &x, &y))
                    continue;
            d = s_walk[y][x] + (Spot(o, 'K', &x, &y) ? 10 : 0);
            if (s_walk[y][x] > 0 && d > bestd)
            {
                best = o;
                bestd = d;
            }
        }
        if (best < 0)
            return 0;
        keyroom = best;
        PutIn(best, 'K', i == 0 ? 5 : 13);
    }

    Fill(depth);

    // Can it be finished? Collect keys until nothing changes, avoiding burning
    // floors, then look for the exit.
    {
        int keys = 0, before;
        do
        {
            before = keys;
            Walk(gh_map.startx, gh_map.starty, keys, 0);
            for (i = 0; i < gh_map.nthings; i++)
                if (s_walk[gh_map.things[i].y][gh_map.things[i].x] >= 0)
                {
                    if (gh_map.things[i].type == 5) keys |= 1 << DOOR_BLUE;
                    if (gh_map.things[i].type == 13) keys |= 1 << DOOR_RED;
                }
        } while (keys != before);
        if (s_walk[gh_map.exity][gh_map.exitx] < 20)
            return 0;
        // And not without the key.
        Walk(gh_map.startx, gh_map.starty, 0, 1);
        if (s_walk[gh_map.exity][gh_map.exitx] >= 0)
            return 0;
    }
    return 1;
}

int GH_GenTries;    // for tests

int GH_GenPickup(int t)
{
    return (t >= GH_STAFF && t <= GH_CRYSTAL) || t == 5 || t == 13 || t == 6 || t == 8 || t == 17 || t == 38 || t == 39 || t == 40
        || (t >= 2001 && t <= 2049 && t != 2028 && t != 2035);
}

void GH_MakeFloor(int mode, int depth, unsigned int seed)
{
    if (mode == MODE_GATEHOUSE)
    {
        Gatehouse();
        return;
    }
    if (mode == MODE_REACH)
    {
        if (gh_run.place == PLACE_SHIP)
            GH_ShipLevel();
        else if (gh_run.place == PLACE_CRATER_CAVE)
            GH_CraterCave();
        else if (gh_run.place == PLACE_MOON_CAVE)
            GH_MoonCave();
        else if (gh_run.place == PLACE_VAULT)
            GH_Vault();
        else if (gh_run.place == PLACE_DEEP)
            GH_DeepCave();
        else if (gh_run.place == PLACE_EXIT)
            GH_MoonExit();
        else if (gh_run.look != MOON_OCHRE)
            GH_MoonSurface();
        else
            GH_OutdoorLevel();
        return;
    }
    if (depth < 1) depth = 1;
    if (depth > GH_LAST_FLOOR) depth = GH_LAST_FLOOR;
    for (GH_GenTries = 1; GH_GenTries < 500; GH_GenTries++)
        if (Generate(depth, seed + GH_GenTries * 7919u))
            return;
    I_Error("GH_MakeFloor: no floor for seed %u", seed);
}
