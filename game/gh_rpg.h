// Gridhollow RPG rules: stats, dice, XP, items, effects and the message log.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.

#ifndef GH_RPG_H
#define GH_RPG_H

struct mobj_s;
struct player_s;

enum { MODE_GATEHOUSE, MODE_DESCENT, MODE_REACH, MODE_BASE = 15, MODE_LIVE = 16 };   // saved: add new ones before MODE_BASE
// MODE_LIVE is added to a level's own mode for a run at full speed (gh_live.c).
#define GH_MODE() (gh_run.mode & MODE_BASE)
#define GH_LAST_FLOOR 6      // floors in a Descent run; the last one has the boss

// Things carried in the bag. Pickup sprites are Freedoom's.
enum
{
    IT_STIM, IT_MEDKIT, IT_RAGE, IT_BLUR, IT_WARD, IT_SUIT, IT_SIGHT, IT_MAP,
    IT_FIRE, IT_FROST, IT_BLINK, NUM_IT
};

// Timed effects, in turns.
enum { FX_RAGE, FX_BLUR, FX_WARD, FX_SUIT, FX_SIGHT, FX_FROST, NUM_FX };

// What a death under the beacon takes him back to. Skills and levels are his to keep.
typedef struct
{
    int known;               // 0: a run from before this was kept
    int rack[12], relic[4], rank[4], when[12];
    int arms;                // a bit for each weapon
    int mod[17], ammo[6], bag[NUM_IT], armor, armortype;
} gh_had_t;

typedef struct
{
    int active;              // a run is in progress
    int mode, depth;
    unsigned int seed;
    int level, xp, points;   // points: unused, kept for old saves
    int might, aim, tough;
    int maxhp;
    int bag[NUM_IT];
    int fx[NUM_FX];
    int mod[17];             // weapon quality, by weapontype_t (13 in save version 2, 9 in 1)
    int kills, turns, potions;
    int over;                // 0 playing, 1 died, 2 won
    int hp_at_floor;         // set when a floor starts, for the first tic
    char killer[24];
    // From save version 4 on. New fields go at the end (RunSize in gh_save.c).
    int place;               // PLACE_*: on the surface or in which cave (gh_place.h)
    int opened;              // a bit for each place whose far way out has been used
    int relic[4], rank[4];   // worn: EL_* by RL_*, and how often it was found again (gh_relic.h)
    int still;               // tics the player has stood still
    int lastx, lasty;        // where he was a tic ago
    int markx, marky;        // where he last left a fire
    // From save version 5 on.
    int moon;                // moons left behind: 0 on the first
    int look;                // which moon this is (MOON_* in gh_moon.h)
    int been;                // a bit for each moon he has been to
    int perks;               // PK_*, a bit each
    int stop;                // what is done at this stop of the ship (gh_ship.c)
    int said;                // answers given over the radio, a bit each
    int rack[12];            // relics he owns: 0 no, else 1 + how often found again; by RL_* x 3 + EL_* - 1
    int falls;               // times he died and came to aboard the ship
    int spent;               // the second heart has beaten on this moon
    int hurt;                // when he was last hit
    int camp;                // camps found
    // From save version 6 on (the first eight stood empty in version 5).
    int lore;                // beside might, aim and tough
    int use[4];              // towards the next rise of each skill, by SK_*
    int offer;               // the relics in this moon's cave (GH_RelicOffer); 0: those of the crater cave
    int cool;                // the turn from which the hoar plate works again
    int wrath;               // the turn until which the book of grudges lasts
    int sip;                 // hundredths of a health point the chalice still owes
    int spare[8];
    // From save version 7 on: the deep vault, the marks, and what a death costs (gh_fall.c).
    int marks;               // new relics taken on this moon
    int wake;                // WAKE_*: where he goes on after a death on this moon
    int shift;               // how often what lies ahead has moved its rooms, on this moon
    int deaths;              // on all moons
    int taken, takenrank;    // what waits in the vault, one more than RL_* x 3 + EL_* - 1, and its gh_run.rack
    int thief;               // and the mobjtype_t that wears it
    int lost[12];            // relics left behind for good, as in gh_run.rack
    int found, when[12];     // in which order he got what he has
    int lone;                // the two relics that stand alone: on the surface, and in the vault (four bits each)
    int below;               // the three under the beacon, as in gh_run.offer
    int hunt;                // turns until the hunter comes; 0: nothing hunts him
    int chill;               // tics he still walks slowly
    int fell, stole;         // for the screen after a death: FELL_*, and what it cost (one more than ...)
    gh_had_t had;            // what he had when he landed
    int dug;                 // gh_run.shift when this moon's cave was last drawn anew
    int took, bare;          // BARE_*: relics of this moon he has had; and those that were gone when a place was drawn
    int met;                 // the keeper has seen him
    int spare2[4];
    // From save version 8 on: the way through all seven, and what comes after it.
    int cycle;               // how often he has walked on past the last beacon
    int lit;                 // the beacon of this moon burns
    int prev;                // the moon before this one, one more than MOON_*
    int arms[2], carried;    // from one round to the next: his weapons (one more than wp_*); carried is no longer used
    int told;                // no longer used
    int dawn;                // DAWN_*: how the game began (gh_dawn.c)
    int spare3[8];
} gh_run_t;


enum { BARE_CAVE = 1, BARE_LONE = 2, BARE_VAULT = 4, BARE_DEEP = 8 };
enum { WAKE_PAD, WAKE_HATCH, WAKE_VAULT };
enum { FELL_NONE, FELL_OPEN, FELL_UNDER, FELL_BELOW };

