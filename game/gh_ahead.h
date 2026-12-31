// Gridhollow: the one ahead of him.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.

#ifndef GH_AHEAD_H
#define GH_AHEAD_H

struct mobj_s;

int GH_Ahead(void);                         // is there anybody at the end of the road?
void GH_AheadLand(void);                    // he has just landed: what they left, or where they walk
void GH_AheadTic(void);
int GH_AheadLeft(void);                     // the weapon that stands at the fifth camp (wp_*), or -1
void GH_AheadCamp(void);                    // he stands by the last one
void GH_AheadLight(void);                   // and on the last beacon: it burns

// The fight.
int GH_AheadMoves(struct mobj_s *mo);       // as GH_BossMoves
int GH_AheadHarm(struct mobj_s *mo, int missile, int damage);   // what a shot of theirs does; missile 0: a blow
void GH_AheadHurt(struct mobj_s *mo);       // they were hit, and still stand
void GH_AheadFalls(struct mobj_s *mo);

#endif
