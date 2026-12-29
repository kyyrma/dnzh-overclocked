#ifndef VIBRATION_H
#define VIBRATION_H

#include "common.h"

/* The game's own cues, such as damage, explosions and secrets. */
void vibration_cue(s16 player, s32 strength, s32 ticks);
void vibration_on_fired(s16 sprite, s16 shot);

#endif
