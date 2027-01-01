// Gridhollow: what was left behind before he came, and the beacons.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// How it works
// - On every moon but the last there is a camp on the way to the vault (Camp in gh_moon.c,
//   AtCamp in gh_rpg.c). One thing there depends on the game and is put there when he
//   lands: the weapon that stands by the fifth fire.
// - He lights every beacon by stepping onto it (GH_BeaconLight). That opens two slabs in
//   its room: behind it the stair up to where a ship stands (PLACE_EXIT, GH_MoonExit in
//   gh_moon.c), and to the side the one further down (PLACE_DEEP).
// - On the last moon there are two ships. One flies home, the other begins all seven again.

#include <stdio.h>
#include <stdlib.h>

#include "gh_ahead.h"
#include "gh_arms.h"
#include "gh_level.h"
#include "gh_live.h"
#include "gh_place.h"
#include "gh_keeper.h"
#include "gh_rpg.h"
#include "gh_turn.h"

#include "doomdef.h"
#include "doomstat.h"
#include "gh_engine.h"
#include "d_player.h"
#include "info.h"
#include "p_local.h"
#include "s_sound.h"
#include "sounds.h"

static player_t *Pl(void) { return &players[consoleplayer]; }

#define FOR_EACH(mo) \
    for (th = thinkercap.next; th != &thinkercap; th = next) \
        if ((next = th->next), th->function.acp1 == (actionf_p1)P_MobjThinker && (mo = (mobj_t *)th))

int GH_AheadLeft(void)
{
    thinker_t *th, *next;
    mobj_t *mo;
    int wp;
    FOR_EACH(mo)
        for (wp = 1; wp < NUMWEAPONS && !(mo->flags & MF_SPECIAL); wp++)
            if (GH_ArmsType(wp) == (int)mo->type)
                return wp;
    return -1;
}

void GH_AheadLand(void)
{
    thinker_t *th, *next;
    mobj_t *mo;
    if (GH_MODE() != MODE_REACH || gh_run.place != PLACE_SURFACE)
        return;
    GH_PlaceSweep();
    FOR_EACH(mo)
        if (gh_run.moon == 4 && mo->type == MT_GRNG)
        {
            int type = GH_ArmsType(Pl()->readyweapon);
            mo = P_SpawnMobj(mo->x + 34 * FRACUNIT, mo->y + 14 * FRACUNIT, ONFLOORZ, type > 0 ? type : MT_GUN);
            mo->flags &= ~MF_SPECIAL;
            return;
        }
    if (GH_LastMoon())                  // somebody left the lamps on
    {
        P_SpawnMobj(GH_CellCentreOf(24, 0), GH_CellCentreOf(14, 1), ONFLOORZ, GH_TypeOf(9107));
        P_SpawnMobj(GH_CellCentreOf(32, 0), GH_CellCentreOf(14, 1), ONFLOORZ, GH_TypeOf(9107));
    }
}

void GH_BeaconLight(void)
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
}

void GH_ShipSign(int home) { GH_Notice(home ? "Fly home" : "Continue onward", ""); }
