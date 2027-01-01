// Gridhollow: what a deep vault has that nothing else has. Its keeper, and the hunter.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// How it works
// - The keeper (MT_KEEP) stands before the beacon of every moon. It has three things it
//   does, and each can be seen coming: it raises its club, and brings it down on whoever
//   is near, and the blow runs on along the floor in lines of fire (GH_KeeperSlam); from
//   far off it lowers its head and runs (A_GhCharge), and if it runs into a wall it
//   stands dazed for a second; and when a third of it is gone, and again when two are,
//   it calls the moon's own creatures (GH_KeeperCall).
// - In turns it only does the first: a blow to the next cell, and one line of fire along
//   its row or column. Nothing strikes across a corner there.
// - Its dying opens the slab behind it.
// - The hunter (MT_HUNT) is a wraith that is after him alone. When it comes is worked out
//   in gh_fall.c.
// - Both are art made for something else, seen in other colours (GH_KeeperTint).

#include <stdlib.h>

#include "gh_keeper.h"
#include "gh_boss.h"
#include "gh_dawn.h"
#include "gh_fall.h"
#include "gh_live.h"
#include "gh_monster.h"
#include "gh_moon.h"
#include "gh_place.h"
#include "gh_rpg.h"
#include "gh_turn.h"

#include "doomdef.h"
#include "doomstat.h"
#include "gh_engine.h"
#include "d_player.h"
#include "info.h"
#include "p_local.h"
#include "r_state.h"
#include "s_sound.h"
#include "sounds.h"
#include "tables.h"
#include "w_wad.h"
#include "z_zone.h"

#define SLAM_REACH   92                 // from its edge
#define SLAM_DICE    11, 8
#define RUN_DICE     11, 7
#define RUN_SPEED    16                 // units a tic; he runs at 6.7
#define RUN_FROM     240                // it runs from between these, more often once it is hurt
#define RUN_TO       900
#define RUN_LOOKS    40                 // and no longer than this, two tics each

// The one that kills him when the game begins, and waits under the last moon: larger, in its
// own colours, and where it runs the ground burns.
int GH_KeeperFirst(void) { return GH_Dawn() || GH_LastMoon(); }

static mobj_t *Him(void) { return players[consoleplayer].mo; }

int GH_FullOf(mobj_t *mo) { return mo->gh.full > 0 ? mo->gh.full : mo->info->spawnhealth; }

// ---------------------------------------------------------------------------
// The club

// Every other tic: it keeps to the floor and leaves a flame behind.
void A_GhCreep(mobj_t *q)
{
    mobj_t *fire;
    if (!(q->flags & MF_MISSILE))
        return;
    q->z = q->floorz + 10 * FRACUNIT;
    if (++q->movecount & 1)
        return;
    fire = P_SpawnMobj(q->x, q->y, q->floorz, MT_FIRE2);
    P_SetMobjState(fire, S_FIRE2_OUT1);
}

void GH_KeeperSlam(mobj_t *mo)
{
    mobj_t *t = mo->target;
    int k, wide;
    A_FaceTarget(mo);
    S_StartSound(mo, sfx_kepslm);
    GH_KeeperCall(mo);
    if (t->player && GH_Live())
        t->player->deltaviewheight = -FRACUNIT * 3;         // the floor jumps
    if (GH_Live() ? GH_Far(mo, t) - (mo->radius >> FRACBITS) <= SLAM_REACH && P_CheckSight(mo, t) : GH_MeleeRange(mo) > 0)
        GH_FoeStrikes(mo, t, SLAM_DICE);
    if (!GH_Live())
    {
        GH_Quake(mo, mo->angle);
        return;
    }
    if (GH_LastMoon() && GH_Rage(mo))       // hurt, it doesn't stop at what is before it
    {
        GH_Shake(mo, 8 + 4 * GH_Rage(mo));
        return;
    }
    wide = mo->health * 2 < GH_FullOf(mo) ? 2 : 1;
    for (k = -wide; k <= wide; k++)
        GH_Quake(mo, mo->angle + k * (int)(ANG45 / 3));
}

// ---------------------------------------------------------------------------
// The run

