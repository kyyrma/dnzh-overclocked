#ifndef GLASS_H
#define GLASS_H

#include "common.h"

void glass_load_map(void);
bool glass_strike(u16 wall);
void glass_pass_holes(s32 vx, s32 vy, s32 vz, s16 *sector, s16 *wall, s16 *sprite, s32 *x, s32 *y, s32 *z);
s32 glass_clip_move(s32 *x, s32 *y, s32 *z, s16 *sector, s32 vx, s32 vy, s32 walldist, s32 ceildist, s32 flordist,
                    u32 cliptype);
void glass_tick(void);
bool glass_draw_pane(u16 wall);
void glass_draw(void);

#endif
