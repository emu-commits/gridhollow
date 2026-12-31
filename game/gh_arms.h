// Gridhollow arms: two weapons carried at a time, and what the fallen leave for them.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.

#ifndef GH_ARMS_H
#define GH_ARMS_H

struct mobj_s;
struct player_s;

int GH_ArmsCarried(void);               // weapons he carries, bare hands not counted
int GH_ArmsFull(void);                  // no room for another. Never on the test levels
int GH_ArmsOut(void);                   // the one he would lay down for another (weapontype_t)
int GH_ArmsOther(void);                 // the one that isn't in his hand, or -1

int GH_ArmsTouch(struct mobj_s *mo, int wp);  // he walked over one: 1 it is his now, 0 it goes Doom's way, -1 it stays
int GH_ArmsAhead(int *wp);              // he stands before one he has no room for: which?
int GH_ArmsHold(void);                  // 0..100, how long he has stood on it; at 100 they change places
void GH_ArmsTic(int running);           // full speed, every tic. running 0: the world stands still
int GH_ArmsBusy(void);                  // he has just stopped on one: don't put the page to sleep
void GH_ArmsTurn(void);                 // in turns, after each
void GH_ArmsNewLevel(void);

void GH_ArmsStock(void);                // a new place: more of the ammunition that fits what he carries
int GH_ArmsKill(struct mobj_s *t);      // what a fallen creature leaves. 1: nothing more from the engine
void GH_ArmsSupply(struct mobj_s *t, int percent);  // the same, by chance or for certain
void GH_ArmsTrim(struct player_s *p);   // a save from when he carried them all: the best two stay

int GH_ArmsType(int wp);        // how it lies on the floor: a mobjtype_t, or -1

#endif
