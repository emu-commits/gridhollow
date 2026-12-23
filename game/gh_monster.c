// Gridhollow grid monster turns.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// How it works
// - Monsters only act while a player action plays out (see gh_turn.c). When
//   the player starts an action that takes time, every awake monster gains
//   energy equal to its Doom speed; each GH_ACT_COST of energy buys one action.
// - An action is one of: bite or claw when the target is in the next cell over
//   (four directions), fire a ranged attack when it can see the target (more
//   likely when close), or step one cell along a breadth-first path map that
//   leads to where the player will stand at the end of the turn.
// - No diagonal attacks: a monster bites only from the next cell in one of the
//   four directions and shoots only along its row or column, the same lines
//   the player can face and fire along. A monster that isn't on a cell centre
//   (as placed by the map) first spends an action stepping onto it.
// - One monster per cell: a monster never steps into a cell another monster
//   or the player holds or is moving into.
// - Doom's own sprite states still play the walk, attack, pain and death
//   animations, and Doom's attack code still does the damage. A_Chase hands
//   control to this file, P_CheckMeleeRange asks it what "in reach" means, and
//   attack frames are shortened so a turn stays short.
// - Projectiles keep Doom's speed and only fly while the world runs, so a
//   fireball covers about one cell per turn and can be dodged.
// - Sleeping monsters still wake the Doom way (A_Look: sight or sound), but
//   only while turns run; a monster that just woke acts from the next turn.

#include "gh_monster.h"
#include "gh_turn.h"

#include "doomdef.h"
#include "doomstat.h"
#include "d_player.h"
#include "info.h"
#include "m_fixed.h"
#include "p_local.h"
#include "r_state.h"
#include "s_sound.h"
#include "sounds.h"
#include "tables.h"

void A_Chase(mobj_t *actor);
void A_Look(mobj_t *actor);
void A_FaceTarget(mobj_t *actor);
boolean P_LookForPlayers(mobj_t *actor, boolean allaround);

#define CELLF (GH_CELL << FRACBITS)
#define MAPW (2 * GH_MAP_RADIUS + 1)
#define FAR 0x7fff

// Path map: distance in steps from the player's cell, built once per turn.
static short s_dist[MAPW * MAPW];
static int s_map_cx, s_map_cy;     // player cell at the map's centre
static int s_map_ok;

static unsigned int s_rng = 1;     // our own RNG, separate from Doom's table
static mobj_t *s_test = NULL;      // monster spawned by the smoke test
static int s_test_mo_valid = 0;
static int s_bad_attacks = 0;      // attacks started off a row/column (should stay 0)

