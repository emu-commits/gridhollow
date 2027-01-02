// Gridhollow turn engine: grid-step movement and the paused world.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// How it works
// - The player stands on the centre of a 64-unit grid cell and faces one of
//   four directions. Movement keys never reach the engine; they become actions.
// - Between actions the world is frozen: P_Ticker asks GH_TurnTic() and skips
//   the player, all thinkers (monsters, projectiles, doors, lifts) and
//   leveltime. The platform layer also stops running tics and drawing.
// - An action (step, back, strafe, wait, fire, use) runs the world for a short
//   window. A step glides the player from cell centre to cell centre during
//   that window with P_TryMove, so pickups and walk-over lines still work.
// - Turning 90 degrees glides the camera but leaves the world paused.
// - Monsters act only during these windows (game/gh_monster.c): each one moves
//   a cell or attacks, and the turn runs on until their moves and attack
//   animations finish, so every turn ends with the world at rest.
// - When the player fires, monsters hold still until the shot is away, so a
//   kill never gets a last bite in.
// - After each turn the rules run (gh_rpg.c: effects, hazard floors, the way
//   down), monsters may notice the player, and the run is saved.
// - Screens (gh_ui.c) pause everything while they are open.

#include "gh_arms.h"
#include "gh_turn.h"
#include "gh_level.h"
#include "gh_live.h"
#include "gh_dawn.h"
#include "gh_fall.h"
#include "gh_look.h"
#include "gh_monster.h"
#include "gh_place.h"
#include "gh_relic.h"
#include "gh_rpg.h"
#include "gh_save.h"
#include "gh_scene.h"
#include "gh_ship.h"
#include "gh_ui.h"

#include "doomdef.h"
#include "doomkeys.h"
#include "doomstat.h"
#include "gh_engine.h"
#include "d_player.h"
#include "d_items.h"
#include "info.h"
#include "m_fixed.h"
#include "p_local.h"

#include "p_spec.h"
#include "s_sound.h"
#include "sounds.h"
#include "tables.h"

extern fixed_t tmdropoffz;

enum
{
    ACT_NONE,
    ACT_FORWARD,
    ACT_BACK,
    ACT_STRAFE_L,
    ACT_STRAFE_R,
    ACT_TURN_L,
    ACT_TURN_R,
    ACT_WAIT,
    ACT_FIRE,   // the engine also sees the key: fires, then waits for the weapon
    ACT_USE,    // the engine also sees the key: opens doors, presses switches
    ACT_WEAPON, // weapon change: runs until the new weapon is up
    ACT_ITEM,   // use s_item from the bag
    NUM_ACTS
};

enum { TURN_IDLE, TURN_STEP, TURN_WAIT, TURN_FIRE, TURN_USE, TURN_WEAPON };

static mobj_t *s_mo = NULL;          // player body the grid was set up for
static fixed_t s_offx, s_offy;       // grid origin, so cell centres are offset + 64*n + 32
static int s_facing;                 // 0 east, 1 north, 2 west, 3 south

static int s_held[NUM_ACTS];         // key currently held (repeats when the turn ends)
static int s_pending = ACT_NONE;     // one tapped action buffered during a turn
static int s_bumped[NUM_ACTS];       // already said "oof" for this hold

static int s_turn = TURN_IDLE;
static int s_waited;            // the turn is spent on nothing but standing there
static int s_turn_tic, s_turn_len;
static fixed_t s_fromx, s_fromy, s_tox, s_toy;

static int s_rot_tic = 0;            // >0 while the camera glides through a turn
static angle_t s_rot_from;
static int s_rot_dir;

static int s_extra;                  // tics a turn ran on, waiting for monsters
#define GH_MAX_EXTRA_TICS 48

static int s_turns = 0, s_bumps = 0; // counters for the smoke test
static int s_turn_over;              // a turn just ended
static int s_item;                   // bag item for ACT_ITEM
static int s_dead_tics;              // the fall after a death, then the end screen
static int s_busy;                   // something is still falling or fading
static int s_save_due;               // write the save once the world is at rest
#define GH_DEATH_TICS 45

static int ActionForKey(int key)
{
    switch (key)
    {
        case KEY_UPARROW: case 'w': return ACT_FORWARD;
        case KEY_DOWNARROW: case 's': return ACT_BACK;
        case KEY_STRAFE_L: case 'a': case ',': return ACT_STRAFE_L;
        case KEY_STRAFE_R: case 'd': case '.': return ACT_STRAFE_R;
        case KEY_LEFTARROW: case 'q': return ACT_TURN_L;
        case KEY_RIGHTARROW: case 'e': return ACT_TURN_R;
        case 'z': return ACT_WAIT;
        case KEY_FIRE: return ACT_FIRE;
        case KEY_USE: return ACT_USE;
        case '1': case '2': case '3': case '4': case '5': case '6': case '7':
            return ACT_WEAPON;
        default: return ACT_NONE;
    }
}

