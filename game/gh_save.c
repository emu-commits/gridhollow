// Gridhollow saves: one slot, written between turns, deleted on death.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// Nothing moves between turns, so the format is small: the run, the player,
// every sector's heights and light, every line's special and map flag, and
// every thing. The level's geometry is not stored; it is rebuilt from the run's
// seed and checked against a fingerprint. Doom's own savegame code isn't used.
//
// Places the player has left (gh_place.c) are written the same way, without him, into a
// block of memory each. A saved run takes those blocks along at its end.

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gh_save.h"
#include "gh_arms.h"
#include "gh_level.h"
#include "gh_monster.h"
#include "gh_place.h"
#include "gh_relic.h"
#include "gh_rpg.h"
#include "gh_turn.h"

#include "doomdef.h"
#include "doomstat.h"
#include "gh_engine.h"
#include "d_player.h"
#include "g_game.h"
#include "info.h"
#include "m_random.h"
#include "p_local.h"
#include "r_state.h"
#include "s_sound.h"

#define SAVE_MAGIC 0x31534847   // "GHS1"
#define SAVE_VERSION 6          // 2: four more weapons, two more kinds of ammo, burning; 3: four more weapons, helpers called
                                // 4: relics, and places kept while the player is elsewhere; 5: more than one moon, the ship
                                // 6: all twelve relics, two weapons, skills by use
#define MAX_SAVE (1024 * 1024)
#define SLOT_SHIP 2             // a copy of the run as it was aboard the ship

extern int prndindex;
extern int sfxVolume, usegamma;

static unsigned char *s_buf;
static int s_len, s_pos, s_loading, s_bad;
static int s_version = SAVE_VERSION;    // of the save being read
static int s_pending;
static char s_summary[48];
static int s_exists = -1;       // -1 = not looked yet

// One routine reads or writes, so the two can't drift apart.
static void Io(void *p, int n)
{
    if (s_loading)
    {
        if (s_pos + n > s_len)
        {
            memset(p, 0, n);
            s_bad = 1;
            return;
        }
        memcpy(p, s_buf + s_pos, n);
    }
    else
    {
        if (s_pos + n > MAX_SAVE)
        {
            s_bad = 1;
            return;
        }
        memcpy(s_buf + s_pos, p, n);
    }
    s_pos += n;
}

static void IoInt(int *v) { Io(v, 4); }
#define IO(x) do { int v_ = (int)(x); IoInt(&v_); if (s_loading) (x) = v_; } while (0)

typedef struct { int magic, version, runsize; unsigned int hash; char summary[48]; } head_t;

// Version 1 knew nine weapons, four kinds of ammo and nothing that burns; version 2
// knew thirteen weapons, and nobody who calls for help.
#define OLD_AMMO 4
static int Weapons(int version) { return version == 1 ? 9 : version == 2 ? 13 : NUMWEAPONS; }
static int Before(int version) { return s_loading && s_version < version; }
static int First(void) { return Before(2); }

// What a run and a creature's record held in a version: new fields always go at the end.
static int RunSize(int version)
{
    return (version < 4 ? (int)offsetof(gh_run_t, place) : version < 5 ? (int)offsetof(gh_run_t, moon)
          : version < 6 ? (int)offsetof(gh_run_t, sip) : (int)sizeof(gh_run_t)) - (NUMWEAPONS - Weapons(version)) * (int)sizeof(int);
}
static int RecordSize(int version)
{
    return version < 2 ? offsetof(gh_mobj_t, burn) : version < 3 ? offsetof(gh_mobj_t, called)
         : version < 4 ? offsetof(gh_mobj_t, heavy) : version < 6 ? offsetof(gh_mobj_t, heat) : sizeof(gh_mobj_t);
}

static void IoRun(void)
{
    int upto = offsetof(gh_run_t, mod) + Weapons(s_version) * sizeof(int), from = offsetof(gh_run_t, mod) + NUMWEAPONS * sizeof(int);
    if (!Before(SAVE_VERSION))
    {
        Io(&gh_run, sizeof(gh_run));
        return;
    }
    memset(&gh_run, 0, sizeof(gh_run));
    Io(&gh_run, upto);
    Io((char *)&gh_run + from, RunSize(s_version) - upto);
    if (Before(5))
    {
        int i;
        gh_run.been = 1;                // the first moon was the only one
        for (i = 0; i < NUM_RL; i++)
            if (gh_run.relic[i])
                gh_run.rack[i * 3 + gh_run.relic[i] - 1] = 1 + gh_run.rank[i];
    }
    if (Before(6))
        gh_run.lore = gh_run.might > 3 ? gh_run.might : 3;      // what went into might was wasted on most
}

