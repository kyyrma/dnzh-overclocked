#include "common.h"
#include "code0/main.h"
#include "code0/code0.h"

#include "configfile.h"
#include "coop.h"
#include "crouch.h"
#include "crouch_walk.h"
#include "gamenames.h"
#include "walk.h"
#include "movement.h"

#define LADDER_FAST_PERCENT 150

void movement_tick(s16 player, bool controlled)
{
    crouch_tick(player, controlled);
    walk_tick(player, controlled);
}

s32 movement_speed(s16 player, s32 speed)
{
    return crouch_speed(player, walk_speed(player, speed));
}

f32 movement_ground_percent(s16 player)
{
    f32 percent = SKIN_SPEED_PERCENT(&gCharacterSkins[gPlayer[player].skin]);

    /* The title's attract demos replay inputs that were recorded at the original speed. */
    if (!CAMPAIGN || !gNotPlayback)
        return percent;
    return (percent * configMoveSpeed) / 100.0f;
}

s32 movement_climb(s32 zvect)
{
    return (CAMPAIGN && configFasterLadders) ? (zvect * LADDER_FAST_PERCENT) / 100 : zvect;
}

void movement_legs(s16 player, Anim **moving, Anim **still)
{
    walk_legs(player, moving);
    crouch_legs(player, moving, still);
}

bool movement_strides(const Anim *anim)
{
    return walk_is_stride(anim) || crouch_walk_is_stride(anim);
}