static player_t *Player(void)
{
    return &players[consoleplayer];
}

// Grid rules apply while the player is alive in a level they control.
static int GridActive(void);
int GH_GridActive(void) { return GridActive(); }

static int GridActive(void)
{
    player_t *p = Player();
    return gamestate == GS_LEVEL && !demoplayback && !netgame && !paused && !GH_SceneActive()
        && p->mo != NULL && p->playerstate == PST_LIVE && p->health > 0;
}

static void ResetTurns(void)
{
    int i;
    for (i = 0; i < NUM_ACTS; i++)
    {
        s_held[i] = 0;
        s_bumped[i] = 0;
    }
    s_pending = ACT_NONE;
    s_turn = TURN_IDLE;
    s_rot_tic = 0;
    if (!GH_Arriving())         // a thumb held on the way through a gate goes on walking
        GH_LiveReset();
}

// Other names for the same keys, so every action has one within reach on a
// small keyboard with no arrows or Ctrl.
static int Alias(int key)
{
    if (automapactive)
        return key == KEY_ESCAPE || key == 'm' || key == '`' ? KEY_TAB : key;
    switch (key)
    {
        case 'f': return KEY_FIRE;
        case ' ': return KEY_USE;
        case 'x': return 'z';
        case 'm': return KEY_TAB;
        default: return key;
    }
}

int GH_FilterKey(int pressed, int *keyp)
{
    int key = *keyp, act;

    if (GH_SceneKey(pressed))
        return 1;
    if (GH_UiKey(pressed, key))
        return 1;
    if (GH_Live() && GH_LiveKey(pressed, key))
        return 1;
    key = Alias(key);
    *keyp = key;
    act = ActionForKey(key);
    if (act == ACT_WEAPON)
    {
        // Pick the weapon here: a key for one you don't own costs no turn.
        // A key with more than one weapon goes round those you own, best first.
        static const int slot[7][5] = {
            { wp_chainsaw, wp_brand, wp_blade, wp_staff, wp_fist }, { wp_wand, wp_pistol, wp_eye, -1, -1 },
            { wp_shotgun, wp_crossbow, -1, -1, -1 }, { wp_chaingun, -1, -1, -1, -1 }, { wp_missile, -1, -1, -1, -1 },
            { wp_plasma, wp_scepter, -1, -1, -1 }, { wp_bfg, wp_skull, -1, -1, -1 } };
        const int *s = slot[key - '1'];
        int i, now = -1, wp = s[0];
        for (i = 0; i < 5; i++)
            if (s[i] == (int)Player()->readyweapon)
                now = i;
        for (i = 1; i <= 5; i++)
        {
            int k = (now + i) % 5;
            if (s[k] >= 0 && Player()->weaponowned[s[k]])
            {
                wp = s[k];
                break;
            }
        }
        if (pressed)
            GH_SelectWeapon(wp);
        return 1;
    }
    if (act == ACT_NONE)
    {
        // Only the map keys go on to the engine; Doom's own menus, cheats and
        // save keys are not part of this game.
        if (!pressed)
            return 0;
        return !(key == KEY_TAB || (automapactive && (key == '=' || key == '-' || key == '0')));
    }
    if (!pressed)
    {
        // Always let releases through so the engine never keeps a key "stuck".
        s_held[act] = 0;
        s_bumped[act] = 0;
        return 0;
    }
    if (!GridActive())
        return 1;
    s_held[act] = 1;
    s_pending = act;
    // Fire and use keys still go to the engine; they only start a turn.
    return act == ACT_FIRE || act == ACT_USE ? 0 : 1;
}

void GH_QueueItem(int item)
{
    s_item = item;
    s_pending = ACT_ITEM;
}

static fixed_t CellCentre(fixed_t v, fixed_t off)
{
    // Nearest cell centre to v on the grid with origin off.
    fixed_t cell = GH_CELL << FRACBITS;
    fixed_t rel = v - off - (cell / 2);
    fixed_t n = (rel >= 0 ? rel + cell / 2 : rel - cell / 2 + 1) / cell;
    return off + n * cell + cell / 2;
}

// Same tests as P_TryMove, without moving or picking anything up, along the
// straight line from the player's position to (x1, y1).
// Monsters also may not drop more than 24 units unless they float or may drop.
static int PathClear(mobj_t *mo, fixed_t x1, fixed_t y1)
{
    const int steps = 16;
    fixed_t x0 = mo->x, y0 = mo->y, z = mo->z;
    int oldflags = mo->flags;
    int floats = (oldflags & MF_FLOAT) != 0;
    int ledges = mo->player == NULL && !(oldflags & (MF_DROPOFF | MF_FLOAT));
    int ok = 1;
    int i;

    mo->flags &= ~MF_PICKUP;
    for (i = 1; i <= steps && ok; i++)
    {
        fixed_t x = x0 + (x1 - x0) / steps * i;
        fixed_t y = y0 + (y1 - y0) / steps * i;
        if (i == steps)
        {
            x = x1;
            y = y1;
        }
        if (!P_CheckPosition(mo, x, y)
         || tmceilingz - tmfloorz < mo->height
         || (!floats && tmceilingz - z < mo->height)
         || (!floats && tmfloorz - z > 24 * FRACUNIT)
         || (ledges && tmfloorz - tmdropoffz > 24 * FRACUNIT))
        {
            ok = 0;
        }
        if (!floats)
        {
            z = tmfloorz; // step up, or drop down a ledge
        }
    }
    mo->flags = oldflags;
    return ok;
}

