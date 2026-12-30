// Gridhollow relics: what is worn changes what striking, killing, being hit and moving do.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.

#ifndef GH_RELIC_H
#define GH_RELIC_H

struct mobj_s;
struct player_s;

// One relic can be worn for each of these moments, each of one element. Saved (gh_run.relic,
// gh_run.rank, gh_run.rack): keep the order.
enum { RL_STRIKE, RL_KILL, RL_HURT, RL_MOVE, NUM_RL };
enum { EL_NONE, EL_FIRE, EL_FROST, EL_BLOOD };

const char *GH_RelicName(int row, int element);
const char *GH_RelicHelp(int row, int element);
const char *GH_RelicWhen(int row);           // "When you strike"

void GH_RelicWear(int row, int element);     // one that he owns, or EL_NONE
int GH_RelicTouch(struct mobj_s *mo);        // 1 if it was a relic: it is worn now, and the others crumble
int GH_RelicAhead(int *row, int *element);   // the player stands before one: what is it?
const char *GH_RelicPrice(void);             // and what taking it brings on him
void GH_RelicTic(void);                      // every tic the world runs
int GH_RelicBump(int dx, int dy);            // in turns: a step into something. 1 if it was rammed

// The three relics in the cave of the moon he is offered (0 or 1 on the chart): one more
// than RL_* x 3 + EL_* - 1 for each plinth, four bits each. Kept in gh_run.offer.
int GH_RelicOffer(int which);
int GH_RelicLone(void);                      // for this moon: the two that stand alone, as gh_run.lone
int GH_RelicBelow(void);                     // and the three under the beacon, as gh_run.below
int GH_RelicOffered(int plinth);             // 0..2, here: RL_* x 3 + EL_* - 1
const char *GH_RelicOfferLine(int offer);    // what the chart says about it

int GH_RelicGuards(void);                    // 1: harm to the player is halved now

// Frost: how ready the heavy shot is, 0..100, or -1 without that relic.
int GH_RelicCharge(void);
void GH_RelicShot(void);                     // an attack goes off: is it the heavy one?
void GH_RelicMissile(struct mobj_s *shot, int first);  // what it sends off carries that along
int GH_RelicHit(struct mobj_s *t, struct mobj_s *inflictor, struct mobj_s *source, int damage);  // more harm?
void GH_RelicStrike(struct mobj_s *t, int damage);     // and what else a blow with a weapon does
void GH_RelicKill(struct mobj_s *t);         // the player killed it
void GH_RelicHurt(struct mobj_s *by, int damage);      // and it hurt him
void GH_RelicTook(struct mobj_s *t, int damage);       // for the tests: this much of the harm was a relic's

int GH_RelicDebug(int what);     // 0 worn for moving, 1 how ready, 2 place, 3 harm done by relics so far

// Engine hooks (r_things.c): the colours a thing, or the weapon in the hand, is seen in; NULL for its own.
unsigned char *GH_RelicTint(struct mobj_s *mo);
unsigned char *GH_RelicGun(void);
void GH_RelicInit(void);

#endif
