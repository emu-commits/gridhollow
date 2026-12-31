// Gridhollow: the one ahead of him.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// How it works
// - Somebody lands on every moon before him. What they leave behind is in the camps
//   (Camp in gh_moon.c, AtCamp in gh_rpg.c); two things depend on the game and are put
//   there when he lands: the weapon that stands by the fifth fire, and on the sixth moon
//   somebody far off (MT_FAR), who keeps about ten cells ahead on the way to the vault,
//   walks while he walks and stands while he stands. They can't be reached or hit.
// - In the hall of the seventh vault they wait by a fire (MT_AHED). They stand there until he comes near, or shoots where they can see it.
// - They fight with two weapons (Arms) and with relics (Relics), which float round them, one for each moment (Wears).
//   s_ways says how each weapon is used: what flies, how many, how often. The relics each
//   do about what they do for him (gh_relic.c), only smaller.
// - They keep their distance and step aside, unless what they hold is a blade. All that is
//   for full speed; in turns they walk, strike and shoot like everybody else.
// - What he left behind for good on the moons before lies there when they fall.
// - Behind them is the last beacon. He lights it by stepping onto it (GH_AheadLight), and
//   then two ways lead on (TwoDoors in gh_vault.c).

#include <stdio.h>
#include <stdlib.h>

#include "gh_ahead.h"
#include "gh_arms.h"
#include "gh_boss.h"
#include "gh_dawn.h"
#include "gh_fall.h"
#include "gh_gen.h"
#include "gh_keeper.h"
#include "gh_level.h"
#include "gh_live.h"
#include "gh_place.h"
#include "gh_relic.h"
#include "gh_rpg.h"
#include "gh_turn.h"

#include "doomdef.h"
#include "doomstat.h"
#include "gh_engine.h"
#include "d_items.h"
#include "d_player.h"
#include "info.h"
#include "p_local.h"
#include "r_state.h"
#include "s_sound.h"
#include "sounds.h"
#include "tables.h"

#define FAR_AHEAD    12             // cells of the way between them, once he has seen them
#define FAR_FIRST    9              // and before
#define FAR_STEP     6              // units a tic
#define STRIDE       15             // in the fight, every three tics
#define APART        250            // units they like to keep, with something that shoots
#define GREET_CELLS  4

static player_t *Pl(void) { return &players[consoleplayer]; }

#define FOR_EACH(mo) \
    for (th = thinkercap.next; th != &thinkercap; th = th->next) \
        if (th->function.acp1 == (actionf_p1)P_MobjThinker && (mo = (mobj_t *)th))

static mobj_t *Find(int type)
{
    thinker_t *th;
    mobj_t *mo;
    FOR_EACH(mo)
        if (mo->type == type)
            return mo;
    return NULL;
}

static int RelicType(int which) { return GH_TypeOf(GH_RELICS + which); }

static void Put(mobj_t *mo, fixed_t x, fixed_t y, fixed_t z)
{
    P_UnsetThingPosition(mo);
    mo->x = x;
    mo->y = y;
    P_SetThingPosition(mo);
    mo->floorz = mo->subsector->sector->floorheight;
    mo->z = z;
    mo->momx = mo->momy = mo->momz = 0;
}

// One of the relics he lost, on whoever has it now. which: RL_* x 3 + EL_* - 1.
static mobj_t *Hang(mobj_t *who, int which, int place)
{
    mobj_t *mo = P_SpawnMobj(who->x, who->y, who->z + 40 * FRACUNIT, RelicType(which));
    mo->flags = (mo->flags & ~MF_SPECIAL) | MF_NOGRAVITY;
    mo->tracer = who;
    mo->movecount = place;
    mo->gh.heavy = which + 1;
    return mo;
}

static int Lost(void)               // one of them, or -1: the first of all only if there is no other
{
    int i;
    if (gh_run.taken)
        return gh_run.taken - 1;
    for (i = 0; i < 12; i++)
        if (i != DAWN_RELIC && (gh_run.lost[i] || gh_run.carried >> i & 1))
            return i;
    return gh_run.lost[DAWN_RELIC] || gh_run.carried >> DAWN_RELIC & 1 ? DAWN_RELIC : -1;
}

// ---------------------------------------------------------------------------
// The fifth camp and the sixth moon

