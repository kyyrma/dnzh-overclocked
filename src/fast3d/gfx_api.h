#ifndef GFX_API_H
#define GFX_API_H

#ifndef __cplusplus
#include <stdint.h>
#include <stdbool.h>
#endif

#include "gfx_rendering_api.h"
#include "gfx_window_manager_api.h"

struct XYWidthHeight {
    int16_t x, y;
    uint32_t width, height;
};

struct GfxDimensions {
    float internal_mul;
    uint32_t width, height;
    float aspect_ratio;
};

extern struct GfxDimensions gfx_current_window_dimensions; // The dimensions of the window
extern struct GfxDimensions
    gfx_current_dimensions; // The dimensions of the draw area the game draws to, before scaling (if applicable)
extern struct XYWidthHeight
    gfx_current_game_window_viewport; // The area of the window the game is drawn to, (0, 0) is top-left corner
extern uint32_t gfx_msaa_level; // Effective samples for the current game target, 1 for direct rendering
extern struct XYWidthHeight gfx_current_native_viewport; // The internal/native video mode of the game
extern bool gfx_framebuffers_enabled;
extern float gfx_picture_aspect;
extern bool gfx_crisp_rectangles;
extern float gfx_gamma;
enum { GFX_CRT_OFF, GFX_CRT_CONSUMER, GFX_CRT_PROFESSIONAL };
extern int gfx_crt;

void gfx_init(struct GfxWindowManagerAPI* wapi, struct GfxRenderingAPI* rapi, const char* game_name,
              bool start_in_fullscreen, uint32_t width, uint32_t height,
              uint32_t posX, uint32_t posY);
void gfx_destroy(void);
void gfx_start_frame(uint32_t requested_samples);
void gfx_run(Gfx* commands);
void gfx_set_target_fps(int);
/* Native RGBA pictures need only a size check. Other pictures also need conversion space. */
bool gfx_picture_fits(int32_t width, int32_t height);
bool gfx_prepare_texture(int32_t width, int32_t height);
void gfx_texture_cache_clear(void);
void gfx_texture_cache_delete(const uint8_t *orig_addr);
/* Legacy display-list targets. Switching targets here leaves the viewport tracking incomplete.
   The game manages its own render targets separately in gfx_pc.cpp. */
int gfx_create_framebuffer(uint32_t width, uint32_t height, int upscale, int autoresize);
void gfx_resize_framebuffer(int fb, uint32_t width, uint32_t height, int upscale, int autoresize);
void gfx_set_framebuffer(int fb, float noise_scale) ;
void gfx_reset_framebuffer(void);
void gfx_copy_framebuffer(int fb_dst, int fb_src, int left, int top, int use_back);

#endif
