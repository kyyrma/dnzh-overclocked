#ifndef ENEMY_MOVEMENT_H
#define ENEMY_MOVEMENT_H

#include "gamenames.h"

s32 enemy_step_speed(s16 sprite, s32 family, s32 speed);
void enemy_end_stride(Pose *pose);
void enemy_advance_stride(Pose *pose);

#endif
