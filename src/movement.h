#ifndef MOVEMENT_H
#define MOVEMENT_H

#include "common.h"
#include "anim.h"

void movement_tick(s16 player, bool controlled);
s32 movement_speed(s16 player, s32 speed);
f32 movement_ground_percent(s16 player);
s32 movement_climb(s32 zvect);
void movement_legs(s16 player, Anim **moving, Anim **still);
bool movement_strides(const Anim *anim);

#endif