// Move along the line in small P_TryMove steps (no tunnelling through walls).
static int GlideTo(mobj_t *mo, fixed_t x, fixed_t y)
{
    fixed_t dx = x - mo->x, dy = y - mo->y;
    fixed_t adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    int n = (int)((adx > ady ? adx : ady) / (12 * FRACUNIT)) + 1;
    fixed_t sx = mo->x, sy = mo->y;
    int i;

    for (i = 1; i <= n; i++)
    {
        if (!P_TryMove(mo, sx + dx / n * i, sy + dy / n * i))
        {
            return 0;
        }
    }
    return P_TryMove(mo, x, y);
}

static void Place(mobj_t *mo, fixed_t x, fixed_t y)
{
    // Last resort when a glide back fails: put the body back without checks.
    P_UnsetThingPosition(mo);
    mo->x = x;
    mo->y = y;
    P_SetThingPosition(mo);
    mo->floorz = mo->subsector->sector->floorheight;
    mo->ceilingz = mo->subsector->sector->ceilingheight;
    if (mo->z < mo->floorz)
    {
        mo->z = mo->floorz;
    }
}

// New level or respawn: stand on a cell centre and face a grid direction.
static void SnapToGrid(mobj_t *mo)
{
    fixed_t cx, cy;

    ResetTurns();
    GH_MonstersNewLevel();
    s_facing = (int)(((mo->angle + ANG45) >> 30) & 3);
    mo->angle = (angle_t)s_facing << 30;
    mo->momx = mo->momy = 0;

    // Prefer the grid aligned to the map (cells match 64x64 floor flats).
    s_offx = s_offy = 0;
    cx = CellCentre(mo->x, 0);
    cy = CellCentre(mo->y, 0);
    if ((cx == mo->x && cy == mo->y) || (PathClear(mo, cx, cy) && GlideTo(mo, cx, cy)))
    {
        return;
    }
    // Map not grid-aligned here: centre the grid on the start spot instead.
    s_offx = mo->x - (GH_CELL << FRACBITS) / 2;
    s_offy = mo->y - (GH_CELL << FRACBITS) / 2;
}

static void DirVector(int facing, fixed_t *dx, fixed_t *dy)
{
    static const int vx[4] = { 1, 0, -1, 0 };
    static const int vy[4] = { 0, 1, 0, -1 };
    *dx = vx[facing & 3] * (GH_CELL << FRACBITS);
    *dy = vy[facing & 3] * (GH_CELL << FRACBITS);
}

static int BarrelBurning(void);

static int AnyDoorOpening(void)
{
    thinker_t *th;
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
    {
        if (th->function.acp1 == (actionf_p1)T_VerticalDoor
         && ((vldoor_t *)th)->direction == 1)
        {
            return 1;
        }
    }
    return 0;
}

// Doom's doors take two seconds; a turn shouldn't.
static void HurryDoors(void)
{
    thinker_t *th;
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
        if (th->function.acp1 == (actionf_p1)T_VerticalDoor && ((vldoor_t *)th)->speed < 6 * FRACUNIT)
            ((vldoor_t *)th)->speed = 6 * FRACUNIT;
}

void GH_HurryDoors(void) { HurryDoors(); }

// What the end of a turn sets off is over at once: the world stands still from there on.
void GH_DoorsUp(void)
{
    thinker_t *th, *next;
    for (th = thinkercap.next; th != &thinkercap; th = next)
    {
        next = th->next;
        if (th->function.acp1 == (actionf_p1)T_VerticalDoor && ((vldoor_t *)th)->direction == 1)
        {
            ((vldoor_t *)th)->speed = 1024 * FRACUNIT;
            T_VerticalDoor((vldoor_t *)th);
        }
    }
}

static int PlayerShotFlying(void)
{
    thinker_t *th;
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
        if (th->function.acp1 == (actionf_p1)P_MobjThinker
         && (((mobj_t *)th)->flags & MF_MISSILE) && ((mobj_t *)th)->target == Player()->mo)
            return 1;
    return 0;
}

static int WeaponReady(player_t *p)
{
    return p->pendingweapon == wp_nochange
        && p->psprites[ps_weapon].state == &states[weaponinfo[p->readyweapon].readystate];
}

