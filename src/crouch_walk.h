#ifndef CROUCH_WALK_H
#define CROUCH_WALK_H

#include "common.h"
#include "anim.h"

#define CROUCH_WALK_ANIM_COUNT 1

bool crouch_walk_is_stride(const Anim *anim);
Anim *crouch_walk_anim(void);
Anim *crouch_walk_at(s32 index);

#endif
