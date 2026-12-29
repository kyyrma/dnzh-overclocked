#include <limits.h>
#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/pragmas.h"
#include "code0/8E670.h"
#include "code0/debug.h"
#include "code0/code0.h"
#include "code0/A06F0.h"

#include "demo.h"
#include "framing.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "input.h"
#include "mathutil.h"
#include "mouse.h"
#include "photo.h"
#include "player_state.h"
#include "toilet.h"
#include "wheel.h"
#include "mouselook.h"

#define STICK_PITCH_MAX (STICK_LOOK_DEGREES * ANGLE_PER_DEGREE)

static f32 sYawAccum;
static f32 sPitchAccum;
static bool sMoved;
static s32 sStepYaw;
static s32 sStepPitch;

static bool is_allowed(s32 player)
{
    return (player >= 0) && (gGameState == GAME_STATE_PLAY) && (gInPauseMenu == 0) &&
           (gLevelExitCountdown == LEVEL_EXIT_IDLE) && player_can_act(&gPlayer[player]) && gNotPlayback;
}

static bool is_looking(s32 player)
{
    return configMouseLook && is_allowed(player) && !wheel_is_open(player);
}

/* Keep the mouse captured while the toilet holds the view. */
static bool is_steering(s32 player)
{
    return is_looking(player) && !toilet_holds_view(player);
}

static void scale_delta(s32 player, s32 dx, s32 dy, f32 *yaw, f32 *pitch)
{
    /* Leave room for a signed view angle and the interpolated fraction of a turn. */
    const f32 limit = INT_MAX - SHRT_MAX - ANGLE_FULL_TURN;

    if (configMouseInvertY)
        dy = -dy;
    *yaw = dx * ((configMouseSensitivityX * FULL_VIEW_ZOOM) / PLAYER_ZOOM(&gPlayer[player])) * ANGLE_PER_DEGREE;
    *pitch = dy * ((configMouseSensitivityY * FULL_VIEW_ZOOM) / PLAYER_ZOOM(&gPlayer[player])) * ANGLE_PER_DEGREE;
    *yaw = CLAMP(*yaw, -limit, limit);
    *pitch = CLAMP(*pitch, -limit, limit);
}

void mouselook_load_map(void)
{
    sYawAccum = 0.0f;
    sPitchAccum = 0.0f;
    sMoved = false;
    mouselook_before_tick();
}

void mouselook_frame(void)
{
    s32 player = input_keyboard_player();

    if (input_action_pressed(ACT_TOGGLE_MOUSELOOK) && is_allowed(player))
    {
        configMouseLook = !configMouseLook;
        showMessage(player, configMouseLook ? "MOUSELOOK ON" : "MOUSELOOK OFF");
    }

    mouse_set_capture(photo_is_watching() || is_looking(player) || wheel_is_open(player));
}

void mouselook_tick(void)
{
    s32 player = input_keyboard_player();
    f32 turnedYaw, turnedPitch;
    s32 yaw, pitch, lowest;
    Player *who;
    int dx, dy;

    if (gPlayerNum != player)
        return;

    mouse_get_delta(&dx, &dy);
    if (!is_steering(player))
    {
        sYawAccum = 0.0f;
        sPitchAccum = 0.0f;
        return;
    }

    if ((dx != 0) || (dy != 0))
        sMoved = true;

    who = &gPlayer[player];
    scale_delta(player, dx, dy, &turnedYaw, &turnedPitch);
    sYawAccum += turnedYaw;
    sPitchAccum += turnedPitch;
    yaw = (s32)sYawAccum;
    pitch = (s32)sPitchAccum;
    sYawAccum -= yaw;
    sPitchAccum -= pitch;

    if (!player_is_on_ladder(who))
    {
        who->ang = (who->ang + yaw) & ANGLE_MASK;
        sStepYaw = yaw;
        if ((PLAYER_SPRITE(who) >= 0) && (PLAYER_SPRITE(who) < MAXSPRITES))
            gpSprite[PLAYER_SPRITE(who)].ang = who->ang;
    }
    lowest = framing_lowest_pitch(player);
    pitch = framing_clamp_look_pitch(player, PLAYER_LOOK_PITCH(who) + pitch);
    sStepPitch = pitch - PLAYER_LOOK_PITCH(who);
    PLAYER_LOOK_PITCH(who) = pitch;
    if ((pitch == lowest) || (pitch == -LOOK_PITCH_LIMIT))
        sPitchAccum = 0.0f;
}

void mouselook_before_tick(void)
{
    sStepYaw = 0;
    sStepPitch = 0;
}

MouseOffset mouselook_view_offset(f32 blend)
{
    MouseOffset offset = { 0 };
    s32 player = input_keyboard_player();
    f32 turnedYaw, turnedPitch;
    int dx = 0;
    int dy = 0;

    if (!is_steering(player))
        return offset;

    if (!demo_is_playing())
        mouse_peek_delta(&dx, &dy);
    scale_delta(player, dx, dy, &turnedYaw, &turnedPitch);
    offset.stepPitch = sStepPitch;
    offset.pendingPitch = sPitchAccum + turnedPitch;
    offset.viewPitch = (1.0f - blend) * sStepPitch + sPitchAccum + turnedPitch;
    if (!player_is_on_ladder(&gPlayer[player]))
    {
        offset.stepYaw = sStepYaw;
        offset.pendingYaw = sYawAccum + turnedYaw;
    }
    return offset;
}

bool mouselook_take_moved(void)
{
    bool moved = sMoved;

    sMoved = false;
    return moved;
}

s16 mouselook_push_stick_pitch(s16 pitch, s32 push)
{
    if (!gPlayer[gPlayerNum].third_person)
        return framing_clamp_look_pitch(gPlayerNum, pitch + push);

    /* A third-person mouse turn can already be beyond the stick's orbit. */
    if ((push > 0) && (pitch < STICK_PITCH_MAX))
        pitch = CLAMP_MAX((pitch + push), STICK_PITCH_MAX);
    if ((push < 0) && (pitch > -STICK_PITCH_MAX))
        pitch = CLAMP_MIN((pitch + push), -STICK_PITCH_MAX);
    return pitch;
}
