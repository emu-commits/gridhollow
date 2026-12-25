// Gridhollow scenes: short films played by the game itself.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// How it works
// - A scene is a line in s_scenes: how long it is, what to do at its start, on
//   every tic and at its end, and what to add to the picture. One so far: the ship
//   that brings the player to Ochre Reach.
// - It plays when a new run starts from the menu, before the first turn. The run is
//   saved first, so a run that is continued never shows it again.
// - The world stands still: no tic runs, no die is rolled. What a scene changes in
//   the level (here: the lander is taken off its pad until it has landed) it puts
//   back at the end, however it ends. `make check` group `scene` holds it to that.
// - Scenes have a camera of their own (gh_cam) and two kinds of picture: ones from
//   the game's data, and soft round ones made here, which mix with what is behind
//   them: smoke, dust, shadow and light. The engine has nothing like that, so they
//   are drawn here, through tables that say what each colour becomes.
// - A key or a tap skips it.
//
// Another scene: write its functions, add it to s_scenes and to SceneFor.

#include <stdlib.h>
#include <string.h>

#include "gh_scene.h"
#include "gh_level.h"
#include "gh_look.h"
#include "gh_rpg.h"
#include "gh_save.h"
#include "gh_turn.h"
#include "gh_ui.h"

#include "doomdef.h"
#include "doomstat.h"
#include "gh_engine.h"
#include "i_swap.h"
#include "i_video.h"
#include "r_local.h"
#include "r_sky.h"
#include "s_sound.h"
#include "sounds.h"
#include "tables.h"
#include "v_patch.h"
#include "w_wad.h"
#include "z_zone.h"

extern fixed_t projectiony;       // engine/r_main.c

gh_cam_t gh_cam;

typedef struct
{
    int length;                  // in tics
    const char *caption;
    void (*begin)(void);
    void (*tic)(int t);          // sets the camera
    void (*sprites)(int t);      // PutPicture, PutCloud
    void (*end)(void);
} scene_t;

static const scene_t *s_scene;
static int s_t, s_armed, s_down, s_downat;

static float Clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

static float Smooth(float v, float a, float b)
{
    float t = Clampf((v - a) / (b - a), 0, 1);
    return t * t * (3 - 2 * t);
}

// The same numbers for the same n: nothing here may touch the game's dice.
static float Any(int n, int salt)
{
    unsigned int h = n * 374761393u + salt * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xffff) / 65536.0f;
}

static float Sin(float turns) { return finesine[(int)(turns * FINEANGLES) & FINEMASK] / 65536.0f; }
static float Cos(float turns) { return Sin(turns + 0.25f); }

// ---------------------------------------------------------------------------
// Pictures

enum { PIC, CLOUD };
enum { TONE_DARK, TONE_DUST0, TONE_DUST1, TONE_DUST2, TONE_DUST3, TONE_EMBER, TONE_WHITE, NUM_TONES };
#define STEPS 16

typedef struct
{
    int kind;
    int lump, left, top;         // PIC
    float sx, sy;                // where its anchor is on the screen
    float rx, ry;                // CLOUD: size on the screen; PIC: dots for each of its own
    int tone, soft;              // soft: a plain round glow, no billows
    float alpha, cu, su;         // how thick; which way round
    float ground;                // screen row where it meets the ground
} item_t;

#define MAX_ITEMS 160
static item_t s_items[MAX_ITEMS];
static int s_nitems;

// What a colour becomes under a tone, step by step thicker.
static byte s_mix[NUM_TONES][STEPS][256];
#define PUFF 64
static byte s_puff[PUFF][PUFF][2];      // thickness, light

static float Bumps(float x, float y, int salt)
{
    int ix = (int)x, iy = (int)y;
    float fx = x - ix, fy = y - iy;
    float a = Any(ix + iy * 57, salt), b = Any(ix + 1 + iy * 57, salt);
    float c = Any(ix + iy * 57 + 57, salt), d = Any(ix + 58 + iy * 57, salt);
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}

