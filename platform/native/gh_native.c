// Gridhollow native platform layer: Linux without a window system.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// Two uses, one file:
// - On a small Linux device: draws to /dev/fb0 (16 or 32 bits per pixel) and
//   reads keys from /dev/input/event*. Sleeps in poll() between turns.
//     gridhollow -wad gridhollow.wad -fb /dev/fb0 -input /dev/input/event0
// - In tests: tests/*.c define GH_NO_MAIN, run their own main and step the
//   engine on a clock that jumps, so a whole run takes well under a second.

#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "doomgeneric.h"
// Doom has its own values for these names; the key table below uses numbers.
#undef KEY_ENTER
#undef KEY_TAB
#undef KEY_F1
#undef KEY_F2
#undef KEY_F3
#undef KEY_F4
#undef KEY_F5
#undef KEY_F6
#undef KEY_F7
#undef KEY_F8
#undef KEY_F9
#undef KEY_F10
#undef KEY_F11
#undef KEY_F12
#undef KEY_BACKSPACE
#undef KEY_PAUSE
#undef KEY_MINUS
#undef KEY_CAPSLOCK
#undef KEY_NUMLOCK
#undef KEY_HOME
#undef KEY_END
#include "doomkeys.h"
#include "gh_native.h"
#include "gh_save.h"
#include "gh_turn.h"
#include "gh_ui.h"

#include "deh_str.h"
#include "i_sound.h"
#include "i_video.h"
#include "w_wad.h"

uint32_t ghn_ms = 0;            // the clock, in milliseconds
int ghn_virtual = 1;            // 1: tests step the clock themselves
long ghn_frames = 0;
int ghn_sounds = 0;

static unsigned short s_q[256];
static unsigned int s_w, s_r;

void ghn_key(int pressed, int key)
{
    s_q[s_w++ % 256] = (unsigned short)((pressed ? 256 : 0) | (key & 255));
}

static uint32_t RealMs(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}

// ---------------------------------------------------------------------------
// Frame buffer

extern uint32_t gh_pal32[256];  // engine/i_video.c
extern int gh_direct;
static unsigned char *s_fb;
static struct fb_var_screeninfo s_var;
static struct fb_fix_screeninfo s_fix;

