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
// - One is worn for each of four moments, so there are twelve: fire, frost or blood
//   for when he strikes, when he kills, when he is hit, and for how he moves.
//     strike  sets alight / slows, then freezes / gives back part of the harm as health
//     kill    what burns bursts, what doesn't lights the rest / what is frozen flies
//             apart, what isn't chills the rest / supplies, always
//     hurt    who did it burns / all close by freeze / he hits harder for a while
//     move    leaves a trail of fire / standing still readies a heavy shot / rams
// - They feed each other through three things a creature can be: burning, chilled (half
//   speed) and frozen. Any of them can come from any relic, or from the wand.
// - What a relic does grows with the weapon in the hand (GH_HandHarm) and with Lore, so
//   it is worth as much beside a crossbow as beside a pistol. See Harm.
// - Everything is worked out from where the player was a tic ago, so both paces share it.
// - Finding a relic again makes it stronger, up to three times (gh_run.rank).

#include "gh_relic.h"
#include "gh_arms.h"
#include "gh_fall.h"
#include "gh_keeper.h"
#include "gh_gen.h"
#include "gh_live.h"
#include "gh_monster.h"
#include "gh_moon.h"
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
    [RL_STRIKE] = {
        { "Furnace mask", "Your attacks set them alight." },
        { "Winter star", "Your attacks slow them, then freeze them." },
        { "Red chalice", "Part of every wound you give comes back as health." },
    },
    [RL_KILL] = {
        { "Black candle", "What dies burning explodes. Every kill spreads fire." },
        { "Glass skull", "What dies frozen shatters. Every kill spreads cold." },
        { "Grave bag", "Everything you kill leaves you supplies." },
    },
    [RL_HURT] = {
        { "Coal shield", "Whoever hits you burns for it." },
        { "Hoar plate", "A hit on you freezes all who stand close." },
        { "Book of grudges", "For a while after a hit, you hit harder." },
    },
    [RL_MOVE] = {
        { "Cinder lamp", "Fire follows your steps. Lead them through it." },
        { "Still eye", "Stand still, and your next shot hits hard and freezes." },
        { "Horned skull", "Run into them. They break, you don't." },
    },
};

const char *GH_RelicName(int row, int el) { return s_relics[row][el - 1].name; }
const char *GH_RelicHelp(int row, int el) { return s_relics[row][el - 1].help; }
const char *GH_RelicWhen(int row)
{
    static const char *const when[NUM_RL] = { "When you strike", "When you kill", "When you are hit", "As you move" };
    return when[row];
}

static int s_harm;              // for the tests: what relics alone have done

static player_t *Pl(void) { return &players[consoleplayer]; }
static int Worn(int row, int el) { return gh_run.relic[row] == el ? 1 + gh_run.rank[row] : 0; }

// How strong a relic is, in percent: found again it grows by half, twice over.
static int Strong(int row) { return (2 + gh_run.rank[row]) * 50; }

// The harm of a relic: something of its own, and a share of what the weapon in his hand
// would do in so many tics.
static int Harm(int row, int own, int tics, int percent)
{
    int n = (own * 100 + GH_HandHarm(tics) * percent) * Strong(row) / 100 * GH_Skilled(SK_LORE) / 100;
    return 1 + n * (75 + GH_Rnd(51)) / 10000;
}

void GH_RelicTook(mobj_t *t, int damage) { s_harm += damage < t->health ? damage : t->health; }

static int Big(mobj_t *t) { return GH_FullOf(t) >= 150; }

void A_GhSeek(mobj_t *mo);      // gh_rpg.c

#define FOR_EACH(mo) \
    for (th = thinkercap.next; th != &thinkercap; th = th->next) \
        if (th->function.acp1 == (actionf_p1)P_MobjThinker && (mo = (mobj_t *)th))

// ---------------------------------------------------------------------------
// The choice

