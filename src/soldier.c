#include "common.h"
#include "names.h"
#include "code0/main.h"
#include "code0/code0.h"
#include "code0/engine.h"
#include "code0/41940.h"

#include "configfile.h"
#include "corpse.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "limbs.h"
#include "player_state.h"
#include "severedlimb.h"
#include "soldier.h"

static const u16 sPropStats[] = { STAT_PROP, STAT_SPRITE_SWITCH };

static const u16 sBurstPieces[][2] = {
    { 1 << LIMB_HEAD, 0 },
    { (1 << LIMB_LEFT_SHIN) | (1 << LIMB_LEFT_FOOT), 0 },
    { (1 << LIMB_RIGHT_SHIN) | (1 << LIMB_RIGHT_FOOT), 0 },
    { 1 << LIMB_LEFT_HAND, 1 << LIMB_LEFT_FOREARM },
    { 1 << LIMB_RIGHT_HAND, 1 << LIMB_RIGHT_FOREARM },
};

static bool is_soldier(s16 picnum)
{
    return (picnum == MARINE) || (picnum == SERGEANT);
}

/* tickProp's death code also runs from the idle and answer states once health is below zero */
static bool about_to_die(s16 sprite)
{
    s32 state = SPRITE_STATE(&gpSprite[sprite]);
    bool hurt = (ACTOR_HEALTH(sprite_actor(sprite)) < 0);

    return ((state >= ACTOR_STATE_DEATH_START) && (state <= ACTOR_STATE_DEATH_ENDS)) ||
           (hurt &&
            ((state == ACTOR_STATE_IDLE) || (state == ACTOR_STATE_ANSWER_START) || (state == ACTOR_STATE_ANSWER_PLAYS)));
}

bool soldier_is_dying(s16 sprite)
{
    const SpriteType *spr = &gpSprite[sprite];

    return is_soldier(spr->picnum) && (sprite_actor(sprite) != NULL) && (spr->statnum != STAT_CORPSE) &&
           (SPRITE_STATE(spr) >= ACTOR_STATE_DEATH_PLAYS) && (SPRITE_STATE(spr) <= ACTOR_STATE_DEATH_ENDS) &&
           !player_is_watching_camera(&gPlayer[0]);
}

void soldier_burst_dying(s16 sprite)
{
    corpse_carry_dying(sprite);
    gibActor(sprite);
    deleteActor(sprite);
}

void soldier_burst(s16 sprite)
{
    s32 piece;

    if (!configGibbing || (!is_soldier(gpSprite[sprite].picnum) && (gpSprite[sprite].statnum != STAT_PLAYER)))
        return;
    for (piece = 0; piece < ARRAY_COUNT(sBurstPieces); piece++)
        if (severedlimb_throw(sprite, sBurstPieces[piece][0]) < 0)
            severedlimb_throw(sprite, sBurstPieces[piece][1]);
}

void soldier_blast(s16 blast, s32 reach)
{
    SpriteType *from = &gpSprite[blast];
    s32 list;
    s16 sprite, next;

    if (!configGibbing || player_is_watching_camera(&gPlayer[0]))
        return;

    for (list = 0; list < ARRAY_COUNT(sPropStats); list++)
    {
        for (sprite = gHeadSpriteStat[sPropStats[list]]; sprite >= 0; sprite = next)
        {
            SpriteType *spr = &gpSprite[sprite];

            next = gNextSpriteStat[sprite];
            if (!is_soldier(spr->picnum) || (sprite_actor(sprite) == NULL) || !corpse_is_in_blast(from, spr, reach))
                continue;

            /* a dying body already took this blast's damage from the game */
            if (about_to_die(sprite) && !soldier_is_dying(sprite))
                soldier_burst_dying(sprite);
        }
    }
}

void soldier_tick(void)
{
    s32 list;
    s16 sprite;

    for (list = 0; list < ARRAY_COUNT(sPropStats); list++)
    {
        for (sprite = gHeadSpriteStat[sPropStats[list]]; sprite >= 0; sprite = gNextSpriteStat[sprite])
        {
            if (!soldier_is_dying(sprite))
                continue;
            /* the game clears the hitscan bit when the death starts */
            if (configGibbing)
                gpSprite[sprite].cstat |= CSTAT_HITSCAN;
            corpse_tick_dying(sprite);
            corpse_drop_weapon_beside(sprite);
        }
    }
}
