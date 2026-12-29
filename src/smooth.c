#include <math.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/pragmas.h"
#include "code0/41940.h"
#include "code0/7F6A0.h"
#include "code0/code0.h"

#include "framing.h"
#include "gamenames.h"
#include "input.h"
#include "mathutil.h"
#include "mouselook.h"
#include "movers.h"
#include "player_state.h"
#include "pose.h"
#include "rigidbody.h"
#include "smooth.h"

#define NO_OBJECT (-1)

typedef struct {
    s32 x, y, z;
    s16 ang;
    s16 statnum;
} Spot;

typedef struct {
    PlayerView view;
    s16 aimYaw;
    s16 aimPitch;
    s16 sector;
    s16 zoom;
} Eye;

typedef struct {
    Eye eyes[MAXPLAYERS];
    bool valid;
    Spot spots[MAXSPRITES];
} Sample;

typedef struct {
    s32 kind;
    void *picture;
    Gfx *model;
    f32 values[MENU_OBJECT_TRANSFORM_FLOATS];
} ObjectSpot;

static Sample sPrev, sCur, sSaved;
static bool sApplied;
static ObjectSpot sObjectPrev[ARRAY_COUNT(gMenuObjects)], sObjectCur[ARRAY_COUNT(gMenuObjects)];
static bool sObjectBlended[ARRAY_COUNT(gMenuObjects)];
static bool sTeleported[MAXSPRITES];
static f32 sFineYaw[MAXPLAYERS], sFinePitch[MAXPLAYERS];

static void *object_transform(MenuObject *object)
{
    return (u8 *)object + MENU_OBJECT_TRANSFORM_OFFSET;
}

static void capture_objects(void)
{
    s32 i;

    memcpy(sObjectPrev, sObjectCur, sizeof(sObjectCur));
    for (i = 0; i < ARRAY_COUNT(gMenuObjects); i++)
    {
        MenuObject *object = &gMenuObjects[i];

        sObjectCur[i].kind = (MENU_OBJECT_ACTIVE(object) != 0) ? (s32)MENU_OBJECT_TYPE(object) : NO_OBJECT;
        sObjectCur[i].picture = MENU_OBJECT_IMAGE(object);
        sObjectCur[i].model = MENU_OBJECT_DISPLAY_LIST(object);
        memcpy(sObjectCur[i].values, object_transform(object), sizeof(sObjectCur[i].values));
    }
}

static void blend_objects(f32 blend)
{
    f32 blended[MENU_OBJECT_TRANSFORM_FLOATS];
    s32 i, value;

    for (i = 0; i < ARRAY_COUNT(gMenuObjects); i++)
    {
        const ObjectSpot *from = &sObjectPrev[i];
        const ObjectSpot *to = &sObjectCur[i];

        sObjectBlended[i] = (to->kind != NO_OBJECT) && (MENU_OBJECT_ACTIVE(&gMenuObjects[i]) != 0) &&
                            (from->kind == to->kind) && (from->picture == to->picture) && (from->model == to->model);
        if (!sObjectBlended[i])
            continue;
        for (value = 0; value < MENU_OBJECT_TRANSFORM_FLOATS; value++)
            blended[value] = lerp(from->values[value], to->values[value], blend);
        memcpy(object_transform(&gMenuObjects[i]), blended, sizeof(blended));
    }
}

static void restore_objects(void)
{
    s32 i;

    for (i = 0; i < ARRAY_COUNT(gMenuObjects); i++)
        if (sObjectBlended[i])
            memcpy(object_transform(&gMenuObjects[i]), sObjectCur[i].values, sizeof(sObjectCur[i].values));
}

static void capture(Sample *sample)
{
    s32 i;

    sample->valid = configSmoothMotion && (gGameState == GAME_STATE_PLAY) && (gpSprite != NULL) &&
                    (PLAYER_SPRITE(&gPlayer[0]) >= 0);
    if (!sample->valid)
        return;

    for (i = 0; i < gPlayerCount; i++)
    {
        Eye *eye = &sample->eyes[i];

        eye->view = gPlayerCamera[i];
        eye->aimYaw = gPlayer[i].ang;
        eye->aimPitch = PLAYER_LOOK_PITCH(&gPlayer[i]);
        eye->sector = PLAYER_VIEW_SECTNUM(&gPlayer[i]);
        eye->zoom = PLAYER_ZOOM(&gPlayer[i]);
    }
    for (i = 0; i < MAXSPRITES; i++)
    {
        const SpriteType *spr = &gpSprite[i];

        sample->spots[i] = (Spot){ spr->x, spr->y, spr->z, spr->ang, spr->statnum };
    }
}

static s16 lerp_angle(s16 a, s16 b, f32 t)
{
    return (a + (s32)(angle_delta(a, b) * t)) & ANGLE_MASK;
}