static int ReadHead(head_t *h)
{
    if (s_buf == NULL)
        s_buf = malloc(MAX_SAVE);
    s_len = GH_PlatRead(0, s_buf, MAX_SAVE);
    s_pos = 0;
    s_bad = 0;
    s_loading = 1;
    if (s_len < (int)sizeof(*h))
        return 0;
    Io(h, sizeof(*h));
    s_version = h->version;
    return !s_bad && h->magic == SAVE_MAGIC && h->version >= 1 && h->version <= SAVE_VERSION
        && h->runsize == RunSize(h->version);
}

int GH_SaveExists(void)
{
    if (s_exists < 0)
    {
        head_t h;
        s_exists = ReadHead(&h);
        h.summary[47] = 0;
        snprintf(s_summary, sizeof(s_summary), "%s", s_exists ? h.summary : "");
    }
    return s_exists;
}

const char *GH_SaveSummary(void) { return s_summary; }

// ---------------------------------------------------------------------------
// The live world

static int s_leaving;           // writing down a place the player is leaving

static int Keep(mobj_t *mo)
{
    // Gun smoke and blood spatter are gone by the next look; skip them. A place that is
    // left behind also does without the player and whatever was in the air.
    return mo->type != MT_PUFF && mo->type != MT_BLOOD
        && !(s_leaving && (mo->player || (mo->flags & MF_MISSILE)));
}

#define FOR_EACH_MOBJ(mo) \
    for (th = thinkercap.next; th != &thinkercap; th = th->next) \
        if (th->function.acp1 == (actionf_p1)P_MobjThinker && Keep(mo = (mobj_t *)th))

static mobj_t **s_things;
static int s_nthings;

static int IndexOf(mobj_t *m)
{
    thinker_t *th;
    mobj_t *mo;
    int i = 0;
    if (m == NULL)
        return -1;
    FOR_EACH_MOBJ(mo)
    {
        if (mo == m)
            return i;
        i++;
    }
    return -1;
}

static void IoThing(mobj_t *mo, int *target, int *tracer)
{
    int st = mo->state ? (int)(mo->state - states) : 0;
    IO(mo->x); IO(mo->y); IO(mo->z);
    IO(mo->angle);
    IO(mo->sprite); IO(mo->frame);
    IO(mo->floorz); IO(mo->ceilingz);
    IO(mo->radius); IO(mo->height);
    IO(mo->momx); IO(mo->momy); IO(mo->momz);
    IO(mo->tics);
    IoInt(&st);
    if (s_loading)
        mo->state = &states[st >= 0 && st < NUMSTATES ? st : 0];
    IO(mo->flags); IO(mo->health);
    IO(mo->movedir); IO(mo->movecount);
    IO(mo->reactiontime); IO(mo->threshold); IO(mo->lastlook);
    if (!s_loading)
    {
        *target = IndexOf(mo->target);
        *tracer = IndexOf(mo->tracer);
    }
    IoInt(target);
    IoInt(tracer);
    if (s_loading)
        memset(&mo->gh, 0, sizeof(mo->gh));
    Io(&mo->gh, RecordSize(s_loading ? s_version : SAVE_VERSION));
}

static void IoPlayer(player_t *p)
{
    int i;
    IO(p->health); IO(p->armorpoints); IO(p->armortype);
    for (i = 0; i < NUMPOWERS; i++) IO(p->powers[i]);
    for (i = 0; i < NUMCARDS; i++) IO(p->cards[i]);
    IO(p->backpack);
    IO(p->readyweapon); IO(p->pendingweapon);
    if (Before(3) && (int)p->pendingweapon == Weapons(s_version) + 1)
        p->pendingweapon = wp_nochange;
    for (i = 0; i < (s_loading ? Weapons(s_version) : NUMWEAPONS); i++) IO(p->weaponowned[i]);
    for (i = 0; i < (First() ? OLD_AMMO : NUMAMMO); i++) { IO(p->ammo[i]); IO(p->maxammo[i]); }
    if (First() && p->backpack)
        for (i = OLD_AMMO; i < NUMAMMO; i++) p->maxammo[i] = maxammo[i] * 2;
    IO(p->killcount); IO(p->itemcount); IO(p->secretcount);
    IO(p->viewheight); IO(p->deltaviewheight); IO(p->viewz);
    IO(p->attackdown); IO(p->usedown); IO(p->refire);
    for (i = 0; i < NUMPSPRITES; i++)
    {
        pspdef_t *s = &p->psprites[i];
        int st = s->state ? (int)(s->state - states) : -1;
        IoInt(&st);
        if (s_loading)
            s->state = st >= 0 && st < NUMSTATES ? &states[st] : NULL;
        IO(s->tics); IO(s->sx); IO(s->sy);
    }
}

