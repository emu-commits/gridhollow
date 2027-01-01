// See bot.h. Included by the test programs.
#include <stdlib.h>
#include <string.h>
#include "bot.h"
#include "gh_native.h"
#include "gh_arms.h"
#include "gh_fall.h"
#include "gh_engine.h"
#include "gh_level.h"
#include "gh_live.h"
#include "gh_monster.h"
#include "gh_gen.h"
#include "gh_keeper.h"
#include "gh_ahead.h"
#include "gh_boss.h"
#include "gh_place.h"
#include "gh_relic.h"
#include "gh_rpg.h"
#include "gh_scene.h"
#include "gh_ship.h"
#include "gh_turn.h"
#include "gh_ui.h"
#include "doomkeys.h"
#include "doomstat.h"
#include "d_items.h"
#include "r_state.h"
#include "r_main.h"

int bot_verbose, bot_actions, bot_trades;
int bot_caves;          // down every moon's cave before the beacon
int bot_lone;           // takes the relics that stand alone, too
int bot_deep;           // goes on down past every beacon
int bot_on;             // at the last beacon: goes on so many times, then home
int bot_direct;         // straight to the cave, picking up only what lies near the way
int bot_relic;          // the relic it goes for (EL_*); 0: the nearest
int bot_style;          // at full speed: how it moves in a fight (STYLE_*)
int (*bot_done)(void);  // stop LiveFloor when this says so; then it leaves things lying, too
static const int bdx[4] = { 1, 0, -1, 0 }, bdy[4] = { 0, 1, 0, -1 };
static short b_dist[GH_MAP_MAX][GH_MAP_MAX];
static unsigned char b_skip[GH_MAP_MAX][GH_MAP_MAX];
static short b_tries[GH_MAP_MAX][GH_MAP_MAX];

static player_t *BP(void) { return &players[consoleplayer]; }
static int BX(void) { return GH_CellOf(BP()->mo->x, 0); }
static int BY(void) { return GH_CellOf(BP()->mo->y, 1); }

static int BKeyFor(int door)
{
    return door == DOOR_PLAIN || (door == DOOR_BLUE && BP()->cards[it_bluecard])
        || (door == DOOR_YELLOW && BP()->cards[it_yellowcard]) || (door == DOOR_RED && BP()->cards[it_redcard]);
}

static int BSolid(int x, int y)
{
    thinker_t *th;
    if (x < 0 || y < 0 || x >= gh_map.w || y >= gh_map.h || gh_map.c[y][x].solid)
        return 1;
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
    {
        mobj_t *mo = (mobj_t *)th;
        if (th->function.acp1 == (actionf_p1)P_MobjThinker && (mo->flags & MF_SOLID) && !mo->player
         && !(GH_MonsterInfo(mo->type)) && GH_CellOf(mo->x, 0) == x && GH_CellOf(mo->y, 1) == y)
            return 1;
    }
    return 0;
}

// Distances from the player, over everything the player could walk now.
static void BMap(int hazards)
{
    static short qx[4096], qy[4096];
    static unsigned char solid[GH_MAP_MAX][GH_MAP_MAX];
    int h = 0, t = 0, x, y, d;
    thinker_t *th;
    memset(solid, 0, sizeof(solid));
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
    {
        mobj_t *mo = (mobj_t *)th;
        if (th->function.acp1 == (actionf_p1)P_MobjThinker && (mo->flags & MF_SOLID) && !mo->player && !GH_MonsterInfo(mo->type))
            solid[GH_CellOf(mo->y, 1)][GH_CellOf(mo->x, 0)] = 1;
    }
    for (y = 0; y < GH_MAP_MAX; y++) for (x = 0; x < GH_MAP_MAX; x++) b_dist[y][x] = -1;
    x = BX(); y = BY();
    // A cut-off corner of rock belongs to a solid cell: start from the open one beside it.
    for (d = 0; d < 9 && gh_map.c[y][x].solid; d++)
        if (!BSolid(BX() + d % 3 - 1, BY() + d / 3 - 1) && gh_map.c[BY() + d / 3 - 1][BX() + d % 3 - 1].feat != FEAT_GATE)
        {
            x = BX() + d % 3 - 1;
            y = BY() + d / 3 - 1;
        }
    b_dist[y][x] = 0; qx[t] = x; qy[t++] = y;
    while (h < t)
    {
        int cx = qx[h], cy = qy[h++];
        if (gh_map.c[cy][cx].feat == FEAT_GATE && h > 1) continue;      // goes no further from there
        for (d = 0; d < 4; d++)
        {
            int nx = cx + bdx[d], ny = cy + bdy[d], s;
            const gh_cell_t *c, *f = &gh_map.c[cy][cx];
            if (nx < 1 || ny < 1 || nx >= gh_map.w - 1 || ny >= gh_map.h - 1 || b_dist[ny][nx] >= 0) continue;
            c = &gh_map.c[ny][nx];
            s = c->floor - f->floor;
            if (c->solid || s > 24 || solid[ny][nx] || (f->rail && s < -24)) continue;
            if (c->feat == FEAT_HAZARD && !hazards) continue;
            if (c->door && GH_DoorClosed(nx, ny) && !BKeyFor(c->door)) continue;
            b_dist[ny][nx] = b_dist[cy][cx] + 1;
            qx[t] = nx; qy[t++] = ny;
        }
    }
}