int GH_AheadLeft(void)
{
    thinker_t *th;
    mobj_t *mo;
    int wp;
    FOR_EACH(mo)
        for (wp = 1; wp < NUMWEAPONS && !(mo->flags & MF_SPECIAL); wp++)
            if (GH_ArmsType(wp) == (int)mo->type)
                return wp;
    return -1;
}

static void Ahead(int *x, int *y, int steps)        // so many cells further on the way to the vault
{
    static const signed char dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
    while (steps-- > 0 && GH_FallWay(*x, *y) > 0)
    {
        int d, bx = *x, by = *y;
        for (d = 0; d < 4; d++)
            if (GH_FallWay(*x + dx[d], *y + dy[d]) < GH_FallWay(bx, by))
                bx = *x + dx[d], by = *y + dy[d];
        if (bx == *x && by == *y)
            return;
        *x = bx;
        *y = by;
    }
}

void GH_AheadLand(void)
{
    mobj_t *mo;
    if (GH_MODE() != MODE_REACH || gh_run.place != PLACE_SURFACE)
        return;
    if (gh_run.moon == 4 && (mo = Find(MT_GRNG)) != NULL)
    {
        int type = GH_ArmsType(Pl()->readyweapon);
        mo = P_SpawnMobj(mo->x + 34 * FRACUNIT, mo->y + 14 * FRACUNIT, ONFLOORZ, type > 0 ? type : MT_GUN);
        mo->flags &= ~MF_SPECIAL;
    }
    if (gh_run.moon == 5 && gh_map.ngates > 3)
    {
        int x = gh_map.startx, y = gh_map.starty;
        GH_FallWays(gh_map.gates[3].ax, gh_map.gates[3].ay);
        Ahead(&x, &y, 16);
        mo = P_SpawnMobj(GH_CellCentreOf(x, 0), GH_CellCentreOf(y, 1), ONFLOORZ, MT_FAR);
        mo->gh.tox = mo->x;
        mo->gh.toy = mo->y;
        if (Lost() >= 0)
            Hang(mo, Lost(), 0);
    }
}

static int Gliding(void)            // in turns: on the way to the next cell
{
    int x, y;
    GH_PlayerDest(&x, &y);
    return x != Pl()->mo->x || y != Pl()->mo->y;
}

static void Walks(void)
{
    mobj_t *mo = Find(MT_FAR), *pmo = Pl()->mo, *hung;
    int x, y, here, his, moving = 0;
    angle_t off;
    if (mo == NULL)
        return;
    GH_FallWays(gh_map.gates[3].ax, gh_map.gates[3].ay);
    x = GH_CellOf(mo->x, 0);
    y = GH_CellOf(mo->y, 1);
    here = GH_FallWay(x, y);
    his = GH_FallWay(GH_CellOf(pmo->x, 0), GH_CellOf(pmo->y, 1));
    if ((pmo->momx || pmo->momy || Gliding()) && here > his - (gh_run.told & TOLD_FAR ? FAR_AHEAD : FAR_FIRST))
    {
        fixed_t dx, dy;
        if (abs(mo->x - mo->gh.tox) + abs(mo->y - mo->gh.toy) < 2 * FAR_STEP * FRACUNIT)
        {
            Ahead(&x, &y, 1);
            mo->gh.tox = GH_CellCentreOf(x, 0);
            mo->gh.toy = GH_CellCentreOf(y, 1);
        }
        dx = mo->gh.tox - mo->x;
        dy = mo->gh.toy - mo->y;
        if (here <= 1 && abs(dx) + abs(dy) < 2 * FAR_STEP * FRACUNIT)
        {
            // Down the stairs.
            thinker_t *th;
            FOR_EACH(hung)
                if (hung->tracer == mo && hung->gh.heavy)
                {
                    hung->tracer = NULL;
                    P_SetMobjState(hung, S_NULL);
                    break;
                }
            P_RemoveMobj(mo);
            return;
        }
        if (dx || dy)
        {
            mo->angle = R_PointToAngle2(0, 0, dx, dy);
            off = mo->angle >> ANGLETOFINESHIFT;
            Put(mo, mo->x + FAR_STEP * finecosine[off], mo->y + FAR_STEP * finesine[off], mo->z);
            moving = 1;
        }
    }
    mo->z = mo->floorz;
    if (moving && mo->state == &states[S_FAR_STND])
        P_SetMobjState(mo, S_FAR_RUN1);
    if (!moving)
    {
        if (mo->state != &states[S_FAR_STND])
            P_SetMobjState(mo, S_FAR_STND);
        mo->angle = R_PointToAngle2(mo->x, mo->y, pmo->x, pmo->y);
    }
    off = R_PointToAngle2(pmo->x, pmo->y, mo->x, mo->y) - pmo->angle + ANG45 * 3 / 4;
    if (!(gh_run.told & TOLD_FAR) && off < ANG45 * 3 / 2 && GH_Far(mo, pmo) < 1000 && P_CheckSight(pmo, mo))
    {
        char line[64];
        gh_run.told |= TOLD_FAR;
        if (Lost() >= 0)
            snprintf(line, sizeof(line), "That is your %s.", GH_RelicName(Lost() / 3, Lost() % 3 + 1));
        else
            snprintf(line, sizeof(line), "They stand still when you do.");
        if (Lost() >= 0)
            line[13] |= 32;
        GH_Notice("Somebody, far off", line);
        GH_Log("Somebody, far off. %s", line);
    }
}

