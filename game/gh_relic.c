// Gridhollow relics: what is worn changes what striking, killing, being hit and moving do.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// How it works
// - Three relics stand at the end of a cave. The player walks into one; the others
//   crumble and the way out opens. What it does is written up when he stands before it.
// - The three that are made so far all answer to how the player moves, and each wants
//   something else of him:
//     fire   every stretch he covers is left burning for a few seconds (MT_FIRE2)
//     frost  standing still readies a heavy shot, which freezes what it hits
//     blood  at a run he goes through things: they are thrown back and hurt, and what
//            hits him meanwhile does half the harm
// - Everything is worked out from where the player was a tic ago, so both paces share it.
// - Finding a relic again makes it stronger, up to three times (gh_run.rank).

#include "gh_relic.h"
#include "gh_gen.h"
#include "gh_live.h"
#include "gh_monster.h"
#include "gh_place.h"
#include "gh_rpg.h"
#include "gh_turn.h"
#include "gh_ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

// Fire.
#define TRAIL_GAP    44             // units between two fires
#define TRAIL_LIFE   (6 * TICRATE)  // how long each burns
#define TRAIL_REACH  36             // from its middle to the edge of what it burns
#define TRAIL_BITE   9              // tics between two burns of the same creature
// Frost.
#define FROST_FULL   32             // tics standing still for the heavy shot
#define FROST_HOLD   3              // seconds (or turns) it freezes what it hits
#define FROST_REACH  88             // and how far round that the cold goes
// Blood.
#define RAM_SPEED    (9 * FRACUNIT / 2)     // a full push is 6.7 units a tic
#define RAM_AGAIN    24             // tics until the same creature can be rammed again

static const struct { const char *name, *help; } s_relics[NUM_RL][3] = {
    [RL_MOVE] = {
        { "Cinder lamp", "Fire follows your steps. Lead them through it." },
        { "Still eye", "Stand still, and your next shot hits hard and freezes." },
        { "Horned skull", "Run into them. They break, you don't." },
    },
};

const char *GH_RelicName(int row, int el) { return s_relics[row][el - 1].name; }
const char *GH_RelicHelp(int row, int el) { return s_relics[row][el - 1].help; }

static int s_harm;              // for the tests: what relics alone have done

static player_t *Pl(void) { return &players[consoleplayer]; }
static int Worn(int row, int el) { return gh_run.relic[row] == el ? 1 + gh_run.rank[row] : 0; }

#define FOR_EACH(mo) \
    for (th = thinkercap.next; th != &thinkercap; th = th->next) \
        if (th->function.acp1 == (actionf_p1)P_MobjThinker && (mo = (mobj_t *)th))

// ---------------------------------------------------------------------------
// The choice

static int WhichRelic(mobj_t *mo, int *row, int *el)
{
    int n = mo->info->doomednum - GH_RELICS;
    if (n < 0 || n >= 3 * NUM_RL || !(mo->flags & MF_SPECIAL))
        return 0;
    *row = n / 3;
    *el = 1 + n % 3;
    return 1;
}

void GH_RelicWear(int row, int el)
{
    gh_run.relic[row] = el;
    gh_run.rank[row] = el ? gh_run.rack[row * 3 + el - 1] - 1 : 0;
    gh_run.still = 0;
}

int GH_RelicTouch(mobj_t *relic)
{
    thinker_t *th;
    mobj_t *mo;
    int row, el, r, e, *own;
    char name[32];
    if (!WhichRelic(relic, &row, &el))
        return 0;
    own = &gh_run.rack[row * 3 + el - 1];       // 0, or how often he has found it
    *own += *own < 3;
    GH_RelicWear(row, el);
    gh_run.still = 0;
    gh_run.lastx = gh_run.markx = Pl()->mo->x;
    gh_run.lasty = gh_run.marky = Pl()->mo->y;
    snprintf(name, sizeof(name), "%s", GH_RelicName(row, el));
    name[0] |= 32;                      // no capital inside a sentence
    GH_Log(*own > 1 ? "You take the %s. It wakes the one you had." : "You take the %s. The other two crumble.", name);
    GH_Notice(GH_RelicName(row, el), *own > 1 ? "Stronger than it was." : GH_RelicHelp(row, el));
    S_StartSound(NULL, sfx_relic);
    FOR_EACH(mo)
        if (mo != relic && WhichRelic(mo, &r, &e))
        {
            mo->flags &= ~MF_SPECIAL;
            P_SetMobjState(mo, S_CRUMBLE1);
        }
    GH_OpenSeals();
    return 1;
}

int GH_RelicAhead(int *row, int *el)
{
    mobj_t *pmo = Pl()->mo, *mo;
    thinker_t *th;
    fixed_t best = 176 * FRACUNIT;
    int r, e, found = 0;
    FOR_EACH(mo)
    {
        fixed_t d;
        angle_t off;
        if (!WhichRelic(mo, &r, &e))
            continue;
        d = P_AproxDistance(mo->x - pmo->x, mo->y - pmo->y);
        off = R_PointToAngle2(pmo->x, pmo->y, mo->x, mo->y) - pmo->angle;
        if (d >= best || (off > ANG45 && off < -ANG45) || !P_CheckSight(pmo, mo))
            continue;
        best = d;
        *row = r;
        *el = e;
        found = 1;
    }
    return found;
}

