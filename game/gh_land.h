// Gridhollow open ground: what every surface is built with (gh_land.c).
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.

#ifndef GH_LAND_H
#define GH_LAND_H

#include "gh_level.h"

#define LAND_N 56
#define LAND_SKYTOP 640

enum { K_GROUND, K_CRAG, K_KEEP };      // K_KEEP: placed by hand, noise stays out

extern signed char land_h[LAND_N][LAND_N];      // height / 8
extern unsigned char land_kind[LAND_N][LAND_N];
extern unsigned char land_prop[LAND_N][LAND_N]; // cells that hold a thing

unsigned int LandHash(int x, int y, int salt);
int LandRnd(int x, int y, int salt, int n);
int LandNoise(int x, int y, int size, int salt);    // smooth, 0..255, with bumps about `size` cells wide
int LandDist(int x0, int y0, int x1, int y1);       // in tenths of a cell
int LandInside(int x, int y, int x0, int y0, int x1, int y1);
gh_cell_t *LandAt(int x, int y);

void LandSmooth(void);          // no step of more than 24 units between two cells of ground
void LandCrags(unsigned char (*high)[LAND_N]);  // rock rises away from the ground it stands on; `high`: more so here, or NULL
void LandSteepen(void);         // rock stays out of a step's reach of any ground beside it

void LandBlock(int x, int y, char ch);
void LandStamp(const char *const *rows, int nrows, int x0, int top);
void LandProp(int x, int y, int type, int angle);
void LandPlate(int x, int y, int floor, int flat);
void LandOnSlab(int cx, int cy, int type);
void LandPad(void);             // the landing pad and the ship on it: the same place on every moon
void LandPadAt(int ox, int oy, int up);         // another one, so many cells to the east and north of it, so many units higher
void LandRoofed(int x, int y, int floor, int ceil, int ff, int cf, int wall, int light);

#endif