// ---------------------------------------------------------------------------
// The last hall

// The two weapons. What he carries, or what somebody carried before him.
static void Arms(int out[2])
{
    int i, n = 0;
    out[0] = out[1] = -1;
    for (i = 0; i < 2; i++)
        if (gh_run.arms[i] > 0 && gh_run.arms[i] <= NUMWEAPONS)
            out[n++] = gh_run.arms[i] - 1;
    for (i = 1; i < NUMWEAPONS && n < 2 && !gh_run.cycle; i++)
        if (Pl()->weaponowned[i])
            out[n++] = i;
    if (n == 0)
        out[0] = wp_pistol;
}

static int Relics(void)
{
    int i, bits = gh_run.carried;
    for (i = 0; i < 12; i++)
        if (gh_run.lost[i])
            bits |= 1 << i;
    return bits | (gh_run.taken ? 1 << (gh_run.taken - 1) : 0);
}
// They carry them all, but use one for each moment, as he does.
static int Wears(int row, int el)
{
    int i, bits = Relics() >> (row * 3) & 7;
    if (row == DAWN_RELIC / 3 && bits & ~(1 << DAWN_RELIC % 3))
        bits &= ~(1 << DAWN_RELIC % 3);
    for (i = 1; i < el; i++)
        if (bits >> (i - 1) & 1)
            return 0;
    return bits >> (el - 1) & 1;
}

enum { W_BULLETS, W_SHOTS, W_BLADE };
static const struct { signed char wp, how, n; short type; short apart, wait; signed char again; } s_ways[] = {
    // wp           how        n  what flies  degrees  tics  so many times
    { wp_pistol,    W_BULLETS, 1, 0,          3,  24, 2 },
    { wp_shotgun,   W_BULLETS, 5, 0,         15,  56, 1 },
    { wp_chaingun,  W_BULLETS, 1, 0,          7,  50, 4 },
    { wp_missile,   W_SHOTS,   1, MT_ROCKET,  5,  40, 2 },
    { wp_plasma,    W_SHOTS,   1, MT_PLASMA,  5,  34, 7 },
    { wp_bfg,       W_SHOTS,   3, MT_PLASMA,  8,  56, 2 },
    { wp_wand,      W_SHOTS,   1, MT_WBOLT,   4,  30, 5 },
    { wp_crossbow,  W_SHOTS,   3, MT_BOLT,    5,  38, 1 },
    { wp_scepter,   W_SHOTS,   1, MT_SHARD,   4,  30, 4 },
    { wp_skull,     W_SHOTS,   1, MT_ORB,     0,  58, 1 },
    { wp_eye,       W_SHOTS,   1, MT_DRAIN,   4,  30, 4 },
    { wp_chainsaw,  W_BLADE,   0, 0,          0,  16, 1 },
    { wp_staff,     W_BLADE,   0, 0,          0,  26, 1 },
    { wp_blade,     W_BLADE,   0, 0,          0,  26, 1 },
    { wp_brand,     W_BLADE,   3, MT_FLAME,  11,  34, 1 },
};
#define NUM_WAYS ((int)(sizeof(s_ways) / sizeof(s_ways[0])))

