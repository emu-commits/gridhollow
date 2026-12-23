// What a turn costs on the small-screen layout: tics, frames and processor
// time. Stands in for a battery test, which needs the real device.
// Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
//   cost gridhollow.wad [floors] [full] [open]     open: the open-air level
#include <stdio.h>
#include <sys/resource.h>
#include "bot.c.inc"
#include "doomgeneric.h"
extern int gametic;

static double Cpu(void)
{
    struct rusage u;
    getrusage(RUSAGE_SELF, &u);
    return u.ru_utime.tv_sec * 1000.0 + u.ru_utime.tv_usec / 1000.0 + u.ru_stime.tv_sec * 1000.0 + u.ru_stime.tv_usec / 1000.0;
}

int main(int argc, char **argv)
{
    int floors = argc > 2 ? atoi(argv[2]) : 6, i, turns = 0, tics = 0;
    long frames = 0, minutes = 0;
    double t0, ms = 0;
    struct rusage u;
    int reach = argc > 4 || (argc > 3 && !strcmp(argv[3], "open"));
    gh_small = !(argc > 3) || (argc == 4 && reach);
    ghn_start(argv[1]);
    ghn_settle(100);
    t0 = Cpu();
    printf("start-up: %.0f ms of processor time\n", t0);
    for (i = 1; i <= floors; i++)
    {
        int turn0, tic0;
        long f0;
        GH_UiOpen(UI_NONE);
        GH_NewRun(reach ? MODE_REACH : MODE_DESCENT, 900 + i);
        ghn_settle(300);
        if (i > 1 && !reach) { GH_DebugOp(21, i); ghn_settle(300); }
        gh_run.maxhp = 900;
        BP()->health = BP()->mo->health = 900;
        turn0 = gh_run.turns, tic0 = gametic, f0 = ghn_frames;
        t0 = Cpu();
        BotFloor(400);
        ms += Cpu() - t0;
        turns += gh_run.turns - turn0;
        tics += gametic - tic0;
        frames += ghn_frames - f0;
    }
    // Leave it alone: does anything still run?
    GH_UiOpen(UI_NONE);
    ghn_settle(300);
    for (i = 0; i < 60; i++) minutes += !GH_CanSleep();
    getrusage(RUSAGE_SELF, &u);
    printf("turns %d, %.1f tics and %.1f frames each, %.2f ms of processor time each (%.3f ms a frame)\n",
           turns, (double)tics / turns, (double)frames / turns, ms / turns, ms / frames);
    printf("between turns the program %s\n", minutes ? "KEEPS RUNNING" : "sleeps until the next key");
    printf("memory at most %ld MB\n", u.ru_maxrss / 1024);
    return minutes != 0;
}
