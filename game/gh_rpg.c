// Gridhollow RPG rules: stats, dice, XP, items, effects and the message log.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// How it works
// - Doom's weapon and monster animations still play. The state table's attack
//   functions are swapped for the ones here, which roll to hit and roll damage
//   with our own dice, then call P_DamageMobj so pain and death still work.
// - Every hit passes GH_OnDamage (called first thing in P_DamageMobj): it rolls
//   projectile hits, scales explosions, applies armor and effects, and writes
//   the message log.
// - Pickups that go in the bag, and healing, pass GH_TouchItem.

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "gh_rpg.h"
#include "gh_ahead.h"
#include "gh_boss.h"
#include "gh_dawn.h"
#include "gh_arms.h"
#include "gh_fall.h"
#include "gh_keeper.h"
#include "gh_level.h"
#include "gh_live.h"
#include "gh_monster.h"
#include "gh_moon.h"
#include "gh_place.h"
#include "gh_relic.h"
#include "gh_scene.h"
#include "gh_save.h"
#include "gh_ship.h"
#include "gh_turn.h"
#include "gh_ui.h"

#include "doomdef.h"
#include "doomstat.h"
#include "gh_engine.h"
#include "d_items.h"
#include "d_player.h"
#include "g_game.h"
#include "info.h"
#include "m_random.h"
#include "p_local.h"
#include "r_state.h"
#include "s_sound.h"
#include "sounds.h"
#include "tables.h"

gh_run_t gh_run;
int gh_shot_done;

// ---------------------------------------------------------------------------
// Dice

static unsigned int s_rng = 1;

void GH_SeedRand(unsigned int seed) { s_rng = seed ? seed : 0x9E3779B9u; }
unsigned int GH_RandState(void) { return s_rng; }

