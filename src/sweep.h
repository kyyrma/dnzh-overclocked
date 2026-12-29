#ifndef SWEEP_H
#define SWEEP_H

#include "common.h"

/* The game's 2D clip can miss enemies when rockets enter from below at steep angles.
   Move the rocket to the point of contact and return the enemy sprite, or -1 on a miss. */
s16 sweep_find_enemy(s16 sprite, s32 fromX, s32 fromY, s32 fromZ, s16 fromSector);

#endif
