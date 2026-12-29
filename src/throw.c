#include "snapshot_sections.h"

#include <math.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/41940.h"

#include "anim.h"
#include "arms.h"
#include "bots.h"
#include "configfile.h"
#include "gamenames.h"
#include "mathutil.h"
#include "options.h"
#include "player_state.h"
#include "pose.h"
#include "rigidbody.h"
#include "weapon.h"
#include "throw.h"

#define FULL_HOLD_TICKS    30
#define SPEED_MIN          1000.0f
#define SPEED_MAX          4096.0f
#define LIFT_RADIANS       0.17f
#define FALL_PER_SPEED     2.0f
#define DRAW_START_FRAME   4
#define COCKED_FRAME       14
#define RELEASE_FRAME      19
#define SWING_TICKS        3
#define RELEASE_BLEND_STEP 4

typedef struct {
    s16 held, heldBefore;
    bool released, fireWasDown, handEmpty;
} Throw;

static Throw sThrows[MAXPLAYERS];

static bool throwing(const Pose *arms)
{
    return (POSE_UPPER_ANIM(arms) == &gAnimThrow) || (POSE_UPPER_ANIM(arms) == &gAnimPlace);
}

static void aside_from_crosshair(const SpriteType *spr, s16 player, f32 aside[2])
{
    const Player *who = &gPlayer[player];
    bool behind = who->third_person && options_has_static_crosshair(player);
    f32 heading = who->ang * RADIANS_PER_ANGLE;
    f32 off;

    aside[0] = -sinf(heading);
    aside[1] = cosf(heading);
    off = (((behind ? gPlayerCamera[player].x : who->xpos) - spr->x) * aside[0]) +
          (((behind ? gPlayerCamera[player].y : who->ypos) - spr->y) * aside[1]);
    aside[0] *= off;
    aside[1] *= off;
}

void throw_load_map(void)
{
    memset(sThrows, 0, sizeof(sThrows));
}

void throw_tick(s16 player, Pose *arms)
{
    Throw *thrower = &sThrows[player];
    s16 weapon = player_weapon(player);
    bool fire = gFirePressed[player] != 0;

    arms->upperFrameFraction = 0.0f;
    if (throwing(arms))
        thrower->handEmpty = thrower->handEmpty && (POSE_UPPER_FRAME(arms) > RELEASE_FRAME);
    else
        thrower->handEmpty = thrower->handEmpty && (POSE_UPPER_FADING_ANIM(arms) == &gAnimPlace) &&
                             (POSE_UPPER_FADING_FRAME(arms) != -1);
    if (bots_is_bot(player))
        return;

    /* holding Fire winds up a throw. A tripbomb is placed, so it takes the press and nothing more */
    if (fire && thrower->fireWasDown && (weapon == WEAPON_TRIPBOMB))
        gFirePressed[player] = 0;
    thrower->fireWasDown = fire;
    if ((POSE_UPPER_ANIM(arms) == &gAnimPlace) && (POSE_UPPER_FRAME(arms) < (RELEASE_FRAME - 1)))
        POSE_UPPER_FRAME(arms)++;

    thrower->heldBefore = thrower->held;
    if (!configModernGrenades || (POSE_UPPER_ANIM(arms) != &gAnimThrow) || (POSE_UPPER_FRAME(arms) > RELEASE_FRAME))
    {
        thrower->held = thrower->heldBefore = 0;
        thrower->released = false;
        return;
    }

    if (!fire)
        thrower->released = true;
    if (!thrower->released)
    {
        f32 frame;

        thrower->held = MIN(thrower->held + 1, FULL_HOLD_TICKS);
        frame = DRAW_START_FRAME + ((COCKED_FRAME - DRAW_START_FRAME) * thrower->held / (f32)FULL_HOLD_TICKS);
        POSE_UPPER_FRAME(arms) = (s16)frame;
        arms->upperFrameFraction = frame - POSE_UPPER_FRAME(arms);
        POSE_UPPER_FADE_LENGTH(arms) = FULL_HOLD_TICKS;
        POSE_UPPER_FADE_LEFT(arms) = MAX(FULL_HOLD_TICKS - thrower->held, 1);
        return;
    }

    if (POSE_UPPER_FADE_LEFT(arms) > 0)
        POSE_UPPER_FADE_LEFT(arms) = MAX(POSE_UPPER_FADE_LEFT(arms) - RELEASE_BLEND_STEP, 1);
    if (((POSE_UPPER_FRAME(arms) == COCKED_FRAME) || (POSE_UPPER_FRAME(arms) == (COCKED_FRAME + 1))) &&
        (gWeaponState[player][weapon][WEAPON_STATE_CYCLE_TICKS] > SWING_TICKS))
        POSE_UPPER_FRAME(arms) = COCKED_FRAME;
    else if (POSE_UPPER_FRAME(arms) < (RELEASE_FRAME - 1))
        POSE_UPPER_FRAME(arms) = MAX(POSE_UPPER_FRAME(arms) + 1, DRAW_START_FRAME);
}

bool throw_waits(s16 player, const Pose *arms)
{
    s16 weapon = player_weapon(player);

    return weapon_is_thrown(weapon) && (weapon != WEAPON_PIPEBOMB_REMOTE) && !throwing(arms);
}

void throw_launch(s16 sprite, s16 player)
{
    SpriteType *spr = &gpSprite[sprite];
    f32 aside[2] = { 0.0f, 0.0f };

    spr->xrepeat = XREPEAT_FULL_SIZE;
    if (player >= 0)
        throw_mark_hand_empty(player);
    if (!configModernGrenades)
    {
        rigidbody_drop_thrown(sprite);
        return;
    }
    if ((player >= 0) && !bots_is_bot(player) && (!player_is_underwater(&gPlayer[player]) || arms_swim_armed(player)))
    {
        f32 speed = lerp(SPEED_MIN, SPEED_MAX, sThrows[player].held / (f32)FULL_HOLD_TICKS);
        f32 pitch = (PLAYER_LOOK_PITCH(&gPlayer[player]) * RADIANS_PER_ANGLE) - LIFT_RADIANS;

        SPRITE_XVEL(spr) = (s16)(cosf(pitch) * speed);
        SPRITE_ZVEL(spr) = (s16)(sinf(pitch) * speed * FALL_PER_SPEED);
        spr->ang = gPlayer[player].ang;
        aside_from_crosshair(spr, player, aside);
    }
    rigidbody_throw(sprite, aside[0], aside[1]);
}

f32 throw_strength(s16 player)
{
    const Throw *thrower = &sThrows[player];

    return lerp(thrower->heldBefore, thrower->held, pose_get_blend()) / FULL_HOLD_TICKS;
}

void throw_mark_hand_empty(s16 player)
{
    sThrows[player].handEmpty = true;
}

bool throw_empties_hand(s16 sprite)
{
    s16 player = sprite_player(sprite);

    return (player >= 0) && sThrows[player].handEmpty;
}

bool throw_fetches_next(s16 player)
{
    return sThrows[player].handEmpty && !throwing(player_pose(player));
}

bool throw_is_under_way(s16 player)
{
    return throwing(player_pose(player));
}
