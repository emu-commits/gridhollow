// Gridhollow level builder: turns a grid of cells into a Doom map in memory.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// How it works
// - A level is a grid of 64-unit cells (gh_cell_t). Hand-made and generated
//   levels both fill the same grid, so both go through this one builder.
// - Each cell is split into 3x3 parts at 0, 24, 40 and 64 units. Plain cells
//   use one set of values for all nine; a door cell puts a 16-unit door leaf in
//   the middle strip and a lower frame on both sides.
// - Neighbouring parts with the same values join into one sector. Every place
//   where two sectors (or a sector and rock) meet becomes a linedef.
// - Open-air levels (gh_map.outdoor) add three things at the part level: slopes
//   in steps of 8 units, corners of natural ground cut off at 45 degrees, and
//   shadows cast by a low sun.
// - Doom can't draw a map without BSP nodes. All lines here run along the two
//   axes or the two diagonals, and meet at whole coordinates, so a small node
//   builder is enough: split by the line that cuts the fewest walls and balances
//   the halves best, until every piece is convex.
// - The result is written as the ten standard map lumps in memory, and the
//   engine's own P_SetupLevel loads them as if they came from the WAD.

#include <stdlib.h>
#include <string.h>

#include "gh_level.h"
#include "gh_moon.h"
#include "gh_sky.h"
#include "gh_gen.h"
#include "gh_rpg.h"
#include "gh_turn.h"

#include "doomdata.h"
#include "doomtype.h"
#include "i_system.h"
#include "r_data.h"
#include "r_sky.h"
#include "r_state.h"
#include "w_file.h"
#include "w_wad.h"

gh_map_t gh_map;

#define GH_WALL(n) #n,
#define GH_FLAT(n)
static const char *const s_wallnames[] = {
    "-",
#include "gh_assets.def"
};
#undef GH_WALL
#undef GH_FLAT
#define GH_WALL(n)
#define GH_FLAT(n) #n,
static const char *const s_flatnames[] = {
#include "gh_assets.def"
};
#undef GH_WALL
#undef GH_FLAT

const char *GH_FlatName(int id) { return s_flatnames[id]; }

const char *GH_WallName(int id)
{
    static char name[9];
    strncpy(name, s_wallnames[id], 8);
    // Names with '-' can't be C identifiers; gh_assets.def writes them with '_'.
    if (name[0] == 'A' && name[1] == '_')
        name[1] = '-';
    return name;
}

void GH_MapClear(int w, int h)
{
    int x, y;
    memset(&gh_map, 0, sizeof(gh_map));
    gh_map.w = w;
    gh_map.h = h;
    gh_map.sky = 1;
    gh_map.door_tex = TX_SPCDOOR4;
    gh_map.frame_tex = TX_SUPPORT3;
    gh_map.step_tex = TX_STEP4;
    for (y = 0; y < GH_MAP_MAX; y++)
        for (x = 0; x < GH_MAP_MAX; x++)
            gh_map.c[y][x].solid = 1; // wall stays TX_NONE: use the room's walls
}

int GH_MapAddThing(int x, int y, int type, int angle)
{
    gh_thing_t *t;
    if (gh_map.nthings >= GH_MAX_THINGS)
        return 0;
    t = &gh_map.things[gh_map.nthings++];
    t->x = x;
    t->y = y;
    t->type = type;
    t->angle = angle;
    return 1;
}

// ---------------------------------------------------------------------------
// Growing buffers

typedef struct { byte *p; int n, cap, size; } buf_t;

static void *BufAdd(buf_t *b)
{
    if (b->n == b->cap)
    {
        b->cap = b->cap ? b->cap * 2 : 256;
        b->p = realloc(b->p, b->cap * b->size);
        if (b->p == NULL)
            I_Error("GH_BuildLumps: out of memory");
    }
    memset(b->p + b->n * b->size, 0, b->size);
    return b->p + b->n++ * b->size;
}

// ---------------------------------------------------------------------------
// Parts: the 3x3 split of each cell

#define FINE (GH_MAP_MAX * 3)

typedef struct
{
    short floor, ceil;
    unsigned char solid, light, special, ff, cf, wall;
    unsigned char door;     // 1 = the moving leaf itself
    unsigned char key;      // DOOR_* of the leaf or the frame beside it
    unsigned char frame;    // part of a door frame
    unsigned char side, riser, rail, land;  // see gh_cell_t
} part_t;

static part_t s_part[FINE][FINE];
static unsigned char s_cut[FINE][FINE][4];  // corner cut off, in units: SW SE NW NE
static short s_sec[FINE][FINE];      // sector number, -1 = rock

static int FineAt(int i)
{
    static const int off[3] = { 0, 24, 40 };
    return i / 3 * 64 + off[i % 3];
}

static int CellSolid(int x, int y)
{
    return x < 0 || y < 0 || x >= gh_map.w || y >= gh_map.h || gh_map.c[y][x].solid;
}

