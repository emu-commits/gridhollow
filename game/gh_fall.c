// Gridhollow: what taking a relic brings down on him, and what dying costs.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// How it works
// - Marks (gh_run.marks). Every relic taken on a moon that was not his before is one: the
//   creatures there take more and hit harder, places he has yet to enter have more of the
//   worse ones, and what dies leaves better things. With three of them the hunter comes,
//   again and again, wherever he is. They are gone when the ship is.
// - Dying on a moon. What killed him takes the relic he found last. He goes on from the
//   last way he had opened: the landing pad, the hatch, the stairs of the vault. The surface is
//   as he left it; the vault, and a cave he had not been through, have other rooms
//   (gh_run.shift). Whatever killed him waits in the vault, in the last chamber before the
//   hall, tougher than its kind and wearing it. It holds one relic at a time: until he has
//   it back, dying again costs him nothing more.
// - If he leaves without it, it is gone (gh_run.lost).
// - Dying under the beacon (PLACE_DEEP) is another matter: he loses everything he got on
//   this moon but what he learned, and is aboard the ship without it.
// - Boot prints lead on from where he fell.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gh_fall.h"
#include "gh_boss.h"
#include "gh_dawn.h"
#include "gh_gen.h"
#include "gh_keeper.h"
#include "gh_level.h"
#include "gh_live.h"
#include "gh_monster.h"
#include "gh_moon.h"
#include "gh_place.h"
#include "gh_relic.h"
#include "gh_rpg.h"
#include "gh_save.h"
#include "gh_turn.h"
#include "gh_ui.h"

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

#define HUNT_FIRST   9              // turns (seconds) after he comes into a place
#define HUNT_AGAIN   40             // and after the last one died
#define THIEF_TOUGH  190            // percent of its kind's health
#define THIEF_LEAST  80
#define PRINTS       46             // at most, from where he fell
#define PRINTS_END   14             // and before the way down
#define PRINT_STEP   27             // units
#define CLEAR_ROUND  8              // cells round where he goes on

static player_t *Pl(void) { return &players[consoleplayer]; }

#define FOR_EACH(mo) \
    for (th = thinkercap.next; th != &thinkercap; th = th->next) \
        if (th->function.acp1 == (actionf_p1)P_MobjThinker && (mo = (mobj_t *)th))

static const char *Name(int which) { return GH_RelicName(which / 3, which % 3 + 1); }

static const char *Inside(int which)            // a sentence
{
    static char name[32];
    snprintf(name, sizeof(name), "%s", Name(which));
    name[0] |= 32;
    return name;
}

// ---------------------------------------------------------------------------
// A moon begins and ends

void GH_FallLand(void)
{
    gh_run.marks = gh_run.shift = gh_run.dug = gh_run.took = gh_run.bare = gh_run.met = 0;
    gh_run.taken = gh_run.takenrank = gh_run.thief = 0;
    gh_run.hunt = gh_run.chill = 0;
    gh_run.wake = WAKE_PAD;
    gh_run.fell = gh_run.stole = 0;
    gh_run.lit = 0;
    gh_run.lone = GH_RelicLone();
    gh_run.below = GH_RelicBelow();
}

void GH_FallNote(void)
{
    gh_had_t *h = &gh_run.had;
    player_t *p = Pl();
    int i;
    memset(h, 0, sizeof(*h));
    h->known = 1;
    memcpy(h->rack, gh_run.rack, sizeof(h->rack));
    memcpy(h->relic, gh_run.relic, sizeof(h->relic));
    memcpy(h->rank, gh_run.rank, sizeof(h->rank));
    memcpy(h->when, gh_run.when, sizeof(h->when));
    memcpy(h->mod, gh_run.mod, sizeof(h->mod));
    memcpy(h->bag, gh_run.bag, sizeof(h->bag));
    for (i = 0; i < NUMWEAPONS; i++)
        h->arms |= p->weaponowned[i] ? 1 << i : 0;
    for (i = 0; i < NUMAMMO; i++)
        h->ammo[i] = p->ammo[i];
    h->armor = p->armorpoints;
    h->armortype = p->armortype;
}

