#ifndef MIST_H
#define MIST_H

#include "common.h"

#define MIST_BLOOD_TICKS 10

typedef enum { MIST_CREEPING, MIST_BURSTING } MistStyle;
typedef enum { MIST_GREEN, MIST_MAROON } MistColour;

void mist_init(void);

/* Width is in map units. The tick count includes fade-in. The style adds its own fade-out. */
void mist_spawn(MistStyle style, MistColour colour, s32 x, s32 y, s32 z, s16 sector, s32 width, s32 ticks);
void mist_tick(void);

#endif
