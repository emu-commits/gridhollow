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
#include "gh_rpg.h"

#include "i_system.h"

const gh_theme_t gh_themes[] = {
    { "gatehouse", TX_STONE2, TX_STONE3, TX_PANBOOK,
      FL_FLOOR4_8, FL_FLAT5_4, FL_CEIL5_1, FL_TLITE6_1, FL_FWATER1,
      TX_SPCDOOR4, TX_SUPPORT3, TX_STEP4, 144, 1, 46, 30 },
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
            c->feat = FEAT_HAZARD;
            c->light = c->light < 160 ? 160 : c->light;
            break;
        case '^': case 'k': c->floor += 16; c->ff = t->floor2; break;
        case 'v': c->floor -= 16; break;
        case '"': c->cf = FL_F_SKY1; break;
        case '+': c->door = DOOR_PLAIN; break;
        case 'B': c->door = DOOR_BLUE; break;
        case 'Y': c->door = DOOR_YELLOW; break;
        case 'R': c->door = DOOR_RED; break;
        case 'S': thing = 1; gh_map.startx = x; gh_map.starty = y; break;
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
    "#########w.o.I.o.w##..E..###",
    "#########wD..*...w##.....###",
    "#########w..*W*...B...D..###",
    "#########w...*...w##.....###",
    "#########w.oh..o.w##G.m..###",
    "#########www...www##T.p.T###",
    "#############.##############",
    "#############+##############",
    "##########T......T#..L..^^##",
    "##\"q\"\"\"\"\"#...**...#..L..k^##",
    "##\"\"\"\"\"\"\"#..o..o..#..L...I##",
    "##\"\"\"\"\"\"\"#........+...*...##",
    "##\"\"\"\"\"\"\"+...Z....#..L....##",
    "##\"\"S\"\"\"\"#..o..oZ.#..L..Z.##",
    "##\"\"\"\"\"\"\"#...**.s.#.aL..s.##",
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

void GH_MakeFloor(int mode, int depth, unsigned int seed)
{
    (void)mode;
    (void)depth;
    (void)seed;
    Gatehouse();
}
