#ifndef ROUTE_H
#define ROUTE_H

#include "common.h"

void route_load_map(void);
s32 route_find_step(s32 from, const u8 *isGoal, s32 *x, s32 *y, s32 *rise, s32 *portal);
void route_avoid(s32 portal);

#endif
