#ifndef AUTOMAP_H
#define AUTOMAP_H

#include "common.h"

enum { AUTOMAP_OFF, AUTOMAP_EXPLORED, AUTOMAP_WHOLE };

void automap_load_map(void);
void automap_frame(void);
bool automap_is_open(s16 player);
void automap_begin_draw(void);
void automap_draw(void);
/* Call after automap_draw for this view. The edges are at -1 and 1, as in framing_project. */
void automap_project(s32 x, s32 y, f32 *across, f32 *above);

#endif
