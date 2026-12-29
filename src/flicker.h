#ifndef FLICKER_H
#define FLICKER_H

#include "common.h"

void flicker_forget(void);
void flicker_after_tick(void);
void flicker_apply(f32 blend);
/* Restore the original sector and wall shades after drawing, before the next tick or save. */
void flicker_restore(void);

#endif