// The first cave has the relics for moving. After it, the two moons on the chart each
// offer a row he has nothing in yet; when he has something in all four, relics of his to
// find again beside one that is new.
int GH_RelicOffer(int which)
{
    int rows[NUM_RL], n = 0, i, at[3], order[NUM_RL] = { RL_STRIKE, RL_KILL, RL_HURT, RL_MOVE };
    unsigned int r = gh_run.seed * 2654435769u ^ (unsigned)(gh_run.moon * 2 + which + 1) * 40503u;
    for (i = 0; i < NUM_RL; i++)
        if (!gh_run.rack[order[i] * 3] && !gh_run.rack[order[i] * 3 + 1] && !gh_run.rack[order[i] * 3 + 2])
            rows[n++] = order[i];
    if (n > 0)
    {
        int row = rows[which < n ? which : 0];
        return (row * 3 + 1) | (row * 3 + 2) << 4 | (row * 3 + 3) << 8;
    }
    for (i = NUM_RL - 1; i > 0; i--)
    {
        int j, t = order[i];
        r = r * 1664525u + 1013904223u;
        j = (r >> 12) % (unsigned)(i + 1);
        order[i] = order[j];
        order[j] = t;
    }
    for (i = 0; i < 3; i++)
    {
        int row = order[i], el = gh_run.relic[row];
        r = r * 1664525u + 1013904223u;
        if (!el || i == 2 || gh_run.rack[row * 3 + el - 1] >= 3)
            el = 1 + (el + (r >> 12) % 2) % 3;      // one of the other two of its row
        at[i] = row * 3 + el;
    }
    return at[0] | at[1] << 4 | at[2] << 8;
}

int GH_RelicOffered(int plinth)
{
    int at = (gh_run.place == PLACE_DEEP ? gh_run.below : gh_run.offer) >> plinth * 4 & 15;
    return at ? at - 1 : RL_MOVE * 3 + plinth;
}

// The two that stand alone on this moon, on the surface and in the vault: none of the
// cave's row, and something he has nothing like, as long as there is any.
int GH_RelicLone(void)
{
    unsigned int r = gh_run.seed * 3266489917u ^ (unsigned)(gh_run.moon + 1) * 668265263u;
    int cave = ((gh_run.offer & 15) - 1) / 3, got[2] = { -1, -1 }, k, pass, i;
    int same = !gh_run.offer || ((gh_run.offer >> 4 & 15) - 1) / 3 == cave;     // three of one row
    if (!gh_run.offer)
        cave = RL_MOVE;
    for (k = 0; k < 2; k++)
        for (pass = 0; pass < 4 && got[k] < 0; pass++)
        {
            int from;
            r = r * 1664525u + 1013904223u;
            from = (r >> 12) % 12;
            for (i = 0; i < 12 && got[k] < 0; i++)
            {
                int n = (from + i * 5) % 12, row = n / 3, own = gh_run.rack[row * 3] + gh_run.rack[row * 3 + 1] + gh_run.rack[row * 3 + 2];
                if (n == got[0] || (pass < 3 && ((same && row == cave) || (got[0] >= 0 && row == got[0] / 3)))
                 || (pass == 0 && own) || (pass == 1 && gh_run.rack[n]) || (pass < 3 && gh_run.rack[n] >= 3))
                    continue;
                got[k] = n;
            }
        }
    return (got[0] + 1) | (got[1] + 1) << 4;
}

// And the three under the beacon: what he wears, stronger, or something new beside it.
int GH_RelicBelow(void)
{
    unsigned int r = gh_run.seed * 374761393u ^ (unsigned)(gh_run.moon + 1) * 2246822519u;
    int i, out = 0, skip;
    r = r * 1664525u + 1013904223u;
    skip = (r >> 12) % NUM_RL;
    for (i = 0; i < 3; i++)
    {
        int row = (skip + 1 + i) % NUM_RL, el = gh_run.relic[row];
        r = r * 1664525u + 1013904223u;
        if (!el || gh_run.rack[row * 3 + el - 1] >= 3)
            el = 1 + (el + (r >> 12) % 2) % 3;
        out |= (row * 3 + el) << 4 * i;
    }
    return out;
}

