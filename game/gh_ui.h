// Gridhollow screens: HUD, message log, menus, bag, level-up, win and death.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.

#ifndef GH_UI_H
#define GH_UI_H

enum
{
    UI_NONE, UI_TITLE, UI_TESTS, UI_PAUSE, UI_BAG, UI_LOG, UI_HELP,
    UI_DEAD, UI_WON, UI_CONFIRM, UI_SETTINGS, UI_CREDITS,
    // Aboard the ship: the round of it, the radio, the workbench, the relics, the chart, one moon.
    UI_SHIP, UI_RADIO, UI_REFIT, UI_RACK, UI_CHART, UI_LAND,
    UI_AGAIN,                    // before the other ship takes him back to the first moon
    UI_COUNT
};

// Layout. The small layout is for 320x170 screens with square pixels.
extern int gh_small;             // set before start-up, or with GH_SetSmall
void GH_SetSmall(int on);
int GH_ScreenRows(void);         // rows of the frame that are used: 200 or 170
int GH_ViewRows(void);           // rows of the 3D view: 160 or 136

void GH_UiInit(void);            // engine hook: start at the title screen
void GH_UiOpen(int screen);
int GH_UiScreen(void);           // UI_NONE while playing
int GH_UiKey(int pressed, int key);  // 1 if the screens took the key
void GH_UiTap(int x, int y);     // tap at frame pixel x, y while a screen is open
int GH_UiCanGoBack(void);        // the open screen can be closed
int GH_UiHasMenu(void);          // it can't, but the pause menu opens on top of it
int GH_UiSelection(void);        // for tests: highlighted row
int GH_UiRows(void);             // for tests: number of rows
void GH_Drawer(void);            // engine hook: after the 3D view or automap
int GH_ReplacesPage(void);       // engine hook: 1 = GH_Drawer draws the whole frame

#endif