static void MakeTables(void)
{
    static const struct { short r, g, b, add; } tone[NUM_TONES] = {
        { 0, 0, 0, 0 },
        { 74, 58, 42, 0 }, { 112, 90, 66, 0 }, { 150, 123, 91, 0 }, { 186, 156, 118, 0 },
        { 255, 120, 34, 1 }, { 255, 226, 170, 1 },
    };
    static int done;
    const byte *pal = W_CacheLumpName("PLAYPAL", PU_CACHE);
    int t, k, i, c, x, y;
    if (done)
        return;
    done = 1;
    for (t = 0; t < NUM_TONES; t++)
        for (k = 0; k < STEPS; k++)
            for (i = 0; i < 256; i++)
            {
                const byte *p = pal + i * 3;
                int to[3] = { tone[t].r, tone[t].g, tone[t].b }, want[3], best = 1 << 30;
                for (c = 0; c < 3; c++)
                {
                    want[c] = tone[t].add ? p[c] + to[c] * k / (STEPS - 1) : p[c] + (to[c] - p[c]) * k / (STEPS - 1);
                    if (want[c] > 255) want[c] = 255;
                }
                s_mix[t][k][i] = i;
                if (k == 0)
                    continue;
                for (c = 0; c < 256; c++)
                {
                    int dr = want[0] - pal[c * 3], dg = want[1] - pal[c * 3 + 1], db = want[2] - pal[c * 3 + 2];
                    int d = 3 * dr * dr + 6 * dg * dg + 2 * db * db;
                    if (d < best)
                    {
                        best = d;
                        s_mix[t][k][i] = c;
                    }
                }
            }
    for (y = 0; y < PUFF; y++)
        for (x = 0; x < PUFF; x++)
        {
            float u = (x + 0.5f) / PUFF, v = (y + 0.5f) / PUFF, dx = u * 2 - 1, dy = v * 2 - 1, r2 = dx * dx + dy * dy;
            float n = 0.55f * Bumps(u * 5, v * 5, 1) + 0.3f * Bumps(u * 11, v * 11, 2) + 0.15f * Bumps(u * 23, v * 23, 3);
            float m = 0.55f * Bumps(u * 5 + 0.22f, v * 5 + 0.28f, 1) + 0.3f * Bumps(u * 11 + 0.3f, v * 11 + 0.35f, 2)
                + 0.15f * Bumps(u * 23, v * 23, 3);
            float a = Clampf((1 - r2) * 1.5f + (n - 0.62f) * 1.7f, 0, 1) * Clampf((1 - r2) * 4, 0, 1);
            s_puff[y][x][0] = (byte)(255 * a);
            s_puff[y][x][1] = (byte)(255 * Clampf(0.5f + (n - m) * 2.6f - (dx + dy) * 0.22f, 0, 1));
        }
}

// Where a place in the world is on the screen. Returns its distance, 0 if behind.
static float Project(float x, float y, float z, float *sx, float *sy)
{
    float dx = x - viewx / 65536.0f, dy = y - viewy / 65536.0f;
    float c = viewcos / 65536.0f, s = viewsin / 65536.0f;
    float far = dx * c + dy * s;
    if (far < 8)
        return 0;
    *sx = centerx + (dx * s - dy * c) * (projection / 65536.0f) / far;
    *sy = centery - (z - viewz / 65536.0f) * (projectiony / 65536.0f) / far;
    return far;
}

static vissprite_t *Vis(float x, float y, float far, float x0, float x1, item_t **it)
{
    vissprite_t *v;
    if (s_nitems >= MAX_ITEMS || vissprite_p >= &vissprites[MAXVISSPRITES] || x1 < 0 || x0 >= viewwidth)
        return NULL;
    v = vissprite_p++;
    memset(v, 0, sizeof(*v));
    if (far > 900)
    {
        // Out past the edge of the map: to the engine it is nearer, on the same line.
        x = viewx / 65536.0f + (x - viewx / 65536.0f) * 900 / far;
        y = viewy / 65536.0f + (y - viewy / 65536.0f) * 900 / far;
        far = 900;
    }
    v->gx = (int)(x * 65536);
    v->gy = (int)(y * 65536);
    v->x1 = x0 < 0 ? 0 : (int)x0;
    v->x2 = x1 >= viewwidth ? viewwidth - 1 : (int)x1;
    v->scale = (int)(projectiony / far);
    v->scene = ++s_nitems;
    *it = &s_items[s_nitems - 1];
    memset(*it, 0, sizeof(**it));
    return v;
}

