// Gridhollow: look around without turning (see gh_look.c).
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.

#ifndef GH_LOOK_H
#define GH_LOOK_H

#include "gh_scene.h"

#define GH_LOOK_ROWS 84          // furthest the horizon moves up or down, in rows

extern int gh_look_yaw;          // camera turned left of the player's facing, 65536 = full circle
extern int gh_look_rows;         // horizon moved down the screen (looking up), in rows

int GH_CanLook(void);            // in a level, no screen or map in front, alive
int GH_Look(int yaw, int rows);  // returns 1 if the picture changed and should be drawn again
void GH_LookCheck(void);         // look ahead again if looking is no longer possible

// Engine hooks (engine/r_main.c, r_segs.c, r_things.c).
#define GH_LOOKING() (gh_look_yaw || gh_look_rows || gh_cam.on)
int GH_LookGunX(void);           // screen pixels the gun slides right
int GH_LookGunY(void);           // and down

#endif