static int BFace(int dir)
{
    while (GH_GetFacing() != dir)
    {
        int diff = (dir - GH_GetFacing()) & 3;
        if (GH_UiScreen() != UI_NONE) return -1; // a screen came up: the caller looks again
        if (ghn_press(diff == 3 ? 'e' : 'q') < 0) return -3;
    }
    return 0;
}

// Walk one cell toward x,y (b_dist must be fresh). 0 = moved or acted.
static int BStep(int x, int y)
{
    int d, k = 40, ox = BX(), oy = BY();
    while (b_dist[y][x] > 1 && k++ < 4096)
        for (d = 0; d < 4; d++)
        {
            int nx = x + bdx[d], ny = y + bdy[d];
            if (nx >= 0 && ny >= 0 && nx < gh_map.w && ny < gh_map.h && b_dist[ny][nx] == b_dist[y][x] - 1 && gh_map.c[ny][nx].feat != FEAT_GATE
             && gh_map.c[y][x].floor - gh_map.c[ny][nx].floor <= 24
             && !(gh_map.c[ny][nx].rail && gh_map.c[y][x].floor - gh_map.c[ny][nx].floor < -24))
            {
                x = nx; y = ny;
                break;
            }
        }
    for (d = 0; d < 4; d++)
        if (ox + bdx[d] == x && oy + bdy[d] == y) break;
    if (d == 4) return -2;
    { int f = BFace(d); if (f < 0) return f; }
    if (GH_DoorClosed(x, y))
        return ghn_press(' ') < 0 ? -3 : GH_DoorClosed(x, y) ? -2 : 0;
    if (ghn_press('w') < 0) return -3;
    return 0;
}

static mobj_t *BTarget(int *dir, int *dist)
{
    thinker_t *th;
    mobj_t *best = NULL;
    int bd = 99;
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
    {
        mobj_t *mo = (mobj_t *)th;
        int x, y, d, k;
        if (th->function.acp1 != (actionf_p1)P_MobjThinker || !GH_MonsterInfo(mo->type) || mo->health <= 0) continue;
        x = GH_CellOf(mo->x, 0) - BX(); y = GH_CellOf(mo->y, 1) - BY();
        if (x && y) continue;
        d = abs(x) + abs(y);
        if (d >= bd || d > 12 || !P_CheckSight(BP()->mo, mo)) continue;
        for (k = 0; k < 4; k++)
            if ((x > 0) - (x < 0) == bdx[k] && (y > 0) - (y < 0) == bdy[k]) break;
        best = mo; bd = d; *dir = k; *dist = d;
    }
    return best;
}

static int BUseItem(int it)
{
    if (gh_run.bag[it] <= 0) return 0;
    GH_QueueItem(it);
    return ghn_settle(600) < 0 ? -3 : 1;
}

