#include <math.h>
#include <string.h>

#include "common.h"
#include "code0/main.h"
#include "code0/engine.h"
#include "code0/pragmas.h"
#include "code0/17B30.h"
#include "code0/41940.h"
#include "code0/code0.h"
#include "code0/graphics.h"

#include "anim.h"
#include "corpse.h"
#include "firstperson.h"
#include "gamenames.h"
#include "kick.h"
#include "limbs.h"
#include "mathutil.h"
#include "player_state.h"
#include "vec3.h"
#include "walk.h"
#include "pose.h"

#define ROOT_SMOOTH_FRAMES 8
#define ROOT_ROUNDING      0.5f
#define LEVER_CLOSE_FRAMES 8

#define DRAWN_PITCH_OFFSET   ANGLE_HALF_TURN
#define DRAWN_HEADING_OFFSET ANGLE_QUARTER_TURN

enum { SHOWN_EARLIER, SHOWN_CURRENT, SHOWN_COUNT };

typedef struct {
    Pose pose;
    s16 picnum;
} Earlier;

typedef struct {
    Anim *anim, *fading;
    s16 frame, fadingFrame, fadeLeft, fadeLength;
    bool eased;
    f32 frameFraction;
} Track;

typedef struct {
    Pose pose;
    s16 sprite;
    bool drawing, known[2];
    Track tracks[2];
} Shown;

static Earlier sEarlier[MAXACTORS];
static s16 sEarlierSprite[MAXACTORS];
static f32 sBlend = 1.0f;
static Shown sShown[SHOWN_COUNT];
static bool sDrawPhase;

static const Pose *stored_pose(s16 sprite)
{
    s16 actor = gActorSpriteMap[sprite];
    const Earlier *earlier;

    if ((actor < 0) || (sEarlierSprite[actor] != sprite))
        return NULL;
    earlier = &sEarlier[actor];
    if (earlier->picnum != gpSprite[sprite].picnum)
        return NULL;
    if ((POSE_UPPER_ANIM(&earlier->pose) == NULL) || (POSE_LOWER_ANIM(&earlier->pose) == NULL))
        return NULL;
    return &earlier->pose;
}

static const Pose *earlier_pose(s16 sprite)
{
    return (sBlend >= 1.0f) ? NULL : stored_pose(sprite);
}

static bool plays_once(const Pose *pose)
{
    return (pose != NULL) && anim_plays_once(POSE_LOWER_ANIM(pose));
}

static bool is_on_last_frame(const Pose *pose)
{
    return POSE_LOWER_FRAME(pose) >= anim_frames(POSE_LOWER_ANIM(pose)) - 1;
}

static f32 track_fade(const Track *track)
{
    return (track->fadingFrame != -1) ? (f32)klabs(track->fadeLeft) / track->fadeLength : 0.0f;
}

static void track_angles(const Track *track, s16 limb, u16 *angles)
{
    const LimbKey *now;
    const LimbKey *old;
    f32 fade = track_fade(track);

    loadAnim(track->anim);
    now = anim_limb(track->anim, limb, track->frame);
    angles[0] = LIMB_KEY_YAW(now);
    angles[1] = LIMB_KEY_PITCH(now);
    angles[2] = LIMB_KEY_ROLL(now);
    if ((track->frameFraction > 0.0f) &&
        ((track->frame < (anim_frames(track->anim) - 1)) || !anim_plays_once(track->anim)))
    {
        const LimbKey *next = anim_limb(track->anim, limb, (track->frame + 1) % anim_frames(track->anim));

        angles[0] = lerpAngle(LIMB_KEY_YAW(now), LIMB_KEY_YAW(next), track->frameFraction);
        angles[1] = lerpAngle(LIMB_KEY_PITCH(now), LIMB_KEY_PITCH(next), track->frameFraction);
        angles[2] = lerpAngle(LIMB_KEY_ROLL(now), LIMB_KEY_ROLL(next), track->frameFraction);
    }
    if (track->fadingFrame == -1)
        return;

    loadAnim(track->fading);
    if (track->eased)
        fade = anim_ease(fade, 0.0f, 1.0f);
    old = anim_limb(track->fading, limb, track->fadingFrame);
    angles[0] = lerpAngle(angles[0], LIMB_KEY_YAW(old), fade);
    angles[1] = lerpAngle(angles[1], LIMB_KEY_PITCH(old), fade);
    angles[2] = lerpAngle(angles[2], LIMB_KEY_ROLL(old), fade);
}

