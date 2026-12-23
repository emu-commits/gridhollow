// Gridhollow grid monster turns.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.

#ifndef GH_MONSTER_H
#define GH_MONSTER_H

struct mobj_s;

// Tuning.
#define GH_ACT_COST        8   // energy per action; a monster gains its Doom speed each turn
                               // (most monsters 8 = one action a turn, demons 10, bosses more)
#define GH_MAX_ACTS        2   // most actions a monster takes in one player turn
#define GH_ATTACK_TICS     4   // attack frames play at most this many tics each in grid mode
#define GH_ATTACK_TIMEOUT 35   // stop waiting for an attack animation after this many tics
#define GH_MAP_RADIUS     16   // path map covers this many cells around the player

// Engine hooks (engine/p_enemy.c).
// A_Chase: returns 1 if the grid brain handles this monster (A_Chase must return).
int GH_MonsterChase(struct mobj_s *actor);
// P_CheckMeleeRange: -1 = not in grid mode, else 1 if the target is in the next cell over.
int GH_MeleeRange(struct mobj_s *actor);

// Turn engine hooks (game/gh_turn.c).
void GH_MonstersNewLevel(void);   // player (re)spawned: reset the test monster and RNG
void GH_MonstersBeginTurn(void);  // the player started an action that takes time
void GH_MonstersTic(void);        // a world tic is about to run during a turn
int GH_MonstersSettled(void);     // 1 when no monster is moving or mid-attack

// Smoke test read-outs and helpers.
int GH_MonsterDebug(int what);
int GH_MonsterTestOp(int op, int arg);

#endif