void GH_FallLeave(void)
{
    if (gh_run.taken)
    {
        if (gh_run.lost[gh_run.taken - 1] < gh_run.takenrank)
            gh_run.lost[gh_run.taken - 1] = gh_run.takenrank;
        GH_Log("The %s stays behind.", Inside(gh_run.taken - 1));
    }
    gh_run.taken = gh_run.takenrank = gh_run.thief = 0;
    gh_run.marks = gh_run.hunt = gh_run.chill = 0;
}

// ---------------------------------------------------------------------------
// Walking distances, for whoever has to be put somewhere

#define NOWHERE 9999
static short s_way[GH_MAP_MAX][GH_MAP_MAX];
static unsigned char s_stands[GH_MAP_MAX][GH_MAP_MAX];
static const signed char s_dx[4] = { 1, -1, 0, 0 }, s_dy[4] = { 0, 0, 1, -1 };

static int OnMap(int x, int y) { return x > 0 && y > 0 && x < gh_map.w - 1 && y < gh_map.h - 1; }

// Steps from there to every cell, over ground that can be walked both ways and doesn't
// burn. Doors count as open, but for sealed ones if `seals`.
static void Ways(int x0, int y0, int seals)
{
    static short qx[GH_MAP_MAX * GH_MAP_MAX], qy[GH_MAP_MAX * GH_MAP_MAX];
    int h = 0, t = 0, x, y, d;
    thinker_t *th;
    mobj_t *mo;
    memset(s_stands, 0, sizeof(s_stands));
    FOR_EACH(mo)
        if ((mo->flags & MF_SOLID) && !mo->player && !(mo->flags & MF_COUNTKILL) && OnMap(GH_CellOf(mo->x, 0), GH_CellOf(mo->y, 1)))
            s_stands[GH_CellOf(mo->y, 1)][GH_CellOf(mo->x, 0)] = 1;
    for (y = 0; y < GH_MAP_MAX; y++)
        for (x = 0; x < GH_MAP_MAX; x++)
            s_way[y][x] = NOWHERE;
    if (!OnMap(x0, y0))
        return;
    s_way[y0][x0] = 0;
    qx[t] = x0;
    qy[t++] = y0;
    while (h < t)
    {
        x = qx[h];
        y = qy[h++];
        for (d = 0; d < 4; d++)
        {
            int nx = x + s_dx[d], ny = y + s_dy[d];
            const gh_cell_t *c = &gh_map.c[ny][nx];
            if (!OnMap(nx, ny) || s_way[ny][nx] != NOWHERE || c->solid || s_stands[ny][nx] || c->feat == FEAT_HAZARD
             || c->land == LAND_CRAG || abs(c->floor - gh_map.c[y][x].floor) > 24 || (seals && c->door == DOOR_SEALED))
                continue;
            s_way[ny][nx] = s_way[y][x] + 1;
            qx[t] = nx;
            qy[t++] = ny;
        }
    }
}

void GH_FallWays(int x, int y) { Ways(x, y, 1); }
int GH_FallWay(int x, int y) { return OnMap(x, y) ? s_way[y][x] : NOWHERE; }

// Any cell for which fits() is true and that nobody holds; 0 if there is none.
static int Pick(int (*fits)(int x, int y), int *fx, int *fy)
{
    int x, y, n = 0, pass, want = 0;
    for (pass = 0; pass < 2; pass++)
    {
        int k = 0;
        for (y = 1; y < gh_map.h - 1; y++)
            for (x = 1; x < gh_map.w - 1; x++)
            {
                if (s_way[y][x] == NOWHERE || gh_map.c[y][x].door || gh_map.c[y][x].feat != FEAT_NONE || !fits(x, y))
                    continue;
                if (pass && k++ == want)
                {
                    *fx = x;
                    *fy = y;
                    return 1;
                }
                n += !pass;
            }
        if (!n)
            return 0;
        want = GH_Rnd(n);
    }
    return 0;
}

