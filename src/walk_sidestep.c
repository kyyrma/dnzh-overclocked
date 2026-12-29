#include "snapshot_sections.h"

#include "common.h"
#include "code0/41940.h"

#include "anim.h"
#include "gamenames.h"
#include "mathutil.h"
#include "walk_sidestep.h"

#define WALK_SIDESTEP_FRAMES 48
#define STEP_SHARE           0.5f

typedef ANIM_FRAMES(WALK_SIDESTEP_FRAMES) Frames;

static Frames sFrames[SIDESTEP_COUNT];
static Anim sWalks[SIDESTEP_COUNT];

static s16 half_step(s16 rest, s16 a, s16 b, f32 along)
{
    return (s16)lerp(rest, (s16)lerp(a, b, along), STEP_SHARE);
}

static u16 half_turn(u16 still, u16 from, u16 to, f32 along)
{
    return lerpAngle(still, lerpAngle(from, to, along), STEP_SHARE);
}

static void build_walk(Sidestep side)
{
    Anim *run = anim_sidestep(side);
    Anim *stand = &gAnimStandLong;
    Anim *walk = &sWalks[side];
    s32 frame, limb;

    loadAnim(run);
    loadAnim(stand);
    anim_make(walk, &sFrames[side], WALK_SIDESTEP_FRAMES, 0);
    for (frame = 0; frame < WALK_SIDESTEP_FRAMES; frame++)
    {
        f32 at = ((f32)frame * anim_frames(run)) / WALK_SIDESTEP_FRAMES;
        s32 early = (s32)at;
        s32 late = (early + 1) % anim_frames(run);
        f32 along = at - early;
        const RootKey *a = &ANIM_ROOT_KEYS(run)[early];
        const RootKey *b = &ANIM_ROOT_KEYS(run)[late];
        const RootKey *rest = &ANIM_ROOT_KEYS(stand)[0];
        RootKey *root = &ANIM_ROOT_KEYS(walk)[frame];

        ROOT_KEY_X(root) = half_step(ROOT_KEY_X(rest), ROOT_KEY_X(a), ROOT_KEY_X(b), along);
        ROOT_KEY_Z(root) = half_step(ROOT_KEY_Z(rest), ROOT_KEY_Z(a), ROOT_KEY_Z(b), along);
        ROOT_KEY_Y(root) = half_step(ROOT_KEY_Y(rest), ROOT_KEY_Y(a), ROOT_KEY_Y(b), along);
        for (limb = 0; limb < LIMB_COUNT; limb++)
        {
            const LimbKey *from = anim_limb(run, limb, early);
            const LimbKey *to = anim_limb(run, limb, late);
            const LimbKey *still = anim_limb(stand, limb, 0);
            LimbKey *made = anim_limb(walk, limb, frame);

            LIMB_KEY_YAW(made) = half_turn(LIMB_KEY_YAW(still), LIMB_KEY_YAW(from), LIMB_KEY_YAW(to), along);
            LIMB_KEY_PITCH(made) = half_turn(LIMB_KEY_PITCH(still), LIMB_KEY_PITCH(from), LIMB_KEY_PITCH(to), along);
            LIMB_KEY_ROLL(made) = half_turn(LIMB_KEY_ROLL(still), LIMB_KEY_ROLL(from), LIMB_KEY_ROLL(to), along);
        }
    }
}

bool walk_sidestep_is_stride(const Anim *anim)
{
    return (anim == &sWalks[SIDESTEP_RIGHT]) || (anim == &sWalks[SIDESTEP_LEFT]);
}

Anim *walk_sidestep_at(s32 index)
{
    if (sWalks[index].ramaddr == NULL)
        build_walk(index);
    return &sWalks[index];
}

Anim *walk_sidestep_anim_of(const Anim *run)
{
    Sidestep side;

    return anim_sidesteps(run, &side) ? walk_sidestep_at(side) : NULL;
}
