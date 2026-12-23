// Gridhollow web sound: plays the game's sound effects through Web Audio.
//
// Copyright (C) 2026 Gridhollow contributors.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the Free
// Software Foundation; either version 2 of the License, or (at your option)
// any later version. See LICENSE.
//
// doomgeneric calls DG_sound_module / DG_music_module when built with
// FEATURE_SOUND. Sound effects are DMX lumps (8-bit unsigned mono PCM with a
// small header); we hand the raw samples to JavaScript (web/shell.html,
// Module.ghAudio), which turns each lump into an AudioBuffer once and plays it
// with per-channel volume and stereo pan. Music is not implemented yet: the
// music module below is a silent stub.

#include <string.h>

#include <emscripten.h>

#include "doomtype.h"
#include "i_sound.h"
#include "m_misc.h"
#include "w_wad.h"
#include "z_zone.h"

// Referenced by the engine's config code when FEATURE_SOUND is on.
int use_libsamplerate = 0;
float libsamplerate_scale = 0.65f;

static boolean s_use_prefix;

EM_JS(void, gh_js_sfx_play, (int channel, int lump, const unsigned char *pcm, int len, int rate, int vol, int sep), {
    if (Module.ghAudio) Module.ghAudio.play(channel, lump, HEAPU8.subarray(pcm, pcm + len), rate, vol, sep);
});

EM_JS(void, gh_js_sfx_update, (int channel, int vol, int sep), {
    if (Module.ghAudio) Module.ghAudio.update(channel, vol, sep);
});

EM_JS(void, gh_js_sfx_stop, (int channel), {
    if (Module.ghAudio) Module.ghAudio.stop(channel);
});

EM_JS(int, gh_js_sfx_playing, (int channel), {
    return Module.ghAudio ? (Module.ghAudio.playing(channel) ? 1 : 0) : 0;
});

static boolean GH_InitSound(boolean use_sfx_prefix)
{
    s_use_prefix = use_sfx_prefix;
    return true;
}

static void GH_ShutdownSound(void)
{
}

static int GH_GetSfxLumpNum(sfxinfo_t *sfx)
{
    char namebuf[9];

    if (sfx->link != NULL)
    {
        sfx = sfx->link;
    }

    if (s_use_prefix)
    {
        M_snprintf(namebuf, sizeof(namebuf), "ds%s", sfx->name);
    }
    else
    {
        M_StringCopy(namebuf, sfx->name, sizeof(namebuf));
    }

    return W_CheckNumForName(namebuf);
}

static void GH_UpdateSound(void)
{
}

static void GH_UpdateSoundParams(int channel, int vol, int sep)
{
    gh_js_sfx_update(channel, vol, sep);
}

static int GH_StartSound(sfxinfo_t *sfx, int channel, int vol, int sep)
{
    const unsigned char *data;
    int lumplen;
    int rate;
    int length;

    if (sfx->lumpnum < 0)
    {
        return -1;
    }

    lumplen = W_LumpLength(sfx->lumpnum);
    if (lumplen < 8)
    {
        return -1;
    }

    data = W_CacheLumpNum(sfx->lumpnum, PU_STATIC);

    // DMX header: format (3), sample rate, sample count.
    if (data[0] != 0x03 || data[1] != 0x00)
    {
        return -1;
    }
    rate = data[2] | (data[3] << 8);
    length = data[4] | (data[5] << 8) | (data[6] << 16) | (data[7] << 24);
    if (length > lumplen - 8 || length <= 48)
    {
        return -1;
    }

    // Skip the 16 padding bytes at each end, as Chocolate Doom does.
    gh_js_sfx_play(channel, sfx->lumpnum, data + 24, length - 32, rate, vol, sep);
    return channel;
}

static void GH_StopSound(int channel)
{
    gh_js_sfx_stop(channel);
}

static boolean GH_SoundIsPlaying(int channel)
{
    return gh_js_sfx_playing(channel) != 0;
}

static void GH_CacheSounds(sfxinfo_t *sounds, int num_sounds)
{
    (void)sounds;
    (void)num_sounds;
}

static snddevice_t gh_sound_devices[] =
{
    SNDDEVICE_SB, SNDDEVICE_PAS, SNDDEVICE_GUS, SNDDEVICE_WAVEBLASTER,
    SNDDEVICE_SOUNDCANVAS, SNDDEVICE_AWE32,
};

sound_module_t DG_sound_module =
{
    gh_sound_devices,
    arrlen(gh_sound_devices),
    GH_InitSound,
    GH_ShutdownSound,
    GH_GetSfxLumpNum,
    GH_UpdateSound,
    GH_UpdateSoundParams,
    GH_StartSound,
    GH_StopSound,
    GH_SoundIsPlaying,
    GH_CacheSounds,
};

// ---- Music: silent for now ----

static boolean GH_MusicInit(void) { return true; }
static void GH_MusicShutdown(void) { }
static void GH_MusicSetVolume(int volume) { (void)volume; }
static void GH_MusicPause(void) { }
static void GH_MusicResume(void) { }
static void *GH_MusicRegister(void *data, int len) { (void)data; (void)len; return NULL; }
static void GH_MusicUnregister(void *handle) { (void)handle; }
static void GH_MusicPlay(void *handle, boolean looping) { (void)handle; (void)looping; }
static void GH_MusicStop(void) { }
static boolean GH_MusicIsPlaying(void) { return false; }

static snddevice_t gh_music_devices[] = { SNDDEVICE_NONE };

music_module_t DG_music_module =
{
    gh_music_devices,
    arrlen(gh_music_devices),
    GH_MusicInit,
    GH_MusicShutdown,
    GH_MusicSetVolume,
    GH_MusicPause,
    GH_MusicResume,
    GH_MusicRegister,
    GH_MusicUnregister,
    GH_MusicPlay,
    GH_MusicStop,
    GH_MusicIsPlaying,
    NULL,
};
