#include "snapshot_sections.h"

#include "common.h"

#include "anim.h"
#include "gamenames.h"
#include "crouch_walk.h"

#define CROUCH_WALK_FRAMES  24
#define CROUCH_WALK_REACHED 0.35f
#define CROUCH_WALK_PULLED  0.85f
#define THIGH_LIFT          ANIM_TURN(-8.0f)
#define KNEE_REACH          ANIM_TURN(-29.0f)
#define KNEE_DRAG           ANIM_TURN(-29.0f)
#define BODY_LAG            5.0f
#define ARM_SWING           0.35f
#define BODY_SWAY           0.6f

enum { TURN_YAW, TURN_PITCH, TURN_ROLL, TURN_AXES };

static ANIM_FRAMES(CROUCH_WALK_FRAMES) sFrames;
static Anim sWalk;

static f32 drag_share(f32 phase)
{
    f32 since = (phase >= CROUCH_WALK_PULLED) ? phase - CROUCH_WALK_PULLED : phase + 1.0f - CROUCH_WALK_PULLED;

    if ((phase >= CROUCH_WALK_REACHED) && (phase < CROUCH_WALK_PULLED))
        return anim_ease(phase, CROUCH_WALK_REACHED, CROUCH_WALK_PULLED);
    return 1.0f - anim_ease(since, 0.0f, 1.0f - CROUCH_WALK_PULLED + CROUCH_WALK_REACHED);
}

static u16 crawl_turn(s32 limb, s32 frame, s32 axis)
{
    const LimbKey *key = anim_limb(&gAnimSceneCrawl, limb, frame);

    switch (axis)
    {
    case TURN_YAW:
        return LIMB_KEY_YAW(key);
    case TURN_PITCH:
        return LIMB_KEY_PITCH(key);
    default:
        return LIMB_KEY_ROLL(key);
    }
}

static s32 crawl_mean(s32 limb, s32 axis)
{
    s32 count = anim_frames(&gAnimSceneCrawl);
    u16 first = crawl_turn(limb, 0, axis);
    s32 sum = 0;
    s32 i;

    for (i = 0; i < count; i++)
        sum += (s16)(crawl_turn(limb, i, axis) - first);
    return sum / count;
}

static s16 crawl_sway(s32 limb, s32 axis, s32 frame, f32 share, s32 mean)
{
    s32 at = (frame * anim_frames(&gAnimSceneCrawl)) / CROUCH_WALK_FRAMES;
    u16 first = crawl_turn(limb, 0, axis);

    return (s16)(share * ((s16)(crawl_turn(limb, at, axis) - first) - mean));
}

static void sway(s32 means[][TURN_AXES], s32 limb, s32 frame, f32 share)
{
    LimbKey *made = anim_limb(&sWalk, limb, frame);

    LIMB_KEY_YAW(made) += crawl_sway(limb, TURN_YAW, frame, share, means[limb][TURN_YAW]);
    LIMB_KEY_PITCH(made) += crawl_sway(limb, TURN_PITCH, frame, share, means[limb][TURN_PITCH]);
    LIMB_KEY_ROLL(made) += crawl_sway(limb, TURN_ROLL, frame, share, means[limb][TURN_ROLL]);
}

static void build_walk(void)
{
    s32 means[LIMB_COUNT][TURN_AXES];
    s32 frame, limb, axis;

    loadAnim(&gAnimSceneCrawl);
    anim_make(&sWalk, &sFrames, CROUCH_WALK_FRAMES, 0);
    anim_freeze(&sWalk, &gAnimCrouch, anim_frames(&gAnimCrouch) - 1);
    for (limb = 0; limb < LIMB_COUNT; limb++)
        for (axis = 0; axis < TURN_AXES; axis++)
            means[limb][axis] = crawl_mean(limb, axis);
    for (frame = 0; frame < CROUCH_WALK_FRAMES; frame++)
    {
        f32 phase = (f32)frame / CROUCH_WALK_FRAMES;
        f32 reach =
            anim_ease(phase, 0.0f, CROUCH_WALK_REACHED) - anim_ease(phase, CROUCH_WALK_REACHED, CROUCH_WALK_PULLED);
        f32 drag = drag_share(phase);

        ROOT_KEY_Y(&ANIM_ROOT_KEYS(&sWalk)[frame]) += (s16)(reach * BODY_LAG);
        anim_pitch(&sWalk, LIMB_LEFT_THIGH, frame, reach * THIGH_LIFT);
        anim_pitch(&sWalk, LIMB_LEFT_SHIN, frame, reach * KNEE_REACH);
        anim_pitch(&sWalk, LIMB_LEFT_FOOT, frame, -reach * (THIGH_LIFT + KNEE_REACH));
        anim_pitch(&sWalk, LIMB_RIGHT_THIGH, frame, drag * KNEE_DRAG);
        anim_pitch(&sWalk, LIMB_RIGHT_SHIN, frame, -drag * KNEE_DRAG);
        sway(means, LIMB_LEFT_UPPER_ARM, frame, ARM_SWING);
        sway(means, LIMB_LEFT_FOREARM, frame, ARM_SWING);
        sway(means, LIMB_TORSO, frame, BODY_SWAY);
        sway(means, LIMB_HEAD, frame, BODY_SWAY);
    }
}

bool crouch_walk_is_stride(const Anim *anim)
{
    return anim == &sWalk;
}

Anim *crouch_walk_anim(void)
{
    if (sWalk.ramaddr == NULL)
        build_walk();
    return &sWalk;
}

Anim *crouch_walk_at(s32 index)
{
    return crouch_walk_anim();
}
