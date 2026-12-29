#ifndef PLAYER_STATE_H
#define PLAYER_STATE_H

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/code0.h"
#include "coop.h"
#include "gamedefs.h"
#include "gamenames.h"

static inline bool game_is_solo_live(void)
{
    return (gGameState == GAME_STATE_PLAY) && (gPlayerCount == 1) && gNotPlayback;
}

static inline f32 sprite_scale(const SpriteType *spr)
{
    return spr->xrepeat / (f32)XREPEAT_FULL_SIZE;
}

static inline bool sprite_is_free(const SpriteType *spr)
{
    return spr->statnum == MAXSTATUS;
}

static inline Actor *sprite_actor(s16 sprite)
{
    return (gActorSpriteMap[sprite] < 0) ? NULL : &gActor[gActorSpriteMap[sprite]];
}

static inline Pose *sprite_pose(s16 sprite)
{
    return (gActorSpriteMap[sprite] < 0) ? NULL : &gActorPose[gActorSpriteMap[sprite]];
}

static inline void sprite_enter_sector(s16 sprite, s16 sector)
{
    if ((sector >= 0) && (sector != gpSprite[sprite].sectnum))
        changeSpriteSect(sprite, sector);
}

static inline s16 sprite_player(s16 sprite)
{
    return (gpSprite[sprite].statnum == STAT_PLAYER) ? SPRITE_OWNER(&gpSprite[sprite]) : -1;
}

static inline ModelInfo *prop_model(s16 picnum)
{
    s32 index = picnum - MODELLIST;

    return ((index >= 0) && (index < ARRAY_COUNT(gModelList))) ? gModelList[index] : NULL;
}

static inline Actor *player_actor(s16 player)
{
    return sprite_actor(PLAYER_SPRITE(&gPlayer[player]));
}

static inline Pose *player_pose(s16 player)
{
    return sprite_pose(PLAYER_SPRITE(&gPlayer[player]));
}

/* the player must have an actor, which player_has_actor answers */
static inline s16 player_weapon(s16 player)
{
    return ACTOR_WEAPON(player_actor(player));
}

static inline bool player_has_actor(s16 player)
{
    return gActorSpriteMap[PLAYER_SPRITE(&gPlayer[player])] >= 0;
}

static inline bool player_is_dead(const Player *who)
{
    return PLAYER_DEATH_STATE(who) != 0;
}

/* A landing or drowning hit can take the last health after this tick's death check. */
static inline bool player_has_health(s16 player)
{
    s16 sprite = PLAYER_SPRITE(&gPlayer[player]);
    const Actor *actor = ((u16)sprite < MAXSPRITES) ? sprite_actor(sprite) : NULL;

    return (actor != NULL) && (ACTOR_HEALTH(actor) > 0);
}

static inline bool player_is_watching_camera(const Player *who)
{
    return PLAYER_CAMERA_SPRITE(who) != NO_CAMERA;
}

static inline bool player_can_act(const Player *who)
{
    return !player_is_dead(who) && !player_is_watching_camera(who);
}

static inline bool player_is_in_live_play(s16 player)
{
    return (gGameState == GAME_STATE_PLAY) && gNotPlayback && (gCharacterSelect[player] == CHARACTER_SELECT_DONE) &&
           player_can_act(&gPlayer[player]) && !coop_is_sitting_out(player);
}

static inline bool player_is_in_campaign_play(s16 player)
{
    return CAMPAIGN && player_is_in_live_play(player);
}

static inline bool player_is_in_cutscene(const Player *who)
{
    return PLAYER_CAMERA_SPRITE(who) >= CUTSCENE_CAMERA;
}

static inline s16 player_camera_sprite(const Player *who)
{
    return PLAYER_CAMERA_SPRITE(who) & (CUTSCENE_CAMERA - 1);
}

static inline bool player_is_underwater(const Player *who)
{
    return PLAYER_UNDERWATER(who) != 0;
}

static inline bool player_is_at_surface(const Player *who)
{
    return PLAYER_AT_SURFACE(who) != 0;
}

static inline bool player_is_on_ladder(const Player *who)
{
    return PLAYER_ON_LADDER(who) != 0;
}

static inline bool player_is_on_floor(const Player *who)
{
    return PLAYER_ON_FLOOR(who) != 0;
}

static inline bool player_is_in_vent(const Player *who)
{
    return PLAYER_IN_VENT(who) != 0;
}

static inline bool player_is_in_water(const Player *who)
{
    return PLAYER_IN_WATER(who) != 0;
}

static inline bool player_is_ducking_in_cart(const Player *who)
{
    return PLAYER_CART_DUCKING(who) != 0;
}

static inline bool player_is_scoped(const Player *who)
{
    return PLAYER_SCOPE_MODE(who) != 0;
}

static inline bool player_is_knocked_down(const Player *who)
{
    return PLAYER_KNOCKDOWN_TICKS(who) > 0;
}

static inline void player_hold_off_taunt(Player *who)
{
    PLAYER_IDLE_TICKS(who) = MIN(PLAYER_IDLE_TICKS(who), IDLE_TAUNT_TICKS - 1);
}

static inline bool player_is_on_foot(const Player *who)
{
    return player_can_act(who) && !player_is_underwater(who) && !player_is_at_surface(who) && !player_is_on_ladder(who);
}

static inline bool player_has_hands_free(const Player *who)
{
    return player_is_on_foot(who) && !player_is_in_vent(who) && !player_is_scoped(who) && !player_is_knocked_down(who);
}

static inline bool player_has_room_to_stand(const Player *who)
{
    const SpriteType *body = &gpSprite[PLAYER_SPRITE(who)];

    return getCeilzOfSlope(who->cursectnum, body->x, body->y) <= body->z - STANDING_HEIGHT + HEAD_MARGIN;
}

static inline bool player_can_see(const Player *who, s32 x, s32 y, s32 z, s16 sector)
{
    return canSee(who->xpos, who->ypos, who->zpos, who->cursectnum, x, y, z, sector) != 0;
}

#endif
