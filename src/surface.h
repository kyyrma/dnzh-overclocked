#ifndef SURFACE_H
#define SURFACE_H

#include "common.h"

/* Return the floor or ceiling height in world units and its upward normal in drawn coordinates, with Z down. */
void surface_get_plane(s16 sector, s32 x, s32 y, bool ceiling, s32 *z, f32 up[3]);
void surface_tilt(f32 v[3], const f32 up[3]);

#endif