extern gh_run_t gh_run;

// What the ship's workbench can do to his kit, once each. Saved: new ones go at the end.
// Skills. On the moons each rises by use: Might with blades, Aim with guns and bows, Lore
// with wands, staffs and relics, Toughness with harm lived through. (On the test levels every
// character level raises one of the first three in turn, as it always did.)
enum { SK_MIGHT, SK_AIM, SK_LORE, SK_TOUGH, NUM_SK };
int GH_Skill(int sk);
const char *GH_SkillName(int sk);
int GH_Skilled(int sk);                 // percent: what a skill makes of the harm it governs
int GH_BestSkill(void);
int GH_WeaponSkill(int wp);

enum { PK_FUSE, PK_POCKETS, PK_HEART, PK_MAGNET, PK_HEAVY, PK_FIRST, PK_PLATE, PK_KIT, NUM_PK };
const char *GH_PerkName(int pk);
const char *GH_PerkHelp(int pk);
void GH_TakePerk(int pk);
#define GH_HAS(pk) (gh_run.perks >> (pk) & 1)
#define GH_GAME_MOONS 7      // moons in a game, the first one included
int GH_LastMoon(void);       // this is the seventh

// Randomness for rules: one seeded stream, saved with the run.
unsigned int GH_Rand(void);
void GH_SeedRand(unsigned int seed);
unsigned int GH_RandState(void);
int GH_Rnd(int n);                      // 0..n-1
int GH_RndDiff(void);                   // -255..255, mostly near 0; same order on every machine
int GH_Dice(int count, int sides);

// Monster table.
typedef struct
{
    int type;                // mobjtype_t
    const char *name;
    int hp, def, atk;
    int mdice, msides;       // melee damage, 0 = no melee
    int rdice, rsides;       // ranged damage, 0 = no ranged attack
    int missile;             // mobjtype_t of what it throws, -1 = bullets
    int speed;               // energy per turn (8 = one action)
    int xp, pain;            // pain: chance out of 256 to lose an action when hit
    int doors;               // can open unlocked doors
    int ednum;               // Doom editor number
} gh_monster_t;

const gh_monster_t *GH_MonsterInfo(int mobjtype);
const char *GH_NameOf(struct mobj_s *mo);

const char *GH_ItemName(int it);
const char *GH_ItemHelp(int it);
const char *GH_WeaponName(int wp);
const char *GH_WeaponHelp(int wp);
int GH_HandHarm(int tics);              // what the weapon in his hand does in that time, before skill; never less than a pistol
int GH_WeaponHarm(int wp, int tics);
int GH_ShotCost(int wp);                // ammo a shot needs; 0 if it can do without
int GH_MoonTough(void);                  // percent: how much more the creatures here take than on the test levels
int GH_XpFor(int level);                // XP needed to go from level to level+1
int GH_HitChance(struct mobj_s *target); // player's chance with the current weapon, percent

void GH_FoeStrikes(struct mobj_s *mo, struct mobj_s *t, int dice, int sides);   // a blow of its own, rolled as every other
void GH_InitRules(void);                // patch Doom's tables once at start-up
void GH_NewRun(int mode, unsigned int seed);
void GH_FloorStarted(void);             // the player stands on a new floor
void GH_EndTurn(void);                  // a turn that took time is over
void GH_CheckExit(void);                // go down if the player stands on the red pad
void GH_SpendPoints(void);              // after loading: picks an older save left waiting
const char *GH_LevelUpTitle(void);      // what has just gone up ("Level 4", "Aim 6"), or NULL
const char *GH_LevelUpLine(void);       // and a line about it
void GH_Notice(const char *title, const char *line); // large, over the view, for a moment
const char *GH_NoticeTitle(void);       // NULL when there is none
const char *GH_NoticeLine(void);
void GH_Scorch(struct mobj_s *t, int damage, int burn); // harm that comes from no side; burn: turns it burns on
void GH_Ignite(struct mobj_s *t, int burn, int heat);   // sets it alight; heat: how much worse than a wand's fire
int GH_Mend(int n);                     // gives him back up to n health; how much it was
int GH_UseItem(int it);                 // 1 if used (takes a turn)
void GH_GiveXp(int n);
void GH_NextFloor(void);
void GH_LeaveMoon(void);                // the ship is up and away: on to it
void GH_LandOn(int look);               // down to that moon
void GH_FlyHome(void);                  // the end of it
void GH_KeepRound(const gh_run_t *was);  // in a run just begun: what he keeps from one round to the next
void GH_StartAgain(void);              // the other ship, once he has said yes (UI_AGAIN)
void GH_WalkOn(void);                   // or the beginning: all seven again, harder, with what he has learned

// Set when the player's weapon has gone off this turn; monsters act after it.
extern int gh_shot_done;

// Message log.
void GH_Log(const char *fmt, ...);
const char *GH_LogLine(int back, int *turn); // 0 = newest; NULL past the end
int GH_LogCount(void);
void GH_LogClear(void);
void GH_LogRestore(const char *line, int turn);

// Engine hooks (engine/p_inter.c).
int GH_OnDamage(struct mobj_s *target, struct mobj_s *inflictor,
                struct mobj_s *source, int damage);
void GH_OnKill(struct mobj_s *source, struct mobj_s *target);
int GH_TouchItem(struct mobj_s *special, struct player_s *player); // 1 taken, 0 not ours, -1 leave it

#endif