const char *GH_RelicOfferLine(int offer)
{
    static const char *const line[NUM_RL] = {
        "Its cave has relics for when you strike.", "Its cave has relics for when you kill.",
        "Its cave has relics for when you are hit.", "Its cave has relics for how you move.",
    };
    int a = (offer & 15) - 1, b = (offer >> 4 & 15) - 1;
    return a < 0 || b < 0 ? line[RL_MOVE] : a / 3 == b / 3 ? line[a / 3] : "Its cave can make a relic of yours stronger.";
}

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
    int row, el, r, e, *own, his, three = gh_run.place != PLACE_SURFACE && gh_run.place != PLACE_VAULT;
    char name[32];
    if (!WhichRelic(relic, &row, &el))
        return 0;
    own = &gh_run.rack[row * 3 + el - 1];       // 0, or how often he has found it
    his = GH_FallTouch(relic, row * 3 + el - 1);
    GH_RelicWear(row, el);
    gh_run.still = 0;
    gh_run.lastx = gh_run.markx = Pl()->mo->x;
    gh_run.lasty = gh_run.marky = Pl()->mo->y;
    snprintf(name, sizeof(name), "%s", GH_RelicName(row, el));
    name[0] |= 32;                      // no capital inside a sentence
    GH_Log(his ? "You have the %s back." : *own > 1 ? "You take the %s. It wakes the one you had."
           : three ? "You take the %s. The other two crumble." : "You take the %s.", name);
    GH_Notice(GH_RelicName(row, el), *own > 1 ? "Stronger than it was." : GH_RelicHelp(row, el));
    S_StartSound(NULL, sfx_relic);
    if (!three)
        return 1;
    FOR_EACH(mo)
        if (mo != relic && WhichRelic(mo, &r, &e))
        {
            mo->flags &= ~MF_SPECIAL;
            P_SetMobjState(mo, S_CRUMBLE1);
        }
    GH_OpenSeals(0, gh_map.h);
    return 1;
}

static mobj_t *s_ahead;

const char *GH_RelicPrice(void)
{
    if (s_ahead->gh.wears)
        return "It was yours.";
    return gh_run.marks == 0 ? "Take it, and this moon grows harder." : gh_run.marks < MARKS_HUNTED - 1 ? "Take it, and it grows harder still."
         : gh_run.marks == MARKS_HUNTED - 1 ? "Take it, and you will be hunted." : "You are hunted already.";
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
        s_ahead = mo;
        found = 1;
    }
    return found;
}

// ---------------------------------------------------------------------------
// Burning, chilled, frozen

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

// n: harm just done to it, or as good as. Enough of that for its size, and it freezes.
static void Chill(mobj_t *t, int n)
{
    if (t->gh.frozen > 0)
        return;
    t->gh.slow = 3;
    t->gh.cold += n;
    if (t->gh.cold * 100 < GH_FullOf(t) * (Big(t) ? 60 : 35))
        return;
    t->gh.cold = 0;
    t->gh.frozen = Big(t) ? 1 : 2;
    S_StartSound(t, sfx_freeze);
}

static mobj_t *Burst(mobj_t *t, int type, int harm)
{
    mobj_t *mo = P_SpawnMobj(t->x, t->y, t->z + 16 * FRACUNIT, type);
    mo->gh.heavy = harm;
    return mo;
}

// ---------------------------------------------------------------------------
// When he strikes

void GH_RelicStrike(mobj_t *t, int damage)
{
    int done = damage < t->health ? damage : t->health;
    if (!Foe(t) || done <= 0)
        return;
    if (Worn(RL_STRIKE, EL_FIRE))
        GH_Ignite(t, 4, Harm(RL_STRIKE, 1, TICRATE, 30));
    else if (Worn(RL_STRIKE, EL_FROST))
        Chill(t, done * Strong(RL_STRIKE) / 100);
    else if (Worn(RL_STRIKE, EL_BLOOD))
    {
        gh_run.sip += done * 5 * Strong(RL_STRIKE) / 100;
        if (gh_run.sip >= 100)
        {
            GH_Mend(gh_run.sip / 100);
            gh_run.sip %= 100;
        }
    }
}

// ---------------------------------------------------------------------------
// When he kills

#define BURST_REACH  112        // from the middle of what bursts to the edge of what it hurts