static void BeginTurn(int kind, int len)
{
    s_turn = kind;
    s_waited = 0;
    s_turn_tic = 0;
    s_turn_len = len;
    s_extra = 0;
    gh_shot_done = kind != TURN_FIRE;
    if (kind != TURN_STEP)
    {
        s_tox = s_mo->x;
        s_toy = s_mo->y;
    }
    // Monsters get their energy and see where the player is heading.
    GH_MonstersBeginTurn();
}

// Try to start the next action. Returns 1 if something started.
static int StartAction(mobj_t *mo, int act, int repeat)
{
    fixed_t dx, dy;
    int dir;

    switch (act)
    {
        case ACT_TURN_L:
        case ACT_TURN_R:
            s_rot_dir = act == ACT_TURN_L ? 1 : -1;
            s_rot_from = (angle_t)s_facing << 30;
            s_facing = (s_facing + s_rot_dir) & 3;
            s_rot_tic = 1;
            if (GH_TURNING_COSTS_TIME)
            {
                BeginTurn(TURN_WAIT, GH_ROT_TICS);
            }
            return 1;

        case ACT_FORWARD: dir = s_facing; break;
        case ACT_BACK: dir = s_facing + 2; break;
        case ACT_STRAFE_L: dir = s_facing + 1; break;
        case ACT_STRAFE_R: dir = s_facing + 3; break;

        case ACT_WAIT:
            BeginTurn(TURN_WAIT, GH_STEP_TICS);
            s_waited = 1;
            return 1;
        case ACT_FIRE:
            BeginTurn(TURN_FIRE, 105);
            return 1;
        case ACT_USE:
            BeginTurn(TURN_USE, 70);
            return 1;
        case ACT_WEAPON:
            BeginTurn(TURN_WEAPON, 70);
            return 1;
        case ACT_ITEM:
            if (!GH_UseItem(s_item))
                return 0;
            BeginTurn(TURN_WAIT, GH_STEP_TICS);
            return 1;
        default:
            return 0;
    }

    DirVector(dir, &dx, &dy);
    s_fromx = mo->x;
    s_fromy = mo->y;
    s_tox = CellCentre(mo->x + dx, s_offx);
    s_toy = CellCentre(mo->y + dy, s_offy);
    if (!PathClear(mo, s_tox, s_toy))
    {
        if (GH_RelicBump(dx, dy))
        {
            BeginTurn(TURN_WAIT, GH_STEP_TICS);
            return 1;
        }
        // Blocked: no time passes. Grunt once per press, not on every repeat.
        if (!repeat || !s_bumped[act])
        {
            S_StartSound(mo, sfx_noway);
            s_bumps++;
        }
        s_bumped[act] = 1;
        return 0;
    }
    BeginTurn(TURN_STEP, GH_STEP_TICS);
    return 1;
}

static fixed_t Ease(int t, int n)
{
    // smoothstep(t/n) in 16.16
    fixed_t u = FixedDiv(t << FRACBITS, n << FRACBITS);
    return FixedMul(FixedMul(u, u), 3 * FRACUNIT - 2 * u);
}

// Advance the current action by one tic. The world runs this tic.
static void TurnStep(mobj_t *mo, player_t *p)
{
    s_turn_tic++;
    if (mo->z > mo->floorz)
        mo->momz = -6 * FRACUNIT; // down a step within the turn

    switch (s_turn)
    {
        case TURN_STEP:
        {
            fixed_t e = Ease(s_turn_tic, s_turn_len);
            fixed_t x = s_fromx + FixedMul(s_tox - s_fromx, e);
            fixed_t y = s_fromy + FixedMul(s_toy - s_fromy, e);
            if (s_turn_tic >= s_turn_len)
            {
                x = s_tox;
                y = s_toy;
            }
            if (!GlideTo(mo, x, y))
            {
                // Something moved into the way mid-step: go back to the start cell.
                if (!GlideTo(mo, s_fromx, s_fromy))
                {
                    Place(mo, s_fromx, s_fromy);
                }
                s_turn_tic = s_turn_len;
            }
            break;
        }
        case TURN_FIRE:
            // Run until the weapon is ready again and the button is up.
            // and until a rocket or plasma shot has landed.
            if (s_turn_tic >= 4 && !s_held[ACT_FIRE] && WeaponReady(p) && !PlayerShotFlying())
            {
                s_turn_tic = s_turn_len;
            }
            break;
        case TURN_WEAPON:
            // Lower the old weapon and raise the new one.
            if (s_turn_tic >= 2 && WeaponReady(p))
            {
                s_turn_tic = s_turn_len;
            }
            break;
        case TURN_USE:
            // Give a door time to open fully, so the next step can go through.
            HurryDoors();
            if (s_turn_tic >= GH_STEP_TICS && !AnyDoorOpening())
            {
                s_turn_tic = s_turn_len;
            }
            break;
        default:
            break;
    }

    if (s_turn_tic >= s_turn_len)
    {
        // Run on until monsters finish their steps and attacks.
        // and any door one of them opened is up.
        HurryDoors();
        if ((!GH_MonstersSettled() || AnyDoorOpening() || BarrelBurning()) && ++s_extra <= GH_MAX_EXTRA_TICS)
        {
            return;
        }
        s_turn = TURN_IDLE;
        s_turns++;
        s_turn_over = 1; // the rules run once this tic's thinkers are done
    }
}