static void MakeParts(void)
{
    int x, y, i, j;

    for (y = 0; y < gh_map.h; y++)
        for (x = 0; x < gh_map.w; x++)
        {
            const gh_cell_t *c = &gh_map.c[y][x];
            part_t p;
            memset(&p, 0, sizeof(p));
            p.solid = c->solid;
            p.floor = c->floor;
            p.ceil = c->ceil;
            p.light = c->light;
            p.special = c->special;
            p.ff = c->ff;
            p.cf = c->cf;
            p.wall = c->wall;
            p.key = c->door;
            p.side = c->side;
            p.riser = c->riser;
            p.rail = c->rail;
            p.land = c->land;
            for (j = 0; j < 3; j++)
                for (i = 0; i < 3; i++)
                    s_part[y * 3 + j][x * 3 + i] = p;
            if (c->door)
            {
                // The way through runs east-west if both those sides are open.
                int ew = !CellSolid(x - 1, y) && !CellSolid(x + 1, y);
                // Headroom counts from the higher side, or a step up is a wall.
                int top = c->floor;
                for (i = -1; i <= 1; i += 2)
                {
                    const gh_cell_t *n = ew ? &gh_map.c[y][x + i] : &gh_map.c[y + i][x];
                    if (!n->solid && n->floor > top && n->floor <= c->floor + 24)
                        top = n->floor;
                }
                for (j = 0; j < 3; j++)
                    for (i = 0; i < 3; i++)
                    {
                        part_t *q = &s_part[y * 3 + j][x * 3 + i];
                        q->frame = 1;
                        q->ceil = top + 72;
                        q->special = 0;
                        q->wall = gh_map.frame_tex;
                        if ((ew ? i : j) == 1)
                        {
                            q->door = 1;
                            q->ceil = c->floor;
                            q->wall = TX_DOORTRAK;
                        }
                    }
            }
        }
}

// ---------------------------------------------------------------------------
// Open-air ground

static int Ground(int x, int y)
{
    return !CellSolid(x, y) && gh_map.c[y][x].land == LAND_GROUND && !gh_map.c[y][x].door;
}

// Slopes: a rise of 16 or 24 units between two cells becomes steps of 8, spread
// over the strips on both sides of the border. Boulders get a higher middle.
static void ShapeGround(void)
{
    int x, y, i, j, k;
    for (y = 0; y < gh_map.h; y++)
        for (x = 0; x < gh_map.w; x++)
        {
            const gh_cell_t *c = &gh_map.c[y][x];
            int off[2][3];       // rise of the west/middle/east and south/middle/north strips
            if (c->solid)
                continue;
            if (c->peak)
            {
                s_part[y * 3 + 1][x * 3 + 1].floor += c->peak;
                // Shoulders on two sides only, so no two boulders look the same.
                k = (x * 7 + y * 13) & 3;
                s_part[y * 3 + 1][x * 3 + (k & 1) * 2].floor += c->peak / 2;
                s_part[y * 3 + (k >> 1) * 2][x * 3 + 1].floor += c->peak * 3 / 4;
                continue;
            }
            if (!Ground(x, y))
                continue;
            memset(off, 0, sizeof(off));
            for (k = 0; k < 4; k++)
            {
                int nx = x + (k == 0 ? -1 : k == 1), ny = y + (k == 2 ? -1 : k == 3), d;
                if (!Ground(nx, ny))
                    continue;
                d = gh_map.c[ny][nx].floor - c->floor;
                off[k >> 1][(k & 1) * 2] = d >= 16 && d <= 24 ? 8 : d == -24 ? -8 : 0;
            }
            for (j = 0; j < 3; j++)
                for (i = 0; i < 3; i++)
                    s_part[y * 3 + j][x * 3 + i].floor += off[0][i] + off[1][j];
        }
}

static int TopAt(int fx, int fy)
{
    if (fx < 0 || fy < 0 || fx >= gh_map.w * 3 || fy >= gh_map.h * 3 || s_part[fy][fx].solid)
        return -32768;
    return s_part[fy][fx].floor;
}

static int FineOf(int v)
{
    int r = v % 64;
    return v < 0 ? -1 : v / 64 * 3 + (r < 24 ? 0 : r < 40 ? 1 : 2);
}

// The same with whatever stands in that cell, unless it is the cell asking.
static int ShadeAt(int fx, int fy, int cx, int cy)
{
    int top = TopAt(fx, fy);
    if (top > -32768 && (fx / 3 != cx || fy / 3 != cy))
        top += gh_map.c[fy / 3][fx / 3].stands;
    return top;
}

// One low sun in the south-west: what stands in the way of it leaves a shadow,
// and ground that leans away from it is a little darker.
static void LightGround(void)
{
    enum { SUNX = -22, SUNY = -11, SUNZ = 13, REACH = 36, DARK = 56 };
    static unsigned char light[FINE][FINE];
    int x, y, k;
    for (y = 0; y < gh_map.h * 3; y++)
        for (x = 0; x < gh_map.w * 3; x++)
        {
            const part_t *p = &s_part[y][x];
            int px = FineAt(x) + (x % 3 == 1 ? 8 : 12), py = FineAt(y) + (y % 3 == 1 ? 8 : 12);
            int l = p->light, lean;
            light[y][x] = l;
            if (p->solid || p->cf != FL_F_SKY1 || p->key || p->special)
                continue;
            if (p->land == LAND_GROUND)
            {
                lean = TopAt(FineOf(px - 28), FineOf(py - 14)) - TopAt(FineOf(px + 28), FineOf(py + 14));
                if (lean >= 16 && lean <= 48) l -= 16;
                if (lean <= -16 && lean >= -48) l += 16;
            }
            for (k = 1; k <= REACH; k++)
                if (ShadeAt(FineOf(px + SUNX * k), FineOf(py + SUNY * k), x / 3, y / 3) > p->floor + SUNZ * k + 12)
                {
                    l = p->light - (p->land == LAND_CRAG ? DARK - 16 : DARK);
                    break;
                }
            light[y][x] = l < 0 ? 0 : l > 255 ? 255 : l;
        }
    for (y = 0; y < gh_map.h * 3; y++)
        for (x = 0; x < gh_map.w * 3; x++)
            s_part[y][x].light = light[y][x];
}