// A picture from the data. size: how many screen dots each of its dots takes across.
static void PutPicture(int lump, float x, float y, float z, float size, float nearer)
{
    const patch_t *p = W_CacheLumpNum(lump, PU_CACHE);
    float sx, sy, far = Project(x, y, z, &sx, &sy);
    int left = SHORT(p->leftoffset);
    vissprite_t *v;
    item_t *it;
    if (far <= 0 || (v = Vis(x, y, far - nearer, sx - left * size, sx + (SHORT(p->width) - left) * size, &it)) == NULL)
        return;
    v->gz = (int)(z * 65536);
    v->gzt = v->gz + (SHORT(p->topoffset) << 16);
    it->kind = PIC;
    it->lump = lump;
    it->left = left;
    it->top = SHORT(p->topoffset);
    it->sx = sx;
    it->sy = sy;
    it->rx = size;
    it->ry = size * projectiony / projection;
}

// A soft round cloud of a tone, r units across the middle. nearer: drawn as if this
// much closer, to keep it in front of something. turn: which way round, in circles.
static item_t *PutCloud(float x, float y, float z, float r, float flat, int tone, float alpha, float turn, float nearer)
{
    float sx, sy, rx, far = Project(x, y, z, &sx, &sy);
    vissprite_t *v;
    item_t *it;
    if (far <= 0 || alpha <= 0.02f)
        return NULL;
    // What fills the lens is no longer seen.
    alpha *= Clampf((far - 24) / 90, 0, 1);
    rx = r * (projection / 65536.0f) / far;
    if (alpha <= 0.02f || (v = Vis(x, y, far - nearer > 8 ? far - nearer : 8, sx - rx, sx + rx, &it)) == NULL)
        return NULL;
    v->gz = (int)((z - r * flat) * 65536);
    v->gzt = (int)((z + r * flat) * 65536);
    it->kind = CLOUD;
    it->sx = sx;
    it->sy = sy;
    it->rx = rx;
    it->ry = r * flat * (projectiony / 65536.0f) / far;
    it->tone = tone;
    it->alpha = alpha;
    it->soft = tone == TONE_DARK || tone >= TONE_EMBER;
    it->cu = Cos(turn);
    it->su = Sin(turn);
    it->ground = 1e6f;
    return it;
}

void GH_SceneSprites(void)
{
    s_nitems = 0;
    if (s_scene)
        s_scene->sprites(s_t);
}

static void DrawPicture(const item_t *it, int x1, int x2, const short *floorclip, const short *ceilclip)
{
    const patch_t *p = W_CacheLumpNum(it->lump, PU_CACHE);
    int x, y, w = SHORT(p->width);
    for (x = x1; x <= x2; x++)
    {
        int c = (int)((x + 0.5f - it->sx) / it->rx + it->left + 1000) - 1000;
        const column_t *col;
        if (c < 0 || c >= w)
            continue;
        col = (const column_t *)((const byte *)p + LONG(p->columnofs[c]));
        for (; col->topdelta != 0xff; col = (const column_t *)((const byte *)col + col->length + 4))
        {
            float top = it->sy + (col->topdelta - it->top) * it->ry;
            int y0 = (int)(top + 0.5f + 1000) - 1000, y1 = (int)(top + col->length * it->ry + 0.5f + 1000) - 1000;
            if (y0 <= ceilclip[x]) y0 = ceilclip[x] + 1;
            if (y1 > floorclip[x]) y1 = floorclip[x];
            for (y = y0; y < y1; y++)
            {
                int k = (int)((y + 0.5f - top) / it->ry);
                if (k >= col->length) k = col->length - 1;
                I_VideoBuffer[y * SCREENWIDTH + x] = ((const byte *)col + 3)[k];
            }
        }
    }
}

