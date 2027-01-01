// Gridhollow scenes: short films played by the game itself (see gh_scene.c).
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.

#ifndef GH_SCENE_H
#define GH_SCENE_H

// A camera of its own, for the engine (R_SetupFrame). Off, the player's eyes serve.
typedef struct
{
    int on;
    int x, y, z;                 // 16.16, as everywhere in the engine
    unsigned int angle;
    int gun;                     // show the player's gun
} gh_cam_t;
extern gh_cam_t gh_cam;

void GH_SceneArm(void);          // a run starts from the menu: play its level's scene, if it has one
void GH_SceneFloorStarted(void); // the player stands in the level: an armed scene begins
void GH_SceneArmLeave(void);     // or it opens with the ship leaving, for trying things out
void GH_SceneLand(void);         // the landing, now
int GH_SceneHome(void);          // the ship leaves the last one, and GH_FlyHome's end follows
int GH_SceneOn(void);            // somebody goes on down, and GH_WalkOn follows
int GH_SceneLeave(void);         // the ship leaves this moon, and GH_LeaveMoon follows; 0: no scene here
void GH_SceneForget(void);       // the level is going away
int GH_SceneActive(void);
int GH_SceneTic(void);           // from GH_TurnTic: 1 while a scene plays (the world waits)
void GH_SceneSkip(void);
int GH_SceneAt(void);            // tics into the scene
const char *GH_SceneCaption(void);
int GH_SceneHushed(void);        // not a word on the screen, not even how to skip it

// Input while a scene plays. A key skips it; so does a tap on either stick. A thumb
// that stays down doesn't: it is only waiting to run.
int GH_SceneKey(int pressed);    // 1 if the scene took the key
void GH_SceneTouch(int touching);

// Engine hooks (engine/r_things.c) and gh_ui.c.
struct vissprite_s;
void GH_SceneSprites(void);      // add the scene's own pictures to this view
void GH_SceneSky(int x, int y0, int y1);     // sky was drawn there
void GH_SceneDraw(const struct vissprite_s *vis, const short *floorclip, const short *ceilclip);
int GH_ScenePaint(void);         // the scene paints the whole view itself now: 1 if it did
int GH_SceneDark(void);          // 0..31: how far the view is faded to black

#endif
