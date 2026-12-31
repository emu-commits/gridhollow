// Gridhollow: the keepers of the vaults that are not the one with the club (gh_keeper.c).
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// How it works
// - Every moon has its own (GH_KeeperOf), in a hall made for it (gh_vault.c). Each does two
//   or three things of its own, and each can be seen coming and has an answer:
//     the idol spits bone in a ring with gaps in it, or straight at him: find the gap;
//     the hulk leaps and shakes the floor where it lands, or sweeps the hall with fire
//     that stays on the ground: run under the leap, don't stand still;
//     the serpent throws cold that slows him, then goes under the floor and comes up
//     where he is: walk away from the ripple;
//     the stalker claws three times, leaps, and spits pools that burn, and once it is
//     hurt it is hard to see: use the pillars;
//     the siege tripod fires volleys and stamps: use the crates.
// - The hurt ones hurry (GH_Rage). All call the moon's creatures twice (GH_KeeperCall).
// - At full speed Doom's own chase walks them, and GH_BossMoves, asked before every step,
//   starts whatever they do. gh.energy is the level time before which one starts nothing
//   new; movecount and gh.shots count within a move.
// - In turns they walk, strike the next cell and shoot along their line like everybody
//   else (gh_monster.c, gh_rpg.c).
// - Some are drawn larger than their pictures (GH_SizeOf, engine/r_things.c).

#include <stdlib.h>

#include "gh_boss.h"
#include "gh_ahead.h"
#include "gh_gen.h"
#include "gh_keeper.h"
#include "gh_level.h"
#include "gh_live.h"
#include "gh_moon.h"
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

void P_CheckMissileSpawn(mobj_t *th);

#define FIRST_WAIT   45             // tics after it has seen him
#define UNDER_SPEED  21             // units every three tics
#define UNDER_LONG   55             // and no longer than so many times
#define WARNING      9              // times two tics, before it comes up
#define POOL_LIFE    46             // times six tics
#define POOL_AGAIN   22

int GH_IsKeeper(int type)
{
    return type == MT_KEEP || type == MT_IDOL || type == MT_HULK || type == MT_DIVE || type == MT_STLK || type == MT_SIEG || type == MT_AHED;
}

int GH_KeeperOf(int look)
{
    static const short of[NUM_MOONS] = {
        [MOON_OCHRE] = GH_KEEPER, [MOON_PALE] = GH_IDOL, [MOON_CINDER] = GH_HULK, [MOON_SALT] = GH_DIVER,
        [MOON_FEN] = GH_STALKER, [MOON_SCRAP] = GH_SIEGE, [MOON_NIGHT] = GH_KEEPER,      // that one comes last (above)
    };
    if (GH_LastMoon())
        return GH_Ahead() ? GH_AHEAD : 0;
    return of[look];
}

fixed_t GH_SizeOf(mobj_t *mo)
{
    switch (mo->type)
    {
        case MT_IDOL: return FRACUNIT * 9 / 8;
        case MT_HULK: return FRACUNIT * 7 / 4;
        case MT_DIVE: return FRACUNIT * 3 / 2;
        case MT_STLK: return FRACUNIT * 5 / 4;
        default: return FRACUNIT;
    }
}

int GH_Far(mobj_t *a, mobj_t *b) { return P_AproxDistance(a->x - b->x, a->y - b->y) >> FRACBITS; }

int GH_Rage(mobj_t *mo)
{
    int full = GH_FullOf(mo);
    return mo->health * 3 < full ? 2 : mo->health * 3 < full * 2;
}

int GH_InReach(mobj_t *mo, mobj_t *t, int reach)
{
    return GH_Far(mo, t) - (mo->radius >> FRACBITS) <= reach && t->z < mo->z + mo->height && mo->z < t->z + t->height + 24 * FRACUNIT
        && P_CheckSight(mo, t);
}

// ---------------------------------------------------------------------------
// What they send off

