// Gridhollow: engine functions the game calls that no engine header declares.
// Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
#ifndef GH_ENGINE_H
#define GH_ENGINE_H
#include "doomdef.h"
#include "d_event.h"
#include "d_player.h"
#include "am_map.h"
#include "g_game.h"
#include "i_system.h"
#include "p_local.h"

extern gameaction_t gameaction;
void A_FaceTarget(mobj_t *actor);
boolean P_GiveAmmo(player_t *player, ammotype_t ammo, int num);
void P_ExplodeMissile(mobj_t *mo);
void P_CalcHeight(player_t *player);
void G_PlayerFinishLevel(int player);
#endif