static int Reach(int way) { return s_ways[way].wp == wp_staff ? 104 : s_ways[way].wp == wp_chainsaw ? 58 : 78; }

static int Way(mobj_t *mo, int d)       // which of the two, at this distance
{
    int arms[2], i, k, best = -1;
    (void)mo;
    Arms(arms);
    for (i = 0; i < 2; i++)
        for (k = 0; k < NUM_WAYS; k++)
            if (s_ways[k].wp == arms[i] && (best < 0 || (s_ways[k].how == W_BLADE) == (d < 130)))
                best = k;
    return best < 0 ? 0 : best;
}

static int Harm(mobj_t *mo, int damage)
{
    if (Wears(RL_STRIKE, EL_FIRE))
        damage = damage * 5 / 4;
    if (mo->gh.toy > leveltime)                 // the book of grudges
        damage = damage * 4 / 3;
    if (Wears(RL_STRIKE, EL_FROST) && GH_Live() && gh_run.chill < 45)
        gh_run.chill = 45;
    if (Wears(RL_STRIKE, EL_BLOOD) && mo->health > 0)     // not from a shot that lands when they lie there
        mo->health += damage / 8;
    if (mo->health > GH_FullOf(mo))
        mo->health = GH_FullOf(mo);
    return damage;
}

int GH_AheadHarm(mobj_t *mo, int missile, int damage)
{
    static const struct { short type, percent; } share[] = {
        { MT_BOLT, 160 }, { MT_BOLTS, 65 }, { MT_WBOLT, 70 }, { MT_SHARD, 100 }, { MT_ORB, 90 }, { MT_DRAIN, 60 }, { MT_FLAME, 40 },
        { MT_PLASMA, 75 }, { MT_ROCKET, 110 }, { MT_SHIV, 45 },
    };
    int i;
    if (!GH_Live())
        return damage;
    for (i = 0; i < (int)(sizeof(share) / sizeof(share[0])); i++)
        if (share[i].type == missile)
            damage = damage * share[i].percent / 100;
    if (missile == MT_DRAIN && mo->health > 0)
        mo->health = mo->health + damage / 2 < GH_FullOf(mo) ? mo->health + damage / 2 : GH_FullOf(mo);
    return Harm(mo, damage > 0 ? damage : 1);
}

static void Strike(mobj_t *mo, int dice, int sides)
{
    P_DamageMobj(mo->target, mo, mo, Harm(mo, (GH_Dice(dice, sides) * 2 + 3) / 5));
}

static void Fire(mobj_t *mo, int way)
{
    static const short sound[NUM_WAYS] = { sfx_pistol, sfx_shotgn, sfx_pistol };
    mobj_t *t = mo->target;
    int k, n = s_ways[way].n, far = GH_Far(mo, t);
    A_FaceTarget(mo);
    if (s_ways[way].how == W_BLADE)
    {
        S_StartSound(mo, sfx_bldswg);
        if (GH_InReach(mo, t, Reach(way)))
        {
            S_StartSound(mo, sfx_bldhit);
            Strike(mo, 6, 7);
        }
    }
    if (s_ways[way].how == W_BULLETS)
    {
        fixed_t slope = P_AimLineAttack(mo, mo->angle, MISSILERANGE);
        S_StartSound(mo, sound[way]);
        for (k = 0; k < n; k++)
        {
            int dmg = Harm(mo, (GH_Dice(2, 6) * 2 + 3) / 5);
            P_LineAttack(mo, mo->angle + GH_RndDiff() * (ANG45 / 45 / 200) * s_ways[way].apart, MISSILERANGE, slope, dmg);
        }
        return;
    }
    for (k = 0; k < n; k++)
    {
        int aside = (2 * k - n + 1) * s_ways[way].apart / 2 * (int)(ANG45 / 45), type = s_ways[way].type;
        if (n == 1 && s_ways[way].apart)
            aside = GH_RndDiff() * (int)(ANG45 / 45 / 256) * s_ways[way].apart;
        if (type == MT_BOLT && k != 1)
            type = MT_BOLTS;
        GH_Shot(mo, type, mo->angle + aside, type == MT_BOLT || type == MT_BOLTS ? 65 : type == MT_WBOLT || type == MT_DRAIN || type == MT_FLAME ? 90 : 100);
    }
    (void)far;
}

