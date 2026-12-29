#ifndef GFX_MODES_H
#define GFX_MODES_H

#include "common.h"

/* bias first-person geometry toward the viewer while keeping the world depth buffer */
void gfx_modes_set_near(bool on);
/* while near is on, use the second depth slice for limbs drawn behind the others */
void gfx_modes_set_near_behind(bool on);
/* allow bilinear filtering with the option off. Point sampling still takes precedence. */
void gfx_modes_set_filtered(bool on);
void gfx_modes_set_edge_filled(bool on);
void gfx_modes_set_sprite_filtered(s16 sprite, bool on);
void gfx_modes_load_sky_ramp(void);

#endif
