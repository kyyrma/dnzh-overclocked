#ifndef WALK_H
#define WALK_H

#include "common.h"
#include "anim.h"

void walk_tick(s16 player, bool controlled);
bool walk_is_on(s16 player);
s32 walk_speed(s16 player, s32 top);
void walk_legs(s16 player, Anim **moving);
bool walk_is_stride(const Anim *anim);
bool walk_plays_backward(s16 player, const Anim *legs);
void walk_square_torso(const Anim *upper, const Anim *legs, s16 frame, f32 share, u16 *angles);
s32 walk_camera_reach(s16 player, s32 reach);

#endif
