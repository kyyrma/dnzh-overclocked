#ifndef PROPMODEL_H
#define PROPMODEL_H

#include "common.h"

/* A one-shot clip blocks the next use. Loops and held poses do not. */
bool propmodel_is_playing(s16 sprite);
bool propmodel_draw(s16 picnum);
bool propmodel_get_bounds(s16 picnum, f32 low[3], f32 high[3]);

#endif