void A_GhAfter(mobj_t *mo)
{
    mobj_t *t = mo->target;
    int d;
    if (!GH_Live() || t == NULL || t->health <= 0 || !P_CheckSight(mo, t))
        return;
    d = GH_Far(mo, t);
    if (GH_Dawn() ? d < 90 : d < RUN_FROM || d > RUN_TO || abs(t->z - mo->z) > 48 * FRACUNIT || GH_Rnd(100) >= (mo->health * 3 > GH_FullOf(mo) * 2 ? 40 : 75))
        return;
    A_FaceTarget(mo);
    S_StartSound(mo, sfx_kepsit);
    mo->movecount = 0;
    mo->gh.fromx = mo->gh.fromy = 0;
    P_SetMobjState(mo, S_KEEP_CHG1);
}

void A_GhCharge(mobj_t *mo)
{
    mobj_t *t = mo->target;
    int moved = P_AproxDistance(mo->x - mo->gh.fromx, mo->y - mo->gh.fromy);
    angle_t to, lean = ANG45 / 24;
    if (!GH_Live() || t == NULL || t->health <= 0 || ++mo->movecount > (GH_Dawn() ? 5 * RUN_LOOKS : RUN_LOOKS))
    {
        mo->momx = mo->momy = 0;
        P_SetMobjState(mo, S_KEEP_RUN1);
        return;
    }
    if (abs(t->x - mo->x) < mo->radius + t->radius + 14 * FRACUNIT && abs(t->y - mo->y) < mo->radius + t->radius + 14 * FRACUNIT)
    {
        angle_t an = mo->angle >> ANGLETOFINESHIFT;
        GH_FoeStrikes(mo, t, RUN_DICE);
        t->momx += 12 * finecosine[an];
        t->momy += 12 * finesine[an];
        S_StartSound(mo, sfx_ram);
        mo->momx = mo->momy = 0;
        P_SetMobjState(mo, S_KEEP_RUN1);
        return;
    }
    if (mo->movecount > 4 && moved < 6 * FRACUNIT)
    {
        if (GH_Dawn())                  // it doesn't so much as shake its head
        {
            mo->momx = mo->momy = 0;
            P_SetMobjState(mo, S_KEEP_RUN1);
            return;
        }
        // Into the wall: now is the time.
        if (GH_LastMoon() && GH_Rage(mo) == 2)
            GH_Shake(mo, 10);
        else
            S_StartSound(mo, sfx_kepslm);
        mo->momx = mo->momy = 0;
        P_SetMobjState(mo, S_KEEP_DAZE);
        return;
    }
    mo->gh.fromx = mo->x;
    mo->gh.fromy = mo->y;
    if (GH_KeeperFirst() && mo->movecount % 5 == 3 && (GH_Dawn() || GH_Rage(mo)))
        P_SpawnMobj(mo->x, mo->y, ONFLOORZ, MT_BLAZE)->target = mo;
    to = R_PointToAngle2(mo->x, mo->y, t->x, t->y) - mo->angle;     // it leans after him, a little
    if (GH_Dawn())
        mo->angle += to;
    else if (to < ANG90)
        mo->angle += to < lean ? to : lean;
    else if (to > ANG270)
        mo->angle -= -to < lean ? -to : lean;
    mo->momx = FixedMul(RUN_SPEED * FRACUNIT, finecosine[mo->angle >> ANGLETOFINESHIFT]);
    mo->momy = FixedMul(RUN_SPEED * FRACUNIT, finesine[mo->angle >> ANGLETOFINESHIFT]);
}

// ---------------------------------------------------------------------------
// The others

int GH_TypeOf(int ednum)
{
    int i;
    for (i = 0; i < NUMMOBJTYPES; i++)
        if (mobjinfo[i].doomednum == ednum)
            return i;
    return -1;
}

void GH_KeeperCall(mobj_t *mo)
{
    int i, n = GH_LastMoon() && !GH_Live() ? 2 : 2 + gh_run.moon / 3, type = GH_TypeOf(gh_moons[gh_run.look].packs[0].pack);
    if (mo->gh.called >= 2 || mo->health * 3 >= GH_FullOf(mo) * (2 - mo->gh.called) || type < 0)
        return;
    mo->gh.called++;
    S_StartSound(mo, sfx_kepsit);
    for (i = 0; i < n; i++)
        GH_CallUp(mo, type);
    GH_Log("The keeper calls its own.");
}

