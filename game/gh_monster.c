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
//   energy equal to its speed (gh_rpg.c); each GH_ACT_COST buys one action.
// - An action is one of: bite or claw when the target is in the next cell over
//   (four directions), fire a ranged attack when it has a clear line to the
//   target (more likely when close), open a door in its way, or step one cell
//   along a shortest path to where it believes the player is.
// - A monster that sees or hears the player knows where to go. Once it loses
//   both it walks to the last place it knew, looks around, and after a while
//   gives up and goes back to sleep.
// - No diagonal attacks: a monster bites only from the next cell in one of the
//   four directions and shoots only along its row or column, the same lines
//   the player can face and fire along.
// - One monster per cell: a monster never steps into a cell another monster
//   or the player holds or is moving into. If a friend blocks the way it looks
//   for a way around.
// - Doom's own sprite states still play the walk, attack, pain and death
//   animations; the attack functions they call are ours (gh_rpg.c). A_Chase
//   hands control to this file and attack frames are shortened.
// - Projectiles keep Doom's speed and only fly while the world runs, so a
//   fireball covers about one cell per turn and can be dodged.
// - Sleeping monsters wake at the end of a turn if they see the player ahead
//   of them, or hear a shot or a fight close enough by walking distance.

#include <stdlib.h>

#include "gh_monster.h"
#include "gh_boss.h"
#include "gh_turn.h"
#include "gh_live.h"
#include "gh_level.h"
#include "gh_rpg.h"

#include <string.h>

#include "doomdef.h"
#include "doomstat.h"
#include "gh_engine.h"
#include "d_player.h"
#include "info.h"
#include "m_fixed.h"
#include "p_local.h"
#include "r_state.h"
#include "s_sound.h"
#include "sounds.h"
#include "tables.h"

void A_Chase(mobj_t *actor);
void T_VerticalDoor(vldoor_t *door);

#define FAR 0x7fff

static mobj_t *s_test = NULL;      // monster spawned by the smoke test
static int s_test_mo_valid = 0;
static int s_bad_attacks = 0;      // attacks started off a row/column (should stay 0)
static int s_doors_opened = 0;     // by monsters