void GH_Quake(mobj_t *mo, angle_t an)
{
    mobj_t *q = P_SpawnMobj(mo->x + 30 * finecosine[an >> ANGLETOFINESHIFT], mo->y + 30 * finesine[an >> ANGLETOFINESHIFT],
                            ONFLOORZ, MT_QUAKE);
    int speed = GH_Live() ? q->info->speed / 8 * GH_LIVE_BALL : q->info->speed * 2;
    q->z = q->floorz + 10 * FRACUNIT;
    q->target = mo;
    q->angle = an;
    q->momx = FixedMul(speed, finecosine[an >> ANGLETOFINESHIFT]);
    q->momy = FixedMul(speed, finesine[an >> ANGLETOFINESHIFT]);
}

mobj_t *GH_Shot(mobj_t *mo, int type, angle_t an, int percent)
{
    mobj_t *t = mo->target, *ball = P_SpawnMobj(mo->x, mo->y, mo->z + 34 * FRACUNIT, type);
    fixed_t speed = ball->info->speed / 8 * GH_LIVE_BALL / 100 * percent;
    int n = P_AproxDistance(t->x - mo->x, t->y - mo->y) / speed;
    if (ball->info->seesound)
        S_StartSound(ball, ball->info->seesound);
    ball->target = mo;
    ball->angle = an;
    ball->momx = FixedMul(speed, finecosine[an >> ANGLETOFINESHIFT]);
    ball->momy = FixedMul(speed, finesine[an >> ANGLETOFINESHIFT]);
    ball->momz = (t->z - mo->z) / (n > 1 ? n : 1);
    P_CheckMissileSpawn(ball);
    return ball;
}

static void Fan(mobj_t *mo, int type, int n, angle_t between, int percent)
{
    int k;
    A_FaceTarget(mo);
    for (k = 0; k < n; k++)
        GH_Shot(mo, type, mo->angle + (2 * k - n + 1) * (int)(between / 2), percent);
}

// All round, but for every `gap`th.
static void Ring(mobj_t *mo, int type, int n, int gap, int percent)
{
    int k, from = GH_Rnd(gap);
    for (k = 0; k < n; k++)
        if ((k + from) % gap)
            GH_Shot(mo, type, mo->angle + (angle_t)k * (ANG_MAX / n), percent);
}

static void Shake(mobj_t *mo, int n)
{
    mobj_t *t = mo->target;
    int k;
    S_StartSound(mo, sfx_kepslm);
    if (t->player)
        t->player->deltaviewheight = -FRACUNIT * 3;
    for (k = 0; k < n; k++)
        GH_Quake(mo, mo->angle + (angle_t)k * (ANG_MAX / n));
}

static int Open(fixed_t x, fixed_t y, mobj_t *by)
{
    int cx = GH_CellOf(x, 0), cy = GH_CellOf(y, 1);
    return cx > 0 && cy > 0 && cx < gh_map.w - 1 && cy < gh_map.h - 1 && !gh_map.c[cy][cx].solid
        && abs(gh_map.c[cy][cx].floor - (by->floorz >> FRACBITS)) <= 24;
}

// A burning pool, or spit that eats at his boots. Every five or six tics.
void A_GhPool(mobj_t *pool)
{
    mobj_t *mo = pool->target, *him = players[consoleplayer].mo;
    if (++pool->movecount > POOL_LIFE || mo == NULL || mo->health <= 0)
    {
        P_SetMobjState(pool, pool->type == MT_BLAZE ? S_FIRE2_OUT1 : S_NULL);
        return;
    }
    if (him->health > 0 && leveltime >= pool->gh.again && him->z <= him->floorz + 8 * FRACUNIT
     && GH_Far(pool, him) < (pool->radius >> FRACBITS) + 12)
    {
        pool->gh.again = leveltime + POOL_AGAIN;
        GH_FoeStrikes(mo, him, 2, 6);
    }
}

