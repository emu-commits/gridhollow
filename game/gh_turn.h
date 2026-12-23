// Gridhollow turn engine: grid-step movement and the paused world.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.

#ifndef GH_TURN_H
#define GH_TURN_H

// Tuning. One grid cell is 64x64 map units (one floor flat).
#define GH_CELL        64   // map units per cell
#define GH_STEP_TICS    8   // a step (and every other action) runs the world this many tics (~0.23 s)
#define GH_ROT_TICS     6   // a 90-degree turn glides over this many tics
#define GH_TURNING_COSTS_TIME 0 // 0: turning on the spot is free and the world stays paused

// Platform input hook. Call for every key event before the engine sees it.
// Returns 1 if the turn engine took the event (the engine must not see it).
int GH_FilterKey(int pressed, int doomkey);

// Engine hook, called from P_Ticker each tic in a level. Returns nonzero if
// the world (player, monsters, projectiles, doors) should advance this tic.
int GH_TurnTic(void);

// Switch to weapon wp (weapontype_t) if the player owns it; takes one turn.
// Returns 1 if the switch was queued.
int GH_SelectWeapon(int wp);

// Platform hook: nonzero when nothing will change until the next key event,
// so the platform can stop running tics and stop drawing.
int GH_CanSleep(void);

// Test/debug read-out (see tests/smoke.mjs).
int GH_DebugState(int what);

#endif
