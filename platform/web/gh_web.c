// Gridhollow web platform layer for doomgeneric.
//
// Copyright (C) 2026 Gridhollow contributors.
// Based on doomgeneric_emscripten.c from doomgeneric (https://github.com/ozkl/doomgeneric).
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// No SDL: the frame is copied straight into a <canvas> with putImageData, and
// keys arrive from JavaScript (keyboard and the on-screen touch pad) through
// gh_key(). This keeps the wasm small and mirrors the bare framebuffer path we
// expect to use on CardputerZero-class hardware.

#include "doomkeys.h"
#include "doomgeneric.h"
#include "gh_turn.h"
#include "gh_live.h"
#include "gh_look.h"
#include "gh_save.h"
#include "gh_ui.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <emscripten.h>

extern unsigned char *I_VideoBuffer; // engine/i_video.c
extern uint32_t gh_pal32[256];
extern int gh_direct;

#define KEYQUEUE_SIZE 64

static unsigned short s_key_queue[KEYQUEUE_SIZE];
static unsigned int s_key_write = 0;
static unsigned int s_key_read = 0;

static uint32_t *s_rgba = NULL;
static double s_start_ms = 0.0;
static int s_last_tic = -1;
static double s_paused_ms = 0.0;   // time spent asleep; the game clock skips it
static double s_sleep_start = 0.0;
static int s_sleeping = 0;
static int s_idle_tics = 0;

static void gh_wake(void)
{
    if (s_sleeping)
    {
        // Wake up: the world was paused, so the game clock skips the gap.
        s_sleeping = 0;
        s_idle_tics = 0;
        s_paused_ms += emscripten_get_now() - s_sleep_start;
        emscripten_resume_main_loop();
    }
}

// Called from JavaScript. doomkey is already a Doom key code (see web/keys.js).
EMSCRIPTEN_KEEPALIVE
void gh_key(int pressed, int doomkey)
{
    unsigned int next = (s_key_write + 1) % KEYQUEUE_SIZE;
    if (next == s_key_read)
    {
        return; // queue full, drop the event
    }
    s_key_queue[s_key_write] = (unsigned short)(((pressed ? 1 : 0) << 8) | (doomkey & 0xFF));
    s_key_write = next;
    gh_wake();
}

// Called from the weapon picker. wp is a weapontype_t; the switch takes a turn.
EMSCRIPTEN_KEEPALIVE
int gh_select_weapon(int wp)
{
    int ok = GH_SelectWeapon(wp);
    if (ok)
    {
        gh_wake();
    }
    return ok;
}

void D_Display(void); // engine/d_main.c

// Called from JavaScript while a finger drags the picture: turn the camera
// (yaw, 65536 to a circle, positive is left) and slide the horizon (rows,
// positive looks up). Between turns this only draws a frame: the loop stays
// asleep, the clock stands still and no tic runs. Returns 1 while looking is
// possible at all.
EMSCRIPTEN_KEEPALIVE
int gh_look(int yaw, int rows)
{
    if (GH_Look(yaw, rows) && s_sleeping)
    {
        D_Display();
    }
    return GH_CanLook();
}

// The two sticks of a full-speed run (makeSticks in web/shell.html): forward,
// right and left turn are positive, see gh_live.h for the ranges. The world runs
// while touching is 1.
EMSCRIPTEN_KEEPALIVE
void gh_stick(int fwd, int side, int turn, int touching)
{
    GH_LiveStick(fwd, side, turn, touching);
    if (touching)
    {
        gh_wake();
    }
}

// A tap on the right stick: one shot.
EMSCRIPTEN_KEEPALIVE
void gh_shoot(void)
{
    GH_LiveTap();
    gh_wake();
}

// On to the next weapon that has ammo.
EMSCRIPTEN_KEEPALIVE
void gh_next_weapon(void)
{
    if (GH_NextWeapon())
    {
        gh_wake();
    }
}

// Test read-out of the turn engine (see game/gh_turn.c GH_DebugState).
EMSCRIPTEN_KEEPALIVE
int gh_state(int what)
{
    if (what == 100)
    {
        return s_sleeping;
    }
    return GH_DebugState(what);
}

// Test helpers (see game/gh_turn.c GH_DebugOp): spawn or kill a test monster,
// heal the player. Used by tests/smoke.mjs only; nothing in the page calls it.
EMSCRIPTEN_KEEPALIVE
int gh_test(int op, int arg)
{
    int r = GH_DebugOp(op, arg);
    gh_wake();
    return r;
}

// A tap on the picture while one of the game's own screens is open, in frame
// pixels. Returns 1 if a screen was there to take it.
EMSCRIPTEN_KEEPALIVE
int gh_tap(int x, int y)
{
    if (GH_UiScreen() == UI_NONE)
    {
        return 0;
    }
    GH_UiTap(x, y);
    gh_wake();
    return 1;
}