// ---------------------------------------------------------------------------
// Fire: a trail

static int Touches(mobj_t *a, mobj_t *b, int reach)
{
    fixed_t r = b->radius + reach * FRACUNIT;
    return abs(a->x - b->x) < r && abs(a->y - b->y) < r
        && b->z < a->z + 56 * FRACUNIT && b->z + b->height > a->z;
}

static int Foe(mobj_t *mo)
{
    return mo->health > 0 && (mo->flags & MF_SHOOTABLE) && GH_MonsterInfo(mo->type) != NULL;
}

// Every fourth tic of a fire on the ground.
void A_GhTrail(mobj_t *fire)
{
    thinker_t *th;
    mobj_t *mo;
    fire->movecount += 4;
    if (fire->movecount >= TRAIL_LIFE)
    {
        P_SetMobjState(fire, S_FIRE2_OUT1);
        return;
    }
    FOR_EACH(mo)
        if (Foe(mo) && leveltime >= mo->gh.again && Touches(fire, mo, TRAIL_REACH))
        {
            int dmg = GH_Dice(1, 6) + 1 + 2 * gh_run.rank[RL_MOVE] + gh_run.level / 3;
            mo->gh.again = leveltime + (GH_Live() ? TRAIL_BITE : 5);
            s_harm += dmg < mo->health ? dmg : mo->health;
            GH_Scorch(mo, dmg, 3);
        }
}

// What the lamp has set alight carries the fire along, for all to see.
static void Flames(void)
{
    thinker_t *th;
    mobj_t *mo, *fire;
    if (leveltime % 7)
        return;
    FOR_EACH(mo)
        if (Foe(mo) && mo->gh.burn > 0)
        {
            int k = (leveltime / 7 + (mo->x >> 20)) & 3;
            fire = P_SpawnMobj(mo->x + ((k & 1) * 16 - 8) * FRACUNIT, mo->y + ((k & 2) * 8 - 8) * FRACUNIT,
                               mo->z + mo->height * (1 + k) / 6, MT_FIRE2);
            P_SetMobjState(fire, S_FIRE2_BODY1 + 2 * (k & 1));
        }
}

static void Trail(mobj_t *pmo)
{
    fixed_t dx = pmo->x - gh_run.markx, dy = pmo->y - gh_run.marky, d = P_AproxDistance(dx, dy);
    mobj_t *fire;
    if (d < TRAIL_GAP * FRACUNIT)
        return;
    if (d < 4 * TRAIL_GAP * FRACUNIT)       // further than that he was carried, not walking
    {
        fire = P_SpawnMobj(gh_run.markx, gh_run.marky, ONFLOORZ, MT_FIRE2);
        fire->target = pmo;
        fire->tics += GH_Rnd(3);            // so they don't all flicker as one
    }
    gh_run.markx = pmo->x;
    gh_run.marky = pmo->y;
}

// ---------------------------------------------------------------------------
// Frost: the heavy shot

static int s_heavy;             // the attack going off: 0 a plain one, 2 heavy, 1 heavy and has struck
unsigned char *gh_frost;

int GH_RelicCharge(void)
{
    int n = gh_run.still * 100 / FROST_FULL;
    return !Worn(RL_MOVE, EL_FROST) ? -1 : n > 100 ? 100 : n;
}

void GH_RelicShot(void)
{
    s_heavy = GH_RelicCharge() >= 100 ? 2 : 0;
    gh_run.still = 0;
    if (s_heavy)
        S_StartSound(Pl()->mo, sfx_heavy);
}

void GH_RelicMissile(mobj_t *shot, int first)
{
    shot->gh.heavy = s_heavy ? 1 + (first != 0) : 0;
}

int GH_RelicHit(mobj_t *t, mobj_t *inflictor, mobj_t *source, int damage)
{
    int *heavy = inflictor == source ? &s_heavy : inflictor ? &inflictor->gh.heavy : NULL;
    if (heavy == NULL || !*heavy || !source || !source->player || !Foe(t))
        return damage;
    if (*heavy == 2)
    {
        int more = GH_Dice(8, 8) * (2 + gh_run.rank[RL_MOVE]) / 2;
        thinker_t *th;
        mobj_t *mo;
        s_harm += damage + more < t->health ? more : t->health > damage ? t->health - damage : 0;
        damage += more;
        *heavy = 1;
        FOR_EACH(mo)
            if (mo != t && Foe(mo) && Touches(t, mo, FROST_REACH) && mo->gh.frozen < FROST_HOLD - 1)
                mo->gh.frozen = FROST_HOLD - 1;
        S_StartSound(t, sfx_freeze);
    }
    if (t->gh.frozen < FROST_HOLD)
        t->gh.frozen = FROST_HOLD;
    return damage;
}

// ---------------------------------------------------------------------------
// Blood: ramming

