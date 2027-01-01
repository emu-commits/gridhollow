// Gridhollow: how every game begins.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// How it works
// - New game lands him on Ochre Reach with a relic (DAWN_RELIC) and nothing else on the
//   ground: no finds, no creatures but one. The keeper of the moon stands on the trail and
//   comes for him. It can't be beaten here, and it can't be got away from: it runs further
//   and leans after him harder than it does under the ground, and after LONG_ENOUGH (or
//   LONG_TURNS) every other second the ground itself breaks under him.
// - So he falls, every time, and the game begins (GH_DawnFalls): the same moon from the
//   same seed, as if new, without the relic: he is seen landing once more (GH_DawnAgain). Boot
//   prints lead on from where he fell.
// - It is no death of his that anything counts (gh_run.deaths, gh_run.falls), and it is
//   left out on the test levels. After the last beacon (GH_WalkOn) it comes again: he lands
//   with all he has (LandWithAll), and this time that is what he loses.

#include <stdio.h>
#include <stdlib.h>

#include "gh_dawn.h"
#include "gh_boss.h"
#include "gh_fall.h"
#include "gh_gen.h"
#include "gh_keeper.h"
#include "gh_level.h"
#include "gh_live.h"
#include "gh_monster.h"
#include "gh_place.h"
#include "gh_rpg.h"
#include "gh_save.h"
#include "gh_scene.h"
#include "gh_turn.h"
#include "gh_ui.h"

#include "doomdef.h"
#include "doomstat.h"
#include "gh_engine.h"
#include "d_player.h"
#include "info.h"
#include "p_local.h"
#include "s_sound.h"
#include "sounds.h"

#define COMES_X      29             // where it stands when he lands
#define COMES_Y      27
#define LONG_ENOUGH  35             // seconds
#define LONG_TURNS   16
#define TOO_MUCH     9000           // its health

static player_t *Pl(void) { return &players[consoleplayer]; }

#define FOR_EACH(mo) \
    for (th = thinkercap.next; th != &thinkercap; th = next) \
        if ((next = th->next), th->function.acp1 == (actionf_p1)P_MobjThinker && (mo = (mobj_t *)th))

int GH_Dawn(void) { return gh_run.dawn == DAWN_ON; }

void GH_BeginGame(int mode, unsigned int seed)
{
    GH_NewRun(mode, seed);
    if (GH_MODE() == MODE_REACH)
        gh_run.dawn = DAWN_ON;
    GH_SceneArm();
}

static mobj_t *Keeper(void)
{
    thinker_t *th, *next;
    mobj_t *mo;
    FOR_EACH(mo)
        if (mo->type == MT_KEEP && mo->health > 0)
            return mo;
    return NULL;
}

// Another round begins with all that he brought from the last one.
static void LandWithAll(void)
{
    player_t *p = Pl();
    int i;
    for (i = 0; i < 12; i++)
        if (gh_run.relic[i / 3] == i % 3 + 1)
            gh_run.rack[i] = 1, gh_run.when[i] = ++gh_run.found;
    for (i = 0; i < 2; i++)
        if (gh_run.arms[i])
        {
            p->weaponowned[wp_pistol] = gh_run.arms[0] == wp_pistol + 1;
            p->weaponowned[gh_run.arms[i] - 1] = true;
            if (i == 0)
                p->pendingweapon = gh_run.arms[i] - 1;
        }
    for (i = 0; i < NUMAMMO; i++)
        p->ammo[i] = p->maxammo[i] / 2;
}

