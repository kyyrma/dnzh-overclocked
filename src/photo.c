#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/9410.h"
#include "code0/1A7C0.h"
#include "code0/24610.h"
#include "code0/8E670.h"
#include "code0/debug.h"
#include "code0/code0.h"

#include "bots.h"
#include "configfile.h"
#include "demo.h"
#include "display.h"
#include "file.h"
#include "framing.h"
#include "gamenames.h"
#include "hud.h"
#include "image.h"
#include "input.h"
#include "mathutil.h"
#include "mouse.h"
#include "player_state.h"
#include "png.h"
#include "port.h"
#include "prompts.h"
#include "wheel.h"
#include "photo.h"

#define PICTURES_FOLDER  "screenshots"
#define PATH_LENGTH_MAX  80
#define STAMP_LENGTH_MAX 32
#define COPIES_MAX       100

#define FLY_UNITS_PER_SECOND 3072.0f
#define SLOW_SHARE           0.25f
#define BODY_CLEARANCE       192.0f
#define CLEARANCE            (64 * HEIGHT_PER_LENGTH)

#define PITCH_RADIANS_MAX       (PI * 0.47f)
#define TURN_RADIANS_PER_SECOND (PI * 0.6f)

#define VIEW_DEGREES_MIN  15.0f
#define VIEW_DEGREES_MAX  120.0f
#define ZOOM_STEP_DEGREES 5.0f

#define NOTICE_SECONDS 2.5f

static const MenuButton sControls[] = {
    { { ACT_JUMP, ACT_CROUCH }, "UP/DOWN" },        { { ACT_WALK, MENUKIT_NO_ACTION }, "SLOW" },
    { { ACT_ZOOM_IN, ACT_ZOOM_OUT }, "ZOOM" },      { { ACT_USE, MENUKIT_NO_ACTION }, "EFFECTS" },
    { { ACT_FIRE, MENUKIT_NO_ACTION }, "CAPTURE" }, { { ACT_PHOTO, MENUKIT_NO_ACTION }, "LEAVE" },
};

static const MenuButton sWatchControls[] = {
    { { ACT_JUMP, ACT_CROUCH }, "UP/DOWN" },          { { ACT_WALK, MENUKIT_NO_ACTION }, "SLOW" },
    { { ACT_ZOOM_IN, ACT_ZOOM_OUT }, "ZOOM" },        { { ACT_FIRE, MENUKIT_NO_ACTION }, "PLAYER VIEW" },
    { { ACT_STOP_DEMO, MENUKIT_NO_ACTION }, "STOP" },
};

static bool sOn;
/* a played demo can be watched from a free camera that exists only while drawing */
static bool sWatching;
static bool sWatchFireDown;
static bool sDrawing;
static bool sFresh;
static bool sWasBehind;
static s16 sSavedCameraAlpha;
static bool sShoot;
static bool sPlain;
static f32 sX, sY, sZ;
static f32 sHeading, sPitch;
static f32 sFovDegrees;
static s16 sSector;
static f32 sNoticeSecondsLeft;
static char sSaveNotice[sizeof("SAVED ") - 1 + PATH_LENGTH_MAX];

static bool is_allowed(void)
{
    bool soloVersus = (gPlayerCount > 1) && (bots_count_humans() == 1) && !gCharacterSelectPending &&
                      player_is_in_live_play(0);

    return (game_is_solo_live() || soloVersus) && (gInPauseMenu == 0) && (gLevelExitCountdown == LEVEL_EXIT_IDLE) &&
           (gpSector != NULL) && !wheel_is_open(0);
}

static void enter(void)
{
    s32 dx, dy;

    sFovDegrees = framing_view_degrees(0);
    sWasBehind = gPlayer[0].third_person;
    sSavedCameraAlpha = PLAYER_CAMERA_ALPHA(&gPlayer[0]);
    gPlayer[0].third_person = TRUE;
    if (gPlayerCount == 1)
        PLAYER_CAMERA_ALPHA(&gPlayer[0]) = 255;
    sOn = true;
    sFresh = true;
    sShoot = false;
    sPlain = false;
    sNoticeSecondsLeft = 0.0f;
    mouse_get_delta(&dx, &dy);
}

static void leave(void)
{
    gPlayer[0].third_person = sWasBehind;
    PLAYER_CAMERA_ALPHA(&gPlayer[0]) = sSavedCameraAlpha;
    sOn = false;
    input_suppress_held();
}

