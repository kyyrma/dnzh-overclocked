#ifndef LIMBS_H
#define LIMBS_H

#include "common.h"

#include "gamenames.h"

/* One bit per joint in the game's hidden-limb mask. */
#define SKELETON_LIMBS_MAX 32

enum {
    LIMB_ROOT,
    LIMB_PELVIS,
    LIMB_LEFT_THIGH,
    LIMB_LEFT_SHIN,
    LIMB_LEFT_FOOT,
    LIMB_RIGHT_THIGH,
    LIMB_RIGHT_SHIN,
    LIMB_RIGHT_FOOT,
    LIMB_TORSO,
    LIMB_HEAD,
    LIMB_LEFT_UPPER_ARM,
    LIMB_LEFT_FOREARM,
    LIMB_LEFT_HAND,
    LIMB_RIGHT_UPPER_ARM,
    LIMB_RIGHT_FOREARM,
    LIMB_RIGHT_HAND,
    LIMB_COUNT,
};

static inline ModelInfo *limb_model(const Skeleton *skeleton, s32 limb)
{
    return ((limb >= 0) && (limb < SKELETON_JOINT_COUNT(skeleton))) ? skeleton->model_list[limb] : NULL;
}

static inline bool limb_is_in_left_arm(s32 limb)
{
    return (limb >= LIMB_LEFT_UPPER_ARM) && (limb <= LIMB_LEFT_HAND);
}

static inline bool limb_is_in_right_arm(s32 limb)
{
    return (limb >= LIMB_RIGHT_UPPER_ARM) && (limb <= LIMB_RIGHT_HAND);
}

static inline bool limb_is_in_leg(s32 limb)
{
    return (limb >= LIMB_LEFT_THIGH) && (limb <= LIMB_RIGHT_FOOT);
}

static inline bool limb_is_in_right_leg(s32 limb)
{
    return (limb >= LIMB_RIGHT_THIGH) && (limb <= LIMB_RIGHT_FOOT);
}

#endif
