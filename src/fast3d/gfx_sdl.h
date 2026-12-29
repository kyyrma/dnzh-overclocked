#ifndef GFX_SDL_H
#define GFX_SDL_H

#include "gfx_window_manager_api.h"

#ifdef __cplusplus
extern "C" {
#endif

extern struct GfxWindowManagerAPI gfx_sdl;
#ifdef _WIN32
void gfx_show_game_window(void);
#endif

const char *gfx_key_name(int key);
void gfx_apply_menu_open(void);

#ifdef __cplusplus
}
#endif

#endif