static void close_lever(Track *track)
{
    s16 closing = track->frame - (anim_frames(track->anim) - LEVER_CLOSE_FRAMES);

    if ((track->fadingFrame != -1) || (closing <= 0) || !anim_is_lever(track->anim))
        return;
    track->fading = track->anim;
    track->fadingFrame = 0;
    track->fadeLeft = closing;
    track->fadeLength = LEVER_CLOSE_FRAMES;
    track->eased = true;
}

static Track resolve_track(s16 sprite, const Pose *pose, bool upper)
{
    Track track;

    if (upper)
    {
        track = (Track){
            .anim = POSE_UPPER_ANIM(pose),
            .fading = POSE_UPPER_FADING_ANIM(pose),
            .frame = POSE_UPPER_FRAME(pose),
            .fadingFrame = POSE_UPPER_FADING_FRAME(pose),
            .fadeLeft = POSE_UPPER_FADE_LEFT(pose),
            .fadeLength = POSE_UPPER_FADE_LENGTH(pose),
            .eased = pose->settling,
            .frameFraction = pose->upperFrameFraction,
        };
        close_lever(&track);
    }
    else
    {
        track = (Track){
            .anim = POSE_LOWER_ANIM(pose),
            .fading = POSE_LOWER_FADING_ANIM(pose),
            .frame = POSE_LOWER_FRAME(pose),
            .fadingFrame = POSE_LOWER_FADING_FRAME(pose),
            .fadeLeft = POSE_LOWER_FADE_LEFT(pose),
            .fadeLength = POSE_LOWER_FADE_LENGTH(pose),
        };
    }
    if (pose->stride && (track.anim == POSE_LOWER_ANIM(pose)))
    {
        track.frame = (track.frame + pose->stride / 100) % anim_frames(track.anim);
        track.frameFraction = (pose->stride % 100) / 100.0f;
    }
    firstperson_pick_shown_anim(sprite, &track.anim, &track.frame, !upper);
    if (track.fadingFrame != -1)
        firstperson_pick_shown_anim(sprite, &track.fading, &track.fadingFrame, !upper);
    return track;
}

static Track shown_track(s16 sprite, const Pose *pose, bool upper)
{
    Shown *shown = &sShown[(pose == sprite_pose(sprite)) ? SHOWN_CURRENT : SHOWN_EARLIER];

    if (!sDrawPhase)
        return resolve_track(sprite, pose, upper);

    if ((shown->sprite != sprite) || (shown->drawing != firstperson_is_drawing()) ||
        (memcmp(&shown->pose, pose, sizeof(Pose)) != 0))
    {
        memcpy(&shown->pose, pose, sizeof(Pose));
        shown->sprite = sprite;
        shown->drawing = firstperson_is_drawing();
        shown->known[0] = shown->known[1] = false;
    }
    if (!shown->known[upper])
    {
        shown->tracks[upper] = resolve_track(sprite, pose, upper);
        shown->known[upper] = true;
    }
    return shown->tracks[upper];
}

static void pose_limb(s16 sprite, const Pose *pose, s16 limb, bool upper, u16 *angles)
{
    f32 following = upper ? firstperson_get_arms_follow() : 0.0f;
    Track shown = shown_track(sprite, pose, upper);
    Track legs;
    u16 legTrackAngles[3];
    s32 i;

    track_angles(&shown, limb, angles);
    if (upper && (limb == LIMB_TORSO))
    {
        f32 fade;

        legs = shown_track(sprite, pose, false);
        fade = track_fade(&legs);
        walk_square_torso(shown.anim, legs.anim, legs.frame, 1.0f - fade, angles);
        if (fade > 0.0f)
            walk_square_torso(shown.anim, legs.fading, legs.fadingFrame, fade, angles);
    }
    if (following <= 0.0f)
        return;

    legs = shown_track(sprite, pose, false);
    track_angles(&legs, limb, legTrackAngles);
    for (i = 0; i < 3; i++)
        angles[i] = lerpAngle(angles[i], legTrackAngles[i], following);
}

