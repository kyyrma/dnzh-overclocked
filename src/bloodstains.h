#ifndef BLOODSTAINS_H
#define BLOODSTAINS_H

#include "common.h"
#include "code0/engine.h"

void bloodstains_load_map(void);
void bloodstains_tick(void);
bool bloodstains_is_shown(void);
bool bloodstains_is_body_green(s32 bodyType);
s32 bloodstains_get_gib_colour(s16 picnum);
bool bloodstains_is_gib_green(s16 picnum);
bool bloodstains_is_body_part(s16 picnum);
s32 bloodstains_spill_pool(s16 sprite, bool evenBesideAnother);
void bloodstains_spill_spaced_pool(s16 sprite);
void bloodstains_on_body_gibbed(s16 sprite);
void bloodstains_land(s16 sprite, bool mayPool);
void bloodstains_leave_gib_pool(s16 sprite);
void bloodstains_splat_wall(s16 sprite, s16 wallnum);
void bloodstains_splat_ceiling(s16 sprite);
bool bloodstains_try_settle_wall_drip(s16 sprite);
bool bloodstains_is_on_ceiling(const SpriteType *spr);
bool bloodstains_has_pool_near(s32 x, s32 y, s32 sector);

#endif
