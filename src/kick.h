#ifndef KICK_H
#define KICK_H

#include "common.h"
#include "anim.h"
#include "kick_anim.h"

void kick_tick(s16 player, bool controlled);
void kick_load_map(void);
void kick_legs(s16 player, Anim **moving, Anim **still);
bool kick_is_striking(void);
s32 kick_fist_reach(s32 reach);
void kick_aim_fist(s32 x, s32 y, s32 z, s16 *heading, s32 *slope);
bool kick_fist_lands(s16 sprite);
void kick_fist_puff(s32 x, s32 y, s32 z, s16 sector, s16 back, s16 sprite, s16 wall);
bool kick_shows_leg(s16 sprite);
Anim *kick_from_inside(const Anim *shown, const Anim *stand);
void kick_punch_pose(s16 sprite, s16 limb, u16 *angles);

#endif