void GH_RelicKill(mobj_t *t)
{
    thinker_t *th;
    mobj_t *mo;
    int body = t->info->spawnhealth / 4 * Strong(RL_KILL) / 100;       // the bigger, the worse
    if (Worn(RL_KILL, EL_BLOOD))
        GH_ArmsSupply(t, 100);
    else if (Worn(RL_KILL, EL_FIRE) && t->gh.burn > 0)
        Burst(t, MT_BURST, body + Harm(RL_KILL, 4, TICRATE, 35));
    else if (Worn(RL_KILL, EL_FROST) && t->gh.frozen > 0)
        Burst(t, MT_SHATTER, body + Harm(RL_KILL, 4, TICRATE, 45));
    else if (gh_run.relic[RL_KILL])
        FOR_EACH(mo)
            if (mo != t && Foe(mo) && Touches(t, mo, BURST_REACH) && P_CheckSight(t, mo))
            {
                if (Worn(RL_KILL, EL_FIRE))
                    GH_Ignite(mo, 4, Harm(RL_KILL, 1, TICRATE, 18));
                else
                    Chill(mo, mo->info->spawnhealth / 5);
            }
}

// The moment it goes off: everything near is hurt, and lit or chilled in its turn.
void A_GhBurst(mobj_t *burst)
{
    thinker_t *th;
    mobj_t *mo;
    int ice = burst->type == MT_SHATTER;
    if (burst->gh.heavy <= 0)
        return;
    S_StartSound(burst, ice ? sfx_shattr : sfx_firxpl);
    GH_Noise(8);
    FOR_EACH(mo)
        if (Foe(mo) && Touches(burst, mo, BURST_REACH) && P_CheckSight(burst, mo))
        {
            GH_RelicTook(mo, burst->gh.heavy);
            if (ice)
                Chill(mo, mo->info->spawnhealth / 3);
            else
                GH_Ignite(mo, 3, Harm(RL_KILL, 1, TICRATE, 18));
            GH_Scorch(mo, burst->gh.heavy, 0);
        }
}

// ---------------------------------------------------------------------------
// When he is hit

#define HOAR_REACH   144

void GH_RelicHurt(mobj_t *by, int damage)
{
    thinker_t *th;
    mobj_t *mo;
    int n = 0;
    if (damage <= 0 || !gh_run.relic[RL_HURT])
        return;
    if (Worn(RL_HURT, EL_FIRE) && by && Foe(by))
        GH_Ignite(by, 4, Harm(RL_HURT, 3, TICRATE, 55));
    else if (Worn(RL_HURT, EL_BLOOD))
        gh_run.wrath = gh_run.turns + 4 + gh_run.rank[RL_HURT];
    else if (Worn(RL_HURT, EL_FROST) && gh_run.turns >= gh_run.cool)
    {
        FOR_EACH(mo)
            if (Foe(mo) && Touches(Pl()->mo, mo, HOAR_REACH) && P_CheckSight(Pl()->mo, mo))
            {
                mo->gh.frozen = Big(mo) ? 2 : 3;
                mo->gh.cold = 0;
                Burst(mo, MT_SHATTER, 0);
                n++;
            }
        if (n)
        {
            gh_run.cool = gh_run.turns + 9 - 2 * gh_run.rank[RL_HURT];
            S_StartSound(Pl()->mo, sfx_freeze);
        }
    }
}

static int Angry(void) { return Worn(RL_HURT, EL_BLOOD) && gh_run.turns < gh_run.wrath; }

// ---------------------------------------------------------------------------
// Moving, fire: a trail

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
            int dmg = Harm(RL_MOVE, 3, TRAIL_BITE, 80);
            mo->gh.again = leveltime + (GH_Live() ? TRAIL_BITE : 5);
            GH_RelicTook(mo, dmg);
            GH_Ignite(mo, 3, Harm(RL_MOVE, 0, TICRATE, 15));
            GH_Scorch(mo, dmg, 0);
        }
}

// What a relic has set alight carries the fire along, for all to see.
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
// Moving, frost: the heavy shot

