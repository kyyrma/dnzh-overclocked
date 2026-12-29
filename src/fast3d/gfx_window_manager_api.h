#ifndef GFX_WINDOW_MANAGER_API_H
#define GFX_WINDOW_MANAGER_API_H

#include <stdint.h>
#include <stdbool.h>

struct GfxWindowManagerAPI {
    void (*init)(const char* game_name, const char* gfx_api_name, bool start_in_fullscreen, uint32_t width,
                 uint32_t height, int32_t posX, int32_t posY);
    void (*close)(void);
    void (*set_fullscreen_changed_callback)(void (*on_fullscreen_changed)(bool is_now_fullscreen));
    void (*get_active_window_refresh_rate)(uint32_t* refresh_rate);
    void (*get_dimensions)(uint32_t* width, uint32_t* height);
    void (*handle_events)(void);
    void (*swap_buffers_begin)(void);
    double (*get_time)(void); // Seconds on the frame clock
    void (*set_target_fps)(int fps);
    bool (*set_swap_interval)(int);
};

#endif