static int IsMonster(mobj_t *mo)
{
    return mo->player == NULL && (mo->flags & MF_SHOOTABLE) && GH_MonsterInfo(mo->type) != NULL;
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
// Walking map: which cells join up, and shortest paths over them

static const int dirx[4] = { 1, 0, -1, 0 };
static const int diry[4] = { 0, 1, 0, -1 };

static int OnMap(int x, int y) { return x > 0 && y > 0 && x < gh_map.w - 1 && y < gh_map.h - 1; }

// Cells filled by something solid that isn't a creature (torches, pillars,
// barrels), and cells held by monsters. Refreshed once per turn.
static unsigned char s_full[GH_MAP_MAX][GH_MAP_MAX];
enum { FULL_DECOR = 1, FULL_MONSTER = 2 };

static void ScanCells(void)
{
    thinker_t *th;
    memset(s_full, 0, sizeof(s_full));
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
    {
        mobj_t *mo = (mobj_t *)th;
        int x, y;
        if (th->function.acp1 != (actionf_p1)P_MobjThinker || !(mo->flags & MF_SOLID) || mo->player)
            continue;
        x = GH_CellOf(mo->x, 0);
        y = GH_CellOf(mo->y, 1);
        if (OnMap(x, y))
            s_full[y][x] |= IsMonster(mo) ? FULL_MONSTER : FULL_DECOR;
    }
}

int GH_DoorClosed(int x, int y)
{
    sector_t *s;
    if (!OnMap(x, y) || !gh_map.c[y][x].door)
        return 0;
    s = R_PointInSubsector(GH_CellCentreOf(x, 0), GH_CellCentreOf(y, 1))->sector;
    return s->ceilingheight - s->floorheight < 56 * FRACUNIT;
}

// Can a walker go from one cell to the next? 1 yes, 2 only by opening a door.
static int EdgeOpen(int x0, int y0, int x1, int y1)
{
    const gh_cell_t *a, *b;
    int step;
    if (!OnMap(x0, y0) || !OnMap(x1, y1))
        return 0;
    a = &gh_map.c[y0][x0];
    b = &gh_map.c[y1][x1];
    if (a->solid || b->solid || (s_full[y1][x1] & FULL_DECOR))
        return 0;
    step = b->floor - a->floor;
    if (step > 24 || step < -24)
        return 0;
    if (b->door && GH_DoorClosed(x1, y1))
        return b->door == DOOR_PLAIN ? 2 : 0;
    return 1;
}

// Distance maps, kept for the turn. A goal cell, and whether the walker opens
// doors and goes around other monsters, picks the map.
#define MAPS 6
typedef struct { int used, gx, gy, doors, avoid; short d[GH_MAP_MAX][GH_MAP_MAX]; } pathmap_t;
static pathmap_t s_maps[MAPS];
static int s_nextmap;

static void ForgetMaps(void)
{
    int i;
    for (i = 0; i < MAPS; i++)
        s_maps[i].used = 0;
    s_nextmap = 0;
    ScanCells();
}

static pathmap_t *PathTo(int gx, int gy, int doors, int avoid)
{
    static short qx[GH_MAP_MAX * GH_MAP_MAX], qy[GH_MAP_MAX * GH_MAP_MAX];
    pathmap_t *m;
    int i, head = 0, tail = 0, x, y;

    for (i = 0; i < MAPS; i++)
        if (s_maps[i].used && s_maps[i].gx == gx && s_maps[i].gy == gy
         && s_maps[i].doors == doors && s_maps[i].avoid == avoid)
            return &s_maps[i];
    m = &s_maps[s_nextmap];
    s_nextmap = (s_nextmap + 1) % MAPS;
    m->used = 1;
    m->gx = gx;
    m->gy = gy;
    m->doors = doors;
    m->avoid = avoid;
    for (y = 0; y < GH_MAP_MAX; y++)
        for (x = 0; x < GH_MAP_MAX; x++)
            m->d[y][x] = FAR;
    if (!OnMap(gx, gy))
        return m;
    m->d[gy][gx] = 0;
    qx[tail] = gx;
    qy[tail++] = gy;
    while (head < tail)
    {
        int cx = qx[head], cy = qy[head++], d;
        for (d = 0; d < 4; d++)
        {
            int nx = cx + dirx[d], ny = cy + diry[d], e;
            if (!OnMap(nx, ny) || m->d[ny][nx] != FAR)
                continue;
            // Walk the edge the way the monster will: from n to c.
            e = EdgeOpen(nx, ny, cx, cy);
            if (!e || (e == 2 && !doors) || gh_map.c[ny][nx].solid || (s_full[ny][nx] & FULL_DECOR)
             || (avoid && (s_full[ny][nx] & FULL_MONSTER)))
                continue;
            // A closed door the walker can't open is a wall from either side.
            if (gh_map.c[ny][nx].door && GH_DoorClosed(nx, ny)
             && (!doors || gh_map.c[ny][nx].door != DOOR_PLAIN))
                continue;
            m->d[ny][nx] = m->d[cy][cx] + 1;
            qx[tail] = nx;
            qy[tail++] = ny;
        }
    }
    return m;
}

int GH_WalkDistance(int x0, int y0, int x1, int y1)
{
    if (!OnMap(x0, y0))
        return -1;
    ScanCells();
    s_maps[0].used = 0;
    s_nextmap = 0;
    {
        int d = PathTo(x1, y1, 1, 0)->d[y0][x0];
        s_maps[0].used = 0;
        return d == FAR ? -1 : d;
    }
}

int GH_CellHeld(int x, int y)
{
    ScanCells();
    return !OnMap(x, y) || s_full[y][x];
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

static int OpenDoor(mobj_t *mo, int cx, int cy)
{
    // The door leaf's two lines face outward; use the one on this side.
    sector_t *leaf = R_PointInSubsector(GH_CellCentreOf(cx, 0), GH_CellCentreOf(cy, 1))->sector;
    int i;
    if (gh_map.c[cy][cx].door != DOOR_PLAIN || leaf->specialdata)
        return 0;
    for (i = 0; i < leaf->linecount; i++)
    {
        line_t *l = leaf->lines[i];
        if (l->special && l->backsector == leaf && P_PointOnLineSide(mo->x, mo->y, l) == 0)
        {
            EV_VerticalDoor(l, mo);
            s_doors_opened++;
            return 1;
        }
    }
    return 0;
}

static int TryStep(mobj_t *mo, int d)
{
    int cx, cy, tx, ty;

    CellOf(mo, 0, &cx, &cy);
    cx += dirx[d];
    cy += diry[d];
    if (CellTaken(mo, cx, cy))
        return 0;
    mo->angle = (angle_t)d << 30;
    mo->movedir = d * 2; // DI_EAST, DI_NORTH, DI_WEST, DI_SOUTH
    if (GH_DoorClosed(cx, cy))
        return GH_MonsterInfo(mo->type)->doors && OpenDoor(mo, cx, cy);
    tx = GH_CellCentreOf(cx, 0);
    ty = GH_CellCentreOf(cy, 1);
    if (!GH_PathClear(mo, tx, ty))
        return 0;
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
    if (mo->info->activesound && (GH_Rand() & 255) < 8)
    {
        S_StartSound(mo, mo->info->activesound);
    }
}

// Step down path map m. Returns 1 if the monster moved or opened a door.
static int StepAlong(mobj_t *mo, const pathmap_t *m)
{
    int order[4], n = 0, i, d, cx, cy, here;
    int start = GH_Rand() & 3; // break ties fairly

    CellOf(mo, 0, &cx, &cy);
    if (!OnMap(cx, cy))
        return 0;
    here = m->d[cy][cx];
    for (i = 0; i < 4; i++)
    {
        int nx, ny, nd;
        d = (start + i) & 3;
        nx = cx + dirx[d];
        ny = cy + diry[d];
        nd = OnMap(nx, ny) ? m->d[ny][nx] : FAR;
        if (nd >= here || nd == FAR || !EdgeOpen(cx, cy, nx, ny))
            continue;
        // Shooters try first the step that lines them up with the goal.
        if ((nx == m->gx || ny == m->gy) && GH_MonsterInfo(mo->type)->rdice && n > 0)
        {
            order[n++] = order[0];
            order[0] = d;
        }
        else
            order[n++] = d;
    }
    for (i = 0; i < n; i++)
        if (TryStep(mo, order[i]))
            return 1;
    return 0;
}

static void StepToward(mobj_t *mo)
{
    int gx = mo->gh.lastx, gy = mo->gh.lasty, cx, cy, i;
    int doors = GH_MonsterInfo(mo->type)->doors;

    CellOf(mo, 0, &cx, &cy);
    if (mo->target != PlayerMo())
        CellOf(mo->target, 1, &gx, &gy); // fighting another monster
    else if (cx == gx && cy == gy)
    {
        // Reached the last place it knew of: look around.
        int start = GH_Rand() & 3;
        for (i = 0; i < 4; i++)
        {
            int d = (start + i) & 3;
            if (EdgeOpen(cx, cy, cx + dirx[d], cy + diry[d]) == 1 && TryStep(mo, d))
            {
                CellOf(mo, 1, &mo->gh.lastx, &mo->gh.lasty);
                return;
            }
        }
        return;
    }
    if (StepAlong(mo, PathTo(gx, gy, doors, 0)))
        return;
    // A friend is in the way: is there another way round?
    if (Manhattan(cx, cy, gx, gy) > 1)
        StepAlong(mo, PathTo(gx, gy, doors, 1));
}

static void StartAttack(mobj_t *mo, statenum_t st, int melee)
{
    if (melee && mo->info->attacksound)
        S_StartSound(mo, mo->info->attacksound);
    if (!InLine(mo))
        s_bad_attacks++;
    mo->gh.attack_tic = 1;
    mo->gh.shots = 0;
    mo->gh.attacks++;
    P_SetMobjState(mo, st);
}

// Ranged attack odds out of 256, by distance in cells.
static int MissileOdds(int d)
{
    int odds = 192 - 12 * d;
    return odds < 48 ? 48 : odds;
}

// Nothing but the target in the line of fire?
static int ClearShot(mobj_t *mo)
{
    mobj_t *t = mo->target;
    if (!InLine(mo) || !P_CheckSight(mo, t))
        return 0;
    P_AimLineAttack(mo, R_PointToAngle2(mo->x, mo->y, t->x, t->y), MISSILERANGE);
    return linetarget == t;
}

static void Sleep(mobj_t *mo)
{
    mo->gh.acts = 0;
    mo->gh.lost = 0;
    mo->target = NULL;
    mo->threshold = 0;
    P_SetMobjState(mo, mo->info->spawnstate);
}

static void Act(mobj_t *mo)
{
    mobj_t *t = mo->target;
    const gh_monster_t *m = GH_MonsterInfo(mo->type);
    int d;

    if (t == NULL || !(t->flags & MF_SHOOTABLE) || t->health <= 0)
    {
        // Its target is gone: back to the player if it knows where they are.
        if (PlayerMo()->health > 0 && P_CheckSight(mo, PlayerMo()))
            mo->target = PlayerMo();
        else
            Sleep(mo);
        return;
    }
    if (!Centred(mo) && TryCentre(mo))
        return;
    d = TargetDistance(mo);
    // d <= 1 means the next cell in one of four directions, never diagonal.
    if (m->mdice && d <= 1 && P_CheckSight(mo, t))
    {
        A_FaceTarget(mo);
        StartAttack(mo, mo->info->meleestate, 1);
        return;
    }
    if (m->rdice && (int)(GH_Rand() & 255) < MissileOdds(d) && ClearShot(mo))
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
// Noticing the player

static int s_noise;     // how far this turn's noise carries, in cells walked

void GH_Noise(int cells)
{
    if (cells > s_noise)
        s_noise = cells;
}

static int Ahead(mobj_t *mo, mobj_t *t)
{
    angle_t an = R_PointToAngle2(mo->x, mo->y, t->x, t->y) - mo->angle;
    return an <= ANG90 || an >= ANG270;
}

// In the open one that sees the player calls to the others round it, so a camp wakes as one.
#define CALL_CELLS 10
static void CallOut(mobj_t *from, mobj_t *pmo)
{
    thinker_t *th;
    mobj_t *mo;
    FOR_EACH_MONSTER(mo)
        if (mo->health > 0 && mo->target == NULL
         && P_AproxDistance(mo->x - from->x, mo->y - from->y) < CALL_CELLS * 64 * FRACUNIT && P_CheckSight(from, mo))
        {
            mo->target = pmo;
            mo->gh.lost = 0;
            mo->gh.energy = 0;
            CellOf(pmo, 0, &mo->gh.lastx, &mo->gh.lasty);
            P_SetMobjState(mo, mo->info->seestate);
        }
}

// End of a turn: sleepers may wake, and awake ones note where the player is.
void GH_MonstersWake(void)
{
    thinker_t *th;
    mobj_t *mo, *pmo = PlayerMo();
    int px, py, woke = 0, keeper = 0;
    const char *who = NULL;
    pathmap_t *noise = NULL;

    if (pmo == NULL || pmo->health <= 0)
        return;
    ForgetMaps();
    CellOf(pmo, 0, &px, &py);
    if (s_noise > 0)
        noise = PathTo(px, py, 1, 0);
    FOR_EACH_MONSTER(mo)
    {
        int cx, cy, d, sees, hears;
        if (mo->health <= 0)
            continue;
        CellOf(mo, 0, &cx, &cy);
        d = Manhattan(cx, cy, px, py);
        hears = noise && OnMap(cx, cy) && noise->d[cy][cx] <= s_noise;
        sees = d <= (gh_run.fx[FX_BLUR] > 0 ? 6 : 14) && P_CheckSight(mo, pmo);
        if (mo->target == NULL)
        {
            // Asleep. Seeing needs the player ahead of it, or very close.
            if (!hears && !(sees && (d <= 2 || (d <= 9 && Ahead(mo, pmo)))))
                continue;
            mo->target = pmo;
            mo->gh.lost = 0;
            mo->gh.energy = 0;
            if (mo->info->seesound)
                S_StartSound(mo, mo->info->seesound);
            P_SetMobjState(mo, mo->info->seestate);
            if (sees && !who)
                who = GH_MonsterInfo(mo->type)->name;
            woke += sees != 0;
            keeper |= sees && GH_IsKeeper(mo->type);
            if (gh_map.outdoor && GH_Live())
                CallOut(mo, pmo);
        }
        if (sees || hears || mo->gh.lost < 2)
        {
            mo->gh.lastx = px;
            mo->gh.lasty = py;
        }
        if (sees || hears)
            mo->gh.lost = 0;
        else if (mo->target == pmo && !GH_Live() && ++mo->gh.lost > GH_GIVE_UP && !mo->gh.moving && !mo->gh.attack_tic)
            Sleep(mo);
    }
    if (keeper)
        GH_Log("The keeper has seen you.");
    else if (woke == 1)
        GH_Log("%s %s notices you.", strchr("aeiou", *who) ? "An" : "A", who);
    else if (woke > 1)
        GH_Log("%d monsters notice you.", woke);
    s_noise = 0;
}

// ---------------------------------------------------------------------------
// Hooks

int GH_MonsterChase(mobj_t *actor)
{
    // Doom's own chase code never runs; the grid brain does the walking.
    // Except at full speed, where it does.
    if (GH_Live())
        return GH_BossMoves(actor);         // where a keeper of a vault has ideas of its own
    return !demoplayback && actor->player == NULL;
}

int GH_MeleeRange(mobj_t *actor)
{
    if (!GH_GridActive() || actor->player != NULL || GH_Live())
        return -1;
    if (actor->target == NULL)
        return 0;
    return TargetDistance(actor) <= 1 && P_CheckSight(actor, actor->target);
}

void GH_MonstersLiveTic(int tic)
{
    thinker_t *th;
    mobj_t *mo;
    FOR_EACH_MONSTER(mo)
        if (mo->gh.frozen > 0 && mo->health > 0)
        {
            mo->momx = mo->momy = 0;
            if (mo->tics > 0)
                mo->tics++;
            if (tic == 0)
                mo->gh.frozen--;        // a second is a turn
        }
        else if (mo->gh.slow > 0 && mo->health > 0)
        {
            if (mo->tics > 0 && leveltime & 1)
                mo->tics++;             // half speed
            if (tic == 0 && --mo->gh.slow == 0)
                mo->gh.cold = 0;
        }
}

void GH_MonstersNewLevel(void)
{
    s_test = NULL;
    s_test_mo_valid = 0;
    s_noise = 0;
    ForgetMaps();
}

void GH_MonstersBeginTurn(void)
{
    thinker_t *th;
    mobj_t *mo;

    ForgetMaps();
    FOR_EACH_MONSTER(mo)
    {
        gh_mobj_t *g = &mo->gh;
        g->acts = 0;
        if (mo->health <= 0 || mo->target == NULL)
            continue; // dead or asleep
        if (g->frozen > 0)
        {
            g->frozen--;
            continue;
        }
        // One that can see the player also sees where this step will end.
        if (mo->target == PlayerMo() && g->lost == 0 && P_CheckSight(mo, PlayerMo()))
            CellOf(PlayerMo(), 1, &g->lastx, &g->lasty);
        if (!(Chasing(mo) || g->moving || g->attack_tic))
        {
            if (mo->state == &states[mo->info->spawnstate])
                P_SetMobjState(mo, mo->info->seestate);
            else
                continue; // reeling from a hit
        }
        if (g->slow > 0 && --g->slow == 0)
            g->cold = 0;
        g->energy += GH_MonsterInfo(mo->type)->speed / (g->slow > 0 ? 2 : 1);
        if (g->energy > GH_ACT_COST * GH_MAX_ACTS)
            g->energy = GH_ACT_COST * GH_MAX_ACTS;
        while (g->energy >= GH_ACT_COST && g->acts < GH_MAX_ACTS)
        {
            g->energy -= GH_ACT_COST;
            g->acts++;
        }
    }
}

void GH_MonstersTic(int hold)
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
            mo->momx = mo->momy = 0; // no sliding off the grid from knockback
        if (g->moving)
        {
            GlideTic(mo);
            continue;
        }
        if (g->attack_tic)
        {
            // Back to walking or asleep?
            if (Chasing(mo) || GH_IsLookState(mo) || ++g->attack_tic > GH_ATTACK_TIMEOUT)
            {
                g->attack_tic = 0;
            }
            else
            {
                if (mo->tics > GH_ATTACK_TICS)
                    mo->tics = GH_ATTACK_TICS;
                continue;
            }
        }
        if (!Chasing(mo))
            continue; // asleep, or in pain (pain costs the action)
        if (g->acts > 0 && !hold)
        {
            g->acts--;
            Act(mo);
        }
        // Stand still between moves instead of walking on the spot.
        if (!g->moving && !g->attack_tic && Chasing(mo) && mo->tics > 0)
            mo->tics++;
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
            return 0;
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
        case 32: return s_doors_opened;
        case 33: // living monsters on the floor
            FOR_EACH_MONSTER(mo)
                n += mo->health > 0;
            return n;
        case 34: return t ? t->target != NULL : 0;
        case 35: return t ? t->gh.lost : 0;
        default: return 0;
    }
}

// ---------------------------------------------------------------------------
// Heights

// Doom has a flyer make for half its own height above his feet, and come down only when it
// is almost upon him. Ours are up to twice as tall as the ones that was meant for, and the
// moons are full of rocks to cross: a witch hung far over his head, and stayed there.
static fixed_t Hover(mobj_t *mo)
{
    switch (mo->type)
    {
        case MT_GWCH: return 10 * FRACUNIT;     // these trail just over the ground
        case MT_IDOL: return 14 * FRACUNIT;
        case MT_GWRT: case MT_HUNT: return 8 * FRACUNIT;
        default: return mo->height / 2 < 20 * FRACUNIT ? mo->height / 2 : 20 * FRACUNIT;
    }
}

int GH_FloatStep(mobj_t *mo)
{
    mobj_t *t = mo->target;
    fixed_t want = (t->z > mo->floorz ? t->z : mo->floorz) + Hover(mo), d = want - mo->z, far;
    int near;
    if (d == 0)
        return 0;
    far = P_AproxDistance(mo->x - t->x, mo->y - t->y);
    near = far / 3 < abs(d);
    if (d > 0)
        return !near ? 0 : d < FLOATSPEED ? d : FLOATSPEED;
    return near ? (d > -FLOATSPEED ? d : -FLOATSPEED) : d > -FRACUNIT ? d : -FRACUNIT;
}

// Something rests on the highest ground its whole width touches, so a body on the edge of a
// rock lay in the air beside it. Once its middle is past the edge, only the middle counts,
// and it falls the rest of the way.
int GH_BodySettle(mobj_t *mo)
{
    fixed_t floor = mo->subsector->sector->floorheight;
    if (mo->player || mo->z > mo->floorz || mo->floorz <= floor + 4 * FRACUNIT || GH_MonsterInfo(mo->type) == NULL)
        return 0;
    mo->radius = 2 * FRACUNIT;
    mo->floorz = floor;
    return 1;
}

static mobj_t *SpawnAwake(int cx, int cy, mobjtype_t type)
{
    mobj_t *pmo = PlayerMo(), *t;
    int x = GH_CellCentreOf(cx, 0), y = GH_CellCentreOf(cy, 1);
    t = P_SpawnMobj(x, y, ONFLOORZ, type);
    if (!P_CheckPosition(t, x, y) || tmceilingz - tmfloorz < t->height)
    {
        P_RemoveMobj(t);
        return NULL;
    }
    t->target = pmo;
    CellOf(pmo, 0, &t->gh.lastx, &t->gh.lasty);
    t->angle = R_PointToAngle2(x, y, pmo->x, pmo->y);
    P_SetMobjState(t, t->info->seestate);
    s_test = t;
    s_test_mo_valid = 1;
    return t;
}

mobj_t *GH_SpawnFoe(int cx, int cy, int type, int awake)
{
    int x = GH_CellCentreOf(cx, 0), y = GH_CellCentreOf(cy, 1);
    mobj_t *t;
    if (CellTaken(NULL, cx, cy))
        return NULL;
    if (awake)
        return SpawnAwake(cx, cy, type);
    t = P_SpawnMobj(x, y, ONFLOORZ, type);
    if (!P_CheckPosition(t, x, y) || tmceilingz - tmfloorz < t->height)
    {
        P_RemoveMobj(t);
        return NULL;
    }
    t->angle = ANG270;                      // towards where he will come from
    return t;
}

// One creature calls another, to a free cell beside it.
int GH_CallUp(mobj_t *mo, int type)
{
    int cx, cy, i;
    CellOf(mo, 0, &cx, &cy);
    for (i = 0; i < 8; i++)
    {
        static const signed char ox[8] = { 1, -1, 0, 0, 1, -1, 1, -1 }, oy[8] = { 0, 0, 1, -1, 1, -1, -1, 1 };
        int x = cx + ox[i], y = cy + oy[i];
        mobj_t *t;
        if (!OnMap(x, y) || gh_map.c[y][x].solid || CellTaken(NULL, x, y) || (t = SpawnAwake(x, y, type)) == NULL)
            continue;
        S_StartSound(P_SpawnMobj(t->x, t->y, t->z, MT_TFOG), sfx_telept);
        return 1;
    }
    return 0;
}

// op 1: spawn monster kind arg (1 worm, 2 serpentipede, 3 zombie, 4 pain lord,
//       5 imp, 6 serpent, 7 fiend, 8 horned demon; ops 5 and 6 also 100 more for
//       1 orc, 2 ratman, 3 wraith, 4 witch: op=6,132 is a ratman three steps ahead),
//       awake, on a free cell 3 to 6 steps from the player.
// op 2: kill the test monster.
// op 4: spawn monster kind arg diagonally next to the player.
// op 5: spawn monster kind arg % 10 exactly arg / 10 steps away.
// op 6: the same, but straight ahead.
// op 28: spawn monster kind arg / 1000 (as above, orcs and the like from 11) arg / 10 % 100
//        steps ahead and arg % 10 - 5 to the right.
int GH_MonsterTestOp(int op, int arg)
{
    static const mobjtype_t kinds2[5] = { MT_GORC, MT_GORC, MT_GRAT, MT_GWRT, MT_GWCH };
    static const mobjtype_t kinds[9] = { MT_SERGEANT, MT_SERGEANT, MT_TROOP, MT_POSSESSED, MT_BRUISER,
                                         MT_GIMP, MT_SNKE, MT_CLNK, MT_KNIG };
    mobj_t *pmo = PlayerMo(), *t;
    int x, y, want, px, py;

    if (!GH_GridActive() || pmo == NULL)
        return 0;
    CellOf(pmo, 0, &px, &py);
    if (op == 1 || op == 5)
    {
        mobjtype_t type = arg >= 100 ? kinds2[arg % 10 <= 4 ? arg % 10 : 0] : kinds[arg % 10 <= 8 ? arg % 10 : 0];
        int from = op == 1 ? 3 : arg % 100 / 10, to = op == 1 ? 6 : arg % 100 / 10;
        pathmap_t *m;
        ForgetMaps();
        m = PathTo(px, py, 1, 0);
        for (want = from; want <= to; want++)
            for (y = 0; y < gh_map.h; y++)
                for (x = 0; x < gh_map.w; x++)
                    if (m->d[y][x] == want && !gh_map.c[y][x].door && !CellTaken(NULL, x, y)
                     && SpawnAwake(x, y, type))
                        return want;
        return 0;
    }
    if (op == 28)
    {
        int d = GH_GetFacing(), r = (d + 3) & 3, k = arg / 1000, ahead = arg / 10 % 100, side = arg % 10 - 5;
        x = px + dirx[d] * ahead + dirx[r] * side;
        y = py + diry[d] * ahead + diry[r] * side;
        return OnMap(x, y) && !CellTaken(NULL, x, y) && SpawnAwake(x, y, k > 10 ? kinds2[(k - 10) % 5] : kinds[k % 9]) != NULL;
    }
    if (op == 6)
    {
        int d = GH_GetFacing();
        mobjtype_t type = arg >= 100 ? kinds2[arg % 10 <= 4 ? arg % 10 : 0] : kinds[arg % 10 <= 8 ? arg % 10 : 0];
        x = px + dirx[d] * (arg % 100 / 10);
        y = py + diry[d] * (arg % 100 / 10);
        return OnMap(x, y) && !CellTaken(NULL, x, y) && SpawnAwake(x, y, type) != NULL;
    }
    if (op == 4)
    {
        mobjtype_t type = kinds[arg <= 8 ? arg : 0];
        int k;
        ForgetMaps();
        for (k = 0; k < 4; k++)
        {
            int cx = px + (k & 1 ? 1 : -1), cy = py + (k & 2 ? 1 : -1);
            if (CellTaken(NULL, cx, cy) || !(EdgeOpen(cx, cy, cx, py) == 1 || EdgeOpen(cx, cy, px, cy) == 1)
             || (CellTaken(NULL, cx, py) && CellTaken(NULL, px, cy)))
                continue;
            if (SpawnAwake(cx, cy, type))
                return 1;
        }
        return 0;
    }
    if (op == 2)
    {
        t = TestMonster();
        if (t == NULL || t->health <= 0)
            return 0;
        P_DamageMobj(t, NULL, pmo, 10000);
        return 1;
    }
    return 0;
}
