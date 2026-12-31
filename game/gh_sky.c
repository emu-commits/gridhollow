// Gridhollow skies and globes, worked out by the game itself.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// How it works
// - Ochre Reach has a sky picture of its own in the game's data. The other moons, and
//   the view from the ship, are made here when the level is built: haze, stars, a moon
//   or two and a far ridge. That costs no download, and no two games look alike.
// - A globe is a disc whose dots are looked up in a small map of that moon (s_map): what
//   it is made of, from the same floor art as its ground, and which way the craters lean.
//   Light and dark come from the engine's own colour tables, with a fine grain.
// - Only pictures: nothing here is read by the rules, so floating point is fine.

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "gh_sky.h"
#include "gh_rpg.h"
#include "gh_level.h"
#include "gh_moon.h"

#include "doomdef.h"
#include "r_data.h"
#include "r_state.h"
#include "w_wad.h"
#include "z_zone.h"

unsigned char *gh_sky;

static const unsigned char s_dots[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };

static float Clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

static unsigned int Mix(int x, int y, int salt)
{
    unsigned int h = x * 374761393u + y * 668265263u + salt * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

// Smooth noise, 0..1. px: the picture repeats after this many bumps sideways (0: never).
static float Bump(float x, float y, int px, int salt)
{
    int ix = (int)floorf(x), iy = (int)floorf(y), jx = ix + 1;
    float fx = x - ix, fy = y - iy, a, b, c, d;
    if (px)
    {
        ix = ((ix % px) + px) % px;
        jx = (ix + 1) % px;
    }
    a = (Mix(ix, iy, salt) & 1023) / 1023.0f; b = (Mix(jx, iy, salt) & 1023) / 1023.0f;
    c = (Mix(ix, iy + 1, salt) & 1023) / 1023.0f; d = (Mix(jx, iy + 1, salt) & 1023) / 1023.0f;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}

int GH_NearestColour(int r, int g, int b)
{
    const byte *pal = W_CacheLumpName("PLAYPAL", PU_CACHE);
    int i, best = 0, near = 1 << 30;
    for (i = 0; i < 255; i++)
    {
        int x = pal[i * 3] - r, y = pal[i * 3 + 1] - g, z = pal[i * 3 + 2] - b, d = 3 * x * x + 5 * y * y + 2 * z * z;
        if (d < near) { near = d; best = i; }
    }
    return best;
}

// ---------------------------------------------------------------------------
// Globes

#define MAP 128
typedef struct { unsigned char c, sea; signed char bx, by; } dot_t;
static dot_t *s_map[NUM_MOONS];

static dot_t *MapOf(int look)
{
    static const unsigned char craters[NUM_MOONS] = { 26, 60, 14, 5, 8, 22, 40 };
    const gh_moon_t *m = &gh_moons[look];
    const byte *land, *sea;
    dot_t *map;
    int x, y, i;
    if (s_map[look])
        return s_map[look];
    map = s_map[look] = calloc(MAP * MAP, sizeof(*map));
    land = W_CacheLumpName((char *)GH_FlatName(m->globe), PU_STATIC);
    sea = W_CacheLumpName((char *)GH_FlatName(m->sea), PU_STATIC);
    for (y = 0; y < MAP; y++)
        for (x = 0; x < MAP; x++)
        {
            dot_t *d = &map[y * MAP + x];
            float u = x / 9.0f, v = y / 9.0f;
            float n = 0.5f * Bump(u, v, 0, look * 7 + 1) + 0.3f * Bump(u * 2.3f, v * 2.3f, 0, look * 7 + 2) + 0.2f * Bump(u * 5, v * 5, 0, look * 7 + 3);
            float lean = Bump(u * 3 + 0.4f, v * 3, 0, look * 7 + 4) - Bump(u * 3, v * 3, 0, look * 7 + 4);
            float tilt = Bump(u * 3, v * 3 + 0.4f, 0, look * 7 + 4) - Bump(u * 3, v * 3, 0, look * 7 + 4);
            // The noise is thickest in the middle: stretch it, so that `seas` is about the share.
            d->sea = Clampf((n - 0.5f) * 2.1f + 0.5f, 0, 1) * 255 < m->seas;
            d->c = (d->sea ? sea : land)[(y * 5 / 4 & 63) * 64 + (x * 5 / 4 & 63)];
            d->bx = (int)(lean * (d->sea ? 10 : 34));
            d->by = (int)(tilt * (d->sea ? 10 : 34));
        }
    for (i = 0; i < craters[look]; i++)
    {
        float cx = 8 + Mix(i, 1, look + 50) % 1120 / 10.0f, cy = 8 + Mix(i, 2, look + 50) % 1120 / 10.0f;
        float k = Mix(i, 3, look + 50) % 1000 / 1000.0f, r = 2.0f + 9 * k * k * k;
        for (y = (int)(cy - r * 1.5f); y <= cy + r * 1.5f; y++)
            for (x = (int)(cx - r * 1.5f); x <= cx + r * 1.5f; x++)
            {
                float ex = (x - cx) / r, ey = (y - cy) / r, far = sqrtf(ex * ex + ey * ey), lean;
                dot_t *d;
                if (x < 0 || y < 0 || x >= MAP || y >= MAP || far >= 1.45f)
                    continue;
                d = &map[y * MAP + x];
                lean = far < 1 ? -far * far * far : (1.45f - far) * 1.9f;    // a bowl, then its rim
                d->bx = (int)Clampf(d->bx + lean * ex * 64, -120, 120);
                d->by = (int)Clampf(d->by + lean * ey * 64, -120, 120);
            }
    }
    Z_ChangeTag((void *)land, PU_CACHE);
    if (sea != land)
        Z_ChangeTag((void *)sea, PU_CACHE);
    return map;
}

void GH_Globe(unsigned char *dst, int dx, int dy, int w, int h, float cx, float cy, float r, int look,
              float sx, float sy, float sz)
{
    const dot_t *map = MapOf(look);
    const int glows = gh_moons[look].glows;
    // Close by, the ground is drawn from the floor art itself, a dot for a dot.
    const byte *near[2] = { NULL, NULL };
    float n = 1 / sqrtf(sx * sx + sy * sy + sz * sz), k = 1 / r;
    int x, y, x0 = cx - r < 0 ? 0 : (int)(cx - r), x1 = cx + r + 1 > w ? w : (int)(cx + r + 1);
    int y0 = cy - r < 0 ? 0 : (int)(cy - r), y1 = cy + r + 1 > h ? h : (int)(cy + r + 1);
    sx *= n; sy *= n; sz *= n;
    if (r > 60)
    {
        near[0] = W_CacheLumpName((char *)GH_FlatName(gh_moons[look].globe), PU_STATIC);
        near[1] = W_CacheLumpName((char *)GH_FlatName(gh_moons[look].sea), PU_STATIC);
    }
    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++)
        {
            float u = (x + 0.5f - cx) * k, v = (y + 0.5f - cy) * k, d2 = u * u + v * v, z, day;
            const dot_t *d;
            int level, c;
            if (d2 > 1)
                continue;
            z = sqrtf(1 - d2);
            // Seen from straight ahead, the middle of the map is the middle of the globe.
            d = &map[(int)(Clampf(v / (1 + z) * 0.5f + 0.5f, 0, 0.999f) * MAP) * MAP + (int)(Clampf(u / (1 + z) * 0.5f + 0.5f, 0, 0.999f) * MAP)];
            c = d->c;
            if (near[0])
                c = near[d->sea][((int)(v / (1 + z) * r + 640) & 63) * 64 + ((int)(u / (1 + z) * r + 640) & 63)];
            day = sx * u + sy * v + sz * z;
            if (day > -0.1f)
                day += (sx * d->bx + sy * d->by) * (1 / 110.0f);
            day = Clampf(day * 1.15f, 0, 1);
            level = (int)(31.4f - 31 * sqrtf(day) + (s_dots[y & 3][x & 3] - 7.5f) / 9);
            if (glows && d->sea && level > 6)
                level = 6 + (level - 6) / 4;
            level = level < 0 ? 0 : level > 31 ? 31 : level;
            dst[x * dx + y * dy] = colormaps[level * 256 + c];
        }
    for (x = 0; x < 2 && near[0]; x++)
        if (x == 0 || near[1] != near[0])
            Z_ChangeTag((void *)near[x], PU_CACHE);
}

