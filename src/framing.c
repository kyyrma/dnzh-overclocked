#include <math.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/code0.h"
#include "static/mapinfo.h"

#include "configfile.h"
#include "coop.h"
#include "demo.h"
#include "gamedefs.h"
#include "gamenames.h"
#include "mathutil.h"
#include "options.h"
#include "photo.h"
#include "player_state.h"
#include "framing.h"

#define HALF_RADIANS_PER_DEGREE (RADIANS_PER_DEGREE / 2.0f)
#define ORBIT_LEAD_RADIANS      (PI / 24.0f)
#define ORBIT_MIN_RADIANS       (ORBIT_LEAD_RADIANS - (STICK_LOOK_DEGREES * RADIANS_PER_DEGREE))
#define ORBIT_MAX_RADIANS       (88.0f * RADIANS_PER_DEGREE)
#define SHOT_RISE               0xD00
#define CENTRE_PROBE_RADIANS    0.01f
/* Measure each axis in fractions of the distance from the crosshair to the edge of the view. */
#define CENTRE_TOLERANCE        0.002f
#define CENTRE_PASSES           4
#define PITCH_MAX_RADIANS       1.5f
#define CENTRE_MAX_ERROR        0.1f
#define CENTRE_ROUNDS           3

#define SHOULDER_REACH       200.0f
#define SHOULDER_REACH_SCALE 0.5f
#define SHOULDER_CLEARANCE   96.0f
#define SHOULDER_EASE        4.0f

static s16 sSavedZoom;
static bool sApplied;
static f32 sLastProjection[MAXPLAYERS][4][4];
static f32 sShoulder[MAXPLAYERS];

static f32 zoom_degrees(f32 zoom)
{
    return (FULL_VIEW_DEGREES * FULL_VIEW_ZOOM) / zoom;
}

static f32 off_centre(s16 player, s32 x, s32 y, s32 z, f32 heading, f32 pitch, bool sideways, bool *inFront)
{
    SpriteType *body = &gpSprite[PLAYER_SPRITE(&gPlayer[player])];
    s32 hitX, hitY, hitZ;
    f32 across, above;

    framing_hitscan_past(body, x, y, z - SHOT_RISE, body->sectnum, (s32)(cosf(heading) * SINE_ONE),
                         (s32)(sinf(heading) * SINE_ONE), (s32)(tanf(pitch) * SINE_ONE * HEIGHT_PER_LENGTH),
                         CLIPMASK_HITSCAN, &hitX, &hitY, &hitZ);
    *inFront = framing_project(sLastProjection[player], hitX, hitY, hitZ, &across, &above) > 0.0f;
    return sideways ? across : above;
}

static bool centre(s16 player, s32 x, s32 y, s32 z, f32 *heading, f32 *pitch, bool sideways)
{
    f32 *turned = sideways ? heading : pitch;
    f32 now = *turned;
    f32 best = now;
    f32 before, nowOff, beforeOff, bestOff;
    bool inFront;
    s32 pass;

    nowOff = off_centre(player, x, y, z, *heading, *pitch, sideways, &inFront);
    if (!inFront)
        return false;
    bestOff = nowOff;
    before = now + ((nowOff > 0.0f) ? -CENTRE_PROBE_RADIANS : CENTRE_PROBE_RADIANS);
    *turned = before;
    beforeOff = off_centre(player, x, y, z, *heading, *pitch, sideways, &inFront);

    for (pass = 0; inFront && (pass < CENTRE_PASSES) && (fabsf(bestOff) > CENTRE_TOLERANCE) && (nowOff != beforeOff);
         pass++)
    {
        f32 next = now - (nowOff * (before - now) / (beforeOff - nowOff));

        before = now;
        beforeOff = nowOff;
        now = sideways ? next : CLAMP(next, -PITCH_MAX_RADIANS, PITCH_MAX_RADIANS);
        *turned = now;
        nowOff = off_centre(player, x, y, z, *heading, *pitch, sideways, &inFront);
        if (inFront && (fabsf(nowOff) < fabsf(bestOff)))
        {
            best = now;
            bestOff = nowOff;
        }
    }
    *turned = best;
    return fabsf(bestOff) <= CENTRE_MAX_ERROR;
}