// ---------------------------------------------------------------------------
// The marks

int GH_FallTough(void) { return 100 + MARK_TOUGH * gh_run.marks; }
int GH_FallFierce(void) { return 100 + MARK_FIERCE * gh_run.marks; }

// The moment one is in his hand. Where he got it, for a place that is drawn again.
int GH_FallTouch(mobj_t *relic, int which)
{
    if (relic->gh.wears && gh_run.taken != which + 1)
    {
        // One he had left behind for good, and has met again.
        gh_run.rack[which] = gh_run.lost[which] > 0 ? gh_run.lost[which] : 1;
        gh_run.lost[which] = 0;
        gh_run.when[which] = ++gh_run.found;
        return 1;
    }
    if (relic->gh.wears)
    {
        gh_run.rack[which] = gh_run.takenrank > 0 ? gh_run.takenrank : 1;
        gh_run.when[which] = ++gh_run.found;
        gh_run.taken = gh_run.takenrank = gh_run.thief = 0;
        return 1;
    }
    gh_run.rack[which] += gh_run.rack[which] < 3;
    gh_run.when[which] = ++gh_run.found;
    gh_run.took |= gh_run.place == PLACE_SURFACE ? BARE_LONE : gh_run.place == PLACE_VAULT ? BARE_VAULT
                 : gh_run.place == PLACE_DEEP ? BARE_DEEP : BARE_CAVE;
    gh_run.marks++;
    if (gh_run.marks == MARKS_HUNTED)
        gh_run.hunt = HUNT_FIRST;
    GH_Log(gh_run.marks == 1 ? "This moon has noticed." : gh_run.marks < MARKS_HUNTED ? "They grow stronger."
         : gh_run.marks == MARKS_HUNTED ? "Something is coming for you." : "It is not pleased.");
    return 0;
}

static int s_from;                  // cells from the way in

static int Lurks(int x, int y)
{
    int room = gh_map.c[y][x].room;
    return s_way[y][x] >= s_from && !GH_CellHeld(x, y)
        && (gh_run.place == PLACE_VAULT ? room >= 1 && room <= 6 : room != 5);      // not by the plinths, not in the hall
}

static int InLast(int x, int y) { return gh_map.c[y][x].room == gh_vault_last && !GH_CellHeld(x, y); }

static mobj_t *Bearer(void)
{
    thinker_t *th;
    mobj_t *mo;
    FOR_EACH(mo)
        if (mo->gh.wears && (mo->flags & MF_COUNTKILL) && mo->health > 0)
            return mo;
    return NULL;
}

// The relic is seen on whoever has it.
static mobj_t *Worn(void)
{
    thinker_t *th;
    mobj_t *mo;
    FOR_EACH(mo)
        if (mo->gh.wears == gh_run.taken && !(mo->flags & (MF_COUNTKILL | MF_SPECIAL)))
            return mo;
    return NULL;
}

static void Follow(mobj_t *relic, mobj_t *who)
{
    P_UnsetThingPosition(relic);
    relic->x = who->x;
    relic->y = who->y;
    P_SetThingPosition(relic);
    relic->z = who->z + who->height + 2 * FRACUNIT;
    relic->momx = relic->momy = relic->momz = 0;
}

static void Thief(void)
{
    thinker_t *th;
    mobj_t *mo, *who = NULL;
    int x, y, type = gh_run.thief;
    if (GH_IsKeeper(type))
    {
        FOR_EACH(mo)
            if (GH_IsKeeper(mo->type))
                who = mo;
        if (who)
            who->gh.full = who->health = who->health * 9 / 8;
    }
    else
    {
        if (GH_MonsterInfo(type) == NULL || type == MT_HUNT)
            type = MT_GWRT;
        if (Pick(InLast, &x, &y))
            who = GH_SpawnFoe(x, y, type, 0);
        if (who)
        {
            // What he did to it, too, it has not quite got over: an eighth less from the second time on.
            int again = gh_run.shift > 5 ? 4 : gh_run.shift > 1 ? gh_run.shift - 1 : 0, n = who->info->spawnhealth * THIEF_TOUGH / 100 * (8 - again) / 8;
            who->gh.full = who->health = n < THIEF_LEAST ? THIEF_LEAST : n;
        }
    }
    if (who == NULL)
        return;
    who->gh.wears = gh_run.taken;
    mo = P_SpawnMobj(who->x, who->y, who->z + who->height, GH_TypeOf(GH_RELICS + gh_run.taken - 1));
    mo->flags = (mo->flags & ~MF_SPECIAL) | MF_NOGRAVITY;
    mo->gh.wears = gh_run.taken;
    Follow(mo, who);
}

