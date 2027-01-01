// Drive the native build from the command line, for looking at things.
// Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
//
//   drive gridhollow.wad [small] [seed=N] [save=DIR] command...
//     save=DIR   keep the saved run there, to open it with another build
//     w a s d q e f z i ... enter esc up down   press a key and let the turn finish
//     hold=K,N   hold key K down for N tics (see something halfway); N 0 lets go
//     .KEY       press it and run one tic only (to stop inside a scene)
//     cam=X,Y,HEIGHT,DEGREES  look from anywhere (units)
//     at=MOONS,LOOK,PLACE  a new game, that many moons behind him, on that one (MOON_*, PLACE_*)
//     begin      what New game does, without the landing
//     deaths=N   the at= that follows is of somebody who died N times and lost three relics
//     by=EDNUM,D look north at the first thing of that number, from D units
//     +N         run N tics            tap=X,Y      tap a screen row
//     look=YAW,ROWS  drag the picture (65536 to a circle, left is +; rows, up is +)
//     go=N,ARG   the same as op=, but nothing is waited for
//     shot=FILE  write the frame as PPM            op=N,ARG / st=N   test hooks
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "doomgeneric.h"
#include "doomdef.h"
#include "p_local.h"
#include "r_defs.h"
#include "gh_dawn.h"
#include "gh_fall.h"
#include "gh_look.h"
#include "gh_moon.h"
#include "gh_native.h"
#include "gh_rpg.h"
#include "gh_scene.h"
#include "gh_turn.h"
#include "gh_ui.h"

void D_Display(void);

static void Shot(const char *path)
{
    FILE *f = fopen(path, "wb");
    const uint32_t *p = (uint32_t *)DG_ScreenBuffer;
    int i, rows = GH_ScreenRows();
    fprintf(f, "P6 %d %d 255\n", DOOMGENERIC_RESX, rows);
    for (i = 0; i < DOOMGENERIC_RESX * rows; i++)
    {
        unsigned char c[3] = { p[i] >> 16, p[i] >> 8, p[i] };
        fwrite(c, 1, 3, f);
    }
    fclose(f);
}

int main(int argc, char **argv)
{
    int i = 2, died = 0;
    for (; i < argc; i++)
    {
        if (!strcmp(argv[i], "small")) gh_small = 1;
        else if (!strncmp(argv[i], "seed=", 5)) ghn_seed = atoi(argv[i] + 5);
        else if (!strncmp(argv[i], "save=", 5)) ghn_savedir = argv[i] + 5;
        else break;
    }
    ghn_start(argv[1]);
    ghn_settle(100);
    for (; i < argc; i++)
    {
        const char *c = argv[i];
        int a = 0, b = 0, d = 0;
        if (!strncmp(c, "shot=", 5)) Shot(c + 5);
        else if (sscanf(c, "op=%d,%d", &a, &b) == 2) { printf("op %d,%d -> %d\n", a, b, GH_DebugOp(a, b)); ghn_settle(300); }
        else if (sscanf(c, "go=%d,%d", &a, &b) == 2) GH_DebugOp(a, b);
        else if (sscanf(c, "look=%d,%d", &a, &b) == 2) { GH_Look(a, b); D_Display(); }
        else if (!strcmp(c, "planes"))
        {
            extern visplane_t visplanes[], *lastvisplane;        // how many pieces of floor this view takes
            printf("%d planes\n", (int)(lastvisplane - visplanes));
        }
        else if (!strncmp(c, "cam=", 4))
        {
            int v[5] = { 0 };       // x, y, height in units, degrees, rows
            sscanf(c + 4, "%d,%d,%d,%d,%d", &v[0], &v[1], &v[2], &v[3], &v[4]);
            gh_cam.on = 1, gh_cam.x = v[0] * 65536, gh_cam.y = v[1] * 65536, gh_cam.z = v[2] * 65536;
            gh_cam.angle = (unsigned)(v[3] * 4294967296.0 / 360);
            gh_look_rows = v[4];
            D_Display();
        }
        else if (sscanf(c, "at=%d,%d,%d", &a, &b, &d) == 3)
        {
            // straight to place d (PLACE_*) of moon b (MOON_*), a moons behind him, with a crossbow
            GH_UiOpen(UI_NONE);
            GH_NewRun(MODE_REACH | MODE_LIVE, ghn_seed ? ghn_seed : 100);
            if (died) gh_run.deaths = died, gh_run.lost[0] = gh_run.lost[5] = gh_run.lost[10] = 1;
            gh_run.moon = a, gh_run.look = b, gh_run.been |= 1 << b;
            GH_FallLand();
            gh_run.place = d;
            ghn_settle(400);
            GH_DebugOp(20, 11);
            ghn_settle(200);
        }
        else if (sscanf(c, "deaths=%d", &a) == 1) died = a;     // for the at= that follows
        else if (sscanf(c, "st=%d", &a) == 1) printf("st %d = %d\n", a, GH_DebugState(a));
        else if (sscanf(c, "by=%d,%d", &a, &b) == 2)
        {
            thinker_t *th;
            for (th = thinkercap.next; th != &thinkercap; th = th->next)
            {
                mobj_t *mo = (mobj_t *)th;
                if (th->function.acp1 != (actionf_p1)P_MobjThinker || mo->info->doomednum != a) continue;
                gh_cam.on = 1, gh_cam.x = mo->x, gh_cam.y = mo->y - b * 65536, gh_cam.z = mo->floorz + 41 * 65536;
                gh_cam.angle = 0x40000000u;
                D_Display();
                break;
            }
        }
        else if (sscanf(c, "ui=%d", &a) == 1) { GH_UiOpen(a); ghn_settle(300); }    // UI_* by number, gh_ui.h
        else if (sscanf(c, "tap=%d,%d", &a, &b) == 2) { GH_UiTap(a, b); ghn_settle(300); }
        else if (!strncmp(c, "hold=", 5) && c[6] == ',')
        {
            a = atoi(c + 7);
            ghn_key(a > 0, c[5]);
            while (a-- > 0) ghn_tic();
        }
        else if (c[0] == '+') { for (a = atoi(c + 1); a > 0; a--) ghn_tic(); }
        else if (!strcmp(c, "begin")) { GH_UiOpen(UI_NONE); GH_BeginGame(MODE_REACH | MODE_LIVE, ghn_seed ? ghn_seed : 100); ghn_settle(100); GH_SceneSkip(); ghn_settle(100); }
        else if (!strcmp(c, "log")) { for (a = 11; a >= 0; a--) if (GH_LogLine(a, &b)) printf("%4d %s\n", b, GH_LogLine(a, NULL)); }
        else
        {
            int quick = c[0] == '.' && c[1], k;
            c += quick;
            k = !strcmp(c, "enter") ? 13 : !strcmp(c, "esc") ? 27 : !strcmp(c, "tab") ? 9
                  : !strcmp(c, "up") ? 0xad : !strcmp(c, "down") ? 0xaf : c[0];
            int n = 0;
            if (quick) { ghn_key(1, k); ghn_tic(); ghn_key(0, k); }
            else n = ghn_press(k);
            if (n < 0) printf("%s: never settled\n", c);
        }
    }
    return 0;
}