void GH_KeeperDies(mobj_t *mo)
{
    if (!GH_IsKeeper(mo->type) || gh_run.place != PLACE_VAULT)
        return;
    mo->flags &= ~MF_SHADOW;
    GH_OpenSeals(0, 44);
    GH_Notice("The keeper has fallen", "The beacon is open to you.");
}

// The one whose health is on the screen: the keeper once it has seen him, or whoever
// wears a relic of his, as long as it is after him and near.
mobj_t *GH_Rival(void)
{
    thinker_t *th;
    mobj_t *mo, *best = NULL;
    int near = 1300;
    if ((gh_run.place != PLACE_VAULT && !GH_Dawn()) || Him() == NULL)
        return NULL;
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
    {
        int d;
        if (th->function.acp1 != (actionf_p1)P_MobjThinker)
            continue;
        mo = (mobj_t *)th;
        if (mo->health <= 0 || mo->target == NULL || !(mo->flags & MF_COUNTKILL) || !(GH_IsKeeper(mo->type) || mo->gh.wears))
            continue;
        d = GH_Far(mo, Him());
        if (d < near)
        {
            near = d;
            best = mo;
        }
    }
    return best;
}

// ---------------------------------------------------------------------------
// How they look: the keeper in the colours of its moon, the hunter as a shadow.

static unsigned char s_tint[NUM_MOONS][256], s_shade[256], s_worn[256];

unsigned char *GH_KeeperTint(mobj_t *mo)
{
    if (mo->type == MT_HUNT)
        return s_shade;
    if (mo->type == MT_FAR || mo->type == MT_LYING)
        return s_worn;
    return mo->type == MT_KEEP && gh_run.look != MOON_OCHRE && !GH_KeeperFirst() ? s_tint[gh_run.look] : NULL;
}

static int Nearest(const byte *pal, int r, int g, int b)
{
    int k, best = 0, near = 1 << 30;
    for (k = 0; k < 256; k++)
    {
        int x = pal[k * 3] - r, y = pal[k * 3 + 1] - g, z = pal[k * 3 + 2] - b, d = 3 * x * x + 4 * y * y + 2 * z * z;
        if (d < near) { near = d; best = k; }
    }
    return best;
}

void GH_KeeperInit(void)
{
    // Percent of its brightness that its hide has in red, green and blue.
    static const unsigned char hide[NUM_MOONS][3] = {
        [MOON_PALE] = { 118, 112, 98 }, [MOON_CINDER] = { 62, 52, 48 }, [MOON_SALT] = { 92, 100, 112 },
        [MOON_FEN] = { 80, 98, 62 }, [MOON_SCRAP] = { 124, 86, 60 }, [MOON_NIGHT] = { 46, 50, 66 },
    };
    const byte *pal = W_CacheLumpName("PLAYPAL", PU_STATIC);
    int i, m;
    for (i = 0; i < 256; i++)
    {
        int r = pal[i * 3], g = pal[i * 3 + 1], b = pal[i * 3 + 2], l = (r * 5 + g * 8 + b * 3) / 16;
        int glows = r > 130 && r > g * 2 && r > b * 2;      // eyes, blood and embers keep their colour
        for (m = 1; m < NUM_MOONS; m++)
            s_tint[m][i] = glows ? i : Nearest(pal, l * hide[m][0] / 100 > 255 ? 255 : l * hide[m][0] / 100,
                                               l * hide[m][1] / 100 > 255 ? 255 : l * hide[m][1] / 100,
                                               l * hide[m][2] / 100 > 255 ? 255 : l * hide[m][2] / 100);
        s_worn[i] = glows ? i : Nearest(pal, l * 92 / 100, l * 84 / 100, l * 72 / 100);
        s_shade[i] = glows ? i : Nearest(pal, l * 26 / 100, l * 24 / 100, l * 30 / 100);
    }
}