int GH_AheadMoves(mobj_t *mo)
{
    mobj_t *t = mo->target;
    int d = GH_Far(mo, t), way = Way(mo, d), blade = s_ways[way].how == W_BLADE, rage = GH_Rage(mo), want, along, k;
    angle_t an;
    if (mo->gh.energy == 0)
        mo->gh.energy = leveltime + 50;
    if (!P_CheckSight(mo, t))
        return 0;
    if (leveltime >= mo->gh.energy && (!blade || GH_InReach(mo, t, Reach(way) - 10) || (s_ways[way].n && d < 420)))
    {
        mo->gh.energy = leveltime + 14 + s_ways[way].wait * (10 - 2 * rage) / 10;
        mo->gh.shots = 0;
        P_SetMobjState(mo, S_AHED_GO1);
        return 1;
    }
    // The horned skull: straight at him.
    if (Wears(RL_MOVE, EL_BLOOD) && d > 150 && d < 400 && leveltime >= mo->gh.moves && GH_Rnd(100) < 12)
    {
        mo->gh.moves = leveltime + 170;
        mo->gh.attacks = leveltime + 22;
        A_FaceTarget(mo);
        an = mo->angle >> ANGLETOFINESHIFT;
        mo->momx = 24 * finecosine[an];
        mo->momy = 24 * finesine[an];
        S_StartSound(mo, sfx_ram);
        return 1;
    }
    if (leveltime < mo->gh.attacks)
    {
        if (GH_InReach(mo, t, 30))
        {
            mo->gh.attacks = 0;
            mo->momx = mo->momy = 0;
            Strike(mo, 5, 7);
        }
        return 1;
    }
    // Aside, and closer or further off, as a man does who has fought like this for long.
    if (mo->gh.lasty == 0 || GH_Rnd(100) < 5)
        mo->gh.lasty = GH_Rnd(2) ? 1 : -1;
    want = blade ? 30 : APART;
    along = d > want + 60 ? 1 : d < want - 60 ? -1 : 0;
    A_FaceTarget(mo);
    for (k = 0; k < 4; k++)
    {
        int side = mo->gh.lasty * (blade ? 1 : 2);
        an = mo->angle + (angle_t)(k == 2 ? (along < 0 ? ANG180 : 0) : k == 3 ? ANG180
           : along == 0 ? side * (int)(ANG90 / (blade ? 1 : 2)) : along > 0 ? side * (int)(ANG45 / 2) : side * (int)(ANG90 / 3 * 2));
        an >>= ANGLETOFINESHIFT;
        if (P_TryMove(mo, mo->x + STRIDE * finecosine[an], mo->y + STRIDE * finesine[an]))
            break;
        mo->gh.lasty = -mo->gh.lasty;
    }
    // The cinder lamp: fire where they went.
    if (Wears(RL_MOVE, EL_FIRE) && ++mo->gh.acts % 7 == 0)
    {
        mobj_t *fire = P_SpawnMobj(mo->x, mo->y, ONFLOORZ, MT_BLAZE);
        fire->target = mo;
        fire->movecount = 20;
    }
    return 1;
}

void A_GhAhead(mobj_t *mo)
{
    int st = mo->state - states, way;
    if (!GH_Live() || mo->target == NULL || mo->target->health <= 0)
    {
        P_SetMobjState(mo, S_AHED_RUN1);
        return;
    }
    way = Way(mo, GH_Far(mo, mo->target));
    A_FaceTarget(mo);
    if (st == S_AHED_GO2)
    {
        Fire(mo, way);
        // The still eye: now and then one that was held back for longer.
        if (Wears(RL_MOVE, EL_FROST) && mo->gh.shots == 0 && GH_Rnd(100) < 30)
            GH_Shot(mo, MT_SHIV, mo->angle, 160);
    }
    else if (st == S_AHED_GO3 && ++mo->gh.shots < s_ways[way].again)
        P_SetMobjState(mo, S_AHED_GO2);
}

static void AllRound(mobj_t *mo, int type, int n)
{
    int k;
    for (k = 0; k < n; k++)
        GH_Shot(mo, type, mo->angle + (angle_t)k * (ANG_MAX / n) + ANG_MAX / n / 2, 80);
}

