/* frank-dk1 — SDL2_mixer is not used (src/port/kfx_sound.c plays the
 * sound); the one call left in the engine. */
#ifndef FRANK_DK1_SDL_MIXER_H
#define FRANK_DK1_SDL_MIXER_H
#include "SDL.h"
#ifdef __cplusplus
extern "C" {
#endif
int Mix_Playing(int channel);
#ifdef __cplusplus
}
#endif
#endif
