// Gridhollow: the ship between two moons (see gh_ship.c).
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.

#ifndef GH_SHIP_H
#define GH_SHIP_H

void GH_ShipLevel(void);            // fills gh_map with the cabin
int GH_Aboard(void);
void GH_ShipTic(void);              // from GH_TurnTic while he is aboard: the camera and the radio
int GH_ShipBusy(void);              // something still moves: don't put the page to sleep
void GH_ShipForget(void);           // the level is going away
void GH_VaultSkip(void);            // one that begins at the bottom of the stairs of a vault
void GH_LastSkip(int off);          // or on the last moon: where he lands, or where he leaves
void GH_ShipLend(void);             // and the gear for that
void GH_ShipSkip(void);             // a new game that begins as the ship leaves, for trying things out

// The radio. One message is on at a time.
int GH_RadioUnheard(void);          // how many wait
void GH_RadioOpen(void);            // the next one that wasn't heard, or else all from the start
const char *GH_RadioFrom(void);
const char *GH_RadioText(void);
int GH_RadioShown(void);            // letters that have come in so far
const char *GH_RadioReply(int n);   // what he can say to it (0, 1), or NULL
void GH_RadioAnswer(int n);         // -1: nothing. The message counts as heard from here on
int GH_RadioMore(void);             // 1 if another one follows on its own
int GH_RadioHurry(void);            // the rest of it at once: 1 if there was a rest

// The workbench: one of three at every stop.
int GH_RefitOffer(int n);           // PK_*, or -1
int GH_RefitDone(void);             // what was fitted here, plus one
void GH_RefitTake(int pk);

void GH_ShipLook(int side);         // on the chart: 0 left, 1 right, 2 closer to the one looked at, -1 straight ahead
void GH_ShipLand(int which);        // down to that one of the two

#endif