static unsigned int Rand(void)
{
    // xorshift32
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

static int IsMonster(mobj_t *mo)
{
    return mo->player == NULL
        && (mo->flags & MF_SHOOTABLE)
        && mo->info->seestate != S_NULL
        && (mo->info->meleestate != S_NULL || mo->info->missilestate != S_NULL);
}

static int InState(mobj_t *mo, actionf_p1 fn)
{
    return mo->state != NULL && mo->state->action.acp1 == fn;
}

static int Chasing(mobj_t *mo)
{
    return InState(mo, (actionf_p1)A_Chase);
}

#define FOR_EACH_MONSTER(mo) \
    for (th = thinkercap.next; th != &thinkercap; th = th->next) \
        if (th->function.acp1 == (actionf_p1)P_MobjThinker \
         && IsMonster(mo = (mobj_t *)th))

static mobj_t *PlayerMo(void)
{
    return players[consoleplayer].mo;
}

// Cell a thing stands in, or will stand in at the end of this turn.
static void CellOf(mobj_t *mo, int dest, int *cx, int *cy)
{
    int x = mo->x, y = mo->y;
    if (dest && mo->player)
    {
        GH_PlayerDest(&x, &y);
    }
    else if (dest && mo->gh.moving)
    {
        x = mo->gh.tox;
        y = mo->gh.toy;
    }
    *cx = GH_CellOf(x, 0);
    *cy = GH_CellOf(y, 1);
}

static int Manhattan(int ax, int ay, int bx, int by)
{
    int dx = ax - bx, dy = ay - by;
    return (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
}

// Same row or column as the target (where both will stand this turn)?
static int InLine(mobj_t *mo)
{
    int ax, ay, bx, by;
    CellOf(mo, 1, &ax, &ay);
    CellOf(mo->target, 1, &bx, &by);
    return ax == bx || ay == by;
}

static int Centred(mobj_t *mo)
{
    return mo->x == GH_CellCentreOf(GH_CellOf(mo->x, 0), 0)
        && mo->y == GH_CellCentreOf(GH_CellOf(mo->y, 1), 1);
}

static int TargetDistance(mobj_t *mo)
{
    int ax, ay, bx, by;
    CellOf(mo, 1, &ax, &ay);
    CellOf(mo->target, 1, &bx, &by);
    return Manhattan(ax, ay, bx, by);
}

// ---------------------------------------------------------------------------
// Path map

static int s_edge_ok;

static boolean PIT_Edge(intercept_t *in)
{
    line_t *ld = in->d.line;

    if (ld->backsector == NULL || (ld->flags & (ML_BLOCKING | ML_BLOCKMONSTERS)))
    {
        s_edge_ok = 0;
        return false;
    }
    P_LineOpening(ld);
    if (openrange < 56 * FRACUNIT || openbottom - lowfloor > 24 * FRACUNIT)
    {
        s_edge_ok = 0; // closed door, low gap, or a step too tall
        return false;
    }
    return true;
}

// Can a normal-sized monster walk straight between two neighbouring cell
// centres? Map geometry only; things are checked when a monster moves.
static int EdgeOpen(int cx0, int cy0, int cx1, int cy1)
{
    s_edge_ok = 1;
    P_PathTraverse(GH_CellCentreOf(cx0, 0), GH_CellCentreOf(cy0, 1),
                   GH_CellCentreOf(cx1, 0), GH_CellCentreOf(cy1, 1),
                   PT_ADDLINES, PIT_Edge);
    return s_edge_ok;
}

static const int dirx[4] = { 1, 0, -1, 0 };
static const int diry[4] = { 0, 1, 0, -1 };

static void BuildPathMap(void)
{
    static int queue[MAPW * MAPW];
    int head = 0, tail = 0;
    int i, d;
    mobj_t *pmo = PlayerMo();

    CellOf(pmo, 1, &s_map_cx, &s_map_cy);
    for (i = 0; i < MAPW * MAPW; i++)
    {
        s_dist[i] = FAR;
    }
    i = GH_MAP_RADIUS * MAPW + GH_MAP_RADIUS;
    s_dist[i] = 0;
    queue[tail++] = i;
    while (head < tail)
    {
        int cur = queue[head++];
        int mx = cur % MAPW, my = cur / MAPW;
        for (d = 0; d < 4; d++)
        {
            int nx = mx + dirx[d], ny = my + diry[d];
            int n = ny * MAPW + nx;
            if (nx < 0 || ny < 0 || nx >= MAPW || ny >= MAPW || s_dist[n] != FAR)
            {
                continue;
            }
            if (!EdgeOpen(s_map_cx + mx - GH_MAP_RADIUS, s_map_cy + my - GH_MAP_RADIUS,
                          s_map_cx + nx - GH_MAP_RADIUS, s_map_cy + ny - GH_MAP_RADIUS))
            {
                continue;
            }
            s_dist[n] = s_dist[cur] + 1;
            queue[tail++] = n;
        }
    }
    s_map_ok = 1;
}

static int MapDist(int cx, int cy)
{
    int mx = cx - s_map_cx + GH_MAP_RADIUS, my = cy - s_map_cy + GH_MAP_RADIUS;
    if (!s_map_ok || mx < 0 || my < 0 || mx >= MAPW || my >= MAPW)
    {
        return FAR;
    }
    return s_dist[my * MAPW + mx];
}

// ---------------------------------------------------------------------------
// Actions

// Is cell (cx, cy) held by the player or a live monster other than self,
// now or at the end of this turn?
static int CellTaken(mobj_t *self, int cx, int cy)
{
    thinker_t *th;
    mobj_t *mo;
    int x, y;

    if (PlayerMo())
    {
        CellOf(PlayerMo(), 0, &x, &y);
        if (x == cx && y == cy)
        {
            return 1;
        }
        CellOf(PlayerMo(), 1, &x, &y);
        if (x == cx && y == cy)
        {
            return 1;
        }
    }
    FOR_EACH_MONSTER(mo)
    {
        if (mo == self || mo->health <= 0)
        {
            continue;
        }
        CellOf(mo, 0, &x, &y);
        if (x == cx && y == cy)
        {
            return 1;
        }
        CellOf(mo, 1, &x, &y);
        if (x == cx && y == cy)
        {
            return 1;
        }
    }
    return 0;
}

static void StartGlide(mobj_t *mo, int tx, int ty);

static int TryStep(mobj_t *mo, int d)
{
    int cx, cy, tx, ty;

    CellOf(mo, 0, &cx, &cy);
    cx += dirx[d];
    cy += diry[d];
    if (CellTaken(mo, cx, cy))
    {
        return 0;
    }
    tx = GH_CellCentreOf(cx, 0);
    ty = GH_CellCentreOf(cy, 1);
    if (!GH_PathClear(mo, tx, ty))
    {
        return 0;
    }
    mo->angle = (angle_t)d << 30;
    mo->movedir = d * 2; // DI_EAST, DI_NORTH, DI_WEST, DI_SOUTH
    StartGlide(mo, tx, ty);
    return 1;
}

// Off-centre (as the map placed it): step onto the centre of its own cell.
static int TryCentre(mobj_t *mo)
{
    int cx, cy, tx, ty;

    CellOf(mo, 0, &cx, &cy);
    tx = GH_CellCentreOf(cx, 0);
    ty = GH_CellCentreOf(cy, 1);
    if (CellTaken(mo, cx, cy) || !GH_PathClear(mo, tx, ty))
    {
        return 0;
    }
    StartGlide(mo, tx, ty);
    return 1;
}

static void StartGlide(mobj_t *mo, int tx, int ty)
{
    mo->gh.moving = 1;
    mo->gh.move_tic = 0;
    mo->gh.fromx = mo->x;
    mo->gh.fromy = mo->y;
    mo->gh.tox = tx;
    mo->gh.toy = ty;
    mo->gh.moves++;
    if (mo->info->activesound && (Rand() & 255) < 8)
    {
        S_StartSound(mo, mo->info->activesound);
    }
}

// Step toward the target: down the path map when the target is the player and
// the monster is on it, else straight toward it on the longer axis first.
static void StepToward(mobj_t *mo)
{
    int order[4], n = 0, i, d;
    int cx, cy, tx, ty;

    CellOf(mo, 0, &cx, &cy);
    CellOf(mo->target, 1, &tx, &ty);

    if (mo->target->player && MapDist(cx, cy) != FAR)
    {
        int here = MapDist(cx, cy);
        int start = Rand() & 3; // break ties fairly
        for (i = 0; i < 4; i++)
        {
            d = (start + i) & 3;
            if (MapDist(cx + dirx[d], cy + diry[d]) < here)
            {
                // Shooters try first the step that lines them up with the player.
                int lines_up = cx + dirx[d] == tx || cy + diry[d] == ty;
                if (lines_up && mo->info->missilestate != S_NULL && n > 0)
                {
                    order[n++] = order[0];
                    order[0] = d;
                }
                else
                {
                    order[n++] = d;
                }
            }
        }
    }
    else
    {
        int dx = tx - cx, dy = ty - cy;
        int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
        int hx = dx > 0 ? 0 : 2, hy = dy > 0 ? 1 : 3;
        if (ax >= ay)
        {
            if (dx) order[n++] = hx;
            if (dy) order[n++] = hy;
        }
        else
        {
            if (dy) order[n++] = hy;
            if (dx) order[n++] = hx;
        }
    }
    for (i = 0; i < n; i++)
    {
        if (TryStep(mo, order[i]))
        {
            return;
        }
    }
    // No way closer this turn: wait in place.
}

static void StartAttack(mobj_t *mo, statenum_t st, int melee)
{
    if (melee && mo->info->attacksound)
    {
        S_StartSound(mo, mo->info->attacksound);
    }
    if (!InLine(mo))
    {
        s_bad_attacks++;
    }
    mo->gh.attack_tic = 1;
    mo->gh.attacks++;
    P_SetMobjState(mo, st);
}

// Ranged attack odds out of 256, by distance in cells.
static int MissileOdds(int d)
{
    int odds = 192 - 12 * d;
    return odds < 48 ? 48 : odds;
}

static void Act(mobj_t *mo)
{
    mobj_t *t = mo->target;
    int d;

    if (t == NULL || !(t->flags & MF_SHOOTABLE) || t->health <= 0)
    {
        // Lost the target: look for the player again, else go back to sleep.
        if (!P_LookForPlayers(mo, true))
        {
            mo->gh.acts = 0;
            P_SetMobjState(mo, mo->info->spawnstate);
        }
        return;
    }

    if (!Centred(mo) && TryCentre(mo))
    {
        return;
    }
    d = TargetDistance(mo);
    // d <= 1 means the next cell in one of four directions, never diagonal.
    if (mo->info->meleestate != S_NULL && d <= 1 && P_CheckSight(mo, t))
    {
        A_FaceTarget(mo);
        StartAttack(mo, mo->info->meleestate, 1);
        return;
    }
    if (mo->info->missilestate != S_NULL && InLine(mo) && P_CheckSight(mo, t)
     && (int)(Rand() & 255) < MissileOdds(d))
    {
        A_FaceTarget(mo);
        StartAttack(mo, mo->info->missilestate, 0);
        return;
    }
    StepToward(mo);
}

static void GlideTic(mobj_t *mo)
{
    gh_mobj_t *g = &mo->gh;
    fixed_t e, x, y;

    g->move_tic++;
    if (g->move_tic >= GH_STEP_TICS)
    {
        x = g->tox;
        y = g->toy;
    }
    else
    {
        e = GH_Ease(g->move_tic, GH_STEP_TICS);
        x = g->fromx + FixedMul(g->tox - g->fromx, e);
        y = g->fromy + FixedMul(g->toy - g->fromy, e);
    }
    if (!GH_GlideTo(mo, x, y))
    {
        // Something got in the way: go back to the start cell.
        if (!GH_GlideTo(mo, g->fromx, g->fromy))
        {
            GH_Place(mo, g->fromx, g->fromy);
        }
        g->move_tic = GH_STEP_TICS;
    }
    if (g->move_tic >= GH_STEP_TICS)
    {
        g->moving = 0;
    }
}

// ---------------------------------------------------------------------------
// Hooks

int GH_MonsterChase(mobj_t *actor)
{
    return GH_GridActive() && actor->player == NULL;
}

int GH_MeleeRange(mobj_t *actor)
{
    if (!GH_GridActive() || actor->player != NULL)
    {
        return -1;
    }
    if (actor->target == NULL)
    {
        return 0;
    }
    return TargetDistance(actor) <= 1 && P_CheckSight(actor, actor->target);
}

void GH_MonstersNewLevel(void)
{
    s_test = NULL;
    s_test_mo_valid = 0;
    s_map_ok = 0;
    s_rng = 0x9E3779B9u ^ (unsigned int)((gameepisode << 8) | gamemap);
}

void GH_MonstersBeginTurn(void)
{
    thinker_t *th;
    mobj_t *mo;
    int any = 0;

    FOR_EACH_MONSTER(mo)
    {
        gh_mobj_t *g = &mo->gh;
        g->acts = 0;
        if (mo->health <= 0 || mo->target == NULL
         || !(Chasing(mo) || g->moving || g->attack_tic))
        {
            continue; // dead or asleep
        }
        g->energy += mo->info->speed > 0 ? mo->info->speed : GH_ACT_COST;
        if (g->energy > GH_ACT_COST * GH_MAX_ACTS)
        {
            g->energy = GH_ACT_COST * GH_MAX_ACTS;
        }
        while (g->energy >= GH_ACT_COST && g->acts < GH_MAX_ACTS)
        {
            g->energy -= GH_ACT_COST;
            g->acts++;
        }
        any = 1;
    }
    s_map_ok = 0;
    if (any)
    {
        BuildPathMap();
    }
}

void GH_MonstersTic(void)
{
    thinker_t *th;
    mobj_t *mo;

    FOR_EACH_MONSTER(mo)
    {
        gh_mobj_t *g = &mo->gh;

        if (mo->health <= 0)
        {
            g->moving = g->attack_tic = g->acts = 0;
            continue;
        }
        if (!(mo->flags & MF_SKULLFLY))
        {
            mo->momx = mo->momy = 0; // no sliding off the grid from knockback
        }
        if (g->moving)
        {
            GlideTic(mo);
            continue;
        }
        if (g->attack_tic)
        {
            // Back to walking (or asleep, for a lost soul after a charge)?
            if (Chasing(mo) || InState(mo, (actionf_p1)A_Look)
             || ++g->attack_tic > GH_ATTACK_TIMEOUT)
            {
                g->attack_tic = 0;
            }
            else
            {
                if (mo->tics > GH_ATTACK_TICS)
                {
                    mo->tics = GH_ATTACK_TICS;
                }
                continue;
            }
        }
        if (!Chasing(mo))
        {
            continue; // asleep, or in pain (pain costs the action)
        }
        if (g->acts > 0)
        {
            g->acts--;
            Act(mo);
        }
        // Stand still between moves instead of walking on the spot.
        if (!g->moving && !g->attack_tic && Chasing(mo) && mo->tics > 0)
        {
            mo->tics++;
        }
    }
}

int GH_MonstersSettled(void)
{
    thinker_t *th;
    mobj_t *mo;

    FOR_EACH_MONSTER(mo)
    {
        if (mo->health > 0
         && (mo->gh.moving || mo->gh.attack_tic || (mo->gh.acts > 0 && Chasing(mo))))
        {
            return 0;
        }
    }
    return 1;
}

// ---------------------------------------------------------------------------
// Smoke test

static mobj_t *TestMonster(void)
{
    thinker_t *th;
    mobj_t *mo;

    if (!s_test_mo_valid)
    {
        return NULL;
    }
    FOR_EACH_MONSTER(mo)
    {
        if (mo == s_test)
        {
            return mo;
        }
    }
    // Corpses still count as monsters (shootable is cleared on death).
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
    {
        if ((mobj_t *)th == s_test && th->function.acp1 == (actionf_p1)P_MobjThinker)
        {
            return s_test;
        }
    }
    s_test_mo_valid = 0;
    return NULL;
}

int GH_MonsterDebug(int what)
{
    thinker_t *th;
    mobj_t *mo, *t = TestMonster();
    int n = 0, sum = 0;

    switch (what)
    {
        case 20: return t ? t->x >> FRACBITS : 0;
        case 21: return t ? t->y >> FRACBITS : 0;
        case 22: return t ? t->health : 0;
        case 23: return t ? t->gh.moves : 0;
        case 24: return t ? t->gh.attacks : 0;
        case 25:
        {
            int ax, ay, bx, by;
            if (!t || !PlayerMo()) return -1;
            CellOf(t, 0, &ax, &ay);
            CellOf(PlayerMo(), 0, &bx, &by);
            return Manhattan(ax, ay, bx, by);
        }
        case 26: // on a cell centre?
            return t ? (t->x == GH_CellCentreOf(GH_CellOf(t->x, 0), 0)
                     && t->y == GH_CellCentreOf(GH_CellOf(t->y, 1), 1)) : 0;
        case 27: case 28: // live projectiles: count, and a checksum of where they are
            for (th = thinkercap.next; th != &thinkercap; th = th->next)
            {
                if (th->function.acp1 == (actionf_p1)P_MobjThinker
                 && (((mobj_t *)th)->flags & MF_MISSILE))
                {
                    mo = (mobj_t *)th;
                    n++;
                    sum += (mo->x >> FRACBITS) * 3 + (mo->y >> FRACBITS);
                }
            }
            return what == 27 ? n : sum;
        case 29: // awake monsters
            FOR_EACH_MONSTER(mo)
            {
                if (mo->health > 0 && mo->target && (Chasing(mo) || mo->gh.moving || mo->gh.attack_tic))
                {
                    n++;
                }
            }
            return n;
        case 30: return t ? t->gh.energy : 0;
        case 31: return s_bad_attacks;
        default: return 0;
    }
}

// op 1: spawn monster kind arg (1 demon, 2 imp, 3 zombieman), awake, on a
//       free cell 3 to 6 steps from the player along the path map.
// op 2: kill the test monster.
int GH_MonsterTestOp(int op, int arg)
{
    mobj_t *pmo = PlayerMo();
    mobj_t *t;

    if (!GH_GridActive() || pmo == NULL)
    {
        return 0;
    }
    if (op == 1)
    {
        static const mobjtype_t kinds[4] = { MT_SERGEANT, MT_SERGEANT, MT_TROOP, MT_POSSESSED };
        mobjtype_t type = kinds[arg >= 1 && arg <= 3 ? arg : 0];
        int want, i;

        BuildPathMap();
        for (want = 3; want <= 6; want++)
        {
            for (i = 0; i < MAPW * MAPW; i++)
            {
                int cx, cy, x, y;
                if (s_dist[i] != want)
                {
                    continue;
                }
                cx = s_map_cx + i % MAPW - GH_MAP_RADIUS;
                cy = s_map_cy + i / MAPW - GH_MAP_RADIUS;
                if (CellTaken(NULL, cx, cy))
                {
                    continue;
                }
                x = GH_CellCentreOf(cx, 0);
                y = GH_CellCentreOf(cy, 1);
                t = P_SpawnMobj(x, y, ONFLOORZ, type);
                if (!P_CheckPosition(t, x, y) || tmceilingz - tmfloorz < t->height)
                {
                    P_RemoveMobj(t);
                    continue;
                }
                t->target = pmo;
                t->angle = R_PointToAngle2(x, y, pmo->x, pmo->y);
                P_SetMobjState(t, t->info->seestate);
                s_test = t;
                s_test_mo_valid = 1;
                return want;
            }
        }
        return 0;
    }
    if (op == 4)
    {
        // Spawn monster kind arg on a free diagonal neighbour of the player
        // that has a free orthogonal neighbour cell beside the player too.
        static const mobjtype_t kinds[4] = { MT_SERGEANT, MT_SERGEANT, MT_TROOP, MT_POSSESSED };
        mobjtype_t type = kinds[arg >= 1 && arg <= 3 ? arg : 0];
        int pcx, pcy, k;
        CellOf(pmo, 0, &pcx, &pcy);
        for (k = 0; k < 4; k++)
        {
            int cx = pcx + (k & 1 ? 1 : -1), cy = pcy + (k & 2 ? 1 : -1), x, y;
            if (CellTaken(NULL, cx, cy)
             || (CellTaken(NULL, cx, pcy) && CellTaken(NULL, pcx, cy)))
            {
                continue;
            }
            x = GH_CellCentreOf(cx, 0);
            y = GH_CellCentreOf(cy, 1);
            t = P_SpawnMobj(x, y, ONFLOORZ, type);
            if (!P_CheckPosition(t, x, y) || tmceilingz - tmfloorz < t->height
             || !P_CheckSight(t, pmo)
             || !(EdgeOpen(cx, cy, cx, pcy) || EdgeOpen(cx, cy, pcx, cy)))
            {
                P_RemoveMobj(t);
                continue;
            }
            t->target = pmo;
            t->angle = R_PointToAngle2(x, y, pmo->x, pmo->y);
            P_SetMobjState(t, t->info->seestate);
            s_test = t;
            s_test_mo_valid = 1;
            return 1;
        }
        return 0;
    }
    if (op == 2)
    {
        t = TestMonster();
        if (t == NULL || t->health <= 0)
        {
            return 0;
        }
        P_DamageMobj(t, NULL, pmo, 10000);
        return 1;
    }
    return 0;
}