static void DrawCloud(const item_t *it, int x1, int x2, const short *floorclip, const short *ceilclip)
{
    static const byte dots[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    int x, y, y0 = (int)(it->sy - it->ry), y1 = (int)(it->sy + it->ry) + 1;
    int thick = (int)(it->alpha * 256);
    if (it->rx < 0.5f || it->ry < 0.5f)
        return;
    for (x = x1; x <= x2; x++)
    {
        float dx = (x + 0.5f - it->sx) / it->rx;
        int from = y0 > ceilclip[x] + 1 ? y0 : ceilclip[x] + 1, to = y1 < floorclip[x] ? y1 : floorclip[x];
        for (y = from; y < to; y++)
        {
            float dy = (y + 0.5f - it->sy) / it->ry, r2 = dx * dx + dy * dy;
            byte *d = I_VideoBuffer + y * SCREENWIDTH + x;
            int a, tone = it->tone, k = dots[y & 3][x & 3];
            if (r2 >= 1)
                continue;
            if (it->soft)
                a = (int)(255 * (1 - r2) * (1 - r2));
            else
            {
                const byte *q = s_puff[(int)((dx * it->su + dy * it->cu + 1) * (PUFF / 2)) & (PUFF - 1)]
                                      [(int)((dx * it->cu - dy * it->su + 1) * (PUFF / 2)) & (PUFF - 1)];
                a = q[0];
                tone = TONE_DUST0 + ((q[1] * 3 + k * 16) >> 8);
            }
            a = a * thick >> 8;
            if (y > it->ground)             // it lies on the ground, not in it
                a = (int)(a * Clampf(1 - (y - it->ground) / (it->ry * 0.45f), 0, 1));
            a = (a * (STEPS - 1) / 16 + k) >> 4;
            *d = s_mix[tone][a < STEPS ? a : STEPS - 1][*d];
        }
    }
}

void GH_SceneDraw(const vissprite_t *vis, const short *floorclip, const short *ceilclip)
{
    const item_t *it = &s_items[vis->scene - 1];
    if (it->kind == PIC)
        DrawPicture(it, vis->x1, vis->x2, floorclip, ceilclip);
    else
        DrawCloud(it, vis->x1, vis->x2, floorclip, ceilclip);
}

// ---------------------------------------------------------------------------
// The level as a stage: what a scene changes in it is put back afterwards.

#define MAX_PROPS 96
static struct { sector_t *s; int floor; short pic, light; } s_props[MAX_PROPS];
static int s_nprops;

static int Prop(sector_t *s)
{
    int i;
    for (i = 0; i < s_nprops; i++)
        if (s_props[i].s == s)
            return i;
    if (s_nprops == MAX_PROPS)
        return -1;
    s_props[i].s = s;
    s_props[i].floor = s->floorheight;
    s_props[i].pic = s->floorpic;
    s_props[i].light = s->lightlevel;
    s_nprops++;
    return i;
}

// Every sector with ground in these cells.
static void PropCells(int x0, int y0, int x1, int y1)
{
    static const int at[3] = { 12, 32, 52 };
    int x, y, i;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++)
            for (i = 0; i < 9; i++)
                Prop(R_PointInSubsector((x * 64 + at[i % 3]) << FRACBITS, (y * 64 + at[i / 3]) << FRACBITS)->sector);
}

static void PropsBack(void)
{
    int i;
    for (i = 0; i < s_nprops; i++)
    {
        s_props[i].s->floorheight = s_props[i].floor;
        s_props[i].s->floorpic = s_props[i].pic;
        s_props[i].s->lightlevel = s_props[i].light;
    }
}

static void Camera(float x, float y, float z, unsigned int angle, int rows)
{
    gh_cam.on = 1;
    gh_cam.x = (int)(x * 65536);
    gh_cam.y = (int)(y * 65536);
    gh_cam.z = (int)(z * 65536);
    gh_cam.angle = angle;
    gh_look_rows = rows > GH_LOOK_ROWS ? GH_LOOK_ROWS : rows < -GH_LOOK_ROWS ? -GH_LOOK_ROWS : rows;
}

