#include "snapshot_sections.h"

#include <math.h>

#include "common.h"
#include "code0/main.h"
#include "code0/code0.h"

#include "anim.h"
#include "configfile.h"
#include "crouch.h"
#include "gamenames.h"
#include "input.h"
#include "mathutil.h"
#include "player_state.h"
#include "walk_sidestep.h"
#include "walk.h"

#define SLOWDOWN          3
/* The gap keeps small stick movements from toggling between walking and running. */
#define START_WALK_BELOW  0.8f
#define KEEP_WALK_BELOW   0.85f
#define GAIT_BLEND_TICKS  6.0f

#define CAMERA_REACH ((CAMERA_STANDING_REACH + CAMERA_RUNNING_REACH) / 2)

static bool sWalking[MAXPLAYERS];
static f32 sSlowed[MAXPLAYERS];

static f32 stick_push(s16 player)
{
    f32 ahead = input_player_value(player, ACT_MOVE_FORWARD) - input_player_value(player, ACT_MOVE_BACK);
    f32 aside = input_player_value(player, ACT_STRAFE_RIGHT) - input_player_value(player, ACT_STRAFE_LEFT);

    return sqrtf((ahead * ahead) + (aside * aside));
}

void walk_tick(s16 player, bool controlled)
{
    const Player *who = &gPlayer[player];
    bool held = controlled && input_player_down(player, ACT_WALK);
    f32 pushed = controlled ? stick_push(player) : 0.0f;
    bool eased = (pushed > 0.0f) && (pushed < (sWalking[player] ? KEEP_WALK_BELOW : START_WALK_BELOW));

    sWalking[player] = configWalk && !crouch_is_on(player) && player_is_on_foot(who) && (held || eased);
    if (gMoveDirection[player] == 0)
        sSlowed[player] = sWalking[player] ? 1.0f : 0.0f;
    else
        sSlowed[player] = ease_toward_unit(sSlowed[player], sWalking[player], GAIT_BLEND_TICKS);
}

bool walk_is_on(s16 player)
{
    return sWalking[player];
}

s32 walk_speed(s16 player, s32 top)
{
    return top - (s32)((top - (top / SLOWDOWN)) * sSlowed[player]);
}

void walk_legs(s16 player, Anim **moving)
{
    Anim *sidestep;

    if (!sWalking[player])
        return;

    sidestep = walk_sidestep_anim_of(*moving);
    if (anim_runs(*moving))
        *moving = &gAnimSceneWalk;
    else if (sidestep != NULL)
        *moving = sidestep;
}

bool walk_is_stride(const Anim *anim)
{
    return (anim == &gAnimSceneWalk) || walk_sidestep_is_stride(anim);
}

bool walk_plays_backward(s16 player, const Anim *legs)
{
    return (player >= 0) && (legs == &gAnimSceneWalk) && (gMoveDirection[player] == STRIDE_BACK);
}

void walk_square_torso(const Anim *upper, const Anim *legs, s16 frame, f32 share, u16 *angles)
{
    s16 turned[3];
    s32 i;

    if ((upper == legs) || !walk_is_stride(legs))
        return;

    anim_turned_from(legs, frame, &gAnimStandLong, turned);
    for (i = 0; i < 3; i++)
        angles[i] -= (s16)(turned[i] * share);
}

s32 walk_camera_reach(s16 player, s32 reach)
{
    return reach + (s32)((CAMERA_REACH - reach) * sSlowed[player]);
}
