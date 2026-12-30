// Gridhollow full speed: Doom's own pace, with a world that waits for the thumbs.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// How it works
// - A run whose mode has MODE_LIVE set skips the turn engine: the player moves,
//   turns and shoots with Doom's own code, and monsters use Doom's own chase.
//   Levels, stats, items, XP and saves are the same as in the turn-based runs.
// - The world runs only while a thumb is on a stick or a key is held. Lift, and
//   everything stops where it is: monsters, shots in the air, doors. A tap on
//   fire, use or a weapon change runs it just long enough to happen.
// - The sticks set the player's command straight (GH_LiveStick); the page turns
//   thumbs into numbers (makeSticks in web/shell.html). Keys do the same.
// - While it stands still nothing is drawn, and the run is saved.
// - A medkit or stimpack from the bag is used by itself when health runs low.
// - Shots bend up to about 7 degrees toward a monster in sight, since a thumb
//   on glass is less exact than a mouse.

#include "gh_live.h"
#include "gh_arms.h"
#include "gh_ship.h"
#include "gh_level.h"
#include "gh_monster.h"
#include "gh_place.h"
#include "gh_relic.h"
#include "gh_rpg.h"
#include "gh_save.h"
#include "gh_scene.h"
#include "gh_turn.h"
#include "gh_ui.h"

#include "doomdef.h"
#include "doomkeys.h"
#include "doomstat.h"
#include "gh_engine.h"
#include "d_event.h"
#include "d_items.h"
#include "d_player.h"
#include "p_local.h"
#include "p_spec.h"
#include "r_main.h"

static int s_fwd, s_side, s_turn, s_touching;
enum { K_FWD, K_BACK, K_LEFT, K_RIGHT, K_TURNL, K_TURNR, K_WAIT, K_FIRE, NUM_K };
static int s_key[NUM_K];
static int s_keyturn;           // tics a turn key has been down: starts slow, like Doom's
static int s_shots;             // taps still to fire
static int s_shotwait;          // give up on a tap after this many tics
static int s_use;               // press use on the next tic
static int s_run;               // tics the world still runs by itself
static int s_ran;               // the world has moved since the last save
static int s_second;            // tics into the current second

static player_t *P(void) { return &players[consoleplayer]; }

int GH_Live(void) { return gh_run.active && (gh_run.mode & MODE_LIVE) != 0; }

void GH_LiveReset(void)
{
    int i;
    for (i = 0; i < NUM_K; i++)
        s_key[i] = 0;
    s_fwd = s_side = s_turn = s_touching = 0;
    s_shots = s_use = s_run = s_keyturn = 0;
}

void GH_LiveNewFloor(void) { s_second = 0; GH_ArmsNewLevel(); }

static int Limit(int v, int max) { return v > max ? max : v < -max ? -max : v; }

void GH_LiveStick(int fwd, int side, int turn, int touching)
{
    s_fwd = Limit(fwd, GH_LIVE_FWD);
    s_side = Limit(side, GH_LIVE_SIDE);
    s_turn = Limit(turn, GH_LIVE_TURN);
    s_touching = touching != 0;
    GH_SceneTouch(s_touching);
}

void GH_LiveTap(void)
{
    if (GH_SceneActive())
    {
        GH_SceneSkip();
        return;
    }
    // One more can wait while the gun is busy, so quick taps all count.
    if (s_shots == 0)
        gh_shot_done = 0;
    if (s_shots < 2)
        s_shots++;
    s_shotwait = 50;
}

static int KeyFor(int key)
{
    switch (key)
    {
        case KEY_UPARROW: case 'w': return K_FWD;
        case KEY_DOWNARROW: case 's': return K_BACK;
        case KEY_STRAFE_L: case 'a': case ',': return K_LEFT;
        case KEY_STRAFE_R: case 'd': case '.': return K_RIGHT;
        case KEY_LEFTARROW: case 'q': return K_TURNL;
        case KEY_RIGHTARROW: case 'e': return K_TURNR;
        case 'z': case 'x': return K_WAIT;
        case KEY_FIRE: case 'f': return K_FIRE;
        default: return -1;
    }
}

int GH_LiveKey(int pressed, int key)
{
    int k = KeyFor(key);
    if (!pressed)
    {
        if (k >= 0)
            s_key[k] = 0;
        return k >= 0;
    }
    if (!GH_GridActive() || automapactive)
        return k >= 0;
    if (k >= 0)
    {
        s_key[k] = 1;
        if (k == K_FIRE)
            GH_LiveTap();       // even the shortest press gets its shot
        return 1;
    }
    if (key == KEY_USE || key == ' ')
    {
        s_use = 1;
        return 1;
    }
    return 0;
}