// ---------------------------------------------------------------------------
// Ochre Reach: the landing

// Camera and ship for every tic until it stands, and the pictures of the ship.
#define GH_FLY(cx, cy, cz, ca, rows, x, y, z, yaw, pic) { cx, cy, cz, ca, rows, x, y, z, yaw, pic },
static const int s_fly[][10] = {
#include "gh_landing.def"
};
#undef GH_FLY
#define GH_FLY(...)
#define GH_PIC(t) t,
static const short s_pics[] = {
#include "gh_landing.def"
};
#undef GH_FLY
#undef GH_PIC
enum { F_CX, F_CY, F_CZ, F_CA, F_ROWS, F_X, F_Y, F_Z, F_YAW, F_PIC };

#define DOWN ((int)(sizeof(s_fly) / sizeof(s_fly[0])) - 1)     // touchdown
#define CUT (DOWN + 23)                                        // to the player's own eyes
#define OVER (CUT + 31)
#define PAD_Z 40

// The engines, from the middle of the ship: right, ahead. As in tools/landing/landing.py.
static const short s_jets[4][2] = { { -104, 74 }, { 104, 74 }, { -104, -106 }, { 104, -106 } };

static float ShipFar(int t)
{
    const int *f = s_fly[t];
    float a = f[F_CA] / 65536.0f;
    return (f[F_X] - f[F_CX]) * Cos(a) + (f[F_Y] - f[F_CY]) * Sin(a);
}

// How hard the engines burn.
static float Burn(int t)
{
    float flicker = 0.86f + 0.14f * Any(t, 7);
    if (t > DOWN + 5)
        return 0;
    return (t > DOWN ? 1 - (t - DOWN) / 6.0f : Smooth(t, 38, 60) * (0.75f + 0.25f * Smooth(t, 80, 110))) * flicker;
}

static void LandingLight(int t)
{
    // The ship's fire lights the ground under it.
    const int *f = s_fly[t < DOWN ? t : DOWN];
    float high = f[F_Z] - PAD_Z, glow = 46 * Burn(t) * Clampf(1 - high / 420, 0, 1);
    int i;
    for (i = 0; i < s_nprops; i++)
    {
        int light = s_props[i].light;
        if (t <= DOWN)
        {
            // The lander isn't there yet, and neither is its shadow.
            if (s_props[i].floor > PAD_Z << FRACBITS)
            {
                s_props[i].s->floorheight = PAD_Z << FRACBITS;
                s_props[i].s->floorpic = R_FlatNumForName("FLOOR0_5");
            }
            if (s_props[i].floor >= PAD_Z << FRACBITS)
                light = 224;
        }
        else
        {
            s_props[i].s->floorheight = s_props[i].floor;
            s_props[i].s->floorpic = s_props[i].pic;
        }
        light += (int)glow;
        s_props[i].s->lightlevel = light > 255 ? 255 : light;
    }
}

static void LandingBegin(void)
{
    PropCells(22, 4, 34, 16);
    S_StartSound(players[consoleplayer].mo, sfx_ghland);
}