void GH_AheadHurt(mobj_t *mo)
{
    mobj_t *him = Pl()->mo;
    int d = GH_Far(mo, him);
    if (mo->target == NULL || !GH_Live())
        return;
    if (GH_Rage(mo) > mo->gh.called)
    {
        mo->gh.called++;
        if (Wears(RL_KILL, EL_FIRE))
            AllRound(mo, MT_FLAME, 9);
        if (Wears(RL_KILL, EL_FROST))
            AllRound(mo, MT_SHIV, 8);
        if (Wears(RL_KILL, EL_BLOOD))
        {
            mo->health += GH_FullOf(mo) / 12;
            S_StartSound(mo, sfx_itemup);
            GH_Log("They tear open a medkit.");
        }
    }
    if (leveltime < mo->gh.fromx)
        return;
    mo->gh.fromx = leveltime + 30;
    if (Wears(RL_HURT, EL_BLOOD) && leveltime > mo->gh.toy + 3 * TICRATE)      // it cools between
        mo->gh.toy = leveltime + 2 * TICRATE;
    if (Wears(RL_HURT, EL_FIRE) && d < 120)
        GH_FoeStrikes(mo, him, 2, 5);
    if (Wears(RL_HURT, EL_FROST) && d < 200)
        gh_run.chill = 40;
}

// They have been standing here for a while.
static void Waits(mobj_t *mo)
{
    thinker_t *th;
    mobj_t *hung;
    int i, n = 0;
    if (mo->health <= 0)
        return;
    if (!mo->gh.was)
    {
        int bits = Relics() & ~(gh_run.taken ? 1 << (gh_run.taken - 1) : 0);     // that one hangs over their head already
        mo->gh.was = 1;
        for (i = 0; i < 12; i++)
            if (bits >> i & 1)
                Hang(mo, i, n++);
    }
    FOR_EACH(hung)
        n += hung->tracer == mo && hung->gh.heavy;
    FOR_EACH(hung)
        if (hung->tracer == mo && hung->gh.heavy)
        {
            angle_t an = (angle_t)leveltime * (ANG45 / 40) + (angle_t)hung->movecount * (ANG_MAX / (n ? n : 1));
            an >>= ANGLETOFINESHIFT;
            Put(hung, mo->x + 34 * finecosine[an], mo->y + 34 * finesine[an], mo->z + 26 * FRACUNIT + 6 * finesine[(an * 3) & FINEMASK]);
        }
    if (mo->target && !mo->gh.heavy)
    {
        mo->gh.heavy = 1;
        GH_Notice("They have been waiting", "Their visor is down.");
        GH_Log("They have been waiting for you.");
    }
}

void GH_AheadFalls(mobj_t *mo)
{
    thinker_t *th;
    mobj_t *hung;
    int k = 0;
    FOR_EACH(hung)
    {
        int which = hung->gh.heavy - 1;
        if (hung->tracer != mo || which < 0)
            continue;
        hung->tracer = NULL;
        hung->gh.heavy = 0;
        if (!gh_run.lost[which])
        {
            P_SetMobjState(hung, S_CRUMBLE1);
            continue;
        }
        // His, and here it is.
        hung->flags = (hung->flags | MF_SPECIAL) & ~MF_NOGRAVITY;
        hung->gh.wears = which + 1;
        hung->momz = 3 * FRACUNIT;
        k++;
    }
    GH_Notice("It is quiet", k ? "What was yours lies on the floor." : "The visor stays shut.");
    GH_Log("It is quiet.");
}

void GH_AheadLight(void)
{
    if (gh_run.lit)
        return;
    gh_run.lit = 1;
    GH_LampLit();
    S_StartSound(NULL, sfx_relic);
    Pl()->bonuscount += 40;
    GH_OpenSeals(45, gh_map.h);
    if (!GH_Live())
        GH_DoorsUp();
    GH_Notice("The last beacon", "All seven are burning.");
    GH_Log("The last beacon burns. Two ways lead on.");
}

void GH_AheadTic(void)
{
    if (GH_MODE() != MODE_REACH)
        return;
    if (gh_run.place == PLACE_SURFACE && gh_run.moon == 5)
        Walks();
    else if (gh_run.place == PLACE_VAULT && GH_LastMoon())
    {
        mobj_t *mo = Find(MT_AHED);
        if (mo)
            Waits(mo);
    }
}
