// Gridhollow arms: two weapons carried at a time, and what the fallen leave for them.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// How it works
// - On the moons he carries two weapons, and his fists. With room for one he takes it
//   as he runs over it. Without, it stays where it is, and its name comes up when he is
//   near. Stopping on it changes it for the one in his hand, which is left lying there.
// - Stopping is either thumb down and neither moving nor firing for a moment, or lifting
//   both thumbs. The second would be a pause in a fight, so it only counts when no creature
//   that is after him can see him. In turns it is a turn spent waiting.
// - What he has just laid down doesn't jump back into his hand: he has to step off it
//   first (gh.was). Picked up again it brings no ammunition, or it would never end.
// - What he kills now and then leaves ammunition for the weapon in his hand, or for the
//   other one if that needs none; and nearly always when he is down to his last shots.
// - The test levels keep Doom's way: he carries whatever he finds.

#include "gh_arms.h"
#include "gh_level.h"
#include "gh_live.h"
#include "gh_monster.h"
#include "gh_rpg.h"
#include "gh_turn.h"

#include <stdlib.h>
#include <string.h>

#include "doomdef.h"
#include "doomstat.h"
#include "gh_engine.h"
#include "d_items.h"
#include "d_player.h"
#include "info.h"
#include "p_local.h"
#include "r_state.h"
#include "s_sound.h"
#include "sounds.h"

extern void A_WeaponReady();

#define CARRY      2
#define HOLD_TICS  20           // stopping this long on a weapon takes it
#define STANDING   FRACUNIT     // slower than this, a tic, is not walking
#define NEAR       36           // as close as Doom wants him to be to pick something up
#define STEP_OFF   64           // and this far is off it again

static const struct { signed char wp; short type; } s_arms[] = {
    { wp_pistol, MT_GUN }, { wp_shotgun, MT_SHOTGUN }, { wp_chaingun, MT_CHAINGUN }, { wp_missile, MT_MISC27 }, { wp_plasma, MT_MISC28 },
    { wp_chainsaw, MT_MISC26 }, { wp_staff, MT_WSTF }, { wp_wand, MT_WGWN }, { wp_crossbow, MT_WBOW }, { wp_scepter, MT_WBLS },
    { wp_blade, MT_WBLD }, { wp_brand, MT_WBRN }, { wp_skull, MT_WSKS }, { wp_eye, MT_WEYE },
};
#define NUM_ARMS ((int)(sizeof(s_arms) / sizeof(s_arms[0])))

static int s_hold;              // tics he has stood on one
static int s_stood;             // and that was after lifting his thumbs, with nobody watching

static player_t *Pl(void) { return &players[consoleplayer]; }

static int WeaponOf(const mobj_t *mo)
{
    int i;
    for (i = 0; i < NUM_ARMS && (mo->flags & MF_SPECIAL); i++)
        if (s_arms[i].type == mo->type)
            return s_arms[i].wp;
    return -1;
}

#define FOR_EACH(mo) \
    for (th = thinkercap.next; th != &thinkercap; th = th->next) \
        if (th->function.acp1 == (actionf_p1)P_MobjThinker && (mo = (mobj_t *)th))

int GH_ArmsType(int wp)
{
    int i;
    for (i = 0; i < NUM_ARMS; i++)
        if (s_arms[i].wp == wp)
            return s_arms[i].type;
    return -1;
}

int GH_ArmsCarried(void)
{
    int i, n = 0;
    for (i = 0; i < NUMWEAPONS; i++)
        n += i != wp_fist && Pl()->weaponowned[i];
    return n;
}

int GH_ArmsFull(void) { return GH_MODE() == MODE_REACH && GH_ArmsCarried() >= CARRY; }

static int InHand(void)
{
    player_t *p = Pl();
    return p->pendingweapon != wp_nochange ? p->pendingweapon : p->readyweapon;
}