static void BWeapon(int dist)
{
    player_t *p = BP();
    int w = wp_fist;
    if (p->weaponowned[wp_staff]) w = wp_staff;
    if (p->weaponowned[wp_blade]) w = wp_blade;
    if (p->weaponowned[wp_chainsaw]) w = wp_chainsaw;
    if (p->weaponowned[wp_brand]) w = wp_brand;
    if (p->ammo[am_clip] > 0) w = wp_pistol;
    if (p->weaponowned[wp_wand] && p->ammo[am_crystal] > 0) w = wp_wand;
    // One it can keep whatever the distance: changing over takes half a second.
    if (p->weaponowned[wp_crossbow] && p->ammo[am_bolt] > 0) w = wp_crossbow;
    if (p->weaponowned[wp_chaingun] && p->ammo[am_clip] > 4) w = wp_chaingun;
    if (p->weaponowned[wp_shotgun] && p->ammo[am_shell] > 0 && dist <= 6 && w != wp_crossbow) w = wp_shotgun;
    if (p->weaponowned[wp_scepter] && p->ammo[am_crystal] > 1) w = wp_scepter;
    if (p->weaponowned[wp_skull] && p->ammo[am_crystal] > 2) w = wp_skull;
    if (p->weaponowned[wp_eye] && p->ammo[am_crystal] > 0 && p->health * 2 < gh_run.maxhp) w = wp_eye;
    if (p->weaponowned[wp_plasma] && p->ammo[am_cell] > 0) w = wp_plasma;
    if (p->weaponowned[wp_missile] && p->ammo[am_misl] > 0 && dist >= 3) w = wp_missile;
    if (w != (int)p->readyweapon && GH_SelectWeapon(w)) ghn_settle(600);
}

// Can what it holds hurt from afar?
static int BShoots(player_t *p)
{
    return weaponinfo[p->readyweapon].ammo != am_noammo && (p->readyweapon != wp_brand || p->ammo[am_crystal] >= 3);
}

// Weapons lying about, when he can carry no more: is it worth one of his two?
static int BWeaponOf(mobj_t *mo)
{
    static const struct { short spr, wp; } arms[] = {
        { SPR_PIST, wp_pistol }, { SPR_SHOT, wp_shotgun }, { SPR_MGUN, wp_chaingun }, { SPR_LAUN, wp_missile }, { SPR_PLAS, wp_plasma },
        { SPR_CSAW, wp_chainsaw }, { SPR_WSTF, wp_staff }, { SPR_WGWN, wp_wand }, { SPR_WBOW, wp_crossbow }, { SPR_WBLS, wp_scepter },
        { SPR_WBLD, wp_blade }, { SPR_WBRN, wp_brand }, { SPR_WSKS, wp_skull }, { SPR_WEYE, wp_eye },
    };
    int i;
    for (i = 0; i < (int)(sizeof(arms) / sizeof(arms[0])) && (mo->flags & MF_SPECIAL); i++)
        if (arms[i].spr == mo->sprite) return arms[i].wp;
    return -1;
}

static int BWorth(int wp)
{
    int n = GH_WeaponHarm(wp, 350) * GH_Skilled(GH_WeaponSkill(wp)) / 100;
    if (wp == wp_chainsaw || wp == wp_staff || wp == wp_blade || wp == wp_brand) return n / 3;    // it plays from afar
    return wp == wp_missile ? n * 2 / 3 : n;
}

static int BTrade(int wp)
{
    int i, worst = -1;
    for (i = 1; i < NUMWEAPONS; i++)
        if (BP()->weaponowned[i] && (worst < 0 || BWorth(i) < BWorth(worst))) worst = i;
    return worst >= 0 && BWorth(wp) * 10 > BWorth(worst) * 12 ? worst : 0;      // 0: no
}

static int BLoot(mobj_t *mo)
{
    player_t *p = BP();
    int wp = BWeaponOf(mo);
    if (wp > 0 && !p->weaponowned[wp] && GH_ArmsFull() && (bot_done || mo->gh.was || !BTrade(wp))) return 0;
    if (!(mo->flags & MF_SPECIAL) || bot_done) return 0;
    if (mo->info->doomednum >= GH_RELICS && mo->info->doomednum < GH_RELICS + 3 * NUM_RL && !mo->gh.wears && !bot_lone
     && (gh_run.place == PLACE_SURFACE || gh_run.place == PLACE_VAULT)) return 0;
    if (bot_relic && mo->info->doomednum >= GH_RELICS && mo->info->doomednum < GH_RELICS + 3 * NUM_RL
     && (mo->info->doomednum - GH_RELICS) % 3 != bot_relic - 1) return 0;
    if (mo->sprite == SPR_BON1 && p->health >= gh_run.maxhp) return 0;
    if (mo->sprite == SPR_BON2 && p->armorpoints >= 100) return 0;
    if (mo->sprite == SPR_ARM1 && p->armorpoints >= 60) return 0;
    if (mo->sprite == SPR_ARM2 && p->armorpoints >= 100) return 0;
    if ((mo->sprite == SPR_CLIP || mo->sprite == SPR_AMMO) && p->ammo[am_clip] >= p->maxammo[am_clip]) return 0;
    // A gun he has is only more ammunition.
    if (mo->sprite == SPR_SHOT && p->weaponowned[wp_shotgun] && p->ammo[am_shell] >= p->maxammo[am_shell]) return 0;
    if (mo->sprite == SPR_MGUN && p->weaponowned[wp_chaingun] && p->ammo[am_clip] >= p->maxammo[am_clip]) return 0;
    if ((mo->sprite == SPR_SHEL || mo->sprite == SPR_SBOX) && p->ammo[am_shell] >= p->maxammo[am_shell]) return 0;
    if ((mo->sprite == SPR_ROCK || mo->sprite == SPR_BROK) && p->ammo[am_misl] >= p->maxammo[am_misl]) return 0;
    if ((mo->sprite == SPR_CELL || mo->sprite == SPR_CELP) && p->ammo[am_cell] >= p->maxammo[am_cell]) return 0;
    if (mo->sprite == SPR_AMC1 && p->ammo[am_bolt] >= p->maxammo[am_bolt]) return 0;
    if (mo->sprite == SPR_AMB1 && p->ammo[am_crystal] >= p->maxammo[am_crystal]) return 0;
    return 1;
}