static void Prints(int x0, int y0, int x1, int y1, int first, int last);

// What depends on how he comes, not on what was built.
static void Stock(void)
{
    const gh_moon_t *m = &gh_moons[gh_run.look];
    int i, x, y;
    Ways(gh_map.startx, gh_map.starty, 1);
    s_from = 12;
    for (i = 0; i < gh_run.marks && i < 4; i++)
    {
        int type = GH_TypeOf(m->packs[i + 1 > 3 ? 3 : i + 1].lead);
        if (type >= 0 && Pick(Lurks, &x, &y))
            GH_SpawnFoe(x, y, type, 0);
    }
    if (gh_run.place == PLACE_VAULT && (gh_run.shift || GH_LastMoon()))
    {
        // The last one has more in it, at full speed. What he did to the keeper it has not quite got over: an eighth less for every
        // time he fell on this moon, half at the least.
        thinker_t *th;
        mobj_t *mo;
        FOR_EACH(mo)
            if (GH_IsKeeper(mo->type))
                mo->gh.full = mo->health = mo->info->spawnhealth * (GH_LastMoon() && GH_Live() ? GH_LAST_HEALTH : 100) / 100 * (8 - (gh_run.shift > 4 ? 4 : gh_run.shift)) / 8;
    }
    if (gh_run.place == PLACE_VAULT && gh_run.taken)
    {
        mobj_t *who;
        Thief();
        who = Bearer();
        if (who)
            Prints(gh_map.startx, gh_map.starty, GH_CellOf(who->x, 0), GH_CellOf(who->y, 1), 200, 0);
    }
}

void GH_FallArrive(int fresh)
{
    if (GH_MODE() != MODE_REACH || gh_run.place == PLACE_SHIP || gh_run.place == PLACE_EXIT)
        return;
    if (gh_run.place == PLACE_VAULT)
        gh_run.wake = WAKE_VAULT;
    if (fresh && gh_run.place != PLACE_SURFACE)
        Stock();
    if (gh_run.marks >= MARKS_HUNTED)
        gh_run.hunt = HUNT_FIRST;
}

// Nothing that hunts him stays behind in a place he has left.
void GH_FallDepart(void)
{
    thinker_t *th, *next;
    for (th = thinkercap.next; th != &thinkercap; th = next)
    {
        next = th->next;
        if (th->function.acp1 == (actionf_p1)P_MobjThinker && ((mobj_t *)th)->type == MT_HUNT)
            P_RemoveMobj((mobj_t *)th);
    }
}

// ---------------------------------------------------------------------------
// The hunter

static int Near(int x, int y)
{
    mobj_t *mo = Pl()->mo;
    fixed_t cx = GH_CellCentreOf(x, 0), cy = GH_CellCentreOf(y, 1), z = gh_map.c[y][x].floor * FRACUNIT;
    static mobj_t eye;
    if (s_way[y][x] < 6 || s_way[y][x] > 13 || GH_CellHeld(x, y))
        return 0;
    // Where he doesn't see it come.
    eye.x = cx;
    eye.y = cy;
    eye.z = z;
    eye.height = 56 * FRACUNIT;
    eye.subsector = R_PointInSubsector(cx, cy);
    return !P_CheckSight(mo, &eye);
}

static int Anywhere(int x, int y) { return s_way[y][x] >= 8 && s_way[y][x] <= 13 && !GH_CellHeld(x, y); }