// The first tic after a turn: everything has come to rest.
static void AfterTurn(player_t *p)
{
    s_turn_over = 0;
    if (p->health > 0)
    {
        p->mo->z = p->mo->floorz;
        p->mo->momz = 0;
    }
    GH_EndTurn();
    if (gameaction != ga_nothing || p->health <= 0)
        return; // on the way to the next floor, or dying
    if (gh_run.over)
    {
        GH_SaveDelete();
        GH_UiOpen(UI_WON);
        return;
    }
    GH_MonstersWake();
    s_save_due = 1;
}

// Flashes for hits and pickups fade in real time even while the world waits.
static int FadeFlash(player_t *p)
{
    if (p->damagecount > 0)
        p->damagecount = p->damagecount > 6 ? p->damagecount - 3 : 0;
    if (p->bonuscount > 0)
        p->bonuscount--;
    return p->damagecount > 0 || p->bonuscount > 0;
}

// Bodies finish falling, smoke clears and blasts fade in real time, even while
// the world waits; none of it changes the game. Returns 1 while any is left.
static int Cosmetics(void)
{
    extern int prndindex;
    int keep = prndindex, busy = 0;     // death cries must not shift the dice
    thinker_t *th, *next;
    player_t *p = Player();
    if (p->viewheight != 41 * FRACUNIT && p->health > 0)
    {
        P_CalcHeight(p);                // the eyes finish coming up a step
        busy = 1;
    }
    for (th = thinkercap.next; th != &thinkercap; th = next)
    {
        mobj_t *mo = (mobj_t *)th;
        next = th->next;
        if (th->function.acp1 != (actionf_p1)P_MobjThinker || mo->player
         || (mo->tics < 0 && !((mo->flags & MF_CORPSE) && (mo->z > mo->floorz || GH_BodySettle(mo)))))
            continue;
        if (((mo->flags & MF_CORPSE) && mo->type != MT_BARREL)
         || mo->type == MT_PUFF || mo->type == MT_BLOOD || mo->type == MT_TFOG
         || (!(mo->flags & MF_MISSILE) && (mo->type == MT_ROCKET || mo->type == MT_PLASMA
              || (mo->type >= MT_WBOLT && mo->type <= MT_BSKUL) || mo->type == MT_TROOPSHOT || mo->type == MT_HEADSHOT || mo->type == MT_BRUISERSHOT)))
        {
            P_MobjThinker(mo);
            busy = 1;
        }
    }
    prndindex = keep;
    return busy;
}

// A barrel that was hit goes up before the turn ends.
static int BarrelBurning(void)
{
    thinker_t *th;
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
        if (th->function.acp1 == (actionf_p1)P_MobjThinker && ((mobj_t *)th)->type == MT_BARREL
         && ((mobj_t *)th)->health <= 0)
            return 1;
    return 0;
}