// Where to go next: the nearest thing worth having, then what is left to hunt,
// then the way out. 0 = found, 1 = look again, -2 = no way on.
static fixed_t b_itemx, b_itemy;        // where in its cell the wanted item lies

static int BGoal(int *gx, int *gy, int *retries)
{
    player_t *p = BP();
    thinker_t *th;
    int x, y, bx = -1, by = -1, bd = 9999;
    BMap(0);
    // Boxed in by something that burns, it has to wade.
    if (GH_Live() && b_dist[gh_map.exity][gh_map.exitx] < 0) BMap(1);
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
    {
        mobj_t *mo = (mobj_t *)th;
        if (th->function.acp1 != (actionf_p1)P_MobjThinker || !BLoot(mo)) continue;
        x = GH_CellOf(mo->x, 0); y = GH_CellOf(mo->y, 1);
        // At full speed an item can lie in this very cell and still be out of reach.
        if (b_dist[y][x] >= !GH_Live() && b_dist[y][x] < bd && !b_skip[y][x] && gh_map.c[y][x].feat != FEAT_EXIT)
        { bd = b_dist[y][x]; bx = x; by = y; b_itemx = mo->x; b_itemy = mo->y; }
    }
    if (bot_direct && !gh_run.place && gh_map.ngates && !gh_run.opened && (bx < 0 || bd > 7))
    {
        *gx = gh_map.gates[0].x; *gy = gh_map.gates[0].y;
        return 0;
    }
    if (bx < 0 && bot_caves && gh_run.moon && !gh_run.place && gh_map.ngates && !gh_run.opened
     && b_dist[gh_map.gates[0].y][gh_map.gates[0].x] > 0 && p->health * 2 > gh_run.maxhp)
    {
        *gx = gh_map.gates[0].x; *gy = gh_map.gates[0].y;
        return 0;
    }
    if (bx < 0)
    {
        // Hunt what is left, if healthy or if it bars the way, then leave.
        int barred = gh_run.place && b_dist[gh_map.exity][gh_map.exitx] < 0;
        for (th = thinkercap.next; th != &thinkercap; th = th->next)
        {
            mobj_t *mo = (mobj_t *)th;
            if (th->function.acp1 != (actionf_p1)P_MobjThinker || !GH_MonsterInfo(mo->type) || mo->health <= 0) continue;
            x = GH_CellOf(mo->x, 0); y = GH_CellOf(mo->y, 1);
            if (b_dist[y][x] > 0 && b_dist[y][x] < bd && (bot_done || barred || p->health * 10 > gh_run.maxhp * 6))
            { bd = b_dist[y][x]; bx = x; by = y; }
        }
    }
    if (bx < 0)
    {
        int i;
        // Locked out up here, there is a cave to go down.
        for (i = 0; i < gh_map.ngates && b_dist[gh_map.exity][gh_map.exitx] < 0 && !gh_run.place; i++)
            if (b_dist[gh_map.gates[i].y][gh_map.gates[i].x] > 0 && !(gh_run.opened >> gh_map.gates[i].place & 1))
            {
                *gx = gh_map.gates[i].x; *gy = gh_map.gates[i].y;
                return 0;
            }
        if (b_dist[gh_map.exity][gh_map.exitx] < 0) BMap(1);
        if (b_dist[gh_map.exity][gh_map.exitx] < 0)
        {
            // Something left behind earlier (a key with a monster on it, say)?
            if ((*retries)++ < 5) { memset(b_skip, 0, sizeof(b_skip)); memset(b_tries, 0, sizeof(b_tries)); return 1; }
            if (bot_verbose) printf("no way to the exit from %d,%d\n", BX(), BY());
            return -2;
        }
        bx = gh_map.exitx; by = gh_map.exity;
        if (gh_run.place == PLACE_VAULT && gh_run.lit)      // past the beacon: up to the ship, or further down
            for (x = 0; x < gh_map.ngates; x++)
                if (gh_map.gates[x].place == (bot_deep && !GH_LastMoon() ? PLACE_DEEP : PLACE_EXIT)) { bx = gh_map.gates[x].x; by = gh_map.gates[x].y; }
        if (gh_run.place == PLACE_EXIT && GH_LastMoon())
            for (y = 0; y < gh_map.h; y++)
                for (x = 0; x < gh_map.w; x++)
                    if (gh_map.c[y][x].feat == (gh_run.cycle < bot_on ? FEAT_ON : FEAT_HOME)) { bx = x; by = y; }
    }
    *gx = bx; *gy = by;
    return 0;
}

