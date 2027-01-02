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
#define GH_ACT_COST        8   // energy per action; a monster gains its speed each turn
                               // (most monsters 8 = one action a turn, worms 10, deadflares 12)
#define GH_MAX_ACTS        2   // most actions a monster takes in one player turn
#define GH_ATTACK_TICS     4   // attack frames play at most this many tics each in grid mode
#define GH_ATTACK_TIMEOUT 35   // stop waiting for an attack animation after this many tics
#define GH_GIVE_UP        14   // turns without seeing or hearing the player before it sleeps again

// Engine hooks (engine/p_enemy.c).
// A_Chase: returns 1 if the grid brain handles this monster (A_Chase must return).
int GH_MonsterChase(struct mobj_s *actor);
// P_CheckMeleeRange: -1 = not in grid mode, else 1 if the target is in the next cell over.
int GH_MeleeRange(struct mobj_s *actor);

// Heights (engine/p_mobj.c, both paces).
int GH_FloatStep(struct mobj_s *mo);    // how far a flyer rises or sinks in this tic
int GH_BodySettle(struct mobj_s *mo);   // a body held up by an edge lets go of it; 1 if it did

// Turn engine hooks (game/gh_turn.c).
void GH_MonstersNewLevel(void);   // player (re)spawned: reset the test monster and RNG
void GH_MonstersBeginTurn(void);  // the player started an action that takes time
void GH_MonstersTic(int hold);    // a world tic is about to run; hold: nobody new acts yet
int GH_MonstersSettled(void);     // 1 when no monster is moving or mid-attack
struct mobj_s *GH_SpawnFoe(int cx, int cy, int type, int awake);    // in the middle of this cell; NULL if it doesn't fit
int GH_CallUp(struct mobj_s *mo, int type); // one of these appears beside it; 0 if there is no room
void GH_MonstersWake(void);       // end of a turn: who notices the player
void GH_MonstersLiveTic(int tic);  // full speed (gh_live.c): the frozen stay frozen
void GH_Noise(int cells);         // the player made a noise this turn

// Shared walking helpers, in cells.
int GH_DoorClosed(int x, int y);
int GH_WalkDistance(int x0, int y0, int x1, int y1); // opening plain doors; -1 = no way
int GH_CellHeld(int x, int y);    // off the map, or something solid stands there
int GH_IsLookState(struct mobj_s *mo);  // gh_rpg.c

// Smoke test read-outs and helpers.
int GH_MonsterDebug(int what);
int GH_MonsterTestOp(int op, int arg);

#endif
