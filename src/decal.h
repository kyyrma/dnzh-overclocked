#ifndef DECAL_H
#define DECAL_H

#include "common.h"

#define WALL_DECAL_OFFSET  4
#define FLOOR_DECAL_OFFSET 2

void decal_set_mode(bool on);
s32 decal_get_wall_depth(s16 sprite, s32 fallback);
/* a decal lying on a sloped floor or ceiling tilts onto it: its four corners as drawn, or its position matrix */
void decal_lay_flat(s16 sprite, Vtx *corners);
void decal_position_flat(s16 sprite, Mtx *m, f32 r, f32 p, f32 h, f32 s, f32 x, f32 y, f32 z);

#endif
