// A simple player for tests: explores, picks things up, fights, finds the key
// and the way down. Presses the same keys a person would.
// Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
#ifndef BOT_H
#define BOT_H
// Plays the current floor until it ends or max actions pass.
// Returns 1 next floor or won, 0 out of actions, -1 died, -2 stuck, -3 never settled.
int BotFloor(int max);
int LiveFloor(int maxtics); // the same at full speed
int BotShip(void);          // aboard: hears it all, takes the first of everything, lands. 1, or -2
extern int bot_verbose;
extern int bot_actions;
#endif
