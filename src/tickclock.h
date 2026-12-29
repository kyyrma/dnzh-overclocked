#ifndef TICKCLOCK_H
#define TICKCLOCK_H

#include "common.h"

s32 tickclock_advance(f64 seconds);
void tickclock_reset(void);
/* Fraction of a tick left after tickclock_advance. For interpolation, 0 is the state
   before the latest tick and 1 is the state after it. */
f32 tickclock_get_blend(void);

#endif
