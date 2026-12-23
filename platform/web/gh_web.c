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

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <emscripten.h>

#define KEYQUEUE_SIZE 64

static unsigned short s_key_queue[KEYQUEUE_SIZE];
static unsigned int s_key_write = 0;
static unsigned int s_key_read = 0;

static uint32_t *s_rgba = NULL;
static double s_start_ms = 0.0;
static int s_last_tic = -1;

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
}

void DG_Init(void)
{
    s_rgba = malloc(DOOMGENERIC_RESX * DOOMGENERIC_RESY * 4);
    s_start_ms = emscripten_get_now();
    EM_ASM({
        var c = document.getElementById('screen');
        c.width = $0;
        c.height = $1;
        Module.ghCtx = c.getContext('2d', { alpha: false });
        Module.ghImage = Module.ghCtx.createImageData($0, $1);
    }, DOOMGENERIC_RESX, DOOMGENERIC_RESY);
}

void DG_DrawFrame(void)
{
    const int n = DOOMGENERIC_RESX * DOOMGENERIC_RESY;
    const uint32_t *src = (const uint32_t *)DG_ScreenBuffer;
    int i;

    // doomgeneric gives 0x00RRGGBB; canvas wants bytes R,G,B,A.
    for (i = 0; i < n; i++)
    {
        uint32_t p = src[i];
        s_rgba[i] = 0xFF000000u | ((p & 0xFFu) << 16) | (p & 0xFF00u) | ((p >> 16) & 0xFFu);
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
    return (uint32_t)(emscripten_get_now() - s_start_ms);
}

int DG_GetKey(int *pressed, unsigned char *doomKey)
{
    unsigned short data;

    if (s_key_read == s_key_write)
    {
        return 0;
    }

    data = s_key_queue[s_key_read];
    s_key_read = (s_key_read + 1) % KEYQUEUE_SIZE;

    *pressed = data >> 8;
    *doomKey = data & 0xFF;
    return 1;
}

void DG_SetWindowTitle(const char *title)
{
    (void)title;
}

// Run the engine only when a new 35 Hz tic is due. Without this the engine
// spins inside TryRunTics waiting for the next tic, which burns battery on
// phones. This is also the hook for the paused-world turn loop later.
static void gh_frame(void)
{
    int tic = (int)(DG_GetTicksMs() * 35 / 1000);
    if (tic == s_last_tic)
    {
        return;
    }
    s_last_tic = tic;
    doomgeneric_Tick();
}

int main(int argc, char **argv)
{
    // Always boot the bundled IWAD; extra arguments are ignored for now so a
    // stray page or host argument can't point the engine somewhere else.
    static char *gh_argv[] = { "gridhollow", "-iwad", "freedoom1.wad", NULL };
    (void)argc;
    (void)argv;
    doomgeneric_Create(3, gh_argv);
    emscripten_set_main_loop(gh_frame, 0, 1);
    return 0;
}