// ---------------------------------------------------------------------------
// Stars

void GH_Stars(unsigned char *dst, int dx, int dy, int w, int h, int n, unsigned int seed)
{
    int i;
    for (i = 0; i < n; i++)
    {
        unsigned int a = Mix(i, 11, (int)seed), b = Mix(i, 12, (int)seed);
        int x = a % (unsigned)w, y = b % (unsigned)h, k = (a >> 12) % 100;
        int c = k < 60 ? 104 - (a >> 20) % 4 : k < 88 ? 98 - (a >> 20) % 6 : k < 97 ? 86 : 80;
        if (k >= 92 && (b >> 14) % 3 == 0)
            c = (b >> 16) & 1 ? 164 : 197;                  // a few have a colour
        dst[x * dx + y * dy] = c;
        if (k >= 97 && x + 1 < w && y + 1 < h && x > 0 && y > 0)
        {
            dst[(x + 1) * dx + y * dy] = dst[(x - 1) * dx + y * dy] = 97;
            dst[x * dx + (y + 1) * dy] = dst[x * dx + (y - 1) * dy] = 97;
        }
    }
}

// ---------------------------------------------------------------------------
// Skies

#define COLS 1024
#define ROWS GH_SKY_ROWS
#define TONES 64

void GH_SkyForget(void)
{
    free(gh_sky);
    gh_sky = NULL;
}

