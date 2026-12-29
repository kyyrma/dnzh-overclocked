#ifndef WALK_SIDESTEP_H
#define WALK_SIDESTEP_H

#include "common.h"
#include "anim.h"

#define WALK_SIDESTEP_ANIM_COUNT SIDESTEP_COUNT

bool walk_sidestep_is_stride(const Anim *anim);
Anim *walk_sidestep_anim_of(const Anim *run);
Anim *walk_sidestep_at(s32 index);

#endif