static int SamePart(const part_t *a, const part_t *b);

static int SameButLight(const part_t *a, const part_t *b)
{
    part_t c = *b;
    c.light = a->light;
    return SamePart(a, &c);
}

// Corners of natural ground: where the parts around a corner match each other
// but not this one, the corner is theirs, cut off along a diagonal. (If a shadow
// falls between those two, it goes to the one on the east or west side.)
// Never cut where it would put a wall or a drop inside a cell that creatures
// use: the widest of them fill it to the edges.
static int WantsCut(int x, int y, int c)
{
    int dx = c & 1 ? 1 : -1, dy = c & 2 ? 1 : -1, rise;
    const part_t *p = &s_part[y][x], *a = &s_part[y][x + dx], *b = &s_part[y + dy][x], *d = &s_part[y + dy][x + dx];
    if (p->solid || p->key || p->land == LAND_BUILT || a->solid || a->key || b->solid || d->solid
     || (a->land == LAND_BUILT && p->land == LAND_GROUND)
     || !SameButLight(a, b) || !SameButLight(a, d)
     || (SameButLight(p, a) && (SamePart(p, a) || !SamePart(a, b) || !SamePart(a, d))))
        return 0;
    rise = a->floor - p->floor;
    return p->land != LAND_GROUND ? rise <= 24 : rise <= 24 && rise >= -24;
}

// A cave's rock: a corner that juts out into the open on both sides loses its edge.
// It only ever makes room, so nothing can get stuck on it.
static int JutsOut(int x, int y, int c)
{
    int dx = c & 1 ? 1 : -1, dy = c & 2 ? 1 : -1;
    const part_t *p = &s_part[y][x], *a = &s_part[y][x + dx], *b = &s_part[y + dy][x], *d = &s_part[y + dy][x + dx];
    return p->solid && !a->solid && !b->solid && !d->solid && !a->key && !b->key && !d->key
        && a->land == LAND_GROUND && b->land == LAND_GROUND && d->land == LAND_GROUND;
}

static void CutCorners(void)
{
    static unsigned char want[FINE][FINE];
    int x, y, c, W = gh_map.w * 3, H = gh_map.h * 3;
    memset(want, 0, sizeof(want));
    memset(s_cut, 0, sizeof(s_cut));
    if (!gh_map.outdoor && !gh_map.rough)
        return;
    for (y = 1; y < H - 1; y++)
        for (x = 1; x < W - 1; x++)
            for (c = 0; c < 4; c++)
                if (gh_map.rough ? JutsOut(x, y, c) : WantsCut(x, y, c))
                    want[y][x] |= 1 << c;
    for (y = 1; y < H - 1; y++)
        for (x = 1; x < W - 1; x++)
            for (c = 0; c < 4; c++)
            {
                int dx = c & 1 ? 1 : -1, dy = c & 2 ? 1 : -1;
                if (!(want[y][x] >> c & 1))
                    continue;
                // Half of the corner square if nothing else is cut from it or along
                // its two edges, or else a nick of 8 units: two always fit.
                s_cut[y][x][c] = x % 3 != 1 && y % 3 != 1
                    && want[y][x] == 1 << c
                    && !(want[y][x + dx] >> (c ^ 3) & 1) && !(want[y + dy][x] >> (c ^ 3) & 1) ? 24 : 8;
            }
}

static int SamePart(const part_t *a, const part_t *b)
{
    return a->floor == b->floor && a->ceil == b->ceil && a->light == b->light
        && a->special == b->special && a->ff == b->ff && a->cf == b->cf
        && a->door == b->door && a->frame == b->frame && a->key == b->key
        && a->side == b->side && a->riser == b->riser && a->rail == b->rail && a->land == b->land;
}

static buf_t s_sectors = { 0, 0, 0, sizeof(mapsector_t) };
static buf_t s_sides = { 0, 0, 0, sizeof(mapsidedef_t) };
static buf_t s_lines = { 0, 0, 0, sizeof(maplinedef_t) };
static buf_t s_verts = { 0, 0, 0, sizeof(mapvertex_t) };

