#ifndef CROUCH_H
#define CROUCH_H

#include "common.h"
#include "anim.h"

void crouch_tick(s16 player, bool controlled);
s32 crouch_speed(s16 player, s32 top);
void crouch_legs(s16 player, Anim **moving, Anim **still);
bool crouch_is_on(s16 player);
void crouch_load_map(void);
bool crouch_is_cramped(s16 player);
bool crouch_ease_height(s16 player, s32 height);
s32 crouch_wading_depth(s16 player, s32 depth);
void crouch_leap(s16 player);
s32 crouch_camera_rise(s16 player);
void crouch_keep_stature(s16 player);
void crouch_show_true_heights(bool shown);
u8 crouch_claim_strides(s16 player, u8 strides);
bool crouch_swings_limb(s16 sprite, s16 limb);

#endif
