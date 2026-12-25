// Gridhollow skies and globes, worked out by the game itself (see gh_sky.c).
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.

#ifndef GH_SKY_H
#define GH_SKY_H

#define GH_SKY_ROWS 192
#define GH_SKY_LINE 164             // the row that lies on the horizon of a moon
#define GH_SPACE_LINE 100           // and of the view from the ship
#define GH_CHART_COL 44             // the two moons on the chart: columns to either side of dead ahead

// Engine hook (r_plane.c): 1024 columns of GH_SKY_ROWS dots, or NULL for the level's own
// sky picture. Column 0 is due east, 256 north.
extern unsigned char *gh_sky;

void GH_SkyForget(void);
void GH_SkyMoon(int look, unsigned int seed);   // from the ground of that moon
void GH_SkySpace(int left, int right);          // from the ship: MOON_* ahead to either side, or -1

// A moon from space, lit from (sx, sy, sz): x right, y down, z towards the eye. A dot at
// x, y goes to dst[x * dx + y * dy], if it lies within w by h.
void GH_Globe(unsigned char *dst, int dx, int dy, int w, int h, float cx, float cy, float r, int look,
              float sx, float sy, float sz);
void GH_Stars(unsigned char *dst, int dx, int dy, int w, int h, int n, unsigned int seed);
int GH_NearestColour(int r, int g, int b);

#endif