static int OpenFb(const char *path)
{
    int fd = open(path, O_RDWR);
    struct stat st;
    if (fd >= 0 && fstat(fd, &st) == 0 && S_ISREG(st.st_mode))
    {
        // A plain file stands in for a 320x170, 16-bit screen in tests.
        s_var.xres = 320;
        s_var.yres = 170;
        s_var.bits_per_pixel = 16;
        s_var.red.length = 5, s_var.red.offset = 11;
        s_var.green.length = 6, s_var.green.offset = 5;
        s_var.blue.length = 5;
        s_fix.line_length = 640;
        s_fix.smem_len = 640 * 170;
        if (ftruncate(fd, s_fix.smem_len)) return 0;
    }
    else if (fd < 0 || ioctl(fd, FBIOGET_VSCREENINFO, &s_var) || ioctl(fd, FBIOGET_FSCREENINFO, &s_fix))
    {
        perror(path);
        return 0;
    }
    s_fb = mmap(NULL, s_fix.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (s_fb == MAP_FAILED)
    {
        perror("mmap");
        s_fb = NULL;
        return 0;
    }
    return 1;
}

static void BlitFb(void)
{
    int rows = GH_ScreenRows(), x, y, w, i;
    int ox, oy;
    uint32_t pal[256];
    if (s_fb == NULL)
        return;
    // Straight from the game's 8-bit picture through one table to the screen.
    for (i = 0; i < 256; i++)
    {
        uint32_t p = gh_pal32[i], r = p >> 16 & 255, g = p >> 8 & 255, b = p & 255;
        pal[i] = r >> (8 - s_var.red.length) << s_var.red.offset
               | g >> (8 - s_var.green.length) << s_var.green.offset
               | b >> (8 - s_var.blue.length) << s_var.blue.offset;
    }
    ox = ((int)s_var.xres - DOOMGENERIC_RESX) / 2;
    oy = ((int)s_var.yres - rows) / 2;
    if (ox < 0) ox = 0;
    if (oy < 0) oy = 0;
    w = DOOMGENERIC_RESX < (int)s_var.xres - ox ? DOOMGENERIC_RESX : (int)s_var.xres - ox;
    for (y = 0; y < rows && y + oy < (int)s_var.yres; y++)
    {
        const unsigned char *src = I_VideoBuffer + y * DOOMGENERIC_RESX;
        unsigned char *dst = s_fb + (y + oy) * s_fix.line_length + ox * s_var.bits_per_pixel / 8;
        if (s_var.bits_per_pixel == 16)
            for (x = 0; x < w; x++) ((uint16_t *)dst)[x] = (uint16_t)pal[src[x]];
        else
            for (x = 0; x < w; x++) ((uint32_t *)dst)[x] = pal[src[x]];
    }
}

void DG_Init(void) {}
void DG_DrawFrame(void) { ghn_frames++; BlitFb(); }
void DG_SleepMs(uint32_t ms) { if (ghn_virtual) ghn_ms += ms; else usleep(ms * 1000); }
static uint32_t s_start, s_slept;   // real clock: when it began, time spent waiting for keys
uint32_t DG_GetTicksMs(void) { return ghn_virtual ? ghn_ms : RealMs() - s_start - s_slept; }
void DG_SetWindowTitle(const char *t) { (void)t; }

int DG_GetKey(int *pressed, unsigned char *key)
{
    while (s_r != s_w)
    {
        unsigned short d = s_q[s_r++ % 256];
        int k = d & 255;
        if (GH_FilterKey(d >> 8, &k))
            continue;
        *pressed = d >> 8;
        *key = (unsigned char)k;
        return 1;
    }
    return 0;
}

int ghn_queue_empty(void) { return s_r == s_w; }

// ---------------------------------------------------------------------------
// Saves: plain files, or memory in tests

const char *ghn_savedir = NULL;
static unsigned char *s_mem[3];
static int s_memlen[3];
long ghn_writes = 0;

static void Path(char *out, int n, int slot)
{
    snprintf(out, n, "%s/%s", ghn_savedir, slot == 2 ? "ship.sav" : slot ? "settings.dat" : "run.sav");
}

void GH_PlatWrite(int slot, const void *data, int len)
{
    char path[512], tmp[520];
    FILE *f;
    ghn_writes++;
    if (ghn_savedir == NULL)
    {
        s_mem[slot] = realloc(s_mem[slot], len);
        memcpy(s_mem[slot], data, len);
        s_memlen[slot] = len;
        return;
    }
    // Write beside the old file, then swap, so a power cut can't lose both.
    Path(path, sizeof(path), slot);
    snprintf(tmp, sizeof(tmp), "%s.new", path);
    f = fopen(tmp, "wb");
    if (f == NULL)
        return;
    if (fwrite(data, 1, len, f) == (size_t)len && fclose(f) == 0)
        rename(tmp, path);
}

int GH_PlatRead(int slot, void *data, int max)
{
    char path[512];
    FILE *f;
    int n;
    if (ghn_savedir == NULL)
    {
        n = s_memlen[slot] < max ? s_memlen[slot] : max;
        if (n) memcpy(data, s_mem[slot], n);
        return n;
    }
    Path(path, sizeof(path), slot);
    f = fopen(path, "rb");
    if (f == NULL)
        return 0;
    n = (int)fread(data, 1, max, f);
    fclose(f);
    return n;
}

void GH_PlatDelete(int slot)
{
    char path[512];
    s_memlen[slot] = 0;
    if (ghn_savedir)
    {
        Path(path, sizeof(path), slot);
        remove(path);
    }
}

unsigned int ghn_seed = 0;
unsigned int GH_PlatSeed(void)
{
    return ghn_seed ? ghn_seed++ : (unsigned int)time(NULL) % 1000000 + 1;
}

// ---------------------------------------------------------------------------
// Sound: none on this port yet, but tests check that every sound exists.

int use_libsamplerate = 0;      // the engine's config code wants these
float libsamplerate_scale = 0.65f;

static boolean SInit(boolean p) { (void)p; return true; }
static void SNone(void) {}
static int SLump(sfxinfo_t *sfx)
{
    char name[9];
    snprintf(name, sizeof(name), "ds%.6s", DEH_String(sfx->link ? sfx->link->name : sfx->name));
    return W_GetNumForName(name);
}
static void SParams(int c, int v, int s) { (void)c; (void)v; (void)s; }
static int SStart(sfxinfo_t *s, int c, int v, int sep) { (void)s; (void)v; (void)sep; ghn_sounds++; return c; }
static void SStop(int c) { (void)c; }
static boolean SPlaying(int c) { (void)c; return false; }
static void SCache(sfxinfo_t *s, int n) { (void)s; (void)n; }
static snddevice_t s_devs[] = { SNDDEVICE_SB };
sound_module_t DG_sound_module = { s_devs, 1, SInit, SNone, SLump, SNone, SParams, SStart, SStop, SPlaying, SCache };
static boolean MInit(void) { return true; }
static void MVol(int v) { (void)v; }
static void *MReg(void *d, int l) { (void)d; (void)l; return NULL; }
static void MUn(void *h) { (void)h; }
static void MPlay(void *h, boolean l) { (void)h; (void)l; }
static boolean MPlaying(void) { return false; }
music_module_t DG_music_module = { s_devs, 1, MInit, SNone, MVol, SNone, SNone, MReg, MUn, MPlay, SNone, MPlaying, SNone };

// ---------------------------------------------------------------------------

void ghn_start(const char *wad)
{
    static char *argv[] = { "gridhollow", "-iwad", NULL, NULL };
    argv[2] = (char *)wad;
    doomgeneric_Create(3, argv);
}

// One 35 Hz tic on the test clock.
void ghn_tic(void)
{
    ghn_ms += 29;
    doomgeneric_Tick();
}

// Run until the game waits for the player. Returns tics run, or -1 if it never settles.
int ghn_settle(int max)
{
    int n = 0, idle = 0;
    while (n < max)
    {
        ghn_tic();
        n++;
        if (GH_CanSleep() && ghn_queue_empty())
        {
            if (++idle >= 2)
                return n;
        }
        else
            idle = 0;
    }
    return -1;
}

int ghn_press(int key)
{
    ghn_key(1, key);
    ghn_tic();
    ghn_key(0, key);
    return ghn_settle(1000);
}

#ifndef GH_NO_MAIN

// Linux key codes for the actions; letters match the web version.
static int DoomKey(int code)
{
    static const struct { int code, key; } map[] = {
        { KEY_W, 'w' }, { KEY_A, 'a' }, { KEY_S, 's' }, { KEY_D, 'd' }, { KEY_Q, 'q' }, { KEY_E, 'e' },
        { KEY_F, 'f' }, { KEY_Z, 'z' }, { KEY_X, 'x' }, { KEY_I, 'i' }, { KEY_B, 'b' }, { KEY_L, 'l' },
        { KEY_M, 'm' }, { KEY_1, '1' }, { KEY_2, '2' }, { KEY_3, '3' }, { KEY_4, '4' }, { KEY_5, '5' },
        { KEY_6, '6' }, { KEY_7, '7' },
        // tab, enter, backspace, esc, `, space, ctrl; arrows
        { 15, 9 }, { 28, 13 }, { 14, 0x7f }, { 1, 27 }, { 41, '`' }, { 57, 0xa2 }, { 29, 0xa3 }, { 97, 0xa3 },
        { 103, 0xad }, { 108, 0xaf }, { 105, 0xac }, { 106, 0xae },
    };
    unsigned i;
    for (i = 0; i < sizeof(map) / sizeof(map[0]); i++)
        if (map[i].code == code)
            return map[i].key;
    return 0;
}

int main(int argc, char **argv)
{
    const char *wad = "gridhollow.wad", *fb = "/dev/fb0", *input = "/dev/input/event0", *save = ".";
    struct pollfd pfd;
    int i, last = -1, idle = 0;

    gh_small = 1;
    for (i = 1; i + 1 < argc; i += 2)
    {
        if (!strcmp(argv[i], "-wad")) wad = argv[i + 1];
        else if (!strcmp(argv[i], "-fb")) fb = argv[i + 1];
        else if (!strcmp(argv[i], "-input")) input = argv[i + 1];
        else if (!strcmp(argv[i], "-save")) save = argv[i + 1];
        else if (!strcmp(argv[i], "-screen")) gh_small = strcmp(argv[i + 1], "full") != 0;
        else { fprintf(stderr, "unknown option %s\n", argv[i]); return 2; }
    }
    ghn_savedir = save;
    ghn_virtual = 0;
    gh_direct = 1;
    if (!OpenFb(fb))
        return 1;
    pfd.fd = open(input, O_RDONLY | O_NONBLOCK);
    pfd.events = POLLIN;
    if (pfd.fd < 0)
    {
        perror(input);
        return 1;
    }
    s_start = RealMs();
    ghn_start(wad);
    for (;;)
    {
        struct input_event ev;
        uint32_t now;
        int asleep = idle >= 2, tic;
        uint32_t before = RealMs();
        // Between turns: no timer at all, wait for a key.
        poll(&pfd, 1, asleep ? -1 : 5);
        if (asleep)
        {
            s_slept += RealMs() - before;
            idle = 0;
        }
        while (read(pfd.fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev))
            if (ev.type == EV_KEY && ev.value != 2 && DoomKey(ev.code))
                ghn_key(ev.value, DoomKey(ev.code));
        now = DG_GetTicksMs();
        tic = (int)((uint64_t)now * 35 / 1000);
        if (tic == last)
            continue;
        last = tic;
        doomgeneric_Tick();
        idle = GH_CanSleep() && ghn_queue_empty() ? idle + 1 : 0;
    }
}
#endif