static bool moved_smoothly(const Spot *a, const Spot *b)
{
    if ((a->statnum == MAXSTATUS) || (b->statnum == MAXSTATUS))
        return false;
    if ((a->x == b->x) && (a->y == b->y) && (a->z == b->z) && (a->ang == b->ang))
        return false;
    return !smooth_is_teleport(a->x - b->x, a->y - b->y);
}

static void blend_sprites(f32 blend)
{
    s32 i;

    for (i = 0; i < MAXSPRITES; i++)
    {
        const Spot *a = &sPrev.spots[i];
        const Spot *b = &sCur.spots[i];

        if (sTeleported[i] || !moved_smoothly(a, b))
            continue;

        gpSprite[i].x = lerp_s32(a->x, b->x, blend);
        gpSprite[i].y = lerp_s32(a->y, b->y, blend);
        gpSprite[i].z = lerp_s32(a->z, b->z, blend);
        gpSprite[i].ang = lerp_angle(a->ang, b->ang, blend);
    }
}

static void restore_sprites(void)
{
    s32 i;

    for (i = 0; i < MAXSPRITES; i++)
    {
        const Spot *spot = &sSaved.spots[i];

        gpSprite[i].x = spot->x;
        gpSprite[i].y = spot->y;
        gpSprite[i].z = spot->z;
        gpSprite[i].ang = spot->ang;
    }
}

static s16 split_angle(f32 angle, f32 *fine)
{
    f32 whole = floorf(angle);

    *fine = angle - whole;
    return (s32)whole & ANGLE_MASK;
}

static f32 lerp_angle_fine(s16 a, s16 b, f32 t)
{
    return a + (angle_delta(a, b) * t);
}

static void track_target(void)
{
    PlayerView *view = &gPlayerCamera[0];
    s32 cameraSprite = player_camera_sprite(&gPlayer[0]);
    const SpriteType *camera, *target;
    f32 x, y, z, heading, rise;

    if (!player_is_watching_camera(&gPlayer[0]) || (gCameraTargetSprite < 0))
        return;

    camera = &gpSprite[cameraSprite];
    target = &gpSprite[gCameraTargetSprite];
    x = target->x - camera->x;
    y = target->y - camera->y;
    z = (target->z - camera->z) / (f32)HEIGHT_PER_LENGTH;
    if ((x == 0.0f) && (y == 0.0f))
        return;

    heading = atan2f(y, x);
    rise = atan2f(z, sqrtf((x * x) + (y * y)));
    VIEW_ANG(view) = split_angle(
        SPRITE_EXT_YAW(&gSpriteExt[cameraSprite]) + (heading * ANGLE_PER_RADIAN) + ANGLE_QUARTER_TURN, &sFineYaw[0]);
    VIEW_PITCH(view) =
        split_angle((rise * ANGLE_PER_RADIAN) + SPRITE_EXT_ROLL(&gSpriteExt[cameraSprite]), &sFinePitch[0]);
}

static void blend_view(s32 player, f32 blend)
{
    PlayerView *view = &gPlayerCamera[player];
    const PlayerView *from = &sPrev.eyes[player].view;
    const PlayerView *to = &sCur.eyes[player].view;
    s16 sector = PLAYER_VIEW_SECTNUM(&gPlayer[player]);

    if (smooth_is_teleport(from->x - to->x, from->y - to->y))
        return;

    view->x = lerp_s32(from->x, to->x, blend);
    view->y = lerp_s32(from->y, to->y, blend);
    view->z = lerp_s32(from->z, to->z, blend);
    VIEW_ANG(view) = split_angle(lerp_angle_fine(VIEW_ANG(from), VIEW_ANG(to), blend), &sFineYaw[player]);
    VIEW_PITCH(view) = split_angle(lerp_angle_fine(VIEW_PITCH(from), VIEW_PITCH(to), blend), &sFinePitch[player]);
    VIEW_ROLL(view) = lerp_angle(VIEW_ROLL(from), VIEW_ROLL(to), blend);
    VIEW_ANG_OFFSET(view) = lerp_s32(VIEW_ANG_OFFSET(from), VIEW_ANG_OFFSET(to), blend);
    VIEW_PITCH_OFFSET(view) = lerp_s32(VIEW_PITCH_OFFSET(from), VIEW_PITCH_OFFSET(to), blend);

    updateSectorZ(view->x, view->y, view->z, &sector);
    if (sector >= 0)
        PLAYER_VIEW_SECTNUM(&gPlayer[player]) = sector;
}

/* Leave stick motion and camera shake interpolated. Each angle may have crossed a different half-turn. */
static f32 mouse_yaw(s32 turn, s32 step, f32 pending, f32 blend)
{
    s32 other = angle_delta(step, turn);

    return (1.0f - blend) * (turn - other) + pending;
}

/* Apply the mouse turn in full. Rounding the blended turn and the
   correction separately can move the drawn body and aim point backwards
   after the mouse has already stopped. */
static s16 blend_heading(s16 from, s16 to, s32 step, f32 pending, f32 blend)
{
    s32 other = angle_delta(step, angle_delta(from, to));

    return (to - other + (s32)(other * blend + pending)) & ANGLE_MASK;
}