static void IoSectorsAndLines(void)
{
    int i, n = numsectors, m = numlines;
    IoInt(&n);
    IoInt(&m);
    if (s_loading && (n != numsectors || m != numlines))
    {
        s_bad = 1;
        return;
    }
    for (i = 0; i < numsectors; i++)
    {
        IO(sectors[i].floorheight); IO(sectors[i].ceilingheight);
        IO(sectors[i].special);
    }
    for (i = 0; i < numlines; i++)
    {
        short v[2] = { lines[i].special, lines[i].flags };
        Io(v, sizeof(v));
        if (s_loading)
        {
            lines[i].special = v[0];
            lines[i].flags = v[1];
        }
    }
}

// Every thing, and which of them is the player's body (-1: it isn't among them).
static void WriteThings(void)
{
    thinker_t *th;
    mobj_t *mo;
    int n = 0, pi = -1;
    FOR_EACH_MOBJ(mo)
    {
        if (mo->player)
            pi = n;
        n++;
    }
    IoInt(&n);
    IoInt(&pi);
    FOR_EACH_MOBJ(mo)
    {
        int type = mo->type, a, b;
        IoInt(&type);
        Io(&mo->spawnpoint, sizeof(mo->spawnpoint));
        IoThing(mo, &a, &b);
    }
}

// Clear the level, put these things into it, and return the player's body (NULL if it
// isn't among them; then the one that stands there now is left alone).
static mobj_t *ReadThings(int stay)
{
    thinker_t *th, *next;
    int n, i, pi;
    int *targets, *tracers;
    mobj_t *body;

    for (th = thinkercap.next; th != &thinkercap; th = next)
    {
        next = th->next;
        if (th->function.acp1 == (actionf_p1)P_MobjThinker && !(stay && ((mobj_t *)th)->player))
            P_RemoveMobj((mobj_t *)th);
    }
    IoInt(&n);
    IoInt(&pi);
    if (n < 0 || n > 5000)
        I_Error("ReadThings: damaged save");
    s_things = calloc(n + 1, sizeof(*s_things));
    targets = calloc(n + 1, sizeof(int));
    tracers = calloc(n + 1, sizeof(int));
    s_nthings = n;
    for (i = 0; i < n; i++)
    {
        int type;
        mapthing_t sp;
        mobj_t *mo;
        IoInt(&type);
        Io(&sp, sizeof(sp));
        if (type < 0 || type >= NUMMOBJTYPES)
            I_Error("ReadThings: damaged save");
        mo = P_SpawnMobj(gh_map.startx * 64 * FRACUNIT, gh_map.starty * 64 * FRACUNIT, ONFLOORZ, type);
        P_UnsetThingPosition(mo);
        IoThing(mo, &targets[i], &tracers[i]);
        mo->spawnpoint = sp;
        P_SetThingPosition(mo);
        s_things[i] = mo;
    }
    for (i = 0; i < n; i++)
    {
        s_things[i]->target = targets[i] >= 0 && targets[i] < n ? s_things[targets[i]] : NULL;
        s_things[i]->tracer = tracers[i] >= 0 && tracers[i] < n ? s_things[tracers[i]] : NULL;
    }
    body = pi >= 0 && pi < n ? s_things[pi] : NULL;
    free(s_things);
    free(targets);
    free(tracers);
    s_things = NULL;
    return body;
}

// ---------------------------------------------------------------------------
// Places left behind

static struct { unsigned char *p; int n, version; } s_kept[NUM_PLACES];   // version: of the save it was written for

void GH_DropWorlds(void)
{
    int i;
    for (i = 0; i < NUM_PLACES; i++)
    {
        free(s_kept[i].p);
        s_kept[i].p = NULL;
        s_kept[i].n = 0;
    }
}

void GH_KeepWorld(int place)
{
    unsigned int hash = GH_LumpsHash();
    if (s_buf == NULL)
        s_buf = malloc(MAX_SAVE);
    s_loading = s_bad = s_pos = 0;
    s_leaving = 1;
    Io(&hash, 4);
    IoInt(&leveltime);
    IO(players[consoleplayer].powers[pw_allmap]);
    IoSectorsAndLines();
    WriteThings();
    s_leaving = 0;
    free(s_kept[place].p);
    s_kept[place].n = s_bad ? 0 : s_pos;
    s_kept[place].version = SAVE_VERSION;
    s_kept[place].p = malloc(s_kept[place].n + 1);
    memcpy(s_kept[place].p, s_buf, s_kept[place].n);
}

