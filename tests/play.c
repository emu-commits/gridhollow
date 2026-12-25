// Let the bot play whole runs and report how they went.
// Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
//   play gridhollow.wad mode(0|1|2, +16 at full speed) firstseed runs [verbose] [relic 1-3, +10: straight to the cave]
#include <stdio.h>
#include "bot.c.inc"
extern boolean nodrawers;
int main(int argc, char **argv)
{
    int mode = atoi(argv[2]), seed = atoi(argv[3]), runs = atoi(argv[4]), i, bad = 0, wins = 0;
    int died[10] = { 0 };
    long turns = 0;
    bot_verbose = argc > 5 ? atoi(argv[5]) : 0;
    if (argc > 6) { bot_relic = atoi(argv[6]) % 10; bot_direct = atoi(argv[6]) >= 10; }
    ghn_start(argv[1]);
    nodrawers = true; // rules only, about ten times faster
    ghn_settle(100);
    for (i = 0; i < runs; i++)
    {
        int r = 1;
        GH_UiOpen(UI_NONE);
        GH_NewRun(mode, seed + i);
        ghn_settle(300);
        while (r == 1 && !gh_run.over)
        {
            r = GH_Live() ? LiveFloor(35 * 60 * 20) : BotFloor(4000);
            if (bot_verbose) printf("seed %d floor %d: result %d, level %d, hp %d/%d, %d kills, %d turns\n", seed + i,
                gh_run.depth, r, gh_run.level, BP()->health, gh_run.maxhp, gh_run.kills, gh_run.turns);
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
        turns += gh_run.turns;
        if (r == -1 && bot_verbose) printf("KILLED on %d by %s, potions bag %d %d\n", gh_run.depth, gh_run.killer, gh_run.bag[IT_STIM], gh_run.bag[IT_MEDKIT]);
        if (gh_run.over == 2) wins++;
        else if (r == -1) died[gh_run.depth]++;
        else { bad++; printf("seed %d: bot ended with %d on floor %d\n", seed + i, r, gh_run.depth); }
    }
    printf("RESULT mode %d: %d runs, %d won, %d ended oddly, %ld turns a run; deaths by floor", mode, runs, wins, bad, turns / runs);
    for (i = 1; i < 10; i++) printf(" %d", died[i]);
    printf("\n");
    return bad != 0;
}
