// Gridhollow saves: one slot, written between turns, deleted on death.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.

#ifndef GH_SAVE_H
#define GH_SAVE_H

int GH_SaveExists(void);
const char *GH_SaveSummary(void);  // "Floor 2, level 3"
void GH_SaveNow(void);             // only between turns; does nothing otherwise
int GH_SaveLoad(void);             // 1 if a saved run is being loaded
void GH_SaveApply(void);           // the level is up: put everything back
int GH_SavePending(void);          // a loaded run waits for its level
void GH_SaveDelete(void);
void GH_SaveSettings(void);
void GH_LoadSettings(void);
void GH_KeepWorld(int place);      // write down the live level, without the player
int GH_RestoreWorld(int place);    // put it back into the level just built; 0 if he was never there
void GH_DropWorlds(void);
void GH_DropWorld(int place);      // as if he had never been there
unsigned int GH_WorldHash(void);   // fingerprint of the live world, for tests

// The platform layer provides these. slot 0 = run, 1 = settings, 2 = no longer used.
void GH_PlatWrite(int slot, const void *data, int len);
int GH_PlatRead(int slot, void *data, int max); // bytes read, 0 = nothing there
void GH_PlatDelete(int slot);
unsigned int GH_PlatSeed(void);    // a fresh number for a new run

#endif