int GH_RestoreWorld(int place)
{
    unsigned int hash = 0;
    unsigned char *mine = s_buf;
    if (!s_kept[place].n)
        return 0;
    s_buf = s_kept[place].p;
    s_len = s_kept[place].n;
    s_pos = s_bad = 0;
    s_loading = 1;
    s_version = s_kept[place].version;
    Io(&hash, 4);
    if (hash == GH_LumpsHash())
    {
        IoInt(&leveltime);
        IO(players[consoleplayer].powers[pw_allmap]);
        IoSectorsAndLines();
        P_AnimateFlats(leveltime > 0 ? leveltime - 1 : 0);
        ReadThings(1);
    }
    s_buf = mine;
    s_loading = 0;
    s_version = SAVE_VERSION;
    return 1;
}

static void IoKept(void)
{
    int i, n;
    if (s_loading)
        GH_DropWorlds();
    if (Before(4))
        return;
    for (i = 0; i < (Before(5) ? 2 : NUM_PLACES); i++)
    {
        n = i == gh_run.place ? 0 : s_kept[i].n;    // the one he is in is written live
        IoInt(&n);
        if (n < 0 || n > MAX_SAVE)
            I_Error("IoKept: damaged save");
        if (s_loading && n > 0)
        {
            s_kept[i].p = malloc(n);
            s_kept[i].n = n;
            s_kept[i].version = s_version;
        }
        if (n > 0 && !Before(6))
            IoInt(&s_kept[i].version);
        if (n > 0)
            Io(s_kept[i].p, n);
    }
}

static void WriteAll(void)
{
    int n, i, facing = GH_GetFacing();
    unsigned int rng = GH_RandState();
    head_t h;

    memset(&h, 0, sizeof(h));
    h.magic = SAVE_MAGIC;
    h.version = SAVE_VERSION;
    h.runsize = sizeof(gh_run_t);
    h.hash = GH_LumpsHash();
    if (GH_MODE() == MODE_REACH)
        snprintf(h.summary, sizeof(h.summary), "%s, level %d", GH_WhereName(), gh_run.level);
    else
        snprintf(h.summary, sizeof(h.summary), "%sfloor %d, level %d",
                 GH_MODE() == MODE_GATEHOUSE ? "Gatehouse, " : "Descent, ", gh_run.depth, gh_run.level);
    s_loading = 0;
    s_bad = 0;
    s_pos = 0;
    Io(&h, sizeof(h));
    IoRun();
    Io(&rng, 4);
    IoInt(&prndindex);
    IoInt(&leveltime);
    IoInt(&facing);
    IoPlayer(&players[consoleplayer]);
    IoSectorsAndLines();
    WriteThings();
    n = GH_LogCount();
    if (n > 20) n = 20;
    IoInt(&n);
    for (i = n - 1; i >= 0; i--)
    {
        char line[80];
        int turn = 0;
        const char *l = GH_LogLine(i, &turn);
        memset(line, 0, sizeof(line));
        snprintf(line, sizeof(line), "%s", l ? l : "");
        Io(line, sizeof(line));
        IoInt(&turn);
    }
    IoKept();
}

void GH_SaveNow(void)
{
    head_t *h;
    if (!gh_run.active || gh_run.over || !GH_BetweenTurns() || s_pending)
        return;
    if (s_buf == NULL)
        s_buf = malloc(MAX_SAVE);
    WriteAll();
    if (s_bad)
        return;
    h = (head_t *)s_buf;
    s_exists = 1;
    snprintf(s_summary, sizeof(s_summary), "%s", h->summary);
    GH_PlatWrite(0, s_buf, s_pos);
    if (gh_run.place == PLACE_SHIP)     // where he comes to if he dies on the moon ahead
        GH_PlatWrite(SLOT_SHIP, s_buf, s_pos);
}

// He died on a later moon: the saved run is the ship again, as it was before he landed.
// 0 if there is no such stop behind him.
int GH_SaveWake(void)
{
    head_t h;
    int falls = gh_run.falls + 1, *run;
    if (gh_run.moon < 1)
        return 0;
    if (s_buf == NULL)
        s_buf = malloc(MAX_SAVE);
    s_len = GH_PlatRead(SLOT_SHIP, s_buf, MAX_SAVE);
    if (s_len < (int)(sizeof(h) + RunSize(5)))
        return 0;
    memcpy(&h, s_buf, sizeof(h));
    if (h.magic != SAVE_MAGIC || h.version < 5 || h.version > SAVE_VERSION || h.runsize != RunSize(h.version))
        return 0;
    run = (int *)(s_buf + sizeof(h) + offsetof(gh_run_t, falls));
    memcpy(run, &falls, sizeof(falls));
    GH_PlatWrite(0, s_buf, s_len);
    s_exists = 1;
    snprintf(s_summary, sizeof(s_summary), "%s", h.summary);
    return 1;
}