// Aboard the ship: Enter all the way through, as somebody does who reads nothing. It
// hears every message, fits the first thing offered and lands on the first moon.
// 1 landed, -2 no way on.
int BotShip(void)
{
    int i;
    for (i = 0; i < 3000 && !GH_Aboard(); i++) ghn_tic();
    for (i = 0; i < 6; i++) ghn_tic();
    for (i = 0; i < 80 && GH_Aboard() && gameaction == ga_nothing; i++)
    {
        int t;
        ghn_key(1, KEY_ENTER);
        ghn_tic();
        ghn_key(0, KEY_ENTER);
        for (t = 0; t < 40 && GH_Aboard(); t++) ghn_tic();
    }
    if (GH_Aboard() && gameaction == ga_nothing) return -2;
    // The landing: a tap ends it.
    for (i = 0; i < 400 && (gameaction != ga_nothing || GH_SceneActive() || i < 6); i++)
    {
        ghn_tic();
        if (GH_SceneActive() && GH_SceneAt() == 8) { GH_SceneTouch(1); GH_SceneTouch(0); }
    }
    return GH_SceneActive() ? -2 : 1;
}

// Dead on a moon: up again. 0 if that was the end.
int BotWake(void)
{
    if (gh_run.over) return 0;
    ghn_press(KEY_ENTER);
    ghn_settle(300);
    return GH_UiScreen() != UI_DEAD;
}

static void BSettled(void)      // a way to another place was taken: wait for that place
{
    int i;
    for (i = 0; i < 10 && gameaction != ga_nothing; i++) ghn_tic();
}