// ---- Saves ----
// The page keeps them (IndexedDB, see web/shell.html) and has read them into
// Module.ghStore before main() starts, so reading here is instant.
EM_JS(void, gh_js_write, (int slot, const void *data, int len), {
    if (Module.ghStore) Module.ghStore.write(slot, HEAPU8.slice(data, data + len));
});
EM_JS(int, gh_js_read, (int slot, void *data, int max), {
    var d = Module.ghStore ? Module.ghStore.read(slot) : null;
    if (!d) return 0;
    var n = Math.min(d.length, max);
    HEAPU8.set(d.subarray(0, n), data);
    return n;
});
EM_JS(void, gh_js_delete, (int slot), {
    if (Module.ghStore) Module.ghStore.remove(slot);
});
void GH_PlatWrite(int slot, const void *data, int len) { gh_js_write(slot, data, len); }
int GH_PlatRead(int slot, void *data, int max) { return gh_js_read(slot, data, max); }
void GH_PlatDelete(int slot) { gh_js_delete(slot); }
unsigned int GH_PlatSeed(void)
{
    // Short enough to read out and type back in.
    return (unsigned int)EM_ASM_INT({
        return Module.ghSeed || 1 + Math.floor(Math.random() * 999999);
    });
}

void DG_Init(void)
{
    int rows;
    gh_direct = 1; // DG_DrawFrame reads the game's picture itself
    // Small layout: 320x170 with square pixels (page address with ?screen=small).
    gh_small = EM_ASM_INT({ return Module.ghSmall ? 1 : 0; });
    rows = GH_ScreenRows();
    s_rgba = malloc(DOOMGENERIC_RESX * DOOMGENERIC_RESY * 4);
    s_start_ms = emscripten_get_now();
    EM_ASM({
        var c = document.getElementById('screen');
        c.width = $0;
        c.height = $1;
        Module.ghCtx = c.getContext('2d', { alpha: false });
        Module.ghImage = Module.ghCtx.createImageData($0, $1);
    }, DOOMGENERIC_RESX, rows);
}

void DG_DrawFrame(void)
{
    // Straight from the game's 8-bit picture; canvas wants bytes R,G,B,A.
    const int n = DOOMGENERIC_RESX * GH_ScreenRows();
    const unsigned char *src = I_VideoBuffer;
    uint32_t pal[256];
    int i;

    // Which controls the page should show: 0 the pad, 1 the sticks; while one of
    // the game's own screens is open 2 the sticks for menus, 3 the same with no way back, 4 with a
    // way to the menu (aboard the ship).
    static int s_controls = -1;
    const int controls = GH_UiScreen() != UI_NONE ? (GH_UiCanGoBack() ? 2 : GH_UiHasMenu() ? 4 : 3) : GH_Live() ? 1 : 0;
    if (controls != s_controls)
    {
        s_controls = controls;
        EM_ASM({ if (Module.ghControls) Module.ghControls($0); }, controls);
    }

    for (i = 0; i < 256; i++)
    {
        uint32_t p = gh_pal32[i];
        pal[i] = 0xFF000000u | ((p & 0xFFu) << 16) | (p & 0xFF00u) | ((p >> 16) & 0xFFu);
    }
    for (i = 0; i < n; i++)
    {
        s_rgba[i] = pal[src[i]];
    }

    EM_ASM({
        var img = Module.ghImage;
        img.data.set(HEAPU8.subarray($0, $0 + $1));
        Module.ghCtx.putImageData(img, 0, 0);
    }, s_rgba, n * 4);
}

void DG_SleepMs(uint32_t ms)
{
    // The browser drives the loop; never block the main thread.
    (void)ms;
}

uint32_t DG_GetTicksMs(void)
{
    // Asleep, the clock stands still, so a frame drawn then (gh_look) can't
    // make the engine think that time has passed.
    double now = s_sleeping ? s_sleep_start : emscripten_get_now();
    return (uint32_t)(now - s_start_ms - s_paused_ms);
}

int DG_GetKey(int *pressed, unsigned char *doomKey)
{
    unsigned short data;
    int key;

    while (s_key_read != s_key_write)
    {
        data = s_key_queue[s_key_read];
        s_key_read = (s_key_read + 1) % KEYQUEUE_SIZE;

        // Movement keys become grid actions; the engine never sees them.
        key = data & 0xFF;
        if (GH_FilterKey(data >> 8, &key))
        {
            continue;
        }
        *pressed = data >> 8;
        *doomKey = (unsigned char)key;
        return 1;
    }
    return 0;
}

void DG_SetWindowTitle(const char *title)
{
    (void)title;
}

// Run the engine only when a new 35 Hz tic is due. Without this the engine
// spins inside TryRunTics waiting for the next tic, which burns battery on
// phones. In a level, once the player's action has played out and the world is
// paused, draw two more tics and then stop the loop until the next key event.
static void gh_frame(void)
{
    int tic = (int)(DG_GetTicksMs() * 35 / 1000);
    if (tic == s_last_tic)
    {
        return;
    }
    s_last_tic = tic;
    doomgeneric_Tick();

    if (GH_CanSleep() && s_key_read == s_key_write)
    {
        if (++s_idle_tics >= 2)
        {
            s_sleeping = 1;
            s_sleep_start = emscripten_get_now();
            emscripten_pause_main_loop();
        }
    }
    else
    {
        s_idle_tics = 0;
    }
}

int main(int argc, char **argv)
{
    // Always boot the bundled IWAD; extra arguments are ignored for now so a
    // stray page or host argument can't point the engine somewhere else.
    static char *gh_argv[] = { "gridhollow", "-iwad", "gridhollow.wad", NULL };
    (void)argc;
    (void)argv;
    doomgeneric_Create(3, gh_argv);
    emscripten_set_main_loop(gh_frame, 0, 1);
    return 0;
}
