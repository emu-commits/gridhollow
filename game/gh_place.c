// Gridhollow places: a moon's surface and what lies under it, and the ways between them.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// How it works
// - The engine holds one level at a time. Walking into a gate (gh_map.gates) writes the
//   whole place down as it stands (GH_KeepWorld in gh_save.c), loads the other one, puts
//   that back as it was if the player has been there, and stands him at its gate.
// - Whoever was after him has lost him by then, and shots in the air are gone.
// - Kept places are part of the saved run, so Continue works from anywhere.
// - A cave's far way out comes up through a hatch that is shut from above until he has
//   used it once (gh_run.opened, a bit for each place it leads to).

#include "gh_arms.h"
#include "gh_place.h"
#include "gh_level.h"
#include "gh_live.h"
#include "gh_monster.h"
#include "gh_moon.h"
#include "gh_rpg.h"
#include "gh_save.h"
#include "gh_turn.h"

#include <stdlib.h>

#include "doomdef.h"
#include "doomstat.h"
#include "gh_engine.h"
#include "d_player.h"
#include "p_local.h"
#include "p_spec.h"
#include "r_data.h"
#include "r_main.h"
#include "r_state.h"
#include "s_sound.h"
#include "sounds.h"
#include "z_zone.h"

#define HATCH_DEEP 24           // a step down, so it can be walked both ways

static int s_arriving = -1;     // gate of the level that is loading

const char *GH_PlaceName(void)
{
    return gh_run.place == PLACE_CRATER_CAVE || gh_run.place == PLACE_MOON_CAVE ? gh_moons[gh_run.look].cave : NULL;
}

const char *GH_WhereName(void)
{
    return gh_run.place == PLACE_SHIP ? "Aboard the ship" : GH_PlaceName() ? GH_PlaceName() : gh_moons[gh_run.look].name;
}

static sector_t *SectorOf(int cx, int cy)
{
    return R_PointInSubsector(GH_CellCentreOf(cx, 0), GH_CellCentreOf(cy, 1))->sector;
}

static int Opened(int place) { return gh_run.opened >> place & 1; }

int GH_GateHere(int cx, int cy)
{
    int i;
    for (i = 0; i < gh_map.ngates; i++)
        if (gh_map.gates[i].x == cx && gh_map.gates[i].y == cy)
            return gh_map.gates[i].hatch && !Opened(gh_map.gates[i].place) ? -1 : i;
    return -1;
}

void GH_Travel(int gate)
{
    const gh_gate_t *g = &gh_map.gates[gate];
    player_t *p = &players[consoleplayer];
    GH_KeepWorld(gh_run.place);
    s_arriving = g->gate;
    gh_run.place = g->place;
    p->powers[pw_allmap] = 0;           // kept with the place
    S_StartSound(NULL, sfx_doropn);
    gameaction = ga_loadlevel;
}

int GH_Arriving(void) { return s_arriving >= 0; }
void GH_ForgetPlaces(void) { s_arriving = -1; GH_DropWorlds(); }

void GH_PlaceReady(void)
{
    int i, k, side;
    for (i = 0; i < gh_map.ngates; i++)
    {
        const gh_gate_t *g = &gh_map.gates[i];
        sector_t *s;
        if (!g->hatch || !Opened(g->place))
            continue;
        s = SectorOf(g->x, g->y);
        s->floorheight = (gh_map.c[g->y][g->x].floor - HATCH_DEEP) * FRACUNIT;
        s->floorpic = R_FlatNumForName("FLAT4");
        s->lightlevel = 112;
        for (k = 0; k < s->linecount; k++)      // it was level when it was built, so its sides were left bare
        {
            line_t *l = s->lines[k];
            for (side = 0; side < 2; side++)
                if (l->sidenum[side] != (short)-1 && sides[l->sidenum[side]].sector == s)
                    sides[l->sidenum[side]].bottomtexture = R_TextureNumForName("SUPPORT3");
        }
    }
}

void GH_Arrive(void)
{
    const gh_gate_t *g = &gh_map.gates[s_arriving];
    mobj_t *mo = players[consoleplayer].mo;
    int cx = g->ax, cy = g->ay, r, x, y, from;

    if (!GH_RestoreWorld(gh_run.place))
        GH_ArmsStock();
    if (g->hatch && !Opened(g->place))
    {
        gh_run.opened |= 1 << g->place;
        GH_Log(gh_run.look == MOON_OCHRE ? "The hatch falls open. You are above the outpost." : "The hatch falls open. You are above the beacon.");
    }
    GH_PlaceReady();
    // Something may have wandered onto the spot: then the nearest free one.
    for (r = 1; r < 5 && GH_CellHeld(cx, cy); r++)
        for (y = g->ay - r; y <= g->ay + r; y++)
            for (x = g->ax - r; x <= g->ax + r; x++)
                if (GH_CellHeld(cx, cy) && !GH_CellHeld(x, y) && GH_GateHere(x, y) < 0 && !gh_map.c[y][x].solid && !gh_map.c[y][x].door
                 && abs(gh_map.c[y][x].floor - gh_map.c[g->ay][g->ax].floor) <= 24)
                    cx = x, cy = y;
    GH_Place(mo, GH_CellCentreOf(cx, 0), GH_CellCentreOf(cy, 1));
    mo->z = mo->floorz;
    mo->momx = mo->momy = mo->momz = 0;
    mo->angle = (angle_t)(g->angle / 90) << 30;
    gh_run.lastx = gh_run.markx = mo->x;
    gh_run.lasty = gh_run.marky = mo->y;
    P_CalcHeight(&players[consoleplayer]);
    GH_Resume(g->angle / 90);
    s_arriving = -1;
    GH_LiveNewFloor();
    from = GH_PlaceName() != NULL;
    if (from)
        GH_Log("%s.", GH_PlaceName());
    GH_Notice(GH_WhereName(), "");
}

// Every sealed slab of the place goes up for good.
void GH_OpenSeals(void)
{
    int x, y;
    for (y = 0; y < gh_map.h; y++)
        for (x = 0; x < gh_map.w; x++)
        {
            sector_t *s;
            vldoor_t *d;
            if (gh_map.c[y][x].solid || gh_map.c[y][x].door != DOOR_SEALED)
                continue;
            s = SectorOf(x, y);
            if (s->specialdata || s->ceilingheight > s->floorheight)
                continue;
            d = Z_Malloc(sizeof(*d), PU_LEVSPEC, 0);
            P_AddThinker(&d->thinker);
            s->specialdata = d;
            d->thinker.function.acp1 = (actionf_p1)T_VerticalDoor;
            d->sector = s;
            d->type = vld_open;
            d->direction = 1;
            d->speed = VDOORSPEED;
            d->topwait = VDOORWAIT;
            d->topheight = P_FindLowestCeilingSurrounding(s) - 4 * FRACUNIT;
            S_StartSound((mobj_t *)&s->soundorg, sfx_seal);
        }
}
