// Empty stand-in: engine/i_sound.c includes <SDL_mixer.h> when FEATURE_SOUND
// is set, but the Gridhollow web build plays sound through Web Audio
// (platform/web/gh_sound.c) and needs nothing from SDL_mixer.
#ifndef GH_SDL_MIXER_STUB_H
#define GH_SDL_MIXER_STUB_H
#endif