static void Hunt(void)
{
    thinker_t *th;
    mobj_t *mo;
    int x, y;
    if (gh_run.place == PLACE_EXIT || gh_run.hunt <= 0 || gh_run.marks < MARKS_HUNTED || --gh_run.hunt > 0)
        return;
    FOR_EACH(mo)
        if (mo->type == MT_HUNT && mo->health > 0)
            return;
    Ways(GH_CellOf(Pl()->mo->x, 0), GH_CellOf(Pl()->mo->y, 1), 1);
    if (!Pick(Near, &x, &y) && !Pick(Anywhere, &x, &y))
    {
        gh_run.hunt = 4;
        return;
    }
    mo = GH_SpawnFoe(x, y, MT_HUNT, 1);
    if (mo == NULL)
    {
        gh_run.hunt = 2;
        return;
    }
    S_StartSound(NULL, sfx_hunted);
    GH_Notice("You are hunted", "It has your scent.");
}

void GH_FallTurn(void)
{
    if (GH_MODE() == MODE_REACH && Pl()->health > 0)
        Hunt();
    GH_DawnTurn();
}

void GH_FallTic(void)
{
    mobj_t *relic, *who;
    if (gh_run.chill > 0)
        gh_run.chill--;
    GH_DawnTic();
    if (!gh_run.taken || gh_run.place != PLACE_VAULT || (relic = Worn()) == NULL)
        return;
    who = Bearer();
    if (who)
        Follow(relic, who);
}

// ---------------------------------------------------------------------------
// Fights

// What was his works for whoever wears it.
int GH_FallHarm(mobj_t *source, int damage)
{
    if (!source || !source->gh.wears || damage <= 0)
        return damage;
    switch ((source->gh.wears - 1) % 3 + 1)
    {
        case EL_FIRE: return damage * 3 / 2;
        case EL_FROST:
            if (GH_Live())
                gh_run.chill = 2 * TICRATE;
            return damage * 5 / 4;
        default:
            source->health += damage * 2;
            if (source->health > GH_FullOf(source))
                source->health = GH_FullOf(source);
            return damage;
    }
}

static int s_by;                // who struck the blow that is killing him
void GH_FallBy(mobj_t *source) { s_by = source && !source->player ? (int)source->type + 1 : 0; }

static void Drop(mobj_t *t, int type)
{
    int cx = GH_CellOf(t->x, 0), cy = GH_CellOf(t->y, 1);
    if (cx < 0 || cy < 0 || cx >= gh_map.w || cy >= gh_map.h || gh_map.c[cy][cx].feat != FEAT_NONE)
        return;
    P_SpawnMobj(t->x, t->y, ONFLOORZ, type)->flags |= MF_DROPPED;
}

void GH_FallKill(mobj_t *t)
{
    static const struct { short type, odds; } finds[] = {
        { MT_MISC11, 34 }, { MT_MISC0, 18 }, { MT_INV, 14 }, { MT_INS, 14 }, { MT_MISC1, 8 }, { MT_MISC12, 12 },
    };
    if (GH_MODE() != MODE_REACH)
        return;
    if (t->type == MT_HUNT)
    {
        gh_run.hunt = HUNT_AGAIN;
        GH_Log("It will be back.");
        return;
    }
    if (t->gh.wears)
    {
        mobj_t *relic = Worn();
        if (relic)
        {
            relic->flags = (relic->flags | MF_SPECIAL) & ~MF_NOGRAVITY;
            relic->momz = 4 * FRACUNIT;
        }
        t->gh.wears = 0;
        GH_Notice(Name(gh_run.taken - 1), "Take back what is yours.");
        return;
    }
    if (gh_run.marks && GH_Rnd(100) < gh_run.marks * MARK_FINDS)
    {
        int n = GH_Rnd(100), i;
        for (i = 0; n >= finds[i].odds; i++)
            n -= finds[i].odds;
        Drop(t, finds[i].type);
    }
}

// ---------------------------------------------------------------------------
// Boot prints: along the way from one cell to another, the first so many of them and the
// last so many.