static void Ram(mobj_t *pmo, mobj_t *t, angle_t way, int damage)
{
    way >>= ANGLETOFINESHIFT;
    t->gh.again = leveltime + RAM_AGAIN;
    S_StartSound(pmo, sfx_ram);
    P_SpawnBlood(t->x, t->y, t->z + t->height / 2, damage);
    GH_Noise(6);
    if (GH_Live())
        Pl()->deltaviewheight = -2 * FRACUNIT;     // felt, not only seen
    s_harm += damage < t->health ? damage : t->health;
    GH_Scorch(t, damage, 0);                    // a shield is no help
    if (t->health <= 0)
        return;
    if (GH_Live())
    {
        int push = t->info->spawnhealth >= 200 ? 3 : t->info->spawnhealth >= 60 ? 8 : 14;
        t->momx = FixedMul(push * FRACUNIT, finecosine[way]);
        t->momy = FixedMul(push * FRACUNIT, finesine[way]);
    }
    if (t->info->painstate)
        P_SetMobjState(t, t->info->painstate);
}

static int RamDamage(void)
{
    return (GH_Dice(4, 6) + 2 * gh_run.might) * (2 + gh_run.rank[RL_MOVE]) / 2;
}

static void Charge(mobj_t *pmo, fixed_t dx, fixed_t dy)
{
    thinker_t *th;
    mobj_t *mo;
    angle_t way = R_PointToAngle2(0, 0, dx, dy);
    if (P_AproxDistance(dx, dy) < RAM_SPEED)
        return;
    FOR_EACH(mo)
    {
        angle_t off;
        if (!Foe(mo) || leveltime < mo->gh.again || !Touches(pmo, mo, 16 + 12))
            continue;
        off = R_PointToAngle2(pmo->x, pmo->y, mo->x, mo->y) - way;
        if (off > ANG45 + ANG45 / 2 && off < -(ANG45 + ANG45 / 2))
            continue;
        Ram(pmo, mo, way, RamDamage());
    }
}

// At a run, what would hurt him glances off by half.
int GH_RelicGuards(void)
{
    return Worn(RL_MOVE, EL_BLOOD) && GH_Live() && P_AproxDistance(Pl()->mo->momx, Pl()->mo->momy) >= RAM_SPEED;
}

int GH_RelicBump(int dx, int dy)
{
    mobj_t *pmo = Pl()->mo, *mo;
    thinker_t *th;
    if (!Worn(RL_MOVE, EL_BLOOD))
        return 0;
    FOR_EACH(mo)
        if (Foe(mo) && GH_CellOf(mo->x, 0) == GH_CellOf(pmo->x + dx, 0) && GH_CellOf(mo->y, 1) == GH_CellOf(pmo->y + dy, 1))
        {
            Ram(pmo, mo, R_PointToAngle2(0, 0, dx, dy), RamDamage());
            return 1;
        }
    return 0;
}

// ---------------------------------------------------------------------------

void GH_RelicTic(void)
{
    mobj_t *pmo = Pl()->mo;
    fixed_t dx = pmo->x - gh_run.lastx, dy = pmo->y - gh_run.lasty;
    int was = GH_RelicCharge();

    gh_run.lastx = pmo->x;
    gh_run.lasty = pmo->y;
    if (!gh_run.relic[RL_MOVE] || pmo->health <= 0)
        return;
    if (Worn(RL_MOVE, EL_FIRE))
    {
        Trail(pmo);
        Flames();
    }
    if (Worn(RL_MOVE, EL_BLOOD) && GH_Live())
        Charge(pmo, dx, dy);
    if (abs(dx) > FRACUNIT / 2 || abs(dy) > FRACUNIT / 2)
        gh_run.still = 0;
    else if (gh_run.still < FROST_FULL)
        gh_run.still += GH_Live() ? 1 : 3;
    if (was >= 0 && was < 100 && GH_RelicCharge() >= 100)
        S_StartSound(NULL, sfx_ready);
}

int GH_RelicDebug(int what)
{
    return what == 0 ? gh_run.relic[RL_MOVE] : what == 1 ? GH_RelicCharge() : what == 2 ? gh_run.place : s_harm;
}

// The palette as ice shows it: by brightness, pulled towards a pale blue.
void GH_RelicInit(void)
{
    const byte *pal = W_CacheLumpName("PLAYPAL", PU_STATIC);
    int i, k;
    if (gh_frost)
        return;
    gh_frost = malloc(256);
    for (i = 0; i < 256; i++)
    {
        int l = (pal[i * 3] * 5 + pal[i * 3 + 1] * 8 + pal[i * 3 + 2] * 3) / 16, best = 0, near = 1 << 30;
        int r = l * 5 / 8 + 14, g = l * 7 / 8 + 26, b = l + 56;
        if (b > 255) b = 255;
        for (k = 0; k < 256; k++)
        {
            int x = pal[k * 3] - r, y = pal[k * 3 + 1] - g, z = pal[k * 3 + 2] - b, d = 3 * x * x + 4 * y * y + 2 * z * z;
            if (d < near) { near = d; best = k; }
        }
        gh_frost[i] = best;
    }
}