static void MakeSectors(void)
{
    static int stack[FINE * FINE];
    int W = gh_map.w * 3, H = gh_map.h * 3;
    int x, y;

    memset(s_sec, -1, sizeof(s_sec));
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++)
        {
            const part_t *p = &s_part[y][x];
            mapsector_t *s;
            int n = 0, id;
            if (p->solid || s_sec[y][x] >= 0)
                continue;
            id = s_sectors.n;
            s = BufAdd(&s_sectors);
            s->floorheight = p->floor;
            s->ceilingheight = p->ceil;
            memcpy(s->floorpic, s_flatnames[p->ff], strlen(s_flatnames[p->ff]));
            memcpy(s->ceilingpic, s_flatnames[p->cf], strlen(s_flatnames[p->cf]));
            s->lightlevel = p->light;
            s->special = p->special;
            stack[n++] = y * W + x;
            s_sec[y][x] = id;
            while (n)
            {
                static const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
                int cur = stack[--n], cx = cur % W, cy = cur / W, d;
                for (d = 0; d < 4; d++)
                {
                    int nx = cx + dx[d], ny = cy + dy[d];
                    if (nx < 0 || ny < 0 || nx >= W || ny >= H || s_sec[ny][nx] >= 0
                     || s_part[ny][nx].solid || !SamePart(p, &s_part[ny][nx]))
                        continue;
                    s_sec[ny][nx] = id;
                    stack[n++] = ny * W + nx;
                }
            }
        }
}

// Vertices by place: chains of the same hash value.
#define VHASH 4096
static int s_vhead[VHASH];           // number + 1, 0 = none
static buf_t s_vnext = { 0, 0, 0, sizeof(int) };

static int Vertex(int x, int y)
{
    mapvertex_t *v = (mapvertex_t *)s_verts.p;
    int h = (x * 73 + y * 1021) & (VHASH - 1), i;
    for (i = s_vhead[h]; i; i = ((int *)s_vnext.p)[i - 1])
        if (v[i - 1].x == x && v[i - 1].y == y)
            return i - 1;
    v = BufAdd(&s_verts);
    v->x = x;
    v->y = y;
    *(int *)BufAdd(&s_vnext) = s_vhead[h];
    s_vhead[h] = s_verts.n;
    return s_verts.n - 1;
}

static void Tex(char *dst, int id)
{
    strncpy(dst, GH_WallName(id), 8);
}

static int KeyTex(int key)
{
    return key == DOOR_BLUE ? TX_DOORBLU : key == DOOR_YELLOW ? TX_DOORYEL
         : key == DOOR_RED ? TX_DOORRED : 0;
}

// A railing runs along the edge of a railed floor wherever the ground is out of
// a step's reach below it. Nobody walks through it, but shots do.
static int RailBetween(const part_t *a, const part_t *b)
{
    return (a->rail && a->floor - b->floor > 24) || (b->rail && b->floor - a->floor > 24);
}

static int Side(const part_t *me, const part_t *other, const part_t *rock, int sector, int offset)
{
    mapsidedef_t *s = BufAdd(&s_sides);
    int wall = me->wall;

    if (other == NULL && rock && rock->wall)
        wall = rock->wall;      // a pillar or shelf with a face of its own
    if (me->frame && !me->door && KeyTex(me->key))
        wall = KeyTex(me->key);
    s->sector = sector;
    s->textureoffset = offset & 255;
    Tex(s->toptexture, 0);
    Tex(s->bottomtexture, 0);
    Tex(s->midtexture, 0);
    if (other == NULL)
    {
        Tex(s->midtexture, wall);
    }
    else
    {
        if (other->ceil < me->ceil && !(other->cf == FL_F_SKY1 && me->cf == FL_F_SKY1))
        {
            Tex(s->toptexture, other->door ? gh_map.door_tex : other->side ? other->side : wall);
            if (other->door)
                s->textureoffset = 0;
            if (other->key == DOOR_SEALED)
                s->rowoffset = -56;             // a carved face: its top at the top, not its foot at the foot
        }
        if (other->floor > me->floor)
            Tex(s->bottomtexture, other->floor - me->floor <= 24
                ? other->riser ? other->riser : gh_map.step_tex : other->side ? other->side : wall);
        if (RailBetween(me, other))
            Tex(s->midtexture, me->rail ? me->rail : other->rail);
    }
    return s_sides.n - 1;
}

// The linedef from (x1, y1) to (x2, y2), with part f in front (on the right).
static void Emit(int x1, int y1, int x2, int y2, const part_t *f, int sf, const part_t *k, int sk, int off, int len)
{
    maplinedef_t *l = BufAdd(&s_lines);
    l->v1 = Vertex(x1, y1);
    l->v2 = Vertex(x2, y2);
    l->sidenum[0] = Side(f, k->solid ? NULL : k, k, sf, off);
    if (k->solid)
    {
        l->sidenum[1] = -1;
        l->flags = ML_BLOCKING | (f->door ? ML_DONTPEGBOTTOM : 0);
    }
    else
    {
        l->sidenum[1] = Side(k, f, NULL, sk, -off - len);
        l->flags = ML_TWOSIDED | (RailBetween(f, k) ? ML_BLOCKING | ML_DONTPEGBOTTOM : 0);
        if (k->door)
        {
            static const int spec[] = { 0, 31, 32, 34, 33, 0 }; // open and stay open
            l->special = spec[k->key];
        }
    }
}

