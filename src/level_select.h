#ifndef LEVEL_SELECT_H
#define LEVEL_SELECT_H

#include "common.h"
#include "code0/code0.h"
#include "gamenames.h"

#define THUMBNAIL_DIM_ALPHA 110

/* The carousel reads injected mouse presses as pad buttons. */
void level_select_tick(MenuObject **thumbnails, s32 count, s32 chosen, bool offersGear);
void level_select_release_buttons(void);
void level_select_draw(void);

#endif
