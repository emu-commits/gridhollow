// The test player against the keeper of a vault: how long it takes and what it costs.
// Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
//   boss gridhollow.wad fights [looks (MOON_*, by commas)] [moons behind him, by commas] [weapon] [style 0..3] [mode]
//   He has the levels and skills that whole games give by then, one good weapon, no relics.
#include <stdio.h>
#include "bot.c.inc"
#include "gh_moon.h"
extern boolean nodrawers;

static mobj_t *Keeper(void)
{
    thinker_t *th;
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
        if (th->function.acp1 == (actionf_p1)P_MobjThinker && GH_IsKeeper(((mobj_t *)th)->type)) return (mobj_t *)th;
    return NULL;
}
static int s_from, s_long;
static int Over(void)
{
    mobj_t *k = Keeper();
    if (getenv("BOSS_SAY") && k && leveltime % 35 < 4)
        printf("   %3ds: %s %d hp at %d,%d state %d flags %x; he %d hp at %d,%d\n", (leveltime - s_from) / 35, GH_NameOf(k), k->health, k->x >> 22, k->y >> 22, (int)(k->state - states), k->flags, BP()->health, BX(), BY());
    return k == NULL || k->health <= 0 || BP()->health <= 0 || leveltime - s_from > s_long;
}

int main(int argc, char **argv)
{
    int fights = atoi(argv[2]), wp = argc > 5 ? atoi(argv[5]) : wp_crossbow, i, mode = argc > 7 ? atoi(argv[7]) : 18;
    char looks[64], moons[64], *l, *m, *a, *b;
    snprintf(looks, sizeof(looks), "%s", argc > 3 ? argv[3] : "0,1,2,3,4,5");
    bot_style = argc > 6 ? atoi(argv[6]) : 0;
    ghn_start(argv[1]);
    nodrawers = true;
    ghn_settle(100);
    printf("%-16s moon  won  seconds  health lost (of)  calls\n", "keeper");
    for (l = strtok_r(looks, ",", &a); l; l = strtok_r(NULL, ",", &a))
    {
        snprintf(moons, sizeof(moons), "%s", argc > 4 ? argv[4] : "1,3,5");
        for (m = strtok_r(moons, ",", &b); m; m = strtok_r(NULL, ",", &b))
        {
            int won = 0, lost = 0, secs = 0, calls = 0, maxhp = 0, moon = atoi(m);
            const char *name = "?";
            for (i = 0; i < fights; i++)
            {
                player_t *p = BP();
                thinker_t *th, *next;
                mobj_t *k;
                int w;
                GH_UiOpen(UI_NONE);
                GH_NewRun(mode, 100 + i);
                gh_run.moon = moon;
                if (atoi(l) == MOON_NIGHT)      // BOSS_LOST: relics lost before, a bit each
                {
                    gh_run.deaths = 1;
                    for (w = 0; w < 12; w++) gh_run.lost[w] = (getenv("BOSS_LOST") ? atoi(getenv("BOSS_LOST")) : 0) >> w & 1;
                }
                gh_run.look = atoi(l);
                GH_FallLand();
                gh_run.place = PLACE_VAULT;
                ghn_settle(400);
                for (th = thinkercap.next; th != &thinkercap; th = next)
                {
                    mobj_t *mo = (mobj_t *)th;
                    next = th->next;
                    if (th->function.acp1 == (actionf_p1)P_MobjThinker && GH_MonsterInfo(mo->type) && !GH_IsKeeper(mo->type)) P_RemoveMobj(mo);
                }
                gh_run.level = 6 + 2 * moon;
                gh_run.maxhp = 80 + 6 * (gh_run.level - 1) + 16 + 8 * moon;
                gh_run.aim = gh_run.might = gh_run.lore = gh_run.tough = 4 + moon;
                GH_DebugOp(20, wp);
                for (w = 0; w < NUMWEAPONS; w++) p->weaponowned[w] = w == wp || w == wp_fist;
                for (w = 0; w < NUMAMMO; w++) p->ammo[w] = 200;
                GH_SelectWeapon(wp);
                ghn_settle(200);
                p->health = p->mo->health = gh_run.maxhp;
                GH_DebugOp(14, 2230);
                GH_DebugOp(15, 1);
                k = Keeper();
                name = GH_NameOf(k);
                bot_done = Over;
                s_from = leveltime;
                s_long = 35 * 180;
                b_hurt = 0;
                if (GH_Live()) LiveFloor(35 * 200); else BotFloor(400);
                k = Keeper();
                won += k && k->health <= 0 && p->health > 0;
                calls += k ? k->gh.called : 0;
                lost += b_hurt;
                secs += leveltime - s_from;
                maxhp += gh_run.maxhp;
                bot_done = NULL;
                GH_LiveStick(0, 0, 0, 0);
                gh_run.over = 1;
            }
            printf("%-16s %4d %3d%% %8.1f %8.0f (%d) %8.1f\n", name, moon + 1, won * 100 / fights, secs / 35.0 / fights, lost / (double)fights, maxhp / fights, calls / (double)fights);
            fflush(stdout);
        }
    }
    return 0;
}