// One line between part a (on the low side: west or south) and part b.
// vert: the line runs north-south at x = at from y0 to y1.
static void Line(int vert, int at, int from, int to, const part_t *a, int sa,
                 const part_t *b, int sb)
{
    int x1, y1, x2, y2, front_is_b;
    const part_t *f, *k;
    int sf, sk, off;

    // A door leaf goes on the back side, so Use works from both sides of it.
    if (a->solid || (!b->solid && a->door))
        front_is_b = 1;
    else if (b->solid || b->door)
        front_is_b = 0;
    else
        front_is_b = 1;
    f = front_is_b ? b : a;
    k = front_is_b ? a : b;
    sf = front_is_b ? sb : sa;
    sk = front_is_b ? sa : sb;

    // The front side is on the right of the direction of travel.
    if (vert)
    {
        x1 = x2 = at;
        y1 = front_is_b ? from : to;   // east side in front: go north
        y2 = front_is_b ? to : from;
        off = front_is_b ? y1 : -y1;
    }
    else
    {
        y1 = y2 = at;
        x1 = front_is_b ? to : from;   // north side in front: go west
        x2 = front_is_b ? from : to;
        off = front_is_b ? -x1 : x1;
    }

    Emit(x1, y1, x2, y2, f, sf, k, sk, off, to - from);
}

static int SameEdge(int vert, int at, int i, int j)
{
    // Do edge cells i and j along the same grid line belong to one linedef?
    const part_t *a0, *b0, *a1, *b1;
    int sa0, sb0, sa1, sb1;
#define EDGE(n, A, B, SA, SB) \
    if (vert) { A = &s_part[n][at - 1]; B = &s_part[n][at]; SA = s_sec[n][at - 1]; SB = s_sec[n][at]; } \
    else { A = &s_part[at - 1][n]; B = &s_part[at][n]; SA = s_sec[at - 1][n]; SB = s_sec[at][n]; }
    EDGE(i, a0, b0, sa0, sb0)
    EDGE(j, a1, b1, sa1, sb1)
#undef EDGE
    return sa0 == sa1 && sb0 == sb1 && a0->wall == a1->wall && b0->wall == b1->wall;
}

// How much of the border between two parts is cut away at its low (hi = 0) or
// high end. At most one of the two parts has its corner cut there.
static int EdgeCut(int vert, int at, int n, int hi)
{
    // Corners: bit 0 east, bit 1 north. Part a is west or south of the border.
    int a = vert ? s_cut[n][at - 1][hi ? 3 : 1] : s_cut[at - 1][n][hi ? 3 : 2];
    int b = vert ? s_cut[n][at][hi ? 2 : 0] : s_cut[at][n][hi ? 1 : 0];
    return a > b ? a : b;
}

static void DiagonalLines(void)
{
    int x, y, c;
    for (y = 1; y < gh_map.h * 3 - 1; y++)
        for (x = 1; x < gh_map.w * 3 - 1; x++)
            for (c = 0; c < 4; c++)
            {
                int n = s_cut[y][x][c], dx = c & 1 ? 1 : -1, dy = c & 2 ? 1 : -1, t;
                int kx = FineAt(x + (dx > 0)), ky = FineAt(y + (dy > 0));
                int x1 = kx - dx * n, y1 = ky, x2 = kx, y2 = ky - dy * n;
                if (!n)
                    continue;
                if (dx == dy) // keep the corner's new owner on the right
                {
                    t = x1; x1 = x2; x2 = t;
                    t = y1; y1 = y2; y2 = t;
                }
                Emit(x1, y1, x2, y2, &s_part[y][x + dx], s_sec[y][x + dx], &s_part[y][x], s_sec[y][x],
                     (x1 + y1) & 63, n * 181 / 128);
                if (s_sec[y][x + dx] != s_sec[y + dy][x]) // a shadow's edge runs into the corner
                {
                    const part_t *a = &s_part[y][x + dx], *b = &s_part[y + dy][x];
                    int sa = s_sec[y][x + dx], sb = s_sec[y + dy][x], from = dx > 0 ? kx - n : kx;
                    if (dy > 0)
                        Line(0, ky, from, from + n, a, sa, b, sb);
                    else
                        Line(0, ky, from, from + n, b, sb, a, sa);
                }
            }
}

static void MakeLines(void)
{
    int W = gh_map.w * 3, H = gh_map.h * 3;
    int vert, at, n;

    // The outer ring of cells is always rock, so edges start at 1.
    for (vert = 0; vert < 2; vert++)
        for (at = 1; at < (vert ? W : H); at++)
            for (n = 0; n < (vert ? H : W); )
            {
                int sa = vert ? s_sec[n][at - 1] : s_sec[at - 1][n];
                int sb = vert ? s_sec[n][at] : s_sec[at][n];
                int end = n + 1, from, to;
                if (sa == sb)
                {
                    n++;
                    continue;
                }
                from = FineAt(n) + EdgeCut(vert, at, n, 0);
                while (end < (vert ? H : W) && SameEdge(vert, at, n, end)
                    && !EdgeCut(vert, at, end - 1, 1) && !EdgeCut(vert, at, end, 0)
                    && FineAt(end + 1) - FineAt(n) <= 1024)
                    end++;
                to = FineAt(end) - EdgeCut(vert, at, end - 1, 1);
                if (to > from)
                    Line(vert, FineAt(at), from, to,
                     vert ? &s_part[n][at - 1] : &s_part[at - 1][n], sa,
                     vert ? &s_part[n][at] : &s_part[at][n], sb);
                n = end;
            }
    if (gh_map.outdoor || gh_map.rough)
        DiagonalLines();
}

// ---------------------------------------------------------------------------
// BSP nodes

typedef struct { short x1, y1, x2, y2, line, side, off; } bseg_t;