void GH_DawnLand(void)
{
    thinker_t *th, *next;
    mobj_t *mo;
    FOR_EACH(mo)
        if (!mo->player && (mo->flags & (MF_SPECIAL | MF_COUNTKILL) || mo->type == MT_BARREL || mo->type == MT_LYING))
            P_RemoveMobj(mo);
    if (gh_run.cycle)
        LandWithAll();
    else
    {
        gh_run.rack[DAWN_RELIC] = 1;
        gh_run.when[DAWN_RELIC] = gh_run.found = 1;
        GH_RelicWear(DAWN_RELIC / 3, DAWN_RELIC % 3 + 1);
    }
    mo = GH_SpawnFoe(COMES_X, COMES_Y, MT_KEEP, 0);
    if (mo)
    {
        mo->gh.full = mo->health = TOO_MUCH;
        mo->angle = ANG270;
    }
    GH_Log("Ochre Reach. A light stands in the north.");
    if (!gh_run.cycle)
        GH_Notice(GH_RelicName(DAWN_RELIC / 3, DAWN_RELIC % 3 + 1), GH_RelicHelp(DAWN_RELIC / 3, DAWN_RELIC % 3 + 1));
}

void GH_DawnTic(void)
{
    mobj_t *mo;
    if (!GH_Dawn() || (mo = Keeper()) == NULL)
        return;
    mo->gh.frozen = mo->gh.slow = mo->gh.cold = 0;      // it doesn't so much as notice
    mo->gh.burn = 0;
    if (mo->health < TOO_MUCH * 9 / 10)
        mo->health = TOO_MUCH * 9 / 10;
    if (mo->target == NULL && gh_run.turns > 0 && Pl()->health > 0)
    {
        mo->target = Pl()->mo;
        S_StartSound(mo, sfx_kepsit);
        GH_Log("Something is coming.");
        P_SetMobjState(mo, mo->info->seestate);
    }
}

void GH_DawnTurn(void)
{
    mobj_t *mo;
    if (!GH_Dawn() || Pl()->health <= 0 || (mo = Keeper()) == NULL
     || gh_run.turns < (GH_Live() ? LONG_ENOUGH : LONG_TURNS) || gh_run.turns & 1)
        return;
    S_StartSound(NULL, sfx_kepslm);
    GH_Log("The ground breaks under you.");
    P_SpawnMobj(Pl()->mo->x, Pl()->mo->y, ONFLOORZ, MT_FIRE2);
    P_DamageMobj(Pl()->mo, mo, mo, 1);
}

int GH_DawnHarm(int damage)
{
    int least = gh_run.maxhp * 2 / 5;
    return damage < least ? least : damage;
}

static int s_fellx, s_felly;

void GH_DawnFalls(void)
{
    int mode = gh_run.mode, x = GH_CellOf(Pl()->mo->x, 0), y = GH_CellOf(Pl()->mo->y, 1);
    unsigned int seed = gh_run.seed;
    gh_run_t was = gh_run;
    GH_NewRun(mode, seed);
    gh_run.dawn = DAWN_WOKEN;
    if (was.cycle)
        GH_KeepRound(&was);
    else
        gh_run.lost[DAWN_RELIC] = 1;
    gh_run.fell = FELL_OPEN;
    snprintf(gh_run.killer, sizeof(gh_run.killer), "the %s", GH_MonsterInfo(MT_KEEP)->name);
    s_fellx = x;
    s_felly = y;
}

void GH_DawnWakes(void)
{
    if (gh_run.dawn != DAWN_WOKEN || !s_fellx)
        return;
    GH_FallPrints(s_fellx, s_felly);
    s_fellx = s_felly = 0;
    GH_SaveNow();
    GH_UiOpen(UI_DEAD);
}

void GH_DawnAgain(void)
{
    if (gh_run.dawn == DAWN_WOKEN && gh_run.turns == 0 && gh_run.place == PLACE_SURFACE)
        GH_SceneLand();
}

const char *GH_DawnLine(int n)
{
    static char line[64];
    if (gh_run.dawn != DAWN_WOKEN)
        return NULL;
    snprintf(line, sizeof(line), "The %s is gone.", GH_RelicName(DAWN_RELIC / 3, DAWN_RELIC % 3 + 1));
    line[4] |= 32;
    if (gh_run.cycle)
        snprintf(line, sizeof(line), "Everything you carried is gone.");
    return n == 0 ? line : NULL;
}
