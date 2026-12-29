#include "snapshot_sections.h"

#include "common.h"
#include "code0/17B30.h"
#include "code0/code0.h"

#include "anim.h"
#include "firstperson.h"
#include "gamenames.h"
#include "player_state.h"
#include "weapon.h"
#include "arms.h"

#define PUMP_SETTLE_TICKS 20

static Anim *const sStandingArms[][2] = {
    { &gAnimRunLong, &gAnimStandLong },
    { &gAnimSidestepRightPair, &gAnimAimPair },
    { &gAnimSidestepLeftPair, &gAnimAimPair },
    { &gAnimRunAimPair, &gAnimAimPair },
};

static Anim *const sOneArmed[] = { &gAnimRunAimOneHanded, &gAnimSidestepRight, &gAnimSidestepLeft };

static bool sPumpPlayingOut[MAXPLAYERS];

static Anim *aim_one_handed(s16 weapon)
{
    if (weapon == WEAPON_BLASTER)
        return &gAnimAimBlaster;
    return (weapon == WEAPON_PEACEKEEPER) ? &gAnimAimPeacekeeper : &gAnimAimOneHanded;
}

s16 arms_shot_frame(s16 player, const Anim *from, const Anim *to, s16 frame)
{
    s16 last = anim_frames(to) - 1;
    s16 lastBefore = anim_frames(from) - 1;

    if (firstperson_shows_arms(player))
        return MIN(frame, last - 1);
    return ((frame * last) + (lastBefore / 2)) / lastBefore;
}

bool arms_play_out_pump(s16 player, Pose *pose, bool weaponBusy, bool *settle)
{
    bool pump = anim_is_pump(POSE_UPPER_ANIM(pose));
    bool busy = weaponBusy;

    if (pump)
    {
        if (busy && sPumpPlayingOut[player])
            startUpperAnim(pose, POSE_UPPER_ANIM(pose), ANIM_BLEND_TICKS);

        sPumpPlayingOut[player] = !busy && (POSE_UPPER_FRAME(pose) > 0) &&
                                  (POSE_UPPER_FRAME(pose) < (anim_frames(POSE_UPPER_ANIM(pose)) - 1));
        busy |= sPumpPlayingOut[player];
    }
    else
        sPumpPlayingOut[player] = false;

    *settle = pump && !busy;
    return busy;
}

void arms_settle(Pose *pose)
{
    if (!anim_is_pump(POSE_UPPER_ANIM(pose)))
    {
        POSE_UPPER_FADE_LEFT(pose) = POSE_UPPER_FADE_LENGTH(pose) = PUMP_SETTLE_TICKS;
        pose->settling = 1;
    }
}

bool arms_swim_armed(s16 player)
{
    return player_is_underwater(&gPlayer[player]) && firstperson_shows_arms(player);
}

Anim *arms_pick_steady(s16 weapon, Anim *arms)
{
    Anim *standing = anim_fired_standing(arms);
    s32 i;

    if (standing != NULL)
        return standing;
    for (i = 0; i < ARRAY_COUNT(sStandingArms); i++)
        if (arms == sStandingArms[i][0])
            return sStandingArms[i][1];
    if (anim_among(arms, sOneArmed, ARRAY_COUNT(sOneArmed)))
        return weapon_is_one_handed(weapon) ? aim_one_handed(weapon) : &gAnimStandLong;
    return arms;
}
