#ifndef HUD_H
#define HUD_H

#include "common.h"
#include "code0/main.h"
#include "code0/data/modelinfo.h"

#define HUD_ICON_HALF_WIDTH  100.0f
#define HUD_ICON_HALF_HEIGHT 75.0f
#define HUD_ICON_PER_PIXEL   ((2 * HUD_ICON_HALF_WIDTH) / SCREEN_WIDTH)
#define HUD_ICON_NEAR        5.0f
#define HUD_ICON_FAR         100.0f
#define HUD_ICON_DEPTH       32.0f
#define HUD_MODEL_UPRIGHT    270.0f /* models stand on z, the HUD views along y */

static inline f32 hud_to_icon_x(f32 x)
{
    return (x - (SCREEN_WIDTH / 2)) * HUD_ICON_PER_PIXEL;
}

static inline f32 hud_to_icon_y(f32 y)
{
    return ((SCREEN_HEIGHT / 2) - y) * HUD_ICON_PER_PIXEL;
}

void hud_frame(void);
void hud_tick(void);
void hud_draw(void);
void hud_draw_time_limit(void);
void hud_draw_aim_crosshair(void);
bool hud_place_model(f32 roll, f32 pitch, f32 heading, f32 scale, f32 x, f32 y, f32 z);
void hud_begin_icons(void);
f32 hud_get_game_string_width(const char *string);
bool hud_shows_boss_line(void);
void hud_begin_models(void);

#endif
