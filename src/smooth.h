#ifndef SMOOTH_H
#define SMOOTH_H

#include "common.h"
#include "code0/pragmas.h"

/* Skip interpolation if either X or Y moves more than this many map units in one tick. */
#define SMOOTH_TELEPORT_DISTANCE 2048

static inline bool smooth_is_teleport(s32 dx, s32 dy)
{
    return (klabs(dx) > SMOOTH_TELEPORT_DISTANCE) || (klabs(dy) > SMOOTH_TELEPORT_DISTANCE);
}

/* Capture the world before and after each tick. For each draw, smooth_apply temporarily
   interpolates sprites, views and menu objects. smooth_restore puts the live state back. */

/* Fractional parts of the current view angles in game angle units. */
void smooth_view_fine(f32 *yaw, f32 *pitch);
/* Keep a new or teleported sprite at its destination throughout this tick. */
void smooth_mark_teleported(s16 sprite);
void smooth_before_tick(void);
void smooth_after_tick(void);
void smooth_apply(f32 blend);
void smooth_restore(void);
/* Invalidate both world samples across a load. */
void smooth_forget(void);

#endif
