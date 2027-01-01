// Gridhollow: what a deep vault has that nothing else has. Its keeper, and the hunter.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.

#ifndef GH_KEEPER_H
#define GH_KEEPER_H

struct mobj_s;

void GH_KeeperSlam(struct mobj_s *mo);       // its club comes down (gh_rpg.c: all attacks start there)
void GH_KeeperCall(struct mobj_s *mo);       // is it time to call for help?
void GH_KeeperDies(struct mobj_s *mo);       // from GH_OnKill
struct mobj_s *GH_Rival(void);               // whose health the screen shows, or NULL
int GH_FullOf(struct mobj_s *mo);            // the most health this one has
#ifndef GH_LAST_HEALTH
#define GH_LAST_HEALTH 120         // the last one's, in hundredths of any other's
#endif
int GH_KeeperFirst(void);                   // the one of the beginning and the end
int GH_TypeOf(int ednum);                    // mobjtype_t of a Doom editor number, or -1

unsigned char *GH_KeeperTint(struct mobj_s *mo);     // the colours it is seen in; NULL for its own
void GH_KeeperInit(void);

#endif