static const RootKey *root_key(const Anim *anim, s32 frame)
{
    s32 count = anim_frames(anim);

    if (anim_plays_once(anim))
        frame = CLAMP(frame, 0, count - 1);
    else
        frame = ((frame % count) + count) % count;
    return &ANIM_ROOT_KEYS(anim)[frame];
}

static void root_unrounded(Anim *anim, s16 frame, f32 *root)
{
    const RootKey *key;
    f32 sum[3] = { 0.0f, 0.0f, 0.0f };
    s32 i, axis;

    loadAnim(anim);
    for (i = -ROOT_SMOOTH_FRAMES; i <= ROOT_SMOOTH_FRAMES; i++)
    {
        key = root_key(anim, frame + i);
        sum[0] += ROOT_KEY_X(key);
        sum[1] += ROOT_KEY_Y(key);
        sum[2] += ROOT_KEY_Z(key);
    }

    key = root_key(anim, frame);
    root[0] = ROOT_KEY_X(key);
    root[1] = ROOT_KEY_Y(key);
    root[2] = ROOT_KEY_Z(key);
    for (axis = 0; axis < 3; axis++)
        root[axis] =
            CLAMP(sum[axis] / ((2 * ROOT_SMOOTH_FRAMES) + 1), root[axis] - ROOT_ROUNDING, root[axis] + ROOT_ROUNDING);
}

static void pose_root_of(s16 sprite, const Pose *pose, f32 *root)
{
    Track hips = shown_track(sprite, pose, false);
    f32 fade = track_fade(&hips);
    f32 fading[3];

    root_unrounded(hips.anim, hips.frame, root);
    if (hips.fadingFrame != -1)
    {
        root_unrounded(hips.fading, hips.fadingFrame, fading);
        root[2] = (root[2] * (1.0f - fade)) + (fading[2] * fade);
    }
}

void pose_frame_matrix(const Skeleton *skeleton, Anim *anim, s16 frame, s16 index, f32 placed[4][4])
{
    u16 angles[3] = { 0 }; /* heading, pitch, roll */
    f32 rootAt[3];
    const f32 *root = NULL;

    if (anim != NULL)
    {
        Track still = { .anim = anim, .frame = frame, .fadingFrame = -1 };

        track_angles(&still, index, angles);
        if (pose_is_root_limb(skeleton, index))
        {
            root_unrounded(anim, frame, rootAt);
            root = rootAt;
        }
    }
    pose_build_limb_matrix(skeleton, index, angles[1], angles[2], angles[0], root, placed);
}

void pose_before_tick(void)
{
    s32 i;

    sDrawPhase = false;
    memset(sEarlierSprite, -1, sizeof(sEarlierSprite));

    if ((gGameState != GAME_STATE_PLAY) || (gpSprite == NULL))
        return;

    for (i = 0; i < MAXSPRITES; i++)
    {
        s16 actor = gActorSpriteMap[i];

        if ((actor < 0) || sprite_is_free(&gpSprite[i]))
            continue;

        sEarlier[actor].pose = gActorPose[actor];
        sEarlierSprite[actor] = i;
        sEarlier[actor].picnum = gpSprite[i].picnum;
    }
}

void pose_set_blend(f32 blend)
{
    sBlend = blend;
    sDrawPhase = true;
    sShown[SHOWN_EARLIER].sprite = sShown[SHOWN_CURRENT].sprite = -1;
}

f32 pose_get_blend(void)
{
    return sBlend;
}

void pose_get_angles(s16 sprite, s16 limb, bool upper, f32 *pitch, f32 *roll, f32 *heading)
{
    const Pose *pose = sprite_pose(sprite);
    const Pose *earlier;
    u16 now[3] = { 0, 0, 0 };
    u16 before[3];
    s32 i;

    if (pose != NULL)
    {
        pose_limb(sprite, pose, limb, upper, now);
        earlier = earlier_pose(sprite);
        if (earlier != NULL)
        {
            pose_limb(sprite, earlier, limb, upper, before);
            for (i = 0; i < 3; i++)
                now[i] = lerpAngle(before[i], now[i], sBlend);
        }
        kick_punch_pose(sprite, limb, now);
    }
    *heading = now[0];
    *pitch = now[1];
    *roll = now[2];
}