static void blend_aim(s32 player, f32 blend)
{
    PlayerView *view = &gPlayerCamera[player];
    s16 body = PLAYER_SPRITE(&gPlayer[player]);
    const Eye *from = &sPrev.eyes[player];
    const Eye *to = &sCur.eyes[player];
    MouseOffset mouse = { 0 };
    s32 otherPitch, lookPitch;

    if (player == input_keyboard_player())
        mouse = mouselook_view_offset(blend);

    gPlayer[player].ang = blend_heading(from->aimYaw, to->aimYaw, mouse.stepYaw, mouse.pendingYaw, blend);
    otherPitch = to->aimPitch - from->aimPitch - mouse.stepPitch;
    lookPitch = to->aimPitch - otherPitch + (s32)(otherPitch * blend + mouse.pendingPitch);
    PLAYER_LOOK_PITCH(&gPlayer[player]) = framing_clamp_look_pitch(player, lookPitch);
    if (body >= 0)
    {
        const Spot *a = &sPrev.spots[body];
        const Spot *b = &sCur.spots[body];

        if (!sTeleported[body] && moved_smoothly(a, b))
            gpSprite[body].ang = blend_heading(a->ang, b->ang, mouse.stepYaw, mouse.pendingYaw, blend);
        else
        {
            s32 yaw = (s32)mouse_yaw(angle_delta(a->ang, b->ang), mouse.stepYaw, mouse.pendingYaw, blend);

            gpSprite[body].ang = (gpSprite[body].ang + yaw) & ANGLE_MASK;
        }
    }

    if (!gPlayer[player].third_person)
    {
        /* Keep the mouse correction fractional until it cancels the interpolated part of the last turn.
           Rounding it first can make a stationary mouse move the view backwards between ticks. */
        f32 viewYaw = mouse_yaw(angle_delta(VIEW_ANG(&from->view), VIEW_ANG(&to->view)), mouse.stepYaw,
                                mouse.pendingYaw, blend);
        f32 viewPitch = angle_delta(0, VIEW_PITCH(view)) + sFinePitch[player] + mouse.viewPitch;

        VIEW_ANG(view) = split_angle(VIEW_ANG(view) + sFineYaw[player] + viewYaw, &sFineYaw[player]);
        VIEW_PITCH(view) = split_angle(CLAMP(viewPitch, -LOOK_PITCH_LIMIT, LOOK_PITCH_LIMIT), &sFinePitch[player]);
    }
}

void smooth_view_fine(f32 *yaw, f32 *pitch)
{
    *yaw = sFineYaw[gPlayerNum];
    *pitch = sFinePitch[gPlayerNum];
}

void smooth_mark_teleported(s16 sprite)
{
    if ((sprite >= 0) && (sprite < MAXSPRITES))
        sTeleported[sprite] = true;
}

void smooth_before_tick(void)
{
    memset(sTeleported, 0, sizeof(sTeleported));
    capture(&sPrev);
}

void smooth_after_tick(void)
{
    capture(&sCur);
    capture_objects();
}

void smooth_apply(f32 blend)
{
    s32 player;

    sApplied = configSmoothMotion && (gInPauseMenu == 0) && sPrev.valid && sCur.valid;
    if (sApplied)
    {
        capture(&sSaved);
        sApplied = sSaved.valid;
    }
    pose_set_blend(sApplied ? blend : 1.0f);
    blend_objects(configSmoothMotion ? blend : 1.0f);
    if (!sApplied)
        return;

    movers_apply(blend);
    blend_sprites(blend);
    rigidbody_blend(blend);
    for (player = 0; player < gPlayerCount; player++)
    {
        PLAYER_ZOOM(&gPlayer[player]) = lerp_s32(sPrev.eyes[player].zoom, sCur.eyes[player].zoom, blend);
        blend_view(player, blend);
    }
    track_target();
    for (player = 0; player < gPlayerCount; player++)
        blend_aim(player, blend);
}

void smooth_restore(void)
{
    s32 player;

    pose_set_blend(1.0f);
    restore_objects();
    if (!sApplied)
        return;

    restore_sprites();
    rigidbody_blend(1.0f);
    movers_restore();
    for (player = 0; player < gPlayerCount; player++)
    {
        gPlayerCamera[player] = sSaved.eyes[player].view;
        gPlayer[player].ang = sSaved.eyes[player].aimYaw;
        PLAYER_LOOK_PITCH(&gPlayer[player]) = sSaved.eyes[player].aimPitch;
        PLAYER_VIEW_SECTNUM(&gPlayer[player]) = sSaved.eyes[player].sector;
        PLAYER_ZOOM(&gPlayer[player]) = sSaved.eyes[player].zoom;
    }
    memset(sFineYaw, 0, sizeof(sFineYaw));
    memset(sFinePitch, 0, sizeof(sFinePitch));
    sApplied = false;
}

void smooth_forget(void)
{
    sPrev.valid = false;
    sCur.valid = false;
}