static buf_t s_segs = { 0, 0, 0, sizeof(mapseg_t) };
static buf_t s_ssecs = { 0, 0, 0, sizeof(mapsubsector_t) };
static buf_t s_nodes = { 0, 0, 0, sizeof(mapnode_t) };

static void Box(const bseg_t *s, int n, short *box)
{
    int i;
    box[0] = box[3] = -32768;   // top, right
    box[1] = box[2] = 32767;    // bottom, left
    for (i = 0; i < n; i++)
    {
        const short xs[2] = { s[i].x1, s[i].x2 }, ys[2] = { s[i].y1, s[i].y2 };
        int k;
        for (k = 0; k < 2; k++)
        {
            if (ys[k] > box[0]) box[0] = ys[k];
            if (ys[k] < box[1]) box[1] = ys[k];
            if (xs[k] < box[2]) box[2] = xs[k];
            if (xs[k] > box[3]) box[3] = xs[k];
        }
    }
}

// The four ways a splitting line can run, each through every point where its
// measure is c. Over() is positive to the right of it.
//   0 north, x = c   1 east, y = c   2 north-east, x - y = c   3 south-east, x + y = c
static int Way(const bseg_t *s)
{
    if (s->x1 == s->x2) return 0;
    if (s->y1 == s->y2) return 1;
    return (s->x2 > s->x1) == (s->y2 > s->y1) ? 2 : 3;
}

static int Measure(int way, int x, int y)
{
    return way == 0 ? x : way == 1 ? y : way == 2 ? x - y : x + y;
}

static int Over(int way, int c, int x, int y)
{
    int d = Measure(way, x, y) - c;
    return way == 0 || way == 2 ? d : -d;
}

// Which side of the line does a seg lie on? 1 right, 2 left, 3 both.
static int SegSide(const bseg_t *s, int way, int c)
{
    int a = Over(way, c, s->x1, s->y1), b = Over(way, c, s->x2, s->y2);
    if (a == 0 && b == 0)
    {
        // On the line: the seg belongs with the space in front of it.
        int same = way == 0 ? s->y2 > s->y1 : s->x2 > s->x1;
        return same ? 1 : 2;
    }
    if (a >= 0 && b >= 0)
        return 1;
    if (a <= 0 && b <= 0)
        return 2;
    return 3;
}

static int Angle(const bseg_t *s)
{
    int dx = s->x2 - s->x1, dy = s->y2 - s->y1;
    if (!dy) return dx > 0 ? 0 : 0x8000;
    if (!dx) return dy > 0 ? 0x4000 : 0xC000;
    return dx > 0 ? dy > 0 ? 0x2000 : 0xE000 : dy > 0 ? 0x6000 : 0xA000;
}

static int BuildNode(bseg_t *s, int n)
{
    static unsigned char tried[4][GH_MAP_MAX * 192 + 1];
    static const int dirx[4] = { 0, 64, 64, 64 }, diry[4] = { 64, 0, 64, -64 };
    int best = 0x7fffffff, bway = 0, bc = 0, i, j;
    // Big open-air levels have thousands of pieces: look at some of them only.
    int hop = gh_map.outdoor && n > 600 ? n / 300 : 1;
    bseg_t *r, *l;
    int nr = 0, nl = 0, id, c0, c1;
    mapnode_t *nd;
    short boxr[4], boxl[4];

    memset(tried, 0, sizeof(tried));
    for (i = 0; i < n; i += hop)
    {
        int way = Way(&s[i]);
        int c = Measure(way, s[i].x1, s[i].y1);
        int right = 0, left = 0, split = 0, cost;
        if (tried[way][c + GH_MAP_MAX * 64])
            continue;
        tried[way][c + GH_MAP_MAX * 64] = 1;
        for (j = 0; j < n; j++)
        {
            int sd = SegSide(&s[j], way, c);
            right += sd & 1;
            left += sd >> 1;
            split += sd == 3;
            if (split * 12 > best)
                break;
        }
        if (j < n || !right || !left)
            continue;
        cost = split * 12 + abs(right - left);
        if (cost < best)
        {
            best = cost;
            bway = way;
            bc = c;
        }
    }

    if (best == 0x7fffffff)
    {
        // Nothing splits it: this piece is convex, make a subsector.
        mapsubsector_t *ss = BufAdd(&s_ssecs);
        ss->numsegs = n;
        ss->firstseg = s_segs.n;
        for (i = 0; i < n; i++)
        {
            mapseg_t *g = BufAdd(&s_segs);
            g->v1 = Vertex(s[i].x1, s[i].y1);
            g->v2 = Vertex(s[i].x2, s[i].y2);
            g->angle = (short)Angle(&s[i]);
            g->linedef = s[i].line;
            g->side = s[i].side;
            g->offset = s[i].off;
        }
        return (s_ssecs.n - 1) | NF_SUBSECTOR;
    }

    r = malloc(n * sizeof(*r));
    l = malloc(n * sizeof(*l));
    if (!r || !l)
        I_Error("GH_BuildLumps: out of memory");
    for (i = 0; i < n; i++)
    {
        int sd = SegSide(&s[i], bway, bc);
        if (sd == 3)
        {
            bseg_t a = s[i], b = s[i];
            int oa = Over(bway, bc, a.x1, a.y1), ob = Over(bway, bc, a.x2, a.y2), dx, dy, len;
            // Always a whole number: every line's measure is a multiple of 8.
            dx = (a.x2 - a.x1) * oa / (oa - ob);
            dy = (a.y2 - a.y1) * oa / (oa - ob);
            a.x2 = b.x1 = s[i].x1 + dx;
            a.y2 = b.y1 = s[i].y1 + dy;
            len = !dx ? abs(dy) : !dy ? abs(dx) : abs(dx) * 181 / 128;
            b.off += len;
            if (oa > 0) { r[nr++] = a; l[nl++] = b; }
            else { l[nl++] = a; r[nr++] = b; }
        }
        else if (sd == 1)
            r[nr++] = s[i];
        else
            l[nl++] = s[i];
    }
    Box(r, nr, boxr);
    Box(l, nl, boxl);
    c0 = BuildNode(r, nr);
    c1 = BuildNode(l, nl);
    free(r);
    free(l);

    id = s_nodes.n;
    nd = BufAdd(&s_nodes);
    nd->x = bway == 1 ? 0 : bc;
    nd->y = bway == 1 ? bc : 0;
    nd->dx = dirx[bway];
    nd->dy = diry[bway];
    memcpy(nd->bbox[0], boxr, sizeof(boxr));
    memcpy(nd->bbox[1], boxl, sizeof(boxl));
    nd->children[0] = c0;
    nd->children[1] = c1;
    return id;
}