unsigned int GH_WorldHash(void)
{
    unsigned int h = 2166136261u;
    int i;
    if (s_buf == NULL)
        s_buf = malloc(MAX_SAVE);
    WriteAll();
    for (i = sizeof(head_t); i < s_pos; i++)
        h = (h ^ s_buf[i]) * 16777619u;
    return h;
}

void GH_SaveDelete(void)
{
    s_exists = 0;
    s_summary[0] = 0;
    GH_PlatDelete(0);
    GH_PlatDelete(SLOT_SHIP);
}

int GH_SavePending(void) { return s_pending; }

int GH_SaveLoad(void)
{
    head_t h;
    if (!ReadHead(&h))
    {
        GH_SaveDelete();
        return 0;
    }
    IoRun();
    if (s_bad || !gh_run.active)
    {
        GH_SaveDelete();
        return 0;
    }
    // Rebuild the same floor, then GH_SaveApply puts the world back.
    GH_LogClear();
    s_pending = 1;
    G_DeferedInitNew(sk_medium, 1, gh_run.depth > 9 ? 9 : gh_run.depth);
    return 1;
}

// From when he carried every weapon he found.
static void Fewer(player_t *p)
{
    if (Before(6) && GH_MODE() == MODE_REACH)
        GH_ArmsTrim(p);
}

void GH_SaveApply(void)
{
    head_t h;
    player_t *p = &players[consoleplayer];
    mobj_t *body;
    int n, i, facing, prnd;
    unsigned int rng;

    if (!s_pending)
        return;
    s_pending = 0;
    if (!ReadHead(&h) || h.hash != GH_LumpsHash())
    {
        // The game was updated and this floor is built differently now: keep
        // the run (level, stats, bag) and start this floor over.
        if (s_len > (int)sizeof(h))
        {
            IoRun();
            Io(&rng, 4);
            GH_SeedRand(rng);
            IoInt(&prnd); IoInt(&i); IoInt(&facing);
            IoPlayer(p);
            P_SetupPsprites(p);
            for (i = 0; i < NUMCARDS; i++) p->cards[i] = 0;
            Fewer(p);
            p->mo->health = p->health;
        }
        GH_ForgetPlaces();
        gh_run.opened = 0;
        gh_run.lastx = gh_run.markx = p->mo->x;
        gh_run.lasty = gh_run.marky = p->mo->y;
        GH_SpendPoints();
        GH_Log("The game changed since you saved. This floor starts over.");
        return;
    }
    IoRun();
    Io(&rng, 4);
    IoInt(&prnd);
    IoInt(&leveltime);
    IoInt(&facing);
    IoPlayer(p);
    IoSectorsAndLines();
    P_AnimateFlats(leveltime > 0 ? leveltime - 1 : 0); // water as it was, before the clock runs

    body = ReadThings(0);
    if (body == NULL)
        I_Error("GH_SaveApply: damaged save");
    p->mo = body;
    p->mo->player = p;
    p->attacker = NULL;
    IoInt(&n);
    for (i = 0; i < n && i < 48; i++)
    {
        char line[80];
        int turn;
        Io(line, sizeof(line));
        IoInt(&turn);
        line[79] = 0;
        GH_LogRestore(line, turn);
    }
    IoKept();
    Fewer(p);
    GH_PlaceReady();
    GH_SeedRand(rng);
    prndindex = prnd;
    GH_SpendPoints();
    GH_Resume(facing);
}

// ---------------------------------------------------------------------------
// Settings

void GH_SaveSettings(void)
{
    int v[3] = { 2, 0, 0 };
    v[1] = sfxVolume;
    v[2] = usegamma;
    GH_PlatWrite(1, v, sizeof(v));
}

void GH_LoadSettings(void)
{
    int v[3];
    sfxVolume = 9;
    usegamma = 1;
    if (GH_PlatRead(1, v, sizeof(v)) == (int)sizeof(v) && v[0] == 2 && v[1] >= 0 && v[1] <= 15
     && v[2] >= 0 && v[2] <= 4)
    {
        sfxVolume = v[1];
        usegamma = v[2];
    }
    S_SetSfxVolume(sfxVolume * 8);
}
