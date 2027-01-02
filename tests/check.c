// Native checks: levels, rules, monsters, screens and saves. Runs the real
// engine on a clock that jumps, so the whole set takes seconds.
// Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
//   check gridhollow.wad [group]      groups: rules save look scene arms heights cave levels monsters small floors open views
#include <stdarg.h>
#include <math.h>
#include <stdio.h>
#include "bot.c.inc"
fixed_t GH_SizeOf(mobj_t *mo);
#include "gh_boss.h"
#include "gh_dawn.h"
#include "gh_gen.h"
#include "gh_live.h"
#include "gh_look.h"
#include "gh_moon.h"
#include "gh_save.h"
#include "gh_scene.h"
#include "i_video.h"
#include "r_data.h"
#include "r_main.h"
#include "r_plane.h"
#include "r_sky.h"
#include "r_things.h"
#include "i_swap.h"
#include "tables.h"
#include "w_wad.h"
#include "z_zone.h"

static int s_fail, s_ok;
static void Check(int ok, const char *fmt, ...)
{
    char b[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    printf("%s %s\n", ok ? "ok  " : "FAIL", b);
    if (ok) s_ok++; else s_fail++;
}

static void Start(int mode, int seed)
{
    GH_UiOpen(UI_NONE);
    GH_NewRun(mode, seed);
    ghn_settle(300);
}

static int PressN(const char *keys)
{
    int r = 0;
    for (; *keys; keys++)
        if (ghn_press(*keys) < 0) r = -1;
    return r;
}

void D_Display(void);
static int Go(int x, int y) { return GH_DebugOp(14, x * 100 + y); }

static void KillAll(void)
{
    thinker_t *th;
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
    {
        mobj_t *mo = (mobj_t *)th;
        if (th->function.acp1 == (actionf_p1)P_MobjThinker && GH_MonsterInfo(mo->type) && mo->health > 0)
            P_RemoveMobj(mo);
    }
    ghn_settle(300);
}

// ---------------------------------------------------------------------------

// Every cell's centre must land in a sector with that cell's heights, and no
// view may leave a pixel undrawn.
static int BadCells(void)
{
    int x, y, bad = 0;
    for (y = 0; y < gh_map.h; y++)
        for (x = 0; x < gh_map.w; x++)
        {
            const gh_cell_t *c = &gh_map.c[y][x];
            static const int off[9][2] = { {32,32}, {4,4}, {60,4}, {4,60}, {60,60}, {32,4}, {32,60}, {4,32}, {60,32} };
            int k;
            if (c->solid) continue;
            for (k = 0; k < 9; k++)
            {
                sector_t *s = R_PointInSubsector((x * 64 + off[k][0]) << FRACBITS, (y * 64 + off[k][1]) << FRACBITS)->sector;
                if (s->floorheight >> FRACBITS != c->floor) { bad++; break; }
                if (!c->door && s->ceilingheight >> FRACBITS != c->ceil) { bad++; break; }
            }
        }
    return bad;
}

// Where to look in the hole hunt: ahead, then up and down to the limit, turned
// to angles that the four facings never show.
static const int looks[][2] = { {0,0}, {8192,GH_LOOK_ROWS}, {5000,-GH_LOOK_ROWS} };
#define NLOOKS 3

static int Undrawn(int step)
{
    int x, y, f, holes = 0, n = 0;
    player_t *p = BP();
    fixed_t ox = p->mo->x, oy = p->mo->y, oz = p->mo->z;
    int rows = GH_ViewRows();
    for (y = 1; y < gh_map.h - 1; y++)
        for (x = 1; x < gh_map.w - 1; x++)
        {
            if (gh_map.c[y][x].solid || gh_map.c[y][x].door || (n++ % step)) continue;
            GH_Place(p->mo, GH_CellCentreOf(x, 0), GH_CellCentreOf(y, 1));
            p->mo->z = p->mo->floorz;
            p->viewz = p->mo->z + 41 * FRACUNIT;
            for (f = 0; f < 4 * NLOOKS; f++)
            {
                int i, h = 0;
                p->mo->angle = (angle_t)f << 30;
                gh_look_yaw = looks[f / 4][0];
                gh_look_rows = looks[f / 4][1];
                memset(I_VideoBuffer, 251, 320 * rows); // a pink no texture uses
                R_RenderPlayerView(p);
                for (i = 0; i < 320 * rows; i++) h += I_VideoBuffer[i] == 251;
                if (h) holes++;
            }
        }
    gh_look_yaw = gh_look_rows = 0;
    GH_Place(p->mo, ox, oy);
    p->mo->z = oz;
    P_CalcHeight(p);
    return holes;
}

static void Levels(void)
{
    Start(MODE_GATEHOUSE, 7);
    Check(BadCells() == 0, "gatehouse: every cell sits in the right sector (%d lines, %d sectors, %d nodes)",
          GH_LumpCounts(0), GH_LumpCounts(1), GH_LumpCounts(4));
    Check(Undrawn(3) == 0, "gatehouse: no view leaves an undrawn pixel");
    BMap(1);
    Check(b_dist[gh_map.exity][gh_map.exitx] < 0, "gatehouse: the way down is locked away without the key");
    BP()->cards[it_bluecard] = true;
    BMap(0);
    Check(b_dist[gh_map.exity][gh_map.exitx] > 20, "gatehouse: with the key it is %d steps away", b_dist[gh_map.exity][gh_map.exitx]);
    BP()->cards[it_bluecard] = false;
    KillAll();
    Go(17, 14); GH_DebugOp(15, 0);
    PressN(" ");
    Check(GH_DoorClosed(18, 14), "the blue door stays shut without the key: \"%s\"", GH_LogLine(0, NULL));
    BP()->cards[it_bluecard] = true;
    PressN(" ");
    Check(!GH_DoorClosed(18, 14), "and opens with it");
    PressN("ww");
    Check(BX() == 19 && BY() == 14, "the player walks through");
    Go(gh_map.exitx, gh_map.exity - 1); GH_DebugOp(15, 1);
    PressN("w");
    Check(GH_UiScreen() == UI_WON && gh_run.over == 2, "stepping on the red pad wins");
    Check(!GH_SaveExists(), "a finished run leaves no save");
}

static void Rules(void)
{
    int i, n, hits = 0, turns, hp;
    mobj_t *t = NULL;
    thinker_t *th;

    Start(MODE_GATEHOUSE, 11);
    Check(BP()->health == 80 && gh_run.level == 1 && BP()->ammo[am_clip] == 40, "a new run starts at level 1 with 80 health and 40 bullets");
    turns = gh_run.turns;
    PressN("qe");
    Check(gh_run.turns == turns, "turning costs no turn");
    PressN("w");
    Check(gh_run.turns == turns + 1, "a step costs one turn");
    KillAll();
    GH_DebugOp(1, 2);
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
        if (th->function.acp1 == (actionf_p1)P_MobjThinker && ((mobj_t *)th)->type == MT_TROOP && ((mobj_t *)th)->health > 0) t = (mobj_t *)th;
    n = GH_HitChance(t);
    Check(n > 40 && n < 90, "chance to hit a serpentipede with the pistol is %d%%", n);
    gh_run.aim += 3;
    Check(GH_HitChance(t) > n, "more aim, better chance (%d%%)", GH_HitChance(t));
    gh_run.aim -= 3;
    for (i = 0; i < 20000; i++) hits += GH_Dice(2, 6);
    Check(hits > 20000 * 6.9 && hits < 20000 * 7.1, "2d6 averages %.2f", hits / 20000.0);

    GH_GiveXp(GH_XpFor(1));
    PressN("z");
    Check(gh_run.level == 2 && GH_UiScreen() == UI_NONE && gh_run.aim == 4 && gh_run.tough == 3 && gh_run.might == 3
          && GH_LevelUpLine() && !strcmp(GH_LevelUpLine(), "Aim 4"), "enough XP raises the level, and aim, with no screen to answer");
    i = gh_run.maxhp;
    GH_GiveXp(GH_XpFor(2));
    Check(gh_run.level == 3 && gh_run.tough == 4 && gh_run.maxhp == i + 14, "the next level raises toughness");
    GH_GiveXp(GH_XpFor(3) + GH_XpFor(4));
    Check(gh_run.level == 5 && gh_run.might == 4 && gh_run.aim == 5 && gh_run.tough == 4, "then might, then aim again, two levels at once too");
    PressN("zz");
    Check(!GH_LevelUpLine(), "and the notice goes away");
    // A run saved while the old level-up screen was waiting.
    gh_run.points = 2;
    GH_SaveNow();
    GH_UiOpen(UI_TITLE);
    gamestate = GS_DEMOSCREEN;
    ghn_settle(100);
    ghn_press(13);
    ghn_settle(300);
    Check(gh_run.active && gh_run.points == 0 && gh_run.might == 5 && gh_run.aim == 6 && GH_UiScreen() == UI_NONE, "an old save with picks waiting gets them on loading");

    KillAll();
    hp = BP()->health = BP()->mo->health = 30;
    gh_run.bag[IT_MEDKIT] = 1;
    PressN("i");
    Check(GH_UiScreen() == UI_BAG && GH_UiRows() == 2, "the bag lists the medkit");
    turns = gh_run.turns;
    ghn_press(13);
    Check(BP()->health >= hp + 40 && gh_run.bag[IT_MEDKIT] == 0 && gh_run.turns == turns + 1, "using it heals %d and takes a turn", BP()->health - hp);
    gh_run.bag[IT_STIM] = 1;
    BP()->health = BP()->mo->health = gh_run.maxhp;
    PressN("i"); ghn_press(13);
    Check(gh_run.bag[IT_STIM] == 1, "a stimpack isn't wasted at full health");

    GH_DebugOp(1, 1); GH_DebugOp(5, 42);
    gh_run.bag[IT_FROST] = 1;
    PressN("i"); ghn_press('s'); ghn_press(13);
    n = GH_DebugState(23);
    PressN("zz");
    Check(GH_DebugState(23) == n, "frost holds a monster in sight still");
    KillAll();
    gh_run.bag[IT_BLINK] = 1;
    { int x = BX(), y = BY(); GH_QueueItem(IT_BLINK); ghn_settle(300);
      Check(abs(BX() - x) + abs(BY() - y) >= 4 && !gh_map.c[BY()][BX()].solid, "blink jumps from %d,%d to %d,%d", x, y, BX(), BY()); }
    Check(P_CheckPosition(BP()->mo, BP()->mo->x, BP()->mo->y), "and lands somewhere with room");

    // Armor soaks part of a hit; a ward halves it.
    { int plain = 0, armor = 0;
      for (i = 0; i < 400; i++) { int h; BP()->health = BP()->mo->health = 500; BP()->armortype = 0; BP()->armorpoints = 0; h = 500;
        GH_DebugOp(1, 0); P_DamageMobj(BP()->mo, NULL, NULL, 12); plain += h - BP()->health;
        BP()->health = BP()->mo->health = 500; BP()->armortype = 2; BP()->armorpoints = 100;
        P_DamageMobj(BP()->mo, NULL, NULL, 12); armor += 500 - BP()->health; KillAll(); if (i == 20) break; }
      Check(armor < plain * 7 / 10, "red armor takes about half of a hit (%d against %d)", armor, plain); }
    Start(MODE_GATEHOUSE, 11);
    GH_DebugOp(13, 0);
    ghn_settle(400);
    Check(GH_UiScreen() == UI_DEAD && gh_run.over == 1, "at zero health the death screen opens");
    Check(!GH_SaveExists(), "and the save is gone");
    ghn_press(13);
    Check(GH_DebugState(0) && BP()->health == 80 && gh_run.turns == 0, "Play again starts a fresh run (%d, %d health, %d turns)", GH_DebugState(0), BP()->health, gh_run.turns);
    PressN("`");
    Check(GH_UiScreen() == UI_PAUSE, "Esc or ` pauses");
    for (i = 0; i < 5; i++) PressN("s");
    ghn_press(13);
    Check(GH_UiScreen() == UI_TITLE && GH_SaveExists(), "Save and leave goes to the title (\"%s\")", GH_SaveSummary());
}

static void Saves(void)
{
    // Play some turns, save, note where a fixed set of moves leads; load the
    // save, make the same moves, and compare the whole world.
    static const char moves[] = "wwfzwfqwwfewwfzffwwqwwzzf";
    static unsigned char copy[512 * 1024];
    int kept;
    int seed, same = 0, tried = 0, exact = 0, i;
    for (seed = 1; seed <= 12; seed++)
    {
        unsigned int before, after1, after2, back;
        Start(seed & 1 ? MODE_GATEHOUSE : MODE_DESCENT, seed * 77);
        gh_run.maxhp = 400;
        BP()->health = BP()->mo->health = 400;
        BP()->ammo[am_clip] = 150;
        BotFloor(20 + seed * 9);
        if (gh_run.over || GH_UiScreen() != UI_NONE || !GH_BetweenTurns()) continue;
        tried++;
        GH_SaveNow();
        before = GH_WorldHash();
        kept = GH_PlatRead(0, copy, sizeof(copy)); // playing on overwrites the slot
        PressN(moves);
        // Walked out: the next key started another run, somewhere new.
        if (gh_run.over || gh_run.seed != (unsigned)seed * 77) { tried--; continue; }
        after1 = GH_WorldHash();
        GH_PlatWrite(0, copy, kept);
        GH_SaveExists();
        GH_UiOpen(UI_TITLE);
        gamestate = GS_DEMOSCREEN;
        ghn_settle(100);
        ghn_press(13); // Continue
        back = GH_WorldHash();
        exact += back == before;
        PressN(moves);
        after2 = GH_WorldHash();
        same += after1 == after2;
    }
    Check(tried >= 8 && exact == tried, "%d of %d saves come back exactly as they were", exact, tried);
    Check(same == tried, "%d of %d replay the next %d moves identically", same, tried, (int)strlen(moves));
    i = ghn_writes;
    Start(MODE_GATEHOUSE, 5);
    KillAll();
    i = ghn_writes;
    PressN("zzz");
    Check(ghn_writes == i + 3, "the run is saved after every turn");
    {
        // A damaged save must not break the title screen.
        unsigned char junk[4000];
        int k;
        GH_PlatRead(0, junk, sizeof(junk));
        for (k = 8; k < 200; k++) junk[k] ^= 0x5a;
        GH_PlatWrite(0, junk, sizeof(junk));
        Check(GH_SaveLoad() == 0 && !GH_SaveExists(), "a damaged save is dropped, not loaded");
    }
}

static void Monsters(void)
{
    int i, opened = 0, ok = 1, d;
    // Behind a plain door: a zombie opens it, a worm can't.
    Start(MODE_GATEHOUSE, 21);
    KillAll();
    Go(5, 5);
    BP()->health = BP()->mo->health = 5000; gh_run.maxhp = 5000;
    {
        extern mobj_t *P_SpawnMobj(fixed_t, fixed_t, fixed_t, mobjtype_t);
        mobj_t *z = P_SpawnMobj(GH_CellCentreOf(12, 0), GH_CellCentreOf(5, 1), ONFLOORZ, MT_SERGEANT);
        z->target = BP()->mo; z->gh.lastx = 5; z->gh.lasty = 5;
        P_SetMobjState(z, z->info->seestate);
        for (i = 0; i < 8; i++) { z->gh.lost = 0; PressN("z"); }
        Check(GH_DoorClosed(9, 4) && GH_CellOf(z->x, 0) > 9, "a flesh worm can't open the door");
        P_RemoveMobj(z);
        z = P_SpawnMobj(GH_CellCentreOf(12, 0), GH_CellCentreOf(5, 1), ONFLOORZ, MT_POSSESSED);
        z->target = BP()->mo; z->gh.lastx = 5; z->gh.lasty = 5;
        P_SetMobjState(z, z->info->seestate);
        for (i = 0; i < 8 && !opened; i++) { z->gh.lost = 0; PressN("z"); opened = !GH_DoorClosed(9, 4); }
        Check(opened, "a zombie opens it on turn %d", i);
        for (i = 0; i < 6; i++) PressN("z");
        Check(GH_CellOf(z->x, 0) <= 9 || z->gh.attacks > 0, "and comes through or shoots");
    }
    // Losing sight of the player: goes to the last place, then gives up.
    Start(MODE_GATEHOUSE, 22);
    KillAll();
    {
        mobj_t *z;
        Go(5, 5);
        z = P_SpawnMobj(GH_CellCentreOf(5, 0), GH_CellCentreOf(8, 1), ONFLOORZ, MT_SERGEANT);
        z->target = BP()->mo; z->gh.lastx = 5; z->gh.lasty = 7; z->gh.lost = 3;
        P_SetMobjState(z, z->info->seestate);
        Go(22, 3);
        for (i = 0; i < 40 && z->target; i++) PressN("z");
        Check(z->target == NULL && i >= 8, "a monster that lost the player sleeps again after %d turns", i);
    }
    // Many fights: nobody attacks off a row or column, and cells hold one each.
    for (d = 0; d < 6 && ok; d++)
    {
        Start(MODE_GATEHOUSE, 30 + d);
        BP()->health = BP()->mo->health = 9000; gh_run.maxhp = 9000;
        for (i = 0; i < 5; i++) GH_DebugOp(1, 1 + i % 4);
        for (i = 0; i < 25 && ok; i++)
        {
            thinker_t *a, *b;
            PressN("z");
            for (a = thinkercap.next; a != &thinkercap; a = a->next)
            {
                mobj_t *m = (mobj_t *)a;
                if (a->function.acp1 != (actionf_p1)P_MobjThinker || !GH_MonsterInfo(m->type) || m->health <= 0) continue;
                if (GH_CellOf(m->x, 0) == BX() && GH_CellOf(m->y, 1) == BY()) ok = 0;
                for (b = a->next; b != &thinkercap; b = b->next)
                {
                    mobj_t *n = (mobj_t *)b;
                    if (b->function.acp1 != (actionf_p1)P_MobjThinker || !GH_MonsterInfo(n->type) || n->health <= 0) continue;
                    if (GH_CellOf(m->x, 0) == GH_CellOf(n->x, 0) && GH_CellOf(m->y, 1) == GH_CellOf(n->y, 1)) ok = 0;
                }
            }
        }
    }
    Check(ok, "crowds: never two creatures in one cell");
    Check(GH_DebugState(31) == 0, "no attack started off a row or column (%d)", GH_DebugState(31));
}

// Walk gh_map from the start with the given keys, over the things' own list,
// without help from the generator's code. Fills b_dist.
static int WalkFloor(int keys, int burns)
{
    static short qx[4096], qy[4096];
    static const short solid[] = { 30, 31, 32, 33, 35, 36, 37, 41, 42, 43, 44, 45, 46, 47, 48, 54, 55, 56, 57, 70, 2028, 2035 };
    static unsigned char block[GH_MAP_MAX][GH_MAP_MAX];
    int h = 0, t = 0, i, k, d, n = 0;
    memset(block, 0, sizeof(block));
    memset(b_dist, -1, sizeof(b_dist));
    for (i = 0; i < gh_map.nthings; i++)
        for (k = 0; k < (int)(sizeof(solid) / sizeof(solid[0])); k++)
            if (gh_map.things[i].type == solid[k]) block[gh_map.things[i].y][gh_map.things[i].x] = 1;
    qx[t] = gh_map.startx; qy[t++] = gh_map.starty;
    b_dist[gh_map.starty][gh_map.startx] = 0;
    while (h < t)
    {
        int cx = qx[h], cy = qy[h++];
        n++;
        for (d = 0; d < 4; d++)
        {
            int nx = cx + bdx[d], ny = cy + bdy[d];
            const gh_cell_t *a = &gh_map.c[cy][cx], *b = &gh_map.c[ny][nx];
            if (b->solid || block[ny][nx] || b_dist[ny][nx] >= 0 || abs(a->floor - b->floor) > 24) continue;
            if (b->door > DOOR_PLAIN && !(keys >> b->door & 1)) continue;
            if (b->feat == FEAT_HAZARD && !burns) continue;
            b_dist[ny][nx] = b_dist[cy][cx] + 1;
            qx[t] = nx; qy[t++] = ny;
        }
    }
    return n;
}

static void Floors(void)
{
    int seed, d, i, floors = 0, noway = 0, open = 0, inrock = 0, lost = 0, twice = 0, tries = 0, big = 0, same = 1;
    int minrooms = 99, boss = 0;
    unsigned int hash = 0;
    for (seed = 1; seed <= 250; seed++)
        for (d = 1; d <= GH_LAST_FLOOR; d++)
        {
            int keys = 0, before, rooms = 0;
            static unsigned char used[GH_MAP_MAX][GH_MAP_MAX];
            GH_MakeFloor(MODE_DESCENT, d, seed * 7717);
            floors++;
            if (GH_GenTries > tries) tries = GH_GenTries;
            WalkFloor(0, 1);
            open += b_dist[gh_map.exity][gh_map.exitx] >= 0;    // reached without the key
            do
            {
                before = keys;
                WalkFloor(keys, 0);
                for (i = 0; i < gh_map.nthings; i++)
                    if (b_dist[gh_map.things[i].y][gh_map.things[i].x] >= 0)
                        keys |= gh_map.things[i].type == 5 ? 1 << DOOR_BLUE : gh_map.things[i].type == 13 ? 1 << DOOR_RED : 0;
            } while (keys != before);
            noway += b_dist[gh_map.exity][gh_map.exitx] < 0;    // can't be finished
            WalkFloor(keys, 1);
            memset(used, 0, sizeof(used));
            for (i = 0; i < gh_map.nthings; i++)
            {
                const gh_thing_t *t = &gh_map.things[i];
                if (gh_map.c[t->y][t->x].solid || gh_map.c[t->y][t->x].door) inrock++;
                if (used[t->y][t->x]++) twice++;
                if (GH_GenPickup(t->type) && b_dist[t->y][t->x] < 0) lost++;
                boss += t->type == 16;
            }
            for (i = 0; i < gh_map.w * gh_map.h; i++)
                if (gh_map.c[i / gh_map.w][i % gh_map.w].room > rooms) rooms = gh_map.c[i / gh_map.w][i % gh_map.w].room;
            if (rooms < minrooms) minrooms = rooms;
            if (seed % 10 == 0)
            {
                if (!GH_BuildLumps()) noway++;
                for (i = 0; i < 5; i++) if (GH_LumpCounts(i) > big) big = GH_LumpCounts(i);
                hash = GH_LumpsHash();
                GH_MakeFloor(MODE_DESCENT, d, seed * 7717);
                GH_BuildLumps();
                same &= hash == GH_LumpsHash();
            }
        }
    Check(noway == 0, "%d floors made, every one can be finished with its keys", floors);
    Check(open == 0, "none can be finished without the key");
    Check(lost == 0, "every item on them can be reached (%d can't)", lost);
    Check(inrock == 0 && twice == 0, "nothing stands in rock, in a doorway or in the same cell as something else");
    Check(tries < 20, "at most %d tries for one floor", tries);
    Check(minrooms >= 7, "at least %d rooms on a floor", minrooms);
    Check(boss == 250, "the last floor always has its boss, and no other floor does");
    Check(same, "the same seed always makes the same floor");
    Check(big < 32768, "level tables stay in range (largest %d)", big);
}

// Load generated floors in the engine and look around in them.
static int s_step = 3;
static void Views(int from, int to)
{
    int seed, d, bad = 0, holes = 0, n = 0;
    for (seed = from; seed <= to; seed++)
        for (d = 1; d <= GH_LAST_FLOOR; d++)
        {
            int b, h;
            Start(MODE_DESCENT, seed * 131);
            if (d > 1) { GH_DebugOp(21, d); ghn_settle(300); }
            b = BadCells();
            h = Undrawn(s_step);
            if (b || h) printf("seed %d floor %d: %d bad cells, %d views with holes\n", seed * 131, d, b, h);
            bad += b; holes += h; n++;
        }
    Check(bad == 0, "generated floors: every cell of %d floors sits in the right sector", n);
    Check(holes == 0, "generated floors: no view leaves an undrawn pixel");
}

static void Descent(void)
{
    int i, hp, n;
    Start(MODE_DESCENT, 31);
    KillAll();
    BP()->cards[it_bluecard] = true;
    gh_run.bag[IT_MEDKIT] = 2;
    BP()->ammo[am_clip] = 77;
    Go(gh_map.exitx + 1, gh_map.exity); GH_DebugOp(15, 2);
    if (BX() != gh_map.exitx + 1) { Go(gh_map.exitx, gh_map.exity + 1); GH_DebugOp(15, 3); }
    PressN("w");
    ghn_settle(300);
    Check(gh_run.depth == 2 && GH_UiScreen() == UI_NONE, "the red pad leads down to floor %d", gh_run.depth);
    Check(gh_run.bag[IT_MEDKIT] == 2 && BP()->ammo[am_clip] == 77, "the bag and bullets come along");
    Check(!BP()->cards[it_bluecard], "the key stays behind");
    PressN("z");
    Check(GH_SaveExists(), "the run is saved");
    // Blink never lands behind a locked door.
    for (i = n = 0; i < 40; i++)
    {
        GH_Blink();
        BMap(1);
        n += b_dist[gh_map.starty][gh_map.startx] < 0;
        ghn_settle(100);
    }
    Check(n == 0, "40 blinks, never cut off from the start");
    GH_DebugOp(13, 0);
    for (i = 0; i < 200 && GH_UiScreen() != UI_DEAD; i++) ghn_tic();
    Check(GH_UiScreen() == UI_DEAD && !GH_SaveExists(), "death ends the run and deletes its save");
    // Two blasts at once: the player dies and gains a level in the same turn.
    Start(MODE_DESCENT, 32);
    BP()->health = BP()->mo->health = 1;
    GH_DebugOp(13, 0);
    GH_GiveXp(500);
    hp = BP()->health;
    for (i = 0; i < 200 && GH_UiScreen() != UI_DEAD; i++) ghn_tic();
    Check(hp <= 0 && GH_UiScreen() == UI_DEAD, "a level gained while dying doesn't undo the death");
    BP()->health = 0;
    Check(GH_Mend(9) == 0 && BP()->health == 0, "nor does a relic that heals him");
    // Picking a level, with a frame drawn before the level loads: once sent
    // you back to the title.
    GH_UiOpen(UI_TITLE);
    gamestate = GS_DEMOSCREEN;
    ghn_settle(100);
    GH_UiKey(1, 13);
    GH_Drawer();
    Check(GH_UiScreen() == UI_NONE, "a new game starts even if a frame is drawn first");
    ghn_settle(300);
    GH_SceneSkip();
    ghn_settle(300);
    Check(GH_MODE() == MODE_REACH && GH_Live(), "and it is Ochre Reach, at full speed");
    // With a saved game, a new one asks first, and only a yes replaces it.
    i = gh_run.seed;
    GH_SaveNow();
    GH_UiOpen(UI_TITLE);
    gamestate = GS_DEMOSCREEN;
    ghn_settle(100);
    ghn_press(0xaf); ghn_press(13);
    Check(GH_UiScreen() == UI_CONFIRM && GH_SaveExists(), "a new game over a saved one asks first");
    ghn_press(13);
    Check(GH_UiScreen() == UI_TITLE && GH_UiSelection() == 1 && GH_SaveExists(), "keeping it goes back to the same row");
    ghn_seed = i + 1;
    ghn_press(13); ghn_press(0xaf); ghn_press(13);
    Check(GH_UiScreen() == UI_NONE && (int)gh_run.seed == i + 1, "starting over starts a new one");
    GH_SceneSkip();
    ghn_settle(300);
    // Back from the test levels is Settings, then the title.
    GH_SaveDelete();
    GH_UiOpen(UI_TITLE);
    gamestate = GS_DEMOSCREEN;
    ghn_settle(100);
    ghn_press(0xaf); ghn_press(0xaf); ghn_press(13);
    ghn_press(0xaf); ghn_press(0xaf); ghn_press(13);
    n = GH_UiScreen();
    ghn_press(27);
    Check(n == UI_TESTS && GH_UiScreen() == UI_SETTINGS && GH_UiSelection() == 2, "test levels go back to the settings");
    ghn_press(27);
    Check(GH_UiScreen() == UI_TITLE && GH_UiSelection() == 2, "and those to the title");
    // An open page for days: the engine's clock must not wrap.
    Start(MODE_DESCENT, 33);
    KillAll();
    for (i = 0; i < 4; i++) { ghn_ms += 40000000; ghn_settle(300); }
    i = gh_run.turns;
    PressN("zz");
    Check(gh_run.turns == i + 2, "turns still work after 44 hours on one page");
}

// Ochre Reach, the open-air level.
static void Open(void)
{
    static short walk[GH_MAP_MAX][GH_MAP_MAX];
    static unsigned char used[GH_MAP_MAX][GH_MAP_MAX], copy[512 * 1024];
    static const char moves[] = "wwfzdwfqwwfewwfzffwwqwwzzf";
    int x, y, i, d, f, bad = 0, climbs = 0, falls = 0, lost = 0, wrong = 0, holes = 0, n = 0, kept, same = 0, tried = 0;
    int pieces = 0, planes = 0, sprites = 0, clips = 0;
    unsigned int hash;

    Start(MODE_REACH, 9);
    hash = GH_LumpsHash();
    GH_MakeFloor(MODE_REACH, 1, 1234);
    GH_BuildLumps();
    Check(hash == GH_LumpsHash(), "open air: the level is the same whatever the seed");
    for (i = 0, n = 0; i < 5; i++) if (GH_LumpCounts(i) > n) n = GH_LumpCounts(i);
    Check(n < 32768, "open air: level tables stay in range (%d lines, %d sectors, %d segs)", GH_LumpCounts(0), GH_LumpCounts(1), GH_LumpCounts(2));

    WalkFloor(0, 1);
    Check(b_dist[gh_map.exity][gh_map.exitx] < 0 && b_dist[36][11] > 0, "open air: the gate needs the key, and the cave that holds it is %d steps away", b_dist[36][11]);
    WalkFloor(1 << DOOR_BLUE, 0);
    Check(b_dist[gh_map.exity][gh_map.exitx] > 0, "open air: with the key there is a way out");
    WalkFloor(1 << DOOR_BLUE, 1);
    memcpy(walk, b_dist, sizeof(walk));
    for (y = 1; y < gh_map.h - 1; y++)
        for (x = 1; x < gh_map.w - 1; x++)
        {
            const gh_cell_t *c = &gh_map.c[y][x];
            sector_t *s;
            if (c->solid || walk[y][x] < 0) continue;
            n++;
            // The middle of a slope is as high as its cell says.
            s = R_PointInSubsector((x * 64 + 32) << FRACBITS, (y * 64 + 32) << FRACBITS)->sector;
            bad += s->floorheight >> FRACBITS != c->floor || (!c->door && s->ceilingheight >> FRACBITS != c->ceil);
            climbs += c->land == LAND_CRAG;
            for (d = 0; d < 4; d++)
            {
                const gh_cell_t *o = &gh_map.c[y + bdy[d]][x + bdx[d]];
                falls += !o->solid && !c->rail && o->floor < c->floor - 24 && walk[y + bdy[d]][x + bdx[d]] < 0;
            }
        }
    Check(bad == 0, "open air: every cell sits in the right sector");
    Check(climbs == 0, "open air: nobody can climb the rocks");
    Check(falls == 0, "open air: no ledge drops the player somewhere with no way back");
    memset(used, 0, sizeof(used));
    for (i = 0; i < gh_map.nthings; i++)
    {
        const gh_thing_t *t = &gh_map.things[i];
        int pick = GH_GenPickup(t->type), who = 0;
        for (d = 0; d < NUMMOBJTYPES; d++)
            if (mobjinfo[d].doomednum == t->type && GH_MonsterInfo(d)) who = 1;
        if ((pick || who) && walk[t->y][t->x] < 0) { lost++; printf("thing %d at %d,%d is cut off\n", t->type, t->x, t->y); }
        // Our own sprites stand on ground or a slab, never up on a rock.
        if (t->type >= 9100 && t->type < 9200 && gh_map.c[t->y][t->x].land == LAND_CRAG) { wrong++; printf("thing %d at %d,%d stands on a crag\n", t->type, t->x, t->y); }
        if (gh_map.c[t->y][t->x].solid || used[t->y][t->x]++) { wrong++; printf("thing %d at %d,%d shares its cell\n", t->type, t->x, t->y); }
    }
    Check(lost == 0 && wrong == 0, "open air: every item and creature can be reached and has a cell of its own");

    // Look around from the reachable cells. Doom crashed or left holes when a
    // view needed more wall pieces, floor planes or sprites than it had room for.
    {
        player_t *p = BP();
        extern drawseg_t drawsegs[], *ds_p;
        extern vissprite_t vissprites[], *vissprite_p;
        extern visplane_t visplanes[], *lastvisplane;
        extern short openings[], *lastopening;
        int rows = GH_ViewRows();
        for (y = 1, n = 0; y < gh_map.h - 1; y++)
            for (x = 1; x < gh_map.w - 1; x++)
            {
                if (walk[y][x] < 0 || gh_map.c[y][x].door || n++ % 2) continue;
                GH_Place(p->mo, GH_CellCentreOf(x, 0), GH_CellCentreOf(y, 1));
                p->mo->z = p->mo->floorz;
                p->viewz = p->mo->z + 41 * FRACUNIT;
                for (f = 0; f < 4 * NLOOKS; f++)
                {
                    int h = 0;
                    p->mo->angle = (angle_t)f << 30;
                    gh_look_yaw = looks[f / 4][0];
                    gh_look_rows = looks[f / 4][1];
                    memset(I_VideoBuffer, 251, 320 * rows);
                    R_RenderPlayerView(p);
                    for (i = 0; i < 320 * rows; i++) h += I_VideoBuffer[i] == 251;
                    if (h <= 2) h = 0;  // Doom's rounding: a stray pixel far away
                    if (h && holes < 6) printf("hole: %d pixels at %d,%d facing %d\n", h, x, y, f);
                    holes += h > 0;
                    if (ds_p - drawsegs > pieces) pieces = ds_p - drawsegs;
                    if (lastvisplane - visplanes > planes) planes = lastvisplane - visplanes;
                    if (vissprite_p - vissprites > sprites) sprites = vissprite_p - vissprites;
                    if (lastopening - openings > clips) clips = lastopening - openings;
                }
            }
        gh_look_yaw = gh_look_rows = 0;
    }
    Check(holes == 0, "open air: no view leaves a hole");
    Check(pieces < MAXDRAWSEGS * 9 / 10 && planes < 2048 * 9 / 10 && sprites < MAXVISSPRITES * 9 / 10 && clips < 320 * 512 / 2,
          "open air: the busiest view fits (%d wall pieces, %d planes, %d sprites)", pieces, planes, sprites);

    // Railings: solid to walk into, open to shoot through.
    Start(MODE_REACH, 9);
    KillAll();
    Go(24, 15); GH_DebugOp(15, 1);
    PressN("w");
    Check(BX() == 24 && BY() == 15, "open air: the landing pad's railing stops a step");

    for (i = 1; i <= 4; i++)
    {
        unsigned int before, back, after;
        Start(MODE_REACH, i * 91);
        gh_run.maxhp = 400;
        BP()->health = BP()->mo->health = 400;
        BotFloor(30 + i * 25);
        if (gh_run.over || GH_UiScreen() != UI_NONE || !GH_BetweenTurns()) continue;
        tried++;
        GH_SaveNow();
        before = GH_WorldHash();
        kept = GH_PlatRead(0, copy, sizeof(copy));
        PressN(moves);
        after = GH_WorldHash();
        GH_PlatWrite(0, copy, kept);
        GH_UiOpen(UI_TITLE);
        gamestate = GS_DEMOSCREEN;
        ghn_settle(100);
        ghn_press(13);
        back = GH_WorldHash();
        PressN(moves);
        same += back == before && GH_WorldHash() == after;
        n = kept;
    }
    Check(tried >= 3 && same == tried, "open air: %d of %d saves come back and replay exactly (%d KB each)", same, tried, n / 1024);
    GH_NewRun(MODE_GATEHOUSE, 3);
    ghn_settle(300);
    Check(skytexture == R_TextureNumForName("SKY1"), "open air: other levels keep their own sky");
}

// Dragging the picture: only the camera moves, and it moves the right way.
static void Look(void)
{
    extern int prndindex;
    static const char moves[] = "wwfzdwfqwwfewwfzffwwqwwzzf";
    static unsigned char ahead[320 * 200], turned[320 * 200];
    int mode, i, same = 0, alike = 0, back = 0, n = 0, left, right;

    for (mode = MODE_GATEHOUSE; mode <= MODE_REACH; mode++)
    {
        unsigned int before, plain;
        int turns, time, dice, facing, x, y;
        angle_t angle;
        Start(mode, 77);
        PressN(moves);
        plain = GH_WorldHash();         // how it goes without looking

        Start(mode, 77);
        before = GH_WorldHash();
        turns = GH_DebugState(5); time = leveltime; dice = prndindex; facing = GH_GetFacing();
        x = BP()->mo->x; y = BP()->mo->y; angle = BP()->mo->angle;
        D_Display();
        memcpy(ahead, I_VideoBuffer, sizeof(ahead));
        for (i = -32768; i <= 32768; i += 1024)
        {
            GH_Look(i, i % 5 * 20);
            D_Display();
        }
        same += GH_WorldHash() == before && GH_DebugState(5) == turns && leveltime == time && prndindex == dice
             && GH_GetFacing() == facing && BP()->mo->x == x && BP()->mo->y == y && BP()->mo->angle == angle;
        GH_Look(0, 0);
        D_Display();
        back += !memcmp(ahead, I_VideoBuffer, sizeof(ahead));
        // Look about before every move: the run must go exactly as without.
        for (i = 0; moves[i]; i++)
        {
            char key[2] = { moves[i], 0 };
            if (GH_Look(3000 + i * 900, 80 - i * 6)) D_Display();
            GH_Look(0, 0);
            D_Display();
            PressN(key);
        }
        alike += GH_WorldHash() == plain;
        n++;
    }
    Check(same == n, "look: no step, turn, tic, die roll or change to the world on %d levels", n);
    Check(back == n, "look: letting go brings back exactly the same picture");
    Check(alike == n, "look: a run with looking about goes exactly as one without");

    // Positive yaw is left: a quarter circle shows what a left turn shows.
    Start(MODE_REACH, 9);
    GH_Look(16384, 0); D_Display();
    memcpy(turned, I_VideoBuffer, sizeof(turned));
    GH_Look(0, 0);
    PressN("q");
    left = !memcmp(turned, I_VideoBuffer, 320 * 90);
    PressN("ee");
    right = !memcmp(turned, I_VideoBuffer, 320 * 90);
    PressN("q");
    Check(left && !right, "look: pulling right looks left");
    // Up: what was at the top moves down the screen.
    D_Display();
    memcpy(ahead, I_VideoBuffer, sizeof(ahead));
    GH_Look(0, 40); D_Display();
    Check(!memcmp(ahead, I_VideoBuffer + 320 * 40, 320 * 60), "look: pulling down looks up");

    GH_Look(99999, 999);
    Check(gh_look_yaw == 32768 && gh_look_rows == GH_LOOK_ROWS, "look: stops at the limits");
    PressN("i");
    Check(!GH_CanLook() && !gh_look_yaw && !GH_Look(500, 5) && !gh_look_yaw, "look: not while the bag is open");
    ghn_press(27);
    ghn_press(9);
    Check(!GH_CanLook(), "look: not on the map");
    ghn_press(9);
    Check(GH_CanLook(), "look: and again once it is closed");
}

// ---------------------------------------------------------------------------
// Blasphemer's and Laestermaul's weapons and creatures, at both paces

static void Tics(int n);

static mobj_t *Ahead(int cells, int type)
{
    static const int dx[4] = { 1, 0, -1, 0 }, dy[4] = { 0, 1, 0, -1 };
    int f = GH_GetFacing();
    mobj_t *mo = P_SpawnMobj(GH_CellCentreOf(BX() + dx[f] * cells, 0), GH_CellCentreOf(BY() + dy[f] * cells, 1), ONFLOORZ, type);
    mo->health = 900;
    mo->gh.frozen = 90;         // stands still for it
    return mo;
}

static void Fire(int times)
{
    while (times-- > 0)
    {
        if (GH_Live()) { GH_LiveTap(); Tics(70); }
        else PressN("f");
    }
}

static void Hold(int wp)
{
    GH_DebugOp(20, wp);
    if (GH_SelectWeapon(wp)) { ghn_settle(600); Tics(GH_Live() ? 60 : 0); }
}

// One creature beside the player and one across the room: do both kinds of attack come?
static int Hurts(int type, int cells, int secs)
{
    int hp = 100000, i;
    mobj_t *mo;
    KillAll();
    Go(2, 5); GH_DebugOp(15, 0);
    gh_run.maxhp = hp;
    BP()->health = BP()->mo->health = hp;
    mo = Ahead(cells, type);
    mo->health = 30000;
    mo->gh.frozen = 0;
    mo->target = BP()->mo;
    mo->gh.lastx = BX(); mo->gh.lasty = BY();
    P_SetMobjState(mo, mo->info->seestate);
    for (i = 0; i < secs * 2; i++)
    {
        if (GH_Live()) { GH_LiveStick(0, 0, 0, 1); Tics(18); GH_LiveStick(0, 0, 0, 0); }
        else PressN("z");
    }
    i = hp - BP()->health;
    P_RemoveMobj(mo);
    return i;
}

static void Arms(void)
{
    static const struct { int type, x; const char *name; } finds[] = {
        { MT_WSTF, wp_staff, "bladed staff" }, { MT_WGWN, wp_wand, "fire wand" },
        { MT_WBOW, wp_crossbow, "crossbow" }, { MT_WBLS, wp_scepter, "crystal scepter" },
        { MT_WBLD, wp_blade, "jagged blade" }, { MT_WBRN, wp_brand, "burning blade" },
        { MT_WSKS, wp_skull, "skull staff" }, { MT_WEYE, wp_eye, "eye staff" } };
    static const struct { int type; const char *name; } beasts[] = {
        { MT_GIMP, "imp" }, { MT_SNKE, "serpent" }, { MT_CLNK, "fiend" }, { MT_KNIG, "horned demon" },
        { MT_GORC, "orc" }, { MT_GRAT, "ratman" }, { MT_GWRT, "wraith" }, { MT_GWCH, "witch" } };
    int pace, i, n, hp;
    for (pace = 0; pace < 2; pace++)
    {
        const char *p = pace ? "live" : "turns";
        mobj_t *a, *b;
        Start(MODE_GATEHOUSE | (pace ? MODE_LIVE : 0), 11);
        KillAll();
        Go(2, 5); GH_DebugOp(15, 0);

        for (i = n = 0; i < 8; i++)
        {
            mobj_t *mo = P_SpawnMobj(BP()->mo->x, BP()->mo->y, ONFLOORZ, finds[i].type);
            P_TouchSpecialThing(mo, BP()->mo);
            n += BP()->weaponowned[finds[i].x] && !strcmp(GH_WeaponName(finds[i].x), finds[i].name)
                && (int)BP()->pendingweapon == finds[i].x;
        }
        ghn_settle(600);
        Check(n == 8 && BP()->ammo[am_bolt] >= 10 && BP()->ammo[am_crystal] >= 30, "%s: all eight can be picked up, with something to fire", p);

        // Two in a row: the staff reaches both.
        Hold(wp_staff);
        a = Ahead(1, MT_KNIG); b = Ahead(2, MT_KNIG);
        n = BP()->ammo[0] + BP()->ammo[am_bolt] + BP()->ammo[am_crystal];
        Fire(6);
        Check(a->health < 900 && b->health < 900, "%s: the staff hits two in a row (%d and %d)", p, 900 - a->health, 900 - b->health);
        Check(BP()->ammo[0] + BP()->ammo[am_bolt] + BP()->ammo[am_crystal] == n, "%s: and needs no ammo", p);
        KillAll();

        Hold(wp_wand);
        a = Ahead(4, MT_KNIG);
        n = BP()->ammo[am_crystal];
        for (i = 0; i < 8 && !a->gh.burn; i++) Fire(1);
        Check(a->gh.burn > 0 && a->health < 900 && BP()->ammo[am_crystal] == n - i, "%s: the wand sets it alight, a crystal a shot", p);
        hp = a->health;
        for (i = 0; i < 8; i++) { if (pace) GH_LiveStick(0, 0, 0, 1); if (pace) Tics(35); else PressN("z"); }
        GH_LiveStick(0, 0, 0, 0);
        Check(a->health < hp && a->gh.burn == 0, "%s: it burns on for %d more, then goes out", p, hp - a->health);
        KillAll();

        Hold(wp_crossbow);
        a = Ahead(4, MT_KNIG);
        n = BP()->ammo[am_bolt];
        Fire(4);
        Check(a->health < 900 && BP()->ammo[am_bolt] == n - 4, "%s: four bolts do %d", p, 900 - a->health);
        KillAll();

        Hold(wp_scepter);
        a = Ahead(1, MT_KNIG); b = Ahead(2, MT_KNIG);
        n = BP()->ammo[am_crystal];
        hp = BP()->health;
        Fire(3);
        Check(a->health < 900 && b->health < 900 && BP()->ammo[am_crystal] == n - 6, "%s: the scepter's splinters reach the one behind (%d and %d)", p, 900 - a->health, 900 - b->health);
        KillAll();

        // The blade: two in a row, only the first is in reach.
        Hold(wp_blade);
        a = Ahead(1, MT_KNIG); b = Ahead(2, MT_KNIG);
        Fire(5);
        Check(a->health < 900 && b->health == 900, "%s: the jagged blade hits what is next to you (%d)", p, 900 - a->health);
        KillAll();

        // The burning one: three crystals a swing, and it still cuts without them.
        Hold(wp_brand);
        a = Ahead(4, MT_KNIG);
        n = BP()->ammo[am_crystal];
        for (i = 0; i < 8 && !a->gh.burn; i++) Fire(1);
        Check(a->gh.burn > 0 && a->health < 900 && BP()->ammo[am_crystal] == n - 3 * i, "%s: the burning blade throws fire, three crystals a swing", p);
        KillAll();
        BP()->ammo[am_crystal] = 2;
        a = Ahead(1, MT_KNIG);
        Fire(5);
        Check(a->health < 900 && a->gh.burn > 0 && BP()->ammo[am_crystal] == 2 && BP()->readyweapon == wp_brand,
              "%s: and with none left it cuts and burns (%d)", p, 900 - a->health);
        KillAll();

        // The orb goes round to something that isn't in the sights.
        Hold(wp_skull);
        a = Ahead(5, MT_KNIG);
        P_UnsetThingPosition(a); a->y += 2 * 64 * FRACUNIT; P_SetThingPosition(a);
        n = BP()->ammo[am_crystal];
        Fire(4);
        Check(a->health < 900 && BP()->ammo[am_crystal] == n - 12, "%s: the skull staff's orb finds one two cells to the side (%d)", p, 900 - a->health);
        KillAll();

        Hold(wp_eye);
        a = Ahead(3, MT_KNIG);
        BP()->health = BP()->mo->health = 20;
        n = BP()->ammo[am_crystal];
        Fire(5);
        Check(a->health < 900 && BP()->health > 20 && BP()->ammo[am_crystal] == n - 5, "%s: the eye staff takes %d and gives back %d", p, 900 - a->health, BP()->health - 20);
        BP()->health = BP()->mo->health = gh_run.maxhp;
        KillAll();

        // An orc behind its shield, from the front and from the back.
        {
            int front, back;
            a = Ahead(2, MT_GORC);
            P_SetMobjState(a, S_GORC_GRD1);
            a->angle = R_PointToAngle2(a->x, a->y, BP()->mo->x, BP()->mo->y);
            front = GH_OnDamage(a, BP()->mo, BP()->mo, 30);
            a->angle += ANG180;
            back = GH_OnDamage(a, BP()->mo, BP()->mo, 30);
            Check(front == 10 && back == 30, "%s: the orc's shield lets %d of 30 through in front, %d behind", p, front, back);
            KillAll();
        }
        // The wraith mends on what it takes; the witch calls two of them, no more.
        if (pace) { GH_LiveStick(0, 0, 0, 1); Tics(70); }      // no tap left waiting
        a = Ahead(1, MT_GWRT);
        a->health = 5; a->target = BP()->mo; a->gh.lastx = BX(); a->gh.lasty = BY(); a->gh.frozen = 0;
        P_SetMobjState(a, a->info->seestate);
        for (i = 0; i < 12 && a->health <= 5; i++) { if (pace) GH_LiveStick(0, 0, 0, 1); if (pace) Tics(35); else PressN("z"); }
        GH_LiveStick(0, 0, 0, 0);
        Check(a->health > 5 && a->health <= a->info->spawnhealth, "%s: a wraith heals on its claws (5 to %d)", p, a->health);
        KillAll();
        GH_DebugOp(3, 0);
        gh_run.maxhp += 5000; BP()->health = BP()->mo->health = gh_run.maxhp;
        a = Ahead(5, MT_GWCH);
        a->health = 40; a->target = BP()->mo; a->gh.lastx = BX(); a->gh.lasty = BY(); a->gh.frozen = 0;
        P_SetMobjState(a, a->info->seestate);
        for (i = 0; i < 40; i++) { if (pace) GH_LiveStick(0, 0, 0, 1); if (pace) Tics(35); else PressN("z"); }
        GH_LiveStick(0, 0, 0, 0);
        n = GH_DebugState(33);
        Check(a->gh.called == 2 && n == 3, "%s: the losing witch calls two wraiths, and her flames spare them (%d stand)", p, n);
        gh_run.maxhp -= 5000; GH_DebugOp(3, 0);
        KillAll();

        for (i = 0; i < 8; i++)
        {
            int near = Hurts(beasts[i].type, 1, 12), far = Hurts(beasts[i].type, 5, 12);
            Check(near > 0 && far > 0 && !strcmp(GH_MonsterInfo(beasts[i].type)->name, beasts[i].name),
                  "%s: the %s hurts from close by (%d) and from across the yard (%d)", p, beasts[i].name, near, far);
        }
        // Saved while something burns.
        KillAll();
        Hold(wp_wand);
        a = Ahead(3, MT_KNIG);
        for (i = 0; i < 8 && !a->gh.burn; i++) Fire(1);
        GH_LiveStick(0, 0, 0, 0);
        ghn_settle(400);
        GH_SaveNow();
        n = (int)GH_WorldHash();
        GH_UiOpen(UI_TITLE);
        gamestate = GS_DEMOSCREEN;
        ghn_settle(100);
        ghn_press(13);
        ghn_settle(100);
        Check((int)GH_WorldHash() == n && BP()->readyweapon == wp_wand, "%s: a save with a burning demon comes back the same", p);
    }
}

// ---------------------------------------------------------------------------
// Nothing that walks stands in the air, what flies stays near the ground, and the dead lie on it.

static mobj_t *HighUp(fixed_t x, fixed_t y, int type, int up)
{
    mobj_t *mo = P_SpawnMobj(x, y, ONFLOORZ, type);
    mo->target = BP()->mo;
    mo->gh.lastx = BX(); mo->gh.lasty = BY();
    P_SetMobjState(mo, mo->info->seestate);
    P_CheckPosition(mo, x, y);
    mo->floorz = tmfloorz; mo->ceilingz = tmceilingz;
    mo->z = mo->floorz + up * FRACUNIT;
    return mo;
}

static void Pass(int secs)
{
    for (; secs > 0; secs--)
    {
        BP()->health = BP()->mo->health = gh_run.maxhp;
        if (GH_Live()) { GH_LiveStick(0, 0, 0, 1); Tics(35); GH_LiveStick(0, 0, 0, 0); }
        else PressN("z");
    }
}

static void Heights(void)
{
    int type, pace, i, n, kinds = 0;
    char worst[16] = "", dead[16] = "";
    int high = -99, low = -99, air = -99;
    Start(MODE_GATEHOUSE, 11);
    for (type = 0; type < NUMMOBJTYPES; type++)
    {
        const mobjinfo_t *info = &mobjinfo[type];
        mobj_t like = { 0 };
        const spritedef_t *def;
        int f, r, st;
        if (GH_MonsterInfo(type) == NULL || type == MT_BARREL) continue;
        kinds++;
        like.type = type;
        def = &sprites[states[info->seestate].sprite];
        for (st = info->deathstate; states[st].tics != -1 && states[st].nextstate != S_NULL; st = states[st].nextstate) {}
        for (f = 0; f < def->numframes; f++)
            for (r = 0; r < (def->spriteframes[f].rotate ? 8 : 1); r++)
            {
                int lump = def->spriteframes[f].lump[r];
                const patch_t *p = W_CacheLumpNum(firstspritelump + lump, PU_CACHE);
                int gap = FixedMul(spritetopoffset[lump] - (SHORT(p->height) << FRACBITS), GH_SizeOf(&like)) >> FRACBITS;
                int *most = info->flags & MF_FLOAT ? &air : &high;
                if (gap > *most) { *most = gap; if (most == &high) snprintf(worst, sizeof(worst), "%.4s%c", sprnames[states[info->seestate].sprite], 'A' + f); }
                if (f == (states[st].frame & FF_FRAMEMASK) && gap > low) { low = gap; snprintf(dead, sizeof(dead), "%.4s%c", sprnames[states[st].sprite], 'A' + f); }
            }
    }
    Check(kinds > 15 && high <= 4, "pictures: of %d kinds of creature, none that walks is drawn off the ground (%s, %d)", kinds, worst, high);
    Check(air <= 10, "pictures: nor what flies far above where it is (%d)", air);
    Check(low <= 3, "pictures: and every body lies on it (%s, %d)", dead, low);

    for (pace = 0; pace < 2; pace++)
    {
        static const int flies[] = { MT_GIMP, MT_GWRT, MT_HUNT, MT_GWCH, MT_IDOL, MT_HEAD };
        const char *p = pace ? "live" : "turns";
        mobj_t *mo;
        int x, y, most = 0, held = 0, fell = 0;
        Start(MODE_GATEHOUSE | (pace ? MODE_LIVE : 0), 11);
        KillAll();
        Go(2, 5); GH_DebugOp(15, 0);
        for (i = 0; i < 6; i++)
        {
            mo = HighUp(GH_CellCentreOf(BX() + 4, 0), GH_CellCentreOf(BY(), 1), flies[i], 20);
            mo->z = mo->ceilingz - mo->height;
            if (mo->z > mo->floorz + 90 * FRACUNIT) mo->z = mo->floorz + 90 * FRACUNIT;
            n = (mo->z - mo->floorz) >> FRACBITS;
            Pass(pace ? 4 : 12);
            n = (mo->z - mo->floorz) >> FRACBITS;
            if (n > most) most = n;
            mo->z += 16 * FRACUNIT;
            P_DamageMobj(mo, NULL, NULL, 10000);
            Pass(4);
            fell += mo->health <= 0 && mo->z == mo->subsector->sector->floorheight;
            P_RemoveMobj(mo);
        }
        Check(most <= 20, "%s: what flies comes down to within %d of the ground", p, most);
        Check(fell == 6, "%s: and falls to it when it dies (%d of 6)", p, fell);

        // On a moon, dying over the edge of a rock: the body falls past it.
        GH_NewRun(MODE_REACH | (pace ? MODE_LIVE : 0), 100);
        ghn_settle(400); GH_SceneSkip(); ghn_settle(400);
        KillAll();
        for (n = 0, y = 2; y < gh_map.h - 2; y++)
            for (x = 2; x < gh_map.w - 2 && n < 12; x++)
            {
                fixed_t ex = GH_CellCentreOf(x, 0) + 32 * FRACUNIT - 8 * FRACUNIT, ey = GH_CellCentreOf(y, 1);
                fixed_t ground = R_PointInSubsector(ex, ey)->sector->floorheight;
                if (gh_map.c[y][x].solid || GH_CellHeld(x, y)) continue;
                mo = HighUp(ex, ey, MT_GWRT, 20);
                if (mo->floorz <= ground + 30 * FRACUNIT || mo->ceilingz - mo->floorz < 100 * FRACUNIT) { P_RemoveMobj(mo); continue; }
                n++;
                P_DamageMobj(mo, NULL, NULL, 10000);
                Pass(3);
                held += mo->z > mo->subsector->sector->floorheight;
                P_RemoveMobj(mo);
            }
        Check(n >= 6 && held == 0, "%s: a body never hangs beside a rock (%d of %d)", p, held, n);
    }
}

// ---------------------------------------------------------------------------
// Full speed

static void Tics(int n) { while (n-- > 0) ghn_tic(); }

static int Shootable(void)
{
    thinker_t *th;
    int n = 0;
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
        n += th->function.acp1 == (actionf_p1)P_MobjThinker && GH_MonsterInfo(((mobj_t *)th)->type) && ((mobj_t *)th)->health > 0;
    return n;
}

static void Live(void)
{
    unsigned int h;
    int t, x, y, a, n, mode, moved = 0;
    fixed_t fx, fy;

    Start(MODE_GATEHOUSE | MODE_LIVE, 7);
    Check(GH_Live() && GH_CanSleep(), "live: the run starts standing still");
    h = GH_WorldHash(); t = leveltime;
    Tics(100);
    Check(GH_WorldHash() == h && leveltime == t, "live: nothing moves until a thumb is down");

    // Move, turn, lift.
    KillAll();
    fx = BP()->mo->x; fy = BP()->mo->y; t = leveltime;
    GH_LiveStick(0, 0, 1600, 1); Tics(10);
    a = GH_DebugState(62) & 0xffff;
    GH_LiveStick(0, 0, 0, 0); Tics(1);
    Check(a == 16000 && leveltime == t + 10, "live: a full right stick turns 88 degrees in 10 tics, then all stops (%d)", a);
    for (n = 0; n < 4 && !moved; n++)
    {
        fx = BP()->mo->x; fy = BP()->mo->y;
        GH_LiveStick(50, 0, 0, 1); Tics(16);
        GH_LiveStick(0, 0, 0, 0);
        moved = P_AproxDistance(BP()->mo->x - fx, BP()->mo->y - fy) >> FRACBITS;
        if (moved < 60) { moved = 0; GH_LiveStick(0, 0, 1600, 1); Tics(10); GH_LiveStick(0, 0, 0, 0); }
    }
    Check(moved >= 60, "live: running covers %d units in half a second", moved);
    fx = BP()->mo->x; fy = BP()->mo->y;
    Tics(50);
    Check(BP()->mo->x == fx && BP()->mo->y == fy && GH_CanSleep(), "live: lifting stops the player on the spot");

    // Top speed: about four times his height a second.
    Start(MODE_GATEHOUSE | MODE_LIVE, 7);
    KillAll();
    GH_LiveStick(50, 0, 0, 1); Tics(12);
    fx = BP()->mo->x; fy = BP()->mo->y;
    Tics(5);
    n = (int)(sqrt(pow(BP()->mo->x - fx, 2) + pow(BP()->mo->y - fy, 2)) / 5 * 35 / FRACUNIT);
    GH_LiveStick(0, 0, 0, 0); Tics(1);
    Check(n >= 200 && n <= 235, "live: a full push runs %d units a second", n);
    ghn_settle(100);

    // One tap, one shot, with nobody touching anything else.
    n = BP()->ammo[am_clip];
    GH_LiveTap(); Tics(80);
    Check(BP()->ammo[am_clip] == n - 1 && GH_CanSleep(), "live: a tap fires once and the world stops again");
    GH_LiveTap(); GH_LiveTap(); Tics(120);
    Check(BP()->ammo[am_clip] == n - 3, "live: two quick taps fire twice");
    ghn_key(1, 0xa3); Tics(100); ghn_key(0, 0xa3); Tics(60);
    Check(BP()->ammo[am_clip] <= n - 7 && GH_CanSleep(), "live: holding fire keeps firing (%d shots)", n - 3 - BP()->ammo[am_clip]);
    GH_DebugOp(20, wp_shotgun);
    t = BP()->readyweapon;
    GH_NextWeapon(); Tics(80);
    Check(BP()->readyweapon != t && GH_CanSleep(), "live: the weapon button brings up the next one, and it finishes by itself");
    ghn_press('i');
    Check(GH_UiScreen() == UI_BAG && !GH_LiveRunning(), "live: the bag opens");
    GH_LiveStick(50, 0, 0, 1); t = leveltime; Tics(20);
    Check(leveltime == t, "live: and the world waits while it is open");
    ghn_press(27);

    // Saving in the middle of a fight, on every level.
    for (mode = 0, n = 0; mode < 3; mode++)
    {
        unsigned int before, back, on, on2;
        Start(mode | MODE_LIVE, 40 + mode);
        gh_run.maxhp = 400; BP()->health = BP()->mo->health = 400;
        GH_Noise(60);
        for (t = 0; t < 12; t++)
        {
            GH_LiveStick(t % 3 ? 50 : -30, 0, t % 5 * 300 - 500, 1);
            if (t % 4 == 0) GH_LiveTap();
            Tics(20);
        }
        GH_LiveStick(0, 0, 0, 0);
        ghn_settle(400);
        GH_SaveNow();
        before = GH_WorldHash();
        x = BP()->mo->x; y = BP()->mo->y; a = BP()->mo->angle;
        for (t = 0; t < 2; t++)
        {
            GH_UiOpen(UI_TITLE);
            gamestate = GS_DEMOSCREEN;
            ghn_settle(100);
            ghn_press(13);
            ghn_settle(100);
            back = GH_WorldHash();
            if (back == before && BP()->mo->x == x && BP()->mo->y == y && (int)BP()->mo->angle == a) n++;
            else printf("mode %d: save differs\n", mode);
        }
        (void)on; (void)on2;
    }
    Check(n == 6, "live: a fight saved half way comes back exactly, on three levels");
    x = Shootable();
    Check(x >= 0, "live: %d creatures about", x);
}

// ---------------------------------------------------------------------------
// The crater cave: its shape, the way there and back, the relics.

static int Things(int (*which)(mobj_t *))
{
    thinker_t *th;
    int n = 0;
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
        n += th->function.acp1 == (actionf_p1)P_MobjThinker && which((mobj_t *)th);
    return n;
}
static int Relic(mobj_t *mo) { return (mo->flags & MF_SPECIAL) && mo->info->doomednum >= GH_RELICS && mo->info->doomednum < GH_RELICS + 3 * NUM_RL; }
static int Fires(mobj_t *mo) { return mo->type == MT_FIRE2; }
static int Any(mobj_t *mo) { return !mo->player; }

static int Flee(int live, int way);
static void StepTo(int live, int x, int y, int dir);

static void Leave(int gate)
{
    GH_Travel(gate);
    ghn_settle(100);
}

static void Reload(void)
{
    GH_UiOpen(UI_TITLE);
    gamestate = GS_DEMOSCREEN;
    ghn_settle(100);
    ghn_press(13);
    ghn_settle(100);
}

static void Shape(void)
{
    static unsigned char used[GH_MAP_MAX][GH_MAP_MAX];
    int x, y, i, d, lost = 0, cut = 0, way[2] = { 0 }, back = 0, steps;
    Start(MODE_REACH | MODE_LIVE, 3);
    Leave(0);
    Check(gh_run.place == PLACE_CRATER_CAVE && BX() == 21 && BY() == 3, "cave: walking into the crater's wall leads to its mouth");
    Check(BadCells() == 0 || gh_map.rough, "cave: every cell sits in the right sector");
    Check(Undrawn(3) == 0, "cave: no view leaves a hole");
    WalkFloor(0, 1);
    Check(b_dist[42][32] < 0 && b_dist[42][26] > 0, "cave: the vault is open to all, the way out of it is sealed");
    memset(used, 0, sizeof(used));
    for (i = 0; i < gh_map.nthings; i++)
    {
        const gh_thing_t *t = &gh_map.things[i];
        int who = GH_GenPickup(t->type);
        for (d = 0; d < NUMMOBJTYPES; d++)
            if (mobjinfo[d].doomednum == t->type && GH_MonsterInfo(d)) who = 1;
        if ((who && b_dist[t->y][t->x] < 0 && t->x < 27) || used[t->y][t->x]++) { lost++; printf("thing %d at %d,%d\n", t->type, t->x, t->y); }
    }
    Check(lost == 0, "cave: every find and creature can be reached, and has a cell of its own");
    // Shut either of the two ways: the other still leads on. And no step is too high to go back.
    for (i = 0; i < 2; i++)
    {
        for (y = 14, x = i ? 22 : 1; x < (i ? 43 : 22); x++)
            used[0][x] = gh_map.c[y][x].solid, gh_map.c[y][x].solid = 1;
        WalkFloor(0, 1);
        way[i] = b_dist[40][21];
        for (x = i ? 22 : 1; x < (i ? 43 : 22); x++)
            gh_map.c[y][x].solid = used[0][x];
    }
    Check(way[0] > 0 && way[1] > 0, "cave: two ways round, %d steps through the squeeze and %d by the sump", way[0], way[1]);
    WalkFloor(0, 1);
    for (y = 1; y < gh_map.h - 1; y++)
        for (x = 1; x < gh_map.w - 1; x++)
            for (d = 0; d < 4 && !gh_map.c[y][x].solid; d++)
            {
                const gh_cell_t *o = &gh_map.c[y + bdy[d]][x + bdx[d]];
                steps = gh_map.c[y][x].floor - o->floor;
                back += !o->solid && steps > 24;
                cut += b_dist[y][x] < 0 && x < 27;
            }
    Check(back == 0 && cut == 0, "cave: no drop, and no corner that can't be reached");
}

static void ThereAndBack(int live)
{
    static unsigned char copy[1024 * 1024];
    const char *how = live ? "full speed" : "in turns";
    int all, alive, inside, kept, x, y;
    unsigned int h, on;

    Start(MODE_REACH | live, 11);
    gh_run.maxhp = 900; BP()->health = BP()->mo->health = 900;
    Go(9, 43);
    if (live) { GH_LiveStick(0, 0, 0, 1); Tics(5); GH_LiveStick(0, 0, 0, 0); } else PressN("z");
    Check(gh_run.place == 0, "cave (%s): from above the hatch is shut", how);
    // Leave a mark on the surface, then go down.
    Go(15, 25); GH_DebugOp(15, 1);
    GH_DebugOp(6, 132); GH_DebugOp(2, 0); ghn_settle(200);
    all = Things(Any); alive = Shootable();
    Go(11, 34); GH_DebugOp(15, 1);
    if (live) { GH_LiveStick(50, 0, 0, 1); Tics(45); x = BP()->mo->y >> FRACBITS; Tics(20); y = BP()->mo->y >> FRACBITS; GH_LiveStick(0, 0, 0, 0); ghn_settle(100); }
    else { PressN("ww"); x = 0; y = 200; }
    Check(gh_run.place == PLACE_CRATER_CAVE && y > x + 100, "cave (%s): and a held thumb walks on, no new touch needed", how);
    Check(gh_run.place == PLACE_CRATER_CAVE && GH_BetweenTurns(), "cave (%s): walking in is enough", how);
    inside = Shootable();
    Check(inside >= 15 && inside != alive, "cave (%s): %d creatures live down there", how, inside);
    Go(21, 6);
    GH_SaveNow();
    h = GH_WorldHash();
    kept = GH_PlatRead(0, copy, sizeof(copy));
    {   // whatever stands where the way comes out, he is put on open ground, not into the rock beside it
        int n = 0, x1, y1;
        for (y1 = 3; y1 <= 4; y1++) for (x1 = 20; x1 <= 22; x1++)
            if (!gh_map.c[y1][x1].solid && !GH_CellHeld(x1, y1))
                P_SpawnMobj(GH_CellCentreOf(x1, 0), GH_CellCentreOf(y1, 1), ONFLOORZ, MT_POSSESSED), n++;
        ghn_settle(100);
        Leave(0); Leave(0);
        Check(n > 0 && !gh_map.c[BY()][BX()].solid && BY() > 1, "cave (%s): with %d creatures at the mouth he still arrives on open ground (%d,%d)", how, n, BX(), BY());
        GH_PlatWrite(0, copy, kept);
        Reload();
    }
    Leave(0);
    Check(gh_run.place == 0 && Shootable() == alive && abs(Things(Any) - all) <= 2, "cave (%s): the surface is as it was left (%d things, %d alive)", how, Things(Any), Shootable());
    Check(BY() == 33 && BP()->mo->z == BP()->mo->floorz, "cave (%s): and he stands before the mouth", how);
    on = GH_WorldHash();
    Leave(0);
    Check(Shootable() == inside, "cave (%s): so is the cave", how);
    GH_PlatWrite(0, copy, kept);
    Reload();
    Check(GH_WorldHash() == h && gh_run.place == PLACE_CRATER_CAVE, "cave (%s): a run saved down there comes back exactly (%d KB)", how, kept / 1024);
    Leave(0);
    Check(gh_run.place == 0 && GH_WorldHash() == on, "cave (%s): with the surface it had left, to the last thing", how);
    Leave(0);

    // Take a relic: the others go, the slab goes up, and the way out leads to the mesa.
    KillAll();
    Go(18, 43); GH_DebugOp(15, 1);
    { int row, el; Check(GH_RelicAhead(&row, &el) && row == RL_MOVE && el == EL_FIRE && Things(Relic) == 3, "cave (%s): standing before a relic says what it is", how); }
    if (live) { GH_LiveStick(50, 0, 0, 1); Tics(30); GH_LiveStick(0, 0, 0, 0); ghn_settle(200); }
    else PressN("wwzzz");
    Check(gh_run.relic[RL_MOVE] == EL_FIRE && Things(Relic) == 0, "cave (%s): walking into one takes it, and the others crumble", how);
    WalkFloor(0, 0);
    Check(!GH_DoorClosed(27, 42), "cave (%s): and the way out is open", how);
    Go(21, 39); GH_DebugOp(15, 1);
    if (live) { GH_LiveStick(50, 0, 0, 1); Tics(20); GH_LiveStick(0, 0, 0, 0); } else PressN("w");
    Go(30, 42); GH_DebugOp(15, 0);
    if (live) { GH_LiveStick(50, 0, 0, 1); Tics(40); GH_LiveStick(0, 0, 0, 0); ghn_settle(100); }
    else PressN("www");
    Check(gh_run.place == 0 && BX() >= 11 && BY() == 43 && BP()->mo->floorz >> FRACBITS >= 120, "cave (%s): the far end comes out on the mesa", how);
    Check(BP()->cards[it_bluecard], "cave (%s): with the outpost's key", how);
    {
        sector_t *s = R_PointInSubsector(GH_CellCentreOf(9, 0), GH_CellCentreOf(43, 1))->sector;
        int k, bare = 0;
        x = s->floorheight >> FRACBITS;
        for (k = 0; k < s->linecount * 2; k++)
        {
            int side = s->lines[k / 2]->sidenum[k & 1];
            bare += side >= 0 && sides[side].sector == s && !sides[side].bottomtexture;
        }
        Check(s->linecount >= 4 && bare == 0, "cave (%s): the open hatch has walls all round", how);
    }
    GH_SaveNow(); h = GH_WorldHash();
    Reload();
    y = R_PointInSubsector(GH_CellCentreOf(9, 0), GH_CellCentreOf(43, 1))->sector->floorheight >> FRACBITS;
    Check(x == 120 && y == 120 && GH_WorldHash() == h, "cave (%s): the hatch is open now, and stays so in a saved run", how);
    Start(MODE_REACH | live, 12);
    Check(gh_run.place == 0 && !gh_run.relic[RL_MOVE] && !gh_run.opened, "cave (%s): a new run starts on the surface, with nothing", how);
    Leave(0);
    Check(Shootable() == inside && Things(Relic) == 3, "cave (%s): and with a cave nobody has been in", how);
}

static mobj_t *Dummy(int cells, int type, int health)
{
    mobj_t *mo = Ahead(cells, type);
    mo->gh.frozen = 0;
    mo->health = health;
    P_SetMobjState(mo, mo->info->spawnstate);
    return mo;
}

static void Relics(int live)
{
    const char *how = live ? "full speed" : "in turns";
    int k, was, plain = 0, heavy = 0, hits[2] = { 0 }, x;
    mobj_t *mo, *by;

    Start(MODE_REACH | live, 21);
    Leave(0);
    KillAll();
    gh_run.maxhp = 900; BP()->health = BP()->mo->health = 900;

    // Fire: nothing without it, a line of fires with it, that burn what stands in them.
    Go(14, 30); GH_DebugOp(15, 0);
    if (live) { GH_LiveStick(50, 0, 0, 1); Tics(40); GH_LiveStick(0, 0, 0, 0); } else PressN("wwww");
    Check(Things(Fires) == 0, "relics (%s): no fire without the lamp", how);
    GH_DebugOp(22, EL_FIRE);
    Go(14, 30); GH_DebugOp(15, 0);
    if (live) { GH_LiveStick(0, 0, 0, 1); Tics(3); GH_LiveStick(50, 0, 0, 1); Tics(50); GH_LiveStick(0, 0, 0, 0); Tics(1); } else PressN("zwwww");
    k = Things(Fires);
    Check(k >= 4, "relics (%s): the lamp leaves %d fires over five steps", how, k);
    mo = P_SpawnMobj(GH_CellCentreOf(15, 0), GH_CellCentreOf(30, 1), ONFLOORZ, MT_GRAT);
    mo->health = 500;
    if (live) { GH_LiveStick(0, 0, 0, 1); Tics(35); GH_LiveStick(0, 0, 0, 0); } else PressN("zzzz");
    Check(mo->health < 485 && mo->gh.burn > 0 && BP()->health == 900, "relics (%s): it burns what stands in it (%d), not him", how, 500 - mo->health);
    P_RemoveMobj(mo);
    if (live) { GH_LiveStick(0, 0, 0, 1); Tics(35 * 7); GH_LiveStick(0, 0, 0, 0); } else for (k = 0; k < 32; k++) PressN("z");
    Check(Things(Fires) == 0, "relics (%s): and burns out", how);

    // Frost: the shot after standing still hits harder, and freezes that one and the one beside it.
    GH_DebugOp(22, EL_FROST);
    Hold(wp_pistol);
    for (k = 0; k < 24; k++)
    {
        Go(14, 30); GH_DebugOp(15, 0);
        gh_run.still = 0;
        mo = Dummy(3, MT_KNIG, 900); by = Dummy(4, MT_KNIG, 900);
        mo->gh.frozen = by->gh.frozen = 1;      // so that it stands in line
        if (k & 1)
        {
            if (live) { GH_LiveStick(0, 0, 0, 1); Tics(40); GH_LiveStick(0, 0, 0, 0); } else PressN("zz");
            if (GH_RelicCharge() != 100) printf("charge %d\n", GH_RelicCharge());
            mo->gh.frozen = by->gh.frozen = 1;
        }
        was = mo->health;
        if (live) { GH_LiveTap(); Tics(12); } else PressN("f");
        if (was > mo->health) hits[k & 1]++;
        if (k & 1) heavy += was - mo->health; else plain += was - mo->health;
        x = mo->gh.frozen > 1 && by->gh.frozen >= 1;
        if (x != (k & 1) && was != mo->health) { heavy = -9999; printf("shot %d: frozen %d and %d\n", k, mo->gh.frozen, by->gh.frozen); }
        if (live) Tics(60);
        P_RemoveMobj(mo); P_RemoveMobj(by);
    }
    Check(hits[0] > 2 && hits[1] > 2 && heavy / hits[1] > plain / hits[0] + 20, "relics (%s): a hit after standing still does %d (of %d), a quick one %d (of %d), and only the first kind freezes",
          how, hits[1] ? heavy / hits[1] : 0, hits[1], hits[0] ? plain / hits[0] : 0, hits[0]);

    // Blood: a run goes through them.
    for (k = 0; k < 2; k++)
    {
        GH_DebugOp(22, k ? EL_BLOOD : EL_NONE);
        Go(13, 30); GH_DebugOp(15, 0);
        mo = Dummy(3, MT_GRAT, 300);
        mo->gh.frozen = 90;
        was = mo->health;
        if (live) { GH_LiveStick(50, 0, 0, 1); Tics(35); GH_LiveStick(0, 0, 0, 0); } else PressN("wwwww");
        Check((mo->health < was) == k, "relics (%s): running into one %s it (%d)", how, k ? "hurts" : "does nothing to", was - mo->health);
        P_RemoveMobj(mo);
    }
    GH_DebugOp(22, EL_BLOOD);
    GH_RelicTouch(P_SpawnMobj(BP()->mo->x, BP()->mo->y, ONFLOORZ, MT_RELICB));
    Check(gh_run.rank[RL_MOVE] == 1, "relics (%s): the same one again makes it stronger", how);
}

static void Cave(void)
{
    Shape();
    ThereAndBack(MODE_LIVE);
    ThereAndBack(0);
    Relics(MODE_LIVE);
    Relics(0);
}

// ---------------------------------------------------------------------------
// What he makes of himself: relics for striking, killing and being hit, two weapons at a
// time, and skills that rise by use.

static mobj_t *Close(int cells, int side, int type, int health)
{
    mobj_t *mo = Dummy(cells, type, health);
    P_UnsetThingPosition(mo);
    mo->y += side * 64 * FRACUNIT;      // he looks east in these
    P_SetThingPosition(mo);
    mo->floorz = mo->subsector->sector->floorheight;
    mo->z = mo->floorz;
    return mo;
}

static void Wait(int turns)     // standing there
{
    if (GH_Live()) { GH_LiveStick(0, 0, 0, 1); Tics(35 * turns); GH_LiveStick(0, 0, 0, 0); Tics(1); }
    else while (turns-- > 0) PressN("z");
}

static int Strike(mobj_t *mo)   // a blow that lands
{
    int k, was = mo->health;
    for (k = 0; k < 60 && mo->health == was; k++) P_DamageMobj(mo, BP()->mo, BP()->mo, 5);
    return was - mo->health;
}

static void Struck(mobj_t *by) { int k, was = BP()->health; for (k = 0; k < 60 && BP()->health == was; k++) P_DamageMobj(BP()->mo, by, by, 9); }

static mobj_t *s_what;
static int Weapon(mobj_t *mo)
{
    if (!(mo->flags & MF_SPECIAL) || BWeaponOf(mo) < 0) return 0;
    s_what = mo;
    return 1;
}
static int Supply(mobj_t *mo) { return (mo->flags & MF_SPECIAL) && (mo->flags & MF_DROPPED) && BWeaponOf(mo) < 0; }

static void Bare(int live, int seed)    // a clear hall, plenty of health, nothing worn
{
    int k;
    Start(MODE_REACH | live, seed);
    Leave(0);
    KillAll();
    for (k = 0; k < NUM_RL; k++) GH_DebugOp(22, (k + 1) * 100);
    gh_run.maxhp = 2000; BP()->health = BP()->mo->health = 1900;
    Go(14, 30); GH_DebugOp(15, 0);
}

static void MoreRelics(int live)
{
    const char *how = live ? "full speed" : "in turns";
    mobj_t *a, *b;
    int k, n, was, plain, angry;

    Bare(live, 21);
    a = Close(2, 0, MT_KNIG, 900);
    Strike(a);
    Check(!a->gh.burn && !a->gh.slow && !a->gh.frozen && !gh_run.sip, "relics (%s): bare, a blow is only a blow", how);
    GH_DebugOp(22, 101);
    Strike(a);
    was = a->health;
    k = a->gh.burn;
    Wait(2);
    Check(k > 0 && a->health < was, "relics (%s): the furnace mask sets alight, for %d more in two seconds", how, was - a->health);
    P_RemoveMobj(a);
    GH_DebugOp(22, 102);
    a = Close(2, 0, MT_KNIG, 900);
    Strike(a);
    n = a->gh.slow > 0 && !a->gh.frozen;
    for (k = 0; k < 60 && !a->gh.frozen; k++) Strike(a);
    Check(n && a->gh.frozen > 0 && k > 1, "relics (%s): the winter star slows, and freezes after %d blows", how, k + 1);
    P_RemoveMobj(a);
    GH_DebugOp(22, 103);
    a = Close(2, 0, MT_KNIG, 9000);
    was = BP()->health;
    for (n = k = 0; k < 40; k++) n += Strike(a);
    Check(BP()->health > was && BP()->health - was <= n / 10, "relics (%s): the red chalice gives back %d of %d", how, BP()->health - was, n);
    P_RemoveMobj(a);
    GH_DebugOp(22, 100);

    // Killing: what burns or is frozen takes others along; otherwise it only spreads.
    for (k = 0; k < 2; k++)
    {
        GH_DebugOp(22, 201 + k);
        a = Close(2, 0, MT_GRAT, 1); b = Close(3, 1, MT_KNIG, 900);
        Strike(a);
        Check(k ? b->gh.slow > 0 && b->health == 900 : b->gh.burn > 0, "relics (%s): a kill with the %s spreads", how, GH_RelicName(RL_KILL, 1 + k));
        b->gh.burn = b->gh.slow = b->gh.cold = b->gh.heat = 0;
        b->health = 900;
        a = Close(2, 0, MT_GRAT, 1);
        if (k) a->gh.frozen = 3; else a->gh.burn = 3;
        Strike(a);
        Wait(1);
        Check(b->health < 895, "relics (%s): and what was %s then goes up, for %d to the next", how, k ? "frozen" : "burning", 900 - b->health);
        P_RemoveMobj(b);
    }
    GH_DebugOp(22, 203);
    n = Things(Supply);
    for (k = 0; k < 6; k++) Strike(Close(2, 0, MT_GRAT, 1));
    Check(Things(Supply) == n + 6, "relics (%s): six kills with the grave bag leave %d supplies", how, Things(Supply) - n);
    GH_DebugOp(22, 200);

    // Being hit.
    GH_DebugOp(22, 301);
    a = Close(2, 0, MT_KNIG, 900); b = Close(1, -1, MT_KNIG, 900);
    Struck(a);
    Check(a->gh.burn > 0 && !b->gh.burn, "relics (%s): the coal shield burns the one who hit him", how);
    a->gh.burn = a->gh.heat = 0;
    GH_DebugOp(22, 302);
    Struck(a);
    n = a->gh.frozen > 0 && b->gh.frozen > 0;
    a->gh.frozen = b->gh.frozen = 0;
    Struck(a);
    Check(n && !a->gh.frozen, "relics (%s): the hoar plate freezes both, and then needs time", how);
    GH_DebugOp(22, 303);
    for (plain = k = 0; k < 40; k++) plain += Strike(b);
    b->health = 900;
    Struck(a);
    for (angry = k = 0; k < 40; k++) angry += Strike(b);
    Check(angry * 10 > plain * 13, "relics (%s): the book of grudges makes %d of %d", how, angry, plain);
}

// Which three lie in a cave: a new row until he has all four, then his own to find again.
static void Offers(void)
{
    int seed, k, one = 1, apart = 1, again = 1;
    Start(MODE_REACH | MODE_LIVE, 5);
    for (seed = 1; seed <= 200; seed++)
    {
        int a, b;
        gh_run.seed = seed;
        memset(gh_run.rack, 0, sizeof(gh_run.rack));
        memset(gh_run.relic, 0, sizeof(gh_run.relic));
        for (k = 0; k < NUM_RL; k++)
        {
            gh_run.moon = k;
            a = GH_RelicOffer(0); b = GH_RelicOffer(1);
            one &= ((a & 15) - 1) / 3 == ((a >> 8) - 1) / 3 && !gh_run.relic[((a & 15) - 1) / 3];
            apart &= k == NUM_RL - 1 || ((a & 15) - 1) / 3 != ((b & 15) - 1) / 3;
            GH_DebugOp(22, (((a & 15) - 1) / 3 + 1) * 100 + 1 + seed % 3);
        }
        gh_run.moon = 5;
        a = GH_RelicOffer(0);
        {
            int r[3] = { ((a & 15) - 1) / 3, ((a >> 4 & 15) - 1) / 3, ((a >> 8) - 1) / 3 }, e = ((a & 15) - 1) % 3 + 1;
            again &= r[0] != r[1] && r[1] != r[2] && r[0] != r[2] && gh_run.relic[r[0]] == e;
        }
    }
    Check(one, "relics: three for one moment he has nothing for yet");
    Check(apart, "relics: the two moons on the chart offer different ones");
    Check(again, "relics: with all four, his own to find again beside a new one");
}

static void Carry(int live)
{
    const char *how = live ? "full speed" : "in turns";
    mobj_t *mo;
    int k, ammo, near = -1, held;

    Bare(live, 21);
    Check(GH_ArmsCarried() == 1 && !GH_ArmsFull(), "arms (%s): he sets out with one weapon", how);
    s_what = P_SpawnMobj(GH_CellCentreOf(BX(), 0), GH_CellCentreOf(BY(), 1), ONFLOORZ, MT_SHOTGUN);
    P_TouchSpecialThing(s_what, BP()->mo);
    ghn_settle(300); Tics(live ? 60 : 0);
    Check(BP()->weaponowned[wp_shotgun] && GH_ArmsFull(), "arms (%s): a second one he takes as he goes", how);
    GH_SelectWeapon(wp_shotgun); ghn_settle(300); Tics(live ? 60 : 0);

    // The third stays, until he stops on it; not while he fires.
    k = Things(Weapon);
    mo = P_SpawnMobj(BP()->mo->x, BP()->mo->y, ONFLOORZ, MT_WBOW);
    P_TouchSpecialThing(mo, BP()->mo);
    Check(Things(Weapon) == k + 1 && !BP()->weaponowned[wp_crossbow] && GH_ArmsAhead(&near) && near == wp_crossbow, "arms (%s): a third stays where it is, and he is told", how);
    held = 1;
    BP()->ammo[am_shell] = 40;
    if (live)
        for (k = 0; k < 4; k++) { GH_LiveStick(0, 0, 0, 1); GH_LiveTap(); Tics(12); held &= !BP()->weaponowned[wp_crossbow]; }
    else
        for (k = 0; k < 3; k++) { PressN("f"); held &= !BP()->weaponowned[wp_crossbow]; }
    Check(held, "arms (%s): firing on top of it doesn't trade", how);
    if (live) { GH_LiveStick(0, 0, 0, 0); Tics(200); } else PressN("z");
    ghn_settle(300);
    Check(BP()->weaponowned[wp_crossbow] && !BP()->weaponowned[wp_shotgun] && GH_ArmsCarried() == 2, "arms (%s): stopping on it does, for the one in his hand", how);
    ammo = BP()->ammo[am_shell];
    Wait(3);
    Check(!BP()->weaponowned[wp_shotgun], "arms (%s): and it isn't traded straight back", how);
    // Away and back: his own again, but with no new shells.
    Go(18, 30); Wait(1);
    Go(14, 30); Wait(2);
    Check(BP()->weaponowned[wp_shotgun] && GH_ArmsCarried() == 2 && BP()->ammo[am_shell] == ammo, "arms (%s): he can have it back, without ammunition from nowhere", how);
    if (live)
    {
        // Lifting the thumbs in a fight is a pause.
        Go(20, 30); GH_DebugOp(15, 0); Wait(1);
        P_SpawnMobj(BP()->mo->x, BP()->mo->y, ONFLOORZ, MT_WGWN);
        mo = Dummy(4, MT_KNIG, 900);
        mo->target = BP()->mo;
        GH_LiveStick(0, 0, 0, 0); Tics(200);
        held = BP()->weaponowned[wp_wand];
        P_RemoveMobj(mo);
        Tics(200);
        Check(!held && BP()->weaponowned[wp_wand], "arms: with something after him in sight, lifting his thumbs only pauses");
    }
}

static int s_kind;
static int Kind(mobj_t *mo) { return mo->type == s_kind; }
static int Kinds(int type) { s_kind = type; return Things(Kind); }

// Ammunition: more of what fits on a new moon, and what the fallen leave when he runs dry.
static void Loads(void)
{
    static const struct { int wp, blade; } has[] = { { wp_crossbow, 0 }, { wp_blade, 1 }, { wp_brand, 1 } };
    int seed, i, k, fit = 0, all = 0, other = 0, n;
    for (seed = 1; seed <= 12; seed++)
    {
        Start(MODE_REACH | MODE_LIVE, seed);
        GH_DebugOp(20, wp_crossbow); GH_DebugOp(20, wp_wand);
        BP()->weaponowned[wp_pistol] = false;
        GH_DebugOp(25, 200 + seed % 6 + 1);
        ghn_settle(400);
        fit += Kinds(MT_AMC1) + Kinds(MT_AMB1);
        all += Kinds(MT_CLIP) + Kinds(MT_MISC17) + Kinds(MT_MISC22) + Kinds(MT_MISC23) + Kinds(MT_AMC1) + Kinds(MT_AMB1);
    }
    Check(fit * 10 >= all * 7 && fit < all, "arms: of %d loads on twelve moons %d fit what he carries", all, fit);
    for (i = 0; i < 3; i++)
    {
        Bare(MODE_LIVE, 21);
        for (k = 0; k < NUMWEAPONS; k++) BP()->weaponowned[k] = k == wp_fist || k == has[i].wp || k == wp_shotgun;
        BP()->readyweapon = has[i].wp;
        memset(BP()->ammo, 0, sizeof(BP()->ammo));
        n = Kinds(MT_AMC1) + Kinds(MT_MISC22);
        other = Things(Supply);
        for (k = 0; k < 40; k++) Strike(Close(2, 0, MT_GRAT, 1));
        n = Kinds(MT_AMC1) + Kinds(MT_MISC22) - n;
        other = Things(Supply) - other;
        Check(has[i].blade ? other < 16 : n >= 22 && n == other, "arms: dry, with the %s, forty kills leave %d supplies", GH_WeaponName(has[i].wp), other);
    }
}

static void Skills(int live)
{
    const char *how = live ? "full speed" : "in turns";
    static const struct { int wp, sk; } with[] = { { wp_blade, SK_MIGHT }, { wp_crossbow, SK_AIM }, { wp_scepter, SK_LORE } };
    int i, k, was[NUM_SK], low, high, hp;
    mobj_t *mo;
    for (i = 0; i < 3; i++)
    {
        Bare(live, 21);
        BP()->weaponowned[wp_pistol] = false;
        Hold(with[i].wp);
        for (k = 0; k < NUM_SK; k++) was[k] = GH_Skill(k);
        for (k = 0; k < 12; k++) { mo = Close(1, 0, MT_KNIG, 90); while (mo->health > 0) Strike(mo); }
        for (k = 0, low = 1; k < NUM_SK; k++) low &= (GH_Skill(k) > was[k]) == (k == with[i].sk);
        Check(low, "skills (%s): the %s teaches %s and nothing else (%d)", how, GH_WeaponName(with[i].wp), GH_SkillName(with[i].sk), GH_Skill(with[i].sk));
    }
    // What a point is worth, with a strong weapon: an orb of the skull staff.
    mo = Close(1, 0, MT_KNIG, 30000);
    {
        mobj_t *orb = P_SpawnMobj(mo->x, mo->y, mo->z + 32 * FRACUNIT, MT_ORB);
        orb->target = BP()->mo;
        for (low = k = 0; k < 400; k++) { gh_run.lore = 3; i = mo->health; P_DamageMobj(mo, orb, BP()->mo, 1); low += i - mo->health; mo->health = 30000; }
        for (high = k = 0; k < 400; k++) { gh_run.lore = 13; i = mo->health; P_DamageMobj(mo, orb, BP()->mo, 1); high += i - mo->health; mo->health = 30000; }
        P_RemoveMobj(orb);
    }
    Check(high * 100 > low * 125 && high * 100 < low * (live ? 185 : 230), "skills (%s): ten points of it make %d of %d", how, high, low);
    k = gh_run.tough; hp = gh_run.maxhp;
    for (i = 0; i < 30; i++) { BP()->health = BP()->mo->health = 1900; Struck(mo); }
    Check(gh_run.tough > k && gh_run.maxhp > hp, "skills (%s): taking hits makes him tougher (%d)", how, gh_run.tough);
    P_RemoveMobj(mo);
    // The levels no longer raise them here, and still do on the test levels.
    Start(MODE_REACH | live, 4);
    GH_DebugOp(10, 500);
    low = gh_run.might == 3 && gh_run.aim == 3 && gh_run.lore == 3 && gh_run.level > 3;
    Start(MODE_GATEHOUSE | live, 4);
    GH_DebugOp(10, 500);
    Check(low && gh_run.might > 3 && gh_run.aim > 3 && gh_run.lore == 3, "skills (%s): a level alone raises none, except on the test levels", how);
}

// A run with all of it, saved in a cave and continued.
static void BuildSaved(void)
{
    gh_run_t was;
    unsigned int before;
    int k;
    Bare(0, 33);
    GH_DebugOp(22, 112); GH_DebugOp(22, 203); GH_DebugOp(22, 321); GH_DebugOp(22, 2);
    GH_DebugOp(20, wp_shotgun); GH_DebugOp(20, wp_scepter);
    BP()->weaponowned[wp_pistol] = false;
    gh_run.lore = 9; gh_run.use[SK_LORE] = 77; gh_run.sip = 40;
    P_SpawnMobj(BP()->mo->x + 200 * FRACUNIT, BP()->mo->y, ONFLOORZ, MT_WBOW)->gh.was = 2;
    PressN("z");
    was = gh_run;
    before = GH_WorldHash();
    Reload();
    for (k = 0; k < NUM_RL && gh_run.relic[k] == was.relic[k] && gh_run.rank[k] == was.rank[k]; k++) {}
    Check(before == GH_WorldHash() && k == NUM_RL && gh_run.lore == 9 && gh_run.use[SK_LORE] == was.use[SK_LORE] && gh_run.sip == was.sip
          && BP()->weaponowned[wp_shotgun] && BP()->weaponowned[wp_scepter] && !BP()->weaponowned[wp_pistol] && GH_ArmsCarried() == 2,
          "save: relics, skills and both weapons come back as they were");
}

// Runs that earlier versions saved: tests/saves.
static void OldSave(const char *name, int place, int level, int relic)
{
    static unsigned char buf[512 * 1024];
    char path[256];
    FILE *f;
    int n = 0, on;
    snprintf(path, sizeof(path), "tests/saves/%s", name);
    f = fopen(path, "rb");
    if (f) { n = fread(buf, 1, sizeof(buf), f); fclose(f); }
    Start(MODE_GATEHOUSE, 1);
    GH_UiOpen(UI_TITLE);
    GH_PlatWrite(0, buf, n);
    Check(n > 0 && GH_SaveExists(), "save: %s is there, and known for one of his", name);
    Reload();
    Check((place < 0 || gh_run.place == place) && gh_run.level == level && gh_run.relic[RL_MOVE] == relic && gh_run.lore >= 3 && GH_ArmsCarried() <= 2 && BP()->health > 0,
          "save: %s goes on where it was, with two weapons and his relic (place %d, level %d, relic %d, %d arms)", name, gh_run.place, gh_run.level, gh_run.relic[RL_MOVE], GH_ArmsCarried());
    if (place == PLACE_SHIP || place < 0)
        return;
    if (place == PLACE_DEEP) Leave(0);
    if (place) Leave(0);
    on = gh_run.place == 0 && Shootable() > 0;
    PressN("wwzz");
    GH_SaveNow();
    n = Shootable();
    Reload();
    Check(on && gh_run.place == 0 && Shootable() == n, "save: %s: up on the surface all are where he left them (%d), and it saves again", name, n);
}

static void Builds(void)
{
    MoreRelics(MODE_LIVE); MoreRelics(0);
    Offers();
    Carry(MODE_LIVE); Carry(0);
    Loads();
    Skills(MODE_LIVE); Skills(0);
    BuildSaved();
    OldSave("v4-surface.sav", 0, 1, EL_FIRE);
    OldSave("v5-cave.sav", 1, 1, EL_FIRE);
    OldSave("v5-ship.sav", PLACE_SHIP, 6, EL_FROST);
    OldSave("v6-surface.sav", 0, 1, EL_FIRE);
    OldSave("v6-cave.sav", PLACE_MOON_CAVE, 1, EL_FROST);
    OldSave("v6-ship.sav", PLACE_SHIP, 1, EL_NONE);
    OldSave("v7-surface.sav", 0, 1, EL_FIRE);
    OldSave("v7-vault.sav", PLACE_VAULT, 1, EL_FROST);
    OldSave("v7-last.sav", PLACE_VAULT, 1, EL_BLOOD);
    OldSave("v7-below.sav", PLACE_DEEP, 1, EL_FIRE);
    OldSave("v8-moon.sav", 0, 1, EL_FIRE);
    // From when two doors stood behind the last beacon.
    OldSave("v8-lit.sav", -1, 1, EL_FIRE);
    Wait(4); Tics(80); ghn_settle(300);
    Check(gh_run.lit && !GH_DoorClosed(22, 43) && !GH_DoorClosed(22, 52), "save: a beacon that burned still does, and the way up is open (%d %d %d %d %d)", gh_run.lit, gh_run.place, gh_run.moon, GH_DoorClosed(22, 43), GH_DoorClosed(22, 52));
    Go(22, 52); GH_DebugOp(15, 1); GH_LiveStick(50, 0, 0, 1); Tics(30); GH_LiveStick(0, 0, 0, 0); ghn_settle(300);
    Check(gh_run.place == PLACE_EXIT && BX() == gh_map.startx, "save: and leads up to where the ships are");
}

// Where can free movement go that steps from cell to cell can't? Nowhere it
// shouldn't: no wall, no rock top, and no spot without a way on.
static void LiveWalk(void)
{
    enum { S = 16, N = GH_MAP_MAX * 4 };
    static unsigned char seen[N][N];
    static unsigned char out[N][N];     // ways on, a bit for each direction
    static int qx[N * N], qy[N * N];
    int mode;
    for (mode = 0; mode < 3; mode++)
    {
        int h = 0, t = 0, d, crag = 0, solid = 0, cells = 0, x, y;
        static unsigned char in[GH_MAP_MAX][GH_MAP_MAX];
        mobj_t *mo;
        Start(mode | MODE_LIVE, 9);
        KillAll();
        for (y = 0; y < gh_map.h; y++)
            for (x = 0; x < gh_map.w; x++)
                if (gh_map.c[y][x].door)        // every door open
                {
                    sector_t *s = R_PointInSubsector((x * 64 + 32) << FRACBITS, (y * 64 + 32) << FRACBITS)->sector;
                    s->ceilingheight = s->floorheight + 96 * FRACUNIT;
                }
        mo = BP()->mo;
        memset(out, 0, sizeof(out));
        memset(seen, 0, sizeof(seen));
        memset(in, 0, sizeof(in));
        qx[t] = mo->x / (S * FRACUNIT); qy[t++] = mo->y / (S * FRACUNIT);
        seen[qy[0]][qx[0]] = 1;
        while (h < t)
        {
            int cx = qx[h], cy = qy[h++];
            fixed_t z;
            x = cx / 4; y = cy / 4;
            if (!in[y][x])
            {
                in[y][x] = 1; cells++;
                if (gh_map.c[y][x].solid) { solid++; if (solid < 4) printf("mode %d: in the wall at %d,%d\n", mode, x, y); }
                if (gh_map.c[y][x].land == LAND_CRAG) { crag++; if (crag < 8) printf("mode %d: up on the rock at %d,%d floor %d\n", mode, x, y, gh_map.c[y][x].floor); }
            }
            GH_Place(mo, cx * S * FRACUNIT, cy * S * FRACUNIT);
            P_CheckPosition(mo, mo->x, mo->y);
            z = tmfloorz;
            for (d = 0; d < 4; d++)
            {
                int nx = cx + bdx[d], ny = cy + bdy[d];
                if (nx < 1 || ny < 1 || nx >= gh_map.w * 4 || ny >= gh_map.h * 4) continue;
                GH_Place(mo, cx * S * FRACUNIT, cy * S * FRACUNIT);
                mo->z = z;
                mo->flags &= ~MF_PICKUP;
                if (!P_TryMove(mo, nx * S * FRACUNIT, ny * S * FRACUNIT)) continue;
                out[cy][cx] |= 1 << d;
                if (seen[ny][nx]) continue;
                seen[ny][nx] = 1;
                qx[t] = nx; qy[t++] = ny;
            }
        }
        Check(solid == 0 && crag == 0, "live: level %d has %d cells to run about in, none of them in a wall or up a rock (%d, %d)", mode, cells, solid, crag);
        // Backward from the start: who can get back?
        d = t;
        memset(seen, 0, sizeof(seen));
        h = 0; t = 1;       // qx[0], qy[0] is still the start
        seen[qy[0]][qx[0]] = 1;
        while (h < t)
        {
            int cx = qx[h], cy = qy[h++], k;
            for (k = 0; k < 4; k++)
            {
                int nx = cx - bdx[k], ny = cy - bdy[k];
                if (nx < 0 || ny < 0 || nx >= N || ny >= N || seen[ny][nx] || !(out[ny][nx] & 1 << k)) continue;
                seen[ny][nx] = 1;
                qx[t] = nx; qy[t++] = ny;
            }
        }
        for (y = 0, x = 0; y < N; y++)
            for (int i = 0; i < N; i++)
                if (out[y][i] && !seen[y][i] && x++ < 8) printf("mode %d: no way back from %d,%d\n", mode, i / 4, y / 4);
        Check(x == 0, "live: and nowhere to get stuck (%d of %d spots)", x, d);
    }
}

// ---------------------------------------------------------------------------
// The landing scene of Ochre Reach

// Start a run the way a player does, from the menu, and stop as soon as it is there.
// row 2 is a new game; 0 and 1 are the test levels, under Settings.
static void FromMenu(int live, int row, int seed)
{
    static int pace = 1;    // the menu remembers it
    ghn_seed = seed;
    gh_run.active = 0;
    gamestate = GS_DEMOSCREEN;
    GH_SaveDelete();
    GH_UiOpen(UI_TITLE);
    ghn_settle(100);
    if (row == 2 && !live)  // no menu starts it in turns any more; old saved runs can be
    {
        GH_UiOpen(UI_NONE);
        GH_BeginGame(MODE_REACH, seed);
        ghn_tic(); ghn_tic();
        return;
    }
    if (row < 2)
    {
        ghn_press(0xaf); ghn_press(0xaf); ghn_press(13);
        ghn_press(0xaf); ghn_press(0xaf); ghn_press(13);
        if (GH_UiScreen() != UI_TESTS)
            printf("FromMenu: the test levels are not where they were\n");
        if (pace != !!live) // the pace row, and back to the first level
        {
            pace = !pace;
            ghn_press(0xad); ghn_press(13); ghn_press(0xaf);
        }
        for (; row > 0; row--)
            ghn_press(0xaf);
    }
    ghn_key(1, 13); ghn_tic(); ghn_key(0, 13);
    ghn_tic();
}

// The same keys with the test clock at the same place in its second: its steps are a
// little longer than a tic, so now and then one press lasts two.
static void PlayOn(const char *keys)
{
    ghn_ms = (ghn_ms / 1000 + 1) * 1000;
    ghn_tic();
    ghn_settle(100);
    PressN(keys);
}

static void Scene(int live)
{
    static byte start[SCREENWIDTH * SCREENHEIGHT];
    const char *moves = live ? "wwwdwef" : "wwdweffz";
    const char *how = gh_small ? "small" : live ? "full speed" : "in turns";
    unsigned int plain, after;
    int n, t, moved, tics, same = 1, going = 1, dice = 1;
    static const int skips[] = { 5, 40, 90, 121, 122, 124, 140, 150, 170 };
    fixed_t top;

    // What the run is without a scene.
    GH_UiOpen(UI_NONE);
    GH_BeginGame(MODE_REACH | live, 77);
    GH_SceneSkip();
    ghn_settle(300);
    plain = GH_WorldHash();
    top = R_PointInSubsector(1824 << FRACBITS, 608 << FRACBITS)->sector->floorheight;
    D_Display();
    memcpy(start, I_VideoBuffer, sizeof(start));
    PlayOn(moves);
    after = GH_WorldHash();

    FromMenu(live, 2, 77);
    Check(GH_SceneActive() && gh_run.mode == (MODE_REACH | live) && gh_run.seed == 77, "scene (%s): a new run on Ochre Reach opens with the landing", how);
    Check(GH_SaveExists() && !GH_GridActive() && !GH_CanLook() && !GH_CanSleep(), "scene: the run is saved already, and there is nothing to control");
    t = leveltime;
    moved = 0;
    for (n = 0; GH_SceneActive() && n < 1000; n++)
    {
        ghn_tic();
        going &= leveltime == t;
        moved += R_PointInSubsector(1824 << FRACBITS, 608 << FRACBITS)->sector->floorheight != top;
    }
    tics = n;
    Check(n >= 170 && n <= 185, "scene: it runs by itself for %d tics, %.1f seconds", n, n / 35.0);
    Check(going, "scene: the world stands still all through");
    Check(moved > 100 && moved < 130, "scene: the lander is off its pad until it lands (%d tics)", moved);
    ghn_settle(100);
    D_Display();
    Check(GH_WorldHash() == plain && !memcmp(start, I_VideoBuffer, sizeof(start)), "scene: then the level is exactly as it always starts, and looks it");
    PlayOn(moves);
    Check(GH_WorldHash() == after, "scene: and the run goes as it would have without");

    // Skipped at any moment, by a key that does nothing else.
    for (n = 0; n < (int)(sizeof(skips) / sizeof(skips[0])); n++)
    {
        FromMenu(live, 2, 77);
        Tics(skips[n]);
        going = GH_SceneActive();
        ghn_press(n & 1 ? 'f' : 27);
        same &= going && !GH_SceneActive() && GH_UiScreen() == UI_NONE && GH_WorldHash() == plain;
        PlayOn(moves);
        dice &= GH_WorldHash() == after;
    }
    Check(same, "scene: a key skips it, at any moment, and does nothing else");
    Check(dice, "scene: a run after a skipped one goes the same way too");

    // Continue: from the save made at the start, and no scene.
    FromMenu(live, 2, 77);
    Tics(60);
    gamestate = GS_DEMOSCREEN;      // the page was closed in the middle
    GH_UiOpen(UI_TITLE);
    Check(GH_SaveLoad(), "scene: a run left in the middle of it can be continued");
    GH_UiOpen(UI_NONE);
    for (n = 0; n < 60; n++)
    {
        ghn_tic();
        going &= !GH_SceneActive();
    }
    Check(going && GH_WorldHash() == plain, "scene: and starts without it, lander and all");

    if (live)
    {
        // Thumbs: resting them changes nothing, a tap on either stick skips.
        FromMenu(live, 2, 77);
        Tics(20);
        GH_LiveStick(0, 0, 0, 1); Tics(30);
        GH_LiveStick(30, 0, 0, 1); Tics(20);
        GH_LiveStick(0, 0, 0, 0); Tics(2);
        going = GH_SceneActive();
        GH_LiveStick(0, 0, 0, 1); Tics(3);
        GH_LiveStick(0, 0, 0, 0); Tics(1);
        same = !GH_SceneActive() && GH_WorldHash() == plain;
        FromMenu(live, 2, 77);
        Tics(20);
        GH_LiveTap(); Tics(2);
        Check(going && same && !GH_SceneActive() && GH_WorldHash() == plain, "scene: a resting thumb doesn't skip it, a tap does, without a shot");
        // A thumb that is down when it ends goes straight on to play.
        FromMenu(live, 2, 77);
        Tics(100);
        GH_LiveStick(40, 0, 0, 1);
        Tics(tics - 100 + 10);
        Check(!GH_SceneActive() && leveltime > t + 3, "scene: a thumb held to the end walks on from there");
        GH_LiveStick(0, 0, 0, 0);
        ghn_settle(100);
    }
    FromMenu(live, 0, 77);
    going = GH_SceneActive();
    ghn_settle(300);
    FromMenu(live, 1, 77);
    Check(!going && !GH_SceneActive(), "scene: the other levels have none");
    ghn_settle(300);
}

// ---------------------------------------------------------------------------
// The moons after the first, and the ship between them

// Stands the player on moon `look` with `behind` moons behind him, without the scenes.
static void OnMoon(int look, int behind, int seed)
{
    Start(MODE_REACH | MODE_LIVE, seed);
    gh_run.moon = behind;
    GH_LandOn(look);
    Tics(4);
    GH_SceneSkip();
    ghn_settle(200);
}

static int Count(int type) { int i, n = 0; for (i = 0; i < gh_map.nthings; i++) n += gh_map.things[i].type == type; return n; }

// What gh_map holds now: can it be finished, is everything in reach, is there no trap?
static int Sound(const char *what, int seed)
{
    static unsigned char used[GH_MAP_MAX][GH_MAP_MAX];
    int x, y, d, i, bad = 0;
    WalkFloor(1 << DOOR_SEALED, 0);
    if (b_dist[gh_map.exity][gh_map.exitx] < 0) { printf("%s, seed %d: no way to the end\n", what, seed); bad++; }
    for (i = 0; i < gh_map.ngates; i++)
        if (gh_map.gates[i].x == 0 ? b_dist[gh_map.gates[i].ay][gh_map.gates[i].ax] < 0      // he only comes out there
         : b_dist[gh_map.gates[i].y][gh_map.gates[i].x] < 0 || b_dist[gh_map.gates[i].ay][gh_map.gates[i].ax] < 0
         || gh_map.c[gh_map.gates[i].y][gh_map.gates[i].x].feat != FEAT_GATE)
        { printf("%s, seed %d: gate %d is cut off\n", what, seed, i); bad++; }
    memset(used, 0, sizeof(used));
    for (i = 0; i < gh_map.nthings; i++)
    {
        const gh_thing_t *t = &gh_map.things[i];
        int who = GH_GenPickup(t->type);
        for (d = 0; d < NUMMOBJTYPES; d++)
            who |= mobjinfo[d].doomednum == t->type && GH_MonsterInfo(d);
        if ((who && b_dist[t->y][t->x] < 0) || gh_map.c[t->y][t->x].solid || (used[t->y][t->x]++ && t->type != GH_CAMPFIRE))
        { printf("%s, seed %d: thing %d at %d,%d is out of place\n", what, seed, t->type, t->x, t->y); bad++; }
    }
    for (y = 1; y < gh_map.h - 1; y++)
        for (x = 1; x < gh_map.w - 1; x++)
            for (d = 0; d < 4 && b_dist[y][x] >= 0; d++)
            {
                const gh_cell_t *c = &gh_map.c[y][x], *o = &gh_map.c[y + bdy[d]][x + bdx[d]];
                if (c->land == LAND_CRAG || (!o->solid && !c->rail && o->floor < c->floor - 24 && b_dist[y + bdy[d]][x + bdx[d]] < 0 && o->feat != FEAT_HAZARD))
                { printf("%s, seed %d: a trap at %d,%d\n", what, seed, x, y); bad++; }
            }
    return bad;
}

// Holes in the picture and room in the engine's tables, from every `hop`-th cell.
static void Around(const char *what, int hop)
{
    extern drawseg_t drawsegs[], *ds_p;
    extern vissprite_t vissprites[], *vissprite_p;
    extern visplane_t visplanes[], *lastvisplane;
    int x, y, f, i, n = 0, holes = 0, pieces = 0, planes = 0, sprites = 0;
    player_t *p = BP();
    WalkFloor(1 << DOOR_SEALED, 1);
    for (y = 1; y < gh_map.h - 1; y++)
        for (x = 1; x < gh_map.w - 1; x++)
        {
            if (b_dist[y][x] < 0 || gh_map.c[y][x].door || n++ % hop) continue;
            GH_Place(p->mo, GH_CellCentreOf(x, 0), GH_CellCentreOf(y, 1));
            p->mo->z = p->mo->floorz;
            p->viewz = p->mo->z + 41 * FRACUNIT;
            for (f = 0; f < 4; f++)
            {
                int h = 0;
                p->mo->angle = (angle_t)f << 30;
                memset(I_VideoBuffer, 251, 320 * GH_ViewRows());
                R_RenderPlayerView(p);
                for (i = 0; i < 320 * GH_ViewRows(); i++) h += I_VideoBuffer[i] == 251;
                if (h > 2) { if (holes++ < 4) printf("%s: hole of %d at %d,%d facing %d\n", what, h, x, y, f); }
                if (ds_p - drawsegs > pieces) pieces = ds_p - drawsegs;
                if (lastvisplane - visplanes > planes) planes = lastvisplane - visplanes;
                if (vissprite_p - vissprites > sprites) sprites = vissprite_p - vissprites;
            }
        }
    Check(holes == 0, "%s: no view leaves a hole", what);
    Check(pieces < MAXDRAWSEGS * 9 / 10 && planes < 2048 * 9 / 10 && sprites < MAXVISSPRITES * 9 / 10,
          "%s: the busiest view fits (%d wall pieces, %d planes, %d sprites)", what, pieces, planes, sprites);
}

static void Moon(int look)
{
    const char *name = gh_moons[look].name;
    int seed, bad = 0, badcave = 0, camps = 0, darks = 0, tries = 0, lines = 0, i, same;
    unsigned int h, on;
    extern int gh_cave_tries;
    OnMoon(look, 1, 7);
    Check(gh_run.place == PLACE_SURFACE && gh_run.look == look && BX() == 28 && !strncmp(GH_SaveSummary(), name, strlen(name)), "%s: he stands on it, and the saved run says so", name);
    for (seed = 1; seed <= 100; seed++)
    {
        gh_run.seed = seed * 7331;
        gh_run.moon = look == MOON_NIGHT ? 6 : 1 + seed % 5;
        gh_run.place = PLACE_SURFACE;
        GH_MakeFloor(MODE_REACH, 1, gh_run.seed);
        bad += Sound(name, seed);
        for (i = same = 0; i < gh_map.w * gh_map.h; i++) same += gh_map.c[i / gh_map.w][i % gh_map.w].feat == FEAT_CAMP && b_dist[i / gh_map.w][i % gh_map.w] >= 0;
        camps += same > 8 && Count(GH_RING) + Count(GH_ASH) == 1;
        darks += Count(GH_DARKBOWL);
        if (gh_moon_tries > tries) tries = gh_moon_tries;
        if (seed <= 6)
        {
            GH_BuildLumps();
            for (i = 0; i < 5; i++) if (GH_LumpCounts(i) > lines) lines = GH_LumpCounts(i);
        }
        gh_run.place = PLACE_MOON_CAVE;
        GH_MakeFloor(MODE_REACH, 1, gh_run.seed);
        badcave += Sound(gh_moons[look].cave, seed);
        if (gh_cave_tries > tries) tries = gh_cave_tries;
    }
    Check(bad == 0, "%s: 100 surfaces can be finished, with all of it in reach and no traps", name);
    Check(look == MOON_NIGHT ? darks == 100 && !camps : camps == 100, "%s: with a camp on each, in reach (%d, %d)", name, camps, darks);
    Check(badcave == 0, "%s: 100 caves can be, too", name);
    Check(tries < 80 && lines < 32768, "%s: at most %d drawn for one, and the tables stay in range (%d)", name, tries, lines);

    for (seed = 1; seed <= 2; seed++)
    {
        OnMoon(look, look == MOON_NIGHT ? 6 : 1 + seed, seed * 555);
        Around(name, 9);
        OnMoon(look, look == MOON_NIGHT ? 6 : 1 + seed, seed * 555);
        Leave(0);
        Check(gh_run.place == PLACE_MOON_CAVE, "%s: the mouth leads down", name);
        Around(gh_moons[look].cave, 7);
    }
    // Saved below, with the surface it left; out by the far end; and saved again.
    OnMoon(look, 2, 4242);
    h = GH_LumpsHash();
    Leave(0);
    Tics(20);
    ghn_settle(200);
    GH_SaveNow();
    on = GH_WorldHash();
    Reload();
    same = GH_WorldHash() == on && gh_run.place == PLACE_MOON_CAVE;
    Leave(1);
    Check(same && gh_run.place == PLACE_SURFACE && GH_LumpsHash() == h && (gh_run.opened >> PLACE_MOON_CAVE & 1),
          "%s: a run saved in its cave comes back, and the far end opens the hatch above", name);
    GH_SaveNow();
    on = GH_WorldHash();
    Reload();
    Check(GH_WorldHash() == on && gh_run.look == look && gh_run.moon == 2, "%s: and so does one saved up here", name);
}

static void Enter(void) { ghn_press(13); ghn_settle(200); }

// Hear all of the radio, from wherever aboard he is. Returns the longest message.
static int HearAll(void)
{
    int i, most = 0;
    if (GH_UiScreen() == UI_SHIP && GH_RadioUnheard()) Enter();
    for (i = 0; i < 40 && GH_UiScreen() == UI_RADIO; i++)
    {
        if ((int)strlen(GH_RadioText()) > most) most = strlen(GH_RadioText());
        Enter();
    }
    return most;
}

// One step over the edge of a cell. dir: as GH_DebugOp(15).
static void StepTo(int live, int x, int y, int dir)
{
    int i, place = gh_run.place;
    Go(x, y); GH_DebugOp(15, dir);
    if (live)
    {
        GH_LiveStick(50, 0, 0, 1);
        for (i = 0; i < 40 && !GH_SceneActive() && gh_run.place == place && !gh_run.over; i++) ghn_tic();
        GH_LiveStick(0, 0, 0, 0);
        Tics(3);
    }
    else { ghn_key(1, 'w'); Tics(2); ghn_key(0, 'w'); Tics(24); }
}

// Straight to where the ship stands that leaves this moon.
static void AtShip(void)
{
    GH_ForgetPlaces();
    gh_run.place = PLACE_EXIT;
    gh_run.lit = 1;
    gameaction = ga_loadlevel;
    ghn_settle(200);
}

static void OntoBeacon(void)
{
    Go(gh_map.exitx, gh_map.exity - 1);
    GH_DebugOp(15, 1);
    GH_LiveStick(50, 0, 0, 1);
    Tics(20);
    GH_LiveStick(0, 0, 0, 0);
    Tics(5);
    ghn_settle(200);
}

static void Ship(void)
{
    const char *how = gh_small ? "small" : "ship";
    int n, i, t, still = 1, same = 1, seen = 0, twice = 0, most = 0, kept = 1, offers = 1;
    static const int skips[] = { 5, 30, 90, 130, 170, 200 };
    unsigned int before;

    // Settings, Test levels: to the ship without playing the first moon.
    GH_SaveDelete();
    GH_UiOpen(UI_TESTS);
    gamestate = GS_DEMOSCREEN;
    ghn_settle(100);
    while (GH_UiSelection() < 3) ghn_press(0xaf);
    ghn_key(1, 13);
    ghn_tic();
    ghn_key(0, 13);
    for (n = 0; !GH_SceneActive() && n < 100; n++) ghn_tic();
    Check(GH_SceneActive() && !GH_SaveExists(), "%s: the test row opens with the ship leaving", how);
    ghn_settle(1000);
    Check(gh_run.place == PLACE_SHIP && gh_run.moon == 1 && gh_run.level == 8 && GH_SaveExists(), "%s: and leads aboard, with the gear for it", how);

    // The way up.
    Start(MODE_REACH | MODE_LIVE, 77);
    gh_run.bag[IT_MEDKIT] = 2;
    AtShip();
    BP()->health = BP()->mo->health = 11;
    GH_NextFloor();
    Check(GH_SceneActive() && gh_run.moon == 0, "%s: the ship at the way out starts", how);
    t = leveltime;
    for (n = 0; GH_SceneActive() && n < 1000; n++)
    {
        ghn_tic();
        if (GH_SceneActive()) still &= leveltime == t;
    }
    Check(n > 150 && n < 260 && still, "%s: it is away after %.1f seconds, and the world stands still", how, n / 35.0);
    ghn_settle(400);
    Check(gh_run.place == PLACE_SHIP && gh_run.moon == 1 && BP()->health == gh_run.maxhp && gh_run.bag[IT_MEDKIT] == 2, "%s: he is aboard, patched up, with what he had", how);
    Check(GH_UiScreen() == UI_RADIO && GH_CanSleep() && GH_SaveExists(), "%s: a call comes in, the run is saved, and the page can sleep", how);
    for (i = 0; i < (int)(sizeof(skips) / sizeof(skips[0])); i++)
    {
        Start(MODE_REACH | MODE_LIVE, 77);
        AtShip();
        GH_NextFloor();
        Tics(skips[i]);
        n = GH_SceneActive();
        ghn_press(27);
        ghn_settle(400);
        same &= n && gh_run.place == PLACE_SHIP && gh_run.moon == 1 && GH_UiScreen() == UI_RADIO;
    }
    Check(same, "%s: a key skips the way up at any moment, and leads aboard", how);

    // Closed at every step of the stop, and continued.
    for (i = 0; i < 14 && GH_UiScreen() != UI_LAND; i++)
    {
        int stop = gh_run.stop, perks = gh_run.perks, unheard = GH_RadioUnheard();
        GH_UiOpen(UI_TITLE);
        gamestate = GS_DEMOSCREEN;
        ghn_settle(100);
        ghn_press(13);
        ghn_settle(400);
        kept &= gh_run.place == PLACE_SHIP && gh_run.stop == stop && gh_run.perks == perks && GH_RadioUnheard() == unheard
             && (GH_UiScreen() == UI_SHIP || GH_UiScreen() == UI_RADIO);
        Enter();
        if (GH_UiScreen() == UI_RADIO) Enter();
        if (GH_UiScreen() == UI_REFIT)
        {
            int a = GH_RefitOffer(0), b = GH_RefitOffer(1), c = GH_RefitOffer(2);
            offers &= a >= 0 && b >= 0 && c >= 0 && a != b && b != c && a != c;
            Enter();
            offers &= gh_run.perks == 1 << a && GH_RefitDone() == a + 1;
            Enter();
        }
    }
    Check(kept, "%s: closed at any step and continued, the stop goes on where it was", how);
    Check(offers && gh_run.perks, "%s: the workbench offers three different things, and fits one", how);
    // Relics on and off.
    gh_run.rack[RL_MOVE * 3 + EL_FROST - 1] = 2;
    GH_UiOpen(UI_RACK);
    Enter();
    n = gh_run.relic[RL_MOVE] == EL_FROST && gh_run.rank[RL_MOVE] == 1;
    Enter();
    Check(n && gh_run.relic[RL_MOVE] == EL_NONE, "%s: a relic from the shelf goes on and off again", how);
    ghn_press(27);
    ghn_settle(100);
    n = GH_UiScreen() == UI_SHIP;
    ghn_press(27);
    n &= GH_UiScreen() == UI_PAUSE;
    ghn_press(27);
    Check(n && GH_UiScreen() == UI_SHIP, "%s: Back leads to the menu and from there aboard again", how);
    // Down, dead under its beacon: he is aboard, with what the stop had given him.
    HearAll();
    GH_UiOpen(UI_CHART);
    n = GH_MoonOffer(1);
    Check(GH_UiRows() == 3 && n > 0 && n != GH_MoonOffer(0), "%s: the chart shows two moons", how);
    ghn_press(0xaf); Enter();
    Check(GH_UiScreen() == UI_LAND, "%s: and asks before it lands", how);
    before = gh_run.perks;
    ghn_key(1, 13); ghn_tic(); ghn_key(0, 13); Tics(3);
    Check(GH_SceneActive() && !strcmp(GH_SceneCaption(), gh_moons[n].name) && gh_run.look == n && gh_run.place == PLACE_SURFACE, "%s: the second of them is where he lands, with the landing and its name", how);
    ghn_press(27);
    ghn_settle(200);
    Leave(3);
    Leave(1);
    GH_DebugOp(13, 0);
    Tics(80);
    ghn_settle(300);
    Check(GH_UiScreen() == UI_DEAD && GH_SaveExists(), "%s: dead under a beacon is not the end", how);
    Enter();
    ghn_settle(400);
    Check(gh_run.place == PLACE_SHIP && gh_run.moon == 2 && gh_run.falls == 1 && gh_run.perks == before && GH_MoonOffer(1) != n
          && GH_UiScreen() == UI_RADIO && strstr(GH_RadioText(), "cargo list") && !gh_run.over, "%s: he is aboard, one moon on, and somebody calls", how);
    n = HearAll();
    if (n > most) most = n;
    Reload();
    Check(!GH_RadioUnheard() && GH_UiScreen() == UI_SHIP, "%s: and that call comes only once", how);

    // All the way through.
    Start(MODE_REACH | MODE_LIVE, 31);
    seen = 1;
    for (i = 0; i < GH_GAME_MOONS - 1; i++)
    {
        AtShip();
        GH_NextFloor();
        Tics(6);
        GH_SceneSkip();
        ghn_settle(400);
        n = HearAll();
        if (n > most) most = n;
        if (BotShip() != 1) break;
        ghn_settle(200);
        twice += seen >> gh_run.look & 1;
        seen |= 1 << gh_run.look;
    }
    Check(i == GH_GAME_MOONS - 1 && !twice && seen == (1 << NUM_MOONS) - 1 && gh_run.moon == 6, "%s: six stops lead over all six other moons, none of them twice", how);
    for (i = n = 0; i < NUM_PK; i++) n += GH_HAS(i);
    Check(n == 6, "%s: with six things fitted (%d)", how, n);
    Check(most > 100 && most <= 235, "%s: the longest message is %d letters, five lines at most", how, most);
    Leave(3);
    KillAll();
    OntoBeacon();
    n = gh_run.lit && !GH_DoorClosed(gh_map.exitx, gh_map.exity + 4);
    StepTo(1, gh_map.exitx, gh_map.exity + 4, 1);
    ghn_settle(300);
    n &= gh_run.place == PLACE_EXIT;
    StepTo(1, 28, 14, 3);
    i = GH_SceneActive() && !gh_run.over;
    GH_SceneSkip();
    ghn_settle(200);
    Check(n && i && GH_UiScreen() == UI_WON && gh_run.over == 2 && !GH_SaveExists(), "%s: the seventh beacon burns, and from there he flies home", how);
}

// ---------------------------------------------------------------------------
// The deep vaults, and what lies below them

// The ring of a vault: with any one of its chambers shut, but for the first and the last,
// there is still a way to the hall.
static int TwoWays(void)
{
    int room, ok = 1, x, y;
    for (room = 1; room <= 6; room++)
    {
        static unsigned char was[GH_MAP_MAX][GH_MAP_MAX];
        int first = gh_map.c[8][gh_map.startx].room;
        if (room == first || room == gh_vault_last) continue;
        for (y = 0; y < gh_map.h; y++) for (x = 0; x < gh_map.w; x++)
        {
            was[y][x] = gh_map.c[y][x].solid;
            if (gh_map.c[y][x].room == room) gh_map.c[y][x].solid = 1;
        }
        WalkFloor(1 << DOOR_SEALED, 1);
        ok &= b_dist[gh_map.exity][gh_map.exitx] >= 0;
        for (y = 0; y < gh_map.h; y++) for (x = 0; x < gh_map.w; x++) gh_map.c[y][x].solid = was[y][x];
    }
    return ok;
}

// Can he see the top of what stands on the pad at ox, oy from there, and is it in front of him?
static int SeesPad(int x, int y, int facing, int ox, int oy)
{
    mobj_t *me = BP()->mo, *it;
    int seen;
    angle_t a;
    GH_Place(me, GH_CellCentreOf(x, 0), GH_CellCentreOf(y, 1));
    me->z = me->floorz;
    it = P_SpawnMobj(GH_CellCentreOf(28 + ox, 0), GH_CellCentreOf(13 + oy, 1), ONFLOORZ, MT_MISC31);
    a = R_PointToAngle2(me->x, me->y, it->x, it->y) - (facing << 30);
    seen = (a < ANG45 || a > (angle_t)-ANG45) && P_CheckSight(me, it);
    P_RemoveMobj(it);
    return seen;
}

// Where the ship stands that he leaves in, and only on the last moon the other one, too.
static void Off(const char *name)
{
    int x, y, last = GH_LastMoon(), ox = last ? EXIT_OX : 0, oy = last ? EXIT_OY : 0, n = 0, other = 0, steps;
    int sx = gh_map.startx, sy = gh_map.starty;
    Check(gh_run.place == PLACE_EXIT && BX() == sx && BY() == sy && Shootable() == 0 && Sound("way off", gh_run.seed) == 0, "%s: the stair behind it leads up to a ship, and nobody lives there", name);
    WalkFloor(0, 1);
    for (y = 0; y < gh_map.h; y++)
        for (x = 0; x < gh_map.w; x++)
        {
            n += gh_map.c[y][x].feat == (last ? FEAT_ON : FEAT_EXIT);
            other += gh_map.c[y][x].feat == FEAT_HOME;
        }
    steps = b_dist[gh_map.exity][gh_map.exitx];
    Check(n && !other == !last && steps > 8 && steps < 26 && (!last || (b_dist[13][28] > 8 && b_dist[13][28] < 40)), "%s: a short walk (%d cells, %d)", name, steps, last ? b_dist[13][28] : 0);
    Check(SeesPad(sx, sy, 3, ox, oy), "%s: it is what he sees first", name);
    if (last)
    {
        for (y = sy, n = 0; y > 17 + oy; y--)       // on his way there
            if (SeesPad(sx, y, 3, ox, oy) && SeesPad(sx, y, 3, 0, 0)) n++;
        Check(!SeesPad(sx, sy, 3, 0, 0) && n >= 4, "%s: and then, from %d steps of his way, both", name, n);
    }
    Around("way off", 5);
}

static void Vaults(void)
{
    int look, seed, i;
    extern int gh_cave_tries;
    for (look = 0; look < NUM_MOONS; look++)
    {
        const char *name = gh_moons[look].name;
        int bad = 0, badbelow = 0, ring = 1, one = 1, sealed = 1, tries = 0, lines = 0, differ = 0;
        unsigned int last = 0;
        OnMoon(look, look ? 1 : 0, 7);
        for (seed = 1; seed <= 100; seed++)
        {
            gh_run.seed = seed * 7331;
            gh_run.moon = look == MOON_NIGHT ? 6 : look ? 1 + seed % 5 : 0;
            gh_run.deaths = seed & 1;
            gh_run.shift = seed % 3;
            GH_FallLand();
            gh_run.shift = seed % 3;
            gh_run.place = PLACE_VAULT;
            GH_MakeFloor(MODE_REACH, 1, gh_run.seed);
            bad += Sound(name, seed);
            ring &= TwoWays();
            one &= Count(GH_KeeperOf(gh_run.look)) == 1;
            for (i = 0; i < 12; i++) if (Count(GH_RELICS + i)) one &= Count(GH_RELICS + i) == 1 && i == (gh_run.lone >> 4) - 1;
            WalkFloor(0, 1);
            sealed &= b_dist[gh_map.exity][gh_map.exitx] < 0;
            if (seed <= 12)
            {
                GH_BuildLumps();
                for (i = 0; i < 5; i++) if (GH_LumpCounts(i) > lines) lines = GH_LumpCounts(i);
                differ += GH_LumpsHash() != last;
                last = GH_LumpsHash();
                gh_run.shift++;
                GH_MakeFloor(MODE_REACH, 1, gh_run.seed);
                GH_BuildLumps();
                differ += GH_LumpsHash() != last;
            }
            if (look == MOON_NIGHT) continue;       // nothing lies below that one
            gh_run.place = PLACE_DEEP;
            GH_MakeFloor(MODE_REACH, 1, gh_run.seed);
            gh_map.ngates = 0;                  // nobody goes back
            badbelow += Sound("below", seed);
            if (gh_cave_tries > tries) tries = gh_cave_tries;
        }
        Check(bad == 0, "%s: 100 vaults can be finished, with all of it in reach and no traps", name);
        Check(ring, "%s: with two ways round, always", name);
        Check(one && sealed, "%s: one keeper, one relic, and no way past the slab", name);
        Check(differ == 24, "%s: after a death it is another one (%d of 24)", name, differ);
        Check(badbelow == 0 && tries < 80, "%s: 100 caves below can be finished, too (%d drawn at most)", name, tries);
        Check(lines < 32768, "%s: the tables stay in range (%d)", name, lines);
        for (seed = 1; seed <= 2; seed++)
        {
            OnMoon(look, look == MOON_NIGHT ? 6 : look ? 1 + seed : 0, seed * 555);
            Leave(3);
            Check(gh_run.place == PLACE_VAULT, "%s: the stairs lead down to the vault", name);
            Around("vault", 7);
            gh_run.lit = 1;
            Leave(look == MOON_NIGHT ? 1 : 2);
            Off(name);
            if (look == MOON_NIGHT) continue;
            Leave(0);
            Leave(1);
            Check(gh_run.place == PLACE_DEEP, "%s: and the way beside the beacon leads below", name);
            Around("below", 9);
        }
    }
}

static int Keepers(mobj_t *mo) { return GH_IsKeeper(mo->type) && mo->health > 0; }
static int Hunters(mobj_t *mo) { return mo->type == MT_HUNT && mo->health > 0; }
static int BootPrints(mobj_t *mo) { return mo->type == MT_PRINT; }
static int Wearers(mobj_t *mo) { return mo->gh.wears && (mo->flags & MF_COUNTKILL) && mo->health > 0; }
static mobj_t *Find(int (*which)(mobj_t *))
{
    thinker_t *th;
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
        if (th->function.acp1 == (actionf_p1)P_MobjThinker && which((mobj_t *)th))
            return (mobj_t *)th;
    return NULL;
}

// Struck down, and through the fall to whatever comes after it.
static void Die(mobj_t *by)
{
    int i;
    BP()->armorpoints = 0;
    P_DamageMobj(BP()->mo, by, by, 999);
    if (BP()->health > 0) P_DamageMobj(BP()->mo, NULL, NULL, 5000);
    for (i = 0; i < 200 && GH_UiScreen() != UI_DEAD; i++) ghn_tic();
    ghn_settle(300);
}

static void Take(mobj_t *relic)
{
    GH_RelicTouch(relic);
    P_RemoveMobj(relic);
}

static void Falls(int live)
{
    const char *how = live ? "fall" : "fall, in turns";
    unsigned int was, h;
    int i, n, x, y, had, shut, open;
    mobj_t *mo;

    if (live)
    {
        // Settings, Test levels: at the bottom of the stairs, with the gear for it.
        GH_SaveDelete();
        GH_UiOpen(UI_TESTS);
        gamestate = GS_DEMOSCREEN;
        ghn_settle(100);
        while (GH_UiSelection() < 4) ghn_press(0xaf);
        ghn_press(13);
        ghn_settle(300);
        Check(gh_run.place == PLACE_VAULT && gh_run.moon == 1 && gh_run.level == 8 && GH_ArmsCarried() == 2 && Things(Keepers) == 1 && GH_UiScreen() == UI_NONE && GH_SaveExists(), "%s: the test row begins in a vault, with the gear for it", how);
        gh_run.maxhp = BP()->health = BP()->mo->health = 9999;
        was = GH_WorldHash();
        GH_SaveNow();
        Reload();
        Check(gh_run.place == PLACE_VAULT && was == GH_WorldHash(), "%s: and is saved like any other", how);
        KillAll();
        Leave(0);
        Check(gh_run.place == PLACE_SURFACE && BX() == gh_map.gates[3].ax, "%s: up the stairs there is its moon", how);
    }

    // The keeper, the slab, and up to the ship.
    OnMoon(MOON_PALE, 1, 9);
    gh_run.mode = MODE_REACH | live;
    Leave(3);
    shut = GH_DoorClosed(22, 43);
    mo = Find(Keepers);
    KillAll();
    mo = GH_SpawnFoe(22, 36, MT_KEEP, 0);
    P_DamageMobj(mo, BP()->mo, BP()->mo, 10000);
    Wait(4);
    open = !GH_DoorClosed(22, 43);
    Check(shut && open && gh_run.wake == WAKE_VAULT, "%s: the slab before the beacon goes up when the keeper falls", how);
    n = GH_DoorClosed(22, 52) && GH_DoorClosed(28, 48) && !gh_run.lit;
    if (live) OntoBeacon(); else { Go(22, 47); GH_DebugOp(15, 1); PressN("w"); }
    Check(n && gh_run.lit && !GH_DoorClosed(22, 52) && !GH_DoorClosed(28, 48), "%s: he lights it, and that opens the ways on", how);
    StepTo(live, 22, 52, 1); ghn_settle(300);
    n = gh_run.place == PLACE_EXIT;
    StepTo(live, 28, 14, 3);
    Tics(6);
    n &= GH_SceneActive() && gh_run.place == PLACE_EXIT;
    GH_SceneSkip();
    ghn_settle(400);
    Check(n && gh_run.place == PLACE_SHIP && gh_run.moon == 2, "%s: from up there the ship is seen leaving, and he is aboard", how);

    // Marks: one for every relic, and the hunter at three.
    OnMoon(MOON_FEN, 2, 21);
    gh_run.mode = MODE_REACH | live;
    n = GH_MoonTough();
    mo = Find(Relic);
    Check(mo && mo->info->doomednum == GH_RELICS + (gh_run.lone & 15) - 1, "%s: a relic stands alone on the surface", how);
    Take(mo);
    Check(gh_run.marks == 1 && GH_MoonTough() > n && Things(Relic) == 0, "%s: taking it marks him, and all of them are tougher", how);
    Leave(3);
    mo = Find(Relic);
    Check(mo && mo->info->doomednum == GH_RELICS + (gh_run.lone >> 4) - 1, "%s: another one in the vault", how);
    Take(mo);
    Check(gh_run.marks == 2 && GH_DoorClosed(22, 43) && Things(Hunters) == 0, "%s: a second mark, and the slab stays shut", how);
    gh_run.marks = 3; gh_run.hunt = 2;
    BP()->health = BP()->mo->health = gh_run.maxhp = 5000;
    KillAll();
    for (i = 0; i < 3; i++) GH_EndTurn();
    mo = Find(Hunters);
    Check(mo && mo->target == BP()->mo, "%s: with three the hunter comes", how);
    if (mo) P_DamageMobj(mo, BP()->mo, BP()->mo, 10000);
    Check(Things(Hunters) == 0 && gh_run.hunt > 20, "%s: beaten, it takes its time to come again", how);
    gh_run.hunt = 1; GH_EndTurn();
    n = Things(Hunters);
    Leave(0);
    Leave(3);
    Check(n == 1 && Things(Hunters) == 0 && gh_run.hunt > 0, "%s: and it doesn't wait in a place he has left", how);

    // Dead on the surface: the newest relic is gone, what killed him has it, and it can be won back.
    OnMoon(MOON_CINDER, 2, 33);
    gh_run.mode = MODE_REACH | live;
    gh_run.rack[0] = 1; gh_run.when[0] = 1; gh_run.found = 1; GH_RelicWear(0, 1);
    Take(Find(Relic));
    had = (gh_run.lone & 15) - 1;
    x = gh_run.rack[had];
    Go(gh_map.gates[0].ax, gh_map.gates[0].ay);
    h = GH_LumpsHash();
    { int fx = BX(), fy = BY(); (void)fx; (void)fy; }
    mo = Close(3, 0, MT_GIMP, 40);
    Die(mo);
    Check(GH_UiScreen() == UI_DEAD && BP()->health == gh_run.maxhp && !gh_run.over && gh_run.place == PLACE_SURFACE && GH_LumpsHash() == h, "%s: dead on a moon is not the end", how);
    Check(BX() == gh_map.startx && abs(BY() - gh_map.starty) < 3, "%s: he goes on from the pad", how);
    Check(gh_run.taken == had + 1 && !gh_run.rack[had] && gh_run.thief == MT_GIMP && gh_run.rack[0] == 1 && gh_run.relic[0] == 1, "%s: without the relic he found last", how);
    Check(Things(BootPrints) > 20 && Things(BootPrints) < 70, "%s: boot prints lead on (%d)", how, Things(BootPrints));
    Check(GH_SaveExists() && GH_FellLine(0), "%s: and that is saved", how);
    Enter();
    Check(GH_UiScreen() == UI_NONE && GH_GridActive(), "%s: on he goes", how);
    GH_SaveNow();
    was = GH_WorldHash();
    Reload();
    Check(GH_WorldHash() == was && gh_run.taken == had + 1, "%s: a saved run knows what is owed", how);
    Leave(3);
    mo = Find(Wearers);
    Check(mo && mo->type == MT_GIMP && mo->health >= 80 && gh_map.c[GH_CellOf(mo->y, 1)][GH_CellOf(mo->x, 0)].room == gh_vault_last, "%s: whoever killed him waits before the hall, tougher than its kind", how);
    // Again, before it is won back: nothing more is lost, and the vault is another one.
    h = GH_LumpsHash();
    Die(NULL);
    Enter();
    Check(gh_run.taken == had + 1 && gh_run.rack[0] == 1 && BX() == gh_map.gates[3].ax && gh_run.shift == 2, "%s: dead again he loses no more, and goes on from the stairs", how);
    Leave(3);
    Check(GH_LumpsHash() != h && Things(Keepers) == 1 && Things(Wearers) == 1, "%s: the vault has moved its rooms, and it still waits there", how);
    mo = Find(Wearers);
    n = gh_run.marks;
    BP()->health = BP()->mo->health = 500;
    if (mo) P_DamageMobj(mo, BP()->mo, BP()->mo, 10000);
    Tics(30); ghn_settle(300);
    { thinker_t *th; mobj_t *his = NULL; for (th = thinkercap.next; th != &thinkercap; th = th->next) if (th->function.acp1 == (actionf_p1)P_MobjThinker && Relic((mobj_t *)th) && ((mobj_t *)th)->gh.wears) his = (mobj_t *)th;
      Check(his != NULL, "%s: beaten, it lets go of it", how); if (his) Take(his); }
    Check(gh_run.rack[had] == x && !gh_run.taken && gh_run.marks == n && GH_DoorClosed(22, 43) && gh_run.relic[had / 3] == had % 3 + 1, "%s: won back it is as it was, and marks nobody", how);

    // Left without it: gone.
    OnMoon(MOON_SALT, 3, 34);
    gh_run.mode = MODE_REACH | live;
    gh_run.rack[4] = 2; gh_run.when[4] = 1; gh_run.found = 1;
    Die(NULL);
    Enter();
    GH_LeaveMoon();
    ghn_settle(300);
    Check(!gh_run.taken && gh_run.lost[4] == 2 && !gh_run.rack[4] && !gh_run.marks, "%s: what he leaves behind is gone for good", how);

    // Dead in the cave: another cave. Through it, the hatch.
    OnMoon(MOON_SCRAP, 2, 35);
    gh_run.mode = MODE_REACH | live;
    Leave(0);
    h = GH_LumpsHash();
    Die(NULL);
    Enter();
    Leave(0);
    n = GH_LumpsHash() != h && Things(Relic) == 3;
    Take(Find(Relic));
    Die(NULL);
    Enter();
    Leave(0);
    Check(n && Things(Relic) == 0 && !GH_DoorClosed(27, 42), "%s: a cave he wasn't through is another one after a death, and its relics come only once", how);
    Leave(1);
    Die(NULL);
    Check(abs(BX() - gh_map.gates[1].ax) + abs(BY() - gh_map.gates[1].ay) < 3, "%s: from the hatch on he goes on from there", how);
    Enter();
    OnMoon(MOON_OCHRE, 0, 36);
    gh_run.mode = MODE_REACH | live;
    Leave(0);
    x = gh_map.exitx;
    Die(NULL);
    Enter();
    Leave(0);
    Check(!gh_run.over && gh_map.exitx == 43 - x, "%s: the first moon keeps to it too, and its cave turns round", how);

    // Below: everything from this moon, and still the ship comes.
    OnMoon(MOON_SCRAP, 2, 37);
    gh_run.mode = MODE_REACH | live;
    gh_run.rack[0] = 1; GH_RelicWear(0, 1);
    BP()->ammo[am_clip] = 33;
    GH_FallNote();
    n = gh_run.aim = 9;
    BP()->ammo[am_clip] = 99; BP()->weaponowned[wp_skull] = true; gh_run.bag[IT_MEDKIT] = 7;
    Take(Find(Relic));
    Leave(3);
    Leave(1);
    Check(gh_run.place == PLACE_DEEP && Things(Relic) == 3 && gh_run.taken == 0, "%s: below there are three more", how);
    had = GH_RelicOffered(0);
    mo = Find(Relic);
    KillAll();
    Take(mo);
    Wait(4);
    Check(!GH_DoorClosed(27, 42) && gh_run.marks == 2, "%s: and one of them opens the way to its beacon", how);
    y = gh_run.falls;
    Die(NULL);
    for (i = n = 0; i < 12; i++) n += gh_run.rack[i] != 0;
    Check(gh_run.place == PLACE_SHIP && gh_run.moon == 3 && n == 1 && gh_run.rack[0] && gh_run.relic[0] == 1, "%s: dead down there, all relics of this moon are gone", how);
    Check(BP()->ammo[am_clip] == 33 && !BP()->weaponowned[wp_skull] && !gh_run.bag[IT_MEDKIT] && gh_run.aim == 9 && gh_run.falls == y + 1, "%s: and what else it gave him, but not what he learned", how);
    Check(GH_UiScreen() == UI_DEAD && GH_FellLine(0), "%s: he is told", how);
    Enter();
    ghn_settle(200);
    Check(GH_UiScreen() == UI_RADIO && GH_Aboard(), "%s: and is aboard, with a call waiting", how);
}

// The last moon and what comes after it.
static unsigned int Picture(void) { unsigned int h = 2166136261u; int i; for (i = 0; i < 320 * GH_ScreenRows(); i++) h = (h ^ I_VideoBuffer[i]) * 16777619u; return h; }
static int Quakes(mobj_t *mo) { return mo->type == MT_QUAKE; }
static int Flee(int live, int way);

static void LastMoon(int live)
{
    static int ground[GH_MAP_MAX * GH_MAP_MAX];
    char how[64];
    int i, n, x, was;
    unsigned int h;
    mobj_t *mo;
    snprintf(how, sizeof(how), "last moon%s", live ? "" : " in turns");

    Start(MODE_REACH | live, 51);
    gh_run.moon = 6; gh_run.deaths = 2;
    gh_run.lost[DAWN_RELIC] = gh_run.lost[9] = 1; gh_run.lost[4] = 2;
    gh_run.rack[0] = 1; GH_RelicWear(0, 1);
    GH_LandOn(MOON_NIGHT);
    Tics(4); GH_SceneSkip(); ghn_settle(200);
    BP()->weaponowned[wp_pistol] = false; BP()->weaponowned[wp_crossbow] = BP()->weaponowned[wp_eye] = true; BP()->readyweapon = wp_crossbow;
    gh_run.level = 12; gh_run.lore = 9;
    for (n = i = 0; i < gh_map.w * gh_map.h; i++) n += ground[0] && ground[i] != gh_map.c[i / gh_map.w][i % gh_map.w].floor + 1000;
    for (i = 0; i < gh_map.w * gh_map.h; i++) ground[i] = gh_map.c[i / gh_map.w][i % gh_map.w].floor + 1000;
    Check(n <= 2 && BX() == 28 && Things(Keepers) == 0, "%s: the ground is the same in every game", how);
    KillAll();
    StepTo(live, 28, 14, 3); ghn_settle(100);
    Check(!GH_SceneActive() && !gh_run.over && !gh_run.cycle && GH_UiScreen() == UI_NONE, "%s: the ship goes nowhere yet", how);
    Leave(3);

    // Its keeper: the one that met him first.
    mo = Find(Keepers);
    Check(mo && mo->type == MT_KEEP && mo->health >= mobjinfo[MT_KEEP].spawnhealth * (live ? GH_LAST_HEALTH : 100) / 100 && GH_SizeOf(mo) > FRACUNIT && GH_DoorClosed(22, 43), "%s: one it has met before waits in the hall", how);
    if (live && mo)
    {
        int rings[2], k;
        BP()->health = BP()->mo->health = gh_run.maxhp = 5000;
        KillAll();
        mo = GH_SpawnFoe(22, 34, MT_KEEP, 0);
        mo->gh.full = mo->health; mo->target = BP()->mo;
        Go(22, 31);
        for (k = 0; k < 2; k++)
        {
            if (k) mo->health = mo->gh.full / 2;
            mo->gh.called = 2;
            GH_KeeperSlam(mo);
            rings[k] = Things(Quakes);
            Tics(40); GH_LiveStick(20, 0, 0, 1); Tics(70); GH_LiveStick(0, 0, 0, 0); Tics(3);
            Go(22, 31);
        }
        Check(rings[0] == 3 && rings[1] >= rings[0] + 6, "%s: hurt, it sends fire out all round it (%d, %d)", how, rings[0], rings[1]);
        P_DamageMobj(mo, BP()->mo, BP()->mo, 100000);
    }
    KillAll();
    if (mo && !live) P_DamageMobj(GH_SpawnFoe(22, 36, MT_KEEP, 0), BP()->mo, BP()->mo, 100000);
    Wait(4); if (live) Tics(60); ghn_settle(300);
    Check(!GH_DoorClosed(22, 43), "%s: and when it falls, the slab goes up", how);
    Check(GH_DoorClosed(22, 52) && !gh_run.lit, "%s: the beacon is dark, the way up is shut", how);
    if (live) OntoBeacon(); else { Go(22, 47); GH_DebugOp(15, 1); PressN("w"); }
    Check(gh_run.lit && !GH_DoorClosed(22, 52), "%s: he lights it, and that opens", how);
    GH_SaveNow(); h = GH_WorldHash(); Reload();
    Check(GH_WorldHash() == h && gh_run.lit && !GH_DoorClosed(22, 52), "%s: so it stays", how);
    StepTo(live, 22, 52, 1); ghn_settle(300);
    Check(gh_run.place == PLACE_EXIT && BX() == gh_map.startx && Shootable() == 0, "%s: up there the ships are, and nothing else", how);
    GH_SaveNow(); h = GH_WorldHash(); Reload();
    Check(GH_WorldHash() == h && gh_run.place == PLACE_EXIT, "%s: that is saved too", how);

    // On, with the one ahead.
    StepTo(live, 28 + EXIT_OX, 14 + EXIT_OY, 3);
    n = GH_UiScreen() == UI_AGAIN && !GH_SceneActive();
    ghn_press('s'); ghn_press(13); ghn_settle(50);          // not yet
    n &= GH_UiScreen() == UI_NONE;
    if (live) { GH_LiveStick(0, 0, 0, 1); Tics(10); GH_LiveStick(0, 0, 0, 0); } else PressN("z");
    Check(n && GH_UiScreen() == UI_NONE && !GH_SceneActive() && !gh_run.cycle, "%s: it asks first, and once", how);
    StepTo(live, 28 + EXIT_OX, 15 + EXIT_OY, 3); ghn_settle(50);
    StepTo(live, 28 + EXIT_OX, 14 + EXIT_OY, 3);
    Check(GH_UiScreen() == UI_AGAIN, "%s: and again when he comes back to it", how);
    ghn_key(1, 13); ghn_tic(); ghn_key(0, 13); ghn_tic();
    n = GH_SceneActive() && !gh_run.cycle;
    for (i = 0; i < 900 && !gh_run.cycle; i++) ghn_tic();
    Tics(6); GH_SceneSkip(); ghn_settle(300);
    Check(n && gh_run.cycle == 1 && gh_run.moon == 0 && gh_run.place == PLACE_SURFACE && !gh_run.lit && !gh_run.over, "%s: it leads on to the first moon", how);
    Check(GH_Dawn() && BP()->weaponowned[wp_crossbow] && BP()->weaponowned[wp_eye] && gh_run.relic[0] == 1 && Things(Keepers) == 1, "%s: where he lands with all he has (%d %d %d)", how, BP()->weaponowned[wp_crossbow], gh_run.relic[0], Things(Keepers));
    GH_SaveNow(); h = GH_WorldHash(); Reload();
    Check(GH_WorldHash() == h && GH_Dawn(), "%s: and it saves", how);
    was = gh_run.lost[4];
    n = Flee(live, 0); ghn_press(13); ghn_settle(300);
    x = 0; for (i = 0; i < 12; i++) x += gh_run.rack[i] != 0;
    Check(n < 10000 && gh_run.cycle == 1 && gh_run.level == 12 && gh_run.lore >= 9 && x == 0 && BP()->weaponowned[wp_pistol] && !BP()->weaponowned[wp_crossbow] && !BP()->weaponowned[wp_eye] && !gh_run.deaths && !was, "%s: and loses it, as in every game, but not what he learned", how);
    GH_SaveNow(); h = GH_WorldHash(); Reload();
    Check(GH_WorldHash() == h && gh_run.cycle == 1, "%s: that saves as well", how);

    // Home. Once to the end of it, and once in a hurry.
    for (x = 0; x < 2; x++)
    {
        int gone = 0;
        Start(MODE_REACH | live, 51);
        gh_run.moon = 6; GH_LandOn(MOON_NIGHT); Tics(4); GH_SceneSkip(); ghn_settle(200);
        AtShip();
        StepTo(live, 28, 14, 3);
        n = GH_SceneActive() && !gh_run.over;
        for (i = 0; i < 30; i++) ghn_tic();
        for (i = 0; i < 3 && x; i++) { ghn_key(1, 13); ghn_tic(); ghn_key(0, 13); ghn_tic(); n &= GH_SceneActive(); }      // not past the last of it
        for (i = 0; i < 1000 && !gh_run.over; i++)
        {
            if (x && i == 90) ghn_key(1, 13);
            if (x && i == 91) ghn_key(0, 13);
            ghn_tic();
            gone += GH_SceneActive();
        }
        ghn_settle(50);
        Check(n && gone > 60 && gh_run.over == 2 && GH_UiScreen() == UI_WON && !GH_SceneActive() && !GH_SaveExists() && (x ? i < 110 : i > 400), "%s: that one flies home, and the game is over%s", how, x ? ", in a hurry too" : "");
        h = Picture(); Tics(30); ghn_settle(50);
        Check(h == Picture(), "%s: its last picture stays", how);
        ghn_press(13); ghn_settle(300);
        Check(gh_run.cycle == 0 && gh_run.deaths == 0 && gh_run.level == 1, "%s: and the next one begins at the beginning", how);
        GH_SceneSkip(); ghn_settle(200);
    }
}

// ---------------------------------------------------------------------------
// How every game begins

static int Lying(mobj_t *mo) { return mo->type == MT_LYING; }
static int Finds(mobj_t *mo) { return (mo->flags & MF_SPECIAL) != 0; }

// Run from it: 0 stand, 1 to 8 in one direction, 9 round it, 10 away from it. How long it took.
static int Flee(int live, int way)
{
    int n;
    for (n = 0; n < 400 && gh_run.dawn == DAWN_ON; n++)
    {
        mobj_t *mo = Find(Keepers), *me = BP()->mo;
        angle_t to = mo ? R_PointToAngle2(me->x, me->y, mo->x, mo->y) : 0;
        if (live)
        {
            if (way && BP()->health > 0) me->angle = way < 9 ? (angle_t)(way - 1) * ANG45 : way == 9 ? to + ANG90 : to + ANG180;
            GH_LiveStick(way ? 50 : 0, 0, 0, 1);
            Tics(7);
        }
        else if (BP()->health > 0 && GH_UiScreen() == UI_NONE)
        {
            GH_DebugOp(15, way < 9 ? way & 3 : ((to >> 30) + (way == 9 ? 1 : 2)) & 3);
            int t = gh_run.turns;
            PressN(way ? "w" : "z");
            if (gh_run.turns == t && gh_run.dawn == DAWN_ON) PressN("z");      // up against a rock
        }
        else ghn_settle(300);
    }
    GH_LiveStick(0, 0, 0, 0);
    ghn_settle(300);
    return gh_run.dawn == DAWN_WOKEN ? n : 10000;
}

static void Dawn(int live)
{
    const char *how = live ? "beginning" : "beginning, in turns";
    int way, i, n, longest = 0, prints = 0, again = 0;
    unsigned int h;
    mobj_t *mo;
    GH_UiOpen(UI_NONE);
    GH_BeginGame(MODE_REACH | live, 61);
    ghn_settle(300); GH_SceneSkip(); ghn_settle(300);
    Check(GH_Dawn() && Things(Keepers) == 1 && Shootable() == 1 && Things(Finds) == 0 && Things(Lying) == 0 && gh_run.relic[RL_STRIKE] == EL_FROST && BP()->health == 80, "%s: a relic, one keeper, and nothing else", how);
    Go(gh_map.gates[0].x, gh_map.gates[0].y); GH_CheckExit(); ghn_settle(50);
    Check(gh_run.place == PLACE_SURFACE, "%s: no way leads out of it", how);
    Go(28, 15);
    if (live) { GH_LiveStick(20, 0, 0, 1); Tics(40); GH_LiveStick(0, 0, 0, 0); Tics(2); } else PressN("ww");
    mo = Find(Keepers);
    for (i = 0; i < 40; i++) { P_DamageMobj(mo, BP()->mo, BP()->mo, 900); if (i % 4 == 3) GH_DawnTic(); }
    Check(mo->target == BP()->mo && Things(Keepers) == 1, "%s: it comes, and can't be beaten", how);
    GH_SaveNow(); h = GH_WorldHash(); Reload();
    Check(GH_WorldHash() == h && GH_Dawn() && Things(Keepers) == 1, "%s: a saved run comes back to it", how);
    for (way = 0; way <= 10; way++)
    {
        GH_UiOpen(UI_NONE);
        GH_BeginGame(MODE_REACH | live, 70 + way);
        ghn_settle(300); GH_SceneSkip(); ghn_settle(300);
        n = Flee(live, way);
        if (n > longest) longest = n;
        prints += Things(BootPrints) > 20;
        ghn_key(1, 13); ghn_tic(); ghn_key(0, 13); ghn_tic(); ghn_tic();
        again += GH_SceneActive() && !GH_Dawn();
        GH_SceneSkip(); ghn_settle(300);
    }
    Check(again == 11, "%s: and then he lands once more (%d of 11)", how, again);
    Check(longest < 10000, "%s: whatever he does, he falls (after %d %s at most)", how, live ? longest / 5 : longest, live ? "seconds" : "turns");
    Check(prints == 11, "%s: and boot prints lead on (%d of 11)", how, prints);
    Check(gh_run.dawn == DAWN_WOKEN && BX() == gh_map.startx && BY() == gh_map.starty && !gh_run.deaths && !gh_run.falls && !gh_run.shift && gh_run.level == 1 && gh_run.lore == 3 && gh_run.tough == 3 && gh_run.turns <= 1 && !gh_run.relic[RL_STRIKE] && !gh_run.rack[DAWN_RELIC] && gh_run.lost[DAWN_RELIC] == 1 && BP()->ammo[am_clip] == (live ? 80 : 40),
          "%s: then the game begins, as if new, without the relic", how);
    Check(Shootable() > 20 && Things(Finds) > 20 && Things(Lying) == 0 && Things(Keepers) == 0, "%s: with all that lives and lies there", how);
    GH_SaveNow(); h = GH_WorldHash(); Reload();
    Check(GH_WorldHash() == h && gh_run.dawn == DAWN_WOKEN, "%s: and saved like any other", how);
    Die(NULL);
    Check(gh_run.deaths == 1 && gh_run.dawn == DAWN_PAST && GH_FellLine(0) && !strstr(GH_FellLine(0), "star"), "%s: the next fall is his own", how);
    Enter();
}

// Settings, Test levels: the two rows that begin there.
static void LastRows(void)
{
    int row, n;
    for (row = 0; row < 2; row++)
    {
        GH_SaveDelete();
        GH_UiOpen(UI_TESTS);
        gamestate = GS_DEMOSCREEN;
        ghn_settle(100);
        while (GH_UiSelection() < 5 + row) ghn_press(0xaf);
        ghn_press(13);
        Tics(6); GH_SceneSkip();
        ghn_settle(300);
        for (n = 0; n < 12 && !gh_run.lost[n]; n++) {}
        Check(gh_run.place == (row ? PLACE_EXIT : PLACE_SURFACE) && gh_run.moon == 6 && gh_run.look == MOON_NIGHT && gh_run.level == 18 && GH_ArmsCarried() == 2 && BP()->health == gh_run.maxhp && GH_UiScreen() == UI_NONE && gh_run.deaths > 0 && gh_run.lost[DAWN_RELIC] && n < 12,
              "last moon: test row %d begins there, with the gear for it", row + 1);
        GH_SaveNow(); n = GH_WorldHash(); Reload();
        Check((int)GH_WorldHash() == n && gh_run.level == 18, "last moon: and is saved like any other");
    }
}

int main(int argc, char **argv)
{
    const char *g = argc > 2 ? argv[2] : "";
    if (!strcmp(g, "small") || !strcmp(g, "opensmall")) gh_small = 1;
    ghn_seed = 100;
    ghn_start(argv[1]);
    ghn_settle(100);
    if (!*g || !strcmp(g, "rules")) Rules();
    if (!*g || !strcmp(g, "save")) Saves();
    if (!*g || !strcmp(g, "look")) Look();
    if (!*g || !strcmp(g, "arms")) Arms();
    if (!*g || !strcmp(g, "heights")) Heights();
    if (!*g || !strcmp(g, "cave")) Cave();
    if (!*g || !strcmp(g, "builds")) Builds();
    if (!*g || !strcmp(g, "live")) Live();
    if (!*g || !strcmp(g, "scene")) { Scene(MODE_LIVE); Scene(0); gh_small = 1; GH_SetSmall(1); Scene(MODE_LIVE); GH_SetSmall(0); }
    if (!*g || !strcmp(g, "livewalk")) LiveWalk();
    if (!*g || !strcmp(g, "ship")) { Ship(); gh_small = 1; GH_SetSmall(1); Ship(); GH_SetSmall(0); }
    if (!*g || !strcmp(g, "vault")) Vaults();
    if (!*g || !strcmp(g, "fall")) { Falls(MODE_LIVE); Falls(0); }
    if (!*g || !strcmp(g, "dawn")) { Dawn(MODE_LIVE); Dawn(0); }
    if (!*g || !strcmp(g, "last")) { LastRows(); LastMoon(MODE_LIVE); }
    if (!*g || !strcmp(g, "lastturns")) { LastMoon(0); }
    if (!strncmp(g, "moon", 4)) Moon(atoi(g + 4));      // moon1 to moon6
    if (!*g || !strcmp(g, "monsters")) Monsters();
    if (!*g || !strcmp(g, "levels") || !strcmp(g, "small")) Levels();
    if (!*g || !strcmp(g, "floors")) { Floors(); Descent(); }
    if (!*g || !strncmp(g, "open", 4)) Open();
    if (!*g || !strncmp(g, "views", 5))
    {
        // views, views2: twelve seeds each. views FROM TO: your own range, every cell.
        int from = argc > 4 ? atoi(argv[3]) : !strcmp(g, "views2") ? 13 : 1;
        if (argc > 4) s_step = 1;
        Views(from, argc > 4 ? atoi(argv[4]) : from + 11);
    }
    printf("%d ok, %d failed\n", s_ok, s_fail);
    return s_fail != 0;
}
