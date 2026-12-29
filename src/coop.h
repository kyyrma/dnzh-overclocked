#ifndef COOP_H
#define COOP_H

#include "common.h"
#include "libmus.h"
#include "code0/engine.h"

extern u8 gCoop;

void coop_load_map(void);
void coop_tick(void);
s32 coop_count_views(void);
bool coop_is_sitting_out(s16 player);
bool coop_can_respawn(s16 player);
void coop_stand_beside(s16 player);
void coop_move_host_to_trigger(s16 player);
s16 coop_find_nearest_player(SpriteType *spr, s32 *dist);
bool coop_is_other_player_near(SpriteType *spr, s16 sprite, s32 dist);
void coop_wake_around_others(void);
void coop_remember_positions(void);
void coop_share_key(s32 key);
void coop_give_respawn_kit(s16 player);
bool coop_blocks_damage(s16 player, s16 source);
musHandle coop_play_player_sound(s16 player, u16 sound);
musHandle coop_play_select_sound(s16 player, u16 sound);

#endif