static void Prints(int x0, int y0, int x1, int y1, int first, int last)
{
    static fixed_t px[GH_MAP_MAX * GH_MAP_MAX], py[GH_MAP_MAX * GH_MAP_MAX];
    int n = 0, i, pass, all = 0, k = 0;
    Ways(x1, y1, 0);
    if (!OnMap(x0, y0) || s_way[y0][x0] == NOWHERE)
        return;
    for (;;)
    {
        int d, best = -1;
        px[n] = GH_CellCentreOf(x0, 0);
        py[n++] = GH_CellCentreOf(y0, 1);
        if (s_way[y0][x0] == 0)
            break;
        for (d = 0; d < 4; d++)                 // straight on, if that is as good
        {
            int e = n > 1 ? (d + (px[n - 1] < px[n - 2] ? 1 : py[n - 1] > py[n - 2] ? 2 : py[n - 1] < py[n - 2] ? 3 : 0)) & 3 : d;
            if (OnMap(x0 + s_dx[e], y0 + s_dy[e]) && s_way[y0 + s_dy[e]][x0 + s_dx[e]] < s_way[y0][x0] && best < 0)
                best = e;
        }
        if (best < 0)
            return;
        x0 += s_dx[best];
        y0 += s_dy[best];
    }
    for (pass = 0; pass < 2; pass++)            // nobody walks in right angles
        for (i = 1; i + 1 < n; i++)
        {
            px[i] = px[i - 1] / 4 + px[i] / 2 + px[i + 1] / 4;
            py[i] = py[i - 1] / 4 + py[i] / 2 + py[i + 1] / 4;
        }
    for (pass = 0; pass < 2; pass++)            // count them, then set them
    {
        fixed_t gone = 0;
        k = 0;
        for (i = 0; i + 1 < n; i++)
        {
            fixed_t dx = px[i + 1] - px[i], dy = py[i + 1] - py[i], len = P_AproxDistance(dx, dy);
            angle_t an = (R_PointToAngle2(0, 0, dx, dy) + (k & 1 ? ANG90 : ANG270)) >> ANGLETOFINESHIFT;
            if (len <= 0)
                continue;
            while (gone < len)
            {
                fixed_t part = FixedDiv(gone, len);
                an = (R_PointToAngle2(0, 0, dx, dy) + (k & 1 ? ANG90 : ANG270)) >> ANGLETOFINESHIFT;
                if (pass && (k < first || k >= all - last))
                {
                    mobj_t *mo = P_SpawnMobj(px[i] + FixedMul(dx, part) + 5 * finecosine[an], py[i] + FixedMul(dy, part) + 5 * finesine[an], ONFLOORZ, MT_PRINT);
                    if (k & 1)
                        P_SetMobjState(mo, S_PRINTR);
                }
                k++;
                gone += PRINT_STEP * FRACUNIT;
            }
            gone -= len;
        }
        all = k;
    }
}

// ---------------------------------------------------------------------------
// Dying

static int s_fellx, s_felly;    // the cell, on the surface; 0: elsewhere

static void Alive(void)
{
    player_t *p = Pl();
    p->playerstate = PST_LIVE;
    p->health = gh_run.maxhp;
    p->damagecount = p->bonuscount = 0;
    p->attacker = NULL;
    if (p->mo)
        p->mo->health = p->health;
}

static int Newest(void)
{
    int i, best = -1;
    for (i = 0; i < 3 * NUM_RL; i++)
        if (gh_run.rack[i] && (best < 0 || gh_run.when[i] >= gh_run.when[best]))
            best = i;
    return best;
}

static void Unwear(int which)
{
    int row = which / 3, i;
    if (gh_run.relic[row] != which % 3 + 1)
        return;
    GH_RelicWear(row, EL_NONE);
    for (i = 0; i < 3; i++)             // another of the same kind takes its place
        if (gh_run.rack[row * 3 + i] && (!gh_run.relic[row] || gh_run.rack[row * 3 + i] > gh_run.rank[row] + 1))
            GH_RelicWear(row, i + 1);
}