void A_GhSplash(mobj_t *gob)
{
    mobj_t *pool;
    if (!GH_Live() || !gob->target || !Open(gob->x, gob->y, gob->target))
        return;
    pool = P_SpawnMobj(gob->x, gob->y, ONFLOORZ, MT_PUDDLE);
    pool->target = gob->target;
}

// ---------------------------------------------------------------------------
// What they do next

static void Go(mobj_t *mo, int state, int wait)
{
    mo->movecount = 0;
    mo->gh.shots = 0;
    mo->flags &= ~MF_SHADOW;
    mo->gh.energy = leveltime + wait * (10 - 2 * GH_Rage(mo)) / 10;
    P_SetMobjState(mo, state);
}

int GH_BossMoves(mobj_t *mo)
{
    mobj_t *t = mo->target;
    int d, rage, sees;
    if (!GH_IsKeeper(mo->type) || mo->type == MT_KEEP || t == NULL || t->health <= 0 || mo->health <= 0)
        return 0;
    if (mo->type == MT_AHED)
        return GH_AheadMoves(mo);
    d = GH_Far(mo, t);
    rage = GH_Rage(mo);
    sees = P_CheckSight(mo, t);
    if (mo->gh.energy == 0)
        mo->gh.energy = leveltime + FIRST_WAIT;
    if (mo->type == MT_STLK)
    {
        if (rage && leveltime / 50 % 3)
            mo->flags |= MF_SHADOW;
        else
            mo->flags &= ~MF_SHADOW;
    }
    if (!sees || leveltime < mo->gh.energy)
    {
        if (sees && mo->type != MT_IDOL && GH_InReach(mo, t, 34))
        {
            Go(mo, mo->type == MT_SIEG ? S_SIEG_STMP1 : (int)mo->info->meleestate, 40);
            return 1;
        }
        return 0;
    }
    GH_KeeperCall(mo);
    switch (mo->type)
    {
        case MT_IDOL:
            Go(mo, GH_Rnd(100) < (d < 280 ? 65 : 35) ? S_IDOL_RING1 : S_IDOL_FAN1, 105);
            return 1;
        case MT_HULK:
            if (d > 200 && d < 800 && GH_Rnd(100) < (d > 420 ? 85 : 50))
                Go(mo, S_HULK_JMP1, 120);
            else if (d < 520)
                Go(mo, S_HULK_BRTH1, 130);
            else
                return 0;
            S_StartSound(mo, sfx_hlksit);
            return 1;
        case MT_DIVE:
            if (d > 150 && mo->gh.moves != 1)
            {
                mo->gh.moves = 1;
                Go(mo, S_DIVE_DOWN1, 100);
                return 1;
            }
            mo->gh.moves = 0;
            Go(mo, S_DIVE_FAN1, 90);
            return 1;
        case MT_STLK:
            if (d > 170 && d < 620 && GH_Rnd(100) < 60)
                Go(mo, S_STLK_JMP1, 70);
            else if (d > 130)
                Go(mo, S_STLK_SPIT1, 75);
            else
                return 0;
            return 1;
        case MT_SIEG:
            if (d < 170)
                Go(mo, S_SIEG_STMP1, 60);
            else
                Go(mo, S_SIEG_VOL1, 140);
            return 1;
        default:
            return 0;
    }
}

// Up and at him: how fast, how high, and what it does when it comes down.
static void Leap(mobj_t *mo, int fastest, int up)
{
    mobj_t *t = mo->target;
    if (mo->movecount++ == 0)
    {
        int d = GH_Far(mo, t), v = d / (2 * up);
        A_FaceTarget(mo);
        v = v > fastest ? fastest : v < 6 ? 6 : v;
        mo->momx = v * finecosine[mo->angle >> ANGLETOFINESHIFT];
        mo->momy = v * finesine[mo->angle >> ANGLETOFINESHIFT];
        mo->momz = up * FRACUNIT;
        S_StartSound(mo, mo->info->seesound);
        return;
    }
    if (mo->type == MT_STLK && !mo->gh.shots && GH_InReach(mo, t, 40))
    {
        mo->gh.shots = 1;
        S_StartSound(mo, sfx_claw);
        GH_FoeStrikes(mo, t, 9, 7);
        mo->momx = mo->momy = 0;
    }
    if (mo->z > mo->floorz && mo->movecount < 60)
        return;
    mo->momx = mo->momy = 0;
    if (mo->type == MT_STLK)
    {
        P_SetMobjState(mo, S_STLK_LAND);
        return;
    }
    Shake(mo, 8 + 2 * GH_Rage(mo));
    if (GH_InReach(mo, t, 62))
        GH_FoeStrikes(mo, t, 10, 8);
    P_SetMobjState(mo, S_HULK_LAND);
}