int GH_NextWeapon(void)
{
    static const int order[] = { wp_fist, wp_chainsaw, wp_staff, wp_blade, wp_brand, wp_pistol, wp_wand, wp_eye, wp_shotgun,
                                 wp_crossbow, wp_chaingun, wp_scepter, wp_skull, wp_missile, wp_plasma, wp_bfg };
    const int n = sizeof(order) / sizeof(order[0]);
    player_t *p = P();
    int now = p->pendingweapon != wp_nochange ? p->pendingweapon : p->readyweapon, i, k;

    if (GH_SceneActive())
        return 0;
    for (i = 0; i < n && order[i] != now; i++) {}
    for (k = 1; k < n; k++)
    {
        int wp = order[(i + k) % n];
        ammotype_t a = weaponinfo[wp].ammo;
        if (!p->weaponowned[wp] || (a != am_noammo && p->ammo[a] < GH_ShotCost(wp)))
            continue;
        if (wp == wp_fist && (p->weaponowned[wp_chainsaw] || p->weaponowned[wp_staff]
                          || p->weaponowned[wp_blade] || p->weaponowned[wp_brand]))
            continue;
        if (wp == wp_blade && p->weaponowned[wp_brand])
            continue;           // the same blade, but burning
        if (wp == (int)p->readyweapon)
        {
            p->pendingweapon = wp_nochange;     // all the way round
            return 0;
        }
        return GH_SelectWeapon(wp);
    }
    return 0;
}

// ---------------------------------------------------------------------------

static int Moving(actionf_p1 fn)
{
    thinker_t *th;
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
        if (th->function.acp1 == fn)
            return 1;
    return 0;
}

static int DoorMoving(int up_only)
{
    thinker_t *th;
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
        if (th->function.acp1 == (actionf_p1)T_VerticalDoor)
        {
            vldoor_t *d = (vldoor_t *)th;
            if (d->direction == 1 || (!up_only && d->direction == -1))
                return 1;
        }
    return 0;
}

// The gun is on its way down or up.
static int Switching(player_t *p)
{
    const state_t *s = p->psprites[ps_weapon].state;
    const weaponinfo_t *w = &weaponinfo[p->readyweapon];
    return p->pendingweapon != wp_nochange || s == &states[w->upstate] || s == &states[w->downstate];
}

int GH_LiveRunning(void)
{
    player_t *p = P();
    int i;
    if (!GH_GridActive() || GH_UiScreen() != UI_NONE || automapactive)
        return 0;
    if (s_touching || s_run > 0 || s_shots > 0 || s_use || Switching(p)
     || p->psprites[ps_flash].state != NULL)
        return 1;
    for (i = 0; i < NUM_K; i++)
        if (s_key[i])
            return 1;
    return 0;
}

int GH_LiveAtRest(void)
{
    if (GH_Aboard())
        return 1;               // nothing moves there but the camera
    return !GH_LiveRunning() && !DoorMoving(0)
        && !Moving((actionf_p1)T_MoveFloor) && !Moving((actionf_p1)T_PlatRaise) && !Moving((actionf_p1)T_MoveCeiling);
}

void GH_LiveUnsaved(void) { s_ran = 1; }

int GH_LiveCanSleep(void)
{
    if (automapactive)
        return 1;
    // Red and gold flashes fade out first.
    return !GH_LiveRunning() && !s_ran && !GH_ArmsBusy() && P()->damagecount <= 0 && P()->bonuscount <= 0;
}

static void Second(void)
{
    // Things that count in turns count in seconds here.
    if (++s_second < TICRATE)
        return;
    s_second = 0;
    GH_EndTurn();
}