// Under the beacon: all but what he learned is as it was when he landed.
static void Below(void)
{
    const gh_had_t *h = &gh_run.had;
    player_t *p = Pl();
    int i;
    for (i = 0; i < 3 * NUM_RL; i++)
        if (gh_run.rack[i] > h->rack[i] && gh_run.lost[i] < gh_run.rack[i])
            gh_run.lost[i] = gh_run.rack[i];
    if (gh_run.taken && !h->rack[gh_run.taken - 1])
        gh_run.taken = gh_run.takenrank = 0;
    for (i = 0; i < 3 * NUM_RL && h->known; i++)
        gh_run.rack[i] = gh_run.taken == i + 1 ? 0 : h->rack[i];
    if (h->known)
    {
        memcpy(gh_run.relic, h->relic, sizeof(gh_run.relic));
        memcpy(gh_run.rank, h->rank, sizeof(gh_run.rank));
        if (gh_run.taken)
            Unwear(gh_run.taken - 1);
        memcpy(gh_run.when, h->when, sizeof(gh_run.when));
        memcpy(gh_run.mod, h->mod, sizeof(gh_run.mod));
        memcpy(gh_run.bag, h->bag, sizeof(gh_run.bag));
        for (i = 0; i < NUMWEAPONS; i++)
            p->weaponowned[i] = i == wp_fist || (h->arms >> i & 1);
        for (i = 0; i < NUMAMMO; i++)
            p->ammo[i] = h->ammo[i];
        p->armorpoints = h->armor;
        p->armortype = h->armortype;
        if (!p->weaponowned[p->readyweapon])
            for (i = 0; i < NUMWEAPONS; i++)
                if (p->weaponowned[i])
                    p->readyweapon = i;
        p->pendingweapon = wp_nochange;
    }
}

int GH_Fall(void)
{
    player_t *p = Pl();
    int i, few, was = gh_run.place;
    if (GH_MODE() != MODE_REACH || was == PLACE_SHIP)
        return 0;
    if (GH_Dawn())
    {
        GH_DawnFalls();
        return 1;
    }
    if (gh_run.dawn)
        gh_run.dawn = DAWN_PAST;
    gh_run.deaths++;
    gh_run.stole = 0;
    gh_run.chill = 0;
    memset(gh_run.fx, 0, sizeof(gh_run.fx));
    Alive();
    if (was == PLACE_DEEP)
    {
        gh_run.fell = FELL_BELOW;
        Below();
        GH_UiOpen(UI_DEAD);
        if (gh_run.moon >= GH_GAME_MOONS - 1)
        {
            GH_FallLeave();
            gh_run.over = 2;            // its light burns all the same
            GH_SaveDelete();
            return 1;
        }
        GH_LeaveMoon();
        gh_run.falls++;                 // after it: the station has something to say about this
        return 1;
    }
    gh_run.fell = was == PLACE_SURFACE ? FELL_OPEN : FELL_UNDER;
    i = gh_run.taken ? -1 : Newest();
    if (i >= 0)
    {
        gh_run.taken = i + 1;
        gh_run.takenrank = gh_run.rack[i];
        gh_run.thief = s_by ? s_by - 1 : MT_GWRT;
        gh_run.rack[i] = 0;
        gh_run.stole = i + 1;
        Unwear(i);
    }
    // The surface stands as it is, and so does a cave he had been through.
    s_fellx = was == PLACE_SURFACE ? GH_CellOf(p->mo->x, 0) : 0;
    s_felly = was == PLACE_SURFACE ? GH_CellOf(p->mo->y, 1) : 0;
    GH_FallDepart();
    gh_run.shift++;
    gh_run.lit = 0;
    gh_run.bare |= gh_run.took & BARE_VAULT;
    GH_DropWorld(PLACE_VAULT);
    gh_run.met = 0;
    if (was != PLACE_VAULT)
        GH_KeepWorld(was);
    i = gh_run.look == MOON_OCHRE ? PLACE_CRATER_CAVE : PLACE_MOON_CAVE;
    if (!(gh_run.opened >> i & 1))
    {
        gh_run.dug = gh_run.shift;
        gh_run.bare |= gh_run.took & BARE_CAVE;
        GH_DropWorld(i);
    }
    if (gh_run.wake != WAKE_VAULT)
        gh_run.wake = gh_run.opened ? WAKE_HATCH : WAKE_PAD;
    // Enough to begin again with, and more of it where they take more.
    few = gh_run.moon > 2 ? 2 : 4;
    for (i = 0; i < NUMWEAPONS; i++)
        if (p->weaponowned[i] && weaponinfo[i].ammo != am_noammo && p->ammo[weaponinfo[i].ammo] < p->maxammo[weaponinfo[i].ammo] / few)
            p->ammo[weaponinfo[i].ammo] = p->maxammo[weaponinfo[i].ammo] / few;
    if (!gh_run.bag[IT_MEDKIT] && !gh_run.bag[IT_STIM])
        gh_run.bag[IT_STIM] = 1;
    GH_Wake();
    return 1;
}