int BotFloor(int max)
{
    int depth = gh_run.depth, place = gh_run.place, stuck = 0, retries = 0, lastturn = -1;
    memset(b_skip, 0, sizeof(b_skip));
    while (max-- > 0)
    {
        int dir = 0, dist = 0, r, x, y, bx = -1, by = -1, wait = 0;
        player_t *p = BP();
        mobj_t *t;
        bot_actions++;
        if (GH_UiScreen() == UI_WON) return 1;
        if (GH_UiScreen() == UI_DEAD) return -1;
        if (GH_UiScreen() == UI_AGAIN) { ghn_press(KEY_ENTER); continue; }
        if (gh_run.depth != depth || gh_run.place != place) { BSettled(); return 1; }
        if (p->health <= 0) { if (ghn_settle(300) < 0) return -3; continue; }
        if (gh_run.turns == lastturn) { if (++stuck > 60) { if (bot_verbose) printf("stuck at %d,%d facing %d hp %d\n", BX(), BY(), GH_GetFacing(), p->health); return -2; } } else stuck = 0;
        lastturn = gh_run.turns;

        if (p->health * 100 < gh_run.maxhp * 45)
        {
            r = BUseItem(IT_MEDKIT);
            if (!r) r = BUseItem(IT_STIM);
            if (r < 0) return r;
            if (r) continue;
        }
        t = BTarget(&dir, &dist);
        if (t && t->target)
        {
            const gh_monster_t *m = GH_MonsterInfo(t->type);
            if (m->hp >= 60 || p->health * 2 < gh_run.maxhp)
            {
                if (gh_run.fx[FX_WARD] <= 0 && (r = BUseItem(IT_WARD))) { if (r < 0) return r; continue; }
                if (gh_run.fx[FX_BLUR] <= 0 && (r = BUseItem(IT_BLUR))) { if (r < 0) return r; continue; }
                if ((r = BUseItem(IT_FIRE))) { if (r < 0) return r; continue; }
                if (!t->gh.frozen && (r = BUseItem(IT_FROST))) { if (r < 0) return r; continue; }
            }
        }
        if (t)
        {
            BWeapon(dist);
            if (BShoots(p) || dist == 1)
            {
                { int f = BFace(dir); if (f == -3) return -3; if (f < 0) continue; }
                if (bot_verbose > 1) printf("  fire at %s dist %d hp %d\n", GH_NameOf(t), dist, t->health);
                if (ghn_press('f') < 0) return -3;
                continue;
            }
        }
        r = BGoal(&bx, &by, &retries);
        if (r == 1) continue;
        if (r < 0) return r;
        x = BX(); y = BY();
        r = BStep(bx, by);
        if (bot_verbose && stuck > 57) printf("  going to %d,%d from %d,%d -> %d\n", bx, by, x, y, r);
        if (r == -3) return r;
        (void)wait;
        if (BX() == bx && BY() == by)
        {
            int in, out;
            b_skip[by][bx] = 1; // took it, or can't
            // Upon a weapon worth having: lay the worse one down for it.
            if (GH_ArmsAhead(&in) && (out = BTrade(in)) != 0)
            {
                if (out != (int)p->readyweapon && GH_SelectWeapon(out)) ghn_settle(600);
                if (ghn_press('z') < 0) return -3;
                bot_trades += p->weaponowned[in];
            }
        }
        if (BX() == x && BY() == y && r == -2)
        {
            if (bot_verbose) printf("blocked at %d,%d going to %d,%d\n", x, y, bx, by);
            b_skip[by][bx] = 1;
        }
    }
    return 0;
}

// ---------------------------------------------------------------------------
// The same player at full speed, on the sticks. Aims no better than a thumb:
// it looks every few tics, turns no faster than a stick, and shoots when the
// target is roughly ahead.

static int BTurnTo(fixed_t x, fixed_t y, int *off)
{
    int d = (int)(R_PointToAngle2(BP()->mo->x, BP()->mo->y, x, y) - BP()->mo->angle) >> 16;
    *off = d < 0 ? -d : d;
    d /= 3;
    return d > 1200 ? 1200 : d < -1200 ? -1200 : d;
}

// Four ways to move in a fight; the first is what it always did: step aside and shoot,
// back off when they come close.
static double b_ran;     // units covered so far
static int b_hurt;       // and health lost
static int b_khurt, b_ktics;     // of that, while the keeper was after it, and how long that was
enum { STYLE_DODGE, STYLE_CIRCLE, STYLE_STAND, STYLE_CHARGE };

static void BStyle(mobj_t *t, fixed_t dist, int off, int tics, int *fwd, int *side)
{
    static int round = 40;
    if (bot_style == STYLE_CIRCLE)          // keep running round them
    {
        if (tics % 512 == 0) round = -round;
        *side = round;
        *fwd = dist < 110 * FRACUNIT ? -30 : dist > 190 * FRACUNIT ? 40 : 0;
    }
    else if (bot_style == STYLE_STAND)      // stand, wait for the shot, step back only when clawed at
    {
        *side = 0;
        *fwd = 0;
        if (GH_RelicCharge() >= 0 && GH_RelicCharge() < 100 && dist > 100 * FRACUNIT)
            GH_LiveReset();                 // not yet
    }
    else if (bot_style == STYLE_CHARGE)     // straight through them
    {
        *side = 0;
        *fwd = off < 6000 ? 50 : 20;
    }
    (void)t;
}

