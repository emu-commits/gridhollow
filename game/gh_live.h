// Gridhollow full speed: Doom's own pace, with a world that waits for the thumbs.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.

#ifndef GH_LIVE_H
#define GH_LIVE_H

struct mobj_s;

// Furthest each stick axis goes, in the engine's own units: Doom's running
// speeds, and a turn of about 300 degrees a second.
#define GH_LIVE_FWD   50
#define GH_LIVE_SIDE  40
#define GH_LIVE_TURN  1600

int GH_Live(void);               // this run is at full speed

// The sticks: forward, right and left turn are positive. touching: a thumb is on one.
void GH_LiveStick(int fwd, int side, int turn, int touching);
void GH_LiveTap(void);           // one shot
int GH_LiveKey(int pressed, int key);   // 1 if the key was ours
int GH_NextWeapon(void);         // the next one owned that has ammo; 1 if it changes

int GH_LiveRunning(void);        // 0 = the world stands still
int GH_LiveTic(void);            // from GH_TurnTic: run this tic?
int GH_LiveCanSleep(void);
int GH_LiveAtRest(void);         // frozen, and nothing in motion that a save would lose
void GH_LiveRunFor(int tics);   // let something play out
void GH_LiveReset(void);
void GH_LiveUnsaved(void);       // save at the next pause
int GH_LiveDebug(int what);

// Engine hook (P_TryMove): rock that no foot may climb.
int GH_LiveNoFooting(struct mobj_s *mo, int x, int y, int floor);

// The way a shot goes: a little toward a monster that is almost in the sights.
unsigned int GH_LiveAim(struct mobj_s *mo, int range);

#endif
