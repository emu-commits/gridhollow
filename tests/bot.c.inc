// See bot.h. Included by the test programs.
#include <stdlib.h>
#include <string.h>
#include "bot.h"
#include "gh_native.h"
#include "gh_engine.h"
#include "gh_level.h"
#include "gh_monster.h"
#include "gh_rpg.h"
#include "gh_turn.h"
#include "gh_ui.h"
#include "doomstat.h"
#include "d_items.h"
#include "r_state.h"

int bot_verbose, bot_actions;
static const int bdx[4] = { 1, 0, -1, 0 }, bdy[4] = { 0, 1, 0, -1 };
static short b_dist[GH_MAP_MAX][GH_MAP_MAX];
static unsigned char b_skip[GH_MAP_MAX][GH_MAP_MAX];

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
    b_dist[y][x] = 0; qx[t] = x; qy[t++] = y;
    while (h < t)
    {
        int cx = qx[h], cy = qy[h++];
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
            if (nx >= 0 && ny >= 0 && nx < gh_map.w && ny < gh_map.h && b_dist[ny][nx] == b_dist[y][x] - 1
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
    if (p->weaponowned[wp_chainsaw]) w = wp_chainsaw;
    if (p->ammo[am_clip] > 0) w = wp_pistol;
    if (p->weaponowned[wp_chaingun] && p->ammo[am_clip] > 4) w = wp_chaingun;
    if (p->weaponowned[wp_shotgun] && p->ammo[am_shell] > 0 && dist <= 6) w = wp_shotgun;
    if (p->weaponowned[wp_plasma] && p->ammo[am_cell] > 0) w = wp_plasma;
    if (p->weaponowned[wp_missile] && p->ammo[am_misl] > 0 && dist >= 3) w = wp_missile;
    if (w != (int)p->readyweapon && GH_SelectWeapon(w)) ghn_settle(600);
}

static int BLoot(mobj_t *mo)
{
    player_t *p = BP();
    if (!(mo->flags & MF_SPECIAL)) return 0;
    if (mo->sprite == SPR_BON1 && p->health >= gh_run.maxhp) return 0;
    if (mo->sprite == SPR_BON2 && p->armorpoints >= 100) return 0;
    if (mo->sprite == SPR_ARM1 && p->armorpoints >= 60) return 0;
    if (mo->sprite == SPR_ARM2 && p->armorpoints >= 100) return 0;
    if ((mo->sprite == SPR_CLIP || mo->sprite == SPR_AMMO) && p->ammo[am_clip] >= p->maxammo[am_clip]) return 0;
    if ((mo->sprite == SPR_SHEL || mo->sprite == SPR_SBOX) && p->ammo[am_shell] >= p->maxammo[am_shell]) return 0;
    if ((mo->sprite == SPR_ROCK || mo->sprite == SPR_BROK) && p->ammo[am_misl] >= p->maxammo[am_misl]) return 0;
    if ((mo->sprite == SPR_CELL || mo->sprite == SPR_CELP) && p->ammo[am_cell] >= p->maxammo[am_cell]) return 0;
    return 1;
}

int BotFloor(int max)
{
    int depth = gh_run.depth, stuck = 0, retries = 0, lastturn = -1;
    memset(b_skip, 0, sizeof(b_skip));
    while (max-- > 0)
    {
        int dir = 0, dist = 0, r, x, y, bx = -1, by = -1, bd = 9999, wait = 0;
        player_t *p = BP();
        mobj_t *t;
        thinker_t *th;
        bot_actions++;
        if (GH_UiScreen() == UI_STAT)
        {
            static const int pick[] = { 1, 2, 1, 2, 0 };
            int n;
            for (n = pick[gh_run.level % 5]; n > 0; n--) ghn_press('s');
            ghn_press(13);
            continue;
        }
        if (GH_UiScreen() == UI_WON) return 1;
        if (GH_UiScreen() == UI_DEAD) return -1;
        if (gh_run.depth != depth) return 1;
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
            if (weaponinfo[p->readyweapon].ammo != am_noammo || dist == 1)
            {
                { int f = BFace(dir); if (f == -3) return -3; if (f < 0) continue; }
                if (bot_verbose > 1) printf("  fire at %s dist %d hp %d\n", GH_NameOf(t), dist, t->health);
                if (ghn_press('f') < 0) return -3;
                continue;
            }
        }
        BMap(0);
        // Nearest thing worth having.
        for (th = thinkercap.next; th != &thinkercap; th = th->next)
        {
            mobj_t *mo = (mobj_t *)th;
            if (th->function.acp1 != (actionf_p1)P_MobjThinker || !BLoot(mo)) continue;
            x = GH_CellOf(mo->x, 0); y = GH_CellOf(mo->y, 1);
            if (b_dist[y][x] > 0 && b_dist[y][x] < bd && !b_skip[y][x] && gh_map.c[y][x].feat != FEAT_EXIT)
            { bd = b_dist[y][x]; bx = x; by = y; }
        }
        if (bx < 0)
        {
            // Hunt what is left, if healthy, then leave.
            for (th = thinkercap.next; th != &thinkercap; th = th->next)
            {
                mobj_t *mo = (mobj_t *)th;
                if (th->function.acp1 != (actionf_p1)P_MobjThinker || !GH_MonsterInfo(mo->type) || mo->health <= 0) continue;
                x = GH_CellOf(mo->x, 0); y = GH_CellOf(mo->y, 1);
                if (b_dist[y][x] > 0 && b_dist[y][x] < bd && p->health * 10 > gh_run.maxhp * 6)
                { bd = b_dist[y][x]; bx = x; by = y; }
            }
        }
        if (bx < 0)
        {
            if (b_dist[gh_map.exity][gh_map.exitx] < 0) BMap(1);
            if (b_dist[gh_map.exity][gh_map.exitx] < 0)
            {
                // Something left behind earlier (a key with a monster on it, say)?
                if (retries++ < 5) { memset(b_skip, 0, sizeof(b_skip)); continue; }
                if (bot_verbose) printf("no way to the exit from %d,%d\n", BX(), BY());
                return -2;
            }
            bx = gh_map.exitx; by = gh_map.exity;
        }
        x = BX(); y = BY();
        r = BStep(bx, by);
        if (bot_verbose && stuck > 57) printf("  going to %d,%d dist %d from %d,%d -> %d\n", bx, by, bd, x, y, r);
        if (r == -3) return r;
        (void)wait;
        if (BX() == bx && BY() == by) b_skip[by][bx] = 1; // took it, or can't
        if (BX() == x && BY() == y && r == -2)
        {
            if (bot_verbose) printf("blocked at %d,%d going to %d,%d\n", x, y, bx, by);
            b_skip[by][bx] = 1;
        }
    }
    return 0;
}
