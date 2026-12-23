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
// - Doom can't draw a map without BSP nodes. All lines here run along the two
//   axes at whole coordinates, so a small node builder is enough: split by the
//   line that cuts the fewest walls and balances the halves best, until every
//   piece is convex.
// - The result is written as the ten standard map lumps in memory, and the
//   engine's own P_SetupLevel loads them as if they came from the WAD.

#include <stdlib.h>
#include <string.h>

#include "gh_level.h"
#include "gh_gen.h"
#include "gh_rpg.h"
#include "gh_turn.h"

#include "doomdata.h"
#include "doomtype.h"
#include "i_system.h"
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
} part_t;

static part_t s_part[FINE][FINE];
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

static int SamePart(const part_t *a, const part_t *b)
{
    return a->floor == b->floor && a->ceil == b->ceil && a->light == b->light
        && a->special == b->special && a->ff == b->ff && a->cf == b->cf
        && a->door == b->door && a->frame == b->frame && a->key == b->key;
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

static int Vertex(int x, int y)
{
    mapvertex_t *v = (mapvertex_t *)s_verts.p;
    int i;
    for (i = s_verts.n - 1; i >= 0; i--)
        if (v[i].x == x && v[i].y == y)
            return i;
    v = BufAdd(&s_verts);
    v->x = x;
    v->y = y;
    return s_verts.n - 1;
}

static void Tex(char *dst, int id)
{
    const char *n = s_wallnames[id];
    memset(dst, 0, 8);
    strncpy(dst, n, 8);
    // Names with '-' can't be C identifiers; gh_assets.def writes them with '_'.
    if (n[0] == 'A' && n[1] == '_')
        dst[1] = '-';
}

static int KeyTex(int key)
{
    return key == DOOR_BLUE ? TX_DOORBLU : key == DOOR_YELLOW ? TX_DOORYEL
         : key == DOOR_RED ? TX_DOORRED : 0;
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
            Tex(s->toptexture, other->door ? gh_map.door_tex : wall);
            if (other->door)
                s->textureoffset = 0;
        }
        if (other->floor > me->floor)
            Tex(s->bottomtexture, other->floor - me->floor <= 24 ? gh_map.step_tex : wall);
    }
    return s_sides.n - 1;
}

// One line between part a (on the low side: west or south) and part b.
// vert: the line runs north-south at x = at from y0 to y1.
static void Line(int vert, int at, int from, int to, const part_t *a, int sa,
                 const part_t *b, int sb)
{
    maplinedef_t *l;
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

    l = BufAdd(&s_lines);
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
        int len = to - from;
        l->sidenum[1] = Side(k, f, NULL, sk, -off - len);
        l->flags = ML_TWOSIDED;
        if (k->door)
        {
            static const int spec[] = { 0, 31, 32, 34, 33 }; // open and stay open
            l->special = spec[k->key];
        }
    }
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
                int end = n + 1;
                if (sa == sb)
                {
                    n++;
                    continue;
                }
                while (end < (vert ? H : W) && SameEdge(vert, at, n, end)
                    && FineAt(end + 1) - FineAt(n) <= 1024)
                    end++;
                Line(vert, FineAt(at), FineAt(n), FineAt(end),
                     vert ? &s_part[n][at - 1] : &s_part[at - 1][n], sa,
                     vert ? &s_part[n][at] : &s_part[at][n], sb);
                n = end;
            }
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

// Which side of the line at c does a seg lie on? 1 right, 2 left, 3 both.
// A vertical line runs north (right = east); a horizontal one runs east
// (right = south).
static int SegSide(const bseg_t *s, int vert, int c)
{
    int a = vert ? s->x1 : -s->y1, b = vert ? s->x2 : -s->y2;
    int cc = vert ? c : -c;
    if (a == cc && b == cc)
    {
        // On the line: the seg belongs with the space in front of it.
        int same = vert ? s->y2 > s->y1 : s->x2 > s->x1;
        return same ? 1 : 2;
    }
    if (a >= cc && b >= cc)
        return 1;
    if (a <= cc && b <= cc)
        return 2;
    return 3;
}

static int BuildNode(bseg_t *s, int n)
{
    static unsigned char tried[2][GH_MAP_MAX * 64 + 1];
    int best = 0x7fffffff, bvert = 0, bc = 0, i, j;
    bseg_t *r, *l;
    int nr = 0, nl = 0, id, c0, c1;
    mapnode_t *nd;
    short boxr[4], boxl[4];

    memset(tried, 0, sizeof(tried));
    for (i = 0; i < n; i++)
    {
        int vert = s[i].x1 == s[i].x2;
        int c = vert ? s[i].x1 : s[i].y1;
        int right = 0, left = 0, split = 0, cost;
        if (tried[vert][c])
            continue;
        tried[vert][c] = 1;
        for (j = 0; j < n; j++)
        {
            int sd = SegSide(&s[j], vert, c);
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
            bvert = vert;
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
            g->angle = s[i].x2 > s[i].x1 ? 0 : s[i].y2 > s[i].y1 ? 0x4000
                     : s[i].x2 < s[i].x1 ? (short)0x8000 : (short)0xC000;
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
        int sd = SegSide(&s[i], bvert, bc);
        if (sd == 3)
        {
            bseg_t a = s[i], b = s[i];
            int len;
            if (bvert)
            {
                a.x2 = b.x1 = bc;
                len = abs(bc - s[i].x1);
            }
            else
            {
                a.y2 = b.y1 = bc;
                len = abs(bc - s[i].y1);
            }
            b.off += len;
            if (SegSide(&a, bvert, bc) == 1) { r[nr++] = a; l[nl++] = b; }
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
    nd->x = bvert ? bc : 0;
    nd->y = bvert ? 0 : bc;
    nd->dx = bvert ? 0 : 64;
    nd->dy = bvert ? 64 : 0;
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
    Reset(&s_segs); Reset(&s_ssecs); Reset(&s_nodes);
    MakeParts();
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
    GH_MakeFloor(gh_run.mode, gh_run.depth, gh_run.seed);
    if (!GH_BuildLumps())
        I_Error("GH_PrepareLevel: the level came out empty");
    GH_LevelComing();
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
