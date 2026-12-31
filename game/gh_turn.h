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
// Returns 1 if the game took the event (the engine must not see it). May change
// the key to the one the engine knows it by.
int GH_FilterKey(int pressed, int *doomkey);

// Engine hook, called from P_Ticker each tic in a level. Returns nonzero if
// the world (player, monsters, projectiles, doors) should advance this tic.
int GH_TurnTic(void);

// Switch to weapon wp (weapontype_t) if the player owns it; takes one turn.
// Returns 1 if the switch was queued.
int GH_TurnWaited(void);         // he spent the last turn standing there
int GH_SelectWeapon(int wp);

void GH_Ticker(void);            // engine hook: every tic in a level, after the world
void GH_LevelComing(void);       // a level is about to load; the old body is gone
void GH_QueueItem(int item);     // use a bag item as the next action
int GH_BetweenTurns(void);       // the world is at rest and may be saved
int GH_GetFacing(void);
void GH_Resume(int facing);      // gh_save.c has put a saved world back
int GH_Blink(void);              // jump the player to a random far cell

// Platform hook: nonzero when nothing will change until the next key event,
// so the platform can stop running tics and stop drawing.
int GH_CanSleep(void);
void GH_HurryDoors(void);        // open faster than Doom's two seconds
void GH_DoorsUp(void);

// Test/debug read-out and helpers (see tests/smoke.mjs).
int GH_DebugState(int what);
int GH_DebugOp(int op, int arg);

// Shared with the monster code (game/gh_monster.c). Positions are fixed_t.
struct mobj_s;
int GH_GridActive(void);
int GH_CellOf(int v, int axis);              // cell index of a map coordinate (axis 0 = x, 1 = y)
int GH_CellCentreOf(int cell, int axis);     // map coordinate of a cell's centre
void GH_PlayerDest(int *x, int *y);          // where the player will stand when this turn ends
int GH_PathClear(struct mobj_s *mo, int x, int y);
int GH_GlideTo(struct mobj_s *mo, int x, int y);
void GH_Place(struct mobj_s *mo, int x, int y);
int GH_Ease(int t, int n);

#endif
