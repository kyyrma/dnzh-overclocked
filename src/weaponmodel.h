#ifndef WEAPONMODEL_H
#define WEAPONMODEL_H

#include "common.h"
#include "model.h"

void weaponmodel_play(s16 sprite, s16 weapon, const char *animation);
void weaponmodel_mark_early_reload(s16 player);
void weaponmodel_load_map(void);
void weaponmodel_tick(s16 player);
bool weaponmodel_draw_pickup(s16 picnum);
bool weaponmodel_get_pickup_bounds(s16 picnum, f32 low[3], f32 high[3]);
bool weaponmodel_draw_icon(s32 weapon);
bool weaponmodel_get_icon_bounds(s16 weapon, f32 low[3], f32 high[3]);
bool weaponmodel_find_marker(s16 weapon, Marker marker, f32 at[3]);
bool weaponmodel_get_marker_motion(s16 player, s16 weapon, Marker marker, f32 moved[3], f32 *pitched);
bool weaponmodel_leads_reload(s16 player, s16 weapon);
void weaponmodel_draw_held(s16 sprite, s16 weapon, s16 limb, bool paired, s16 player);

#endif