int GH_TurnTic(void)
{
    player_t *p = Player();
    mobj_t *mo = p->mo;
    int act;

    GH_LookCheck();
    if (demoplayback || gamestate != GS_LEVEL)
        return 1;
    if (GH_Aboard() && mo != NULL && mo == s_mo && gameaction == ga_nothing)
    {
        GH_ShipTic();       // the screens are the game there
        return 0;
    }
    if (GH_UiScreen() != UI_NONE && GH_UiScreen() != UI_DEAD)
        return 0;
    if (GH_SceneTic() || gameaction != ga_nothing)      // a scene may lead somewhere else
        return 0;
    if (p->health <= 0 && mo != NULL)
    {
        // Let the body fall, then show how the run ended.
        ResetTurns();
        s_turn_over = 0;
        if (++s_dead_tics < GH_DEATH_TICS)
            return 1;
        if (s_dead_tics == GH_DEATH_TICS)
        {
            if (GH_Fall())
                return 0;           // on a moon it is not the end
            gh_run.over = 1;
            GH_SaveDelete();
            GH_UiOpen(UI_DEAD);
        }
        return 0;
    }
    if (!GridActive())
    {
        s_mo = NULL;
        return 1;
    }
    if (mo != s_mo)
    {
        s_mo = mo;
        s_dead_tics = 0;
        s_turn_over = 0;
        SnapToGrid(mo);
        // The level starts with the camera at height 1 (P_SetupLevel), and
        // the player normally sets it on the first tic. The world is paused
        // from the start now, so set eye height here or the first view is
        // drawn from the floor and the floor is never painted.
        P_CalcHeight(p);
        // Weapons come up before the first turn, not during it.
        while (!WeaponReady(p))
            P_MovePsprites(p);
        // Doom swallows the first press after a spawn.
        p->usedown = p->attackdown = false;
        if (GH_SavePending())
        {
            GH_SaveApply();     // calls GH_Resume, which sets s_mo again
            mo = p->mo;
        }
        else if (GH_Arriving())
            GH_Arrive();        // so does this
        else
        {
            GH_FloorStarted();
            if (gh_run.place == PLACE_SURFACE)
                GH_ArmsStock();
            GH_LiveNewFloor();
            GH_SceneFloorStarted();
            GH_DawnWakes();
        }
        s_save_due = 1;
        if (GH_SceneActive())
            return 0;
        if (GH_Aboard())
        {
            s_save_due = 0;
            GH_ShipTic();
            return 0;
        }
    }
    if (GH_Live())
    {
        s_facing = (int)(((mo->angle + ANG45) >> 30) & 3);
        if (s_pending == ACT_ITEM && GH_UseItem(s_item))
            GH_LiveRunFor(GH_STEP_TICS);
        s_pending = ACT_NONE;
        s_busy = s_turn_over = 0;
        if (s_save_due)
            GH_LiveUnsaved();
        s_save_due = 0;
        return GH_LiveTic();
    }
    if (s_turn_over)
    {
        AfterTurn(p);
        if (gameaction != ga_nothing || GH_UiScreen() != UI_NONE)
            return 0;
    }

    // The engine never moves or turns the player on its own in grid mode.
    p->cmd.forwardmove = 0;
    p->cmd.sidemove = 0;
    p->cmd.angleturn = 0;
    mo->momx = mo->momy = 0;

    if (s_rot_tic > 0)
    {
        fixed_t e = Ease(s_rot_tic, GH_ROT_TICS);
        angle_t delta = (angle_t)FixedMul(ANG90 >> 8, e) << 8;
        mo->angle = s_rot_dir > 0 ? s_rot_from + delta : s_rot_from - delta;
        if (++s_rot_tic > GH_ROT_TICS)
        {
            s_rot_tic = 0;
            mo->angle = (angle_t)s_facing << 30;
        }
    }

    if (s_turn == TURN_IDLE && s_rot_tic == 0)
    {
        if (s_pending != ACT_NONE)
        {
            act = s_pending;
            s_pending = ACT_NONE;
            StartAction(mo, act, 0);
        }
        else
        {
            for (act = ACT_FORWARD; act < NUM_ACTS; act++)
            {
                if (s_held[act] && act != ACT_FIRE && act != ACT_USE && act != ACT_WEAPON
                 && StartAction(mo, act, 1))
                {
                    break;
                }
            }
            // Holding fire keeps firing, one shot per turn.
            if (act == NUM_ACTS && s_held[ACT_FIRE])
            {
                StartAction(mo, ACT_FIRE, 1);
            }
        }
    }

    if (s_turn != TURN_IDLE)
    {
        // Monsters wait for the player's shot to go off, up to a point.
        GH_MonstersTic(!gh_shot_done && s_turn_tic < 14);
        TurnStep(mo, p);
        GH_RelicTic();
        return 1;
    }
    FadeFlash(p);
    s_busy = Cosmetics();
    if (s_save_due && s_rot_tic == 0 && !s_busy)
    {
        s_save_due = 0;
        GH_SaveNow();
    }
    return 0;
}

void GH_Ticker(void)
{
    // Doom's own pickup and door messages join our log.
    player_t *p = Player();
    if (p->message)
    {
        GH_Log("%s", p->message);
        p->message = NULL;
    }
}

// The new body can land at the old one's address, so forget it by hand.
void GH_LevelComing(void)
{
    s_mo = NULL;
    GH_SceneForget();
    GH_ShipForget();
}

int GH_BetweenTurns(void)
{
    if (GH_Live())
        return GridActive() && s_mo == Player()->mo && GH_LiveAtRest();
    return GridActive() && s_mo == Player()->mo && s_turn == TURN_IDLE && !s_turn_over;
}

int GH_GetFacing(void) { return s_facing; }

// A saved run has just been put back: take over its body as it stands.
void GH_Resume(int facing)
{
    s_mo = Player()->mo;
    ResetTurns();
    s_facing = facing & 3;
    if (!GH_Live())
        s_mo->angle = (angle_t)s_facing << 30;
    GH_MonstersNewLevel();
}

