#ifndef POSEDBODY_H
#define POSEDBODY_H

#include "common.h"
#include "code0/data/modelinfo.h"

typedef struct {
    s32 limb;
    f32 at[3]; /* model units from the limb's joint */
} LimbPoint;

void posedbody_place_gib(s16 gib, s16 body);
void posedbody_place_limb(s16 gib, s16 body, s32 limb);
bool posedbody_get_limb_points(s16 body, const LimbPoint *points, s32 count, s32 (*out)[3]);
bool posedbody_get_box(s16 body, ModelInfo *box);

#endif
