#ifndef CORPSE_H
#define CORPSE_H

#include "common.h"
#include "code0/engine.h"
#include "code0/data/modelinfo.h"

#define CORPSE_RETURN_SECONDS 25

/* an actor animation the game has no number for, one of the player's deaths, a short slump forward */
#define CORPSE_ANIMATION_SLUMP_FORWARD 200

#define ACTOR_FROZEN 0x40

/* the port's own Actor flags, in bits the game does not use */
#define ACTOR_HITTABLE           0x02000000
#define ACTOR_EGG_BURST          0x04000000
#define ACTOR_BODY_FOLLOWED      0x08000000
#define ACTOR_POOL_OWED          0x10000000
#define ACTOR_WEAPON_OWED        0x20000000
#define ACTOR_SETTLED            0x40000000
#define ACTOR_PLAYER_BODY        0x80000000
#define ACTOR_GIB_LEAVES_NO_POOL ACTOR_BODY_FOLLOWED

void corpse_load_map(void);
void corpse_forget_sprite(s16 sprite);
void corpse_on_death(s16 sprite);
bool corpse_has_returned(s16 sprite);
bool corpse_will_return(s16 sprite);
void corpse_tick(void);
void corpse_tick_body(s16 sprite, bool mapRespawnsDukes);
void corpse_tick_dying(s16 sprite);
bool corpse_is_kept(s16 sprite);
s32 corpse_death_animation(s16 sprite, s32 animation);
void corpse_fall_without_leg(s16 sprite);
bool corpse_is_root_carried(s16 sprite);
void corpse_carry_dying(s16 sprite);
bool corpse_try_owe_pool(s16 sprite);
bool corpse_is_pool_owed(s16 body);
bool corpse_try_owe_weapon(s16 sprite);
void corpse_drop_weapon(s16 sprite);
void corpse_drop_weapon_beside(s16 sprite);
bool corpse_try_take_hit(s16 sprite, s16 source, u32 hitMask);
bool corpse_is_in_blast(const SpriteType *from, const SpriteType *spr, s32 reach);
void corpse_blast(s16 blast, s32 reach);
void corpse_burst_player(s16 player);
void corpse_leave_player(s16 player);
ModelInfo *corpse_get_hit_box(s16 sprite, ModelInfo *model, ModelInfo *box);

#endif