// Jump to a random empty cell a good walk away, on this side of locked doors.
int GH_Blink(void)
{
    mobj_t *mo = Player()->mo;
    int cx = GH_CellOf(mo->x, 0), cy = GH_CellOf(mo->y, 1), tries;

    for (tries = 0; tries < 400; tries++)
    {
        int x = 1 + GH_Rnd(gh_map.w - 2), y = 1 + GH_Rnd(gh_map.h - 2);
        const gh_cell_t *c = &gh_map.c[y][x];
        int d;
        if (c->solid || c->door || c->feat != FEAT_NONE || GH_CellHeld(x, y))
            continue;
        d = GH_WalkDistance(cx, cy, x, y);
        if (d < (tries < 200 ? 12 : 5))
            continue;
        P_SpawnMobj(mo->x, mo->y, mo->z, MT_TFOG);
        Place(mo, GH_CellCentreOf(x, 0), GH_CellCentreOf(y, 1));
        mo->z = mo->floorz;
        P_CalcHeight(Player());
        S_StartSound(mo, sfx_telept);
        return 1;
    }
    return 0;
}

int GH_TurnWaited(void) { return s_waited; }

int GH_SelectWeapon(int wp)
{
    player_t *p = Player();

    if (!GridActive() || GH_UiScreen() != UI_NONE || wp < 0 || wp >= NUMWEAPONS
     || !p->weaponowned[wp] || wp == p->readyweapon)
    {
        return 0;
    }
    if (gamemode != commercial && wp == wp_supershotgun)
    {
        return 0;
    }
    p->pendingweapon = wp;
    s_pending = ACT_WEAPON;
    return 1;
}

int GH_CanSleep(void)
{
    int i;

    if (gameaction != ga_nothing)
        return 0;
    if (GH_SceneActive())
        return 0;
    if (GH_UiScreen() != UI_NONE)
        return !(GH_Aboard() && GH_ShipBusy()); // screens only change on a key or tap
    if (!GridActive() || s_mo != Player()->mo)
        return 0;
    if (s_turn != TURN_IDLE || s_rot_tic != 0 || s_pending != ACT_NONE || s_turn_over || s_save_due || s_busy)
        return 0;
    if (GH_Live())
        return GH_LiveCanSleep();
    if (Player()->damagecount > 0 || Player()->bonuscount > 0)
        return 0;
    for (i = 0; i < NUM_ACTS; i++)
    {
        if (s_held[i] && !s_bumped[i])
        {
            return 0;
        }
    }
    return 1;
}

int GH_DebugState(int what)
{
    mobj_t *mo = Player()->mo;
    switch (what)
    {
        case 0: return GridActive() && s_mo != NULL && GH_UiScreen() == UI_NONE;
        case 1: return mo ? mo->x >> FRACBITS : 0;
        case 2: return mo ? mo->y >> FRACBITS : 0;
        case 3: return s_facing;
        case 4: return leveltime;
        case 5: return s_turns;
        case 6: return GH_CanSleep();
        case 7: return s_bumps;
        case 8: return mo ? (int)(mo->angle >> 24) : 0; // 0..255
        case 9: // owned weapons, bit n = weapontype_t n
        {
            int i, bits = 0;
            for (i = 0; i < NUMWEAPONS; i++)
            {
                if (Player()->weaponowned[i])
                {
                    bits |= 1 << i;
                }
            }
            return bits;
        }
        case 10: return Player()->pendingweapon != wp_nochange
                        ? Player()->pendingweapon : Player()->readyweapon;
        case 11: case 12: case 13: case 14: return Player()->ammo[what - 11];
        case 15: return Player()->health;
        case 17: case 18: return Player()->ammo[what - 17 + am_bolt];
        case 40: return GH_UiScreen();
        case 41: return GH_UiSelection();
        case 42: return GH_UiRows();
        case 43: return gh_run.level;
        case 44: return gh_run.xp;
        case 45: return gh_run.depth;
        case 46: return gh_run.maxhp;
        case 47: return gh_run.kills;
        case 48: return gh_run.over;
        case 49: return (gh_run.lore - 3) * 1000000 + gh_run.might * 10000 + gh_run.aim * 100 + gh_run.tough;
        case 50: return GH_CellOf(mo->x, 0);
        case 51: return GH_CellOf(mo->y, 1);
        case 52: return gh_map.w * 100 + gh_map.h;
        case 53: return gh_map.exitx * 100 + gh_map.exity;
        case 54: return (int)GH_WorldHash();
        case 55: return GH_LogCount();
        case 56: return Player()->armorpoints;
        case 57: return Player()->cards[0] | Player()->cards[1] << 1 | Player()->cards[2] << 2;
        case 58: return GH_SaveExists();
        case 59: return (int)gh_run.seed;
        case 16: return mo ? (Player()->viewz - mo->z) >> FRACBITS : 0; // eye height
        case 60: case 61: case 62: return GH_LiveDebug(what);
        case 63: return GH_SceneActive() ? 1 + GH_SceneAt() : 0;
        case 64: case 65: case 66: return GH_RelicDebug(what - 64);     // worn for moving, how ready, place
        default: return GH_MonsterDebug(what);
    }
}

