#ifndef MOUSELOOK_H
#define MOUSELOOK_H

#include "common.h"

void mouselook_load_map(void);
void mouselook_frame(void);
void mouselook_tick(void);
void mouselook_before_tick(void);

/* The step is committed this tick. Pending motion is still outside the simulation. */
typedef struct {
    s32 stepYaw, stepPitch;
    f32 pendingYaw, pendingPitch;
    f32 viewPitch;
} MouseOffset;

MouseOffset mouselook_view_offset(f32 blend);
bool mouselook_take_moved(void);
s16 mouselook_push_stick_pitch(s16 pitch, s32 push);

#endif
