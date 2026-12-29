#include "assets.h"
#include "crouch_walk.h"
#include "gamenames.h"
#include "kick_anim.h"
#include "walk_sidestep.h"
#include "anim.h"

static Anim *const sStands[HOLD_COUNT] = {
    [HOLD_BARE] = &gAnimStandBare,
    [HOLD_ONE_HANDED] = &gAnimStandOneHanded,
    [HOLD_PAIR] = &gAnimStandPair,
    [HOLD_LONG] = &gAnimStandLong,
};

static Anim *const sAims[] = {
    &gAnimAimBlaster, &gAnimAimPeacekeeper, &gAnimAimOneHanded, &gAnimAimPair, &gAnimRunAimOneHanded, &gAnimRunAimPair,
};

static Anim *const sRuns[] = { &gAnimRunBare, &gAnimRunOneHanded, &gAnimRunPair, &gAnimRunLong, &gAnimBackpedal };

static Anim *const sSidesteps[SIDESTEP_COUNT][3] = {
    [SIDESTEP_RIGHT] = { &gAnimSidestepRight, &gAnimSidestepRightBare, &gAnimSidestepRightPair },
    [SIDESTEP_LEFT] = { &gAnimSidestepLeft, &gAnimSidestepLeftBare, &gAnimSidestepLeftPair },
};

static Anim *const sFiredStanding[][2] = {
    { &gAnimPumpStrafeRight, &gAnimPump },
    { &gAnimPumpStrafeLeft, &gAnimPump },
    { &gAnimLeverStrafeRight, &gAnimLever },
    { &gAnimLeverStrafeLeft, &gAnimLever },
};

static Anim *const sLeaps[] = { &gAnimJumpStanding, &gAnimJumpRunning, &gAnimFall };

/* Animations added by Overclocked, numbered after the game's in order */
static const struct {
    s32 count;
    Anim *(*at)(s32 index);
} sMade[] = {
    { CROUCH_WALK_ANIM_COUNT, crouch_walk_at },
    { WALK_SIDESTEP_ANIM_COUNT, walk_sidestep_at },
    { KICK_ANIM_COUNT, kick_anim_at },
};

s32 anim_count(void)
{
    s32 count;
    s32 i;

    assets_anims(&count);
    for (i = 0; i < ARRAY_COUNT(sMade); i++)
        count += sMade[i].count;
    return count;
}

Anim *anim_at(s32 index)
{
    s32 originalCount;
    Anim **originals = assets_anims(&originalCount);
    s32 i;

    if (index < originalCount)
        return originals[index];

    index -= originalCount;
    for (i = 0; i < ARRAY_COUNT(sMade) - 1; i++)
    {
        if (index < sMade[i].count)
            break;
        index -= sMade[i].count;
    }
    return sMade[i].at(index);
}

bool anim_original(s32 index)
{
    s32 originalCount;

    assets_anims(&originalCount);
    return index < originalCount;
}

bool anim_fits(const Anim *anim, const Skeleton *body)
{
    /* The first track holds the root's position. */
    return anim->dsize == (1 + SKELETON_JOINT_COUNT(body)) * anim_frames(anim) * (s32)sizeof(LimbKey);
}

Anim *anim_idle(const Skeleton *body)
{
    static Anim *const idles[] = {
        [SKELETON_HUMAN] = &gAnimStandLong,
        [SKELETON_PARAPSYCHE] = &gAnimParapsyche,
        [SKELETON_BROODLING] = &gAnimBroodling,
        [SKELETON_BROOD_MOTHER] = &gAnimBroodMother,
        [SKELETON_ZOMBIE] = &gAnimZombie,
        [SKELETON_CHIMERA] = &gAnimChimera,
        [SKELETON_GIANT_HOG] = &gAnimGiantHog,
        [SKELETON_CYBORG_SCORPION] = &gAnimCyborgScorpion,
        [SKELETON_BRAINSTORM] = &gAnimBrainstorm,
        [SKELETON_ZERO] = &gAnimZero,
        [SKELETON_CYBORG_ENFORCER] = &gAnimCyborgEnforcer,
    };
    Anim *idle;

    if (!body || (u32)SKELETON_KIND(body) >= ARRAY_COUNT(idles))
        return NULL;
    idle = idles[SKELETON_KIND(body)];
    return idle && anim_fits(idle, body) ? idle : NULL;
}

