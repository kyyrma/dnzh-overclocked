#ifndef KICK_ANIM_H
#define KICK_ANIM_H

#include "common.h"
#include "anim.h"

#define KICK_FRAMES 24

typedef enum { KICK_OUTSIDE, KICK_INSIDE, KICK_SIDES } KickSide;

#define KICK_ANIM_COUNT (HOLD_COUNT * KICK_SIDES)

Anim *kick_anim_of(Hold hold, KickSide side);
bool kick_anim_is_kick(const Anim *anim);
Anim *kick_anim_at(s32 index);

#endif
