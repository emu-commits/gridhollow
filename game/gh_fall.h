// Gridhollow: what taking a relic brings down on him, and what dying costs.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.

#ifndef GH_FALL_H
#define GH_FALL_H

struct mobj_s;

// Tuning; see tests/play.c for how it is measured. Percent for every mark.
#ifndef MARK_TOUGH
#define MARK_TOUGH   20             // creatures take more
#define MARK_FIERCE  18             // and do more harm
#endif
#define MARK_FINDS   6              // and leave something better when they die
#define MARKS_HUNTED 3              // with this many the hunter comes

// A moon begins and ends.
void GH_FallLand(void);             // he is on his way down to a new moon: nothing taken, nothing owed
void GH_FallPrints(int x, int y);   // from this cell of the surface on to the vault
void GH_FallNote(void);             // and stands on it: remember what he brought
void GH_FallLeave(void);            // the ship is away: what he left behind is gone

// Places.
void GH_FallArrive(int fresh);      // he comes into one; fresh: for the first time as it stands now
void GH_FallDepart(void);           // and leaves it
void GH_FallTic(void);              // every tic the world runs
void GH_FallTurn(void);             // every turn or second

// Relics.
int GH_FallTouch(struct mobj_s *relic, int which);   // he takes one (RL_* x 3 + EL_* - 1); 1 if it was his own

// Fights.
int GH_FallTough(void);             // percent
int GH_FallFierce(void);
int GH_FallHarm(struct mobj_s *source, int damage);  // more, if it wears what was his
void GH_FallKill(struct mobj_s *t);
void GH_FallBy(struct mobj_s *source);               // this is about to kill him (NULL: nobody did)

// Dying.
int GH_Fall(void);                  // the body lies still: 1 if he gets another go
void GH_FallWoken(void);            // he is back on the surface
const char *GH_FellLine(int n);     // for the screen after it: lines 0, 1, ...; NULL past the last

// Steps from there to every cell he can walk; and what that says of one of them.
void GH_FallWays(int x, int y);
int GH_FallWay(int x, int y);

#endif