static f32 room_aside(s16 player, f32 across[2], f32 side)
{
    const PlayerView *view = &gPlayerCamera[player];
    SpriteType *body = &gpSprite[PLAYER_SPRITE(&gPlayer[player])];
    s32 hitX, hitY, hitZ;
    f32 dx, dy;

    framing_hitscan_past(body, view->x, view->y, view->z, view->cursectnum, (s32)(across[0] * side * SINE_ONE),
                         (s32)(across[1] * side * SINE_ONE), 0, CLIPMASK_BLOCKING, &hitX, &hitY, &hitZ);
    dx = hitX - view->x;
    dy = hitY - view->y;
    return CLAMP_MIN(sqrtf((dx * dx) + (dy * dy)) - SHOULDER_CLEARANCE, 0.0f);
}

f32 framing_view_degrees(s16 player)
{
    const Player *who = &gPlayer[player];
    bool behind;
    u32 chosen;
    f32 scoped;
    f32 widened;

    if (photo_is_free_camera() && (player == 0))
        return photo_get_degrees();

    behind = player_is_scoped(who) ? PLAYER_THIRD_PERSON_SETTING(who) : who->third_person;
    if (player_is_watching_camera(who))
        chosen = configFovCutscene;
    else if (behind)
        chosen = configFovThirdPerson;
    else
        chosen = configFovFirstPerson;
    scoped = CLAMP((PLAYER_ZOOM(who) - FULL_VIEW_ZOOM) / FULL_VIEW_ZOOM, 0.0f, 1.0f);
    widened = 1.0f + (((CLAMP(chosen, FOV_NARROWEST, FOV_WIDEST) / FULL_VIEW_DEGREES) - 1.0f) * (1.0f - scoped));
    return zoom_degrees(PLAYER_ZOOM(who)) * widened;
}

f32 framing_clamp_orbit(f32 pitch)
{
    return CLAMP(pitch, ORBIT_MIN_RADIANS, ORBIT_MAX_RADIANS);
}

s32 framing_lowest_pitch(s16 player)
{
    if (!gPlayer[player].third_person)
        return LOOK_PITCH_LIMIT;
    return (s32)((ORBIT_MAX_RADIANS - ORBIT_LEAD_RADIANS) * ANGLE_PER_RADIAN);
}

s32 framing_clamp_look_pitch(s16 player, s32 pitch)
{
    return CLAMP(pitch, -LOOK_PITCH_LIMIT, framing_lowest_pitch(player));
}

void framing_store_projection(s16 player)
{
    memcpy(sLastProjection[player], gViewProjection, sizeof(sLastProjection[player]));
}

bool framing_aim_at(s16 player, s32 x, s32 y, s32 z, s16 *heading, f32 *pitch)
{
    const Player *who = &gPlayer[player];
    f32 turn = *heading * RADIANS_PER_ANGLE;
    f32 look = *pitch;
    s32 round;

    if (!who->third_person || player_is_watching_camera(who) || !options_has_static_crosshair(player))
        return false;
    /* the aim depends on the last drawn view, so a demo records it to replay the same shot */
    demo_sync_seen(sLastProjection[player], sizeof(sLastProjection[player]));

    for (round = 0; round < CENTRE_ROUNDS; round++)
        if (!centre(player, x, y, z, &turn, &look, true) || !centre(player, x, y, z, &turn, &look, false))
            return false;

    *heading = (s16)lroundf(turn * ANGLE_PER_RADIAN) & ANGLE_MASK;
    *pitch = look;
    return true;
}

