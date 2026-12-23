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

#include "gh_turn.h"
#include "gh_monster.h"

#include "doomdef.h"
#include "doomkeys.h"
#include "doomstat.h"
#include "d_player.h"
#include "d_items.h"
#include "info.h"
#include "m_fixed.h"
#include "p_local.h"

void P_CalcHeight(player_t *player);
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
static int s_turn_tic, s_turn_len;
static fixed_t s_fromx, s_fromy, s_tox, s_toy;

static int s_rot_tic = 0;            // >0 while the camera glides through a turn
static angle_t s_rot_from;
static int s_rot_dir;

static int s_extra;                  // tics a turn ran on, waiting for monsters
#define GH_MAX_EXTRA_TICS 48

static int s_turns = 0, s_bumps = 0; // counters for the smoke test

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
// Menus, the title loop, demos and the death screen stay real-time.
static int GridActive(void);
int GH_GridActive(void) { return GridActive(); }

static int GridActive(void)
{
    player_t *p = Player();
    return gamestate == GS_LEVEL && !demoplayback && !netgame && !paused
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
}

int GH_FilterKey(int pressed, int key)
{
    int act = ActionForKey(key);

    if (act == ACT_NONE)
    {
        return 0;
    }
    if (!pressed)
    {
        // Always let releases through so the engine never keeps a key "stuck".
        s_held[act] = 0;
        s_bumped[act] = 0;
        return 0;
    }
    if (!GridActive() || menuactive)
    {
        return 0;
    }
    s_held[act] = act != ACT_WEAPON; // weapon keys don't repeat
    s_pending = act;
    // Fire, use and weapon keys still go to the engine; they only start a turn.
    return act == ACT_FIRE || act == ACT_USE || act == ACT_WEAPON ? 0 : 1;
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

static int WeaponReady(player_t *p)
{
    return p->pendingweapon == wp_nochange
        && p->psprites[ps_weapon].state == &states[weaponinfo[p->readyweapon].readystate];
}

static void BeginTurn(int kind, int len)
{
    s_turn = kind;
    s_turn_tic = 0;
    s_turn_len = len;
    s_extra = 0;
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
            if (s_turn_tic >= 4 && !s_held[ACT_FIRE] && WeaponReady(p))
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
        if (!GH_MonstersSettled() && ++s_extra <= GH_MAX_EXTRA_TICS)
        {
            return;
        }
        s_turn = TURN_IDLE;
        s_turns++;
    }
}

int GH_TurnTic(void)
{
    player_t *p = Player();
    mobj_t *mo = p->mo;
    int act;

    if (!GridActive())
    {
        s_mo = NULL; // dead, demo or no player: real-time; re-snap on respawn
        return 1;
    }
    if (mo != s_mo)
    {
        s_mo = mo;
        SnapToGrid(mo);
        // The level starts with the camera at height 1 (P_SetupLevel), and
        // the player normally sets it on the first tic. The world is paused
        // from the start now, so set eye height here or the first view is
        // drawn from the floor and the floor is never painted.
        P_CalcHeight(p);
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
        GH_MonstersTic();
        TurnStep(mo, p);
        return 1;
    }
    return 0;
}

int GH_SelectWeapon(int wp)
{
    player_t *p = Player();

    if (!GridActive() || menuactive || wp < 0 || wp >= NUMWEAPONS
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

    if (!GridActive() || menuactive || s_mo == NULL)
    {
        return 0;
    }
    if (s_turn != TURN_IDLE || s_rot_tic != 0 || s_pending != ACT_NONE)
    {
        return 0;
    }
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
        case 0: return GridActive() && s_mo != NULL && !menuactive;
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
        case 16: return mo ? (Player()->viewz - mo->z) >> FRACBITS : 0; // eye height
        default: return GH_MonsterDebug(what);
    }
}

int GH_DebugOp(int op, int arg)
{
    if (op == 3) // heal the player
    {
        if (!GridActive())
        {
            return 0;
        }
        Player()->health = 100;
        Player()->mo->health = 100;
        return 1;
    }
    return GH_MonsterTestOp(op, arg);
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