static void LandingTic(int t)
{
    const mobj_t *mo = players[consoleplayer].mo;
    const int *f = s_fly[t < DOWN ? t : DOWN];
    LandingLight(t);
    if (t < CUT)
    {
        // The ground shakes as it comes close, and hardest when it lands.
        float shake = t < DOWN ? 0.8f * Smooth(t, 84, DOWN) : 3.4f * Clampf(1 - (t - DOWN) / 14.0f, 0, 1);
        int rows = f[F_ROWS];
        if (gh_small)       // the same picture in fewer, taller rows
        {
            int up = t < DOWN ? t : DOWN;
            rows = (int)(rows * 0.85f + 56 * (f[F_Z] - f[F_CZ]) / ShipFar(up));
        }
        Camera(f[F_CX], f[F_CY], f[F_CZ] + shake * (Any(t, 3) * 2 - 1), (unsigned)f[F_CA] << 16,
               rows + (int)(shake * (Any(t, 4) * 2 - 1)));
        gh_look_yaw = 0;
    }
    else
    {
        // Out of the ship: a look back at it, then round to where the player faces.
        float turn = 1 - Smooth(t, CUT + 7, OVER), walk = 1 - Smooth(t, CUT, OVER - 4);
        float x = mo->x / 65536.0f, y = mo->y / 65536.0f;
        int yaw = (int)(32768 * turn);
        Camera(x, y - 24 * walk, players[consoleplayer].viewz / 65536.0f - 1.6f * walk * (1 + Sin((t - CUT) / 17.0f)),
               mo->angle + ((unsigned)yaw << 16), 0);
        gh_cam.gun = 1;
        gh_look_yaw = yaw;
    }
}

static void LandingSprites(int t)
{
    const int *f = s_fly[t < DOWN ? t : DOWN];
    float x = f[F_X], y = f[F_Y], z = f[F_Z], high = z - PAD_Z, burn = Burn(t);
    float yaw = f[F_YAW] / 65536.0f, ahead[2], right[2];
    int i, k;

    ahead[0] = Cos(yaw); ahead[1] = Sin(yaw);
    right[0] = ahead[1]; right[1] = -ahead[0];

    if (t <= DOWN)
    {
        int pic = f[F_PIC];
        float far = ShipFar(t);
        char name[9] = "SHIP00";
        name[4] += pic / 10;
        name[5] += pic % 10;
        PutPicture(W_GetNumForName(name), x, y, z, ShipFar(s_pics[pic]) / far, 0);
        // Far off it is a spark among the stars.
        k = (int)(far * (0.05f + 0.012f * Any(t, 9)));
        PutCloud(x, y, z + 40, k, 1, TONE_EMBER, 0.9f * (1 - Smooth(t, 24, 52)), 0, 40);
        PutCloud(x, y, z + 40, k * 0.36f, 1, TONE_WHITE, 1 - Smooth(t, 16, 44), 0, 50);
        // Its shadow runs in from the north-east, away from the sun.
        if (high < 150)
            PutCloud(x + high * 1.69f, y + high * 0.85f, PAD_Z, 190, 0.34f, TONE_DARK, 0.75f * (1 - high / 150), 0, -60);
    }

    // Fire: a white core, then orange, from each engine.
    if (burn > 0.02f)
        for (i = 0; i < 4; i++)
        {
            float jx = x + right[0] * s_jets[i][0] + ahead[0] * s_jets[i][1];
            float jy = y + right[1] * s_jets[i][0] + ahead[1] * s_jets[i][1];
            float nozzle = z - 14, reach = 120 * burn * (0.9f + 0.2f * Any(t, 20 + i));
            for (k = 0; k < 7; k++)
            {
                float at = nozzle - reach * k / 7;
                if (at < PAD_Z)
                    break;
                PutCloud(jx, jy, at, 17 - k * 1.5f, 1.5f, k < 3 ? TONE_WHITE : TONE_EMBER, burn * (1 - k * 0.1f), 0, 2);
            }
            k = (int)(nozzle - reach * 0.3f);
            PutCloud(jx, jy, k < PAD_Z + 12 ? PAD_Z + 12 : k, 62, 0.9f, TONE_EMBER, 0.42f * burn, 0, 4);
            if (nozzle - reach < PAD_Z)     // it splashes on the pad
                PutCloud(jx, jy, PAD_Z + 2, 90, 0.3f, TONE_EMBER, 0.8f * burn * Clampf(1 - (nozzle - PAD_Z) / 120, 0.2f, 1), 0, 3);
        }

    // Dust: blown out from under it in rolling clouds, thickest when it lands.
    for (i = 0; i < 118 + 16; i++)
    {
        float born = i < 118 ? DOWN - 44 + 50 * (i + Any(i, 30)) / 118 : DOWN + 4 + Any(i, 30) * 12, age = t - born, life = 34 + 30 * Any(i, 31);
        float way = Any(i, 32), push, out, r, alpha, px, py, pz;
        item_t *it;
        if (age < 0 || age >= life)
            continue;
        push = 150 + 190 * Any(i, 33);
        out = 70 + 70 * Any(i, 34) + push * (1 - 1 / (1 + age * 0.09f));
        r = 26 + (34 + 30 * Any(i, 35)) * Smooth(age, 0, life * 0.8f) + age * 0.5f;
        alpha = Smooth(age, 0, 5) * (1 - Smooth(t, OVER - 18, OVER - 1)) * (1 - Smooth(age, life * 0.35f, life)) * (0.34f + 0.42f * Smooth(born, DOWN - 44, DOWN - 4));
        px = 1824 + out * Cos(way);
        py = 608 + out * Sin(way) * 1.15f;
        if (i >= 118)
        {
            // The last of it drifts past the player's face.
            px = 1824 + (Any(i, 34) * 2 - 1) * 210;
            py = 850 + Any(i, 33) * 190;
            alpha *= 0.75f;
        }
        pz = PAD_Z + r * 0.35f + age * (0.35f + 0.5f * Any(i, 36));
        it = PutCloud(px, py, pz, r, 0.8f, TONE_DUST1, alpha, Any(i, 37) + age * (Any(i, 38) - 0.5f) * 0.012f, 0);
        if (it)
        {
            float gx, gy;
            if (Project(px, py, PAD_Z, &gx, &gy) > 0)
                it->ground = gy;
        }
    }
}

