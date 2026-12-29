#ifndef WEAPON_SELECT_H
#define WEAPON_SELECT_H

#include "common.h"

#define WEAPON_SELECT_GROUPS     10
#define WEAPON_SELECT_GROUP_SIZE 4

void weapon_select_load_map(void);
bool weapon_select_is_listed(s16 weapon);
const char *weapon_select_get_name(s16 weapon);
const u8 *weapon_select_get_group(s32 group);
const char *weapon_select_get_group_name(s32 group);
s32 weapon_select_list_order(u8 *order);
bool weapon_select_ready(s16 player);
void weapon_select_from_wheel(s16 player, s16 weapon);
s16 weapon_select_scroll(s16 player, s32 step);
void weapon_select_picked_up(s16 player, s16 weapon, bool alreadyOwned);
void weapon_select_frame(void);

#endif