int GH_ArmsOut(void)
{
    int i, wp = InHand(), worst = -1;
    if (wp != wp_fist)
        return wp;
    for (i = 0; i < NUMWEAPONS; i++)        // bare hands: the weaker of the two goes
        if (i != wp_fist && Pl()->weaponowned[i] && (worst < 0 || GH_WeaponHarm(i, 350) < GH_WeaponHarm(worst, 350)))
            worst = i;
    return worst;
}

int GH_ArmsOther(void)
{
    int i, wp = InHand();
    for (i = 0; i < NUMWEAPONS; i++)
        if (i != wp_fist && i != wp && Pl()->weaponowned[i])
            return i;
    return -1;
}

int GH_ArmsTouch(mobj_t *mo, int wp)
{
    player_t *p = Pl();
    if (GH_MODE() != MODE_REACH)
        return 0;
    if (mo->gh.was == 1)
        return -1;
    if (p->weaponowned[wp])
        return mo->gh.was ? -1 : 0;
    if (GH_ArmsFull())
        return -1;
    if (!mo->gh.was)
        return 0;
    p->weaponowned[wp] = true;              // his own again, and there is room
    p->pendingweapon = wp;
    GH_Log("You take the %s back.", GH_WeaponName(wp));
    return 1;
}

// The one he stands on and has no room for.
static mobj_t *Under(void)
{
    thinker_t *th;
    mobj_t *mo, *pmo = Pl()->mo;
    if (pmo == NULL || pmo->health <= 0 || !GH_ArmsFull())
        return NULL;
    FOR_EACH(mo)
        if (mo->gh.was != 1 && WeaponOf(mo) >= 0 && !Pl()->weaponowned[WeaponOf(mo)]
         && abs(mo->x - pmo->x) < NEAR * FRACUNIT && abs(mo->y - pmo->y) < NEAR * FRACUNIT && abs(mo->z - pmo->z) <= 32 * FRACUNIT)
            return mo;
    return NULL;
}

int GH_ArmsAhead(int *wp)
{
    thinker_t *th;
    mobj_t *mo, *pmo = Pl()->mo;
    fixed_t best = 152 * FRACUNIT;
    int found = 0;
    if (!GH_ArmsFull())
        return 0;
    FOR_EACH(mo)
    {
        int w = WeaponOf(mo);
        fixed_t d;
        angle_t off;
        if (w < 0 || mo->gh.was == 1 || Pl()->weaponowned[w])
            continue;
        d = P_AproxDistance(mo->x - pmo->x, mo->y - pmo->y);
        off = R_PointToAngle2(pmo->x, pmo->y, mo->x, mo->y) - pmo->angle;
        if (d >= best || (d > NEAR * FRACUNIT && off > ANG45 && off < -ANG45) || !P_CheckSight(pmo, mo))
            continue;
        best = d;
        *wp = w;
        found = 1;
    }
    return found;
}

int GH_ArmsHold(void) { return s_hold * 100 / HOLD_TICS; }

static void Swap(mobj_t *mo)
{
    player_t *p = Pl();
    int in = WeaponOf(mo), out = GH_ArmsOut(), i;
    mobj_t *laid;
    if (out < 0)
        return;
    for (i = 0; i < NUM_ARMS && s_arms[i].wp != out; i++) {}
    p->weaponowned[out] = false;
    if (i < NUM_ARMS)
    {
        laid = P_SpawnMobj(mo->x, mo->y, ONFLOORZ, s_arms[i].type);
        laid->flags |= MF_DROPPED;
        laid->gh.was = 1;
    }
    p->weaponowned[in] = true;
    if (!mo->gh.was)
        P_GiveAmmo(p, weaponinfo[in].ammo, mo->flags & MF_DROPPED ? 1 : 2);
    p->pendingweapon = in;
    P_RemoveMobj(mo);
    p->bonuscount += 6;
    S_StartSound(NULL, sfx_wpnup);
    GH_Log("You take the %s and leave the %s.", GH_WeaponName(in), GH_WeaponName(out));
    s_hold = s_stood = 0;
    GH_LiveUnsaved();
}