void pose_get_root(s16 sprite, f32 *x, f32 *y, f32 *z)
{
    const Pose *pose = sprite_pose(sprite);
    const Pose *earlier;
    f32 now[3] = { 0.0f, 0.0f, 0.0f };
    f32 before[3];
    s32 axis;

    if (pose != NULL)
    {
        pose_root_of(sprite, pose, now);
        earlier = earlier_pose(sprite);
        if (earlier != NULL)
        {
            pose_root_of(sprite, earlier, before);
            for (axis = 0; axis < 3; axis++)
                now[axis] = lerp(before[axis], now[axis], sBlend);
        }
    }

    *x = now[0];
    *y = now[1];
    *z = now[2];
    if (corpse_is_root_carried(sprite))
        *x = *y = 0.0f;
}

void pose_get_root_step(s16 sprite, bool fromOrigin, f32 *x, f32 *y)
{
    const Pose *pose = sprite_pose(sprite);
    const Pose *earlier;
    f32 now[3];
    f32 before[3] = { 0.0f, 0.0f, 0.0f };

    *x = *y = 0.0f;
    if ((pose == NULL) || (POSE_LOWER_ANIM(pose) == NULL))
        return;

    pose_root_of(sprite, pose, now);
    if (!fromOrigin)
    {
        earlier = stored_pose(sprite);
        if (earlier == NULL)
            return;
        /* a new animation goes on from where the body is, not from where it started */
        if (POSE_LOWER_ANIM(earlier) == POSE_LOWER_ANIM(pose))
            pose_root_of(sprite, earlier, before);
        else
            root_unrounded(POSE_LOWER_ANIM(pose), 0, before);
    }

    *x = now[0] - before[0];
    *y = now[1] - before[1];
}

bool pose_has_started(s16 sprite)
{
    const Pose *pose = sprite_pose(sprite);
    const Pose *earlier = stored_pose(sprite);

    return (pose != NULL) && (earlier != NULL) && (POSE_LOWER_ANIM(earlier) != POSE_LOWER_ANIM(pose));
}

bool pose_get_root_ahead(s16 sprite, f32 *x, f32 *y)
{
    const Pose *pose = sprite_pose(sprite);
    const RootKey *last;
    f32 now[3];

    if ((pose == NULL) || !anim_plays_once(POSE_LOWER_ANIM(pose)))
        return false;

    pose_root_of(sprite, pose, now);
    loadAnim(POSE_LOWER_ANIM(pose));
    last = root_key(POSE_LOWER_ANIM(pose), anim_frames(POSE_LOWER_ANIM(pose)) - 1);
    *x = ROOT_KEY_X(last) - now[0];
    *y = ROOT_KEY_Y(last) - now[1];
    return true;
}

bool pose_get_root_farthest(s16 sprite, f32 *x, f32 *y)
{
    const Pose *pose = sprite_pose(sprite);
    const RootKey *key;
    f32 now[3], dx, dy;
    f32 farthest = -1.0f;
    s32 frame;

    if ((pose == NULL) || !anim_plays_once(POSE_LOWER_ANIM(pose)))
        return false;

    pose_root_of(sprite, pose, now);
    loadAnim(POSE_LOWER_ANIM(pose));
    for (frame = MAX(POSE_LOWER_FRAME(pose), 0); frame < anim_frames(POSE_LOWER_ANIM(pose)); frame++)
    {
        key = root_key(POSE_LOWER_ANIM(pose), frame);
        dx = ROOT_KEY_X(key) - now[0];
        dy = ROOT_KEY_Y(key) - now[1];
        if ((dx * dx) + (dy * dy) > farthest)
        {
            farthest = (dx * dx) + (dy * dy);
            *x = dx;
            *y = dy;
        }
    }
    return true;
}

bool pose_is_playing(s16 sprite)
{
    const Pose *pose = sprite_pose(sprite);

    return plays_once(pose) && !is_on_last_frame(pose);
}

bool pose_has_ended(s16 sprite)
{
    const Pose *pose = sprite_pose(sprite);

    return plays_once(pose) && is_on_last_frame(pose);
}

