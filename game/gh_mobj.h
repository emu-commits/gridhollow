// Gridhollow: per-monster grid turn record, kept inside mobj_t.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.

#ifndef GH_MOBJ_H
#define GH_MOBJ_H

typedef struct
{
    int energy;          // builds by the monster's speed each player turn
    int acts;            // actions left this turn
    int moving;          // 1 while gliding from one cell centre to the next
    int move_tic;
    int fromx, fromy;    // fixed_t
    int tox, toy;        // fixed_t
    int attack_tic;      // >0 while an attack the grid brain started plays out
    int shots;           // times the attack animation has gone off
    int frozen;          // turns left held by frost
    int lastx, lasty;    // cell where it last knew the player to be
    int lost;            // turns since it last saw or heard the player
    int moves, attacks;  // counters, for the smoke test
    int burn;            // turns (seconds at full speed) it still burns from the wand
    int called;          // helpers it has called up (the witch)
    int heavy;           // on a shot: the still eye's, see gh_relic.c
    int again;           // level time before which a relic can't hurt it again
    // From save version 6 on. New fields go last.
    int heat;            // while it burns: how much worse than a wand's fire, a second
    int slow;            // seconds left at half speed
    int cold;            // harm taken from cold blows since it last froze
    int was;             // a weapon on the ground that he laid down: 1 he still stands by it, 2 he has walked off
    // From save version 7 on.
    int wears;           // the relic it took from him, one more than RL_* x 3 + EL_* - 1; on a relic: it was his
    int full;            // most health it has, where that is not its kind's own
} gh_mobj_t;

#endif