// In a fight he may well stand on one: not while the weapon in his hand is at work.
static int Fighting(void)
{
    const player_t *p = Pl();
    return p->cmd.buttons & BT_ATTACK || p->psprites[ps_weapon].state == NULL
        || p->psprites[ps_weapon].state->action.acp1 != (actionf_p1)A_WeaponReady;
}

// Something that is after him can see him.
static int Watched(void)
{
    thinker_t *th;
    mobj_t *mo;
    FOR_EACH(mo)
        if (mo->health > 0 && mo->target && GH_MonsterInfo(mo->type) && P_CheckSight(mo, Pl()->mo))
            return 1;
    return 0;
}

void GH_ArmsTic(int running)
{
    thinker_t *th;
    mobj_t *mo, *pmo = Pl()->mo, *on;
    if (running)
        FOR_EACH(mo)
            if (mo->gh.was == 1 && P_AproxDistance(mo->x - pmo->x, mo->y - pmo->y) > STEP_OFF * FRACUNIT)
                mo->gh.was = 2;
    on = Under();
    if (on == NULL || (running && (P_AproxDistance(pmo->momx, pmo->momy) > STANDING || Fighting())))
    {
        s_hold = s_stood = 0;
        return;
    }
    // Lifted thumbs: a pause, or did he stop for this?
    if (!running && !s_stood)
    {
        if (Watched())
        {
            s_hold = 0;
            return;
        }
        s_stood = 1;
    }
    if (++s_hold >= HOLD_TICS)
        Swap(on);
}

int GH_ArmsBusy(void) { return s_stood && s_hold > 0; }

void GH_ArmsNewLevel(void) { s_hold = s_stood = 0; }

void GH_ArmsTurn(void)
{
    thinker_t *th;
    mobj_t *mo, *pmo = Pl()->mo, *on;
    FOR_EACH(mo)
        if (mo->gh.was == 1 && P_AproxDistance(mo->x - pmo->x, mo->y - pmo->y) >= STEP_OFF * FRACUNIT)
            mo->gh.was = 2;
    if (GH_TurnWaited() && (on = Under()) != NULL)
        Swap(on);
}

// ---------------------------------------------------------------------------
// What the fallen leave

// Down to the last few shots, with nothing to cut with either.
static int Dry(void)
{
    int i, shots = 0;
    for (i = 0; i < NUMWEAPONS; i++)
        if (i != wp_fist && Pl()->weaponowned[i])
        {
            if (GH_ShotCost(i) <= 0)
                return 0;               // a blade
            shots += Pl()->ammo[weaponinfo[i].ammo] / GH_ShotCost(i);
        }
    return shots < 10;
}

void GH_ArmsSupply(mobj_t *t, int percent)
{
    static const short load[NUMAMMO] = { MT_CLIP, MT_MISC22, MT_MISC20, MT_MISC18, MT_AMC1, MT_AMB1 };
    int wp = InHand(), ammo = weaponinfo[wp].ammo, type;
    int cx = GH_CellOf(t->x, 0), cy = GH_CellOf(t->y, 1);
    int dry = Dry();
    if (GH_Rnd(100) >= (dry && percent < 75 ? 75 : percent))
        return;
    // Not on a way out, where fetching it would take him off, and not in what burns.
    if (cx < 0 || cy < 0 || cx >= gh_map.w || cy >= gh_map.h || gh_map.c[cy][cx].feat != FEAT_NONE)
        return;
    if (ammo == am_noammo && GH_ArmsOther() >= 0)
        ammo = weaponinfo[GH_ArmsOther()].ammo;
    // Two in five are something to drink instead; so is every one that has no use as a load.
    type = ammo == am_noammo || Pl()->ammo[ammo] >= Pl()->maxammo[ammo] || (!dry && GH_Rnd(5) < 2) ? MT_MISC2 : load[ammo];
    P_SpawnMobj(t->x, t->y, ONFLOORZ, type)->flags |= MF_DROPPED;
}