static void MakeNodes(void)
{
    const maplinedef_t *l = (maplinedef_t *)s_lines.p;
    bseg_t *s = malloc((s_lines.n * 2 + 1) * sizeof(*s));
    int i, n = 0;

    if (!s)
        I_Error("GH_BuildLumps: out of memory");
    for (i = 0; i < s_lines.n; i++, l++)
    {
        const mapvertex_t *v = (mapvertex_t *)s_verts.p;
        bseg_t a = { v[l->v1].x, v[l->v1].y, v[l->v2].x, v[l->v2].y, i, 0, 0 };
        s[n++] = a;
        if (l->sidenum[1] != -1)
        {
            bseg_t b = { a.x2, a.y2, a.x1, a.y1, i, 1, 0 };
            s[n++] = b;
        }
    }
    BuildNode(s, n);
    free(s);
}

// ---------------------------------------------------------------------------
// Blockmap, things, reject

#define BLOCK 128
#define BORG (-8)       // origin off the grid, so no wall lies on a block edge

static short *s_blockmap;
static int s_blocksize;

static void MakeBlockmap(void)
{
    int bw = (gh_map.w * 64 + 8) / BLOCK + 1, bh = (gh_map.h * 64 + 8) / BLOCK + 1;
    const maplinedef_t *l = (maplinedef_t *)s_lines.p;
    const mapvertex_t *v = (mapvertex_t *)s_verts.p;
    int *count = calloc(bw * bh, sizeof(int));
    int pass, i, total = 4 + bw * bh;

    for (pass = 0; pass < 2; pass++)
    {
        for (i = 0; i < s_lines.n; i++)
        {
            int x1 = v[l[i].v1].x, x2 = v[l[i].v2].x, y1 = v[l[i].v1].y, y2 = v[l[i].v2].y;
            int bx, by, t;
            if (x1 > x2) { t = x1; x1 = x2; x2 = t; }
            if (y1 > y2) { t = y1; y1 = y2; y2 = t; }
            for (by = (y1 - BORG) / BLOCK; by <= (y2 - BORG) / BLOCK; by++)
                for (bx = (x1 - BORG) / BLOCK; bx <= (x2 - BORG) / BLOCK; bx++)
                {
                    int b = by * bw + bx;
                    if (pass)
                        s_blockmap[s_blockmap[4 + b] + 1 + count[b]] = i;
                    count[b]++;
                }
        }
        if (pass == 0)
        {
            int at = total;
            for (i = 0; i < bw * bh; i++)
                total += count[i] + 2;
            if (total > 32767)
                I_Error("GH_BuildLumps: blockmap too big");
            s_blocksize = total * 2;
            s_blockmap = malloc(s_blocksize);
            s_blockmap[0] = s_blockmap[1] = BORG;
            s_blockmap[2] = bw;
            s_blockmap[3] = bh;
            for (i = 0; i < bw * bh; i++)
            {
                s_blockmap[4 + i] = at;
                s_blockmap[at] = 0;
                s_blockmap[at + 1 + count[i]] = -1;
                at += count[i] + 2;
                count[i] = 0;
            }
        }
    }
    free(count);
}

// The lumps, one after another in one block, behind a fake WAD file.
static byte *s_image;
static int s_imagesize;
static int s_lumpat[ML_BLOCKMAP + 1], s_lumplen[ML_BLOCKMAP + 1];
static int s_counts[5];

static size_t MemRead(wad_file_t *f, unsigned int offset, void *buffer, size_t len)
{
    if (offset >= f->length)
        return 0;
    if (offset + len > f->length)
        len = f->length - offset;
    memcpy(buffer, f->mapped + offset, len);
    return len;
}

static wad_file_class_t s_memclass = { NULL, NULL, MemRead };
static wad_file_t s_memfile = { &s_memclass, NULL, 0 };

static void Reset(buf_t *b) { b->n = 0; }