static bool fits(f32 x, f32 y, f32 z, s16 *sector)
{
    s16 found = *sector;

    updateSector((s32)x, (s32)y, &found);
    if ((found < 0) || (found >= gNumSectors))
        return false;
    if ((z < (getCeilzOfSlope(found, (s32)x, (s32)y) + CLEARANCE)) ||
        (z > (getFlorzOfSlope(found, (s32)x, (s32)y) - CLEARANCE)))
        return false;
    *sector = found;
    return true;
}

static void fly(f32 seconds)
{
    f32 ahead = input_action_value(ACT_MOVE_FORWARD) - input_action_value(ACT_MOVE_BACK);
    f32 aside = input_action_value(ACT_STRAFE_RIGHT) - input_action_value(ACT_STRAFE_LEFT);
    f32 rise = input_action_value(ACT_JUMP) - input_action_value(ACT_CROUCH);
    f32 reach = FLY_UNITS_PER_SECOND * seconds * (input_action_down(ACT_WALK) ? SLOW_SHARE : 1.0f);
    f32 x = sX + (((sinf(sHeading) * cosf(sPitch) * ahead) + (cosf(sHeading) * aside)) * reach);
    f32 y = sY + (((-cosf(sHeading) * cosf(sPitch) * ahead) + (sinf(sHeading) * aside)) * reach);
    f32 z = sZ + (((sinf(sPitch) * ahead) - rise) * reach * HEIGHT_PER_LENGTH);

    if (fits(x, y, z, &sSector))
    {
        sX = x;
        sY = y;
        sZ = z;
    }
    else if (fits(x, y, sZ, &sSector))
    {
        sX = x;
        sY = y;
    }
    else if (fits(sX, sY, z, &sSector))
        sZ = z;
}

static void look(f32 seconds)
{
    f32 perCount = DEG2RAD(sFovDegrees / FULL_VIEW_DEGREES);
    s32 dx, dy;

    if (sOn)
        mouse_set_capture(true);
    mouse_get_delta(&dx, &dy);
    if (configMouseInvertY)
        dy = -dy;

    sHeading += dx * configMouseSensitivityX * perCount;
    sPitch += dy * configMouseSensitivityY * perCount;
    input_update_look(0);
    sHeading += (input_action_value(ACT_TURN_RIGHT) - input_action_value(ACT_TURN_LEFT)) * input_turn_scale(0) *
                TURN_RADIANS_PER_SECOND * seconds;
    sPitch += (input_action_value(ACT_LOOK_DOWN) - input_action_value(ACT_LOOK_UP)) * input_look_scale(0) *
              TURN_RADIANS_PER_SECOND * seconds;
    sPitch = CLAMP(sPitch, -PITCH_RADIANS_MAX, PITCH_RADIANS_MAX);

    sFovDegrees -= ZOOM_STEP_DEGREES * (input_action_pressed(ACT_ZOOM_IN) + input_take_turns(ACT_ZOOM_IN));
    sFovDegrees += ZOOM_STEP_DEGREES * (input_action_pressed(ACT_ZOOM_OUT) + input_take_turns(ACT_ZOOM_OUT));
    sFovDegrees = CLAMP(sFovDegrees, VIEW_DEGREES_MIN, VIEW_DEGREES_MAX);
}

static void watch(f32 seconds)
{
    if (!demo_is_playing() || sOn || (gGameState != GAME_STATE_PLAY) || (gPlayerCount != 1) || (gpSector == NULL))
    {
        sWatching = false;
        sWatchFireDown = false;
        return;
    }
    demo_set_live(true);
    /* photo_frame tracks recorded fire independently of this live button. */
    if (input_went_down(input_action_down(ACT_FIRE), &sWatchFireDown))
    {
        sWatching = !sWatching;
        sFresh = sWatching;
        sFovDegrees = framing_view_degrees(0);
    }
    if (sWatching && !sFresh)
    {
        look(seconds);
        fly(seconds);
    }
    demo_set_live(false);
}

/* A mouse click can begin and end in the same batch of SDL events. */
void photo_request_capture(void)
{
    if (sOn && !demo_is_playing())
        sShoot = true;
}

void photo_frame(double seconds)
{
    watch((f32)seconds);
    if (input_action_pressed(ACT_PHOTO))
    {
        if (sOn)
            leave();
        else if (is_allowed())
            enter();
    }
    if (sOn && (!is_allowed() || input_action_down(ACT_PAUSE)))
        leave();
    if (!sOn)
    {
        /* keep the edges tracked so a button held on entry does not count as a press */
        input_action_pressed(ACT_FIRE);
        input_action_pressed(ACT_USE);
        return;
    }
    if (input_action_pressed(ACT_USE))
        sPlain = !sPlain;

    sNoticeSecondsLeft -= (f32)seconds;
    if (input_action_pressed(ACT_FIRE))
        sShoot = true;
    if (sFresh)
        return;
    look((f32)seconds);
    fly((f32)seconds);
}