static byte *Fresh(void)
{
    if (gh_sky == NULL)
        gh_sky = malloc(COLS * ROWS);
    return gh_sky;
}

static float Ridge(int x, int salt, float rough)
{
    float a = 0.55f * Bump(x / 128.0f, 0.5f, 8, salt) + 0.28f * Bump(x / 42.67f, 1.5f, 24, salt + 1)
        + rough * 0.17f * Bump(x / 16.0f, 2.5f, 64, salt + 2) + rough * 0.08f * Bump(x / 5.0f, 3.5f, 0, salt + 3);
    return a * a * 1.6f;
}

void GH_SkyMoon(int look, unsigned int seed)
{
    const gh_moon_t *m = &gh_moons[look];
    static byte veil[8][256];       // a colour seen through more and more haze
    byte *sky = Fresh(), tone[TONES];
    int salt = (int)(seed % 9973) * 7 + look * 101, x, y, i, layer;
    char wall[9] = "";
    int tex, bright = m->haze[0] + m->haze[1] + m->haze[2];
    const byte *soil = W_CacheLumpName((char *)GH_FlatName(m->soil[0]), PU_STATIC);

    for (i = 0; i < TONES; i++)
    {
        float t = i / (TONES - 1.0f);
        tone[i] = GH_NearestColour(m->zenith[0] + (m->haze[0] - m->zenith[0]) * t, m->zenith[1] + (m->haze[1] - m->zenith[1]) * t,
                                   m->zenith[2] + (m->haze[2] - m->zenith[2]) * t);
    }
    for (x = 0; x < COLS; x++)
        for (y = 0; y < ROWS; y++)
        {
            float t = y < GH_SKY_LINE ? y / (float)GH_SKY_LINE : 1, c;
            c = Bump(x / 51.2f, y / 26.0f, 20, salt) * 0.6f + Bump(x / 16.0f, y / 10.0f, 64, salt + 1) * 0.4f - 0.5f;
            t = t * t * (0.35f + 0.65f * t) + c * (0.1f + 0.35f * t) * (bright > 90 ? 1 : 0.5f);
            i = (int)(Clampf(t, 0, 1) * (TONES - 1) + (s_dots[y & 3][x & 3] - 7.5f) / 5);
            sky[x * ROWS + y] = tone[i < 0 ? 0 : i >= TONES ? TONES - 1 : i];
        }
    // Stars, fewer towards the haze.
    for (i = 0; i < m->stars * 16; i++)
    {
        unsigned int a = Mix(i, 21, salt), b = Mix(i, 22, salt);
        x = a % COLS;
        y = (int)((b % 1000) * (b >> 12 & 1023) / 1023000.0f * (GH_SKY_LINE - 20));
        if (bright > 200 && y > 80)
            continue;
        sky[x * ROWS + y] = (a >> 12) % 10 < 6 ? 100 : (a >> 12) % 10 < 9 ? 91 : 82;
    }
    // What hangs in it: the moon he came from or one to come, and a small one behind him.
    for (i = 0; i < 2; i++)
    {
        int other = 1 + (int)(Mix(i, 31, salt) % (NUM_MOONS - 1));
        float r = i ? 5 + Mix(i, 32, salt) % 5 : 17 + Mix(i, 32, salt) % 15, at = i ? 700 + Mix(i, 33, salt) % 200 : 190 + Mix(i, 33, salt) % 150;
        float way = (586 - at) * 6.2832f / COLS;     // the sun stands in the west-south-west
        if (other == look)
            other = MOON_OCHRE;
        GH_Globe(sky, ROWS, 1, COLS, GH_SKY_LINE, at, i ? 84 : 100 - r * 0.6f, r, other, sinf(way), -0.45f, 0.35f + 0.6f * cosf(way));
    }
    for (i = 0; i < 8; i++)
        for (x = 0; x < 256; x++)
        {
            const byte *c = (const byte *)W_CacheLumpName("PLAYPAL", PU_CACHE) + x * 3;
            float a = i * 0.11f;
            veil[i][x] = i ? GH_NearestColour(c[0] + (m->haze[0] * 0.8f - c[0]) * a, c[1] + (m->haze[1] * 0.8f - c[1]) * a,
                                              c[2] + (m->haze[2] * 0.8f - c[2]) * a) : x;
        }
    // Two ridges: a far one lost in the haze, a near one.
    memcpy(wall, GH_WallName(m->ridgetex), strlen(GH_WallName(m->ridgetex)) + 1);
    tex = R_TextureNumForName(wall);
    for (layer = 0; layer < 2; layer++)
        for (x = 0; x < COLS; x++)
        {
            float h = Ridge(x, salt + 40 + layer * 9, layer ? 1 : 0.5f), next = Ridge(x + 3, salt + 40 + layer * 9, layer ? 1 : 0.5f);
            int top = GH_SKY_LINE - 3 - (int)(h * m->ridge * (layer ? 1.5f : 2.1f) + (layer ? 2 : 5));
            float lit = Clampf((h - next) * 12 * (x > 330 && x < 840 ? -1 : 1), -1, 1);
            const byte *col = R_GetColumn(tex, (int)(x * (layer ? 0.75f : 0.5f)));
            int tall = textureheight[tex] >> FRACBITS;
            for (y = top < 0 ? 0 : top; y < ROWS; y++)
            {
                byte *d = &sky[x * ROWS + y];
                int level, k = s_dots[y & 3][x & 3];
                if (y >= GH_SKY_LINE)       // the plain beyond the map, from high ground
                {
                    if (layer)
                        *d = colormaps[(12 + (y - GH_SKY_LINE) / 3) * 256 + soil[(y & 63) * 64 + (x & 63)]];
                    continue;
                }
                level = (int)((layer ? 13 : 19) - lit * 5 + (224 - m->light) / 12 + (y - top) * 0.08f);
                level = level < 0 ? 0 : level > 31 ? 31 : level;
                // Haze between here and there, thicker at the foot.
                i = (layer ? 5 : 16) + (bright > 200 ? (y - top) : 0) + (k - 8) / 3;
                *d = veil[i < 0 ? 0 : i > 31 ? 7 : i / 4][colormaps[level * 256 + col[(y - top) % tall]]];
            }
        }
    Z_ChangeTag((void *)soil, PU_CACHE);
}