static int s_heavy;             // the attack going off: 0 a plain one, 2 heavy, 1 heavy and has struck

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
    if (!source || !source->player || !Foe(t))
        return damage;
    if (Angry())
    {
        int more = damage * 60 * Strong(RL_HURT) / 10000;
        GH_RelicTook(t, more);
        damage += more;
    }
    if (Worn(RL_STRIKE, EL_FROST) && t->gh.frozen > 0)
    {
        int more = damage * Strong(RL_STRIKE) / 200;    // ice breaks
        GH_RelicTook(t, more);
        damage += more;
    }
    if (heavy == NULL || !*heavy)
        return damage;
    if (*heavy == 2)
    {
        int more = Harm(RL_MOVE, 18, FROST_FULL + 8, 190), over;
        thinker_t *th;
        mobj_t *mo;
        over = damage + more - t->health;
        s_harm += over < 0 ? more : t->health > damage ? t->health - damage : 0;
        damage += more;
        *heavy = 1;
        // The cold goes on to those beside it, and what was too much for the first of them
        // with it.
        FOR_EACH(mo)
            if (mo != t && Foe(mo) && Touches(t, mo, FROST_REACH))
            {
                if (mo->gh.frozen < FROST_HOLD - 1)
                    mo->gh.frozen = FROST_HOLD - 1;
                if (over > 0)
                {
                    int now = over < mo->health ? over : mo->health;
                    over -= now;
                    s_harm += now;
                    GH_Scorch(mo, now, 0);
                }
            }
        S_StartSound(t, sfx_freeze);
    }
    if (t->gh.frozen < FROST_HOLD)
        t->gh.frozen = FROST_HOLD;
    return damage;
}

// ---------------------------------------------------------------------------
// Moving, blood: ramming

static void Ram(mobj_t *pmo, mobj_t *t, angle_t way, int damage)
{
    way >>= ANGLETOFINESHIFT;
    t->gh.again = leveltime + RAM_AGAIN;
    S_StartSound(pmo, sfx_ram);
    P_SpawnBlood(t->x, t->y, t->z + t->height / 2, damage);
    GH_Noise(6);
    if (GH_Live())
        Pl()->deltaviewheight = -2 * FRACUNIT;     // felt, not only seen
    GH_RelicTook(t, damage);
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
    return Harm(RL_MOVE, 12, RAM_AGAIN, 110);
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
    if (pmo->health <= 0)
        return;
    GH_FallTic();
    if (Worn(RL_STRIKE, EL_FIRE) || Worn(RL_KILL, EL_FIRE) || Worn(RL_HURT, EL_FIRE) || Worn(RL_MOVE, EL_FIRE))
        Flames();
    if (!gh_run.relic[RL_MOVE])
        return;
    if (Worn(RL_MOVE, EL_FIRE))
        Trail(pmo);
    if (Worn(RL_MOVE, EL_FROST))
    {
        thinker_t *th;
        mobj_t *mo;
        FOR_EACH(mo)            // the eye keeps on what it has seen: a heavy shot in the air follows
            if (mo->gh.heavy == 2 && (mo->flags & MF_MISSILE))
                A_GhSeek(mo);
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

// ---------------------------------------------------------------------------
// How it looks

static unsigned char s_ice[256], s_chilled[256], s_angry[256];

unsigned char *GH_RelicTint(mobj_t *mo)
{
    return mo->gh.frozen > 0 || mo->type == MT_SHATTER ? s_ice : mo->gh.slow > 0 && mo->health > 0 ? s_chilled : GH_KeeperTint(mo);
}

unsigned char *GH_RelicGun(void)
{
    return GH_RelicCharge() >= 100 ? s_ice : Angry() ? s_angry : NULL;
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

// The palette as ice shows it: by brightness, pulled towards a pale blue. Half of that for
// what is only chilled; and towards a dark red for the weapon of an angry man.
void GH_RelicInit(void)
{
    const byte *pal = W_CacheLumpName("PLAYPAL", PU_STATIC);
    static int done;
    int i;
    if (done)
        return;
    done = 1;
    for (i = 0; i < 256; i++)
    {
        int r0 = pal[i * 3], g0 = pal[i * 3 + 1], b0 = pal[i * 3 + 2];
        int l = (r0 * 5 + g0 * 8 + b0 * 3) / 16;
        int r = l * 5 / 8 + 14, g = l * 7 / 8 + 26, b = l + 56;
        if (b > 255) b = 255;
        s_ice[i] = Nearest(pal, r, g, b);
        s_chilled[i] = Nearest(pal, (r + r0) / 2, (g + g0) / 2, (b + b0) / 2);
        s_angry[i] = Nearest(pal, (l * 5 / 4 + 40 + r0) / 2 > 255 ? 255 : (l * 5 / 4 + 40 + r0) / 2, (l / 3 + g0) / 2, (l / 3 + b0) / 2);
    }
}
