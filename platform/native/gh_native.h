// Gridhollow native platform layer: what tests use to drive the engine.
// Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
#ifndef GH_NATIVE_H
#define GH_NATIVE_H
#include <stdint.h>
extern uint32_t ghn_ms;
extern int ghn_virtual, ghn_sounds;
extern long ghn_frames, ghn_writes;
extern unsigned int ghn_seed;        // tests: next run's seed
extern const char *ghn_savedir;
void ghn_start(const char *wad);
void ghn_key(int pressed, int key);
void ghn_tic(void);
int ghn_settle(int max);
int ghn_press(int key);
int ghn_queue_empty(void);
#endif