int GH_BuildLumps(void)
{
    mapthing_t *things;
    const void *src[ML_BLOCKMAP + 1];
    int i, at = 0, rejectlen;

    Reset(&s_sectors); Reset(&s_sides); Reset(&s_lines); Reset(&s_verts);
    Reset(&s_segs); Reset(&s_ssecs); Reset(&s_nodes); Reset(&s_vnext);
    memset(s_vhead, 0, sizeof(s_vhead));
    MakeParts();
    if (gh_map.outdoor || gh_map.rough)
        ShapeGround();
    if (gh_map.outdoor)
        LightGround();
    CutCorners();
    MakeSectors();
    MakeLines();
    MakeNodes();
    MakeBlockmap();
    if (s_nodes.n == 0 || s_lines.n == 0)
        return 0;

    things = calloc(gh_map.nthings + 1, sizeof(*things));
    things[0].x = gh_map.startx * 64 + 32;
    things[0].y = gh_map.starty * 64 + 32;
    things[0].type = 1;
    things[0].options = 7;
    for (i = 0; i < gh_map.nthings; i++)
    {
        const gh_thing_t *t = &gh_map.things[i];
        if (t->type == 1)
        {
            things[0].angle = t->angle;
            things[0].x = t->x * 64 + 32;
            things[0].y = t->y * 64 + 32;
            continue;
        }
        things[i + 1].x = t->x * 64 + 32;
        things[i + 1].y = t->y * 64 + 32;
        things[i + 1].angle = t->angle;
        things[i + 1].type = t->type;
        things[i + 1].options = 7;
    }
    rejectlen = (s_sectors.n * s_sectors.n + 7) / 8;

    memset(src, 0, sizeof(src));
    memset(s_lumplen, 0, sizeof(s_lumplen));
#define LUMP(id, p, len) src[id] = p; s_lumplen[id] = len;
    LUMP(ML_THINGS, things, (gh_map.nthings + 1) * (int)sizeof(*things))
    LUMP(ML_LINEDEFS, s_lines.p, s_lines.n * s_lines.size)
    LUMP(ML_SIDEDEFS, s_sides.p, s_sides.n * s_sides.size)
    LUMP(ML_VERTEXES, s_verts.p, s_verts.n * s_verts.size)
    LUMP(ML_SEGS, s_segs.p, s_segs.n * s_segs.size)
    LUMP(ML_SSECTORS, s_ssecs.p, s_ssecs.n * s_ssecs.size)
    LUMP(ML_NODES, s_nodes.p, s_nodes.n * s_nodes.size)
    LUMP(ML_SECTORS, s_sectors.p, s_sectors.n * s_sectors.size)
    LUMP(ML_BLOCKMAP, s_blockmap, s_blocksize)
#undef LUMP
    s_lumplen[ML_REJECT] = rejectlen; // all zero: every pair may see each other

    for (i = ML_THINGS; i <= ML_BLOCKMAP; i++)
    {
        s_lumpat[i] = at;
        at += (s_lumplen[i] + 7) & ~7;
    }
    free(s_image);
    s_image = calloc(1, at);
    s_imagesize = at;
    for (i = ML_THINGS; i <= ML_BLOCKMAP; i++)
        if (src[i])
            memcpy(s_image + s_lumpat[i], src[i], s_lumplen[i]);
    free(things);
    free(s_blockmap);
    s_counts[0] = s_lines.n;
    s_counts[1] = s_sectors.n;
    s_counts[2] = s_segs.n;
    s_counts[3] = s_ssecs.n;
    s_counts[4] = s_nodes.n;
    return 1;
}

unsigned int GH_LumpsHash(void)
{
    unsigned int h = 2166136261u;
    int i;
    for (i = 0; i < s_imagesize; i++)
        h = (h ^ s_image[i]) * 16777619u;
    return h;
}

int GH_LumpCounts(int what) { return s_counts[what]; }

void GH_PrepareLevel(int markerlump)
{
    int i;
    GH_MakeFloor(GH_MODE(), gh_run.depth, gh_run.seed);
    if (!GH_BuildLumps())
        I_Error("GH_PrepareLevel: the level came out empty");
    GH_LevelComing();
    if (gh_map.sky == SKY_OUTDOOR)
        skytexture = R_TextureNumForName("GHSKY"); // the other levels keep Doom's choice
    // A sky's last 128 rows are what Doom would show, its row 100 on the horizon.
    // Rows above those are there for looking up.
    skytexturemid = textureheight[skytexture] - 28 * FRACUNIT;
    if (gh_map.sky == SKY_MADE)
    {
        GH_SkyMoon(gh_run.look, gh_run.seed);
        skytexturemid = GH_SKY_LINE * FRACUNIT;
    }
    else if (gh_map.sky == SKY_SPACE)
    {
        GH_SkySpace(GH_MoonOffer(0), GH_MoonOffer(1));
        skytexturemid = GH_SPACE_LINE * FRACUNIT;
    }
    else
        GH_SkyForget();
    s_memfile.mapped = s_image;
    s_memfile.length = s_imagesize;
    for (i = ML_THINGS; i <= ML_BLOCKMAP; i++)
    {
        lumpinfo_t *l = &lumpinfo[markerlump + i];
        l->wad_file = &s_memfile;
        l->position = s_lumpat[i];
        l->size = s_lumplen[i];
        l->cache = NULL;
    }
}
