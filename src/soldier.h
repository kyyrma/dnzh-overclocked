#ifndef SOLDIER_H
#define SOLDIER_H

#include "common.h"

bool soldier_is_dying(s16 sprite);
void soldier_burst_dying(s16 sprite);
void soldier_burst(s16 sprite);
void soldier_blast(s16 blast, s32 reach);
void soldier_tick(void);

#endif