unsigned int GH_Rand(void)
{
    // xorshift32
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

int GH_Rnd(int n) { return n > 0 ? (int)((GH_Rand() >> 8) % (unsigned)n) : 0; }
int GH_RndDiff(void) { int r = GH_Rnd(256); return r - GH_Rnd(256); }

int GH_Dice(int count, int sides)
{
    int t = 0;
    while (count-- > 0)
        t += 1 + GH_Rnd(sides);
    return t;
}

// ---------------------------------------------------------------------------
// Message log

#define LOG_LINES 48
#define LOG_WIDTH 80
static char s_log[LOG_LINES][LOG_WIDTH];
static int s_logturn[LOG_LINES];
static int s_logn = 0;

void GH_LogClear(void) { s_logn = 0; }
int GH_LogCount(void) { return s_logn < LOG_LINES ? s_logn : LOG_LINES; }

void GH_LogRestore(const char *line, int turn)
{
    snprintf(s_log[s_logn % LOG_LINES], LOG_WIDTH, "%s", line);
    s_logturn[s_logn % LOG_LINES] = turn;
    s_logn++;
}

void GH_Log(const char *fmt, ...)
{
    char line[LOG_WIDTH];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    if (line[0] >= 'a' && line[0] <= 'z')
        line[0] -= 32;
    GH_LogRestore(line, gh_run.turns);
}

const char *GH_LogLine(int back, int *turn)
{
    int i = s_logn - 1 - back;
    if (back < 0 || i < 0 || back >= LOG_LINES)
        return NULL;
    if (turn)
        *turn = s_logturn[i % LOG_LINES];
    return s_log[i % LOG_LINES];
}

// ---------------------------------------------------------------------------
// Tables

// Names follow Freedoom's own monsters, where that is the art we show.
static const gh_monster_t s_monsters[] = {
    // type         name               hp def atk  melee  ranged missile        spd  xp pain door ednum
    { MT_POSSESSED, "zombie",          14, 1, 1,   1, 4,  1, 6,  -1,             8,  10,  70, 1, 3004 },
    { MT_SHOTGUY,   "shotgunner",      20, 2, 1,   1, 4,  2, 5,  -1,             8,  20,  60, 1, 9 },
    { MT_TROOP,     "serpentipede",    26, 3, 2,   1, 8,  2, 5,  MT_TROOPSHOT,   8,  25,  50, 1, 3001 },
    { MT_SERGEANT,  "flesh worm",      34, 2, 3,   2, 6,  0, 0,  -1,            10,  30,  50, 0, 3002 },
    { MT_SHADOWS,   "stealth worm",    30, 5, 3,   2, 6,  0, 0,  -1,            10,  40,  50, 0, 58 },
    { MT_SKULL,     "deadflare",       16, 4, 3,   2, 4,  0, 0,  -1,            12,  20,  90, 0, 3006 },
    { MT_HEAD,      "trilobite",       60, 3, 3,   2, 8,  3, 5,  MT_HEADSHOT,    8,  60,  40, 0, 3005 },
    { MT_BRUISER,   "pain lord",       95, 5, 4,   3, 6,  3, 6,  MT_BRUISERSHOT, 8, 130,  25, 1, 3003 },
    { MT_CYBORG,    "assault tripod", 190, 4, 4,   2, 8,  2, 7,  MT_ROCKET,      8, 400,  10, 0, 16 },
    // Our own (gh_things.def).
    { MT_GKWK,      "walker",          40, 3, 2,   1, 8,  2, 5,  -1,             8,  35,  40, 0, 9130 },
    // Blasphemer's. The imp flits and stings, the serpent throws embers in pairs,
    // the fiend only has fists but is on you at once, the demon is slow and hard.
    { MT_GIMP,      "imp",             16, 4, 1,   1, 6,  1, 7,  MT_SPARK,      10,  20, 100, 0, 9140 },
    { MT_SNKE,      "serpent",         30, 3, 2,   1, 6,  1, 5,  MT_EMBER,       8,  35, 100, 1, 9141 },
    { MT_CLNK,      "fiend",           44, 3, 3,   2, 6,  0, 0,  -1,            11,  55,  90, 1, 9142 },
    { MT_KNIG,      "horned demon",    68, 4, 3,   2, 8,  3, 5,  MT_BSKUL,       8,  90,  30, 1, 9143 },
    // Laestermaul's. The orc hides behind its shield (Shielded), ratmen come in packs and
    // throw their cleavers, the wraith heals on what it takes from you and drifts over
    // rock, the witch spits three flames at a time and calls wraiths when she is losing.
    { MT_GORC,      "orc",             46, 5, 3,   2, 6,  2, 5,  MT_SPEAR,       8,  70,  70, 1, 9144 },
    { MT_GRAT,      "ratman",          20, 3, 2,   1, 7,  1, 6,  MT_CLEAVE,     11,  25, 110, 1, 9145 },
    { MT_GWRT,      "wraith",          24, 3, 3,   2, 4,  0, 0,  -1,            10,  45,  70, 0, 9146 },
    { MT_GWCH,      "witch",          260, 4, 4,   4, 6,  3, 6,  MT_FLAME,       8, 350,  12, 0, 9147 },
    // The deep vault's (gh_keeper.c). The hunter is worth little: there is always another.
    { MT_KEEP,      "keeper",         460, 4, 5,  11, 8,  8, 7,  MT_QUAKE,       8, 500,   6, 0, 9148 },
    { MT_IDOL,      "idol",           420, 4, 5,   7, 8,  6, 7,  MT_BSKUL,       8, 500,   6, 0, 9131 },
    { MT_HULK,      "hulk",           500, 4, 5,  10, 8,  5, 6,  MT_FLAME,       8, 500,   5, 0, 9132 },
    { MT_DIVE,      "great serpent",  340, 4, 5,   8, 7,  4, 5,  MT_SHIV,        8, 500,   6, 0, 9133 },
    { MT_STLK,      "stalker",        400, 5, 5,   6, 7,  5, 6,  MT_GOB,        10, 500,   8, 0, 9134 },
    { MT_SIEG,      "siege tripod",   430, 4, 5,   9, 8,  4, 6,  MT_ROCKET,      8, 500,   5, 0, 9135 },
    { MT_AHED,      "stranger",       380, 5, 6,   6, 8,  5, 7,  MT_WBOLT,      10, 600,  30, 0, 9136 },
    { MT_HUNT,      "hunter",          60, 4, 4,   3, 5,  0, 0,  -1,            11,  25,  50, 0, 9149 },
};
#define NUM_MONSTERS ((int)(sizeof(s_monsters) / sizeof(s_monsters[0])))

const gh_monster_t *GH_MonsterInfo(int type)
{
    int i;
    for (i = 0; i < NUM_MONSTERS; i++)
        if (s_monsters[i].type == type)
            return &s_monsters[i];
    return NULL;
}

const char *GH_NameOf(mobj_t *mo)
{
    const gh_monster_t *m;
    if (mo == NULL)
        return "something";
    if (mo->player)
        return "you";
    if (mo->type == MT_BARREL)
        return "barrel";
    m = GH_MonsterInfo(mo->type);
    return m ? m->name : "creature";
}

// What a point of skill adds to the harm it governs, in percent; and how much use the next
// point takes. Use is counted in the XP of what he fights: see Practise.
#ifndef SKILL_WORTH
#define SKILL_WORTH 4
#endif
#define SKILL_NEED(v) (110 + 60 * ((v) - 3) + 12 * ((v) - 3) * ((v) - 3))
#define TOUGH_WORTH 4           // XP for every point of harm lived through

typedef struct
{
    const char *name;
    int dice, sides;
    int hit;        // to-hit bonus, percent
    int falloff;    // percent lost per cell beyond the third
    int melee;
    int skill;      // SK_*: what grows by using it
    int burst;      // percent: what one go with it is worth, when it does more than one hit
    const char *help;
} gh_weapon_t;

// By weapontype_t.
static const gh_weapon_t s_weapons[NUMWEAPONS] = {
    { "fists",            1, 4, 10, 0, 1, SK_MIGHT, 100, "Better than nothing." },
    { "pistol",           2, 4, 5, 2, 0, SK_AIM, 100, "Small and quick. Bullets are easy to find." },
    { "shotgun",          3, 6, 10, 6, 0, SK_AIM, 100, "Seven pellets. Get close." },
    { "minigun",          2, 4, -5, 3, 0, SK_AIM, 200, "A stream of bullets, as long as they last." },   // two rounds a turn, each rolled
    { "missile launcher", 5, 8, 0, 0, 0, SK_AIM, 130, "One blast for all of them. Keep your distance." },
    { "polaric weapon",   4, 6, 5, 1, 0, SK_AIM, 100, "Bolts of raw charge, one after the other." },
    { "SKAG 1337",        8, 8, 20, 0, 0, SK_AIM, 130, "The last word." },
    { "angle grinder",    2, 6, 5, 0, 1, SK_MIGHT, 100, "Hold it against them. It needs no ammunition." },
    { "double shotgun",   5, 6, 10, 8, 0, SK_AIM, 100, "Twice the shotgun." },
    { "bladed staff",     3, 5, 10, 0, 1, SK_MIGHT, 130, "Sweeps all in front of you, and reaches far." },   // two cells deep
    { "fire wand",        3, 4, 10, 1, 0, SK_LORE, 130, "Quick, and it sets them alight." },   // and sets it alight
    { "crossbow",         6, 6, 10, 0, 0, SK_AIM, 120, "One heavy bolt and two light ones. Quiet." },   // the heavy bolt; two light ones do half
    { "crystal scepter",  4, 6, 5, 1, 0, SK_LORE, 130, "Its shots burst into splinters." },    // and its splinters, see A_GhShatter
    { "jagged blade",     4, 7, 5, 0, 1, SK_MIGHT, 130, "One wide, heavy cut for all within reach." },    // everything in front, one cell deep
    { "burning blade",    4, 7, 10, 0, 1, SK_MIGHT, 140, "Cuts, and throws three flames for 3 crystals." },   // the same, alight, and three flames that do half
    { "skull staff",      7, 6, 15, 0, 0, SK_LORE, 100, "Heavy orbs that find their own way." },   // the orb finds its own way
    { "eye staff",        3, 5, 10, 1, 0, SK_LORE, 100, "A third of the harm it does heals you." },   // a third of the harm done comes back as health
};

int GH_ShotCost(int wp)
{
    // The burning blade throws its flames for 3 crystals and cuts without any.
    return wp == wp_scepter ? 2 : wp == wp_skull ? 3 : wp == wp_brand || weaponinfo[wp].ammo == am_noammo ? 0 : 1;
}

const char *GH_WeaponName(int wp) { return wp >= 0 && wp < NUMWEAPONS ? s_weapons[wp].name : "weapon"; }
const char *GH_WeaponHelp(int wp) { return s_weapons[wp].help; }
int GH_WeaponSkill(int wp) { return s_weapons[wp].skill; }

// How long one go with a weapon takes: at full speed from its pictures, else a turn.
static int Pace(int wp)
{
    static short pace[NUMWEAPONS];
    if (!GH_Live())
        return TICRATE;
    if (!pace[wp])
    {
        int st = weaponinfo[wp].atkstate, n = 0, k;
        for (k = 0; k < 40 && st != S_NULL && st != weaponinfo[wp].readystate; k++, st = states[st].nextstate)
            n += states[st].tics > 0 ? states[st].tics : 0;
        pace[wp] = n < 4 ? 4 : n;
    }
    return pace[wp];
}

int GH_WeaponHarm(int wp, int tics)
{
    const gh_weapon_t *w = &s_weapons[wp];
    return (w->dice * (w->sides + 1) + 2 * gh_run.mod[wp]) * 3 * w->burst * tics / (400 * Pace(wp));
}

int GH_HandHarm(int tics)
{
    int least = GH_WeaponHarm(wp_pistol, tics), n = GH_WeaponHarm(players[consoleplayer].readyweapon, tics);
    return n > least ? n : least;
}

// ---------------------------------------------------------------------------
// Skills

static int ByUse(void) { return GH_MODE() == MODE_REACH; }

int GH_Skill(int sk) { return sk == SK_MIGHT ? gh_run.might : sk == SK_AIM ? gh_run.aim : sk == SK_LORE ? gh_run.lore : gh_run.tough; }

const char *GH_SkillName(int sk)
{
    static const char *const name[NUM_SK] = { "Might", "Aim", "Lore", "Toughness" };
    return name[sk];
}

int GH_Skilled(int sk) { return ByUse() ? 100 + SKILL_WORTH * (GH_Skill(sk) - 3) : 100; }

int GH_BestSkill(void)
{
    int i, best = 0;
    for (i = 1; i < NUM_SK; i++)
        if (GH_Skill(i) > GH_Skill(best) || (GH_Skill(i) == GH_Skill(best) && gh_run.use[i] > gh_run.use[best]))
            best = i;
    return best;
}

static const struct { const char *name, *help; } s_items[NUM_IT] = {
    { "stimpack",      "Heals 15 to 25 health." },
    { "medkit",        "Heals 40 to 60 health." },
    { "rage serum",    "Might +4 and faster fists, 20 turns." },
    { "blur sphere",   "Monsters miss you far more, 20 turns." },
    { "ward sphere",   "Halves all damage, 15 turns." },
    { "hazard suit",   "Slime and lava can't hurt you, 60 turns." },
    { "sight visor",   "Aim +25% and see in the dark, 30 turns." },
    { "floor map",     "Shows this whole floor on the map." },
    { "fire skull",    "Burns every monster you can see." },
    { "frost skull",   "Freezes monsters you can see, 4 turns." },
    { "blink skull",   "Jumps you to a far, empty spot." },
};

const char *GH_ItemName(int it) { return s_items[it].name; }
const char *GH_ItemHelp(int it) { return s_items[it].help; }

// What the ship's workbench can do to his kit. Each bends a rule.
static const struct { const char *name, *help; } s_perks[NUM_PK] = {
    [PK_FUSE]    = { "Slow fuse",     "What you set alight burns twice as long." },
    [PK_POCKETS] = { "Deep pockets",  "You carry half again as much of all ammunition." },
    [PK_HEART]   = { "Second heart",  "Once a moon, a killing blow leaves you standing." },
    [PK_MAGNET]  = { "Magnet gloves", "What you kill leaves ammunition twice as often." },
    [PK_HEAVY]   = { "Weighted arm",  "Blades and fists hit half again as hard." },
    [PK_FIRST]   = { "Quiet boots",   "What hasn't seen you takes three times the harm." },
    [PK_PLATE]   = { "Spring plate",  "After five seconds unhurt, the next hit does nothing." },
    [PK_KIT]     = { "Red filter",    "What you kill at arm's length gives back 6 health." },
};

const char *GH_PerkName(int pk) { return s_perks[pk].name; }
const char *GH_PerkHelp(int pk) { return s_perks[pk].help; }

void GH_TakePerk(int pk)
{
    int i;
    if (GH_HAS(pk))
        return;
    gh_run.perks |= 1 << pk;
    if (pk == PK_POCKETS)
        for (i = 0; i < NUMAMMO; i++)
            players[consoleplayer].maxammo[i] = players[consoleplayer].maxammo[i] * 3 / 2;
    GH_Log("Refit: %s.", s_perks[pk].name);
}

int GH_XpFor(int level) { return 30 + 25 * level + 5 * level * level; }

// ---------------------------------------------------------------------------
// Rolls

static player_t *Pl(void) { return &players[consoleplayer]; }

static int CellDist(mobj_t *a, mobj_t *b)
{
    int dx = GH_CellOf(a->x, 0) - GH_CellOf(b->x, 0);
    int dy = GH_CellOf(a->y, 1) - GH_CellOf(b->y, 1);
    return (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
}

static int Clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

int GH_HitChance(mobj_t *t)
{
    player_t *p = Pl();
    const gh_weapon_t *w = &s_weapons[p->readyweapon];
    const gh_monster_t *m = GH_MonsterInfo(t->type);
    int might = gh_run.might + (gh_run.fx[FX_RAGE] > 0 ? 4 : 0);
    int c = 60 + 5 * (w->melee ? might : w->skill == SK_LORE && ByUse() ? gh_run.lore : gh_run.aim) + w->hit + 5 * gh_run.mod[p->readyweapon];
    int d = CellDist(p->mo, t);
    if (m)
        c -= 5 * m->def;
    if (d > 3)
        c -= w->falloff * (d - 3);
    if (gh_run.fx[FX_SIGHT] > 0 && !w->melee)
        c += 25;
    if (t->target == NULL)
        c += 15; // unaware
    return Clamp(c, 10, 97);
}

static int PlayerDamage(int wp, int *crit)
{
    const gh_weapon_t *w = &s_weapons[wp];
    int might = gh_run.might + (gh_run.fx[FX_RAGE] > 0 ? 4 : 0);
    // On the moons a skill is worth a share of the harm, so that it counts with a heavy
    // weapon too; what it adds in plain points stays as it was at the start.
    int d = GH_Dice(w->dice, w->sides) + gh_run.mod[wp]
          + (ByUse() ? (w->melee ? might - gh_run.might + 3 : 1) : w->melee ? might : gh_run.aim / 2);
    d = d * GH_Skilled(w->skill) / 100;
    if (w->melee && gh_run.fx[FX_RAGE] > 0)
        d += GH_Dice(1, 8);
    if (w->melee && GH_HAS(PK_HEAVY))
        d = d * 3 / 2;
    *crit = GH_Rnd(100) < 5 + (ByUse() ? GH_Skill(w->skill) : gh_run.aim);
    return *crit ? d * 2 : d;
}

static int MonsterHits(mobj_t *mo, int bonus)
{
    const gh_monster_t *m = GH_MonsterInfo(mo->type);
    int c = 60 + 5 * (m ? m->atk : 1) + bonus - 2 * gh_run.tough;
    if (gh_run.fx[FX_BLUR] > 0)
        c -= 35;
    return GH_Rnd(100) < Clamp(c, 5, 95);
}

// Deeper floors hit harder.
static int DepthDamage(int d)
{
    int extra = GH_MODE() == MODE_DESCENT ? gh_run.depth - 1 : 0;
    // Full speed lets monsters attack far more often than once a turn, and a slower
    // player than Doom's is easier to catch, so two fifths. No scaling by floor: the
    // deeper floors are harder enough for what lives there.
    return GH_Live() ? (d * 2 + 3) / 5 : d + d * extra * 20 / 100;
}

static int Heal(int n);

static void SayHit(mobj_t *t, int dmg, int crit)
{
    int left = t->health - dmg;
    if (left > 0 && !GH_Live())
        GH_Log("%s %s for %d%s", crit ? "You hit hard! The" : "You hit the", GH_NameOf(t), dmg,
               crit ? "." : left * 4 <= GH_FullOf(t) ? ". It is badly hurt." : ".");
}

// At full speed nobody reads who hit whom for how much.
#define SAY(...) do { if (!GH_Live()) GH_Log(__VA_ARGS__); } while (0)

#define BURN_TURNS (GH_HAS(PK_FUSE) ? 8 : 4)     // how long the wand's fire keeps burning

static int s_raw; // damage already final: hazard floors
static int s_burning;       // it comes from no side: the wand's fire

// An orc with its shield up lets a third through from the front.
static int Shielded(mobj_t *t, mobj_t *from, int damage)
{
    int st = t->state - states;
    angle_t off;
    if (t->type != MT_GORC || s_burning || damage <= 1
     || !(st == S_GORC_GRD1 || st == S_GORC_GRD2 || st == S_GORC_ATK1 || st == S_GORC_ATK2))
        return damage;
    off = R_PointToAngle2(t->x, t->y, from->x, from->y) - t->angle;
    if (off > ANG45 + ANG45 / 2 && off < -(ANG45 + ANG45 / 2))
        return damage;
    S_StartSound(t, sfx_tink);
    return (damage + 2) / 3;
}

static int Survive(player_t *p, int damage);

// Every moon left behind makes what lives on the next one tougher and fiercer, by this
// many percent: about as fast as he grows. See tests/play.c for how that is measured.
// FOE_HEALTH: percent, at full speed, on every moon, the first one too. The owner found the
// first two too easy; in turns the test player already loses often enough.
#ifndef FOE_HEALTH
#define FOE_HEALTH 115
#endif
#ifndef MOON_TOUGH
#define MOON_TOUGH 48
#define MOON_FIERCE 75
#define KEEP_FIERCE 22          // the keepers begin hard and grow less
#endif

// And every time he walked on past the last beacon (GH_WalkOn): he keeps his health and
// his skills then, but not his weapons and relics.
#ifndef CYCLE_TOUGH
#define CYCLE_TOUGH 60
#define CYCLE_FIERCE 200
#define CYCLE_KEEP 45
#endif

static int Harder(int damage, int times, int by)
{
    if (times == by)
        return damage;          // and no dice: the test levels play as they always did
    damage *= times;
    return damage / by + (GH_Rnd(by) < damage % by);
}

int GH_MoonTough(void)
{
    if (GH_MODE() != MODE_REACH)
        return 100;
    return (100 + gh_run.moon * MOON_TOUGH + gh_run.cycle * CYCLE_TOUGH) * (GH_Live() ? FOE_HEALTH : 100) / 100 * GH_FallTough() / 100;
}

static void Practise(int sk, int n);

int GH_OnDamage(mobj_t *t, mobj_t *inflictor, mobj_t *source, int damage)
{
    player_t *p = t->player;
    const gh_monster_t *src = source && !source->player ? GH_MonsterInfo(source->type) : NULL;
    int blast = inflictor && inflictor != source && !(inflictor->flags & MF_MISSILE);
    int missile = inflictor && inflictor != source && (inflictor->flags & MF_MISSILE);
    int with = p ? wp_fist : blast ? wp_missile : players[consoleplayer].readyweapon;       // which weapon does this
    if (missile && t == source)
        missile = 0, blast = 1; // too close to your own rocket

    if (damage >= 1000)
        return damage; // telefrag, tests
    if (s_raw)
        return p ? Survive(p, damage) : damage;
    if (blast)
    {
        // Rocket or barrel explosion; Doom gives 128 at the centre.
        damage = damage * (p ? 14 : 34) / 128;
        if (damage <= 0)
            return 0;
        damage = 1 + GH_Dice(1, damage) + damage / 2;
        if (!p)
            SAY("The blast hits the %s for %d.", GH_NameOf(t), damage);
    }
    else if (missile && source && source->player)
    {
        // The player's rockets and plasma: the shot flew true, so only armor
        // of scales can save it.
        int crit;
        int wp = inflictor->type == MT_ROCKET ? wp_missile
               : inflictor->type == MT_PLASMA ? wp_plasma
               : inflictor->type == MT_WBOLT ? wp_wand
               : inflictor->type == MT_BOLT || inflictor->type == MT_BOLTS ? wp_crossbow
               : inflictor->type == MT_SHARD ? wp_scepter
               : inflictor->type == MT_FLAME ? wp_brand
               : inflictor->type == MT_ORB ? wp_skull
               : inflictor->type == MT_DRAIN ? wp_eye : wp_bfg;
        if (t->type != MT_BARREL && !GH_Live() && GH_Rnd(100) >= GH_HitChance(t) + 15)
        {
            GH_Log("Your shot glances off the %s.", GH_NameOf(t));
            return 0;
        }
        with = wp;
        damage = PlayerDamage(wp, &crit);
        if (GH_Live())
            damage = damage * 3 / 2;
        if (inflictor->type == MT_BOLTS || inflictor->type == MT_FLAME)
            damage = (damage + 1) / 2;
        if ((inflictor->type == MT_WBOLT || inflictor->type == MT_FLAME) && t->type != MT_BARREL)
            t->gh.burn = BURN_TURNS;
        damage = Shielded(t, source, damage);
        if (inflictor->type == MT_DRAIN && t->type != MT_BARREL)
        {
            int back = Heal(((damage < t->health ? damage : t->health) + 2) / 3);
            if (back > 0)
                SAY("It gives you back %d.", back);
        }
        SayHit(t, damage, crit);
    }
    else if (missile && src)
    {
        if (p && !GH_Live() && !MonsterHits(source, 15))
        {
            GH_Log("The %s's shot grazes past you.", src->name);
            return 0;
        }
        damage = DepthDamage(GH_Dice(src->rdice, src->rsides));
        if (source->type == MT_AHED)
            damage = GH_AheadHarm(source, inflictor->type, damage);
        if (p && GH_Live() && inflictor->type == MT_SHIV && gh_run.chill < 40)
            gh_run.chill = 40;          // cold: he is slow for a second
    }
    else if (source && source->player && !p)
        damage = Shielded(t, source, damage);

    if (!p)
    {
        if (GH_HAS(PK_FIRST) && source && source->player && !s_burning && t->target == NULL && t->type != MT_BARREL)
            damage *= 3;
        if (!s_burning)
            damage = GH_RelicHit(t, inflictor, source, damage);
        damage = Harder(damage, 100, GH_MoonTough());
        if (source && source->player && damage > 0)
        {
            const gh_monster_t *m = GH_MonsterInfo(t->type);
            if (m)              // a creature's XP, by the part of it that this blow takes
                Practise(s_burning ? SK_LORE : s_weapons[with].skill,
                         16 * m->xp * (damage < t->health ? damage : t->health) / GH_FullOf(t));
            if (!s_burning)
                GH_RelicStrike(t, damage);
            if (t->type == MT_AHED && damage < t->health)
                GH_AheadHurt(t);
        }
    }
    else
    {
        int saved = 0, quiet = gh_run.turns - gh_run.hurt;
        gh_run.hurt = gh_run.turns;
        if (GH_HAS(PK_PLATE) && quiet >= 5)
        {
            S_StartSound(p->mo, sfx_tink);
            return 0;
        }
        if (source && GH_IsKeeper(source->type) && !GH_Live())
            damage = damage * 2 / 5;    // its dice are for a fight where he can step aside
        if (source != t)
            damage = GH_FallHarm(source, Harder(damage, (source && GH_IsKeeper(source->type) ? 100 + gh_run.moon * KEEP_FIERCE + gh_run.cycle * CYCLE_KEEP : 100 + gh_run.moon * MOON_FIERCE + gh_run.cycle * CYCLE_FIERCE) * GH_FallFierce() / 100, 100));
        if (gh_run.fx[FX_WARD] > 0)
            damage = (damage + 1) / 2;
        if (GH_RelicGuards())
            damage = (damage + 1) / 2;
        damage -= gh_run.tough / 3;
        if (GH_Dawn())
            damage = GH_DawnHarm(damage);
        if (damage < 1)
            damage = 1;
        if (p->armortype)
        {
            saved = p->armortype == 1 ? (damage + 1) / 3 : (damage + 1) / 2;
            if (saved >= p->armorpoints)
            {
                saved = p->armorpoints;
                p->armortype = 0;
                GH_Log("Your armor falls apart.");
            }
            p->armorpoints -= saved;
            damage -= saved;
        }
        if (blast)
            SAY("The blast hits you for %d.", damage);
        else if (src)
            SAY("The %s hits you for %d.", src->name, damage);
        if (damage >= p->health)
        {
            snprintf(gh_run.killer, sizeof(gh_run.killer), "%s",
                     blast && !src ? "an explosion" : src ? src->name : "the floor");
            GH_FallBy(src ? source : NULL);
        }
        damage = Survive(p, damage);
        if (damage < p->health)
            Practise(SK_TOUGH, 16 * TOUGH_WORTH * damage);
        if (src && source != t)
            GH_RelicHurt(source, damage);
    }
    return damage;
}

// The second heart: once a moon, what would have killed him doesn't.
static int Survive(player_t *p, int damage)
{
    if (damage < p->health || !GH_HAS(PK_HEART) || gh_run.spent)
        return damage;
    gh_run.spent = 1;
    p->health = p->mo->health = gh_run.maxhp / 3 + 1;
    GH_Log("Your second heart catches the beat.");
    GH_Notice("Second heart", "It won't do that again on this moon.");
    S_StartSound(NULL, sfx_getpow);
    return 1;
}

void GH_Ignite(mobj_t *t, int burn, int heat)
{
    if (GH_HAS(PK_FUSE))
        burn *= 2;
    if (t->gh.burn < burn)
        t->gh.burn = burn;
    if (t->gh.heat < heat)
        t->gh.heat = heat;
}

void GH_Scorch(mobj_t *t, int damage, int burn)
{
    int was = s_burning;                // one can set off the next (gh_relic.c)
    if (burn)
        GH_Ignite(t, burn, 0);
    s_burning = 1;
    P_DamageMobj(t, NULL, Pl()->mo, damage);
    s_burning = was;
}

// A few words over the view, for three turns or seconds: a place, a find.
static char s_note[2][64];
static int s_note_turn = -100;

void GH_Notice(const char *title, const char *line)
{
    snprintf(s_note[0], sizeof(s_note[0]), "%s", title);
    snprintf(s_note[1], sizeof(s_note[1]), "%s", line);
    s_note_turn = gh_run.turns;
}

const char *GH_NoticeTitle(void)
{
    int ago = gh_run.turns - s_note_turn;
    return ago >= 0 && ago <= (s_note[1][0] ? 3 : 1) ? s_note[0] : NULL;
}

const char *GH_NoticeLine(void) { return s_note[1]; }

// What has just gone up, for a moment: a level, a skill, or both at once.
static char s_up[2][48];
static int s_up_turn = -100;

static void GoneUp(const char *title, const char *line)
{
    if (s_up_turn == gh_run.turns && s_up[0][0] == 'L' && title[0] != 'L')
        snprintf(s_up[1], sizeof(s_up[1]), "%s", title);        // "Level 5", and under it "Aim 6"
    else
    {
        snprintf(s_up[0], sizeof(s_up[0]), "%s", title);
        snprintf(s_up[1], sizeof(s_up[1]), "%s", line);
    }
    s_up_turn = gh_run.turns;
}

static int RaiseSkill(int sk)
{
    if (sk == SK_TOUGH)
    {
        gh_run.maxhp += 8;
        if (Pl()->health > 0)
            Heal(8);
        return ++gh_run.tough;
    }
    return sk == SK_AIM ? ++gh_run.aim : sk == SK_MIGHT ? ++gh_run.might : ++gh_run.lore;
}

// On the test levels every level raises one skill by itself, in turn: aim, toughness, might.
static void RaiseTrait(int level)
{
    static const signed char turn[3] = { SK_AIM, SK_TOUGH, SK_MIGHT };
    char title[24], line[24];
    int sk = turn[(level + 1) % 3], now = RaiseSkill(sk);       // level 2 is the first gained
    snprintf(title, sizeof(title), "Level %d", level);
    snprintf(line, sizeof(line), "%s %d", GH_SkillName(sk), now);
    GoneUp(title, line);
    GH_Log("Level %d. %s is up to %d.", level, GH_SkillName(sk), now);
}

// n: sixteenths of an XP that this skill has earned.
static void Practise(int sk, int n)
{
    static const char *const what[NUM_SK] = {
        "Your blades cut deeper.", "Your shots do more harm.", "Wands, staffs and relics do more.", "You can take more."
    };
    if (GH_Dawn())
        return;                     // nothing he does there is kept
    if (!ByUse())
        return;
    gh_run.use[sk] += n;
    while (gh_run.use[sk] >= 16 * SKILL_NEED(GH_Skill(sk)))
    {
        char title[24];
        gh_run.use[sk] -= 16 * SKILL_NEED(GH_Skill(sk));
        snprintf(title, sizeof(title), "%s %d", GH_SkillName(sk), RaiseSkill(sk));
        GoneUp(title, what[sk]);
        GH_Log("%s. %s", title, what[sk]);
        S_StartSound(NULL, sfx_getpow);
    }
}

// Runs saved when levels still asked may have picks waiting.
void GH_SpendPoints(void)
{
    s_up_turn = -100;
    while (gh_run.points > 0)
    {
        gh_run.points--;
        RaiseTrait(gh_run.level - gh_run.points);
    }
}

const char *GH_LevelUpTitle(void)
{
    int ago = gh_run.turns - s_up_turn;
    return ago >= 0 && ago <= (GH_Live() ? 2 : 1) ? s_up[0] : NULL;
}

const char *GH_LevelUpLine(void) { return GH_LevelUpTitle() ? s_up[1] : NULL; }

void GH_GiveXp(int n)
{
    gh_run.xp += n;
    while (gh_run.xp >= GH_XpFor(gh_run.level))
    {
        player_t *p = Pl();
        gh_run.xp -= GH_XpFor(gh_run.level);
        gh_run.level++;
        gh_run.maxhp += 6;
        if (p->health > 0) // a last blast can kill both sides; the dead don't heal
        {
            p->health += 6 + gh_run.maxhp / 8;
            if (p->health > gh_run.maxhp)
                p->health = gh_run.maxhp;
            if (p->mo)
                p->mo->health = p->health;
        }
        if (ByUse())
        {
            char title[24];
            snprintf(title, sizeof(title), "Level %d", gh_run.level);
            GoneUp(title, "You feel sturdier.");
            GH_Log("Level %d.", gh_run.level);
        }
        else
            RaiseTrait(gh_run.level);
        S_StartSound(NULL, sfx_getpow);
    }
}

void GH_OnKill(mobj_t *source, mobj_t *target)
{
    const gh_monster_t *m = GH_MonsterInfo(target->type);
    if (target->player)
        return;
    // Doom clears this partway through the fall; with the world paused the
    // body would block the cell until some turns had passed.
    target->flags &= ~MF_SOLID;
    if (target->type == MT_BARREL)
    {
        GH_Log("The barrel blows up.");
        return;
    }
    if (m == NULL)
        return;
    gh_run.kills++;
    GH_Log("The %s dies. +%d XP", m->name, m->xp);
    GH_GiveXp(m->xp);
    if (GH_HAS(PK_KIT) && Pl()->health > 0 && P_AproxDistance(target->x - Pl()->mo->x, target->y - Pl()->mo->y) - target->radius < 112 * FRACUNIT)
        Heal(6);
    GH_KeeperDies(target);
    GH_FallKill(target);
    if (source && source->player)
        GH_RelicKill(target);
    if (GH_HAS(PK_MAGNET) && !ByUse() && gh_run.kills % 3 == 0)
    {
        static const mobjtype_t for_ammo[NUMAMMO] = { MT_CLIP, MT_MISC22, MT_MISC20, MT_MISC18, MT_AMC1, MT_AMB1 };
        int a = weaponinfo[Pl()->readyweapon].ammo;
        if (a == am_noammo)
            a = am_clip;
        P_SpawnMobj(target->x, target->y, ONFLOORZ, for_ammo[a])->flags |= MF_DROPPED;
    }
    // Now and then a monster was carrying something.
    if (GH_MODE() == MODE_DESCENT && GH_Rnd(100) < 12)
    {
        static const mobjtype_t drops[] = { MT_CLIP, MT_MISC2, MT_MISC10, MT_MISC22, MT_AMC1, MT_AMB1 };
        mobj_t *mo = P_SpawnMobj(target->x, target->y, ONFLOORZ, drops[GH_Rnd(6)]);
        mo->flags |= MF_DROPPED;
    }
}

// ---------------------------------------------------------------------------
// Player attacks: replacements for Doom's weapon functions

extern fixed_t bulletslope;
void P_BulletSlope(mobj_t *mo);
void P_SetPsprite(player_t *player, int position, statenum_t stnum);
void P_CheckMissileSpawn(mobj_t *th);
boolean P_GiveAmmo(player_t *player, ammotype_t ammo, int num);
boolean P_GiveWeapon(player_t *player, weapontype_t weapon, boolean dropped);

static void LiveStrike(player_t *p, int wp, fixed_t range);

// Flesh in the way is hit; a miss flies on past it and strikes the wall.
static void Strike(player_t *p, int wp, fixed_t range)
{
    mobj_t *mo = p->mo, *t;
    fixed_t slope;

    if (GH_Live())
    {
        LiveStrike(p, wp, range);
        return;
    }
    gh_shot_done = 1;
    GH_Noise(wp == wp_fist ? 3 : wp == wp_chainsaw ? 8 : 14);
    if (s_weapons[wp].melee)
    {
        slope = P_AimLineAttack(mo, mo->angle, range);
    }
    else
    {
        P_BulletSlope(mo);
        slope = bulletslope;
    }
    t = linetarget;
    if (t == NULL)
    {
        P_LineAttack(mo, mo->angle, range, slope, 0);
        return;
    }
    if (t->type == MT_BARREL || GH_Rnd(100) < GH_HitChance(t))
    {
        int crit, dmg = PlayerDamage(wp, &crit);
        if (t->type != MT_BARREL)
            SayHit(t, dmg, crit);
        P_LineAttack(mo, mo->angle, range, slope, dmg);
        if (s_weapons[wp].melee)
            S_StartSound(mo, wp == wp_chainsaw ? sfx_sawhit : sfx_punch);
    }
    else
    {
        int flags = t->flags;
        GH_Log("You miss the %s.", GH_NameOf(t));
        t->flags &= ~MF_SHOOTABLE;
        P_LineAttack(mo, mo->angle + (GH_Rand() & 1 ? 1 : -1) * (ANG45 / 9), range, slope, 0);
        t->flags = flags;
        if (wp == wp_chainsaw)
            S_StartSound(mo, sfx_sawful);
    }
}

// Full speed: what is in the sights is hit. The shotgun throws seven pellets, so
// it is strong up close and weak far away, as in Doom.
static void LiveStrike(player_t *p, int wp, fixed_t range)
{
    mobj_t *mo = p->mo;
    angle_t an = GH_LiveAim(mo, range);
    fixed_t slope = P_AimLineAttack(mo, an, range);
    int crit, dmg = PlayerDamage(wp, &crit) * 3 / 2, i;

    gh_shot_done = 1;
    GH_Noise(wp == wp_fist ? 3 : wp == wp_chainsaw ? 8 : 14);
    if (linetarget == NULL)
        dmg = s_weapons[wp].melee ? 0 : dmg;
    if (wp == wp_shotgun)
    {
        for (i = 0; i < 7; i++)
            P_LineAttack(mo, an + (GH_RndDiff() << 18), range, slope, 1 + dmg * 2 / 7);
        return;
    }
    if (wp == wp_chaingun)
        an += GH_RndDiff() << 17;
    if (s_weapons[wp].melee)
    {
        if (linetarget == NULL)
        {
            if (wp == wp_chainsaw)
                S_StartSound(mo, sfx_sawful);
            return;
        }
        S_StartSound(mo, wp == wp_chainsaw ? sfx_sawhit : sfx_punch);
        mo->angle = an;
    }
    P_LineAttack(mo, an, range, slope, dmg);
}

static void Flash(player_t *p, int offset)
{
    P_SetMobjState(p->mo, S_PLAY_ATK2);
    P_SetPsprite(p, ps_flash, weaponinfo[p->readyweapon].flashstate + offset);
}

static void UseAmmo(player_t *p, int n)
{
    int a = weaponinfo[p->readyweapon].ammo;
    p->ammo[a] = p->ammo[a] > n ? p->ammo[a] - n : 0;
}

static void GHA_Punch(player_t *p, pspdef_t *psp)
{
    (void)psp;
    GH_RelicShot();
    Strike(p, wp_fist, MELEERANGE);
}

static void GHA_Saw(player_t *p, pspdef_t *psp)
{
    // The grinder's animation bites twice; only the first one counts.
    if (psp->state != &states[S_SAW1])
        return;
    GH_RelicShot();
    Strike(p, wp_chainsaw, MELEERANGE + 1);
}

static void GHA_FirePistol(player_t *p, pspdef_t *psp)
{
    (void)psp;
    GH_RelicShot();
    S_StartSound(p->mo, sfx_pistol);
    UseAmmo(p, 1);
    Flash(p, 0);
    Strike(p, wp_pistol, MISSILERANGE);
}

static void GHA_FireShotgun(player_t *p, pspdef_t *psp)
{
    (void)psp;
    GH_RelicShot();
    S_StartSound(p->mo, sfx_shotgn);
    UseAmmo(p, 1);
    Flash(p, 0);
    Strike(p, wp_shotgun, MISSILERANGE);
}

static void GHA_FireCGun(player_t *p, pspdef_t *psp)
{
    if (!p->ammo[am_clip])
        return;
    GH_RelicShot();
    S_StartSound(p->mo, sfx_pistol);
    UseAmmo(p, 1);
    Flash(p, psp->state - &states[S_CHAIN1]);
    Strike(p, wp_chaingun, MISSILERANGE);
}

static void Launch(mobj_t *mo, mobjtype_t type)
{
    angle_t an = mo->angle;
    if (GH_Live())
        mo->angle = GH_LiveAim(mo, 16 * 64 * FRACUNIT);
    P_SpawnPlayerMissile(mo, type);
    GH_RelicMissile((mobj_t *)thinkercap.prev, 1);      // the one just made
    mo->angle = an;
}

static void GHA_FireMissile(player_t *p, pspdef_t *psp)
{
    (void)psp;
    GH_RelicShot();
    UseAmmo(p, 1);
    Launch(p->mo, MT_ROCKET);
    GH_Noise(20);
    gh_shot_done = 1;
}

static void GHA_FirePlasma(player_t *p, pspdef_t *psp)
{
    (void)psp;
    GH_RelicShot();
    UseAmmo(p, 1);
    P_SetPsprite(p, ps_flash, weaponinfo[p->readyweapon].flashstate + (GH_Rand() & 1));
    Launch(p->mo, MT_PLASMA);
    GH_Noise(12);
    gh_shot_done = 1;
}

// Blasphemer's four, then Laestermaul's.

#define STAFF_REACH 120         // in turns this is two cells
#define BLADE_REACH 76          // and this one

// Can a sweep touch it?
static int Swept(mobj_t *mo, mobj_t *t, int reach)
{
    fixed_t d = P_AproxDistance(t->x - mo->x, t->y - mo->y) - t->radius;
    angle_t an = R_PointToAngle2(mo->x, mo->y, t->x, t->y) - mo->angle, wide = GH_Live() ? ANG45 : ANG45 / 4;
    return d <= reach * FRACUNIT && (an <= wide || an >= -wide)
        && t->z <= mo->z + mo->height + 32 * FRACUNIT && t->z + t->height >= mo->z - 24 * FRACUNIT
        && P_CheckSight(mo, t);
}

// One swing hits everything it touches.
static int Sweep(player_t *p, int wp, int reach)
{
    mobj_t *mo = p->mo;
    thinker_t *th;
    int hits = 0;

    gh_shot_done = 1;
    GH_Noise(5);
    P_SetMobjState(mo, S_PLAY_ATK2);
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
    {
        mobj_t *t = (mobj_t *)th;
        int dmg, crit;
        if (th->function.acp1 != (actionf_p1)P_MobjThinker || t == mo || !(t->flags & MF_SHOOTABLE)
         || t->health <= 0 || !Swept(mo, t, reach))
            continue;
        if (!GH_Live() && t->type != MT_BARREL && GH_Rnd(100) >= GH_HitChance(t))
        {
            GH_Log("You miss the %s.", GH_NameOf(t));
            continue;
        }
        dmg = PlayerDamage(wp, &crit);
        if (GH_Live())
            dmg = dmg * 3 / 2;
        if (t->type != MT_BARREL)
            SayHit(t, dmg, crit);
        if (t->flags & MF_NOBLOOD)
            P_SpawnPuff(t->x, t->y, t->z + t->height / 2);
        else
            P_SpawnBlood(t->x, t->y, t->z + t->height / 2, dmg);
        if (wp == wp_brand && t->type != MT_BARREL)
            t->gh.burn = BURN_TURNS;
        P_DamageMobj(t, mo, mo, dmg);
        hits++;
    }
    return hits;
}

void A_GhStaff(player_t *p, pspdef_t *psp)
{
    (void)psp;
    GH_RelicShot();
    if (Sweep(p, wp_staff, STAFF_REACH))
        S_StartSound(p->mo, sfx_stfhit);
}

void A_GhBlade(player_t *p, pspdef_t *psp)
{
    (void)psp;
    GH_RelicShot();
    S_StartSound(p->mo, Sweep(p, wp_blade, BLADE_REACH) ? sfx_bldhit : sfx_bldswg);
}

// Send a shot off at an angle; where something stands in line, up or down to it.
static void Loose(mobj_t *mo, mobjtype_t type, angle_t an)
{
    fixed_t slope = P_AimLineAttack(mo, an, 16 * 64 * FRACUNIT);
    mobj_t *th = P_SpawnMobj(mo->x, mo->y, mo->z + 32 * FRACUNIT, type);
    if (th->info->seesound)
        S_StartSound(th, th->info->seesound);
    th->target = mo;
    GH_RelicMissile(th, type == MT_BOLT);
    th->angle = an;
    th->momx = FixedMul(th->info->speed, finecosine[an >> ANGLETOFINESHIFT]);
    th->momy = FixedMul(th->info->speed, finesine[an >> ANGLETOFINESHIFT]);
    th->momz = linetarget ? FixedMul(th->info->speed, slope) : 0;
    P_CheckMissileSpawn(th);
}

void A_GhBrand(player_t *p, pspdef_t *psp)
{
    mobj_t *mo = p->mo;
    int hits, k;
    (void)psp;
    GH_RelicShot();
    hits = Sweep(p, wp_brand, BLADE_REACH);
    if (p->ammo[am_crystal] >= 3)
    {
        angle_t an = GH_Live() ? GH_LiveAim(mo, 16 * 64 * FRACUNIT) : mo->angle;
        UseAmmo(p, 3);
        GH_Noise(12);
        for (k = -1; k <= 1; k++)
            Loose(mo, MT_FLAME, an + k * (int)(ANG45 / 4));
    }
    else
        S_StartSound(mo, hits ? sfx_bldhit : sfx_bldswg);
}

static void Shoot(player_t *p, int ammo, int noise)
{
    GH_RelicShot();
    UseAmmo(p, ammo);
    P_SetMobjState(p->mo, S_PLAY_ATK2);
    GH_Noise(noise);
    gh_shot_done = 1;
}

void A_GhWand(player_t *p, pspdef_t *psp)
{
    (void)psp;
    Shoot(p, 1, 10);
    Launch(p->mo, MT_WBOLT);
}

void A_GhBow(player_t *p, pspdef_t *psp)
{
    mobj_t *mo = p->mo;
    angle_t an = GH_Live() ? GH_LiveAim(mo, 16 * 64 * FRACUNIT) : mo->angle;
    (void)psp;
    Shoot(p, 1, 6);             // quiet
    Loose(mo, MT_BOLT, an);
    Loose(mo, MT_BOLTS, an + ANG45 / 9);
    Loose(mo, MT_BOLTS, an - ANG45 / 9);
}

void A_GhScepter(player_t *p, pspdef_t *psp)
{
    (void)psp;
    Shoot(p, 2, 12);
    Launch(p->mo, MT_SHARD);
}

void A_GhOrb(player_t *p, pspdef_t *psp)
{
    (void)psp;
    Shoot(p, 3, 14);
    Launch(p->mo, MT_ORB);
}

void A_GhEye(player_t *p, pspdef_t *psp)
{
    (void)psp;
    Shoot(p, 1, 8);
    Launch(p->mo, MT_DRAIN);
}

// The orb leans towards the nearest creature it can see ahead of it.
void A_GhSeek(mobj_t *orb)
{
    thinker_t *th;
    mobj_t *best = NULL;
    fixed_t near = 14 * 64 * FRACUNIT, speed = orb->info->speed;
    angle_t to, lean = ANG45 / 5;
    if (!(orb->flags & MF_MISSILE))
        return;
    if (orb->target && !orb->target->player)        // somebody else's: it looks for him
        best = Pl()->health > 0 && P_CheckSight(orb, Pl()->mo) ? Pl()->mo : NULL;
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
    {
        mobj_t *t = (mobj_t *)th;
        fixed_t d;
        angle_t off;
        if (th->function.acp1 != (actionf_p1)P_MobjThinker || !(t->flags & MF_COUNTKILL) || t->health <= 0 || (orb->target && !orb->target->player))
            continue;
        d = P_AproxDistance(t->x - orb->x, t->y - orb->y);
        off = R_PointToAngle2(orb->x, orb->y, t->x, t->y) - orb->angle;
        if (d >= near || (off > ANG90 && off < ANG270) || !P_CheckSight(orb, t))
            continue;
        near = d;
        best = t;
    }
    if (best == NULL)
        return;
    if (best->player)
    {
        near = P_AproxDistance(best->x - orb->x, best->y - orb->y);
        speed = speed / 8 * GH_LIVE_BALL;
        lean = ANG45 / 18;
    }
    to = R_PointToAngle2(orb->x, orb->y, best->x, best->y) - orb->angle;
    if (to < ANG180)
        orb->angle += to < lean ? to : lean;
    else
        orb->angle -= -to < lean ? -to : lean;
    orb->momx = FixedMul(speed, finecosine[orb->angle >> ANGLETOFINESHIFT]);
    orb->momy = FixedMul(speed, finesine[orb->angle >> ANGLETOFINESHIFT]);
    orb->momz = (best->z + best->height / 2 - orb->z) / (near / speed + 1);
}

// What a weapon in the hand does while nothing happens. Only looks: it runs on the
// level's own clock, so it stands still when the world does.
int GH_IdleFrame(state_t *st)
{
    int s = st - states;
    if (s == S_BRAND || s == S_BRAND_UP || s == S_BRAND_DOWN)
        return leveltime / 4 % 3;
    if (s == S_SKSTF)
        return leveltime / 14 & 1;
    if (s == S_EYE)
    {
        int t = leveltime % 97;             // it blinks
        return t < 3 || (t >= 6 && t < 9) ? 1 : t < 6 ? 2 : 0;
    }
    return st->frame;
}

// The crystal breaks: splinters for every creature near it, never for the player.
void A_GhShatter(mobj_t *shard)
{
    thinker_t *th;
    if (shard->target && !shard->target->player)
        return;
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
    {
        mobj_t *t = (mobj_t *)th;
        int dmg;
        if (th->function.acp1 != (actionf_p1)P_MobjThinker || t->player || !(t->flags & MF_SHOOTABLE) || t->health <= 0
         || P_AproxDistance(t->x - shard->x, t->y - shard->y) - t->radius > 96 * FRACUNIT || !P_CheckSight(shard, t))
            continue;
        dmg = GH_Dice(2, 5) + gh_run.mod[wp_scepter];
        SAY("Splinters hit the %s for %d.", GH_NameOf(t), dmg);
        P_DamageMobj(t, shard->target, shard->target, dmg);
    }
}

// Once a turn: what the wand set alight burns on.
static void Burn(void)
{
    thinker_t *th;
    for (th = thinkercap.next; th != &thinkercap; th = th->next)
    {
        mobj_t *t = (mobj_t *)th, *fire;
        if (th->function.acp1 != (actionf_p1)P_MobjThinker || t->gh.burn <= 0)
            continue;
        if (t->health <= 0)
        {
            t->gh.burn = 0;
            continue;
        }
        fire = P_SpawnMobj(t->x, t->y, t->z + t->height * 2 / 3, MT_WBOLT);
        fire->flags &= ~MF_MISSILE;
        P_SetMobjState(fire, S_WBOLT_DIE2);
        s_burning = 1;
        {
            int dmg = GH_Dice(1, 4) + (ByUse() ? gh_run.lore : gh_run.aim) / 3 + t->gh.heat;
            if (t->gh.heat)
                GH_RelicTook(t, dmg);
            P_DamageMobj(t, Pl()->mo, Pl()->mo, dmg);
        }
        s_burning = 0;
        if (--t->gh.burn <= 0)
            t->gh.heat = 0;
    }
}

// ---------------------------------------------------------------------------
// Monster attacks: one replacement for all of Doom's attack functions

boolean P_CheckMeleeRange(mobj_t *actor);

// What a creature's claws do beside the harm.
static void Clawed(mobj_t *mo, int dmg)
{
    if ((mo->type != MT_GWRT && mo->type != MT_HUNT) || mo->health <= 0)
        return;
    mo->health += dmg;
    if (mo->health > GH_FullOf(mo))
        mo->health = GH_FullOf(mo);
}

static void Slow(mobj_t *ball)
{
    // Slower than Doom's, since the player is: there has to be time to step aside.
    ball->momx = ball->momx / 8 * GH_LIVE_BALL;
    ball->momy = ball->momy / 8 * GH_LIVE_BALL;
    ball->momz = ball->momz / 8 * GH_LIVE_BALL;
}

// The witch calls for help twice: when a third of her is gone, and when two are.
static void Call(mobj_t *mo)
{
    if (mo->type != MT_GWCH || mo->gh.called >= 2 || mo->health * 3 >= GH_FullOf(mo) * (2 - mo->gh.called)
     || !GH_CallUp(mo, MT_GWRT))
        return;
    mo->gh.called++;
    S_StartSound(mo, sfx_wchpai);
    GH_Log("The witch calls a wraith.");
}

// Something thrown; the witch throws three.
static void Throw(mobj_t *mo, mobj_t *t, int missile)
{
    mobj_t *ball = P_SpawnMissile(mo, t, missile);
    int k;
    if (GH_Live())
        Slow(ball);
    if (mo->type != MT_GWCH)
        return;
    for (k = -1; k <= 1; k += 2)
    {
        ball = P_SpawnMissile(mo, t, missile);
        ball->angle += k * (int)(ANG45 / 3);
        ball->momx = FixedMul(ball->info->speed, finecosine[ball->angle >> ANGLETOFINESHIFT]);
        ball->momy = FixedMul(ball->info->speed, finesine[ball->angle >> ANGLETOFINESHIFT]);
        if (GH_Live())
            Slow(ball);
    }
}

// Full speed: claws reach as far as in Doom, and bullets go where the monster
// points, give or take, so a player on the move is missed more often.
static void LiveMonsterAttack(mobj_t *mo, const gh_monster_t *m)
{
    mobj_t *t = mo->target;
    int d;
    // One that drifts over a rock can't claw what stands at the foot of it.
    int level = !(mo->flags & MF_FLOAT) || (mo->z < t->z + t->height && t->z < mo->z + mo->height);
    if (m->mdice && level && P_CheckMeleeRange(mo))
    {
        if (mo->type != MT_SERGEANT && mo->type != MT_SHADOWS)
            S_StartSound(mo, sfx_claw);
        d = DepthDamage(GH_Dice(m->mdice, m->msides));
        P_DamageMobj(t, mo, mo, d);
        Clawed(mo, d);
        return;
    }
    if (!m->rdice)
        return;
    if (m->missile >= 0)
    {
        Throw(mo, t, m->missile);
        return;
    }
    S_StartSound(mo, mo->type == MT_SHOTGUY ? sfx_shotgn : sfx_pistol);
    {
        int wide = gh_run.fx[FX_BLUR] > 0 ? 21 : 20;
        fixed_t slope = P_AimLineAttack(mo, mo->angle, MISSILERANGE);
        int dmg = DepthDamage(GH_Dice(m->rdice, m->rsides));    // rolled first: arguments have no set order
        P_LineAttack(mo, mo->angle + (GH_RndDiff() << wide), MISSILERANGE, slope, dmg);
    }
}

void GH_FoeStrikes(mobj_t *mo, mobj_t *t, int dice, int sides)
{
    if (t->player && !GH_Live() && !MonsterHits(mo, 5))
        GH_Log("The %s misses you.", GH_NameOf(mo));
    else
        P_DamageMobj(t, mo, mo, DepthDamage(GH_Dice(dice, sides)));
}

static void GHA_MonsterAttack(mobj_t *mo)
{
    mobj_t *t = mo->target;
    const gh_monster_t *m = GH_MonsterInfo(mo->type);
    int d;

    if (t == NULL || m == NULL || t->health <= 0)
        return;
    if (GH_IsKeeper(mo->type) && GH_BossStrikes(mo))
        return;
    A_FaceTarget(mo);
    Call(mo);
    if (GH_Live())
    {
        LiveMonsterAttack(mo, m);
        return;
    }
    d = CellDist(mo, t);
    // The tripod's animation fires three times: one kick, or two rockets.
    if (++mo->gh.shots > (m->mdice && d <= 1 ? 1 : 2))
        return;
    if (m->mdice && d <= 1)
    {
        int bite = mo->type == MT_SERGEANT || mo->type == MT_SHADOWS;
        if (!bite)
            S_StartSound(mo, sfx_claw);
        if (t->player && !MonsterHits(mo, 5))
        {
            GH_Log("The %s misses you.", m->name);
            return;
        }
        d = DepthDamage(GH_Dice(m->mdice, m->msides));
        P_DamageMobj(t, mo, mo, d);
        Clawed(mo, d);
        return;
    }
    if (!m->rdice)
        return;
    if (m->missile >= 0)
    {
        Throw(mo, t, m->missile);
        return;
    }
    S_StartSound(mo, mo->type == MT_SHOTGUY ? sfx_shotgn : sfx_pistol);
    if (!t->player || MonsterHits(mo, d > 4 ? -3 * (d - 4) : 0))
    {
        P_DamageMobj(t, mo, mo, DepthDamage(GH_Dice(m->rdice, m->rsides)));
    }
    else
    {
        int flags = t->flags;
        fixed_t slope = P_AimLineAttack(mo, mo->angle, MISSILERANGE);
        GH_Log("The %s misses you.", m->name);
        t->flags &= ~MF_SHOOTABLE;
        P_LineAttack(mo, mo->angle + (GH_Rand() & 1 ? 1 : -1) * (ANG45 / 9), MISSILERANGE, slope, 0);
        t->flags = flags;
    }
}

// Sleeping monsters wake through GH_MonstersWake (gh_monster.c), not Doom's A_Look.
static void GHA_Look(mobj_t *mo) { (void)mo; }

int GH_IsLookState(mobj_t *mo)
{
    return mo->state && mo->state->action.acp1 == (actionf_p1)GHA_Look;
}

// ---------------------------------------------------------------------------
// Patch Doom's tables

void A_Punch(); void A_Saw(); void A_FirePistol(); void A_FireShotgun(); void A_FireCGun();
void A_FireMissile(); void A_FirePlasma(); void A_Look();
void A_PosAttack(); void A_SPosAttack(); void A_TroopAttack(); void A_SargAttack();
void A_HeadAttack(); void A_BruisAttack(); void A_CyberAttack(); void A_SkullAttack();

void GH_InitRules(void)
{
    static const struct { void *from, *to; } swap[] = {
        { A_Punch, GHA_Punch }, { A_Saw, GHA_Saw }, { A_FirePistol, GHA_FirePistol },
        { A_FireShotgun, GHA_FireShotgun }, { A_FireCGun, GHA_FireCGun },
        { A_FireMissile, GHA_FireMissile }, { A_FirePlasma, GHA_FirePlasma },
        { A_Look, GHA_Look },
        { A_PosAttack, GHA_MonsterAttack }, { A_SPosAttack, GHA_MonsterAttack },
        { A_TroopAttack, GHA_MonsterAttack }, { A_SargAttack, GHA_MonsterAttack },
        { A_HeadAttack, GHA_MonsterAttack }, { A_BruisAttack, GHA_MonsterAttack },
        { A_CyberAttack, GHA_MonsterAttack }, { A_SkullAttack, GHA_MonsterAttack },
    };
    static int done = 0;
    int i, j;

    if (done)
        return;
    done = 1;
    GH_RelicInit();
    GH_KeeperInit();
    for (i = 0; i < NUMSTATES; i++)
        for (j = 0; j < (int)(sizeof(swap) / sizeof(swap[0])); j++)
            if ((void *)states[i].action.acv == swap[j].from)
            {
                states[i].action.acv = (actionf_v)swap[j].to;
                break;
            }
    for (i = 0; i < NUM_MONSTERS; i++)
    {
        mobjinfo_t *mi = &mobjinfo[s_monsters[i].type];
        mi->spawnhealth = s_monsters[i].hp;
        mi->painchance = s_monsters[i].pain;
        // Monsters with a claw but no Doom melee state use their ranged pose.
        if (s_monsters[i].mdice && mi->meleestate == S_NULL)
            mi->meleestate = mi->missilestate;
        if (!s_monsters[i].rdice)
            mi->missilestate = S_NULL;
    }
    mobjinfo[MT_BARREL].spawnhealth = 6;
}

// ---------------------------------------------------------------------------
// Items

int GH_TouchItem(mobj_t *special, player_t *p)
{
    int it = -1, wp = -1, n;

    switch (special->sprite)
    {
        case SPR_STIM: it = IT_STIM; break;
        case SPR_MEDI: it = IT_MEDKIT; break;
        case SPR_PSTR: it = IT_RAGE; break;
        case SPR_PINS: it = IT_BLUR; break;
        case SPR_PINV: it = IT_WARD; break;
        case SPR_SUIT: it = IT_SUIT; break;
        case SPR_PVIS: it = IT_SIGHT; break;
        case SPR_PMAP: it = IT_MAP; break;
        case SPR_RSKU: it = IT_FIRE; break;
        case SPR_BSKU: it = IT_FROST; break;
        case SPR_YSKU: it = IT_BLINK; break;
        case SPR_BON1:
            if (p->health >= gh_run.maxhp)
                return -1;
            p->health += 6;
            if (p->health > gh_run.maxhp)
                p->health = gh_run.maxhp;
            p->mo->health = p->health;
            GH_Log("You drink a health potion.");
            return 1;
        case SPR_SOUL:
            gh_run.maxhp += 10;
            p->health = p->mo->health = gh_run.maxhp;
            GH_Log("A soul orb! Health restored, and +10 for good.");
            return 1;
        case SPR_ARM1: case SPR_ARM2:
        {
            int cls = special->sprite == SPR_ARM1 ? 1 : 2, pts = cls == 1 ? 60 : 100;
            if (p->armorpoints >= pts)
                return -1;
            p->armortype = cls;
            p->armorpoints = pts;
            GH_Log(cls == 1 ? "You put on a green vest." : "You put on red plate armor.");
            return 1;
        }
        case SPR_BON2:
            if (p->armorpoints >= 100)
                return -1;
            p->armorpoints += 5;
            if (!p->armortype)
                p->armortype = 1;
            GH_Log("You strap on an armor scrap.");
            return 1;
        case SPR_PIST: wp = wp_pistol; break;
        case SPR_SHOT: wp = wp_shotgun; break;
        case SPR_MGUN: wp = wp_chaingun; break;
        case SPR_LAUN: wp = wp_missile; break;
        case SPR_PLAS: wp = wp_plasma; break;
        case SPR_CSAW: wp = wp_chainsaw; break;
        case SPR_WSTF: wp = wp_staff; break;
        case SPR_WGWN: wp = wp_wand; break;
        case SPR_WBOW: wp = wp_crossbow; break;
        case SPR_WBLS: wp = wp_scepter; break;
        case SPR_WBLD: wp = wp_blade; break;
        case SPR_WBRN: wp = wp_brand; break;
        case SPR_WSKS: wp = wp_skull; break;
        case SPR_WEYE: wp = wp_eye; break;
        case SPR_AMC1:
            if (!P_GiveAmmo(p, am_bolt, 1))
                return -1;
            GH_Log("You pick up a bundle of bolts.");
            return 1;
        case SPR_AMB1:
            if (!P_GiveAmmo(p, am_crystal, 1))
                return -1;
            GH_Log("You pick up a crystal.");
            return 1;
        default: return GH_RelicTouch(special);
    }
    if (it >= 0)
    {
        gh_run.bag[it]++;
        GH_Log("You pack a %s.", s_items[it].name);
        return 1;
    }
    n = GH_ArmsTouch(special, wp);
    if (n)
        return n;
    // A second copy of a weapon is parts for the first, if it wasn't dropped.
    if (p->weaponowned[wp] && !(special->flags & MF_DROPPED) && gh_run.mod[wp] < 5)
    {
        gh_run.mod[wp]++;
        P_GiveAmmo(p, weaponinfo[wp].ammo, 2);
        GH_Log("You upgrade your %s to +%d.", s_weapons[wp].name, gh_run.mod[wp]);
        return 1;
    }
    if (wp >= wp_staff || wp == wp_pistol)
    {
        if (!P_GiveWeapon(p, wp, (special->flags & MF_DROPPED) != 0))
            return -1;
        GH_Log("You take the %s.", s_weapons[wp].name);
        S_StartSound(NULL, sfx_wpnup);
        return 1;
    }
    return 0; // Doom's own weapon pickup
}

static int Visible(mobj_t *mo)
{
    return mo->health > 0 && P_CheckSight(Pl()->mo, mo);
}

int GH_Mend(int n) { return Heal(n); }

static int Heal(int n)
{
    player_t *p = Pl();
    int before = p->health;
    if (before <= 0 || before >= gh_run.maxhp)      // what a relic or a blast does after his death can't help him
        return 0;
    p->health = before + n > gh_run.maxhp ? gh_run.maxhp : before + n;
    p->mo->health = p->health;
    return p->health - before;
}

int GH_UseItem(int it)
{
    player_t *p = Pl();
    thinker_t *th;
    int n = 0;

    if (it < 0 || it >= NUM_IT || gh_run.bag[it] <= 0 || !GH_GridActive())
        return 0;
    switch (it)
    {
        case IT_STIM: case IT_MEDKIT:
            n = Heal(it == IT_STIM ? 14 + GH_Dice(1, 11) : 39 + GH_Dice(1, 21));
            if (!n)
            {
                GH_Log("You are not hurt.");
                return 0;
            }
            GH_Log("The %s heals you for %d.", s_items[it].name, n);
            break;
        case IT_RAGE:  gh_run.fx[FX_RAGE] += 20; GH_Log("Your blood boils."); break;
        case IT_BLUR:  gh_run.fx[FX_BLUR] += 20; GH_Log("Your outline blurs."); break;
        case IT_WARD:  gh_run.fx[FX_WARD] += 15; GH_Log("A ward settles over you."); break;
        case IT_SUIT:  gh_run.fx[FX_SUIT] += 60; GH_Log("You seal the hazard suit."); break;
        case IT_SIGHT: gh_run.fx[FX_SIGHT] += 30; GH_Log("Everything sharpens."); break;
        case IT_MAP:
            if (p->powers[pw_allmap])
            {
                GH_Log("You already have a map of this floor.");
                return 0;
            }
            p->powers[pw_allmap] = 1;
            GH_Log("You study the map of this floor.");
            break;
        case IT_FIRE: case IT_FROST:
            for (th = thinkercap.next; th != &thinkercap; th = th->next)
            {
                mobj_t *mo = (mobj_t *)th;
                if (th->function.acp1 != (actionf_p1)P_MobjThinker
                 || GH_MonsterInfo(mo->type) == NULL || !Visible(mo))
                    continue;
                n++;
                if (it == IT_FROST)
                {
                    mo->gh.frozen = 4;
                    continue;
                }
                {
                    int dmg = GH_Dice(4, 6) + 2 * gh_run.depth;
                    P_ExplodeMissile(P_SpawnMobj(mo->x, mo->y, mo->z + 32 * FRACUNIT, MT_TROOPSHOT));
                    GH_Log("Fire burns the %s for %d.", GH_NameOf(mo), dmg);
                    P_DamageMobj(mo, p->mo, p->mo, dmg);
                }
            }
            if (!n)
            {
                GH_Log("There is no monster in sight.");
                return 0;
            }
            if (it == IT_FROST)
                GH_Log("Frost holds %d monster%s in place.", n, n == 1 ? "" : "s");
            S_StartSound(p->mo, it == IT_FIRE ? sfx_firxpl : sfx_getpow);
            break;
        case IT_BLINK:
            if (!GH_Blink())
            {
                GH_Log("There is nowhere to jump to.");
                return 0;
            }
            GH_Log("The world folds. You are somewhere else.");
            break;
    }
    gh_run.bag[it]--;
    if (it != IT_FIRE && it != IT_FROST && it != IT_BLINK)
        S_StartSound(p->mo, sfx_itemup);
    return 1;
}

// ---------------------------------------------------------------------------
// The run

void GH_NewRun(int mode, unsigned int seed)
{
    memset(&gh_run, 0, sizeof(gh_run));
    s_up_turn = s_note_turn = -100;
    GH_ForgetPlaces();
    gh_run.active = 1;
    gh_run.mode = mode;
    gh_run.depth = 1;
    gh_run.seed = seed ? seed : 1;
    gh_run.level = 1;
    gh_run.might = gh_run.aim = gh_run.tough = gh_run.lore = 3;
    gh_run.maxhp = 80;
    gh_run.look = MOON_OCHRE;
    gh_run.been = 1 << MOON_OCHRE;
    if (GH_MODE() == MODE_REACH)
        GH_FallLand();
    GH_SeedRand(seed * 2654435761u + 12345);
    GH_LogClear();
    // The level itself is built when the engine asks for it (GH_PrepareLevel).
    G_DeferedInitNew(sk_medium, 1, 1);
}

void GH_FloorStarted(void)
{
    player_t *p = Pl();
    if (!gh_run.active)
        return;
    if (gh_run.turns == 0 && gh_run.depth == 1 && gh_run.moon == 0)
    {
        p->health = p->mo->health = gh_run.maxhp;
        p->ammo[am_clip] = GH_Live() ? 80 : 40;
        if (GH_Dawn())
        {
            GH_DawnLand();
            return;
        }
        GH_Log(GH_MODE() == MODE_GATEHOUSE
               ? "The gatehouse. Find the blue key, then the way down."
               : GH_MODE() == MODE_REACH
               ? "Ochre Reach. The outpost to the north is locked up."
               : "You climb down into the hollow.");
        if (GH_MODE() == MODE_REACH)
            GH_Log("Its key went into the cave in the crater's wall.");
    }
    else
    {
        p->mo->health = p->health;
        if (GH_MODE() != MODE_REACH)
            GH_Log("Floor %d.", gh_run.depth);
        else if (gh_run.place == PLACE_SURFACE)
        {
            if (GH_LastMoon())
                GH_Log("%s. No light here. Follow the fires.", gh_moons[gh_run.look].name);
            else
                GH_Log("%s. The light stands over the vault.", gh_moons[gh_run.look].name);
            GH_Log("There is a cave, if you want one.");
        }
    }
    if (GH_MODE() == MODE_REACH && gh_run.place != PLACE_SHIP)
    {
        if (gh_run.place != PLACE_SURFACE || GH_LastMoon())
            GH_ShipLend();          // a test level begins under the ground
        GH_FallNote();
        GH_FallArrive(1);
        GH_AheadLand();
    }
}

void GH_NextFloor(void)
{
    if (GH_MODE() == MODE_REACH && gh_run.moon < GH_GAME_MOONS - 1)
    {
        // Off this moon: the ship is seen leaving, then he is aboard it.
        if (!GH_Lift() && !GH_SceneLeave())
            GH_LeaveMoon();
        return;
    }
    if (GH_MODE() == MODE_REACH)
    {
        GH_FlyHome();
        return;
    }
    if (GH_MODE() != MODE_DESCENT || gh_run.depth >= GH_LAST_FLOOR)
    {
        gh_run.over = 2;
        GH_Log("You made it out.");
        return;
    }
    gh_run.depth++;
    S_StartSound(NULL, sfx_telept);
    G_PlayerFinishLevel(consoleplayer);
    Heal(gh_run.maxhp / (GH_Live() ? 2 : 8));
    gamemap = gh_run.depth > 9 ? 9 : gh_run.depth;
    gameaction = ga_loadlevel;
}

static void NewPlace(int place)
{
    player_t *p = Pl();
    GH_ForgetPlaces();
    gh_run.place = place;
    gh_run.opened = gh_run.spent = gh_run.still = gh_run.wrath = gh_run.cool = 0;
    G_PlayerFinishLevel(consoleplayer);
    if (place == PLACE_SHIP)
        p->health = gh_run.maxhp;               // a bunk and a hot meal
    if (p->mo)
        p->mo->health = p->health;
    gameaction = ga_loadlevel;
}

void GH_LeaveMoon(void)
{
    GH_FallLeave();
    gh_run.moon++;
    gh_run.stop = (gh_run.falls & 255) << 8;
    NewPlace(PLACE_SHIP);
}

// The ship is seen leaving the last moon, and what it leaves behind.
void GH_FlyHome(void)
{
    if (GH_Lift())
        return;
    if (GH_SceneHome())
        return;
    GH_FallLeave();
    gh_run.over = 2;
    GH_SaveDelete();
    GH_UiOpen(UI_WON);
}

// All seven again, and what lives there is harder. What he has learned he keeps; what he
// carries he doesn't.
void GH_WalkOn(void)
{
    gh_run_t was = gh_run;
    player_t *p = Pl();
    int i, n = 0;
    was.arms[0] = was.arms[1] = 0;
    for (i = 0; i < NUMWEAPONS; i++)
        if (i != wp_fist && p->weaponowned[i] && n < 2)
            was.arms[n++] = i + 1;
    was.carried = 0;
    for (i = 0; i < 12; i++)
        if (was.relic[i / 3] == i % 3 + 1 || was.lost[i] || was.taken == i + 1)
            was.carried |= 1 << i;
    GH_NewRun(was.mode, was.seed * 2654435761u + 77);
    gh_run.cycle = was.cycle + 1;
    gh_run.arms[0] = was.arms[0];
    gh_run.arms[1] = was.arms[1];
    gh_run.carried = was.carried;
    gh_run.level = was.level;
    gh_run.xp = was.xp;
    gh_run.might = was.might;
    gh_run.aim = was.aim;
    gh_run.tough = was.tough;
    gh_run.lore = was.lore;
    memcpy(gh_run.use, was.use, sizeof(gh_run.use));
    gh_run.maxhp = was.maxhp;
    gh_run.kills = was.kills;
    GH_SceneArm();
}

void GH_LandOn(int look)
{
    gh_run.prev = gh_run.look + 1;
    gh_run.look = look;
    gh_run.been |= 1 << look;
    GH_FallLand();
    NewPlace(PLACE_SURFACE);
    GH_SceneArm();
}

int GH_LastMoon(void) { return GH_MODE() == MODE_REACH && gh_run.moon >= GH_GAME_MOONS - 1; }

// Where somebody has stopped before him. Each place says a little, and only once; what
// lies there is in Camp (gh_moon.c), Leavings (gh_outdoor.c) and Hall (gh_vault.c).
static void AtCamp(void)
{
    static const char *const say[GH_GAME_MOONS][2] = {
        { "A body", "Not one of the crew. The suit is a salvager's." },
        { "The survey's maps", "Nine of them, of one vault. No two agree." },
        { "Recorded today", "" },
        { "The seventh surveyor", "Dead for years. That is the whole crew." },
        { "A warm fire", "" },
        { "Nobody is here", "The fire was laid for two." },
        { "", "" },
    };
    int at = gh_run.moon % GH_GAME_MOONS;
    char line[64];
    if (GH_LastMoon())
        return;                     // that one needs no words (gh_ahead.c)
    if (gh_run.camp >> gh_run.moon & 1)
        return;
    gh_run.camp |= 1 << gh_run.moon;
    snprintf(line, sizeof(line), "%s", say[at][1]);
    if (at == 2)
        snprintf(line, sizeof(line), "\"%s was easy. On to the next.\"", gh_run.prev ? gh_moons[gh_run.prev - 1].name : "That one");
    if (at == 4)
        snprintf(line, sizeof(line), "A %s stands beside it, worn like yours.", GH_WeaponName(GH_AheadLeft() >= 0 ? GH_AheadLeft() : wp_pistol));
    GH_Notice(say[at][0], line);
    GH_Log("%s. %s", say[at][0], line);
}

void GH_CheckExit(void)
{
    mobj_t *mo = Pl()->mo;
    int cx = GH_CellOf(mo->x, 0), cy = GH_CellOf(mo->y, 1);
    int feat = cx >= 0 && cy >= 0 && cx < gh_map.w && cy < gh_map.h ? gh_map.c[cy][cx].feat : FEAT_NONE;
    if (GH_Dawn())
        return;                     // no way out of that
    if (feat == FEAT_EXIT)
        GH_NextFloor();
    else if (feat == FEAT_GATE && GH_GateHere(cx, cy) >= 0)
        GH_Travel(GH_GateHere(cx, cy));
    else if (feat == FEAT_CAMP)
        AtCamp();
    else if (feat == FEAT_BRINK)
        GH_Notice("Deeper", "Die down there, and you lose all this moon gave you.");
    else if (feat == FEAT_LAMP)
        GH_AheadLight();
    else if (feat == FEAT_SIGNON)
        GH_Notice("Walk on", "Seven more, harder. Skills stay, gear does not.");
    else if (feat == FEAT_SIGNHOME)
        GH_Notice("Fly home", "The ship is waiting. This is the end of it.");
    else if (feat == FEAT_ON)
    {
        if (!GH_SceneOn())
            GH_WalkOn();
    }
    else if (feat == FEAT_HOME)
        GH_FlyHome();
}

void GH_EndTurn(void)
{
    player_t *p = Pl();
    int cx = GH_CellOf(p->mo->x, 0), cy = GH_CellOf(p->mo->y, 1), i;
    int feat = 0;

    gh_run.turns++;
    if (cx >= 0 && cy >= 0 && cx < gh_map.w && cy < gh_map.h)
        feat = gh_map.c[cy][cx].feat;
    if (feat == FEAT_HAZARD && gh_run.fx[FX_SUIT] <= 0 && p->health > 0)
    {
        int d = GH_Dice(1, 4) + gh_run.depth;
        GH_Log("The floor burns you for %d.", d);
        if (d >= p->health)
            snprintf(gh_run.killer, sizeof(gh_run.killer), "the floor");
        s_raw = 1;
        P_DamageMobj(p->mo, NULL, NULL, d);
        s_raw = 0;
    }
    for (i = 0; i < NUM_FX; i++)
        if (gh_run.fx[i] > 0 && --gh_run.fx[i] == 0)
        {
            static const char *const over[NUM_FX] = {
                "The rage leaves you.", "Your outline settles.", "The ward fades.",
                "The hazard suit gives out.", "Your sight dims.", ""
            };
            GH_Log("%s", over[i]);
        }
    if (p->health > 0)
        Burn();
    GH_FallTurn();
    // Doom's own power timers only drive how things look.
    p->powers[pw_infrared] = gh_run.fx[FX_SIGHT] > 0 ? 100000 : 0;
    p->powers[pw_invisibility] = gh_run.fx[FX_BLUR] > 0 ? 100000 : 0;
    if (p->health <= 0)
        return;
    if (!GH_Live())         // full speed looks every tic
    {
        GH_ArmsTurn();
        GH_CheckExit();
    }
}