int LiveFloor(int maxtics)
{
    int depth = gh_run.depth, place = gh_run.place, retries = 0, tics, lastx = 0, lasty = 0, still = 0, dodge = 1, cell = -1, here = 0, foehp = 0, dance = 0;
    mobj_t *foe = NULL;
    memset(b_tries, 0, sizeof(b_tries));
    memset(b_skip, 0, sizeof(b_skip));
    for (tics = 0; tics < maxtics; tics += 4)
    {
        player_t *p = BP();
        thinker_t *th;
        mobj_t *t = NULL;
        fixed_t best = 1200 * FRACUNIT;
        int off = 0, turn, fwd = 0, side = 0, i;

        if (GH_UiScreen() == UI_WON) return 1;
        if (GH_UiScreen() == UI_DEAD) return -1;
        if (GH_UiScreen() == UI_AGAIN) { ghn_press(KEY_ENTER); continue; }
        if (gh_run.depth != depth || gh_run.place != place) { BSettled(); return 1; }
        if (bot_done && bot_done()) return 1;
        if (p->health <= 0) { ghn_tic(); continue; }
        for (th = thinkercap.next; th != &thinkercap; th = th->next)
        {
            mobj_t *mo = (mobj_t *)th;
            fixed_t d;
            if (th->function.acp1 != (actionf_p1)P_MobjThinker || !GH_MonsterInfo(mo->type) || mo->health <= 0) continue;
            d = P_AproxDistance(mo->x - p->mo->x, mo->y - p->mo->y);
            if (d < best && P_CheckSight(p->mo, mo)) { best = d; t = mo; }
        }
        if (t)
        {
            // Changing weapons takes time, and the target may be gone after it.
            fixed_t tx = t->x, ty = t->y;
            BWeapon(best >> 22);
            if (best > 200 * FRACUNIT && !BShoots(p))
                goto walk;      // nothing to shoot with: walk on
            if (!BShoots(p) && best > 64 * FRACUNIT) fwd = 50;
            else if (best < 160 * FRACUNIT && BShoots(p)) fwd = -40;
            turn = BTurnTo(tx, ty, &off);
            if (tics % 96 == 0) dodge = -dodge;
            side = 30 * dodge;
            if (off < 1500 && (t->flags & MF_SHOOTABLE)) GH_LiveTap();
            BStyle(t, best, off, tics, &fwd, &side);
            if (!(t->flags & MF_SHOOTABLE)) { fwd = best < 260 * FRACUNIT ? -50 : 0; side = 0; }      // under the floor: away from there
            // Backing away must not take it up the stairs it came down by.
            if (fwd < 0 && gh_run.place && gh_map.ngates && abs(BX() - gh_map.gates[0].x) + abs(BY() - gh_map.gates[0].y) < 2) fwd = 30;
            // Dancing in and out of its sight for half a minute: stand and turn to it.
            if (t != foe || t->health != foehp) { foe = t; foehp = t->health; dance = 0; }
            else if (++dance > 520) goto walk;      // something is in between: leave it
            else if (dance > 260) fwd = side = 0;
        }
        else
        walk:
        {
            int gx = -1, gy = -1, r = BGoal(&gx, &gy, &retries), x, y, k = 0;
            if (r == 1)                     // a door may still be on its way up
            {
                GH_LiveStick(0, 0, 0, 1);
                for (i = 0; i < 20; i++) ghn_tic();
                continue;
            }
            if (r < 0) return r;
            // One it can't get to in a minute is not worth it.
            if (++b_tries[gy][gx] > 520)
            {
                b_skip[gy][gx] = 1;
                if (bot_verbose > 2)
                    for (th = thinkercap.next; th != &thinkercap; th = th->next)
                    {
                        mobj_t *mo = (mobj_t *)th;
                        if (th->function.acp1 == (actionf_p1)P_MobjThinker && P_AproxDistance(mo->x - p->mo->x, mo->y - p->mo->y) < 160 * FRACUNIT)
                            printf("   type %d at %d,%d flags %x health %d\n", mo->type, mo->x >> 16, mo->y >> 16, mo->flags, mo->health);
                    }
                if (bot_verbose > 2)
                    printf("   door closed %d, ceiling %d, angle %d, z %d floor %d goal by\n", GH_DoorClosed(gx, gy - 1), R_PointInSubsector(GH_CellCentreOf(gx, 0), GH_CellCentreOf(gy - 1, 1))->sector->ceilingheight >> 16, p->mo->angle >> 24, p->mo->z >> 16, p->mo->floorz >> 16);
                if (bot_verbose) printf("gave up on %d,%d from %d,%d (%d,%d) by dist %d\n", gx, gy, BX(), BY(), p->mo->x >> FRACBITS & 63, p->mo->y >> FRACBITS & 63, b_dist[gy][gx]);
            }
            x = gx; y = gy;
            while (b_dist[y][x] > 1 && k++ < 4096)
                for (i = 0; i < 4; i++)
                {
                    int nx = x + bdx[i], ny = y + bdy[i];
                    if (nx >= 0 && ny >= 0 && nx < gh_map.w && ny < gh_map.h && b_dist[ny][nx] == b_dist[y][x] - 1 && gh_map.c[ny][nx].feat != FEAT_GATE
                     && gh_map.c[y][x].floor - gh_map.c[ny][nx].floor <= 24
                     && !(gh_map.c[ny][nx].rail && gh_map.c[y][x].floor - gh_map.c[ny][nx].floor < -24))
                    { x = nx; y = ny; break; }
                }
            if (bot_verbose > 1 && tics > maxtics - 400) printf("  %d,%d to %d,%d by %d,%d off\n", BX(), BY(), gx, gy, x, y);
            // Upon a weapon worth having: lay the worse one down for it.
            if (b_dist[gy][gx] <= 1 && P_AproxDistance(b_itemx - p->mo->x, b_itemy - p->mo->y) < 30 * FRACUNIT && GH_ArmsAhead(&i))
            {
                int out = BTrade(i);
                if (out && out != (int)p->readyweapon) { GH_SelectWeapon(out); ghn_settle(300); }
                GH_LiveStick(0, 0, 0, 1);
                for (i = 0; i < 50 && gameaction == ga_nothing; i++) ghn_tic();
                bot_trades++;
                continue;
            }
            if (b_dist[gy][gx] == 0)
                turn = BTurnTo(b_itemx, b_itemy, &off);
            else
                turn = BTurnTo(GH_CellCentreOf(x, 0), GH_CellCentreOf(y, 1), &off);
            if (off < 3000) fwd = 50; else if (off < 7000) fwd = 15;
            // Running past the same corner over and over: take it slowly.
            if ((b_tries[gy][gx] > 260 || (b_dist[gy][gx] == 0 && b_tries[gy][gx] > 40)) && fwd > 20) fwd = 20;
            // Circling a barrel, say: back off and come at it from the side.
            if (BX() * 100 + BY() != cell) { cell = BX() * 100 + BY(); here = 0; }
            if (++here > 40 && (here >> 3 & 3) == 0) { fwd = -50; side = 40 * dodge; }
            if (GH_DoorClosed(x, y))
            {
                if (off < 3000) { ghn_key(1, ' '); ghn_key(0, ' '); }
            }
            if (P_AproxDistance(p->mo->x - lastx, p->mo->y - lasty) < 4 * FRACUNIT)
            {
                if (++still % 16 == 15) { side = 40; fwd = -30; }
                if (still > 300) { if (bot_verbose && still % 200 == 0) printf("live: stuck at %d,%d (%d,%d) going to %d,%d by %d,%d off %d door %d angle %d\n", BX(), BY(), p->mo->x >> FRACBITS & 63, p->mo->y >> FRACBITS & 63, gx, gy, x, y, off, GH_DoorClosed(x, y), (int)(p->mo->angle >> 24)); b_skip[gy][gx] = 1; }
                if (still > 900)
                {
                    if (bot_verbose)
                        for (y = BY() + 4; y >= BY() - 4; y--)
                        {
                            for (x = BX() - 6; x <= BX() + 6; x++)
                                printf("%c", x == BX() && y == BY() ? '@' : x < 0 || y < 0 || x >= gh_map.w || y >= gh_map.h || gh_map.c[y][x].solid ? '#'
                                    : BSolid(x, y) ? 'o' : gh_map.c[y][x].door ? '+' : gh_map.c[y][x].feat ? '~' : '.');
                            printf("   %d\n", y);
                        }
                    return -2;
                }
            }
            else { still = 0; lastx = p->mo->x; lasty = p->mo->y; }
        }
        for (i = 0; i < 4; i++)
        {
            fixed_t ox = p->mo->x, oy = p->mo->y;
            int had = p->health;
            GH_LiveStick(fwd, side, turn, 1);
            ghn_tic();
            if (BP()->mo == p->mo) b_ran += P_AproxDistance(p->mo->x - ox, p->mo->y - oy) / 65536.0;
            if (p->health < had) b_hurt += had - p->health;
            if (GH_Rival() && GH_IsKeeper(GH_Rival()->type)) { b_ktics++; if (p->health < had) b_khurt += had - p->health; }
            // The turn was worked out for where it looked; don't overshoot.
            if (off < 1200 * 3 * (i + 1)) turn = 0;
        }
    }
    return 0;
}