void GH_FallPrints(int x, int y) { Prints(x, y, gh_map.gates[3].ax, gh_map.gates[3].ay, PRINTS, PRINTS_END); }

void GH_FallWoken(void)
{
    thinker_t *th, *next;
    const gh_gate_t *mouth = &gh_map.gates[0], *vault = &gh_map.gates[3];
    for (th = thinkercap.next; th != &thinkercap; th = next)        // older ones have blown away
    {
        next = th->next;
        if (th->function.acp1 == (actionf_p1)P_MobjThinker && ((mobj_t *)th)->type == MT_PRINT)
            P_RemoveMobj((mobj_t *)th);
    }
    // Nobody stands over him, and those further off have lost him.
    for (th = thinkercap.next; th != &thinkercap; th = next)
    {
        mobj_t *mo = (mobj_t *)th;
        next = th->next;
        if (th->function.acp1 != (actionf_p1)P_MobjThinker || !(mo->flags & MF_COUNTKILL) || mo->health <= 0)
            continue;
        if (P_AproxDistance(mo->x - Pl()->mo->x, mo->y - Pl()->mo->y) < CLEAR_ROUND * 64 * FRACUNIT)
            P_RemoveMobj(mo);
        else
        {
            mo->target = NULL;
            P_SetMobjState(mo, mo->info->spawnstate);
        }
    }
    if (s_fellx)
        Prints(s_fellx, s_felly, vault->ax, vault->ay, PRINTS, PRINTS_END);
    else if (gh_run.wake == WAKE_PAD)
        Prints(mouth->ax, mouth->ay, vault->ax, vault->ay, PRINTS, PRINTS_END);
    s_fellx = s_felly = 0;
    GH_Notice("", "");
    if (gh_run.taken)
        GH_Log("The %s is in the vault.", Inside(gh_run.taken - 1));
    GH_SaveNow();
    GH_UiOpen(UI_DEAD);
}

const char *GH_FellLine(int n)
{
    static char line[80];
    const gh_monster_t *m = GH_MonsterInfo(gh_run.thief);
    if (GH_MODE() != MODE_REACH)
        return NULL;
    if (gh_run.dawn == DAWN_WOKEN)
        return GH_DawnLine(n);
    if (gh_run.fell == FELL_BELOW)
        return n == 0 ? "Everything you found on this moon is gone." : NULL;
    if (gh_run.stole)
    {
        snprintf(line, sizeof(line), "The %s took your %s.", m && gh_run.thief != MT_HUNT ? m->name : "wraith", Inside(gh_run.stole - 1));
        return n == 0 ? line : n == 1 ? "It waits in the vault, wearing it." : NULL;
    }
    if (gh_run.taken)
    {
        snprintf(line, sizeof(line), "Your %s still waits in the vault.", Inside(gh_run.taken - 1));
        return n == 0 ? line : NULL;
    }
    return n == 0 ? "What lies ahead has moved." : NULL;
}