int GH_DebugOp(int op, int arg)
{
    player_t *p = Player();
    int x = arg / 100, y = arg % 100;

    switch (op)
    {
        case 3: // heal the player
            if (!GridActive())
                return 0;
            p->health = p->mo->health = gh_run.maxhp;
            return 1;
        case 10: GH_GiveXp(arg); return gh_run.level;
        case 11: gh_run.bag[arg]++; return gh_run.bag[arg];
        case 12: return gh_run.bag[arg];
        case 13: // hurt the player, straight through armor
            P_DamageMobj(p->mo, NULL, NULL, 1000 + arg);
            return p->health;
        case 14: // stand in cell x*100+y
            if (GH_CellHeld(x, y) || gh_map.c[y][x].solid)
                return 0;
            Place(p->mo, GH_CellCentreOf(x, 0), GH_CellCentreOf(y, 1));
            p->mo->z = p->mo->floorz;
            P_CalcHeight(p);
            return 1;
        case 15: s_facing = arg & 3; p->mo->angle = (angle_t)s_facing << 30; return 1;
        case 16: return arg < NUM_FX ? gh_run.fx[arg] : 0;
        case 17: return gh_map.c[y][x].solid ? -1 : gh_map.c[y][x].door * 16 + gh_map.c[y][x].feat;
        case 18: return GH_DoorClosed(x, y);
        case 21: gh_run.depth = arg - 1; GH_NextFloor(); return 1; // straight to a floor
        case 19: GH_SaveNow(); return GH_SaveExists();
        case 22: // wear relic arg % 10 (EL_*) of the row for moving, or of row arg / 100 - 1, found arg / 10 % 10 times again
            x = arg >= 100 ? arg / 100 - 1 : RL_MOVE;
            if (arg % 10)
                gh_run.rack[x * 3 + arg % 10 - 1] = 1 + arg / 10 % 10;
            GH_RelicWear(x, arg % 10);
            return 1;
        case 23: GH_Travel(arg); return 1;
        case 24: GH_NextFloor(); return 1;
        case 30: GH_ForgetPlaces(); gh_run.place = PLACE_EXIT; gh_run.lit = 1; gameaction = ga_loadlevel; return 1;      // the way off
        case 29: gh_run.marks = arg; gh_run.hunt = 1; return 1;     // so many marks, and whatever comes with them now
        case 25: GH_UiOpen(UI_NONE); gh_run.moon = arg / 100; gh_run.offer = GH_RelicOffer(0); GH_LandOn(arg % 100); return 1;      // moons behind him, MOON_*
        case 26: // stand before a gate, looking at it (9: south of the way off the moon)
        {
            const gh_gate_t *g = &gh_map.gates[arg % GH_MAX_GATES];
            int cx = arg == 9 ? gh_map.exitx : g->ax, cy = arg == 9 ? gh_map.exity - 5 : g->ay;
            Place(p->mo, GH_CellCentreOf(cx, 0), GH_CellCentreOf(cy, 1));
            p->mo->z = p->mo->floorz;
            p->mo->angle = arg == 9 ? ANG90 : (angle_t)((g->angle + 180) % 360 / 45) << 29;
            P_CalcHeight(p);
            return cx * 100 + cy;
        }
        case 20: // give weapon arg with ammo
            p->weaponowned[arg] = true;
            for (x = 0; x < NUMAMMO; x++)
                p->ammo[x] = p->maxammo[x];
            return 1;
        case 27: // carry only this one, and it is in his hand
            for (x = 0; x < NUMWEAPONS; x++)
                p->weaponowned[x] = x == arg || x == wp_fist;
            return GH_SelectWeapon(arg);
        default:
            return GH_MonsterTestOp(op, arg);
    }
}

// Helpers shared with game/gh_monster.c.
int GH_CellOf(int v, int axis)
{
    fixed_t rel = v - (axis ? s_offy : s_offx);
    fixed_t cell = GH_CELL << FRACBITS;
    return rel >= 0 ? rel / cell : -((-rel + cell - 1) / cell);
}

int GH_CellCentreOf(int c, int axis)
{
    return (axis ? s_offy : s_offx) + c * (GH_CELL << FRACBITS) + (GH_CELL << FRACBITS) / 2;
}

void GH_PlayerDest(int *x, int *y)
{
    if (s_turn == TURN_STEP)
    {
        *x = s_tox;
        *y = s_toy;
    }
    else
    {
        *x = Player()->mo->x;
        *y = Player()->mo->y;
    }
}

int GH_PathClear(mobj_t *mo, int x, int y) { return PathClear(mo, x, y); }
int GH_GlideTo(mobj_t *mo, int x, int y) { return GlideTo(mo, x, y); }
void GH_Place(mobj_t *mo, int x, int y) { Place(mo, x, y); }
int GH_Ease(int t, int n) { return Ease(t, n); }
