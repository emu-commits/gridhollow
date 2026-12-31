// Let the bot play whole runs and report how they went.
// Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
//   play gridhollow.wad mode(0|1|2, +16 at full speed) firstseed runs [verbose] [relic 1-3, +10: straight to the cave, +20: and down every moon's, and every relic there is; +30: and on down past the beacon] [moons]
//   moons: how many to light in Ochre Wake before it counts as won (1: until the ship leaves the first)
#include <stdio.h>
#include "bot.c.inc"
#include "gh_dawn.h"
extern boolean nodrawers;
int main(int argc, char **argv)
{
    int mode = atoi(argv[2]), seed = atoi(argv[3]), runs = atoi(argv[4]), i, bad = 0, wins = 0, moons;
    int died[10] = { 0 }, falls[10] = { 0 }, whole = 0, dawns = 0, by[4] = { 0 };
    long turns = 0;
    bot_verbose = argc > 5 ? atoi(argv[5]) : 0;
    moons = argc > 7 ? atoi(argv[7]) : 1;
    if (argc > 6) { bot_relic = atoi(argv[6]) % 10; bot_direct = atoi(argv[6]) >= 10; bot_caves = bot_lone = atoi(argv[6]) >= 20; bot_deep = atoi(argv[6]) >= 30; bot_direct = bot_direct && !bot_caves; }
    bot_on = getenv("PLAY_ON") ? atoi(getenv("PLAY_ON")) : 0;     // goes on from the last beacon so many times before it flies home
    ghn_start(argv[1]);
    nodrawers = true; // rules only, about ten times faster
    ghn_settle(100);
    for (i = 0; i < runs; i++)
    {
        int r = 1, moon, was, lives = 0, idle = 0;
        GH_UiOpen(UI_NONE);
        GH_BeginGame(mode, seed + i);
        ghn_settle(300);
        GH_SceneSkip();
        ghn_settle(300);
        while (r == 1 && !gh_run.over && gh_run.moon < moons)
        {
            if (GH_Aboard())
            {
                r = BotShip();
                if (bot_verbose) printf("seed %d aboard after %d: landed %d on %d\n", seed + i, gh_run.moon, r, gh_run.look);
                continue;
            }
            // PLAY_WEAR=8: only the rows in this mask are worn (1 strike, 2 kill, 4 hit, 8 move).
            if (getenv("PLAY_WEAR"))
            {
                int k;
                for (k = 0; k < NUM_RL; k++) if (!(atoi(getenv("PLAY_WEAR")) >> k & 1)) GH_RelicWear(k, EL_NONE);
            }
            moon = gh_run.moon;             // leaving one adds to it
            was = gh_run.turns;
            r = GH_Live() ? LiveFloor(35 * 60 * 25) : BotFloor(4000);
            idle = gh_run.turns - was < 3 ? idle + 1 : 0;
            if (idle > 30) r = -2;          // in and out of the same hole
            if (r == -1 && gh_run.dawn == DAWN_WOKEN)
            {
                // The fall that every game begins with.
                if (bot_verbose) printf("seed %d: fell at once\n", seed + i);
                dawns++;
                b_hurt = b_khurt = b_ktics = 0;
                r = BotWake() ? 1 : -2;
                continue;
            }
            if (r == -1 && !gh_run.over)
            {
                // On a moon it wakes again, up to a dozen times.
                if (bot_verbose) printf("seed %d moon %d: fell to the %s, %s; took %d\n", seed + i, moon, gh_run.killer, gh_run.fell == FELL_OPEN ? "above" : gh_run.fell == FELL_UNDER ? "under it" : "below", gh_run.stole);
                by[gh_run.fell & 3]++;
                falls[moon + 1]++;
                if (++lives < 40 && BotWake()) r = 1;
            }
            if (bot_verbose)
            {
                int k;
                printf("seed %d.%d moon %d floor %d: result %d, level %d, hp %d/%d, %d kills, %d turns (%d here); might %d aim %d lore %d tough %d; relics", seed + i, gh_run.cycle,
                    moon, gh_run.depth, r, gh_run.level, BP()->health, gh_run.maxhp, gh_run.kills, gh_run.turns, gh_run.turns - was, gh_run.might, gh_run.aim, gh_run.lore, gh_run.tough);
                for (k = 0; k < NUM_RL; k++) if (gh_run.relic[k]) printf(" %s%s", GH_RelicName(k, gh_run.relic[k]), gh_run.rank[k] ? "+" : "");
                printf("; weapons");
                for (k = 1; k < NUMWEAPONS; k++) if (BP()->weaponowned[k]) printf(" %s", GH_WeaponName(k));
                printf("; ammo %d %d %d %d %d %d; keeper %d for %d s; hurt %d\n", BP()->ammo[0], BP()->ammo[1], BP()->ammo[2], BP()->ammo[3], BP()->ammo[4], BP()->ammo[5], b_khurt, b_ktics / 35, b_hurt);
                b_hurt = b_khurt = b_ktics = 0;
            }
        }
        if (bot_verbose)
        {
            int k, t;
            for (k = GH_LogCount() - 1; k >= 0; k--)
            {
                const char *l = GH_LogLine(k, &t);
                printf("   %4d %s\n", t, l);
            }
        }
        if (r != 1 && r != -1 && bot_verbose)
        {
            int x, y, t;
            printf("ended at %d,%d on moon %d place %d, exit %d,%d; floor heights, r: rail, #: solid\n", BX(), BY(), gh_run.look, gh_run.place, gh_map.exitx, gh_map.exity);
            for (t = 0; t < gh_map.ngates; t++)
                printf("   gate %d at %d,%d to place %d gate %d, comes out at %d,%d\n", t, gh_map.gates[t].x, gh_map.gates[t].y, gh_map.gates[t].place, gh_map.gates[t].gate, gh_map.gates[t].ax, gh_map.gates[t].ay);
            for (thinker_t *th = thinkercap.next; th != &thinkercap; th = th->next)
            {
                mobj_t *mo = (mobj_t *)th;
                if (th->function.acp1 == (actionf_p1)P_MobjThinker && P_AproxDistance(mo->x - BP()->mo->x, mo->y - BP()->mo->y) < 160 * FRACUNIT)
                    printf("   type %d (thing %d) at %d,%d z %d flags %x health %d\n", mo->type, mo->info->doomednum, mo->x >> 16, mo->y >> 16, mo->z >> 16, mo->flags, mo->health);
            }
            for (y = BY() + 5; y >= BY() - 5; y--)
            {
                for (x = BX() - 6; x <= BX() + 6; x++)
                    if (x >= 0 && y >= 0 && x < gh_map.w && y < gh_map.h)
                        printf(gh_map.c[y][x].solid ? "    #  " : "%4d%c%2d", gh_map.c[y][x].floor, gh_map.c[y][x].rail ? 'r' : BSolid(x, y) ? 'o' : gh_map.c[y][x].feat ? '~' : ' ', b_dist[y][x] % 100);
                printf("\n");
            }
        }
        if (bot_verbose) printf("seed %d saw: camps %d told %d after %d falls\n", seed + i, gh_run.camp, gh_run.told, lives);
        turns += gh_run.turns;
        if (r == -1 && bot_verbose) printf("KILLED on %d by %s, potions bag %d %d\n", gh_run.depth, gh_run.killer, gh_run.bag[IT_STIM], gh_run.bag[IT_MEDKIT]);
        if (gh_run.over == 2 || gh_run.moon >= moons) wins++, whole += !lives;
        else if (r == -1) died[GH_MODE() == MODE_REACH ? gh_run.moon + 1 : gh_run.depth]++;
        else { bad++; printf("seed %d: bot ended with %d on floor %d\n", seed + i, r, gh_run.depth); }
    }
    printf("RESULT mode %d: %d runs, %d won, %d ended oddly, %ld turns a run; deaths by floor", mode, runs, wins, bad, turns / runs);
    for (i = 1; i < 10; i++) printf(" %d", died[i]);
    if ((mode & MODE_BASE) == MODE_REACH)
    {
        printf("; %d without a fall, falls by moon", whole);
        for (i = 1; i <= GH_GAME_MOONS; i++) printf(" %d", falls[i]);
        printf("; %d above, %d under, %d below", by[FELL_OPEN], by[FELL_UNDER], by[FELL_BELOW]);
    }
    printf("\n");
    if ((mode & MODE_BASE) == MODE_REACH && dawns != runs) { printf("only %d of %d began with the fall\n", dawns, runs); bad++; }
    return bad != 0;
}
