// Gridhollow: how every game begins.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.

#ifndef GH_DAWN_H
#define GH_DAWN_H

#include "gh_relic.h"

#define DAWN_RELIC (RL_STRIKE * 3 + EL_FROST - 1)   // what he lands with (as in gh_run.rack)

enum { DAWN_NONE, DAWN_ON, DAWN_WOKEN, DAWN_PAST };  // gh_run.dawn

struct mobj_s;

void GH_BeginGame(int mode, unsigned int seed);     // what New game does
int GH_Dawn(void);                                  // still before that first fall?
void GH_DawnLand(void);                             // the surface stands: make it what it is this once
void GH_DawnTurn(void);                             // a turn, or a second, has passed
void GH_DawnTic(void);
int GH_DawnHarm(int damage);                        // of what comes for him
void GH_DawnFalls(void);                            // instead of GH_Fall
void GH_DawnAgain(void);                     // he has seen that he died: he lands once more
void GH_DawnWakes(void);                            // the ground is there again
const char *GH_DawnLine(int n);                     // for the screen after it, or NULL

#endif