// He carries two weapons, and there is ammunition for six kinds lying about. On a new
// moon, and in its cave, two in three of those that fit neither are ones that do.
void GH_ArmsStock(void)
{
    static const struct { short type, ammo; } loads[] = {
        { MT_CLIP, am_clip }, { MT_MISC17, am_clip }, { MT_MISC22, am_shell }, { MT_MISC23, am_shell },
        { MT_MISC18, am_misl }, { MT_MISC19, am_misl }, { MT_MISC20, am_cell }, { MT_MISC21, am_cell },
        { MT_AMC1, am_bolt }, { MT_AMB1, am_crystal },
    };
    static const short load[NUMAMMO] = { MT_CLIP, MT_MISC22, MT_MISC20, MT_MISC18, MT_AMC1, MT_AMB1 };
    thinker_t *th, *next;
    int want[NUMWEAPONS], n = 0, i, turn = 0;
    if (GH_MODE() != MODE_REACH || gh_run.moon == 0)
        return;
    for (i = 0; i < NUMWEAPONS; i++)
        if (Pl()->weaponowned[i] && weaponinfo[i].ammo != am_noammo && (n == 0 || want[0] != (int)weaponinfo[i].ammo))
            want[n++] = weaponinfo[i].ammo;
    if (n == 0)
        return;
    for (th = thinkercap.next; th != &thinkercap; th = next)
    {
        mobj_t *mo = (mobj_t *)th;
        next = th->next;
        if (th->function.acp1 != (actionf_p1)P_MobjThinker || !(mo->flags & MF_SPECIAL) || mo->flags & MF_DROPPED)
            continue;
        for (i = 0; i < (int)(sizeof(loads) / sizeof(loads[0])) && loads[i].type != mo->type; i++) {}
        if (i == (int)(sizeof(loads) / sizeof(loads[0])) || loads[i].ammo == want[0] || (n > 1 && loads[i].ammo == want[1]) || GH_Rnd(3) == 0)
            continue;
        P_SpawnMobj(mo->x, mo->y, mo->z, load[want[turn++ % n]]);
        P_RemoveMobj(mo);
    }
}

int GH_ArmsKill(mobj_t *t)
{
    if (GH_MODE() != MODE_REACH)
        return 0;
    if (gh_run.relic[1] != 3)               // the grave bag has seen to it (GH_RelicKill)
        GH_ArmsSupply(t, GH_HAS(PK_MAGNET) ? 32 : 16);
    // A shotgunner's own gun is worth leaving only where it may be wanted.
    return t->type != MT_SHOTGUY || (GH_ArmsFull() && !Pl()->weaponowned[wp_shotgun]);
}

void GH_ArmsTrim(player_t *p)
{
    int best[CARRY] = { -1, -1 }, i, k;
    if (GH_ArmsCarried() <= CARRY)
        return;
    for (i = 0; i < NUMWEAPONS; i++)
    {
        int a = weaponinfo[i].ammo, n = i;
        if (i == wp_fist || !p->weaponowned[i])
            continue;
        p->weaponowned[i] = false;
        if (a != am_noammo && p->ammo[a] < 5 * GH_ShotCost(i) && i != (int)p->readyweapon)
            continue;                           // nothing to load it with
        for (k = 0; k < CARRY; k++)
            if (n >= 0 && (best[k] < 0 || GH_WeaponHarm(n, 350) > GH_WeaponHarm(best[k], 350)))
            {
                int t = best[k];
                best[k] = n;
                n = t;
            }
    }
    for (k = 0; k < CARRY; k++)
        if (best[k] >= 0)
            p->weaponowned[best[k]] = true;
    if (best[0] >= 0 && !p->weaponowned[InHand()])
        p->pendingweapon = best[0];
    else if (!p->weaponowned[p->readyweapon])
        p->pendingweapon = InHand();
    if (best[1] >= 0)
        GH_Log("You carry two weapons now: %s and %s.", GH_WeaponName(best[0]), GH_WeaponName(best[1]));
}