int GH_LiveTic(void)
{
    player_t *p = P();
    int turn, attack;

    p->cmd.forwardmove = p->cmd.sidemove = 0;
    p->cmd.angleturn = 0;
    p->cmd.buttons = 0;

    if (GH_UiScreen() != UI_NONE || automapactive)
    {
        GH_LiveReset();         // whatever the thumbs were doing is over
        return 0;
    }
    if (!GH_LiveRunning())
    {
        if (p->damagecount > 0)
            p->damagecount = p->damagecount > 6 ? p->damagecount - 3 : 0;
        if (p->bonuscount > 0)
            p->bonuscount--;
        GH_ArmsTic(0);          // did he stop for a weapon?
        if (s_ran)
        {
            s_ran = 0;
            GH_SaveNow();       // does nothing while a door is on the move
        }
        return 0;
    }

    s_ran = 1;
    if (s_run > 0)
        s_run--;

    // Nobody opens a bag in a running fight: healing helps itself.
    if (p->health > 0 && p->health * 100 < gh_run.maxhp * 35)
        if (!GH_UseItem(IT_MEDKIT))
            GH_UseItem(IT_STIM);

    // Has the tapped shot gone off?
    if (gh_shot_done)
    {
        gh_shot_done = 0;
        if (s_shots > 0)
            s_shots--;
    }
    if (s_shots > 0 && --s_shotwait <= 0)
        s_shots = 0;
    attack = s_shots > 0 || s_key[K_FIRE];

    turn = s_turn;
    if (s_key[K_TURNL] || s_key[K_TURNR])
    {
        s_keyturn++;
        turn += (s_key[K_TURNL] - s_key[K_TURNR]) * (s_keyturn < 6 ? 400 : 1100);
    }
    else
        s_keyturn = 0;
    p->cmd.forwardmove = Limit(s_fwd + (s_key[K_FWD] - s_key[K_BACK]) * GH_LIVE_FWD, GH_LIVE_FWD) * GH_LIVE_PUSH / GH_LIVE_FWD;
    p->cmd.sidemove = Limit(s_side + (s_key[K_RIGHT] - s_key[K_LEFT]) * GH_LIVE_SIDE, GH_LIVE_SIDE) * GH_LIVE_PUSH / GH_LIVE_FWD;
    p->cmd.angleturn = Limit(turn, GH_LIVE_TURN);
    if (gh_run.chill > 0)               // cold to the bone (gh_fall.c)
    {
        p->cmd.forwardmove = p->cmd.forwardmove * 3 / 5;
        p->cmd.sidemove = p->cmd.sidemove * 3 / 5;
    }
    if (attack)
        p->cmd.buttons |= BT_ATTACK;
    if (s_use)
    {
        s_use = 0;
        p->usedown = false;
        p->cmd.buttons |= BT_USE;
        if (s_run < 4)
            s_run = 4;
    }
    // An opening door gets to finish.
    GH_HurryDoors();
    if (DoorMoving(1) && s_run < 1)
        s_run = 1;

    // Frozen monsters (the frost skull) keep still.
    GH_MonstersLiveTic(s_second);
    if (leveltime % 8 == 0)
        GH_MonstersWake();
    Second();
    if (gameaction != ga_nothing || p->health <= 0)
        return 1;
    GH_CheckExit();
    if (gh_run.over)
    {
        GH_SaveDelete();
        GH_UiOpen(UI_WON);
        return 0;
    }
    if (gameaction == ga_nothing)
    {
        GH_RelicTic();
        GH_ArmsTic(1);
    }
    return gameaction == ga_nothing;
}

void GH_LiveRunFor(int tics)
{
    if (s_run < tics)
        s_run = tics;
}

int GH_LiveNoFooting(mobj_t *mo, int x, int y, int floor)
{
    // Natural rock is built in small steps, which would make every crag a
    // staircase. No stepping up inside a rock's cell, and no dropping onto its
    // top; its foot, where the corners are cut off, is plain ground.
    const gh_cell_t *c;
    int cx, cy;
    if (!GH_Live() || (mo->flags & (MF_MISSILE | MF_FLOAT)))
        return 0;
    cx = GH_CellOf(x, 0);
    cy = GH_CellOf(y, 1);
    if (cx < 0 || cy < 0 || cx >= gh_map.w || cy >= gh_map.h)
        return 1;
    c = &gh_map.c[cy][cx];
    return c->land == LAND_CRAG && (floor > mo->z || floor >= c->floor << FRACBITS);
}

unsigned int GH_LiveAim(mobj_t *mo, int range)
{
    // Straight ahead first, then wider and wider to both sides.
    int k;
    for (k = 0; k <= 10; k++)
    {
        angle_t an = mo->angle + (k & 1 ? 1 : -1) * ((k + 1) / 2) * (ANG45 / 32);
        P_AimLineAttack(mo, an, range);
        if (linetarget && linetarget->health > 0)
            return R_PointToAngle2(mo->x, mo->y, linetarget->x, linetarget->y);
    }
    return mo->angle;
}

int GH_LiveDebug(int what)
{
    switch (what)
    {
        case 60: return GH_Live();
        case 61: return GH_Live() && GH_LiveRunning();
        case 62: return P()->mo ? (int)(P()->mo->angle >> 16) : 0;
        default: return 0;
    }
}
