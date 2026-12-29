#ifndef USE_H
#define USE_H

#include "common.h"
#include "code0/data/D8D20.h"
#include "gamenames.h"
#include "model.h"

/* The game passes the sprite and wall indices found in reach, -1 for either miss. True consumes the press.
   On the delayed call from touch(), this replaces both indices with those saved on the press and returns false
   so the game can process them even if the player turned away. */
bool use_start_reach(s16 player, s16 *sprite, s16 *wall);
/* Always returns properties. Ordinary scenery has no type and may carry Duke Talk lines. */
const PropProperties *use_prop(s16 sprite);
const PropSound *use_pick_sound(const PropChoices *choices, u32 skip);
u32 use_sound_id(s16 sprite, PropEvent event);
s16 use_find_sprite_at(s32 x, s32 y, s32 z, bool dukeTalkOnly);
s32 use_look(s16 player, bool doors, s16 *hitSector, s16 *hitWall, s16 *hitSprite, s32 *hitX, s32 *hitY, s32 *hitZ);
void use_tick(s16 player, bool controlled);
void use_tick_sounds(void);
/* Use found nothing in reach. Non-player actors pass -1. */
void use_missed(s16 player);
void use_replay_faced_prop(s16 player, s16 target);
void use_forget_sprite(s16 sprite);
void use_load_map(void);
void use_door_opened(s16 sector);
bool use_swing_blocked(s16 sprite);
void use_swing_finished(s16 sector);
bool use_prop_is_on(s16 sprite);
bool use_prop_was_used(s16 sprite);
bool use_get_prop_used_ticks(s16 sprite, f32 *since);
bool use_prop_was_switched_on(s16 sprite);
/* The seed stays fixed until the next switch on, so the off clip can match the on variant. */
u32 use_get_prop_switch_seed(s16 sprite);
Anim *use_pick_arms(s16 player);
bool use_is_reaching(s16 player);
bool use_empties_hands(s16 player);
bool use_hides_weapon(s16 sprite);

#endif
