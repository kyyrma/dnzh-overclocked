#ifndef RIGIDBODY_H
#define RIGIDBODY_H

#include "common.h"

/* Demos use 1.97 per tick. The game's 126 map Z units would give 1.96875. */
#define RIGIDBODY_GIB_GRAVITY 1.97f

void rigidbody_tick(void);
void rigidbody_take(s16 sprite);
void rigidbody_throw(s16 sprite, f32 asideX, f32 asideY);
void rigidbody_drop_thrown(s16 sprite);
bool rigidbody_move_thrown(s16 sprite);
bool rigidbody_is_in_flight(s16 sprite);
/* Longest side of the scaled hull box in map XY units, or zero without a hull. */
s32 rigidbody_get_width(s16 sprite);
void rigidbody_blend(f32 blend);

#endif
