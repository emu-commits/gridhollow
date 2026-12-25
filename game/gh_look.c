// Gridhollow: look around without turning.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// Dragging the picture moves only the camera. The two numbers here are read
// when a frame is drawn and nowhere else: the player's body, facing, aim, the
// monsters, the dice, the map and the saved run never see them, and no tic
// runs. The page (web/shell.html) turns the drag into these numbers and brings
// them back to zero when the finger lifts.
//
// Doom can't tilt its camera, so looking up and down slides the horizon
// instead (R_SetupFrame). Walls stay upright, which looks right up to about
// half a screen; GH_LOOK_ROWS stops it there.
//
// The gun belongs to the body, so it stays pointed ahead: it slides out of the
// picture as the camera turns away, and back in when it returns.

#include "gh_look.h"
#include "gh_live.h"
#include "gh_turn.h"
#include "gh_ui.h"

#include "doomstat.h"

int gh_look_yaw = 0;
int gh_look_rows = 0;

int GH_CanLook(void)
{
    return GH_GridActive() && GH_UiScreen() == UI_NONE && !automapactive && !GH_Live();
}

static int Clamp(int v, int max) { return v > max ? max : v < -max ? -max : v; }

int GH_Look(int yaw, int rows)
{
    if (GH_SceneActive() || gh_cam.on)
        return 0;           // the camera is busy
    if (!GH_CanLook())
        yaw = rows = 0;
    yaw = Clamp(yaw, 32768);
    rows = Clamp(rows, GH_LOOK_ROWS);
    if (yaw == gh_look_yaw && rows == gh_look_rows)
        return 0;
    gh_look_yaw = yaw;
    gh_look_rows = rows;
    return 1;
}

void GH_LookCheck(void)
{
    if (!GH_CanLook() && !GH_SceneActive() && !gh_cam.on)
        gh_look_yaw = gh_look_rows = 0;
}

int GH_LookGunX(void)
{
    // In step with the middle of the scene: 160 pixels to a radian.
    return gh_look_yaw * 201 / 13107;
}

int GH_LookGunY(void)
{
    // Down as the camera looks up. Never up: the art ends at the screen's edge.
    return gh_look_rows > 0 ? gh_look_rows : 0;
}