static void Breathe(mobj_t *mo)
{
    int n = 13 + 3 * GH_Rage(mo), k = mo->movecount++, off;
    if (k == 0)
    {
        A_FaceTarget(mo);
        mo->gh.shots = GH_Rnd(2) ? 1 : -1;
        S_StartSound(mo, sfx_flmsht);
    }
    off = (2 * k - n + 1) * (int)(ANG45 / n);
    GH_Shot(mo, MT_FLAME, mo->angle + mo->gh.shots * off, 75);
    if (k % 3 == 1)
    {
        angle_t an = (mo->angle + mo->gh.shots * off) >> ANGLETOFINESHIFT;
        int far = 110 + GH_Rnd(190);
        fixed_t x = mo->x + far * finecosine[an], y = mo->y + far * finesine[an];
        if (Open(x, y, mo))
        {
            mobj_t *fire = P_SpawnMobj(x, y, ONFLOORZ, MT_BLAZE);
            fire->target = mo;
        }
    }
    if (k + 1 >= n)
        P_SetMobjState(mo, S_HULK_BRTH3);
}

static int Upon(mobj_t *a, mobj_t *b)
{
    return abs(a->x - b->x) < a->radius + b->radius && abs(a->y - b->y) < a->radius + b->radius;
}

static void Under(mobj_t *mo)
{
    mobj_t *t = mo->target;
    angle_t an = R_PointToAngle2(mo->x, mo->y, t->x, t->y) >> ANGLETOFINESHIFT;
    fixed_t dx = UNDER_SPEED * finecosine[an], dy = UNDER_SPEED * finesine[an];
    if (++mo->movecount > UNDER_LONG || GH_Far(mo, t) < 74)
    {
        mo->movecount = 0;
        P_SetMobjState(mo, S_DIVE_WARN1);
        return;
    }
    if (!P_TryMove(mo, mo->x + dx, mo->y + dy) && !P_TryMove(mo, mo->x + dx, mo->y))
        P_TryMove(mo, mo->x, mo->y + dy);
    if (mo->movecount % 4 == 1)
        S_StartSound(mo, sfx_dive);
}

static void Surface(mobj_t *mo)
{
    mobj_t *t = mo->target;
    if (++mo->movecount < WARNING)
        return;
    if (Upon(mo, players[consoleplayer].mo))        // not where he stands: out from under him
    {
        angle_t an = R_PointToAngle2(t->x, t->y, mo->x, mo->y) >> ANGLETOFINESHIFT;
        P_TryMove(mo, mo->x + 8 * finecosine[an], mo->y + 8 * finesine[an]);
        return;
    }
    P_SetMobjState(mo, S_DIVE_UP1);
}

static void Emerge(mobj_t *mo)
{
    mobj_t *t = mo->target;
    mo->flags |= MF_SOLID | MF_SHOOTABLE;
    S_StartSound(mo, sfx_sersit);
    if (t == NULL)
        return;
    A_FaceTarget(mo);
    if (GH_InReach(mo, t, 56))
        GH_FoeStrikes(mo, t, 8, 7);
    Ring(mo, MT_SHIV, 10 + 2 * GH_Rage(mo), 4, 80);
}

