// Gridhollow places: a moon's surface and what lies under it, and the ways between them.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.

#ifndef GH_PLACE_H
#define GH_PLACE_H

// Saved (gh_run.place): new ones go at the end.
enum { PLACE_SURFACE, PLACE_CRATER_CAVE, PLACE_MOON_CAVE, PLACE_SHIP, PLACE_VAULT, PLACE_DEEP, PLACE_EXIT, NUM_PLACES };

const char *GH_PlaceName(void);      // of a place under the ground; NULL on the surface
const char *GH_WhereName(void);      // of wherever he is: a cave, a moon, the ship
void GH_CraterCave(void);            // fills gh_map (gh_cave.c)
void GH_MoonCave(void);              // the same, another one for every moon but the first
void GH_DeepCave(void);              // and what lies under the beacon, on every moon
void GH_Vault(void);                 // the deep vault (gh_vault.c)
extern int gh_vault_last;            // the room before its hall, by gh_cell_t.room

int GH_GateHere(int cx, int cy);     // the gate that takes whoever stands in this cell, or -1
void GH_Travel(int gate);            // leave by this gate: the place is kept as it stands
void GH_Wake(void);                  // after a death: to the surface, where gh_run.wake says
int GH_Arriving(void);               // a journey waits for its level
void GH_Arrive(void);                // the level is up: put it back as it was, and come out
void GH_PlaceReady(void);            // after any arrival or load: open what has been opened
void GH_OpenSeals(int y0, int y1);   // the slabs of this place, in these rows, grind up and stay up
void GH_LampLit(void);               // the beacon burns: how its pad looks then
void GH_PlaceSweep(void);            // takes away what older versions of the game had put in a level
void GH_ForgetPlaces(void);          // a new run

#endif