void GH_SkySpace(int left, int right)
{
    byte *sky = Fresh();
    int x, y, side;
    static const byte dust[4] = { 0, 0, 111, 110 };
    for (x = 0; x < COLS; x++)
        for (y = 0; y < ROWS; y++)
        {
            // A faint band of dust across the way ahead.
            float off = (y - 96 - 34 * sinf(x * 6.2832f / COLS * 2 + 0.6f)) / 34.0f;
            float n = Bump(x / 32.0f, y / 24.0f, 32, 5) * 0.6f + Bump(x / 8.0f, y / 8.0f, 128, 6) * 0.4f;
            int i = (int)((n - 0.3f) * 2.9f * Clampf(1 - off * off, 0, 1) + (s_dots[y & 3][x & 3] - 7.5f) / 14);
            sky[x * ROWS + y] = dust[i < 0 ? 0 : i > 3 ? 3 : i];
        }
    GH_Stars(sky, ROWS, 1, COLS, ROWS, 2600, 77);
    for (side = 0; side < 2; side++)
    {
        int look = side ? right : left;
        float cx = 256 + (side ? -GH_CHART_COL : GH_CHART_COL), cy = side ? 88 : 97, r = side ? 30 : 34;
        if (look < 0)
            continue;
        // Columns run from right to left on the screen; so does its light.
        GH_Globe(sky, ROWS, 1, COLS, ROWS, cx, cy, r, look, 0.75f, -0.4f, 0.42f);
        if (gh_run.moon >= GH_GAME_MOONS - 1)
            continue;                       // the last one is dark
        // One beacon, on the side that lies in the dark.
        for (y = -3; y <= 3; y++)
            for (x = -3; x <= 3; x++)
            {
                int d = x * x + y * y, at = ((int)(cx - r * 0.36f) + x) * ROWS + (int)(cy + r * 0.3f) + y;
                if (d <= 1)
                    sky[at] = 160;
                else if (d <= 4)
                    sky[at] = 214;
                else if (d <= 9 && ((x + y) & 1))
                    sky[at] = 219;
            }
    }
}