void framing_offset_shoulder(s16 player)
{
    PlayerView *view = &gPlayerCamera[player];
    f32 yaw = (VIEW_ANG(view) + VIEW_ANG_OFFSET(view) - ANGLE_QUARTER_TURN) * RADIANS_PER_ANGLE;
    f32 across[2] = { -sinf(yaw), cosf(yaw) };
    f32 *shoulder = &sShoulder[player];
    s16 sector = view->cursectnum;
    s32 x = view->x;
    s32 y = view->y;
    f32 wanted, room;

    if (configThirdPersonCamera == THIRD_PERSON_LEFT)
        wanted = SHOULDER_REACH;
    else if (configThirdPersonCamera == THIRD_PERSON_RIGHT)
        wanted = -SHOULDER_REACH;
    else
        wanted = 0.0f;

    *shoulder += (wanted - *shoulder) / SHOULDER_EASE;
    if (fabsf(*shoulder) < 1.0f)
    {
        *shoulder = wanted;
        if (wanted == 0.0f)
            return;
    }
    room = room_aside(player, across, (*shoulder > 0.0f) ? 1.0f : -1.0f);
    *shoulder = CLAMP(*shoulder, -room, room);

    view->x += (s32)(across[0] * *shoulder);
    view->y += (s32)(across[1] * *shoulder);
    updateSector(view->x, view->y, &sector);
    if (sector < 0)
    {
        view->x = x;
        view->y = y;
        return;
    }
    view->cursectnum = sector;
}

f32 framing_camera_reach(f32 reach)
{
    if (!framing_is_over_shoulder())
        return reach;
    return MIN(reach, CAMERA_STANDING_REACH) * SHOULDER_REACH_SCALE;
}

bool framing_is_over_shoulder(void)
{
    return (configThirdPersonCamera == THIRD_PERSON_LEFT) || (configThirdPersonCamera == THIRD_PERSON_RIGHT);
}

void framing_apply(void)
{
    Player *who = &gPlayer[0];
    f32 degrees, narrowed;

    sApplied = (ASPECT_RATIO > ORIGINAL_ASPECT) && (PLAYER_ZOOM(who) > 0) && (gGameState == GAME_STATE_PLAY) &&
               CAMPAIGN && (gMapNum == MAP_BASE) && player_is_in_cutscene(who) &&
               (gpSprite[player_camera_sprite(who)].hitag == CAMERA_HITAG_BASE_OPENING);
    if (!sApplied)
        return;

    sSavedZoom = PLAYER_ZOOM(who);
    degrees = zoom_degrees(sSavedZoom);
    narrowed =
        atanf(tanf(degrees * HALF_RADIANS_PER_DEGREE) * ORIGINAL_ASPECT / ASPECT_RATIO) / HALF_RADIANS_PER_DEGREE;
    PLAYER_ZOOM(who) = (s16)zoom_degrees(narrowed);
}

void framing_restore(void)
{
    if (sApplied)
        PLAYER_ZOOM(&gPlayer[0]) = sSavedZoom;
    sApplied = false;
}

void framing_project_clip(const f32 (*seen)[4], const f32 pos[3], f32 clip[4])
{
    s32 axis;

    for (axis = 0; axis < 4; axis++)
        clip[axis] = (seen[0][axis] * pos[0]) + (seen[1][axis] * pos[1]) + (seen[2][axis] * pos[2]) + seen[3][axis];
}

f32 framing_project(const f32 (*seen)[4], s32 x, s32 y, s32 z, f32 *across, f32 *above)
{
    f32 pos[3] = { x / XY_PER_UNIT, y / XY_PER_UNIT, z / HEIGHT_PER_UNIT };
    f32 clip[4];

    framing_project_clip(seen, pos, clip);
    *across = clip[0];
    *above = clip[1];
    if (clip[3] > 0.0f)
    {
        *across /= clip[3];
        *above /= clip[3];
    }
    return clip[3];
}

void framing_hitscan_past(SpriteType *body, s32 x, s32 y, s32 z, s16 sector, s32 dx, s32 dy, s32 dz, s32 clipmask,
                          s32 *hitX, s32 *hitY, s32 *hitZ)
{
    s16 hitSector, hitWall, hitSprite;
    u16 cstat = body->cstat;

    body->cstat = cstat & ~CSTAT_SOLID;
    hitScan(x, y, z, sector, dx, dy, dz, &hitSector, &hitWall, &hitSprite, hitX, hitY, hitZ, clipmask);
    body->cstat = cstat;
}