Anim *anim_stand(Hold hold)
{
    return sStands[hold];
}

bool anim_hold_of(const Anim *stand, Hold *hold)
{
    Hold h;

    for (h = 0; h < HOLD_COUNT; h++)
        if (stand == sStands[h])
        {
            *hold = h;
            return true;
        }
    return false;
}

bool anim_aims(const Anim *anim)
{
    return anim_among(anim, sAims, ARRAY_COUNT(sAims));
}

bool anim_runs(const Anim *anim)
{
    return anim_among(anim, sRuns, ARRAY_COUNT(sRuns));
}

bool anim_is_leap(const Anim *anim)
{
    return anim_among(anim, sLeaps, ARRAY_COUNT(sLeaps));
}

Anim *anim_sidestep(Sidestep side)
{
    return sSidesteps[side][0];
}

bool anim_sidesteps(const Anim *anim, Sidestep *side)
{
    Sidestep s;

    for (s = 0; s < SIDESTEP_COUNT; s++)
        if (anim_among(anim, sSidesteps[s], ARRAY_COUNT(sSidesteps[s])))
        {
            *side = s;
            return true;
        }
    return false;
}

void anim_make(Anim *made, void *frames, s32 count, s16 flags)
{
    s32 size = count * (1 + LIMB_COUNT) * sizeof(RootKey);

    *made = (Anim){ .ramaddr = frames, .dsize = size, .csize = size };
    ANIM_FRAME_COUNT(made) = count;
    ANIM_ROOT_KEYS(made) = frames;
    ANIM_LIMB_KEYS(made) = (LimbKey *)((RootKey *)frames + count);
    ANIM_FLAGS(made) = flags;
}

void anim_freeze(Anim *made, Anim *posed, s32 frame)
{
    s32 limb, at;

    loadAnim(posed);
    for (at = 0; at < anim_frames(made); at++)
    {
        ANIM_ROOT_KEYS(made)[at] = ANIM_ROOT_KEYS(posed)[frame];
        for (limb = 0; limb < LIMB_COUNT; limb++)
            *anim_limb(made, limb, at) = *anim_limb(posed, limb, frame);
    }
}

void anim_turned_from(const Anim *legs, s32 frame, Anim *square, s16 *turned)
{
    s32 limb;

    loadAnim(square);
    turned[0] = turned[1] = turned[2] = 0;
    for (limb = LIMB_ROOT; limb <= LIMB_PELVIS; limb++)
    {
        const LimbKey *now = anim_limb(legs, limb, frame);
        const LimbKey *still = anim_limb(square, limb, 0);

        turned[0] += (s16)(LIMB_KEY_YAW(now) - LIMB_KEY_YAW(still));
        turned[1] += (s16)(LIMB_KEY_PITCH(now) - LIMB_KEY_PITCH(still));
        turned[2] += (s16)(LIMB_KEY_ROLL(now) - LIMB_KEY_ROLL(still));
    }
}

Anim *anim_fired_standing(const Anim *fired)
{
    s32 i;

    for (i = 0; i < ARRAY_COUNT(sFiredStanding); i++)
        if (fired == sFiredStanding[i][0])
            return sFiredStanding[i][1];
    return NULL;
}

bool anim_is_pump(const Anim *anim)
{
    return (anim == &gAnimPump) || (anim_fired_standing(anim) == &gAnimPump);
}

bool anim_is_lever(const Anim *anim)
{
    return (anim == &gAnimLever) || (anim_fired_standing(anim) == &gAnimLever);
}

void anim_hurry_blend(Pose *pose, bool upper, s16 blend)
{
    s16 *left = upper ? &POSE_UPPER_FADE_LEFT(pose) : &POSE_LOWER_FADE_LEFT(pose);
    s16 *length = upper ? &POSE_UPPER_FADE_LENGTH(pose) : &POSE_LOWER_FADE_LENGTH(pose);

    if (*length != ANIM_BLEND_TICKS)
        return;

    *left = (*left * blend) / *length;
    *length = blend;
}
