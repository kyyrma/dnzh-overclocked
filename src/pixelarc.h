#ifndef PIXELARC_H
#define PIXELARC_H

#include "common.h"

typedef enum {
    PIXELARC_RED,
    PIXELARC_GREEN,
    PIXELARC_YELLOW,
} PixelarcColour;

void pixelarc_load_map(void);
void pixelarc_start_trail(s16 sprite);
void pixelarc_spawn_moving(const f32 pos[3], const f32 speed[3], f32 gravity, s16 lifeTicks, PixelarcColour colour,
                             f32 tickFraction);
void pixelarc_tick(void);
void pixelarc_draw(void);

#endif
