// Gridhollow: the keepers of the vaults that are not the one with the club (gh_keeper.c).
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.

#ifndef GH_BOSS_H
#define GH_BOSS_H

struct mobj_s;

int GH_IsKeeper(int type);                  // one of those that stand before a beacon
int GH_KeeperOf(int look);                  // whose vault is it? An editor number
int GH_BossMoves(struct mobj_s *mo);        // full speed: 1 if it does something of its own now
int GH_BossStrikes(struct mobj_s *mo);      // its blow lands; 0 if that is for others to work out
void GH_Shake(struct mobj_s *mo, int n);     // the floor jumps, and fire runs out along it in n directions
int GH_Rage(struct mobj_s *mo);             // 0..2: how many thirds of it are gone

// For whoever fights like one of them (all but the first at full speed only).
void GH_Quake(struct mobj_s *mo, unsigned int angle);
struct mobj_s *GH_Shot(struct mobj_s *mo, int type, unsigned int angle, int percent);   // of its own speed
int GH_Far(struct mobj_s *a, struct mobj_s *b);
int GH_InReach(struct mobj_s *mo, struct mobj_s *t, int reach);    // units from its edge

#endif