static void Volley(mobj_t *mo)
{
    mobj_t *t = mo->target;
    // Where he will be, give or take, not where he is.
    int n = GH_Far(mo, t) * FRACUNIT / (mobjinfo[MT_ROCKET].speed / 8 * GH_LIVE_BALL), part = GH_Rnd(100);
    fixed_t x = t->x + t->momx / 100 * part * n, y = t->y + t->momy / 100 * part * n;
    mo->angle = R_PointToAngle2(mo->x, mo->y, x, y);
    GH_Shot(mo, MT_ROCKET, mo->angle, 100);
    mo->movecount++;
}

void A_GhBoss(mobj_t *mo)
{
    mobj_t *t = mo->target;
    int st = mo->state - states;
    if (!GH_Live() || t == NULL || t->health <= 0)
    {
        if (mo->type == MT_DIVE)
            mo->flags |= MF_SOLID | MF_SHOOTABLE;
        if (st != mo->info->seestate)
            P_SetMobjState(mo, mo->info->seestate);
        return;
    }
    switch (st)
    {
        case S_IDOL_RING2: Ring(mo, MT_BSKUL, 20, 5, 85); break;
        case S_IDOL_RING3: if (GH_Rage(mo)) Ring(mo, MT_BSKUL, 20, 5, 85); break;
        case S_IDOL_FAN2: Fan(mo, MT_BSKUL, 3, ANG45 / 4, 130); break;
        case S_IDOL_FAN3: if (GH_Rage(mo)) Fan(mo, MT_BSKUL, 2 + GH_Rage(mo), ANG45 / 5, 130); break;
        case S_HULK_JMP2: Leap(mo, 20, 11); break;
        case S_HULK_BRTH2: Breathe(mo); break;
        case S_DIVE_FAN2: Fan(mo, MT_SHIV, 3 + GH_Rage(mo), ANG45 / 5, 110); break;
        case S_DIVE_FAN3: if (GH_Rage(mo)) Fan(mo, MT_SHIV, 2, ANG45 / 5, 110); break;
        case S_DIVE_DOWN1:
            mo->flags &= ~(MF_SOLID | MF_SHOOTABLE);
            mo->momx = mo->momy = 0;
            S_StartSound(mo, sfx_dive);
            break;
        case S_DIVE_UNDER1: case S_DIVE_UNDER2: Under(mo); break;
        case S_DIVE_WARN1: case S_DIVE_WARN2: Surface(mo); break;
        case S_DIVE_UP1: Emerge(mo); break;
        case S_STLK_ATK3: case S_STLK_ATK4: A_FaceTarget(mo); GH_BossStrikes(mo); break;
        case S_STLK_JMP2: Leap(mo, 24, 7); break;
        case S_STLK_SPIT2: Fan(mo, MT_GOB, 1 + GH_Rage(mo), ANG45 / 3, 100); break;
        case S_SIEG_VOL2: Volley(mo); break;
        case S_SIEG_VOL3:
            if (mo->movecount >= 3 + GH_Rage(mo))
                P_SetMobjState(mo, S_SIEG_RUN1);
            else
                A_FaceTarget(mo);
            break;
        case S_SIEG_STMP2:
            Shake(mo, 10 + 2 * GH_Rage(mo));
            if (GH_InReach(mo, t, 60))
                GH_FoeStrikes(mo, t, 10, 8);
            break;
    }
}

int GH_BossStrikes(mobj_t *mo)
{
    const gh_monster_t *m = GH_MonsterInfo(mo->type);
    if (mo->type == MT_KEEP)
    {
        GH_KeeperSlam(mo);
        return 1;
    }
    A_FaceTarget(mo);
    if (mo->type != MT_AHED)
        GH_KeeperCall(mo);
    if (!GH_Live())
        return 0;
    if (GH_InReach(mo, mo->target, 62))
    {
        S_StartSound(mo, sfx_claw);
        GH_FoeStrikes(mo, mo->target, m->mdice, m->msides);
    }
    return 1;
}
