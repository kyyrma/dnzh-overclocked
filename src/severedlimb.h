#ifndef SEVEREDLIMB_H
#define SEVEREDLIMB_H

#include "common.h"
#include "code0/data/modelinfo.h"

s16 severedlimb_throw(s16 sprite, u32 limbs);
bool severedlimb_draw(s16 sprite);
s32 severedlimb_get_models(s16 sprite, ModelInfo *models[], f32 offsets[][3], s32 *key);

#endif