bool photo_is_watching(void)
{
    return sWatching;
}

bool photo_is_free_camera(void)
{
    return sOn || sDrawing;
}

bool photo_hides_body(void)
{
    f32 dx, dy, dz;

    if (!sOn || ((gPlayerCount == 1) && sWasBehind))
        return false;
    dx = sX - gPlayer[0].xpos;
    dy = sY - gPlayer[0].ypos;
    dz = (sZ - gPlayer[0].zpos) / HEIGHT_PER_LENGTH;
    return dx * dx + dy * dy + dz * dz < BODY_CLEARANCE * BODY_CLEARANCE;
}

bool photo_is_plain(s16 player)
{
    return sOn && sPlain && (player == 0);
}

f32 photo_get_time_scale(void)
{
    return sOn ? 0.0f : 1.0f;
}

f32 photo_get_degrees(void)
{
    return sFovDegrees;
}

void photo_apply_view(void)
{
    if (!photo_is_free_camera() || (gPlayerNum != 0))
        return;

    if (sFresh)
    {
        sX = gGlobalPosX;
        sY = gGlobalPosY;
        sZ = gGlobalPosZ;
        sHeading = gGlobalAng;
        sPitch = gGlobalViewHorizAng;
        sSector = gGlobalSectnum;
        sFresh = false;
    }

    gGlobalPosX = (s32)sX;
    gGlobalPosY = (s32)sY;
    gGlobalPosZ = (s32)sZ;
    gGlobalAng = sHeading;
    gGlobalViewHorizAng = sPitch;
    gGlobalSectnum = sSector;
    gGlobalViewRoll = 0.0f;
    gMapXpos = gGlobalPosX / WORLD_PER_MAP_XY;
    gMapYpos = gGlobalPosY / WORLD_PER_MAP_XY;
    gMapZpos = gGlobalPosZ / WORLD_PER_MAP_Z;
}

void photo_before_draw(void)
{
    if (!sWatching)
        return;
    sDrawing = true;
    sWasBehind = gPlayer[0].third_person;
    gPlayer[0].third_person = TRUE;
}

void photo_after_draw(void)
{
    if (!sDrawing)
        return;
    sDrawing = false;
    gPlayer[0].third_person = sWasBehind;
}

void photo_draw(void)
{
    const MenuButton notice = { { MENUKIT_NO_ACTION, MENUKIT_NO_ACTION }, sSaveNotice };

    if (sDrawing)
        prompts_draw_hints(-1, sWatchControls, ARRAY_COUNT(sWatchControls));
    else if (sShoot)
        return;
    else if (sNoticeSecondsLeft > 0.0f)
        prompts_draw_hints(-1, &notice, 1);
    else
        prompts_draw_hints(-1, sControls, ARRAY_COUNT(sControls));
}

void photo_save_capture(void)
{
    char path[PATH_LENGTH_MAX];
    char stamp[STAMP_LENGTH_MAX];
    u8 *pixels;
    time_t now;
    struct tm *local;
    s32 width, height, copy;
    bool saved = false;

    if (!sOn || !sShoot)
        return;
    sShoot = false;
    now = time(NULL);
    local = localtime(&now);

    file_make_folder(PICTURES_FOLDER);
    if ((local == NULL) || !strftime(stamp, sizeof(stamp), "%Y-%m-%d %H.%M.%S", local))
        strcpy(stamp, "picture");
    for (copy = 1; copy < COPIES_MAX; copy++)
    {
        if (copy == 1)
            snprintf(path, sizeof(path), PICTURES_FOLDER "/%s.png", stamp);
        else
            snprintf(path, sizeof(path), PICTURES_FOLDER "/%s %d.png", stamp, copy);
        if (file_exists(path))
            continue;

        pixels = display_read_frame(&width, &height);
        if (pixels == NULL)
            break;
        saved = png_write(path, width, height, pixels, IMAGE_RGB24_BYTES, true);
        free(pixels);
        break;
    }

    if (saved)
        snprintf(sSaveNotice, sizeof(sSaveNotice), "SAVED %s", path);
    else
        snprintf(sSaveNotice, sizeof(sSaveNotice), "COULD NOT SAVE THE PICTURE");
    sNoticeSecondsLeft = NOTICE_SECONDS;
}