/* the matrix the game draws a sprite's model by, whose rows are the model's axes in map x/4, y/4, z/64 */
void pose_get_sprite_matrix(s16 sprite, f32 scale, f32 out[4][4])
{
    const SpriteType *spr = &gpSprite[sprite];
    const SpriteExt *ext = &gSpriteExt[sprite];

    grPositionF(out, SPRITE_EXT_ROLL(ext) * DEGREES_PER_ANGLE,
                (SPRITE_EXT_PITCH(ext) + DRAWN_PITCH_OFFSET) * DEGREES_PER_ANGLE,
                (spr->ang + SPRITE_EXT_YAW(ext) + DRAWN_HEADING_OFFSET) * DEGREES_PER_ANGLE, scale,
                spr->x / XY_PER_UNIT, spr->y / XY_PER_UNIT, spr->z / HEIGHT_PER_UNIT);
}

void pose_get_upright_matrix(s16 sprite, s16 heading, f32 scale, f32 out[4][4])
{
    const SpriteType *spr = &gpSprite[sprite];

    grPositionF(out, 0.0f, DRAWN_PITCH_OFFSET * DEGREES_PER_ANGLE, (heading + DRAWN_HEADING_OFFSET) * DEGREES_PER_ANGLE,
                scale, spr->x / XY_PER_UNIT, spr->y / XY_PER_UNIT, spr->z / HEIGHT_PER_UNIT);
}

void pose_set_sprite_rotation(s16 sprite, const f32 x[3], const f32 y[3], const f32 z[3])
{
    SpriteExt *ext = &gSpriteExt[sprite];
    f32 scale = vec3_length(x);
    s32 pitch, heading;

    if (scale <= 0.0f)
        return;
    pitch = lroundf(asinf(CLAMP(-x[2] / scale, -1.0f, 1.0f)) * ANGLE_PER_RADIAN);
    heading = lroundf(atan2f(x[1], x[0]) * ANGLE_PER_RADIAN);
    SPRITE_EXT_PITCH(ext) = (s16)(pitch - DRAWN_PITCH_OFFSET);
    SPRITE_EXT_ROLL(ext) = (s16)lroundf(atan2f(y[2], z[2]) * ANGLE_PER_RADIAN);
    SPRITE_EXT_YAW(ext) = (s16)((heading - DRAWN_HEADING_OFFSET - gpSprite[sprite].ang) & ANGLE_MASK);
}

bool pose_is_root_limb(const Skeleton *skeleton, s32 limb)
{
    return (limb == LIMB_PELVIS) && ((SKELETON_KIND(skeleton) < SKELETON_KINDS_WITHOUT_ROOT_FIRST) ||
                                     (SKELETON_KIND(skeleton) > SKELETON_KINDS_WITHOUT_ROOT_LAST));
}

/* as drawLimb builds it: roll, pitch, heading, then the offset from the parent, and root is NULL off the root limb */
void pose_build_limb_matrix(const Skeleton *skeleton, s32 limb, f32 pitch, f32 roll, f32 heading, const f32 *root,
                            Matrix4f out)
{
    const Joint *joints = SKELETON_JOINTS(skeleton);
    s32 parent = JOINT_PARENT(&joints[limb]);
    f32 x = JOINT_X(&joints[limb]) * JOINT_SCALE;
    f32 y = JOINT_Y(&joints[limb]) * JOINT_SCALE;
    f32 z = JOINT_Z(&joints[limb]) * JOINT_SCALE;
    Matrix4f rotation;

    if (root != NULL)
    {
        x += root[0];
        y += root[1];
        z = root[2];
    }
    if (parent != -1)
    {
        x -= JOINT_X(&joints[parent]) * JOINT_SCALE;
        y -= JOINT_Y(&joints[parent]) * JOINT_SCALE;
        z -= JOINT_Z(&joints[parent]) * JOINT_SCALE;
    }

    grPositionF(out, 0.0f, roll * DEGREES_PER_POSE_ANGLE, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f);
    grPositionF(rotation, pitch * DEGREES_PER_POSE_ANGLE, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f);
    grMtxCatF(out, rotation, out);
    grPositionF(rotation, 0.0f, 0.0f, heading * DEGREES_PER_POSE_ANGLE, 1.0f, 0.0f, 0.0f, 0.0f);
    grMtxCatF(out, rotation, out);
    grPositionF(rotation, 0.0f, 0.0f, 0.0f, 1.0f, x, y, z);
    grMtxCatF(out, rotation, out);
}