static void LandingEnd(void)
{
    if (s_t < DOWN + 12)
        S_StopSound(players[consoleplayer].mo);
}

// ---------------------------------------------------------------------------

static const scene_t s_scenes[] = {
    { OVER, "Ochre Reach", LandingBegin, LandingTic, LandingSprites, LandingEnd },
};

static const scene_t *SceneFor(int mode, int depth)
{
    if (mode == MODE_REACH && depth == 1)
        return &s_scenes[0];
    return NULL;
}

static void Stop(void)
{
    s_scene = NULL;
    s_nprops = 0;
    memset(&gh_cam, 0, sizeof(gh_cam));
    gh_look_yaw = gh_look_rows = 0;
}

static void End(void)
{
    if (s_scene == NULL)
        return;
    s_scene->end();
    PropsBack();
    Stop();
}

int GH_SceneActive(void) { return s_scene != NULL; }
int GH_SceneAt(void) { return s_t; }
void GH_SceneArm(void) { s_armed = 1; }
void GH_SceneSkip(void) { End(); }
const char *GH_SceneCaption(void) { return s_scene ? s_scene->caption : ""; }

void GH_SceneForget(void)
{
    // The sectors are gone already: nothing to put back.
    if (s_scene)
        Stop();
}

void GH_SceneFloorStarted(void)
{
    const scene_t *scene = s_armed ? SceneFor(GH_MODE(), gh_run.depth) : NULL;
    s_armed = 0;
    if (scene == NULL)
        return;
    GH_SaveNow();               // from here on it is a run to continue
    MakeTables();
    s_nprops = 0;
    s_t = 0;
    s_downat = -1000;           // a thumb still down from the menu is no tap
    s_scene = scene;
    s_scene->begin();
    s_scene->tic(0);
}

int GH_SceneTic(void)
{
    if (s_scene == NULL)
        return 0;
    if (++s_t >= s_scene->length)
    {
        End();
        return 0;
    }
    s_scene->tic(s_t);
    return 1;
}

int GH_SceneKey(int pressed)
{
    if (s_scene == NULL)
        return 0;
    if (pressed && s_t > 3)
        End();
    return pressed;             // releases go on, so that no key sticks
}

void GH_SceneTouch(int touching)
{
    int was = s_down;
    s_down = touching;
    if (s_scene && touching && !was)
        s_downat = s_t;
    else if (s_scene && !touching && was && s_t - s_downat < 9)
        End();
}

int GH_SceneDark(void)
{
    return s_scene && s_t < 16 ? 31 - 2 * s_t : 0;
}
