// Is a fight different with another relic? The test player fights the outpost's guards from
// the foot of the mesa, with each relic and in each of four ways of moving, and we count.
// Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
//   duel gridhollow.wad fights [weapon (weapontype_t, 11 the crossbow)] [relic] [style]
#include <stdio.h>
#include "bot.c.inc"
extern boolean nodrawers;

static int Guards(int *hp)
{
    thinker_t *th;
    int n = 0;
    *hp = 0;
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
    {
        mobj_t *mo = (mobj_t *)th;
        int x, y;
        if (th->function.acp1 != (actionf_p1)P_MobjThinker || !GH_MonsterInfo(mo->type) || mo->health <= 0) continue;
        x = GH_CellOf(mo->x, 0); y = GH_CellOf(mo->y, 1);
        if (gh_map.c[y][x].room) continue;      // inside
        n++;
        *hp += mo->health;
    }
    return n;
}

static int s_from;
static int Over(void)
{
    int hp;
    if (getenv("DUEL_SAY") && leveltime % 70 < 4) { int n = Guards(&hp); printf("   %3ds: %d left, %d hp; player %d hp at %d,%d\n", (leveltime - s_from) / 35, n, hp, BP()->health, BX(), BY()); }
    return leveltime - s_from > 35 * 150 || Guards(&hp) == 0;
}

int main(int argc, char **argv)
{
    static const char *const relics[] = { "none", "cinder lamp", "still eye", "horned skull" };
    static const char *const styles[] = { "dodge", "circle", "stand", "charge" };
    int fights = atoi(argv[2]), wp = argc > 3 ? atoi(argv[3]) : wp_crossbow, r, s, i;
    int only_r = argc > 4 ? atoi(argv[4]) : -1, only_s = argc > 5 ? atoi(argv[5]) : -1;
    ghn_start(argv[1]);
    nodrawers = true;
    ghn_settle(100);
    printf("%-13s %-7s  won  seconds  health lost  shots  units run  relic's share\n", "relic", "moves");
    for (r = 0; r < 4; r++)
        for (s = 0; s < 4; s++)
        {
            int won = 0, secs = 0, lost = 0, shots = 0, harm = 0, total = 0;
            double ran = 0;
            if ((only_r >= 0 && r != only_r) || (only_s >= 0 && s != only_s)) continue;
            for (i = 0; i < fights; i++)
            {
                player_t *p = BP();
                thinker_t *th, *next;
                int ammo, hp, hp0, before, k;
                GH_UiOpen(UI_NONE);
                GH_NewRun(MODE_REACH | MODE_LIVE, 100 + i);
                ghn_settle(300);
                // Only those in the yard, and nobody in the building.
                for (th = thinkercap.next; th != &thinkercap; th = next)
                {
                    mobj_t *mo = (mobj_t *)th;
                    next = th->next;
                    if (th->function.acp1 != (actionf_p1)P_MobjThinker || !GH_MonsterInfo(mo->type)) continue;
                    if (GH_CellOf(mo->x, 0) < 22 || GH_CellOf(mo->y, 1) < 35 || gh_map.c[GH_CellOf(mo->y, 1)][GH_CellOf(mo->x, 0)].room)
                        P_RemoveMobj(mo);
                }
                GH_GiveXp(1150);                // as after the cave: level 7 or so
                GH_DebugOp(20, wp);
                for (k = 0; k < NUMWEAPONS; k++) p->weaponowned[k] = k == wp || k == wp_fist;
                GH_SelectWeapon(wp);
                ghn_settle(200);
                p->health = p->mo->health = gh_run.maxhp;
                gh_run.relic[RL_MOVE] = r;
                GH_DebugOp(14, 1942); GH_DebugOp(15, 0);
                bot_style = s;
                bot_done = Over;
                s_from = leveltime;
                before = GH_RelicDebug(3);
                Guards(&hp0);
                ammo = p->ammo[weaponinfo[wp].ammo < NUMAMMO ? weaponinfo[wp].ammo : 0];
                b_ran = b_hurt = 0;
                LiveFloor(35 * 160);
                k = Guards(&hp);
                won += p->health > 0 && k == 0;
                secs += (leveltime - s_from) / 35;
                lost += b_hurt;
                shots += ammo - p->ammo[weaponinfo[wp].ammo < NUMAMMO ? weaponinfo[wp].ammo : 0];
                harm += GH_RelicDebug(3) - before;
                total += hp0 - hp;
                ran += b_ran;
                bot_done = NULL;
                GH_LiveStick(0, 0, 0, 0);
                gh_run.over = 1;
            }
            printf("%-13s %-7s %3d%%  %7d  %11d  %5d  %9.0f  %12d%%\n", relics[r], styles[s], won * 100 / fights, secs / fights,
                lost / fights, shots / fights, ran / fights, total ? harm * 100 / total : 0);
            fflush(stdout);
        }
    return 0;
}
